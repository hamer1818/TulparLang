---
tags: [component, frontend]
---

# Type Inference

`src/typeinfer/` — AST üzerinde, codegen öncesi çalışır.

## Bilinmesi gerekenler
- Her `tulpar` / `tulpar build` çağrısında `typeinfer_emit_warnings` ön-geçişi `[typecheck]` uyarıları basar. `tulpar typecheck` aynı denetleyicinin hata modu.
- Kapatma: `--no-typecheck` veya `TULPAR_NO_TYPECHECK=1` (yeni kural şekillendirirken).
- **Enum adı ETİKETLE izlenir (`enum_name_of`; diziler 2026-12-25):** kodgen için enum = int, `Renk[]` = int[]. Etiketler: `"Renk"`, `"Renk[]"`, `""` (düz int, enum'a yazılamaz), `"?"` / `"?[]"` (enum'u **bilinmiyor**, tanı verilmez). `""` ile `"?"`ı karıştırmak ya sahte tanı ya sessiz geçiş üretir. `infer_expr`'e int / int[] dönen yeni bir ifade biçimi eklenirse `enum_name_of`'a da eklenmeli. **Diziye yazma da denetlenir** (okuma bildirilen `Renk[]`e güvendiği için yanlış değer ancak yazılırken yakalanabilir): bildirim, atama, argüman, dönüş (`enum_mismatch` dizi etiketlerini de karşılaştırır), `rs[i] = x` / `rs[i] *= x` (`check_enum_element_store`) ve `push(rs, x)` / `rs.push(x)`. Tanı yalnız **kesin** düz int / `int[]` ya da başka enum için; `[]`, `"?[]"` ve tipi dinamik (json / `array` / bilinmeyen) değer serbest, `Renk[]` → `int[]` genişletmesi de. **İzlenmeyen:** struct alanı (`p.renkler`; alan tipleri genel olarak izlenmiyor), çoklu dönüşün `return` değerleri (`return [1], 1`; skaler enum'da da öyle), jenerik çağrıda `T`nin enum'u (`ekle<T>(T[] xs, T x)` → `ekle(rs, 5)`), iç içe diziler, `int[]` takma adı üzerinden yazma (`int[] h = rs; push(h, 9)`). Fikstürler: `pass/31_enum_dizi_elemani.tpr`, `fail/39_enum_dizi_elemani.tpr`, `pass/33_enum_dizi_yazma.tpr`, `fail/41_enum_dizi_yazma.tpr`
- **Struct aritmetiği tanılanır (2026-10-02):** dilde struct için işleç yok; bilinen bir struct `+`'nın öbür tarafı dizgi değilse ya da `- * / %` operandıysa `[typecheck]`. Ölçülen sessiz sonuçlar: `p + 5` / `p * 2` → 0, `p + v` (json/var) ve `p + q` → `"P {...}5"` dizgisi (#451'den beri). Dizgi birleştirmesi (`"p=" + p`) serbest. Tipi dinamik öbür taraf ayrı cümleyle (`toString(p) + v` önerir). Fikstürler: `fail/32_struct_arithmetic.tpr`, `pass/25_struct_concat_ok.tpr`.
- **Kapsam (2026-12-25):** sembol tablosu düz; `ScopeGuard` blok, `for` ve fonksiyonda (parametreler) içeride **bildirilen** adların eski kaydını (tip, enum, future) kapsam bitince geri koyar. Tablonun tamamı geri alınmaz: dıştaki değişkene içeriden yapılan `move`/future ataması kalıcıdır. Blok açmayan gövde (`if (c) int x = 1;`) kapsam da açmaz — kodgen de öyle. Fikstürler: `pass/29_blok_kapsami.tpr`, `fail/37_blok_kapsami.tpr`.
- **"Henüz başlatılmadı" ve kapsam (2026-12-25):** üst düzey denetim, ad açık bir iç kapsamın yereliyse susar (`is_scoped_local`). Yerellik bildirimle değil sembol **yazılınca** başlar (`ShadowedSymbol::bound`): `{ int x = x + 1; }`da sağdaki `x` hâlâ global ve çalışma zamanında 0 (ölçüldü). Fikstürler: `pass/32_ic_kapsam_global_sirasi.tpr`, `fail/40_ic_kapsam_global_sirasi.tpr`.
- **for-in ve try/catch (2026-12-25):** iki düğümün `infer_stmt`'te dalı yoktu, ifade yoluna düşüp gövdeleri denetlenmiyordu. Artık geziliyor; döngü/catch değişkeni `declare_implicit` ile kendi `ScopeGuard`'ında bildirilir (tip, enum, future izi birlikte). Döngü değişkeni eleman tipini alır, `catch` değişkeni UNKNOWN, `finally` dış kapsamda. `Renk[]` üzerinde döngü değişkeni dizinin eleman enum etiketini de alır (`enum_elem_tag`). Korpusta 0 yeni tanı; taramanın kör olmadığı, 65 for-in + 109 try + 109 catch gövdesinin hepsine hata enjekte edilip hepsi yakalanarak doğrulandı. Fikstürler: `pass/30_for_in_try_govdesi.tpr`, `fail/38_for_in_try_govdesi.tpr`.
- **Default-arg gevşetmesi:** arg-sayısı denetimi `if (got > expected)` (eskiden `!=`); tip-denetim döngüsü `i < got && i < expected` ile sınırlı. → [[Parser]]

## İlgili
[[Parser]] · [[AOT Backend]] · [[Architecture]]
