/*
 * worker.c - Uretici ve Tuketici Rutinlerinin Ortak Yardimcilari
 * Sorumlu: Is Grubu 2
 */
#include "worker.h"
#include "utils.h"

#include <stddef.h>
#include <unistd.h>

/* Kesintisiz en uzun uyku (ms); kapanis en fazla bu kadar gecikir */
#define SLEEP_SLICE_MS 100

BoundedBuffer* worker_get_buffer(const WorkerArgs *args, char name)
{
    if (name == 'A') {
        return args->buf_A;
    }
    if (name == 'B') {
        return args->buf_B;
    }
    return NULL;
}

void worker_sleep_ms(int duration_ms)
{
    /* sleep() saniye ile calistigi icin milisaniyelik bekleme usleep() ile yapilir */
    while (duration_ms > 0 && system_running) {
        int slice = (duration_ms < SLEEP_SLICE_MS) ? duration_ms : SLEEP_SLICE_MS;
        usleep((useconds_t)slice * 1000U);
        duration_ms -= slice;
    }
}
