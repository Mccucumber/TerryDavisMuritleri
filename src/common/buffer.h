#ifndef BUFFER_H
#define BUFFER_H

#include <pthread.h>
#include <stdbool.h>

/* Paylasilan sinirli tampon (bounded buffer) veri yapisi */
typedef struct {
    char name;                // Tampon adi ('A' veya 'B')
    int *data;                // Tamsayi veri dizisi
    int capacity;             // Maksimum kapasite
    int count;                // Mevcut eleman sayisi
    int in;                   // Yazma indeksi
    int out;                  // Okuma indeksi
    pthread_mutex_t mutex;    // Kritik bolge kilidi
    pthread_cond_t not_full;  // Tampon dolu degil kosul degiskeni
    pthread_cond_t not_empty; // Tampon bos degil kosul degiskeni
} BoundedBuffer;

BoundedBuffer* buffer_create(char name, int capacity);
void buffer_destroy(BoundedBuffer *buf);
bool buffer_push(BoundedBuffer *buf, int item, const char *thread_id, int timeout_sec);
bool buffer_pop(BoundedBuffer *buf, int *item, const char *thread_id, int timeout_sec);

#endif
