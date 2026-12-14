#ifndef WORKER_H
#define WORKER_H

/*
 * worker.h - Uretici ve Tuketici Rutinlerinin Ortak Yardimcilari
 * Sorumlu: Is Grubu 2
 */
#include "buffer.h"

/* Adi verilen tamponun ('A' veya 'B') isaretcisini dondurur; yoksa NULL. */
BoundedBuffer* worker_get_buffer(const WorkerArgs *args, char name);

/*
 * Is parcacigini verilen sure (ms) kadar uyutur. Uzun sureler kucuk parcalara
 * bolunur; boylece simulasyon bitince is parcacigi gecikmeden kapanabilir.
 */
void worker_sleep_ms(int duration_ms);

#endif /* WORKER_H */
