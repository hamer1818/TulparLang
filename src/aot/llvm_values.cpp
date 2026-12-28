#include "llvm_backend.hpp"
#include "llvm_types.hpp"
#include "../common/platform.h"
#include <llvm-c/Core.h>
#include <cstdint>
#include <cstdlib>

// VMValue Construction Helpers
// VMValue struct layout: {i32 type, [4 x i8] pad, i64 as}
//
// C runtime VMValueType enum (from vm.h):
//   VM_VAL_INT   = 0
//   VM_VAL_FLOAT = 1
//   VM_VAL_BOOL  = 2
//   VM_VAL_VOID  = 3
//   VM_VAL_OBJ   = 4

// VMValue'nun dolgu alani icin SIFIR sabiti — tipi struct'in KENDISINDEN
// aliniyor, elle yazilmiyor.
//
// Niye boyle: dolgu eskiden uc ayri yerde `[4 x i8]` diye elle kuruluyordu.
// Struct'in o alani baska bir tipe cevrildiginde `LLVMConstNamedStruct`
// tip uyusmayan sabiti sessizce **undef**e ceviriyor — hata vermiyor.
// Olculdu (2026-09-03): tam olarak bu oldu ve `store %struct.VMValue
// { i32 1, i32 undef, i64 ... }` seklinde GLOBAL'lere yazildi; scene3d'nin
// 10 carpisma/fizik testi, hangi testin once kostuguna gore degisen
// degerler yuzunden dusuyordu. Tek basina calistirilan ayni test gecerken
// pakette dusmesinin sebebi buydu.
//
// Tipi struct'tan turetmek o sinifi tamamen kapatiyor: alan ne olursa olsun
// sabit ona uyuyor.
static LLVMValueRef llvm_vm_val_padding_zero(LLVMBackend *backend) {
  LLVMTypeRef pad_type = LLVMStructGetTypeAtIndex(backend->vm_value_type, 1);
  return LLVMConstNull(pad_type);
}

// Create tagged INT value: {type: 0 (VM_VAL_INT), pad, as: i64}
LLVMValueRef llvm_vm_val_int(LLVMBackend *backend, int64_t value) {
  LLVMValueRef padding = llvm_vm_val_padding_zero(backend);
  LLVMValueRef fields[] = {
      LLVMConstInt(backend->int32_type, 0, 0),  // VM_VAL_INT = 0
      padding,                                  // Padding
      LLVMConstInt(backend->int_type, value, 0) // as
  };
  return LLVMConstNamedStruct(backend->vm_value_type, fields, 3);
}

// Create tagged BOOL value: {type: 2 (VM_VAL_BOOL), pad, as: i64}
LLVMValueRef llvm_vm_val_bool(LLVMBackend *backend, int value) {
  LLVMValueRef padding = llvm_vm_val_padding_zero(backend);
  LLVMValueRef fields[] = {
      LLVMConstInt(backend->int32_type, 2, 0), // VM_VAL_BOOL = 2
      padding, LLVMConstInt(backend->int_type, value ? 1 : 0, 0)}; // as
  return LLVMConstNamedStruct(backend->vm_value_type, fields, 3);
}

// The `null` literal — a VM_VAL_VOID (=3) value. Both JSON serializers
// (js_serialize fast-path + vmvalue_to_cjson) already render a void as
// JSON `null`, and is_truthy treats it as falsy.
LLVMValueRef llvm_vm_val_void(LLVMBackend *backend) {
  LLVMValueRef padding = llvm_vm_val_padding_zero(backend);
  LLVMValueRef fields[] = {
      LLVMConstInt(backend->int32_type, 3, 0), // VM_VAL_VOID = 3
      padding, LLVMConstInt(backend->int_type, 0, 0)};
  return LLVMConstNamedStruct(backend->vm_value_type, fields, 3);
}

// Create tagged BOOL value from runtime i1/i64
LLVMValueRef llvm_vm_val_bool_val(LLVMBackend *backend, LLVMValueRef value) {
  LLVMValueRef as_i64 =
      LLVMBuildZExt(backend->builder, value, backend->int_type, "bool_zext");

  LLVMValueRef s = LLVMGetUndef(backend->vm_value_type);
  s = LLVMBuildInsertValue(backend->builder, s,
                           LLVMConstInt(backend->int32_type, 2, 0), 0, ""); // VM_VAL_BOOL = 2
  s = LLVMBuildInsertValue(backend->builder, s, as_i64, 2, "");
  return s;
}

