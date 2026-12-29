// THREAD'LI PROGRAMIN PAYLASILAN BELLEK ERISIMLERI — llvm_paylasim.cpp.
#ifndef TULPAR_LLVM_PAYLASIM_H
#define TULPAR_LLVM_PAYLASIM_H

#include <llvm-c/Core.h>

// O3'ten ONCE. Modul `aot_thread_create` cagirmiyorsa hicbir sey yapmaz.
// TULPAR_NO_PAYLASIM=1 kapatir (pozitif kontrol: tests/yaris_bellek.sh).
void tulpar_paylasim_isle(LLVMModuleRef mod);

#endif
