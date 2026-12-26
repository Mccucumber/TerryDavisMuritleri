#include "utils.h"
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <stdatomic.h>

/* Sistem calisma durumu bayragi (t suresi doldugunda main.c tarafindan false yapilir) */
atomic_bool system_running = true;
/*
 * Loglama ve metrik islemleri icin iki ayri mutex kullanilir.
 * Tek bir kilit kullanilsaydi ekrana yazma (I/O) islemi sirasinda
 * sayac guncelleyen is parcaciklari gereksiz yere beklemek zorunda kalirdi.
 */
static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_metrics_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Log dosyasi (NULL ise loglar ekrana yazilir), g_log_mutex ile korunur */
static FILE *g_log_file = NULL;
/* Is parcacigina ozel: yalnizca yanki isteyen parcacigin satirlari ekrana gider */
static _Thread_local bool g_log_echo = false;

/* Simulasyon baslangic zamani (milisaniye) */
static long g_start_time_ms = 0;

/* Performans olcum sayaclari (g_metrics_mutex ile korunur) */
static long g_produced_count = 0;          /* Toplam uretilen oge sayisi */
static long g_consumed_count = 0;          /* Toplam tuketilen oge sayisi */
static long long g_total_block_ms = 0;     /* Tampon dolu/bos bloke olma suresi (ms) */
static long g_block_event_count = 0;       /* Tampon bekleme (bloke) olay sayisi */
static long g_max_block_ms = 0;            /* Tek seferdeki en uzun bloke suresi (ms) */
static long long g_total_lock_wait_ms = 0; /* Kilit bekleme toplam suresi (ms) */
static long g_lock_wait_count = 0;         /* Kilit bekleme olay sayisi */

/*
 * Sistem saatini milisaniye (ms) cinsinden dondurur.
 * gettimeofday() fonksiyonu saniye ve mikrosaniye cinsinden zaman verir.
 */
long current_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000L) + (tv.tv_usec / 1000L);
}

/*
 * Simulasyon baslamadan hemen once tum performans sayaclarini ve
 * baslangic zaman damgasini sifirlar.
 */
void utils_reset_metrics(void) {
    long now = current_time_ms();

    pthread_mutex_lock(&g_log_mutex);
    g_start_time_ms = now;
    pthread_mutex_unlock(&g_log_mutex);

    pthread_mutex_lock(&g_metrics_mutex);
    g_produced_count = 0;
    g_consumed_count = 0;
    g_total_block_ms = 0;
    g_block_event_count = 0;
    g_max_block_ms = 0;
    g_total_lock_wait_ms = 0;
    g_lock_wait_count = 0;
    pthread_mutex_unlock(&g_metrics_mutex);
}

/*
 * Is parcacigi guvenli (thread-safe) ve goreceli zaman damgali loglama fonksiyonu.
 * Birden fazla is parcacigi ayni anda cikti verdiginde satirlarin birbirine
 * karismasini onlemek icin g_log_mutex kilidi kullanilir.
 */
void log_event(const char *thread_id, const char *format, ...) {
    if (format == NULL) {
        return;
    }

    long now = current_time_ms();
    const char *safe_id = (thread_id != NULL) ? thread_id : "SISTEM";

    /* Kritik bolge baslangici: ekrana yazma sirasini korur */
    pthread_mutex_lock(&g_log_mutex);

    /* Eger utils_reset_metrics cagrilmadan ilk log basildiysa baslangici ata */
    if (g_start_time_ms == 0) {
        g_start_time_ms = now;
    }
    long elapsed_ms = now - g_start_time_ms;

    FILE *out = (g_log_file != NULL) ? g_log_file : stdout;

    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);

    fprintf(out, "[+%06ld ms] [%-10s] ", elapsed_ms, safe_id);
    vfprintf(out, format, args);
    fputc('\n', out);
    /* Kilitlenme veya ani sonlanmalarda log kaybi olmamasi icin tamponu bosalt */
    fflush(out);

    /* Dosyaya yazilirken hatalar (ve istenirse diger satirlar) ekranda da gorunsun */
    if (g_log_file != NULL && (g_log_echo || strncmp(format, "HATA", 4) == 0)) {
        printf("[+%06ld ms] [%-10s] ", elapsed_ms, safe_id);
        vprintf(format, copy);
        putchar('\n');
        fflush(stdout);
    }

    va_end(copy);
    va_end(args);

    pthread_mutex_unlock(&g_log_mutex);
    /* Kritik bolge sonu */
}

int log_open_file(const char *path) {
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        return -1;
    }
    pthread_mutex_lock(&g_log_mutex);
    g_log_file = f;
    pthread_mutex_unlock(&g_log_mutex);
    return 0;
}

FILE *log_stream(void) {
    pthread_mutex_lock(&g_log_mutex);
    FILE *f = g_log_file;
    pthread_mutex_unlock(&g_log_mutex);
    return f;
}

void log_set_echo(bool echo) {
    pthread_mutex_lock(&g_log_mutex);
    g_log_echo = echo;
    pthread_mutex_unlock(&g_log_mutex);
}

