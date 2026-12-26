/*
 * main.c - Coklu Is Parcacikli Uretici-Tuketici Simulasyonu Ana Programi
 * Sorumlu: Is Grubu 1
 *
 * Yapilandirma dosyasini okur, A ve B sinirli tamponlarini olusturur,
 * kilitlenme izleyiciyi ve tum uretici/tuketici/hibrit is parcaciklarini
 * baslatir; t suresi doldugunda guvenli kapanis yaparak performans ve
 * kilitlenme raporlarini ekrana basar. Ayrintili olay kayitlari
 * docs/ciktilar klasorundeki log dosyasina yazilir (--verbose ile ekrana).
 */



 #include "common/buffer.h"
#include "common/deadlock.h"

#include "common/parser.h"
#include "common/utils.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LOG_DIR "docs/ciktilar"

/* Is Grubu 2 tarafindan producer.c ve consumer.c icinde tanimlanan rutinler */
extern void* producer_routine(void *arg);
extern void* consumer_routine(void *arg);



/* "configs/deney1.cfg" -> "deney1" */
static void config_name(const char *path, char *out, size_t out_len) {
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    if (backslash != NULL && (slash == NULL || backslash > slash)) {
        slash = backslash;
    }
    snprintf(out, out_len, "%s", slash != NULL ? slash + 1 : path);

    char *dot = strrchr(out, '.');
    if (dot != NULL && dot != out) {
        *dot = '\0';
    }
}

/* docs/ciktilar/<ad>_<tarih_saat>.log dosyasini acar; basarida 0 dondurur */
static int open_run_log(const char *name, char *path, size_t path_len) {
    if (mkdir(LOG_DIR, 0755) != 0 && errno != EEXIST) {
        return -1;
    }

    char stamp[32];
    time_t now = time(NULL);
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", localtime(&now));
    snprintf(path, path_len, LOG_DIR "/%s_%s.log", name, stamp);

    return log_open_file(path);
}

/* Performans ve kilitlenme raporlarini bir kez uretip hem ekrana hem loga yazar */
static void write_reports(double elapsed_sec, FILE *log_copy) {
    FILE *tmp = (log_copy != NULL) ? tmpfile() : NULL;
    FILE *out = (tmp != NULL) ? tmp : stdout;

    print_performance_report(out, elapsed_sec);
    deadlock_write_summary(out);

    if (tmp != NULL) {
        int ch;
        rewind(tmp);
        while ((ch = fgetc(tmp)) != EOF) {
            putchar(ch);
            fputc(ch, log_copy);
        }
        fclose(tmp);
        fflush(stdout);
        fflush(log_copy);
    }
}

int main(int argc, char *argv[]) {
    const char *config_path = NULL;
    bool verbose = false; /* --verbose: tum loglar ekrana (eski davranis) */

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--verbose") == 0) {
            verbose = true;
        } else {
            config_path = argv[i];
        }
    }

    if (config_path == NULL) {
        fprintf(stderr, "Kullanim: %s [--verbose] <yapilandirma_dosyasi>\n", argv[0]);
        return 1;
    }

    char name[64];
    char log_path[128];
    bool to_file = false;
    config_name(config_path, name, sizeof(name));

    if (!verbose) {
        to_file = (open_run_log(name, log_path, sizeof(log_path)) == 0);
        if (!to_file) {
            fprintf(stderr, "UYARI: log dosyasi acilamadi, loglar ekrana yazilacak\n");
        }
    }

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

    if (to_file) {
        printf("%s calisiyor (%d sn)...\n", name, config.duration_sec);
        fflush(stdout);
    }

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
    if (to_file) {
        printf("\n################ %s ################\n", name);
        printf("Yapilandirma : %s\n", config_path);
        printf("Tam log      : %s\n", log_path);
    }
    write_reports(actual_elapsed_sec, log_stream());

    /* Dinamik tampon belleklerini ve senkronizasyon nesnelerini temizle */
    buffer_destroy(buf_A);
    buffer_destroy(buf_B);



    log_set_echo(true); /* kapanis satiri ekranda da gorunsun */
    log_event("MAIN", "Sistem temiz sekilde sonlandi.");
    log_close_file();
    return 0;




}