---
tags: [component, frontend]
---

# Type Inference

`src/typeinfer/` — AST üzerinde, codegen öncesi çalışır.

## Bilinmesi gerekenler
- Her `tulpar` / `tulpar build` çağrısında `typeinfer_emit_warnings` ön-geçişi `[typecheck]` uyarıları basar. `tulpar typecheck` aynı denetleyicinin hata modu.
- Kapatma: `--no-typecheck` veya `TULPAR_NO_TYPECHECK=1` (yeni kural şekillendirirken).
- **Enum adı ETİKETLE izlenir (`enum_name_of`; diziler 2026-12-25):** kodgen için enum = int, `Renk[]` = int[]. Etiketler: `"Renk"`, `"Renk[]"`, `""` (düz int, enum'a yazılamaz), `"?"` / `"?[]"` (enum'u **bilinmiyor**, tanı verilmez). `""` ile `"?"`ı karıştırmak ya sahte tanı ya sessiz geçiş üretir. `infer_expr`'e int / int[] dönen yeni bir ifade biçimi eklenirse `enum_name_of`'a da eklenmeli. **Diziye yazma (2026-12-26):** bildirim, atama, argüman, dönüş, `rs[0] = v` ve `push(rs, v)` / `rs.push(v)` `enum_mismatch`'ten geçer; `[]`, `"?[]"` ve tipi dinamik (json/var/array) değere tanı yok, `Renk[]` → `int[]` serbest. İki tuzak: `Renk[4] rs;` ayrıştırıcıda `[0,0,0,0]` olur, dolgu sıfırları enum adını taşımalı; lambdanın `return`u çevreleyen fonksiyonun enum dönüşüyle denetlenmez. **İzlenmeyen:** elemana bileşik atama (`rs[0] *= 2`, `rs[0] += Sekil.KARE`), struct alanındaki dizi, `int[]`e genişletilip oradan yazma (takma ad), jenerik parametre (`ekle<T>(T[] xs, T x)`). Fikstürler: `pass/31_enum_dizi_elemani.tpr`, `pass/32_enum_dizi_yazma.tpr`, `fail/39_enum_dizi_elemani.tpr`, `fail/40_enum_dizi_yazma.tpr`
- **Struct aritmetiği tanılanır (2026-10-02):** dilde struct için işleç yok; bilinen bir struct `+`'nın öbür tarafı dizgi değilse ya da `- * / %` operandıysa `[typecheck]`. Ölçülen sessiz sonuçlar: `p + 5` / `p * 2` → 0, `p + v` (json/var) ve `p + q` → `"P {...}5"` dizgisi (#451'den beri). Dizgi birleştirmesi (`"p=" + p`) serbest. Tipi dinamik öbür taraf ayrı cümleyle (`toString(p) + v` önerir). Fikstürler: `fail/32_struct_arithmetic.tpr`, `pass/25_struct_concat_ok.tpr`.
- **Kapsam (2026-12-25):** sembol tablosu düz; `ScopeGuard` blok, `for` ve fonksiyonda (parametreler) içeride **bildirilen** adların eski kaydını (tip, enum, future) kapsam bitince geri koyar. Tablonun tamamı geri alınmaz: dıştaki değişkene içeriden yapılan `move`/future ataması kalıcıdır. Blok açmayan gövde (`if (c) int x = 1;`) kapsam da açmaz — kodgen de öyle. `for-in` ve `try/catch` gövdeleri `infer_stmt`'te **hiç gezilmiyor**, yani oradaki tip hataları tanılanmaz. Fikstürler: `pass/29_blok_kapsami.tpr`, `fail/37_blok_kapsami.tpr`.
- **Default-arg gevşetmesi:** arg-sayısı denetimi `if (got > expected)` (eskiden `!=`); tip-denetim döngüsü `i < got && i < expected` ile sınırlı. → [[Parser]]

## İlgili
[[Parser]] · [[AOT Backend]] · [[Architecture]]
