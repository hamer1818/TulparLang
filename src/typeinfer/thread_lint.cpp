// Veri yarisi denetimi: paylasilan global'lere kilitsiz eszamanli erisim.
//
// Thread argumani ve donusu kopyalaniyor; paylasilan tek durum global'ler.
// Denetim programi SOYUT olarak kosar: ust duzey (once moduller), fonksiyon
// cagrilarinin icine girerek. Her global erisimi su bilgiyle kaydedilir:
// hangi baglamda (ana akis ya da bir isci), hangi mutex'ler tutuluyken, o an
// hangi isciler CANLI (thread_create gorulmus, thread_join gorulmemis). Iki
// erisim yaristir, eger
//   * iki baglam ayni anda kosabiliyorsa (ana akis x canli isci; birlikte
//     canli iki isci; ayni iscinin iki kopyasi),
//   * en az biri yaziyorsa (atama, bilesik atama, ++, eleman/alan yazma,
//     push/pop/sort/remove_at, bunlari yapan bir fonksiyona arguman vermek),
//   * tuttuklari mutex'lerin kesisimi bossa ve ikisi de atomik degilse.
//
// YANLIS ALARM VERMEMEK ONCELIKLI (gurultulu lint kapatilir, kapatilan lint
// yoktur). Bu yuzden kanitlanamayan yerde SUSAR. Bilinen kor noktalar:
//   * ayni iscinin kopyalari `g[<parametreye bagli>] = ..` ile kendi elemanina
//     yaziyor sayilir (indeksler cakissa da); `if (<parametreye bagli>)`
//     altindaki erisim de kopyalar arasinda yaristirilmaz;
//   * mutex'in hangisi oldugu anlasilamiyorsa (yerel, parametre) her mutex'le
//     ortak sayilir;
//   * `atomic_load`/`cas`/`xchg` ile okunan bir bayraktan sonraki erisim, o
//     bayragi yazan isciyle senkronize sayilir;
//   * herhangi bir `thread_join(<bilinmeyen tutamac>)` ayrilmamis (detach)
//     butun iscileri bitirir;
//   * degiskende/kapta duran fonksiyonun cagrisi izlenmez. Istisna: bir
//     MODULUN iscisi (wings listen_pool / listen_async) bilinmeyen bir hedefi
//     cagiriyorsa ana dosyada adi verilen butun fonksiyonlar kosar sayilir;
//   * kapanisin yakaladigi degiskenler ve eklentilerin (C) actigi thread'ler;
//   * iki kaynagi da modulde olan yaris bildirilmez (kullanici duzeltemez);
//     TULPAR_LINT_HEPSI=1 onlari da basar.

#include "thread_lint.hpp"
#include "../common/diagnostics.hpp"
#include "../common/localization.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace tulpar {
namespace {

template <typename T> const T *node_as(const ASTNode *n) {
  return n ? std::get_if<T>(&n->value) : nullptr;
}

const char *const ANA = "";       // ana akis baglami
const char *const HER_KILIT = "?"; // hangi mutex oldugu anlasilamadi
const int COK = 99;               // "bilinmeyen sayida kopya"

struct Global {
  bool ana_dosya = false;  // ana kaynak dosyada bildirildi
  bool kap = false;        // dizi / json: takma ad ayni nesneyi gosterir
  bool nesne = false;      // `{..}` ile baslatildi: her indeks bir anahtar
  bool sabit_int = false;
  long long int_deger = 0;
};

struct Fn {
  const FunctionDecl *d = nullptr;
  std::string onek;  // `import .. as a` -> "a__"
  int modul = -1;    // -1 = ana dosya
};

// Bir adin fonksiyon icindeki baglami.
struct Yerel {
  std::string global;    // global bir kabin takma adi
  std::string fn;        // fonksiyon degeri
  std::string isci;      // thread tutamaci: hangi isci
  bool bagli = false;    // iscinin parametresine (ya da bilinmeyene) bagli
  bool parametre = false;  // dogrudan parametreden tureyen: `if (id == 0)`
  bool sabit = false;      // hic atanmamis sabit arguman: `serve(8080)` -> workers 0
  long long sayi = 0;
};

struct Canli {
  int sayi = 0;
  bool ayrik = false;  // detach edildi / tutamac atildi: join bitiremez
};

struct Durum {
  std::set<std::string> kilit;
  std::map<std::string, Canli> canli;
  std::set<std::string> alinan;  // atomic_load ile okunmus bayraklar
  bool bitti = false;            // return/throw/break sonrasi

  void birlestir(const Durum &o) {
    if (o.bitti) return;
    if (bitti) { *this = o; return; }
    std::set<std::string> k;
    for (const auto &x : kilit) if (o.kilit.count(x)) k.insert(x);
    kilit.swap(k);
    for (const auto &c : o.canli) {
      Canli &h = canli[c.first];
      if (c.second.sayi > h.sayi) h.sayi = c.second.sayi;
      h.ayrik = h.ayrik || c.second.ayrik;
    }
    alinan.insert(o.alinan.begin(), o.alinan.end());
  }
};

enum Tur {
  OKU_BOY,    // len(g): yalniz yapi degisirse etkilenir
  OKU_ELEMAN, // g[i]
  OKU,        // g'nin kendisi / butunu
  YAZ_ELEMAN, // g[i] = v
  YAZ,        // g = v, push, yeni anahtar: her erisimle cakisir
};

struct Erisim {
  std::string baglam;  // "" = ana akis, degilse isci
  Tur tur = OKU;
  bool bagli = false;     // indeks parametreye bagli
  bool kosullu = false;   // parametreye bagli bir `if` altinda
  bool atomik = false;
  std::set<std::string> kilit, alinan, canli;
  int satir = 0;
  int modul = -1;
  std::string fn;
};

struct Denetim {
  std::map<std::string, Global> globals;
  std::map<std::string, Fn> fns;
  std::vector<std::string> modul_yolu;
  std::map<std::string, std::vector<Erisim>> erisim;
  std::map<std::string, std::set<std::string>> birlikte;  // ayni anda canli isciler
  std::set<std::string> coklu;                            // birden cok kopya
  std::map<std::string, std::set<std::string>> atomik_yazan;  // isci -> bayraklar
  std::set<std::string> isci_kosuldu;
  std::vector<std::string> isci_kuyruk;
  std::set<std::string> adi_verilen;  // ana dosyada arguman olarak gecen fonksiyonlar

  std::string baglam;
  std::vector<std::map<std::string, Yerel>> kapsam;
  bool ust_duzey = false;
  int kosullu = 0;
  int modul = -1;
  std::string fn_adi, onek;
  std::map<std::string, Durum> bellek;  // (fonksiyon, durum) -> cikis durumu
  std::set<std::string> kosan;
  long adim = 0;
  bool vazgec = false;
  Durum d;

