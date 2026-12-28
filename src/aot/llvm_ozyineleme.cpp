// KALAN OZ-CAGRIYI ACMA (2026-12-28).
//
// LLVM kendini cagiran bir fonksiyonu satir icine almaz; gcc alir. llvm_backend.cpp'deki
// ozyineleme zinciri (`selfrec_*`) bunu O3'ten ONCE cozuyor ama IC ICE oz-cagri
// seklinde (`ack(m-1, ack(m, n-1))`) kapali: orada zincir @ack'in icindeki
// cagri YERI sayisini 1'den 3'e cikariyor ve Zen 4'te %49 yavaslatiyordu.
//
// Burada is O3'ten SONRA yapiliyor. O noktada LLVM kuyruk cagrilarini donguye
// cevirmis oluyor ve `ack`ta TEK oz-cagri kaliyor. Onu bir seviye acmak yerine
// yine tek bir oz-cagri koyar, yani kac seviye acilirsa acilsin cagri yeri
// sayisi 1 kalir. Muhtemelen onemli olan da bu: derin ozyinelemede donus
// adresi yigini tasar; tek cagri yerinde tasan kayitlar bile dogru adresi
// gosterir, uc cagri yerinde gostermez. (Mekanizma olculmedi; sure olculdu.)
//
// Olcum (Xeon VM, LLVM 18, en iyi ms): ackermann(3,9) seviye 0/1/2/3/4/6 =
// 9,6 / 5,2 / 5,0 / 4,3 / 4,2 / 4,5; gcc -O2 4,7.

#include "llvm_ozyineleme.hpp"

#include <llvm/IR/Function.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/Error.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Transforms/Utils/Cloning.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace llvm;

namespace {

// Kac seviye acilacagi. 3'ten sonrasi olcumde kazanc getirmiyor.
constexpr int kSeviye = 3;
// Acilmadan onceki govde siniri (IR komutu): govde kSeviye+1 katina cikar.
constexpr unsigned kEnCokKomut = 60;

// Govdedeki TEK dogrudan oz-cagri; hic yoksa ya da birden coksa nullptr.
CallInst *tek_oz_cagri(Function &f) {
  CallInst *bulunan = nullptr;
  for (Instruction &i : instructions(f)) {
    auto *c = dyn_cast<CallInst>(&i);
    if (!c || c->getCalledFunction() != &f) continue;
    if (bulunan) return nullptr;
    bulunan = c;
  }
  return bulunan;
}

bool skaler(Type *t) { return t->isIntegerTy() || t->isFloatingPointTy(); }

bool aday(Function &f) {
  if (f.isDeclaration() || f.isVarArg()) return false;
  if (f.hasFnAttribute(Attribute::NoInline) || f.hasFnAttribute(Attribute::OptimizeNone))
    return false;
  // Yalniz skaler imza: kutulu govdenin cerceve buyumesi derin ozyinelemede
  // yigini tuketir, kazanci da olculmedi. Yerel yuva (alloca) ayni gerekce.
  if (!skaler(f.getReturnType())) return false;
  for (Argument &a : f.args())
    if (!skaler(a.getType())) return false;
  if (f.getInstructionCount() > kEnCokKomut) return false;
  for (Instruction &i : instructions(f))
    if (isa<AllocaInst>(i)) return false;
  return tek_oz_cagri(f) != nullptr;
}

// `f`i kSeviye kez kendi icine acar; en az bir seviye acildiysa true.
bool ac(Function &f) {
  // Acilan kopya degismeyen bir klon olmali: `f`in kendisi her adimda buyuyor.
  // Klonun oz-cagrisi `f`i gosterir, yani her adimdan sonra yine tek oz-cagri.
  ValueToValueMapTy esleme;
  Function *klon = CloneFunction(&f, esleme);
  int acilan = 0;
  for (; acilan < kSeviye; acilan++) {
    CallInst *c = tek_oz_cagri(f);
    if (!c) break;
    c->setCalledFunction(klon);
    InlineFunctionInfo bilgi;
    if (!InlineFunction(*c, bilgi).isSuccess()) {
      c->setCalledFunction(&f);
      break;
    }
  }
  klon->eraseFromParent();
  return acilan > 0;
}

bool kapali() {
  const char *e = std::getenv("TULPAR_NO_SELFREC");
  return e && *e && std::strcmp(e, "0") != 0;
}

}  // namespace

LLVMModuleRef tulpar_ozyineleme_ac(LLVMModuleRef mod, LLVMTargetMachineRef tm) {
  if (kapali()) return mod;
  std::vector<std::string> adlar;
  for (Function &f : *unwrap(mod))
    if (aday(f)) adlar.push_back(f.getName().str());
  if (adlar.empty()) return mod;

  LLVMModuleRef kopya = LLVMCloneModule(mod);
  Module &m = *unwrap(kopya);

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
  FunctionPassManager temizlik;
  if (Error e = pb.parsePassPipeline(
          temizlik, "early-cse,instcombine,simplifycfg,gvn,jump-threading,"
                    "instcombine,simplifycfg")) {
    consumeError(std::move(e));
    LLVMDisposeModule(kopya);
    return mod;
  }

  bool saglam = true;
  for (const std::string &ad : adlar) {
    Function *f = m.getFunction(ad);
    if (!f || !ac(*f)) continue;
    temizlik.run(*f, fam);
    if (verifyFunction(*f)) saglam = false;
  }
  if (!saglam) {
    fam.clear();
    LLVMDisposeModule(kopya);
    return mod;
  }
  LLVMDisposeModule(mod);
  return kopya;
}
