// OZYINELEMEYI SATIR ICINE ACMA — llvm_ozyineleme.cpp.
//
// LLVM kendini cagiran fonksiyonu satir icine almaz. Iki gecis bunu yapar;
// gerekce ve olcumler llvm_ozyineleme.cpp basinda.

#ifndef TULPAR_LLVM_OZYINELEME_H
#define TULPAR_LLVM_OZYINELEME_H

#include <llvm-c/Core.h>
#include <llvm-c/TargetMachine.h>

// Ikisi de: aday yoksa `mod`un kendisini dondurur. Aday varsa bir KOPYADA
// calisir; kopya dogrulayicidan gecerse `mod`u yok edip kopyayi dondurur,
// gecmezse kopyayi atip `mod`u dokunulmamis geri verir.
// TULPAR_NO_SELFREC=1 ikisini de kapatir.

// O3'ten ONCE: DALLANAN ozyineleme (fib, treesum, tak).
LLVMModuleRef tulpar_ozyineleme_dallan(LLVMModuleRef mod);

// O3'ten SONRA: govdesinde tek oz-cagri kalan fonksiyonlar (ackermann).
// `tm` bos olabilir.
LLVMModuleRef tulpar_ozyineleme_ac(LLVMModuleRef mod, LLVMTargetMachineRef tm);

#endif