  // ---- ad cozumleme ------------------------------------------------------
  Yerel *yerel(const std::string &ad) {
    for (size_t i = kapsam.size(); i-- > 0;) {
      auto it = kapsam[i].find(ad);
      if (it != kapsam[i].end()) return &it->second;
    }
    return nullptr;
  }
  std::string global_adi(const std::string &ad) {
    if (Yerel *y = yerel(ad)) return y->global;
    return globals.count(ad) ? ad : std::string();
  }
  std::string fn_bul(const std::string &ad) {
    if (ad.empty()) return "";
    if (Yerel *y = yerel(ad)) return y->fn;
    if (!onek.empty() && fns.count(onek + ad)) return onek + ad;
    return fns.count(ad) ? ad : std::string();
  }
  // Fonksiyon degeri: ad ya da "ad".
  std::string fn_degeri(const ASTNode *n) {
    if (const auto *id = node_as<Identifier>(n)) return fn_bul(id->name);
    if (const auto *s = node_as<StringLiteral>(n))
      return fns.count(s->value) ? s->value : std::string();
    return "";
  }

  void kaydet(const std::string &g, Tur tur, int satir, bool bagli = false,
              bool atomik = false) {
    if (g.empty() || d.bitti) return;
    if (baglam == ANA && d.canli.empty()) return;  // henuz (artik) tek thread
    Erisim e;
    e.baglam = baglam;
    e.tur = tur;
    e.bagli = bagli;
    e.kosullu = kosullu > 0;
    e.atomik = atomik;
    e.kilit = d.kilit;
    e.alinan = d.alinan;
    for (const auto &c : d.canli) e.canli.insert(c.first);
    e.satir = satir;
    e.modul = modul;
    e.fn = fn_adi;
    auto &l = erisim[g];
    for (const auto &x : l)
      if (x.baglam == e.baglam && x.tur == e.tur && x.bagli == e.bagli &&
          x.kosullu == e.kosullu && x.atomik == e.atomik && x.kilit == e.kilit &&
          x.alinan == e.alinan && x.canli == e.canli && x.modul == e.modul)
        return;
    l.push_back(std::move(e));
  }

  // ---- ifade ozellikleri -------------------------------------------------
  // `dogrudan`: yalniz parametreden tureyen; degilse bilinmeyen cagri sonucu da.
  bool bagli_mi(const ASTNode *n, bool dogrudan = false) {
    if (!n) return false;
    if (const auto *x = node_as<Identifier>(n)) {
      Yerel *y = yerel(x->name);
      return y && (dogrudan ? y->parametre : y->bagli);
    }
    if (const auto *x = node_as<BinaryOp>(n))
      return bagli_mi(x->left.get(), dogrudan) || bagli_mi(x->right.get(), dogrudan);
    if (const auto *x = node_as<UnaryOp>(n)) return bagli_mi(x->operand.get(), dogrudan);
    if (const auto *x = node_as<TernaryOp>(n))
      return bagli_mi(x->condition.get(), dogrudan) || bagli_mi(x->then_branch.get(), dogrudan) ||
             bagli_mi(x->else_branch.get(), dogrudan);
    if (const auto *x = node_as<ArrayAccess>(n))
      return bagli_mi(x->object.get(), dogrudan) || bagli_mi(x->index.get(), dogrudan);
    if (const auto *x = node_as<FunctionCall>(n)) {
      static const std::set<std::string> saf = {"len", "length", "toString", "toInt", "toFloat",
                                                "abs", "min", "max", "floor", "ceil", "round"};
      if (!dogrudan && !(saf.count(x->name) && fn_bul(x->name).empty())) return true;
      if (bagli_mi(x->receiver.get(), dogrudan)) return true;
      for (const auto &a : x->arguments)
        if (bagli_mi(a.get(), dogrudan)) return true;
      return false;
    }
    return !dogrudan && !(node_as<IntLiteral>(n) || node_as<StringLiteral>(n) ||
                          node_as<FloatLiteral>(n) || node_as<BoolLiteral>(n) ||
                          node_as<NullLiteral>(n));
  }
  bool dizgi_mi(const ASTNode *n) {
    if (node_as<StringLiteral>(n)) return true;
    if (const auto *b = node_as<BinaryOp>(n)) return dizgi_mi(b->left.get()) || dizgi_mi(b->right.get());
    if (const auto *c = node_as<FunctionCall>(n)) return c->name == "toString";
    return false;
  }

  // Bir kap ifadesinin global koku: `g`, `g[i]`, `g["a"]["b"]`, takma ad.
  struct Kok { std::string g; int derinlik = 0; bool bagli = false; bool anahtar = false; };
  Kok kok(const ASTNode *n) {
    Kok k;
    std::vector<const ArrayAccess *> zincir;
    while (const auto *a = node_as<ArrayAccess>(n)) { zincir.push_back(a); n = a->object.get(); }
    const auto *id = node_as<Identifier>(n);
    if (!id) return k;
    k.g = global_adi(id->name);
    if (k.g.empty()) return k;
    k.derinlik = (int)zincir.size();
    for (const auto *a : zincir) k.bagli = k.bagli || bagli_mi(a->index.get());
    if (zincir.size() == 1)
      k.anahtar = dizgi_mi(zincir[0]->index.get()) ||
                  (globals[k.g].nesne && !node_as<IntLiteral>(zincir[0]->index.get()));
    return k;
  }

  void yaz_hedef(const ASTNode *t, int satir) {
    const Kok k = kok(t);
    if (k.g.empty()) return;
    if (k.derinlik == 0) kaydet(k.g, YAZ, satir);
    else if (k.anahtar) kaydet(k.g, YAZ, satir);  // yeni anahtar yapiyi degistirir
    else kaydet(k.g, YAZ_ELEMAN, satir, k.bagli);
  }
  // Yerinde degistiren islem (push, pop, sort, ...).
  void degistir(const ASTNode *kap, int satir) {
    const Kok k = kok(kap);
    if (k.g.empty()) return;
    if (k.derinlik == 0 || !k.bagli) kaydet(k.g, YAZ, satir);
    else kaydet(k.g, YAZ_ELEMAN, satir, true);
  }

