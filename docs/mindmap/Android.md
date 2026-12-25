---
tags: [platform, games]
---

# Android Hedefi

`tulpar build --target=android game.tpr out` — bir programı NativeActivity olarak
native Android uygulamasına derler. Web hedefinin **kardeşi**. Grafik/oyun bir
eklentiden gelir (tulpar-engine kendi `android_main` kabuğunu getirir; [[Eklentiler]]).
2026-11-30'a kadar tame/arcade/scene3d oyunları raylib GLES2 ile buradan derleniyordu;
o hat kaldırıldı ([[Decisions]]).

## Akış
1. Tek derlenmiş modülden **iki ABI nesnesi**: `arm64-v8a` (cihaz) + `x86_64` (emülatör),
   `llvm_backend_emit_object_for_triple` ile, **PIC reloc**.
   → Bu yüzden CMake **her** makinede hem AArch64 hem X86 LLVM backend'ini linkler.
2. NDK `clang++` ile `out_apk/lib/<abi>/libtulpargame.so` + NativeActivity manifest.
3. `android/build_runtime_android.sh` — statik arşivleri bir kez üretir → `android/dist/<abi>/`:
   `libtulpar_runtime_android.a` + `libtulpar_android_kabuk.a` (NativeActivity kabuğu:
   `runtime/android_kabuk.c` + NDK `native_app_glue`; `android_main` programın `main`'ini
   çağırır, dönünce aktiviteyi kapatır). Kabuk **yalnız eklenti kullanılmayan** programa
   linklenir (`!tulpar::ext::any_used()`) — eklenti kendi `android_main`'ini getirir, iki
   tane olmasın. Eskiden bu kabuğu raylib'in `rcore_android`'i (tame arşivi) sağlıyordu.
4. `android/package_apk.sh` — aapt2 link + STORED native libs + `zipalign -P 16` + apksigner.
5. `android/install_run.sh out.apk [--screenshot shot.png]` — adb install + `am start` + screencap.

WSL'de 2 ve 3 numaralı betikler **Windows** SDK araçlarını interop ile sürer
(`.exe`, `wslpath -w`, `%LOCALAPPDATA%\Temp`). Linux SDK için `TULPAR_ANDROID_SDK`.

## Zor öğrenilmiş kısıtlar
- **bionic'te `makecontext`/`swapcontext` YOK** — async bu yüzden uzun süre
  dışlanmıştı (`android_stubs.cpp` çağrılınca abort ediyordu). **2026-09-28'den
  beri async VAR** (K233): `runtime/tulpar_async.cpp` x86_64/AArch64'te el yazımı
  bağlam geçişi kullanıyor, ucontext istemiyor; arşive giriyor, stub kaldırıldı.
  Doğrulanan: iki ABI'de `.so` linki (`--no-undefined`) async programla temiz;
  cihazda koşum henüz ölçülmedi.
- **`.so` linki `-Wl,--no-undefined`** ile: eksik sembol **link** zamanında patlar,
  cihazda `UnsatisfiedLinkError` olarak değil.
- **x86_64 nesneleri PIC olmalı**, yoksa `R_X86_64_32 cannot be used against local symbol`.
- **`-Wl,-z,max-page-size=16384`** — Android 15+ 16KB sayfa imajları.
- **Derleme önbelleği tuzağı:** hedef `<out>_apk/` üretir, `<out>` değil. Önbellek `<out>`
  stat'lediği için önceden var olan bir dizin **tüm derlemeyi sessizce atlatıyordu** (düzeltildi).
- **`wasm/dist` ve `android/dist` bayat kalır:** runtime'a yeni sembol eklenince
  bu arşivler elle yeniden derlenmedikçe link hatası verir; `tests/dist_archive_audit.py`
  eksikleri adıyla sayar. → [[Roadmap]]
- **Kabuksuz program `android_main`'siz kalır:** tame kaldırılırken ilk denemede eklentisiz
  her Android programı giriş noktasını kaybediyordu (raylib sağlıyordu). `build.sh suites`
  Android dumanı artık düz bir `print` programını iki ABI için linkler — kabuk arşivi eksikse kırmızı.

## Doğrulama
Yerel pencere **açılmaz**; `install_run.sh --screenshot` cihazda `adb screencap` alır.
Görsel/oynanış testini kullanıcı yapar. → [[Testing]]

## İlgili
[[Eklentiler]] · [[Build System]] · [[Cross-platform]] · [[Decisions]]
