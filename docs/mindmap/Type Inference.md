---
tags: [component, frontend]
---

# Type Inference

`src/typeinfer/` — AST üzerinde, codegen öncesi çalışır.

## Bilinmesi gerekenler
- Her `tulpar` / `tulpar build` çağrısında `typeinfer_emit_warnings` ön-geçişi `[typecheck]` uyarıları basar. `tulpar typecheck` aynı denetleyicinin hata modu.
- Kapatma: `--no-typecheck` veya `TULPAR_NO_TYPECHECK=1` (yeni kural şekillendirirken).
- **Enum adı ETİKETLE izlenir (`enum_name_of`; diziler 2026-12-25):** kodgen için enum = int, `Renk[]` = int[]. Etiketler: `"Renk"`, `"Renk[]"`, `""` (düz int, enum'a yazılamaz), `"?"` / `"?[]"` (enum'u **bilinmiyor**, tanı verilmez). `""` ile `"?"`ı karıştırmak ya sahte tanı ya sessiz geçiş üretir. `infer_expr`'e int / int[] dönen yeni bir ifade biçimi eklenirse `enum_name_of`'a da eklenmeli. **Diziye yazma da denetlenir** (okuma bildirilen `Renk[]`e güvendiği için yanlış değer ancak yazılırken yakalanabilir): bildirim, atama, argüman, dönüş (`enum_mismatch` dizi etiketlerini de karşılaştırır), `rs[i] = x` / `rs[i] *= x` (`check_enum_element_store`) ve `push(rs, x)` / `rs.push(x)`. Tanı yalnız **kesin** düz int / `int[]` ya da başka enum için; `[]`, `"?[]"` ve tipi dinamik (json / `array` / bilinmeyen) değer serbest, `Renk[]` → `int[]` genişletmesi de. **İzlenmeyen:** struct alanı (`p.renkler`; alan tipleri genel olarak izlenmiyor), çoklu dönüşün `return` değerleri (`return [1], 1`; skaler enum'da da öyle), jenerik çağrıda `T`nin enum'u (`ekle<T>(T[] xs, T x)` → `ekle(rs, 5)`), iç içe diziler, `int[]` takma adı üzerinden yazma (`int[] h = rs; push(h, 9)`). Fikstürler: `pass/31_enum_dizi_elemani.tpr`, `fail/39_enum_dizi_elemani.tpr`, `pass/32_enum_dizi_yazma.tpr`, `fail/40_enum_dizi_yazma.tpr`
- **Struct aritmetiği tanılanır (2026-10-02):** dilde struct için işleç yok; bilinen bir struct `+`'nın öbür tarafı dizgi değilse ya da `- * / %` operandıysa `[typecheck]`. Ölçülen sessiz sonuçlar: `p + 5` / `p * 2` → 0, `p + v` (json/var) ve `p + q` → `"P {...}5"` dizgisi (#451'den beri). Dizgi birleştirmesi (`"p=" + p`) serbest. Tipi dinamik öbür taraf ayrı cümleyle (`toString(p) + v` önerir). Fikstürler: `fail/32_struct_arithmetic.tpr`, `pass/25_struct_concat_ok.tpr`.
- **Default-arg gevşetmesi:** arg-sayısı denetimi `if (got > expected)` (eskiden `!=`); tip-denetim döngüsü `i < got && i < expected` ile sınırlı. → [[Parser]]

## İlgili
[[Parser]] · [[AOT Backend]] · [[Architecture]]