  // ---- thread'ler --------------------------------------------------------
  void isci_ekle(const std::string &w, bool ayrik) {
    for (const auto &c : d.canli) {
      birlikte[w].insert(c.first);
      birlikte[c.first].insert(w);
    }
    Canli &c = d.canli[w];
    if (c.sayi > 0) { coklu.insert(w); c.sayi = c.sayi + 1 >= 3 ? COK : c.sayi + 1; }
    else c.sayi = 1;
    c.ayrik = c.ayrik || ayrik;
    // Bir iscinin actigi isci, onu acan coklu ise cokludur.
    if (baglam != ANA && coklu.count(baglam)) coklu.insert(w);
    if (isci_kosuldu.insert(w).second) isci_kuyruk.push_back(w);
  }
  void birlestir_thread(const ASTNode *arg) {
    if (const auto *id = node_as<Identifier>(arg))
      if (Yerel *y = yerel(id->name))
        if (!y->isci.empty()) {
          auto it = d.canli.find(y->isci);
          if (it != d.canli.end() && it->second.sayi < COK && !it->second.ayrik) {
            if (--it->second.sayi <= 0) d.canli.erase(it);
            return;
          }
        }
    for (auto it = d.canli.begin(); it != d.canli.end();)
      if (it->second.ayrik) ++it; else it = d.canli.erase(it);
  }
  void ayir(const ASTNode *arg) {
    std::string w;
    if (const auto *id = node_as<Identifier>(arg)) {
      if (Yerel *y = yerel(id->name)) w = y->isci;
      else if (ust_tutamac.count(id->name)) w = ust_tutamac[id->name];
    }
    for (auto &c : d.canli)
      if (w.empty() || c.first == w) c.second.ayrik = true;
  }
  std::map<std::string, std::string> ust_tutamac;  // ust duzey `int t = thread_create(..)`

  std::string kilit_adi(const FunctionCall *c) {
    const ASTNode *a = c->arguments.empty() ? c->receiver.get() : c->arguments[0].get();
    const auto *id = node_as<Identifier>(a);
    if (id && !yerel(id->name) && globals.count(id->name)) return id->name;
    if (id) if (Yerel *y = yerel(id->name)) if (!y->global.empty()) return y->global;
    return HER_KILIT;
  }

  // ---- fonksiyona girme --------------------------------------------------
  std::string durum_anahtari(const std::string &f, const std::map<std::string, Yerel> &p) {
    std::string s = f + "|" + (kosullu ? "k" : "") + "|";
    for (const auto &k : d.kilit) s += k + ",";
    s += "|";
    for (const auto &c : d.canli)
      s += c.first + ":" + std::to_string(c.second.sayi) + (c.second.ayrik ? "d" : "") + ",";
    s += "|";
    for (const auto &k : d.alinan) s += k + ",";
    for (const auto &x : p)
      s += "|" + x.first + "=" + x.second.global + "/" + x.second.fn + "/" + x.second.isci +
           (x.second.bagli ? "b" : "") + (x.second.parametre ? "p" : "") +
           (x.second.sabit ? "=" + std::to_string(x.second.sayi) : "");
    return s;
  }
  void gir(const std::string &f, std::map<std::string, Yerel> bag) {
    auto it = fns.find(f);
    if (it == fns.end() || vazgec || d.bitti) return;
    const std::string an = baglam + ">" + durum_anahtari(f, bag);
    auto b = bellek.find(an);
    if (b != bellek.end()) { d = b->second; return; }
    if (kosan.count(f) || kosan.size() > 200) return;  // ozyineleme
    if (bellek.size() > 20000) { vazgec = true; return; }
    kosan.insert(f);
    auto eski_kapsam = std::move(kapsam);
    const bool eski_ust = ust_duzey;
    const int eski_modul = modul;
    const std::string eski_fn = fn_adi, eski_onek = onek;
    kapsam.clear();
    kapsam.push_back(std::move(bag));
    ust_duzey = false;
    modul = it->second.modul;
    fn_adi = f;
    onek = it->second.onek;
    yuru(it->second.d->body.get());
    d.bitti = false;
    kapsam = std::move(eski_kapsam);
    ust_duzey = eski_ust;
    modul = eski_modul;
    fn_adi = eski_fn;
    onek = eski_onek;
    kosan.erase(f);
    bellek[an] = d;
  }
  std::map<std::string, Yerel> bilinmeyen_arg(const std::string &f, bool parametre) {
    std::map<std::string, Yerel> m;
    for (const auto &p : fns[f].d->parameters) {
      Yerel y;
      y.bagli = true;
      y.parametre = parametre;
      m[p.name] = y;
    }
    return m;
  }
  Yerel deger(const ASTNode *n) {  // arguman / baslatici olarak verilen deger
    Yerel y;
    y.bagli = bagli_mi(n);
    y.parametre = bagli_mi(n, true);
    y.fn = fn_degeri(n);
    if (const auto *l = node_as<IntLiteral>(n)) { y.sabit = true; y.sayi = l->value; }
    if (const auto *id = node_as<Identifier>(n)) {
      if (Yerel *o = yerel(id->name)) { y.isci = o->isci; }
      else { auto t = ust_tutamac.find(id->name); if (t != ust_tutamac.end()) y.isci = t->second; }
      const std::string g = global_adi(id->name);
      if (!g.empty() && globals[g].kap) y.global = g;
    }
    if (const auto *c = node_as<FunctionCall>(n))
      if (c->name == "thread_create" && !c->arguments.empty())
        y.isci = fn_degeri(c->arguments[0].get());
    return y;
  }
  void cagir(const std::string &f, const FunctionCall *c, bool alici_basta) {
    const auto &ps = fns[f].d->parameters;
    std::map<std::string, Yerel> bag;
    std::vector<const ASTNode *> a;
    if (alici_basta && c->receiver) a.push_back(c->receiver.get());
    for (const auto &x : c->arguments) a.push_back(x.get());
    for (size_t i = 0; i < ps.size(); i++) {
      Yerel y;
      if (i < a.size() && !(c->argument_names && !c->argument_names->empty())) {
        y = deger(a[i]);
        // Deger tipi (struct) parametre kopyadir.
        if (ps[i].custom_type && !ps[i].custom_type->empty()) y.global.clear();
      } else if (i < a.size()) {
        y.bagli = true;
      } else {  // verilmeyen arguman: varsayilani, yoksa 0
        if (ps[i].default_value) y = deger(ps[i].default_value.get());
        else y.sabit = true;
      }
      bag[ps[i].name] = y;
    }
    gir(f, std::move(bag));
  }

  // Bilinmeyen hedefe cagri: yalniz modul iscisinde, adi verilenler kosar.
  void bilinmeyen_cagri() {
    if (baglam == ANA) return;
    auto it = fns.find(baglam);
    if (it == fns.end() || it->second.modul < 0) return;
    for (const auto &f : adi_verilen) {
      const Durum o = d;
      gir(f, bilinmeyen_arg(f, false));
      d = o;
    }
  }