// Create tagged INT value from runtime LLVMValueRef (not constant)
LLVMValueRef llvm_vm_val_int_val(LLVMBackend *backend, LLVMValueRef value) {
  LLVMValueRef s = LLVMGetUndef(backend->vm_value_type);
  s = LLVMBuildInsertValue(backend->builder, s,
                           LLVMConstInt(backend->int32_type, 0, 0), 0,
                           ""); // VM_VAL_INT = 0
  s = LLVMBuildInsertValue(backend->builder, s, value, 2, ""); // as (index 2)
  return s;
}

// Create tagged FLOAT value: {type: 1 (VM_VAL_FLOAT), as: cast(double -> i64)}
LLVMValueRef llvm_build_vm_val_float(LLVMBackend *backend,
                                     LLVMValueRef float_val) {
  LLVMValueRef cast_val = LLVMBuildBitCast(backend->builder, float_val,
                                           backend->int_type, "float_bits");

  LLVMValueRef s = LLVMGetUndef(backend->vm_value_type);
  s = LLVMBuildInsertValue(backend->builder, s,
                           LLVMConstInt(backend->int32_type, 1, 0), 0,
                           ""); // VM_VAL_FLOAT = 1
  s = LLVMBuildInsertValue(backend->builder, s, cast_val, 2,
                           ""); // as (index 2)
  return s;
}

// Create tagged OBJ value: {type: 4 (VM_VAL_OBJ), as: ptrtoint(ptr)}
LLVMValueRef llvm_build_vm_val_obj(LLVMBackend *backend, LLVMValueRef obj_ptr) {
  LLVMValueRef ptr_as_int = LLVMBuildPtrToInt(backend->builder, obj_ptr,
                                              backend->int_type, "ptr_int");

  LLVMValueRef s = LLVMGetUndef(backend->vm_value_type);
  s = LLVMBuildInsertValue(backend->builder, s,
                           LLVMConstInt(backend->int32_type, 4, 0), 0,
                           ""); // type
  s = LLVMBuildInsertValue(backend->builder, s, ptr_as_int, 2,
                           ""); // as (index 2)
  return s;
}

// Check if a VMValue is truthy
// Returns i1 (boolean)
// VMValue struct: {i32 type, i64 as}
// Simplified version: Just check if payload is non-zero
LLVMValueRef llvm_build_is_truthy(LLVMBackend *backend, LLVMValueRef vm_val) {
  // Extract payload (index 2) - this is i64 (as field)
  LLVMValueRef payload =
      LLVMBuildExtractValue(backend->builder, vm_val, 2, "payload");

  // Simple check: payload != 0
  // This works for INT, BOOL (directly), and FLOAT (non-zero bits)
  // Also works for OBJ (non-nullptr pointer)
  return LLVMBuildICmp(backend->builder, LLVMIntNE, payload,
                       LLVMConstInt(backend->int_type, 0, 0), "is_truthy");
}

// Extract int64 from VMValue (safe if type is INT or BOOL)
// VMValue struct: {i32 type, i64 as}
LLVMValueRef llvm_extract_vm_val_int(LLVMBackend *backend,
                                     LLVMValueRef vm_val) {
  return LLVMBuildExtractValue(backend->builder, vm_val, 2, "extract_int");
}

// Extract pointer from VMValue (assumes it holds a pointer/obj)
LLVMValueRef llvm_extract_vm_val_ptr(LLVMBackend *backend,
                                     LLVMValueRef vm_val) {
  LLVMValueRef as_int =
      LLVMBuildExtractValue(backend->builder, vm_val, 2, "extract_ptr_int");
  return LLVMBuildIntToPtr(backend->builder, as_int, backend->ptr_type,
                           "extract_ptr"); // Return i8*
}

// ============================================================================
// ABI-safe VMValue return conversion
// ============================================================================
// LLVM uses sret for {i32, [4xi8], i64} but returns {i64, i64} in registers.
// This helper converts a {i64, i64} return value to a VMValue struct.
// Use this after calling any C function that returns VMValue.

