---
tags: [component, frontend]
---

# Type Inference

`src/typeinfer/` — AST üzerinde, codegen öncesi çalışır.

## Bilinmesi gerekenler
- Her `tulpar` / `tulpar build` çağrısında `typeinfer_emit_warnings` ön-geçişi `[typecheck]` uyarıları basar. `tulpar typecheck` aynı denetleyicinin hata modu.
- Kapatma: `--no-typecheck` veya `TULPAR_NO_TYPECHECK=1` (yeni kural şekillendirirken).
- **Struct aritmetiği tanılanır (2026-10-02):** dilde struct için işleç yok; bilinen bir struct `+`'nın öbür tarafı dizgi değilse ya da `- * / %` operandıysa `[typecheck]`. Ölçülen sessiz sonuçlar: `p + 5` / `p * 2` → 0, `p + v` (json/var) ve `p + q` → `"P {...}5"` dizgisi (#451'den beri). Dizgi birleştirmesi (`"p=" + p`) serbest. Tipi dinamik öbür taraf ayrı cümleyle (`toString(p) + v` önerir). Fikstürler: `fail/32_struct_arithmetic.tpr`, `pass/25_struct_concat_ok.tpr`.
- **Kapsam (2026-12-25):** sembol tablosu düz; `ScopeGuard` blok, `for` ve fonksiyonda (parametreler) içeride **bildirilen** adların eski kaydını (tip, enum, future) kapsam bitince geri koyar. Tablonun tamamı geri alınmaz: dıştaki değişkene içeriden yapılan `move`/future ataması kalıcıdır. Blok açmayan gövde (`if (c) int x = 1;`) kapsam da açmaz — kodgen de öyle. Fikstürler: `pass/29_blok_kapsami.tpr`, `fail/37_blok_kapsami.tpr`.
- **for-in ve try/catch (2026-12-25):** iki düğümün `infer_stmt`'te dalı yoktu, ifade yoluna düşüp gövdeleri denetlenmiyordu. Artık geziliyor; döngü/catch değişkeni `declare_implicit` ile kendi `ScopeGuard`'ında bildirilir (tip, enum, future izi birlikte). Döngü değişkeni eleman tipini alır, `catch` değişkeni UNKNOWN, `finally` dış kapsamda. **Tuzak:** `Renk[]` ayrıştırıcıda `int[]`e katlanıyor ve enum adı kayboluyor; döngü değişkenine "düz int" demek `for (r in renkler) { Renk t = r; }`yi yanlış reddediyordu, bu yüzden adı "belirsiz" (`kEnumBelirsiz`) tutulur. Dizi indeksinde (`Renk t = rs[0]`) aynı yanlış tanı hâlâ var. Korpusta 0 yeni tanı; taramanın kör olmadığı, 65 for-in + 109 try + 109 catch gövdesinin hepsine hata enjekte edilip hepsi yakalanarak doğrulandı. Fikstürler: `pass/30_for_in_try_govdesi.tpr`, `fail/38_for_in_try_govdesi.tpr`.
- **Default-arg gevşetmesi:** arg-sayısı denetimi `if (got > expected)` (eskiden `!=`); tip-denetim döngüsü `i < got && i < expected` ile sınırlı. → [[Parser]]

## İlgili
[[Parser]] · [[AOT Backend]] · [[Architecture]]