  // ---- gezici ------------------------------------------------------------
  // ⚠ Atlanan bir dal oradaki erisimi gormez ve denetim SESSIZCE eksik
  // calisir: her cocuk alani gezilmeli.
  void oku_ifade(const ASTNode *n, int satir) {  // kap olarak okuma
    const Kok k = kok(n);
    if (!k.g.empty())
      kaydet(k.g, k.derinlik ? OKU_ELEMAN : OKU, satir, k.bagli);
    // Indeksler ve taban
    while (const auto *a = node_as<ArrayAccess>(n)) { yuru(a->index.get()); n = a->object.get(); }
    if (!node_as<Identifier>(n)) yuru(n);
  }

  void cagri(const FunctionCall *x) {
    const int satir = x->loc.line;
    const std::string &ad = x->name;
    const ASTNode *a0 = x->arguments.empty() ? nullptr : x->arguments[0].get();
    std::string f;
    bool alici_basta = false;
    if (x->receiver) {
      const auto *rid = node_as<Identifier>(x->receiver.get());
      if (rid && !yerel(rid->name) && fns.count(rid->name + "__" + ad)) f = rid->name + "__" + ad;
      else if (rid && fns.count(rid->name + "." + ad)) f = rid->name + "." + ad;
      else { f = fn_bul(ad); alici_basta = true; }
    } else {
      f = fn_bul(ad);
    }
    const bool yerlesik = f.empty() && !yerel(ad);

    if (yerlesik && ad == "thread_create" && a0) {
      for (size_t i = 1; i < x->arguments.size(); i++) yuru(x->arguments[i].get());
      const std::string w = fn_degeri(a0);
      if (!w.empty()) isci_ekle(w, false);
      return;
    }
    if (yerlesik && (ad == "thread_join" || ad == "thread_detach")) {
      const ASTNode *t = a0 ? a0 : x->receiver.get();
      yuru(t);
      if (ad == "thread_detach") { ayir(t); return; }
      const auto *id = node_as<Identifier>(t);
      if (id && !yerel(id->name) && ust_tutamac.count(id->name)) {
        auto it = d.canli.find(ust_tutamac[id->name]);
        if (it != d.canli.end() && it->second.sayi < COK && !it->second.ayrik) {
          if (--it->second.sayi <= 0) d.canli.erase(it);
          return;
        }
      }
      birlestir_thread(t);
      return;
    }
    if (yerlesik && ad == "mutex_lock") { d.kilit.insert(kilit_adi(x)); return; }
    if (yerlesik && ad == "mutex_unlock") { d.kilit.erase(kilit_adi(x)); return; }
    if (yerlesik && ad.rfind("atomic_", 0) == 0 && node_as<Identifier>(a0)) {
      const std::string g = global_adi(node_as<Identifier>(a0)->name);
      for (size_t i = 1; i < x->arguments.size(); i++) yuru(x->arguments[i].get());
      const bool yaz = ad != "atomic_load";
      if (!g.empty()) {
        kaydet(g, yaz ? YAZ : OKU, satir, false, true);
        if (yaz) atomik_yazan[baglam].insert(g);
        if (ad == "atomic_load" || ad == "atomic_cas" || ad == "atomic_xchg") d.alinan.insert(g);
      }
      return;
    }

    static const std::set<std::string> degistiren = {"push", "pop", "sort", "remove_at"};
    if (yerlesik && degistiren.count(ad)) {
      const ASTNode *kap = x->receiver ? x->receiver.get() : a0;
      for (size_t i = x->receiver ? 0 : 1; i < x->arguments.size(); i++) {
        const std::string h = fn_degeri(x->arguments[i].get());
        if (!h.empty()) gir(h, bilinmeyen_arg(h, false));
        else yuru(x->arguments[i].get());
      }
      const Kok k = kok(kap);
      if (k.g.empty()) yuru(kap); else degistir(kap, satir);
      return;
    }
    if (yerlesik && (ad == "len" || ad == "length")) {
      const ASTNode *kap = x->receiver ? x->receiver.get() : a0;
      if (const auto *id = node_as<Identifier>(kap)) {
        kaydet(global_adi(id->name), OKU_BOY, satir);
        return;
      }
    }

    // Genel cagri: once argumanlar.
    auto arg = [&](const ASTNode *n, bool fonksiyona) {
      if (!n) return;
      // Kullanici fonksiyonuna verilen kap: erisim ICERIDE gorulur.
      if (fonksiyona)
        if (const auto *id = node_as<Identifier>(n)) {
          const std::string g = global_adi(id->name);
          if (!g.empty() && globals[g].kap) return;
        }
      yuru(n);
    };
    if (alici_basta || (x->receiver && f.empty())) arg(x->receiver.get(), !f.empty());
    for (const auto &e : x->arguments) arg(e.get(), !f.empty());

    if (x->callee) {
      const std::string h = fn_degeri(x->callee.get());
      if (const auto *l = node_as<LambdaExpr>(x->callee.get())) lambda(l);
      else if (!h.empty()) { gir(h, bilinmeyen_arg(h, false)); }
      else { yuru(x->callee.get()); bilinmeyen_cagri(); }
      return;
    }
    if (!f.empty()) { cagir(f, x, alici_basta); return; }
    if (!yerlesik) { bilinmeyen_cagri(); return; }  // degiskendeki fonksiyon
    // Yerlesige verilen fonksiyon adi (map, filter, call): burada kosar.
    bool kosuldu = false;
    for (const auto &e : x->arguments) {
      const std::string h = fn_degeri(e.get());
      if (h.empty() || (node_as<StringLiteral>(e.get()) && ad != "call")) continue;
      gir(h, bilinmeyen_arg(h, false));
      kosuldu = true;
    }
    if (ad == "call" && !kosuldu) bilinmeyen_cagri();
  }

  void lambda(const LambdaExpr *l) {
    kapsam.emplace_back();
    for (const auto &p : l->parameters) { Yerel y; y.bagli = true; kapsam.back()[p.name] = y; }
    const bool eski = ust_duzey;
    ust_duzey = false;
    const Durum o = d;
    yuru(l->body.get());
    d = o;
    ust_duzey = eski;
    kapsam.pop_back();
  }

  void ata(const std::string &ad, const ASTNode *deger_n, int satir) {
    if (Yerel *y = yerel(ad)) {
      Yerel v = deger(deger_n);
      y->bagli = y->bagli || v.bagli;
      y->parametre = y->parametre || v.parametre;
      y->fn = v.fn;
      y->sabit = false;
      y->isci = v.isci;
      y->global = v.global;
      return;
    }
    if (const auto *c = node_as<FunctionCall>(deger_n))
      if (c->name == "thread_create" && !c->arguments.empty())
        ust_tutamac[ad] = fn_degeri(c->arguments[0].get());
    if (globals.count(ad)) kaydet(ad, YAZ, satir);
  }

