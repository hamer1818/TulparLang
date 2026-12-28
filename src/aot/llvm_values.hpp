#ifndef LLVM_VALUES_H
#define LLVM_VALUES_H

#include "llvm_backend.hpp"
#include <llvm-c/Core.h>
#include <cstdint>

// Helpers to build VMValue structs in IR
LLVMValueRef llvm_vm_val_int(LLVMBackend *backend, int64_t value);
LLVMValueRef llvm_vm_val_bool(LLVMBackend *backend, int value);
LLVMValueRef llvm_vm_val_void(LLVMBackend *backend);
LLVMValueRef llvm_vm_val_bool_val(LLVMBackend *backend, LLVMValueRef value);
LLVMValueRef llvm_vm_val_int_val(LLVMBackend *backend, LLVMValueRef value);
LLVMValueRef llvm_build_vm_val_float(LLVMBackend *backend,
                                     LLVMValueRef float_val);
LLVMValueRef llvm_build_vm_val_obj(LLVMBackend *backend, LLVMValueRef obj_ptr);

// `int` bildirilmiş bir yere gelen bool değerin TİP ETİKETİNİ int yapar.
// Yükte kayıp yok: VMValue'nun tamsayı yuvası bool için de 1/0 tutuyor,
// yalnız etiket alanı yeniden yazılıyor.
//
// Neden gerekli: çalışma zamanı karşılaştırması ÖNCE tip etiketine bakıyor,
// yani etiketi bool kalmış bir değer için `x == 1` her zaman false.
// `lib/test.tpr`'daki `assert`'in sessiz no-op olması tam bu boşluktu.
// Bildirimde (`int x = <bool>`) ve PARAMETRE bağlamada AYNI fonksiyon
// çağrılıyor ki ikisi ayrışamasın.
// Kutulu VMValue -> i64 tam sayi yuku; FLOAT ise sifira dogru kirparak
// donusturur. Kutulu deger bekleyen her "int hedefe yaz" yolu bunu kullanir.
// Hedef ham i64: dizgi/dizi/nesne gelirse yakalanabilir hata.
LLVMValueRef llvm_vm_val_to_int_payload(LLVMBackend *backend,
                                        LLVMValueRef vm_val);
// Ayni cevrim, denetimsiz: cagiran ETIKETI koruyor (kutulu hedef).
LLVMValueRef llvm_vm_val_to_int_payload_etiketli(LLVMBackend *backend,
                                                 LLVMValueRef vm_val);

LLVMValueRef llvm_coerce_bool_tag_to_int(LLVMBackend *backend,
                                         LLVMValueRef vm_val);

LLVMValueRef llvm_build_is_truthy(LLVMBackend *backend, LLVMValueRef vm_val);
LLVMValueRef llvm_extract_vm_val_int(LLVMBackend *backend, LLVMValueRef vm_val);
LLVMValueRef llvm_extract_vm_val_ptr(LLVMBackend *backend, LLVMValueRef vm_val);

// ABI-safe VMValue return conversion
// VMValue'nun C ABI'si bu hedefte sret+byval mi (wasm32 / Win64) yoksa
// {i64,i64} cifti mi (SysV)?
int vmvalue_abi_uses_sret(const LLVMBackend *backend);
// VMValue -> ABI cifti.
LLVMValueRef llvm_vmvalue_to_ret_pair(LLVMBackend *backend, LLVMValueRef v);

LLVMValueRef llvm_convert_ret_pair_to_vmvalue(LLVMBackend *backend,
                                              LLVMValueRef ret_pair);
LLVMValueRef llvm_call_vmvalue_func(LLVMBackend *backend, LLVMValueRef func,
                                    LLVMValueRef *args, unsigned arg_count,
                                    const char *name);

// Build a function type for a runtime function that returns VMValue.
// Drop-in replacement for `LLVMFunctionType(backend->ret_pair_type, args,
// count, isvararg)`: signature is identical, only the *return ABI* changes.
// On SysV-ABI platforms (Linux, macOS) the function returns `{i64,i64}` —
// pair-of-i64 in registers. On Windows MS-x64 the C compiler emits 16-byte
// structs via a hidden `sret` pointer, so we synthesise
// `void(ptr sret, args...)` to match. Pair with `llvm_call_vmvalue_func`,
// which handles the per-platform call shape.
LLVMTypeRef llvm_make_vmvalue_func_type(LLVMBackend *backend,
                                        LLVMTypeRef *arg_types,
                                        unsigned arg_count,
                                        int is_vararg);

#endif
