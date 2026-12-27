# Yapay zeka Tulpar'ı mı Rust'ı mı daha kolay yazıyor?

12 görev (stdin → stdout), iki dil, aynı istem. Model programı yazar; derlenir, bir örnek ve gizli girdilerle
çalıştırılır. Tutmazsa derleyici çıktısı ya da yanlış sonuç geri verilir, en fazla iki düzeltme.

```bash
python3 benchmarks/ai/olc.py --dogrula         # ücretsiz: görevler çözülebilir mi, denetleyici yakalıyor mu
python3 benchmarks/ai/olc.py --tahmin          # ücretsiz: maliyet aralığı
pip install anthropic
python3 benchmarks/ai/olc.py --kos --butce 10  # ÜCRETLİ; ANTHROPIC_API_KEY ister, bütçe aşılınca yeni istek yapmaz
```

Ölçülen: ilk denemede geçen, üç denemede geçen, ilk derlemede kabul edilen, çıktı belirteci, dolar.

## Okurken

- **Eşitsizlik bilerek:** Tulpar isteminde `tulpar guide` var, Rust'ta kılavuz yok. Model Rust'ı eğitiminden biliyor,
  Tulpar'ı bilmiyor. Soru "bugün bir yapay zekaya hangisini yazdırmak daha kolay" sorusu.
- Görevleri ve Tulpar çözümlerini Tulpar'ı geliştiren taraf yazdı; Rust'ın güçlü olduğu alanlar (büyük kod tabanı,
  hazır paketler, eşzamanlılık) ölçülmüyor.
- 36 konuşmada %8'den küçük farklar gürültü olabilir. Sonucu yazarken model, efor ve tekrar sayısını da yaz.
- `--kos` modelin yazdığı programı çalıştırır; kum havuzu yok, konteynerde koş.