  // `if (workers > 1)`, workers sabit arguman: 1 dogru, 0 yanlis, -1 bilinmiyor.
  int kosul_sabiti(const ASTNode *n) {
    const auto *b = node_as<BinaryOp>(n);
    const auto *i = b ? node_as<Identifier>(b->left.get()) : nullptr;
    const auto *l = b ? node_as<IntLiteral>(b->right.get()) : nullptr;
    Yerel *y = i && l ? yerel(i->name) : nullptr;
    if (!y || !y->sabit) return -1;
    switch (b->op) {
    case TOKEN_LESS: return y->sayi < l->value;
    case TOKEN_LESS_EQUAL: return y->sayi <= l->value;
    case TOKEN_GREATER: return y->sayi > l->value;
    case TOKEN_GREATER_EQUAL: return y->sayi >= l->value;
    case TOKEN_EQUAL: return y->sayi == l->value;
    case TOKEN_NOT_EQUAL: return y->sayi != l->value;
    default: return -1;
    }
  }
  void dal(const ASTNode *kosul, const ASTNode *a, const ASTNode *b) {
    yuru(kosul);
    if (const int s = kosul_sabiti(kosul); s >= 0) { yuru(s ? a : b); return; }
    const bool bg = bagli_mi(kosul, true);
    if (bg) kosullu++;
    const Durum bas = d;
    yuru(a);
    Durum son = d;
    d = bas;
    yuru(b);
    son.birlestir(d);
    d = son;
    if (bg) kosullu--;
  }

  // `for (int w = 1; w < G; ..)`, G global'i sabit <= 1: varsayilan ayarda hic
  // donmez (wings'in ek isleme dongusu) — icindeki thread'ler sayilmaz.
  bool hic_donmez(const ForLoop *f) {
    const auto *v = node_as<VariableDecl>(f->init.get());
    const auto *b = node_as<BinaryOp>(f->condition.get());
    if (!v || !b || b->op != TOKEN_LESS) return false;
    const auto *bas = node_as<IntLiteral>(v->initializer.get());
    const auto *i = node_as<Identifier>(b->left.get());
    const auto *g = node_as<Identifier>(b->right.get());
    if (!bas || !i || !g || i->name != v->name || yerel(g->name)) return false;
    auto it = globals.find(g->name);
    return it != globals.end() && it->second.sabit_int && bas->value >= it->second.int_deger;
  }

  template <typename Govde> void dongu(Govde govde) {
    // Iki tur: ikinci turda ilk turun actigi isciler canli gorunur. Dongu en az
    // bir kez doner sayilir: `for (..) thread_join(ts[i])` iscileri bitirir.
    for (int tur = 0; tur < 2; tur++) {
      const Durum bas = d;
      govde();
      const bool bitti = d.bitti;
      const auto canli = d.canli;
      d.birlestir(bas);
      if (!bitti) d.canli = canli;
      d.bitti = false;
    }
  }

  static bool sayi_tipi(DataType t) {
    return t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL || t == TYPE_STRING;
  }

  void yuru(const ASTNode *n) {
    if (!n || vazgec || d.bitti) return;
    if (++adim > 3000000) { vazgec = true; return; }

    if (const auto *x = node_as<Identifier>(n)) {
      if (!fn_bul(x->name).empty() && !globals.count(x->name)) return;
      kaydet(global_adi(x->name), OKU, x->loc.line);
      return;
    }
    if (const auto *x = node_as<BinaryOp>(n)) { yuru(x->left.get()); yuru(x->right.get()); return; }
    if (const auto *x = node_as<TernaryOp>(n)) {
      dal(x->condition.get(), x->then_branch.get(), x->else_branch.get());
      return;
    }
    if (const auto *x = node_as<UnaryOp>(n)) { yuru(x->operand.get()); return; }
    if (const auto *x = node_as<ArrayLiteral>(n)) { for (auto &e : x->elements) yuru(e.get()); return; }
    if (const auto *x = node_as<ObjectLiteral>(n)) { for (auto &f : x->fields) yuru(f.second.get()); return; }
    if (const auto *x = node_as<ArrayAccess>(n)) { oku_ifade(n, x->loc.line); return; }
    if (const auto *x = node_as<FunctionCall>(n)) { cagri(x); return; }

    if (const auto *x = node_as<VariableDecl>(n)) {
      yuru(x->initializer.get());
      if (ust_duzey && kapsam.empty()) {
        if (x->initializer) ata(x->name, x->initializer.get(), x->loc.line);
        return;
      }
      Yerel y;
      if (x->initializer) y = deger(x->initializer.get());
      y.sabit = false;  // donguyle degisebilir; yalniz parametre sabit sayilir
      if (sayi_tipi(x->data_type) || (x->custom_type && !x->custom_type->empty())) y.global.clear();
      // `json a = g["x"]` / `array a = g[i]`: ic kabin takma adi.
      const bool kap_tipi = x->data_type == TYPE_JSON || (x->data_type >= TYPE_ARRAY &&
                                                          x->data_type <= TYPE_ARRAY_JSON);
      if (kap_tipi && node_as<ArrayAccess>(x->initializer.get())) {
        const Kok k = kok(x->initializer.get());
        if (!k.g.empty() && !k.bagli) y.global = k.g;
      }
      if (kapsam.empty()) kapsam.emplace_back();
      kapsam.back()[x->name] = y;
      return;
    }
    // Basit hedef `name` alaninda, karmasik hedef `target`ta; ikisi birden
    // dolu olmaz.
    if (const auto *x = node_as<Assignment>(n)) {
      yuru(x->value.get());
      if (!x->name.empty()) { ata(x->name, x->value.get(), x->loc.line); return; }
      hedef_indeksleri(x->target.get());
      yaz_hedef(x->target.get(), x->loc.line);
      return;
    }
    if (const auto *x = node_as<CompoundAssign>(n)) {
      yuru(x->value.get());
      artir(x->name, x->target.get(), x->loc.line);
      return;
    }
    if (const auto *x = node_as<IncrementOp>(n)) { artir(x->name, x->target.get(), x->loc.line); return; }
    if (const auto *x = node_as<DecrementOp>(n)) { artir(x->name, x->target.get(), x->loc.line); return; }
    if (const auto *x = node_as<LambdaExpr>(n)) { lambda(x); return; }
    if (const auto *x = node_as<MatchExpr>(n)) {
      yuru(x->subject.get());
      const Durum bas = d;
      Durum son = d;
      for (auto &a : x->arms) {
        d = bas;
        kapsam.emplace_back();
        desen(a.pattern.get());
        yuru(a.body.get());
        kapsam.pop_back();
        son.birlestir(d);
      }
      d = son;
      return;
    }
    if (const auto *x = node_as<IfStatement>(n)) {
      dal(x->condition.get(), x->then_branch.get(), x->else_branch.get());
      return;
    }
    if (const auto *x = node_as<WhileLoop>(n)) {
      dongu([&] { yuru(x->condition.get()); yuru(x->body.get()); });
      return;
    }
    if (const auto *x = node_as<ForLoop>(n)) {
      if (hic_donmez(x)) return;
      kapsam.emplace_back();
      yuru(x->init.get());
      dongu([&] { yuru(x->condition.get()); yuru(x->body.get()); d.bitti = false; yuru(x->increment.get()); });
      kapsam.pop_back();
      return;
    }
    if (const auto *x = node_as<ForInLoop>(n)) {
      yuru(x->iterable.get());
      kapsam.emplace_back();
      Yerel y;
      y.bagli = bagli_mi(x->iterable.get());
      kapsam.back()[x->variable] = y;
      dongu([&] { yuru(x->body.get()); });
      kapsam.pop_back();
      return;
    }
    if (const auto *x = node_as<ReturnStatement>(n)) { yuru(x->value.get()); d.bitti = true; return; }
    if (node_as<BreakStatement>(n) || node_as<ContinueStatement>(n)) { d.bitti = true; return; }
    if (const auto *x = node_as<Block>(n)) {
      kapsam.emplace_back();
      for (auto &s : x->statements) deyim(s.get());
      kapsam.pop_back();
      return;
    }
    if (const auto *x = node_as<Program>(n)) { for (auto &s : x->statements) deyim(s.get()); return; }
    if (const auto *x = node_as<TryCatch>(n)) {
      const Durum bas = d;
      yuru(x->try_block.get());
      const Durum son = d;
      d.bitti = false;
      d.birlestir(bas);
      kapsam.emplace_back();
      if (!x->catch_var.empty()) kapsam.back()[x->catch_var] = Yerel();
      yuru(x->catch_block.get());
      kapsam.pop_back();
      d.birlestir(son);
      const bool bitti = d.bitti;
      d.bitti = false;
      yuru(x->finally_block.get());
      d.bitti = d.bitti || bitti;
      return;
    }
    if (const auto *x = node_as<ThrowStatement>(n)) { yuru(x->expression.get()); d.bitti = true; return; }
    // Ic fonksiyon bildirimi, tip bildirimi, yaprak dugumler: erisim yok.
  }

