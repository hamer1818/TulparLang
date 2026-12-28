#ifndef TULPAR_PLATFORM_MEMORY_H
#define TULPAR_PLATFORM_MEMORY_H

// Buyuk tamponlar icin isletim sistemine verilen ipuclari. Hepsi IPUCU:
// basarisiz olursa ya da platformda karsiligi yoksa hicbir sey degismez.

#include "platform.h"

#if PLATFORM_LINUX
#include <sys/mman.h>
#include <unistd.h>
#endif

// Bu boyun altinda buyuk sayfa istenmez: 2 MB'lik sayfaya yuvarlama kucuk
// tamponda bellek israfi olur.
#define TULPAR_BUYUK_SAYFA_ESIGI ((size_t)4 << 20)

// [p, p + n)'i tasiyan sayfalar icin 2 MB'lik sayfa ister (Linux,
// transparent_hugepage=madvise iken etkili). Rastgele erisilen buyuk tabloda
// TLB iskasini ve sayfa hatasi sayisini dusurur.
//
// Aralik sayfa sinirina DISARI yuvarlanir. Icteki 2 MB hizali parcayi
// isaretlemek yeterli gorunur ama mmap'li tamponu uc ayri bolgeye boler ve
// mremap birden cok bolgeyi tasiyamaz: sonraki realloc kopyalamaya duserdi.
static inline void tulpar_buyuk_sayfa_iste(void *p, size_t n) {
#if PLATFORM_LINUX && defined(MADV_HUGEPAGE)
  if (!p || n < TULPAR_BUYUK_SAYFA_ESIGI) return;
  const long sayfa = sysconf(_SC_PAGESIZE);
  if (sayfa <= 0) return;
  const uintptr_t bas = (uintptr_t)p & ~((uintptr_t)sayfa - 1);
  (void)madvise((void *)bas, (uintptr_t)p + n - bas, MADV_HUGEPAGE);
#else
  (void)p;
  (void)n;
#endif
}

#endif // TULPAR_PLATFORM_MEMORY_H