LLVMValueRef llvm_convert_ret_pair_to_vmvalue(LLVMBackend *backend,
                                              LLVMValueRef ret_pair) {
  // Extract the two i64 values from the return pair
  LLVMValueRef lo =
      LLVMBuildExtractValue(backend->builder, ret_pair, 0, "ret_lo");
  LLVMValueRef hi =
      LLVMBuildExtractValue(backend->builder, ret_pair, 1, "ret_hi");

  // Store pair into memory, then load as VMValue (type punning through
  // memory). Entry-hoisted: this helper is called once per VMValue-returning
  // runtime call, and on a SysV path that's basically every binary op /
  // get / set — cumulative per-iteration block-allocas overflow the stack
  // in long loops.
  LLVMValueRef temp =
      llvm_build_alloca_at_entry(backend, backend->ret_pair_type, "ret_tmp");
  LLVMBuildStore(backend->builder, ret_pair, temp);

  // Load as VMValue from the same memory location
  return LLVMBuildLoad2(backend->builder, backend->vm_value_type, temp,
                        "vmval_ret");
}

// Helper: Call a C function that returns VMValue, handling per-platform ABI.
// On SysV (Linux/macOS) the function is declared as `{i64,i64}(args)` and we
// extract the pair back into a VMValue via memory.
// On Windows the function is declared as `void(ptr sret, args)` — we
// allocate the output, prepend the sret pointer, call, then load. VMValue
// args are 16 bytes, which Win64 ABI passes by hidden pointer; we mirror that
// in IR with `byval(%vm_value_type)` so LLVM matches what gcc/clang produce
// for the C-side declaration `aot_foo(VMValue v)`. Without byval LLVM lowers
// the struct into register pairs (SysV-style) and the args land garbled.
//
// wasm32 (--target=web): clang'ın WebAssembly C ABI'si agregatları Win64
// gibi indirekt taşır — dönüş sret pointer'ı, VMValue arg'ları byval
// pointer. Bu yüzden seçim derleme-zamanı #if yerine çalışma zamanında
// yapılır: Windows'ta hep sret; diğer host'larda backend->target_web
// işaretliyse sret (emcc'nin derlediği runtime'la eşleşir), değilse SysV.
//
// Android hedefi (A8, 2026-12-12): Windows host'tan da SysV — AArch64 AAPCS
// ve x86_64 SysV 16 baytlik VMValue'yu yazmac ciftinde dondurur, NDK'nin
// derledigi runtime da oyle bekler. Eskiden Windows host'ta kosulsuz 1
// donuyordu; Android objesi Win64 ABI'siyle cikardi.
int vmvalue_abi_uses_sret(const LLVMBackend *backend) {
  if (backend->target_web) return 1;
  return codegen_hedef_windows(backend);
}

// VMValue -> ABI cifti ({i64,i64}). Bellek uzerinden tip donusumu: standart
// C "pointer cast ile type-pun" kalibi; alloca + store + load, optimize edici
// iki yarinin da yazmacta kaldigini kanitlayabildiginde tamamen kayboluyor.
LLVMValueRef llvm_vmvalue_to_ret_pair(LLVMBackend *backend, LLVMValueRef v) {
  LLVMValueRef slot = llvm_build_alloca_at_entry(backend,
                                                 backend->vm_value_type,
                                                 "vm2pair");
  LLVMBuildStore(backend->builder, v, slot);
  return LLVMBuildLoad2(backend->builder, backend->ret_pair_type, slot,
                        "as_pair");
}

