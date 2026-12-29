# benchmarks/genis — gündelik kalıplar

`benchmarks/fair` çekirdek döngüleri ölçer. Buradaki 26 program onun dışında kalan sıradan işleri ölçer: metin
gezme, sözlük, JSON, kayıt listesi, `map`/`filter`, iç içe dizi, ağaç, çizge, dosya, sayı↔metin, thread.
Aynı işi Tulpar, C, Rust ve Go'da yapan dörtlüler: `<ad>.tpr/.c/.rs/.go`.

```bash
python3 benchmarks/genis/kos.py                       # hepsi, 5 tekrar
python3 benchmarks/genis/kos.py --yalniz lcs,cizge    # seçme
python3 benchmarks/genis/kos.py --taban <eski tulpar> # iki derleyici yan yana
```

- **Derleme:** `gcc -O2`, `rustc -O -C target-cpu=x86-64`, `go build`, `tulpar build`. JSON'da Rust `serde_json`
  (cargo, ağ ister), Go `encoding/json`, C depodaki cJSON kullanır.
- **Ölçüm:** her turda sıra döner, ilk tur sayılmaz; ortanca (en iyi–en kötü) ve tepe RSS yazılır. Çıktılar aynı
  değilse satır `GECERSIZ` olur ve çıkış kodu 1'dir. `oran` = Tulpar / en hızlı rakip.
- **Kural:** Tulpar programı sıradan bir kullanıcının yazacağı gibi; ötekiler o dilin deyimsel, gereksiz kopyasız
  hali. Bir dile özel hüner yok. `BENCH_N` iş miktarını değiştirir.
- `sozlukint` C sürümü tek iş için yazılmış açık adresli tablodur; Rust/Go standart sözlük kullanır.
- Sonuçlar ve hangi açığın neden durduğu: `docs/mindmap/Performance.md`, "Gündelik kalıplar".
