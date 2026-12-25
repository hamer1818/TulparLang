// Android NativeActivity kabugu — eklenti KULLANMAYAN programlar icin.
//
// `tulpar build --target=android` bir paylasimli kutuphane (libtulpargame.so)
// uretir; Android onu NativeActivity olarak yukler ve giris noktasi
// ANativeActivity_onCreate'tir (native_app_glue) -> android_main. Tulpar
// programinin kendisi yalniz `main` tanimlar. Bu dosya ikisini baglar:
// android_main programin main'ini cagirir, main donunce aktiviteyi kapatir.
//
// 2026-11-30'a kadar bu kabugu raylib'in rcore_android.c'si sagliyordu (tame
// arsivi her eklentisiz Android programina baglaniyordu). tame hatti
// kaldirildi; kabuk tek basina burada kaldi. NativeActivity kabugunu KENDISI
// getiren bir eklenti (ornegin tulpar-engine) kullanildiginda bu arsiv
// baglanmaz (aot_pipeline.cpp, android yolu) — iki android_main olmasin.
//
// Arsiv: android/build_runtime_android.sh -> libtulpar_android_kabuk.a
// (bu dosya + NDK'nin android_native_app_glue.c'si).
#include <android/log.h>
#include <android_native_app_glue.h>

extern int main(int argc, char *argv[]);

void android_main(struct android_app *app) {
    char arg0[] = "tulpar";  // argv[] degistirilebilir olmali
    char *argv[] = {arg0, 0};
    int rc = main(1, argv);
    __android_log_print(ANDROID_LOG_INFO, "tulpar", "main dondu (%d), aktivite kapatiliyor", rc);

    ANativeActivity_finish(app->activity);
    // Sistem destroy isteyene kadar olaylari bosalt; dondurmeden cikmak
    // native_app_glue'nun yarim kalmis yasam dongusu olaylarini kilitlerdi.
    while (!app->destroyRequested) {
        int events = 0;
        struct android_poll_source *source = 0;
        while (ALooper_pollOnce(0, 0, &events, (void **)&source) > ALOOPER_POLL_TIMEOUT) {
            if (source) source->process(app, source);
        }
    }
}