  // Deyim olarak `thread_create(w, 0);`: tutamac atildi, kimse beklemez.
  void deyim(const ASTNode *s) {
    if (!s) return;
    if (const auto *c = node_as<FunctionCall>(s))
      if (c->name == "thread_create" && fn_bul("thread_create").empty() && !c->arguments.empty()) {
        yuru(s);
        const std::string w = fn_degeri(c->arguments[0].get());
        auto it = d.canli.find(w);
        if (it != d.canli.end()) it->second.ayrik = true;
        return;
      }
    // Ust duzeyde ic icelik: blok kapsami yerel dogurur.
    yuru(s);
  }
  void desen(const ASTNode *p) {  // match deseninin bagladigi adlar yereldir
    if (const auto *id = node_as<Identifier>(p)) { kapsam.back()[id->name] = Yerel(); return; }
    if (const auto *o = node_as<ObjectLiteral>(p)) {
      for (auto &f : o->fields) {
        if (node_as<Identifier>(f.second.get()) || node_as<ObjectLiteral>(f.second.get())) desen(f.second.get());
        else kapsam.back()[f.first] = Yerel();
      }
      return;
    }
    if (const auto *c = node_as<FunctionCall>(p)) for (auto &a : c->arguments) desen(a.get());
  }
  void hedef_indeksleri(const ASTNode *t) {
    while (const auto *a = node_as<ArrayAccess>(t)) { yuru(a->index.get()); t = a->object.get(); }
    if (!node_as<Identifier>(t)) yuru(t);
  }
  void artir(const std::string &ad, const ASTNode *hedef, int satir) {
    if (!ad.empty()) {
      if (Yerel *y = yerel(ad)) { y->sabit = false; return; }
      if (globals.count(ad)) { kaydet(ad, OKU, satir); kaydet(ad, YAZ, satir); }
      return;
    }
    oku_ifade(hedef, satir);
    yaz_hedef(hedef, satir);
  }

