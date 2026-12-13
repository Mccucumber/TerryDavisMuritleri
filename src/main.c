/*
 * main.c - Coklu Is Parcacikli Uretici-Tuketici Simulasyonu Ana Programi
 * Sorumlu: Is Grubu 1
 *
 * Yapilandirma dosyasini okur, A ve B sinirli tamponlarini olusturur,
 * kilitlenme izleyiciyi ve tum uretici/tuketici/hibrit is parcaciklarini
 * baslatir; t suresi doldugunda guvenli kapanis yaparak performans ve
 * kilitlenme raporlarini ekrana basar.
 */



 #include "common/buffer.h"
#include "common/deadlock.h"

#include "common/parser.h"
#include "common/utils.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Is Grubu 2 tarafindan producer.c ve consumer.c icinde tanimlanan rutinler */
extern void* producer_routine(void *arg);
extern void* consumer_routine(void *arg);



int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Kullanim: %s <yapilandirma_dosyasi>\n", argv[0]);
        return 1;
    }

    const char *config_path = argv[1];

    /* Yapilandirma yapisini sifirla (henuz doldurulmamis alanlara karsi guvenlik) */
    SystemConfig config;
    memset(&config, 0, sizeof(SystemConfig));

    log_event("MAIN", "Sistem baslatiliyor: %s", config_path);

    if (parse_config_file(config_path, &config) != 0) {
        log_event("MAIN", "HATA: Yapilandirma dosyasi okunamadi: %s", config_path);
        return 1;
    }

    if (config.thread_count < 0 || config.thread_count > MAX_THREADS) {
        log_event("MAIN", "HATA: Gecersiz is parcacigi sayisi (%d)", config.thread_count);
        return 1;
    }

    /* Is Grubu 2 parser taslagi henuz bos ise guvenli sekilde bilgilendirip cik */
    if (config.cap_A <= 0 && config.cap_B <= 0 && config.thread_count == 0) {
        log_event("MAIN", "Bilgi: Yapilandirma bos dondu (parser modulu bekleniyor).");
        return 0;
    }

    log_event("MAIN", "Yapilandirma yuklendi -> A[%d], B[%d], Sure: %d sn, Is parcacigi: %d",
              config.cap_A, config.cap_B, config.duration_sec, config.thread_count);

    /* Olcum sayaclarini ve kilitlenme izleme modulunu baslat */
    system_running = true;
    utils_reset_metrics();
    deadlock_monitor_init();

    /* Paylasilan A ve B sinirli tamponlarini olustur */
    BoundedBuffer *buf_A = (config.cap_A > 0) ? buffer_create('A', config.cap_A) : NULL;
    BoundedBuffer *buf_B = (config.cap_B > 0) ? buffer_create('B', config.cap_B) : NULL;

    if ((config.cap_A > 0 && buf_A == NULL) || (config.cap_B > 0 && buf_B == NULL)) {
        log_event("MAIN", "HATA: Tamponlar icin bellek ayrilamadi.");
        system_running = false;
        deadlock_monitor_destroy();
        buffer_destroy(buf_A);


        buffer_destroy(buf_B);
        return 1;
    }

    pthread_t tids[MAX_THREADS];
    WorkerArgs worker_args[MAX_THREADS];
    int started_threads = 0;
    long sim_start_ms = current_time_ms();

    /* Yapilandirmadaki her is parcacigini rolune uygun rutinle baslat */
    for (int i = 0; i < config.thread_count; i++) {
        const ThreadConfig *tc = &config.threads[i];

        worker_args[i].config = tc;
        worker_args[i].buf_A = buf_A;
        worker_args[i].buf_B = buf_B;
        worker_args[i].duration_sec = config.duration_sec;

        void *(*entry_fn)(void *) = NULL;
        if (tc->role == THREAD_PRODUCER) {
            entry_fn = producer_routine;
        } else {
            /* THREAD_CONSUMER ve THREAD_HYBRID ayni rutini kullanir */
            entry_fn = consumer_routine;
        }

        int rc = pthread_create(&tids[started_threads], NULL, entry_fn, &worker_args[i]);
        if (rc != 0) {
            log_event("MAIN", "HATA: %s is parcacigi olusturulamadi (kod: %d)", tc->id, rc);
            break;
        }

        started_threads++;
    }

    log_event("MAIN", "%d/%d is parcacigi baslatildi, simulasyon calisiyor...",
              started_threads, config.thread_count);

    /* Belirlenen t suresi boyunca ana is parcacigini beklet */
    if (started_threads > 0 && config.duration_sec > 0) {
        sleep((unsigned int)config.duration_sec);
    }

    /* --- Guvenli Kapanis (Graceful Shutdown) Sirasi --- */
    log_event("MAIN", "Simulasyon suresi doldu, is parcaciklari durduruluyor...");
    system_running = false;

    /* Dolu veya bos tamponlarda uyuyan tum is parcaciklarini topluca uyandir */
    buffer_wake_all(buf_A);
    buffer_wake_all(buf_B);

    /* Tum is parcaciklarinin islerini bitirip kapanmasini bekle */
    for (int i = 0; i < started_threads; i++) {
        pthread_join(tids[i], NULL);
    }

    double actual_elapsed_sec = (double)(current_time_ms() - sim_start_ms) / 1000.0;

    /* Arka plandaki kilitlenme izleyiciyi durdur ve ozet raporlari bas */
    deadlock_monitor_destroy();
    print_performance_report(actual_elapsed_sec);
    deadlock_print_summary();

    /* Dinamik tampon belleklerini ve senkronizasyon nesnelerini temizle */
    buffer_destroy(buf_A);
    buffer_destroy(buf_B);



    log_event("MAIN", "Sistem temiz sekilde sonlandi.");
    return 0;




}