LLVMValueRef llvm_call_vmvalue_func(LLVMBackend *backend, LLVMValueRef func,
                                    LLVMValueRef *args, unsigned arg_count,
                                    const char *name) {
  if (vmvalue_abi_uses_sret(backend)) {
  // sret slot + per-VMValue-arg byval slots are allocated for every
  // VMValue-returning runtime call on Windows. On a hot loop (e.g. bubble
  // sort: arr[j] > arr[j+1]) that's 3 allocas per inner-iter × 250K iters
  // ≈ 12 MB of cumulative stack growth → STATUS_STACK_BUFFER_OVERRUN.
  // Hoisting them to the function's entry block keeps the per-call cost
  // static at codegen time.
  LLVMValueRef out = llvm_build_alloca_at_entry(backend,
                                                backend->vm_value_type,
                                                "sret_out");
  unsigned total = arg_count + 1;
  LLVMValueRef *all = static_cast<LLVMValueRef*>(
      malloc(sizeof(LLVMValueRef) * total));
  all[0] = out;
  // Materialise each VMValue arg into a stack slot and pass its pointer.
  for (unsigned i = 0; i < arg_count; i++) {
    LLVMTypeRef arg_ty = LLVMTypeOf(args[i]);
    if (arg_ty == backend->vm_value_type) {
      LLVMValueRef slot = llvm_build_alloca_at_entry(
          backend, backend->vm_value_type, "vmarg_slot");
      LLVMBuildStore(backend->builder, args[i], slot);
      all[i + 1] = slot;
    } else {
      all[i + 1] = args[i];
    }
  }
  LLVMValueRef call = hata_yeri_etiketle(LLVMBuildCall2(
      backend->builder, LLVMGlobalGetValueType(func), func, all, total, ""));
  // Tag the byval arg slots so LLVM emits the Win64 hidden-pointer copy.
  unsigned byval_kind =
      LLVMGetEnumAttributeKindForName("byval", 5);
  for (unsigned i = 0; i < arg_count; i++) {
    LLVMTypeRef arg_ty = LLVMTypeOf(args[i]);
    if (arg_ty == backend->vm_value_type) {
      LLVMAttributeRef byval = LLVMCreateTypeAttribute(
          backend->context, byval_kind, backend->vm_value_type);
      LLVMAddCallSiteAttribute(call, i + 2 /* +1 for sret, +1 for 1-based */,
                               byval);
    }
  }
  free(all);
  return LLVMBuildLoad2(backend->builder, backend->vm_value_type, out, name);
  }
  // Coerce each VMValue arg to {i64, i64} via memory aliasing — the
  // function type was declared with `ret_pair_type` for VMValue args
  // (see llvm_make_vmvalue_func_type SysV branch). The bitcast through
  // memory is the standard C "type-pun via pointer cast" pattern;
  // alloca + store + load lets LLVM keep it as a no-op when the
  // optimizer can prove both halves stay in registers.
  LLVMValueRef *coerced = static_cast<LLVMValueRef*>(
      malloc(sizeof(LLVMValueRef) * arg_count));
  for (unsigned i = 0; i < arg_count; i++) {
    LLVMTypeRef arg_ty = LLVMTypeOf(args[i]);
    if (arg_ty == backend->vm_value_type) {
      LLVMValueRef slot = llvm_build_alloca_at_entry(
          backend, backend->vm_value_type, "vmarg_coerce_slot");
      LLVMBuildStore(backend->builder, args[i], slot);
      coerced[i] = LLVMBuildLoad2(backend->builder, backend->ret_pair_type,
                                  slot, "vmarg_as_pair");
    } else {
      coerced[i] = args[i];
    }
  }
  LLVMValueRef ret_pair = hata_yeri_etiketle(LLVMBuildCall2(
      backend->builder, LLVMGlobalGetValueType(func), func, coerced,
      arg_count, name));
  free(coerced);
  return llvm_convert_ret_pair_to_vmvalue(backend, ret_pair);
}

// Helper: build a function type for a runtime function that returns VMValue.
LLVMTypeRef llvm_make_vmvalue_func_type(LLVMBackend *backend,
                                        LLVMTypeRef *arg_types,
                                        unsigned arg_count,
                                        int is_vararg) {
  if (vmvalue_abi_uses_sret(backend)) {
  // void(ptr sret, ptr byval(VMValue) args...)  — see llvm_call_vmvalue_func
  // for why VMValue args become pointers on Win64 (ve wasm32'de — clang'ın
  // WebAssembly ABI'si agregatları aynı şekilde indirekt taşır).
  unsigned total = arg_count + 1;
  LLVMTypeRef *all = static_cast<LLVMTypeRef*>(
      malloc(sizeof(LLVMTypeRef) * total));
  all[0] = backend->ptr_type;
  for (unsigned i = 0; i < arg_count; i++) {
    if (arg_types[i] == backend->vm_value_type) {
      all[i + 1] = backend->ptr_type;
    } else {
      all[i + 1] = arg_types[i];
    }
  }
  LLVMTypeRef ft =
      LLVMFunctionType(backend->void_type, all, total, is_vararg);
  free(all);
  return ft;
  }
  // SysV (Linux/macOS): for VMValue args, declare them as the coerced
  // {i64, i64} pair (`ret_pair_type`) — same shape we use for the return.
  // Why: passing {i32, [4xi8], i64} as a struct value works for one arg
  // (lands in rdi:rsi) but a second arg silently corrupts somewhere in
  // LLVM's SysV ABI lowering — `socket_server("127.0.0.1", port)` reaches
  // the C runtime with garbage VMValues and segfaults the very first
  // bind() / accept(). Coercing to the explicit `{i64, i64}` matches what
  // GCC emits for a 16-byte INTEGER+INTEGER struct argument and sidesteps
  // the lowering bug.
  LLVMTypeRef *all = static_cast<LLVMTypeRef*>(
      malloc(sizeof(LLVMTypeRef) * arg_count));
  for (unsigned i = 0; i < arg_count; i++) {
    if (arg_types[i] == backend->vm_value_type) {
      all[i] = backend->ret_pair_type;
    } else {
      all[i] = arg_types[i];
    }
  }
  LLVMTypeRef ft = LLVMFunctionType(backend->ret_pair_type, all, arg_count,
                                    is_vararg);
  free(all);
  return ft;
}