  // ---- hazirlik ----------------------------------------------------------
  void topla(const Program *p, int m, const std::string &takma) {
    for (const auto &st : p->statements) {
      if (const auto *v = node_as<VariableDecl>(st.get())) {
        // wings: kodgen bu ikisini thread basina ayirir (global_needs_tls),
        // sayaclari atomik artirir (global_needs_atomic_rmw).
        if (v->is_thread_local || globals.count(v->name) || v->name == "_request" ||
            v->name == "_wings_deps" || v->name.rfind("_wings_requests_", 0) == 0)
          continue;
        Global g;
        g.ana_dosya = m < 0;
        const ASTNode *i = v->initializer.get();
        g.nesne = node_as<ObjectLiteral>(i) != nullptr;
        g.kap = !(v->custom_type && !v->custom_type->empty()) &&
                (v->data_type == TYPE_JSON ||
                 (v->data_type >= TYPE_ARRAY && v->data_type <= TYPE_ARRAY_JSON) ||
                 node_as<ArrayLiteral>(i) || g.nesne);
        if (const auto *l = node_as<IntLiteral>(i)) { g.sabit_int = true; g.int_deger = l->value; }
        globals[v->name] = g;
      } else if (const auto *f = node_as<FunctionDecl>(st.get())) {
        Fn k;
        k.d = f;
        k.modul = m;
        if (!takma.empty() && f->name.find('.') == std::string::npos) k.onek = takma + "__";
        fns.emplace(k.onek + f->name, k);
      }
    }
  }
};

// Alt agacta thread_create var mi (yoksa denetim hic kosmaz)?
bool thread_acar(const ASTNode *n);
bool herhangi(const std::vector<std::unique_ptr<ASTNode>> &v) {
  for (const auto &x : v) if (thread_acar(x.get())) return true;
  return false;
}
bool thread_acar(const ASTNode *n) {
  if (!n) return false;
  if (const auto *x = node_as<FunctionCall>(n))
    return x->name == "thread_create" || herhangi(x->arguments) || thread_acar(x->receiver.get()) ||
           thread_acar(x->callee.get());
  if (const auto *x = node_as<BinaryOp>(n)) return thread_acar(x->left.get()) || thread_acar(x->right.get());
  if (const auto *x = node_as<TernaryOp>(n))
    return thread_acar(x->condition.get()) || thread_acar(x->then_branch.get()) || thread_acar(x->else_branch.get());
  if (const auto *x = node_as<UnaryOp>(n)) return thread_acar(x->operand.get());
  if (const auto *x = node_as<ArrayLiteral>(n)) return herhangi(x->elements);
  if (const auto *x = node_as<ObjectLiteral>(n)) {
    for (const auto &f : x->fields) if (thread_acar(f.second.get())) return true;
    return false;
  }
  if (const auto *x = node_as<ArrayAccess>(n)) return thread_acar(x->object.get()) || thread_acar(x->index.get());
  if (const auto *x = node_as<VariableDecl>(n)) return thread_acar(x->initializer.get());
  if (const auto *x = node_as<Assignment>(n)) return thread_acar(x->target.get()) || thread_acar(x->value.get());
  if (const auto *x = node_as<CompoundAssign>(n)) return thread_acar(x->target.get()) || thread_acar(x->value.get());
  if (const auto *x = node_as<FunctionDecl>(n)) return thread_acar(x->body.get());
  if (const auto *x = node_as<LambdaExpr>(n)) return thread_acar(x->body.get());
  if (const auto *x = node_as<MatchExpr>(n)) {
    for (const auto &a : x->arms) if (thread_acar(a.body.get())) return true;
    return thread_acar(x->subject.get());
  }
  if (const auto *x = node_as<IfStatement>(n))
    return thread_acar(x->condition.get()) || thread_acar(x->then_branch.get()) || thread_acar(x->else_branch.get());
  if (const auto *x = node_as<WhileLoop>(n)) return thread_acar(x->condition.get()) || thread_acar(x->body.get());
  if (const auto *x = node_as<ForLoop>(n))
    return thread_acar(x->init.get()) || thread_acar(x->condition.get()) || thread_acar(x->increment.get()) ||
           thread_acar(x->body.get());
  if (const auto *x = node_as<ForInLoop>(n)) return thread_acar(x->iterable.get()) || thread_acar(x->body.get());
  if (const auto *x = node_as<ReturnStatement>(n)) return thread_acar(x->value.get());
  if (const auto *x = node_as<ThrowStatement>(n)) return thread_acar(x->expression.get());
  if (const auto *x = node_as<Block>(n)) return herhangi(x->statements);
  if (const auto *x = node_as<Program>(n)) return herhangi(x->statements);
  if (const auto *x = node_as<TryCatch>(n))
    return thread_acar(x->try_block.get()) || thread_acar(x->catch_block.get()) || thread_acar(x->finally_block.get());
  return false;
}

// Ana dosyada arguman/deger olarak adi gecen fonksiyonlar (isleyici kaydi).
struct AdToplayici {
  const std::map<std::string, Fn> &fns;
  std::set<std::string> &out;
  void ekle(const ASTNode *n) {
    std::string ad;
    if (const auto *i = node_as<Identifier>(n)) ad = i->name;
    else if (const auto *s = node_as<StringLiteral>(n)) ad = s->value;
    auto it = fns.find(ad);
    if (it != fns.end() && it->second.modul < 0) out.insert(ad);
  }
  void gez(const ASTNode *n) {
    if (!n) return;
    if (const auto *x = node_as<FunctionCall>(n)) {
      if (x->name != "thread_create")
        for (const auto &a : x->arguments) { ekle(a.get()); gez(a.get()); }
      return;
    }
    if (const auto *x = node_as<Block>(n)) { for (const auto &s : x->statements) gez(s.get()); return; }
    if (const auto *x = node_as<IfStatement>(n)) { gez(x->then_branch.get()); gez(x->else_branch.get()); return; }
    if (const auto *x = node_as<FunctionDecl>(n)) { gez(x->body.get()); return; }
    if (const auto *x = node_as<ArrayLiteral>(n)) { for (const auto &s : x->elements) { ekle(s.get()); gez(s.get()); } return; }
    if (const auto *x = node_as<VariableDecl>(n)) { gez(x->initializer.get()); return; }
  }
};

bool yazar(Tur t) { return t == YAZ || t == YAZ_ELEMAN; }

bool kilit_ortak(const Erisim &a, const Erisim &b) {
  if (a.kilit.empty() || b.kilit.empty()) return false;
  if (a.kilit.count(HER_KILIT) || b.kilit.count(HER_KILIT)) return true;
  for (const auto &k : a.kilit) if (b.kilit.count(k)) return true;
  return false;
}

} // namespace

