// Kilitsiz veri yarisi BELLEGI bozamasin: uretilen satir ici erisimlerin payi.
// Calisma zamaninin payi ve kurallar: runtime_bindings.cpp "PAYLASILAN KAPLAR".
//
//   1. Kutulu deger (struct.VMValue, 16 bayt) global'den ya da kap tamponundan
//      TEK komutla okunur/yazilir (volatile <2 x i64>: x86 movups, arm64 ldr/str
//      q). O3 yoksa etiketi ve yuku ayri ayri yukler; araya giren bir yazar
//      `int` yukunu isaretci etiketiyle eslestirir ve program o adrese gider.
//      Fonksiyonun kendi yerelleri (alloca), parametreleri ve thread_local
//      global'ler paylasilmaz: onlara dokunulmaz.
//   2. Kap basligi (uzunluk, tampon isaretcisi) acquire ile ve UZUNLUK ONCE
//      okunur: tampon hicbir zaman okunan uzunluktan kisa olamaz.
//   3. Paylasilan yere yazmadan once release: nesne isaretcisinden once govdesi
//      gorunur (arm64). Ilk kullanimda doldurulan dizgi sabiti yuvalari da:
//      yazma release, okuma unordered (dongu disina alinabilir; arm64'te
//      adres bagimliligi sirayi saglar).
//
// thread_create kullanmayan programin IR'i degismez.

#include "llvm_paylasim.hpp"
#include <llvm/Analysis/ValueTracking.h>
#include <llvm/IR/Dominators.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Operator.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace llvm;

static bool ad_on(const Type *t, const char *on) {
  const auto *s = dyn_cast<StructType>(t);
  return s && s->hasName() && s->getName().starts_with(on);
}
static bool deger_tipi(const Type *t) {
  const auto *s = dyn_cast<StructType>(t);
  return s && s->hasName() && s->getName().starts_with("struct.VMValue") &&
         s->getNumElements() == 3 && s->getElementType(0)->isIntegerTy(32) &&
         s->getElementType(1)->isIntegerTy(32) && s->getElementType(2)->isIntegerTy(64);
}
// Baska bir thread bu adresi gorebilir mi?
static bool paylasilir(const Value *p) {
  const Value *o = getUnderlyingObject(p, 0);
  if (isa<AllocaInst>(o) || isa<Argument>(o)) return false;
  if (const auto *g = dyn_cast<GlobalVariable>(o)) return !g->isThreadLocal() && !g->isConstant();
  return true;
}
// `p`, bir kap basligi alaninin adresi mi? Alan numarasi, degilse -1.
static int kap_alani(const Value *p) {
  const auto *g = dyn_cast<GEPOperator>(p);
  if (!g || g->getNumIndices() != 2) return -1;
  const Type *t = g->getSourceElementType();
  if (!ad_on(t, "struct.ObjArray") && !ad_on(t, "struct.ObjStructArray") &&
      !ad_on(t, "struct.ObjObject"))
    return -1;
  const auto *c = dyn_cast<ConstantInt>(g->getOperand(2));
  return c ? (int)c->getZExtValue() : -1;
}

// Isaretci tutan, thread'lerin ortak global'i (dizgi sabiti yuvasi gibi).
static bool ortak_isaretci(const Type *t, const Value *p) {
  const auto *g = dyn_cast<GlobalVariable>(p);
  return g && t->isPointerTy() && !g->isThreadLocal() && !g->isConstant();
}

static void fonksiyon_isle(Function &f) {
  std::vector<LoadInst *> oku;
  std::vector<StoreInst *> yaz;
  std::vector<LoadInst *> baslik;
  for (Instruction &i : instructions(f)) {
    if (auto *l = dyn_cast<LoadInst>(&i)) {
      if (l->isAtomic()) continue;
      if (deger_tipi(l->getType())) {
        if (paylasilir(l->getPointerOperand())) oku.push_back(l);
      } else if ((l->getType()->isPointerTy() || l->getType()->isIntegerTy(32)) &&
                 kap_alani(l->getPointerOperand()) >= 0 && paylasilir(l->getPointerOperand())) {
        baslik.push_back(l);
      } else if (ortak_isaretci(l->getType(), l->getPointerOperand())) {
        l->setAtomic(AtomicOrdering::Unordered);
      }
    } else if (auto *s = dyn_cast<StoreInst>(&i)) {
      if (!s->isAtomic() && deger_tipi(s->getValueOperand()->getType()) &&
          paylasilir(s->getPointerOperand()))
        yaz.push_back(s);
      else if (!s->isAtomic() &&
               ortak_isaretci(s->getValueOperand()->getType(), s->getPointerOperand()))
        s->setAtomic(AtomicOrdering::Release);
    }
  }
  LLVMContext &c = f.getContext();
  Type *i64 = Type::getInt64Ty(c), *i32 = Type::getInt32Ty(c);
  Type *v2 = FixedVectorType::get(i64, 2);
  for (LoadInst *l : oku) {
    IRBuilder<> b(l);
    Value *v = b.CreateAlignedLoad(v2, l->getPointerOperand(), Align(8), /*isVolatile=*/true);
    Value *bas = b.CreateExtractElement(v, (uint64_t)0);
    Value *r = PoisonValue::get(l->getType());
    r = b.CreateInsertValue(r, b.CreateTrunc(bas, i32), 0);
    r = b.CreateInsertValue(r, b.getInt32(0), 1);
    r = b.CreateInsertValue(r, b.CreateExtractElement(v, (uint64_t)1), 2);
    l->replaceAllUsesWith(r);
    l->eraseFromParent();
  }
  for (StoreInst *s : yaz) {
    IRBuilder<> b(s);
    Value *x = s->getValueOperand();
    Value *v = PoisonValue::get(v2);
    v = b.CreateInsertElement(v, b.CreateZExt(b.CreateExtractValue(x, 0), i64), (uint64_t)0);
    v = b.CreateInsertElement(v, b.CreateExtractValue(x, 2), (uint64_t)1);
    b.CreateFence(AtomicOrdering::Release);
    b.CreateAlignedStore(v, s->getPointerOperand(), Align(8), /*isVolatile=*/true);
    s->eraseFromParent();
  }
  for (LoadInst *l : baslik) {
    // Uzunluk ayni blokta tampondan SONRA okunuyorsa one al.
    auto *g = dyn_cast<GetElementPtrInst>(l->getPointerOperand());
    if (g && l->getType()->isIntegerTy(32) && g->getParent() == l->getParent())
      for (Instruction &i : *l->getParent()) {
        if (&i == l) break;
        auto *o = dyn_cast<LoadInst>(&i);
        if (!o || !o->getType()->isPointerTy()) continue;
        const auto *og = dyn_cast<GEPOperator>(o->getPointerOperand());
        if (!og || og->getSourceElementType() != g->getSourceElementType() ||
            og->getPointerOperand() != g->getPointerOperand())
          continue;
        if (o->comesBefore(g)) g->moveBefore(*i.getParent(), i.getIterator());
        l->moveBefore(*i.getParent(), i.getIterator());
        break;
      }
    l->setAtomic(AtomicOrdering::Acquire);
    l->setAlignment(std::max(l->getAlign(), l->getType()->isPointerTy()
                                                ? f.getParent()->getDataLayout().getPointerABIAlignment(0)
                                                : Align(4)));
  }
}