void log_close_file(void) {
    pthread_mutex_lock(&g_log_mutex);
    if (g_log_file != NULL) {
        fclose(g_log_file);
        g_log_file = NULL;
    }
    pthread_mutex_unlock(&g_log_mutex);
}

/*
 * Bir uretici tampona basariyla oge eklediginde sayaci atomik olarak artirir.
 */
void metrics_record_produced(void) {
    pthread_mutex_lock(&g_metrics_mutex);
    g_produced_count++;
    pthread_mutex_unlock(&g_metrics_mutex);
}

/*
 * Bir tuketici tampondan basariyla oge cektiginde sayaci atomik olarak artirir.
 */
void metrics_record_consumed(void) {
    pthread_mutex_lock(&g_metrics_mutex);
    g_consumed_count++;
    pthread_mutex_unlock(&g_metrics_mutex);
}

/*
 * Tampon dolu veya bos oldugu icin kosul degiskeninde bloke kalinan sureyi kaydeder.
 */
void metrics_record_block_time(long blocked_ms) {
    if (blocked_ms < 0) {
        blocked_ms = 0;
    }

    pthread_mutex_lock(&g_metrics_mutex);
    g_total_block_ms += blocked_ms;
    g_block_event_count++;
    if (blocked_ms > g_max_block_ms) {
        g_max_block_ms = blocked_ms;
    }
    pthread_mutex_unlock(&g_metrics_mutex);
}

/*
 * Tampon mutex kilidini alabilmek icin beklenilen sureyi kaydeder.
 */
void metrics_record_lock_wait(long wait_ms) {
    if (wait_ms < 0) {
        wait_ms = 0;
    }

    pthread_mutex_lock(&g_metrics_mutex);
    g_total_lock_wait_ms += wait_ms;
    g_lock_wait_count++;
    pthread_mutex_unlock(&g_metrics_mutex);
}

/*
 * Simulasyon sonunda verim (throughput), bekleme/bloke sureleri ve
 * CPU kullanimi istatistiklerini ozet tablo olarak ekrana basar.
 */
void print_performance_report(FILE *out, double elapsed_sec) {
    pthread_mutex_lock(&g_metrics_mutex);
    long produced = g_produced_count;
    long consumed = g_consumed_count;
    long long total_block_ms = g_total_block_ms;
    long block_events = g_block_event_count;
    long max_block_ms = g_max_block_ms;
    long long total_lock_ms = g_total_lock_wait_ms;
    long lock_events = g_lock_wait_count;
    pthread_mutex_unlock(&g_metrics_mutex);

    double prod_throughput = (elapsed_sec > 0.0) ? ((double)produced / elapsed_sec) : 0.0;
    double cons_throughput = (elapsed_sec > 0.0) ? ((double)consumed / elapsed_sec) : 0.0;
    double avg_block_ms = (block_events > 0) ? ((double)total_block_ms / (double)block_events) : 0.0;
    double avg_lock_ms = (lock_events > 0) ? ((double)total_lock_ms / (double)lock_events) : 0.0;

    /* Surecin kullandigi toplam CPU suresini (kullanici + cekirdek) hesapla */
    struct rusage usage;
    double cpu_time_sec = 0.0;
    double cpu_percent = 0.0;
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        cpu_time_sec = (double)usage.ru_utime.tv_sec + (double)usage.ru_utime.tv_usec / 1e6 +
                       (double)usage.ru_stime.tv_sec + (double)usage.ru_stime.tv_usec / 1e6;
        if (elapsed_sec > 0.0) {
            cpu_percent = (cpu_time_sec / elapsed_sec) * 100.0;
        }
    }

    pthread_mutex_lock(&g_log_mutex);
    fprintf(out, "\n================ PERFORMANS ANALIZI RAPORU ================\n");
    fprintf(out, "Toplam Calisma Suresi         : %.2f sn\n", elapsed_sec);
    fprintf(out, "Toplam Uretilen Oge           : %ld adet (Verim: %.2f oge/sn)\n", produced, prod_throughput);
    fprintf(out, "Toplam Tuketilen Oge          : %ld adet (Verim: %.2f oge/sn)\n", consumed, cons_throughput);
    fprintf(out, "Tampon Bloke Olma Sayisi      : %ld kez\n", block_events);
    fprintf(out, "Toplam Tampon Bloke Suresi    : %lld ms\n", total_block_ms);
    fprintf(out, "Ortalama Tampon Bloke Suresi  : %.2f ms (Maks: %ld ms)\n", avg_block_ms, max_block_ms);
    fprintf(out, "Kilit Bekleme Sayisi          : %ld kez\n", lock_events);
    fprintf(out, "Ortalama Kilit Bekleme Suresi : %.2f ms (Toplam: %lld ms)\n", avg_lock_ms, total_lock_ms);
    fprintf(out, "Toplam CPU Suresi (Usr+Sys)   : %.4f sn (Ort. CPU: %%%.2f)\n", cpu_time_sec, cpu_percent);
    fprintf(out, "===========================================================\n");
    fflush(out);
    pthread_mutex_unlock(&g_log_mutex);
}