int thread_lint_run(const ASTNode *program, const std::string &source_path,
                    bool warning_mode, const std::vector<LintModul> &moduller) {
  const auto *prog = program ? std::get_if<Program>(&program->value) : nullptr;
  if (!prog) return 0;
  bool var = thread_acar(program);
  for (const auto &m : moduller) var = var || thread_acar(m.ast);
  if (!var) return 0;

  Denetim dn;
  dn.topla(prog, -1, "");  // once ana dosya: yerel tanim kazanir
  for (size_t i = 0; i < moduller.size(); i++) {
    dn.modul_yolu.push_back(moduller[i].yol);
    if (const auto *p = node_as<Program>(moduller[i].ast)) dn.topla(p, (int)i, moduller[i].takma);
  }
  if (dn.globals.empty()) return 0;
  {
    AdToplayici t{dn.fns, dn.adi_verilen};
    for (const auto &st : prog->statements) t.gez(st.get());
  }

  // Ana akis: moduller (ice aktarma sirasi), sonra ana dosya.
  dn.ust_duzey = true;
  for (size_t i = 0; i < moduller.size(); i++) {
    dn.modul = (int)i;
    dn.onek = moduller[i].takma.empty() ? "" : moduller[i].takma + "__";
    dn.yuru(moduller[i].ast);
    dn.d.bitti = false;
  }
  dn.modul = -1;
  dn.onek.clear();
  dn.yuru(program);
  // Isciler: her biri kendi baglaminda, kilitsiz baslar.
  dn.ust_duzey = false;
  for (size_t i = 0; i < dn.isci_kuyruk.size(); i++) {
    const std::string w = dn.isci_kuyruk[i];
    dn.baglam = w;
    dn.kapsam.clear();
    dn.kosullu = 0;
    dn.d = Durum();
    // Modulun iscisi sira numarasi degil soket alir: `if (<param>)` onda bolusum degil.
    dn.gir(w, dn.bilinmeyen_arg(w, dn.fns[w].modul < 0));
  }
  if (getenv("TULPAR_LINT_DEBUG")) {
    fprintf(stderr, "[lint] adim=%ld bellek=%zu vazgec=%d\n", dn.adim, dn.bellek.size(), dn.vazgec);
    for (const auto &w : dn.isci_kuyruk)
      fprintf(stderr, "[lint] isci %s%s\n", w.c_str(), dn.coklu.count(w) ? " (coklu)" : "");
    for (const auto &kv : dn.erisim)
      for (const auto &e : kv.second)
        fprintf(stderr, "[lint] %s: %s tur=%d satir=%d fn=%s kilit=%zu%s%s%s\n", kv.first.c_str(),
                e.baglam.empty() ? "ana" : e.baglam.c_str(), e.tur, e.satir, e.fn.c_str(),
                e.kilit.size(), e.bagli ? " bagli" : "", e.kosullu ? " kosullu" : "",
                e.atomik ? " atomik" : "");
  }
  if (dn.vazgec) return 0;

  // Isci icinde acilan isci, onu acanla birlikte canli olanlarla da canlidir.
  std::map<std::string, std::set<std::string>> acan;  // isci -> actiklari
  for (const auto &kv : dn.erisim)
    for (const auto &e : kv.second)
      if (!e.baglam.empty())
        for (const auto &c : e.canli) acan[e.baglam].insert(c);

  const bool hepsi = getenv("TULPAR_LINT_HEPSI") != nullptr;
  auto canli_mi = [&](const Erisim &a, const std::string &w) {  // a surerken w kosuyor mu
    if (a.canli.count(w)) return true;
    for (const auto &c : a.canli) { auto it = acan.find(c); if (it != acan.end() && it->second.count(w)) return true; }
    return false;
  };
  auto bayrakla = [&](const Erisim &a, const Erisim &b) {
    // a, b'nin baglaminin atomik yazdigi bir bayragi okuduktan sonra mi?
    auto it = dn.atomik_yazan.find(b.baglam);
    if (it == dn.atomik_yazan.end()) return false;
    for (const auto &g : a.alinan) if (it->second.count(g)) return true;
    return false;
  };
  auto yaris = [&](const Erisim &a, const Erisim &b) -> bool {  // a yaziyor
    if (a.baglam == ANA && b.baglam == ANA) return false;
    const bool ayni = a.baglam == b.baglam;
    if (ayni && !dn.coklu.count(a.baglam)) return false;
    if (!ayni) {
      const bool es = a.baglam == ANA   ? canli_mi(a, b.baglam)
                      : b.baglam == ANA ? canli_mi(b, a.baglam)
                                        : (dn.birlikte.count(a.baglam) &&
                                           dn.birlikte.at(a.baglam).count(b.baglam)) ||
                                              canli_mi(a, b.baglam) || canli_mi(b, a.baglam);
      if (!es) return false;
    }
    if (b.atomik && (a.atomik || b.tur == OKU)) return false;  // atomik okuma senkronize
    if (kilit_ortak(a, b) || bayrakla(a, b) || bayrakla(b, a)) return false;
    if (ayni && (a.kosullu || b.kosullu)) return false;
    if (a.tur == YAZ_ELEMAN) {
      if (b.tur == OKU_BOY) return false;
      if (b.tur == YAZ_ELEMAN || ayni || b.baglam != ANA) return !a.bagli && !b.bagli;
      if (a.baglam == ANA) return !a.bagli && !b.bagli;
    }
    return true;
  };

  int found = 0;
  for (const auto &kv : dn.erisim) {
    const std::string &g = kv.first;
    const auto &l = kv.second;
    const Erisim *ya = nullptr, *ot = nullptr;
    int puan = -1;
    for (const auto &a : l) {
      if (!yazar(a.tur)) continue;
      for (const auto &b : l) {
        if (!yaris(a, b)) continue;
        if (!hepsi && !dn.globals[g].ana_dosya && a.modul >= 0 && b.modul >= 0) continue;
        // En anlasilir cifti goster: isci yazar, ana akis okur.
        int p = 0;
        if (a.baglam != ANA && b.baglam == ANA && !yazar(b.tur)) p = 8;
        if (b.modul < 0) p += 2;
        if (a.modul < 0) p += 1;
        if (&a != &b) p += 1;
        if (p > puan) { puan = p; ya = &a; ot = &b; }
      }
    }
    if (!ya) continue;
    const Erisim *yer = ot->modul < 0 || ya->modul >= 0 ? ot : ya;  // tani satiri
    const std::string yol = yer->modul >= 0 ? dn.modul_yolu[yer->modul]
                            : source_path.empty() ? "<kaynak>" : source_path;
    char b[1024];
    if (ya->baglam != ANA && ot->baglam == ANA && !yazar(ot->tur)) {
      snprintf(b, sizeof b,
               tulpar::i18n::tr_en(
                   "'%s' thread iscisi '%s' icinde YAZILIYOR (satir %d) ama burada "
                   "senkronizasyonsuz OKUNUYOR: yazma bu okumaya hic gorunmeyebilir, bekleme "
                   "dongusu sonsuza kadar donebilir. `mutex_*` ile koru ya da sonucu "
                   "`thread_join` ile al",
                   "'%s' is WRITTEN in thread worker '%s' (line %d) but READ here without "
                   "synchronisation: the write may never become visible to this read, so a "
                   "spin-wait can loop forever. Guard it with `mutex_*` or take the result via "
                   "`thread_join`"),
               g.c_str(), ya->baglam.c_str(), ya->satir);
    } else {
      auto kim = [&](const Erisim &e) {
        if (e.baglam == ANA) return std::string(tulpar::i18n::tr_en("ana akis", "the main thread"));
        return std::string(tulpar::i18n::tr_en("isci '", "worker '")) + e.baglam + "'";
      };
      const bool ayni = ya->baglam == ot->baglam;
      snprintf(b, sizeof b,
               tulpar::i18n::tr_en(
                   "VERI YARISI: '%s' global'ini %s yaziyor (satir %d), ayni anda %s%s %s (satir "
                   "%d) ve ortak bir mutex yok. `mutex_*` ile koru, sayacta `atomic_*` kullan ya "
                   "da sonucu `thread_join` ile al",
                   "DATA RACE: global '%s' is written by %s (line %d) while %s%s %s it (line %d) "
                   "with no mutex in common. Guard it with `mutex_*`, use `atomic_*` for a "
                   "counter, or take the result via `thread_join`"),
               g.c_str(), kim(*ya).c_str(), ya->satir,
               ayni ? tulpar::i18n::tr_en("baska bir kopyasi, ", "another copy of ") : "",
               kim(*ot).c_str(),
               yazar(ot->tur) ? tulpar::i18n::tr_en("yaziyor", "writes")
                              : tulpar::i18n::tr_en("okuyor", "reads"),
               ot->satir);
    }
    if (tulpar::diag_sink_active())
      tulpar::diag_sink_push(yer->modul < 0 ? yer->satir : 1, 1, 0, "typecheck", b, nullptr);
    else if (warning_mode)
      fprintf(stderr, "[typecheck] %s:%d: %s\n", yol.c_str(), yer->satir, b);
    else
      fprintf(stderr, tulpar::i18n::tr_en("Tip Hatasi: %s (satir %d)\n", "Type Error: %s (line %d)\n"),
              b, yer->satir);
    found++;
  }
  return found;
}

} // namespace tulpar