// KURAL 2'NIN DENETIMI (TULPAR_PAYLASIM_DENETLE=1, tests/yaris_bellek.sh):
// eleman adresi kurulan her tampon isaretcisinden once, ayni kabin uzunlugu
// okunmus olmali (baskin blokta). Yeni bir satir ici yol sirayi bozarsa adi
// basilir (thread acmayan programda da). Donus: bulunan sayi.
static const Value *kok_nesne(const Value *p) {
  for (;;) {
    if (const auto *c = dyn_cast<CastInst>(p)) p = c->getOperand(0);
    else if (const auto *e = dyn_cast<ExtractValueInst>(p)) p = e->getAggregateOperand();
    else return p;
  }
}
static int sira_denetle(Function &f) {
  struct Yuk { LoadInst *l; const Value *o; };
  std::vector<Yuk> tampon, uzunluk;
  for (Instruction &i : instructions(f)) {
    auto *l = dyn_cast<LoadInst>(&i);
    const int a = l ? kap_alani(l->getPointerOperand()) : -1;
    if (a < 0 || !paylasilir(l->getPointerOperand())) continue;
    const auto *g = cast<GEPOperator>(l->getPointerOperand());
    const Type *t = g->getSourceElementType();
    const Value *o = kok_nesne(g->getPointerOperand());
    const bool dizi = ad_on(t, "struct.ObjArray"), sd = ad_on(t, "struct.ObjStructArray");
    if (a == (dizi ? 2 : sd ? 6 : 1)) uzunluk.push_back({l, o});
    if (dizi ? a != 4 && a != 5 : sd ? a != 9 : a != 3 && a != 4) continue;
    bool eleman = false;
    for (const User *u : l->users()) eleman |= !isa<ICmpInst>(u);
    // Yeni kurulmus nesne (map sonucu) baska thread'e gorunmez.
    if (eleman && !isa<CallInst>(o)) tampon.push_back({l, o});
  }
  if (tampon.empty()) return 0;
  DominatorTree dt(f);
  int n = 0;
  for (const Yuk &b : tampon) {
    bool var = false;
    for (const Yuk &u : uzunluk) var |= u.o == b.o && dt.dominates(u.l, b.l);
    if (var) continue;
    n++;
    fprintf(stderr, "[paylasim] %s: '%s' tamponu uzunluktan once okunuyor (blok %s)\n",
            f.getName().str().c_str(), b.l->getName().str().c_str(),
            b.l->getParent()->getName().str().c_str());
  }
  return n;
}

void tulpar_paylasim_isle(LLVMModuleRef mod) {
  Module &m = *unwrap(mod);
  const Function *ac = m.getFunction("aot_thread_create");
  const char *den = getenv("TULPAR_PAYLASIM_DENETLE");
  const bool denetle = den != nullptr;
  if ((!ac || ac->use_empty()) && !denetle) return;
  if (const char *e = getenv("TULPAR_NO_PAYLASIM"); e && *e && *e != '0') return;
  // `ham`: pozitif kontrol, sira duzeltilmeden denetlenir (ihlal bulmali).
  if (!denetle || strcmp(den, "ham") != 0)
    for (Function &f : m)
      if (!f.isDeclaration()) fonksiyon_isle(f);
  if (denetle) {
    int n = 0;
    for (Function &f : m)
      if (!f.isDeclaration()) n += sira_denetle(f);
    fprintf(stderr, "[paylasim] %d ihlal\n", n);
  }
  // 16 bayta hizali global tek komutla atomik okunur/yazilir.
  for (GlobalVariable &g : m.globals())
    if (!g.isDeclaration() && !g.isConstant() && deger_tipi(g.getValueType()))
      g.setAlignment(Align(16));
}
