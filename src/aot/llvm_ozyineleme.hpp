// KALAN OZ-CAGRIYI ACMA — llvm_ozyineleme.cpp.
//
// O3'ten SONRA govdesinde tam BIR oz-cagri kalan kucuk, skaler fonksiyonlari
// (ackermann'in ic cagrisi, `pw(b, e / 2)`) kendi icine birkac seviye acar.
// Gerekce ve olcum: llvm_ozyineleme.cpp basi.

#ifndef TULPAR_LLVM_OZYINELEME_H
#define TULPAR_LLVM_OZYINELEME_H

#include <llvm-c/Core.h>
#include <llvm-c/TargetMachine.h>

// `mod`da aday yoksa `mod`un kendisini dondurur. Aday varsa bir KOPYADA acar;
// kopya dogrulayicidan gecerse `mod`u yok edip kopyayi dondurur, gecmezse
// kopyayi atip `mod`u dokunulmamis geri verir. `tm` bos olabilir.
// TULPAR_NO_SELFREC=1 bunu da kapatir (ozyineleme zinciriyle ayni anahtar).
LLVMModuleRef tulpar_ozyineleme_ac(LLVMModuleRef mod, LLVMTargetMachineRef tm);

#endif