// Kutulu bir VMValue'nun i64 TAM SAYI YUKUNU verir; deger FLOAT ise
// donusturur (sifira dogru kirpma, `toInt` ile ayni).
//
// Neden dallanma da select degil: `fptosi` i64 araligi disinda POISON
// uretiyor. Select'in secilmeyen kolundaki poison'a guvenmek istemedik —
// gercek dallanma ile float olmayan degerde donusum HIC calismiyor.
//
// Sicak yol degil: int ifadeler codegen_typed_expr'den INFERRED_INT olarak
// donuyor ve buraya hic ugramiyor. Buraya yalniz tipi calisma zamaninda
// belli olan degerler geliyor.
//
// `denetle`: hedef HAM i64 ise true. Kutulu `int` yuva/parametre/donus dizgiyi
// dizgi olarak tasir (tests/yerel_giris, int_golge); orada yalniz sayi yuku
// cevrilir ve etiket korunur, hata yok.
LLVMValueRef num_type_error_fn(LLVMBackend *backend);  // llvm_backend.cpp
static LLVMValueRef int_payload(LLVMBackend *backend, LLVMValueRef vm_val,
                                bool denetle) {
  if (!vm_val) return nullptr;
  LLVMValueRef tag =
      LLVMBuildExtractValue(backend->builder, vm_val, 0, "v2i.tag");
  LLVMValueRef pay =
      LLVMBuildExtractValue(backend->builder, vm_val, 2, "v2i.pay");
  LLVMValueRef is_flt = LLVMBuildICmp(
      backend->builder, LLVMIntEQ, tag,
      LLVMConstInt(backend->int32_type, /*VM_VAL_FLOAT=*/1, 0), "v2i.is_flt");

  LLVMValueRef fn = LLVMGetBasicBlockParent(LLVMGetInsertBlock(backend->builder));
  // OBJ (dizgi/dizi/nesne) sayi degil: yuku ISARETCIDIR. Eskiden oldugu gibi
  // donuyordu, `int x = j["n"]` (n = "5") 565781168 gibi bir adres veriyordu.
  // num_unbox_checked ile ayni yakalanabilir hata (2026-12-28).
  if (denetle) {
    LLVMBasicBlockRef bb_bad =
        LLVMAppendBasicBlockInContext(backend->context, fn, "v2i.bad");
    LLVMBasicBlockRef bb_num =
        LLVMAppendBasicBlockInContext(backend->context, fn, "v2i.num");
    LLVMBuildCondBr(backend->builder,
                    LLVMBuildICmp(backend->builder, LLVMIntEQ, tag,
                                  LLVMConstInt(backend->int32_type, /*VM_VAL_OBJ=*/4, 0),
                                  "v2i.is_obj"),
                    bb_bad, bb_num);
    LLVMPositionBuilderAtEnd(backend->builder, bb_bad);
    LLVMValueRef errf = num_type_error_fn(backend);
    LLVMBuildCall2(backend->builder, LLVMGlobalGetValueType(errf), errf, nullptr, 0, "");
    LLVMBuildUnreachable(backend->builder);
    LLVMPositionBuilderAtEnd(backend->builder, bb_num);
  }
  LLVMBasicBlockRef bb_flt =
      LLVMAppendBasicBlockInContext(backend->context, fn, "v2i.flt");
  LLVMBasicBlockRef bb_done =
      LLVMAppendBasicBlockInContext(backend->context, fn, "v2i.done");
  LLVMBasicBlockRef bb_from = LLVMGetInsertBlock(backend->builder);
  LLVMBuildCondBr(backend->builder, is_flt, bb_flt, bb_done);

  LLVMPositionBuilderAtEnd(backend->builder, bb_flt);
  LLVMValueRef as_dbl = LLVMBuildBitCast(backend->builder, pay,
                                         backend->float_type, "v2i.asdbl");
  LLVMValueRef trunc = LLVMBuildFPToSI(backend->builder, as_dbl,
                                       backend->int_type, "v2i.trunc");
  LLVMBasicBlockRef bb_flt_end = LLVMGetInsertBlock(backend->builder);
  LLVMBuildBr(backend->builder, bb_done);

  LLVMPositionBuilderAtEnd(backend->builder, bb_done);
  LLVMValueRef phi =
      LLVMBuildPhi(backend->builder, backend->int_type, "v2i.res");
  LLVMValueRef inc[] = {pay, trunc};
  LLVMBasicBlockRef inb[] = {bb_from, bb_flt_end};
  LLVMAddIncoming(phi, inc, inb, 2);
  return phi;
}

