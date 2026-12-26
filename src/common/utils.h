#ifndef UTILS_H
#define UTILS_H
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>

/*
    Sistemde çalışan parçacıkların durumlarını, kullandıkları kaynakları atomik şekilde basma için mutex kullanan
    loglama fonksiyonları ve ürün sayısı arttırma işlemleri içerir. system_running ifades deney için belirtilen süre
    sonunda başka bir yerde tanımlanmıştır ve false yapılacaktır başka yerde tanımlandığı için extern olarak tanımlanan
    bu değişken aynı zamanda compiler taraafından optimize edili while true yapısına dönüştürülmemesi için
    atomic_bool etiketiyle yazılmıştır. Methodlar içerisinde mümkün oldukça atomik işlemler yapılmaya çalışılmış,
    c kütüphanesinin static olan ifadeleri mutex içinde halledilmeye çalışılmıştır.
    */
extern atomic_bool system_running;

/* --- Temel Zaman ve Loglama Arayuzu (Mevcut Imzalar Korunmustur) --- */
void log_event(const char *thread_id, const char *format, ...);
long current_time_ms(void);
void print_performance_report(FILE *out, double elapsed_sec);

/* --- Log Dosyasi Arayuzu --- */
/* Acildiktan sonra log_event ekrana degil bu dosyaya yazar ("HATA" ile
   baslayan mesajlar ekrana da basilir). Basarida 0, hatada -1 dondurur. */
int log_open_file(const char *path);
/* true iken CAGIRAN is parcaciginin log satirlari dosyaya ek olarak ekrana da
   yazilir; diger is parcaciklarini etkilemez */
void log_set_echo(bool echo);
void log_close_file(void);
/* Acik log dosyasi; yoksa NULL */
FILE *log_stream(void);

/* --- Performans Metrikleri Kayit ve Sifirlama Arayuzu --- */
void utils_reset_metrics(void);
void metrics_record_produced(void);
void metrics_record_consumed(void);
void metrics_record_block_time(long blocked_ms);
void metrics_record_lock_wait(long wait_ms);

#endif /* UTILS_H */