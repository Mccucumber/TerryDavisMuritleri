#ifndef BUFFER_H
#define BUFFER_H

#include "parser.h"
#include <pthread.h>
#include <stdbool.h>

/* Paylasilan sinirli tampon (bounded buffer) veri yapisi */
typedef struct {
    char name;                /* Tampon adi ('A' veya 'B') */
    int *data;                /* Dairesel kuyruk tamsayi veri dizisi */
    int capacity;             /* Maksimum eleman kapasitesi */
    int count;                /* Tampondaki mevcut eleman sayisi */
    int in;                   /* Yeni verinin yazilacagi indeks */
    int out;                  /* Verinin okunacagi indeks */
    pthread_mutex_t mutex;    /* Kritik bolge kilidi */
    pthread_cond_t not_full;  /* Tampon dolu degil kosul degiskeni (ureticiler bekler) */
    pthread_cond_t not_empty; /* Tampon bos degil kosul degiskeni (tuketiciler bekler) */
} BoundedBuffer;

/*
 * Uretici, tuketici ve hibrit is parcaciklarina pthread_create ile
 * aktarilan ortak parametre yapisi (Is Grubu 1 ve Is Grubu 2 arayuzu).
 */
typedef struct {
    const ThreadConfig *config; /* Is parcaciginin rol, tampon ve periyot ayarlari */
    BoundedBuffer *buf_A;       /* Paylasilan A tamponu isaretcisi */
    BoundedBuffer *buf_B;       /* Paylasilan B tamponu isaretcisi */
    int duration_sec;           /* Toplam simulasyon suresi (saniye) */
} WorkerArgs;

/* Tampon olusturma ve bellek/senkronizasyon kaynaklarini serbest birakma */
BoundedBuffer* buffer_create(char name, int capacity);
void buffer_destroy(BoundedBuffer *buf);

/* Thread-safe veri ekleme (push) ve veri cekme (pop) islemleri */
bool buffer_push(BoundedBuffer *buf, int item, const char *thread_id, int timeout_sec);
bool buffer_pop(BoundedBuffer *buf, int *item, const char *thread_id, int timeout_sec);

/* Simulasyon suresi (t) doldugunda tamponda uyuyan tum is parcaciklarini uyandirir */
void buffer_wake_all(BoundedBuffer *buf);

#endif /* BUFFER_H */