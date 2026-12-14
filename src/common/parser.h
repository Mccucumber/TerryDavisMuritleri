#ifndef PARSER_H
#define PARSER_H

#include <stdbool.h>

/*
 * parser.h - Yapilandirma Dosyasi Ayristiricisi Arayuzu
 * Sorumlu: Is Grubu 2
 *
 * Desteklenen satirlar ("//" sonrasi yorumdur, bosluklar onemsizdir):
 *   A[22]          A tamponunun boyutu (B icin B[12])
 *   t:60           calisma suresi (saniye)
 *   P1>A           P1 ureticisi A tamponuna uretir
 *   A>C1           C1 tuketicisi A tamponundan tuketir
 *   B>C3>A         C3 hibrittir: B'den tuketir, A'ya uretir
 *   P1:2           P1'in calisma periyodu (milisaniye)
 *   mode:deadlock  hibritler iki tamponun kilidini ic ice alir (Deney 3)
 */

/* Yapilandirmada tanimlanabilecek en fazla is parcacigi sayisi */
#define MAX_THREADS 64

typedef enum {
    THREAD_PRODUCER,
    THREAD_CONSUMER,
    THREAD_HYBRID /* Hem tuketip hem ureten is parcacigi (orn: B>C3>A) */
} ThreadRole;

typedef struct {
    char id[16];      /* Orn: "P1", "C1", "C3" */
    ThreadRole role;  /* Is parcacigi rolu */
    char input_buf;   /* Tuketim yaptigi tampon ('A', 'B' veya '\0') */
    char output_buf;  /* Uretim yaptigi tampon ('A', 'B' veya '\0') */
    int interval_ms;  /* Uretim/tuketim periyodu (ms) */
    bool nested_lock; /* true: hibrit, girdi kilidini tutarken cikti kilidini de ister */
} ThreadConfig;

typedef struct {
    int cap_A;        /* A tamponu boyutu (tanimlanmadiysa 0) */
    int cap_B;        /* B tamponu boyutu (tanimlanmadiysa 0) */
    int duration_sec; /* Toplam calisma suresi (t) */
    int thread_count; /* Toplam is parcacigi sayisi */
    ThreadConfig threads[MAX_THREADS];
} SystemConfig;

/*
 * Dosyayi okur, dogrular ve config yapisini doldurur.
 * Donus: 0 = basarili, -1 = hata (nedeni loglanir, config degistirilmez).
 */
int parse_config_file(const char *filepath, SystemConfig *config);

#endif /* PARSER_H */
