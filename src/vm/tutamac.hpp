// Yerel kaynak TUTAMACLARI (StringBuilder, muteks, thread, TLS).
//
// Tulpar'da tutamac siradan bir int. 2026-12-29'a kadar o int HAM ISARETCIYDI:
// `sb_append(5, "x")`, birakilmis tutamacla `sb_append` ya da ikinci
// `mutex_destroy` dogrudan o adrese yaziyordu (SIGSEGV ya da sessiz yigin
// bozulmasi). Simdi int = kusak, tur ve dizin; tablo her kullanimda kusagi ve
// turu sinar, tutmayan tutamac yakalanabilir hatadir.
#pragma once
#include <cstdint>

enum TutamacTuru : int32_t {  // en cok 7: tutamacta 3 bit
  TUTAMAC_BOS = 0,
  TUTAMAC_SB,
  TUTAMAC_MUTEKS,
  TUTAMAC_THREAD,
  TUTAMAC_TLS,
  TUTAMAC_TLS_CTX
};

extern "C" {
// Kayit ac; tablo dolduysa 0.
int64_t tutamac_ac(TutamacTuru tur, void *p);
// Kaydin isaretcisi; tutamac 0 ise sessizce nullptr, gecersizse hata FIRLATIR.
void *tutamac_bul(int64_t h, TutamacTuru tur);
// tutamac_bul'un sessizi: gecersizse nullptr, hata firlatmaz (kilit altinda kullanilir).
void *tutamac_bak(int64_t h, TutamacTuru tur);
// tutamac_bul + kaydi kapat (ayni anda iki kapatandan yalniz biri isaretciyi alir).
void *tutamac_kapat(int64_t h, TutamacTuru tur);
}