LLVMValueRef llvm_vm_val_to_int_payload(LLVMBackend *backend,
                                        LLVMValueRef vm_val) {
  return int_payload(backend, vm_val, true);
}
LLVMValueRef llvm_vm_val_to_int_payload_etiketli(LLVMBackend *backend,
                                                 LLVMValueRef vm_val) {
  return int_payload(backend, vm_val, false);
}

// Bkz. llvm_values.hpp — bildirim ve parametre bağlama bunu PAYLAŞIYOR.
LLVMValueRef llvm_coerce_bool_tag_to_int(LLVMBackend *backend,
                                         LLVMValueRef vm_val) {
  if (!vm_val) return vm_val;
  LLVMValueRef tag =
      LLVMBuildExtractValue(backend->builder, vm_val, 0, "b2i.tag");
  LLVMValueRef is_bool = LLVMBuildICmp(
      backend->builder, LLVMIntEQ, tag,
      LLVMConstInt(backend->int32_type, /*VM_VAL_BOOL=*/2, 0), "b2i.is_bool");
  LLVMValueRef new_tag = LLVMBuildSelect(
      backend->builder, is_bool,
      LLVMConstInt(backend->int32_type, /*VM_VAL_INT=*/0, 0), tag,
      "b2i.tag.coerced");
  vm_val = LLVMBuildInsertValue(backend->builder, vm_val, new_tag, 0,
                                "b2i.bool_to_int");

  // FLOAT ise: yuku DONUSTUR, sonra etiketle. Sadece etiketi degistirmek
  // double'in BIT DESENINI tam sayi diye saklamak demekti —
  // `int elapsed = clock_ms() - start;` 4574812796478291968 basiyordu.
  // Buradaki yorum bir zamanlar "typeinfer bunu zaten uyariyor" diyordu;
  // uyarmiyordu (olculdu: `tulpar typecheck` "ok" diyor).
  LLVMValueRef tag2 =
      LLVMBuildExtractValue(backend->builder, vm_val, 0, "f2i.tag");
  LLVMValueRef is_flt = LLVMBuildICmp(
      backend->builder, LLVMIntEQ, tag2,
      LLVMConstInt(backend->int32_type, /*VM_VAL_FLOAT=*/1, 0), "f2i.is_flt");
  LLVMValueRef ipay = int_payload(backend, vm_val, false);
  // llvm_vm_val_to_int_payload dallanma acti; `vm_val`/`is_flt` degerleri
  // dallanma oncesinden geliyor, ikisi de bb_done'da hala gecerli.
  LLVMValueRef int_tag =
      LLVMConstInt(backend->int32_type, /*VM_VAL_INT=*/0, 0);
  LLVMValueRef new_tag2 = LLVMBuildSelect(backend->builder, is_flt, int_tag,
                                          tag2, "f2i.tag.coerced");
  vm_val = LLVMBuildInsertValue(backend->builder, vm_val, new_tag2, 0,
                                "f2i.tag");
  return LLVMBuildInsertValue(backend->builder, vm_val, ipay, 2,
                              "f2i.float_to_int");
}
