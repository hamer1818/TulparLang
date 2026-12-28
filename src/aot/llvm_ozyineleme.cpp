// OZYINELEMEYI SATIR ICINE ACMA (2026-12-28).
//
// LLVM kendini cagiran bir fonksiyonu satir icine almaz, gcc alir; ozyinelemeli
// programlarda C'nin 1,2-2,6 kat onde olmasinin sebebi buydu. Iki gecis:
//
// 1) DALLANAN ozyineleme (`fib(n-1) + fib(n-2)`, treesum, tak): kuyrukta
//    olmayan en az iki oz-cagri. O3'ten ONCE butun oz-cagrilar fonksiyonun
//    degismemis klonuyla kDalTuru tur acilir. Sonra kalan oz-cagrilara yalniz
//    GIRIS KAPISI acilir: `if (taban) return x; return f(...)`. Kapisiz surumde
//    n, tur sayisinin katina denk gelince yapraklarin HEPSI gercek cagri
//    oluyordu (treesum n=24: 5,6 ms, n=25: 45 ms).
//
// 2) TEK oz-cagri (ackermann'in ic cagrisi, `pw(b, e / 2)`): O3'ten SONRA. O
//    noktada kuyruk cagrilari dongu olmus, geriye bir oz-cagri kalmistir. Onu
//    acmak yerine yine tek bir oz-cagri koyar, yani cagri yeri sayisi 1 kalir.
//    O3'ten once acmak ackermann'da cagri yerini 1'den 3'e cikariyor ve Zen
//    4'te %49 yavaslatiyordu. Muhtemel sebep: derin ozyinelemede donus adresi
//    yigini tasar; tek cagri yerinde tasan kayitlar yine dogru adresi gosterir.
//    (Mekanizma olculmedi; sure olculdu.)
//
// Olcumler: docs/mindmap/Performance.md "Ozyineleme".

#include "llvm_ozyineleme.hpp"

#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/Error.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Transforms/Utils/Cloning.h>
#include <llvm/Transforms/Utils/Local.h>

#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace llvm;

