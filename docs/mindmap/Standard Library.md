---
tags: [moc, stdlib]
---

# Standard Library (lib/)

`lib/*.tpr` derleme zamanında `src/embedded_libs.h`'a gömülür (`cmake/EmbedLibraries.cmake` → `configure_file` `embedded_libs.h.in`). `src/embedded_libs.h` generated (gitignored) — elle düzenleme; `.in` + `lib/*.tpr` düzenle.

## Gömülü modüller
[[Wings]] · [[Router]] · [[ORM]] · [[HTTP Client]] · `http_utils` · `async` · `middleware` · `socket` · `tulpar_api` · `test`

## Dizi işlevleri (yerleşik, modül değil)
`sort` / `map` / `filter` / `reduce`: `aot_sort_ptr` … (`src/vm/runtime_bindings.cpp`), bağlama `k_std_builtins` tablosundan.
Karşılaştırıcısız `sort` kutusuz depoda `std::sort`; karşılaştırıcılı yol kendi birleştirme sıralaması, çünkü tutarsız bir
kullanıcı karşılaştırıcısı `std::sort`'ta bellek dışına çıkar.

Karşılaştırıcılı yol (2026-12-28, 4 çekirdekli Xeon VM, 1M rastgele `int`; C `qsort` 101 ms): lambda 243 → 74 ms, adlı
tipli işlev 267 → 66 ms. Kazanç üç yerden: birleştirme adımı **dallanmasız** (sonuç tahmin edilemez, dallanmak adım
başına ~yarım yanlış tahmindi), hedef sıralamanın başında **bir kez** çözülüyor (tümü-int işlevde çıplak `nfp`), kutusuz
depoda 24 baytlık kutu yerine 4/8 baytlık öğe taşınıyor. Karşılaştırıcı diziye dokunabilir: kopya üzerinde sıralanır,
uzunluk ya da depo türü değiştiyse yazılmaz ve hata verilir.

## Yeni modül eklemek
1. `lib/<ad>.tpr` oluştur
2. `cmake/EmbedLibraries.cmake`'e `embed_library(...)`
3. `embedded_libs.h.in`'e slot

## ⚠️ WSL build uyarısı
`lib/*.tpr` değişince incremental build gömülüyü stale bırakabiliyor (saat kayması) → **`./build.sh clean`** gerekir. → [[Build System]]

## İlgili
[[Build System]] · [[Imports and Modules]] · [[Wings]]