namespace {

// Dallanan ozyineleme: tur sayisi ve acilmis govdenin tahmini ust siniri (IR
// komutu). Sinir asilirsa bir tur denenir, o da asarsa dokunulmaz.
constexpr int kDalTuru = 2;
constexpr unsigned kDalSiniri = 800;

// Tek oz-cagri: en cok seviye (3'ten sonrasi olcumde kazanc getirmiyor) ve
// acilmis govdenin ust siniri.
constexpr unsigned kTekSeviye = 3;
constexpr unsigned kTekSiniri = 240;

std::vector<CallInst *> oz_cagrilar(Function &f) {
  std::vector<CallInst *> v;
  for (Instruction &i : instructions(f))
    if (auto *c = dyn_cast<CallInst>(&i))
      if (c->getCalledFunction() == &f) v.push_back(c);
  return v;
}

bool skaler(Type *t) { return t->isIntegerTy() || t->isFloatingPointTy(); }

// Yalniz skaler imza: kutulu govdede denendi (tipsiz fib 1,4 kat YAVASLADI) ve
// cercevesi buyudugu icin derin ozyinelemede yigini tuketir.
bool imza_uygun(Function &f) {
  if (f.isDeclaration() || f.isVarArg()) return false;
  if (f.hasFnAttribute(Attribute::NoInline) || f.hasFnAttribute(Attribute::OptimizeNone))
    return false;
  if (!skaler(f.getReturnType())) return false;
  for (Argument &a : f.args())
    if (!skaler(a.getType())) return false;
  return !f.callsFunctionThatReturnsTwice();
}

bool yerel_yuvali(Function &f) {
  for (Instruction &i : instructions(f))
    if (isa<AllocaInst>(i)) return true;
  return false;
}

// `c`yi `hedef`in govdesiyle degistirir. `hedef` `f`in bir klonudur; icindeki
// oz-cagrilar `f`i gosterir.
bool satir_icine_al(CallInst *c, Function &f, Function &hedef) {
  c->setCalledFunction(&hedef);
  InlineFunctionInfo bilgi;
  if (InlineFunction(*c, bilgi).isSuccess()) return true;
  c->setCalledFunction(&f);
  return false;
}

// `b`den girilince yan etkisiz ve dallanmadan bir `ret`e mi variliyor?
bool hemen_doner(BasicBlock *b) {
  for (int adim = 0; adim < 3; adim++) {
    for (Instruction &i : *b)
      if (i.mayReadOrWriteMemory() || i.mayHaveSideEffects()) return false;
    Instruction *son = b->getTerminator();
    if (isa<ReturnInst>(son)) return true;
    if (son->getNumSuccessors() != 1) return false;
    b = son->getSuccessor(0);
  }
  return false;
}

// Oz-cagrinin sonucu oldugu gibi mi donuyor? O3 bunlari donguye cevirir,
// geriye cagri birakmaz.
bool kuyrukta(CallInst *c) {
  Instruction *son = c->getParent()->getTerminator();
  if (c->getNextNode() != son) return false;
  if (auto *r = dyn_cast<ReturnInst>(son)) return r->getReturnValue() == c;
  if (son->getNumSuccessors() != 1 || !c->hasOneUse()) return false;
  auto *phi = dyn_cast<PHINode>(c->user_back());
  if (!phi || phi->getParent() != son->getSuccessor(0)) return false;
  auto *r = dyn_cast<ReturnInst>(phi->getParent()->getTerminator());
  return r && r->getReturnValue() == phi;
}

// Giris kapisi: `f`in ilk dali hemen donuyorsa, oteki dali `return f(...)` olan
// kucuk bir klon. Uymuyorsa nullptr.
Function *giris_kapisi(Function &f) {
  BasicBlock &giris = f.getEntryBlock();
  for (Instruction &i : giris)
    if (i.mayReadOrWriteMemory() || i.mayHaveSideEffects()) return nullptr;
  Instruction *son = giris.getTerminator();
  if (son->getNumSuccessors() != 2) return nullptr;
  const bool d0 = hemen_doner(son->getSuccessor(0));
  const bool d1 = hemen_doner(son->getSuccessor(1));
  if (d0 == d1) return nullptr;
  const unsigned derin = d0 ? 1 : 0;

  ValueToValueMapTy esleme;
  Function *kapi = CloneFunction(&f, esleme);
  BasicBlock &kg = kapi->getEntryBlock();
  BasicBlock *eski = kg.getTerminator()->getSuccessor(derin);
  BasicBlock *cagir = BasicBlock::Create(kapi->getContext(), "derine", kapi);
  IRBuilder<> b(cagir);
  std::vector<Value *> args;
  for (Argument &a : kapi->args()) args.push_back(&a);
  CallInst *c = b.CreateCall(&f, args);
  c->setCallingConv(f.getCallingConv());
  // Hata ayiklama bilgili bir fonksiyonda konumsuz cagri dogrulayiciyi dusurur.
  c->setDebugLoc(kg.getTerminator()->getDebugLoc());
  b.CreateRet(c);
  eski->removePredecessor(&kg);
  kg.getTerminator()->setSuccessor(derin, cagir);
  removeUnreachableBlocks(*kapi);
  return kapi;
}

// c dalli, s komutluk govdenin `tur` tur acilmis boyu: s * (1 + c + c^2 ...).
unsigned dal_boyu(unsigned s, unsigned c, int tur) {
  unsigned toplam = s, kat = s;
  for (int i = 0; i < tur; i++) {
    kat *= c;
    toplam += kat;
    if (toplam > kDalSiniri) break;
  }
  return toplam;
}

bool dallan(Function &f) {
  std::vector<CallInst *> cagrilar = oz_cagrilar(f);
  unsigned dal = 0;
  for (CallInst *c : cagrilar)
    if (!kuyrukta(c)) dal++;
  if (dal < 2 || yerel_yuvali(f)) return false;

  int tur = kDalTuru;
  while (tur > 0 &&
         dal_boyu(f.getInstructionCount(), cagrilar.size(), tur) > kDalSiniri)
    tur--;
  if (tur == 0) return false;

  ValueToValueMapTy esleme;
  Function *klon = CloneFunction(&f, esleme);
  Function *kapi = giris_kapisi(f);
  for (int t = 0; t < tur; t++)
    for (CallInst *c : oz_cagrilar(f)) satir_icine_al(c, f, *klon);
  if (kapi) {
    for (CallInst *c : oz_cagrilar(f)) satir_icine_al(c, f, *kapi);
    kapi->eraseFromParent();
  }
  klon->eraseFromParent();
  return true;
}

bool tek_ac(Function &f) {
  if (oz_cagrilar(f).size() != 1 || yerel_yuvali(f)) return false;
  const unsigned boy = f.getInstructionCount();
  unsigned seviye = boy < kTekSiniri ? kTekSiniri / boy - 1 : 0;
  if (seviye > kTekSeviye) seviye = kTekSeviye;
  if (seviye == 0) return false;
  // Acilan kopya degismeyen bir klon olmali: `f`in kendisi her adimda buyuyor.
  ValueToValueMapTy esleme;
  Function *klon = CloneFunction(&f, esleme);
  for (unsigned i = 0; i < seviye; i++) {
    std::vector<CallInst *> c = oz_cagrilar(f);
    if (c.size() != 1 || !satir_icine_al(c[0], f, *klon)) break;
  }
  klon->eraseFromParent();
  return true;
}

bool kapali() {
  const char *e = std::getenv("TULPAR_NO_SELFREC");
  return e && *e && std::strcmp(e, "0") != 0;
}

using Donusum = std::function<bool(Function &)>;

// Adaylari bir modul kopyasinda isler: `once` hatti (bossa atlanir), `don`,
// degistiyse `sonra` hatti (bossa atlanir), dogrulama.
LLVMModuleRef uygula(LLVMModuleRef mod, LLVMTargetMachineRef tm, const char *once,
                     const char *sonra, const Donusum &don) {
  if (kapali()) return mod;
  std::vector<std::string> adlar;
  for (Function &f : *unwrap(mod))
    if (imza_uygun(f) && !oz_cagrilar(f).empty()) adlar.push_back(f.getName().str());
  if (adlar.empty()) return mod;

  LLVMModuleRef kopya = LLVMCloneModule(mod);
  bool saglam = true;
  {
    PassBuilder pb(reinterpret_cast<TargetMachine *>(tm));
    LoopAnalysisManager lam;
    FunctionAnalysisManager fam;
    CGSCCAnalysisManager cam;
    ModuleAnalysisManager mam;
    pb.registerModuleAnalyses(mam);
    pb.registerCGSCCAnalyses(cam);
    pb.registerFunctionAnalyses(fam);
    pb.registerLoopAnalyses(lam);
    pb.crossRegisterProxies(lam, fam, cam, mam);
    auto kos = [&](Function &f, const char *hat) {
      if (!*hat) return;
      FunctionPassManager fpm;
      if (Error e = pb.parsePassPipeline(fpm, hat)) {
        consumeError(std::move(e));
        saglam = false;
        return;
      }
      fpm.run(f, fam);
      fam.clear();
    };
    for (const std::string &ad : adlar) {
      Function *f = unwrap(kopya)->getFunction(ad);
      kos(*f, once);
      if (don(*f)) kos(*f, sonra);
      if (verifyFunction(*f)) saglam = false;
    }
  }
  LLVMDisposeModule(saglam ? mod : kopya);
  return saglam ? kopya : mod;
}

}  // namespace

LLVMModuleRef tulpar_ozyineleme_dallan(LLVMModuleRef mod) {
  return uygula(mod, nullptr, "sroa,early-cse,instcombine,simplifycfg", "", dallan);
}

LLVMModuleRef tulpar_ozyineleme_ac(LLVMModuleRef mod, LLVMTargetMachineRef tm) {
  return uygula(mod, tm, "",
                "early-cse,instcombine,simplifycfg,gvn,jump-threading,"
                "instcombine,simplifycfg",
                tek_ac);
}
