#include "buffer.h"
#include "deadlock.h"
#include "utils.h"
#include <stdlib.h>

/*
 * Verilen isim ve kapasite ile yeni bir dairesel sinirli tampon olusturur.
 * Dinamik bellek (heap) uzerinde yer ayirir ve mutex ile kosul degiskenlerini baslatir.
 */
BoundedBuffer* buffer_create(char name, int capacity) {
    if (capacity <= 0) {
        return NULL;
    }

    BoundedBuffer *buf = (BoundedBuffer *)malloc(sizeof(BoundedBuffer));
    if (buf == NULL) {
        return NULL;
    }

    buf->data = (int *)malloc(sizeof(int) * (size_t)capacity);
    if (buf->data == NULL) {
        free(buf);
        return NULL;
    }

    buf->name = name;
    buf->capacity = capacity;
    buf->count = 0;
    buf->in = 0;
    buf->out = 0;

    /* Dinamik yapilarda senkronizasyon nesneleri *_init fonksiyonlariyla baslatilir */
    if (pthread_mutex_init(&buf->mutex, NULL) != 0) {
        free(buf->data);
        free(buf);
        return NULL;
    }

    if (pthread_cond_init(&buf->not_full, NULL) != 0) {
        pthread_mutex_destroy(&buf->mutex);
        free(buf->data);
        free(buf);
        return NULL;
    }

    if (pthread_cond_init(&buf->not_empty, NULL) != 0) {
        pthread_cond_destroy(&buf->not_full);
        pthread_mutex_destroy(&buf->mutex);
        free(buf->data);
        free(buf);
        return NULL;
    }

    return buf;
}

/*
 * Tampona ait mutex, kosul degiskenleri ve dinamik dizileri temizler.
 * Tum is parcaciklari sonlandiktan (pthread_join) sonra cagrilmalidir.
 */
void buffer_destroy(BoundedBuffer *buf) {
    if (buf == NULL) {
        return;
    }

    pthread_cond_destroy(&buf->not_empty);
    pthread_cond_destroy(&buf->not_full);
    pthread_mutex_destroy(&buf->mutex);
    free(buf->data);
    free(buf);
}

/*
 * Tampona guvenli sekilde bir tamsayi ekler.
 * Tampon doluysa yer acilana, zaman asimi dolana veya sistem durdurulana kadar bekler.
 */
bool buffer_push(BoundedBuffer *buf, int item, const char *thread_id, int timeout_sec) {
    if (buf == NULL || !system_running) {
        return false;
    }

    const char *tid = (thread_id != NULL) ? thread_id : "ANON";

    /* Kritik bolge kilidini alirken gecen sureyi olc ve deadlock modulune bildir */
    long lock_t0 = current_time_ms();
    deadlock_lock(tid, &buf->mutex, buf->name, false);
    metrics_record_lock_wait(current_time_ms() - lock_t0);

    /* Tampon tamamen doluysa yer acilana kadar kosul degiskeninde uyu */
    if (buf->count == buf->capacity && system_running) {
        long block_t0 = current_time_ms();

        /* Spurious wakeup (sahte uyanma) riskine karsi 'if' degil 'while' kullanilir */
        while (buf->count == buf->capacity && system_running) {
            if (timeout_sec > 0 && (current_time_ms() - block_t0) >= (long)timeout_sec * 1000L) {
                break;
            }
            /* Atomik olarak kilidi birakir, uyur ve uyaninca kilidi geri alir */
            deadlock_cond_wait(tid, &buf->not_full, &buf->mutex,
                               buf->name, DL_WAIT_FULL, 100);
        }

        deadlock_report_unblocked(tid);
        metrics_record_block_time(current_time_ms() - block_t0);
    }

    /* Sistem kapanmissa veya zaman asimi nedeniyle hala yer yoksa islemi iptal et */
    if (!system_running || buf->count == buf->capacity) {
        deadlock_unlock(tid, &buf->mutex, buf->name);
        return false;
    }

    /* Dairesel kuyruk (circular queue) yazma islemi */
    buf->data[buf->in] = item;
    buf->in = (buf->in + 1) % buf->capacity;
    buf->count++;

    metrics_record_produced();
    log_event(tid, "Tampon %c <- %d yazildi (doluluk: %d/%d)",
              buf->name, item, buf->count, buf->capacity);

    /* Tampon bos oldugu icin uyuyan bir tuketici varsa uyandir */
    pthread_cond_signal(&buf->not_empty);

    deadlock_unlock(tid, &buf->mutex, buf->name);
    return true;
}

/*
 * Tampondan guvenli sekilde bir tamsayi ceker.
 * Tampon bossa veri gelene, zaman asimi dolana veya sistem durdurulana kadar bekler.
 */
bool buffer_pop(BoundedBuffer *buf, int *item, const char *thread_id, int timeout_sec) {
    if (buf == NULL || item == NULL || !system_running) {
        return false;
    }

    const char *tid = (thread_id != NULL) ? thread_id : "ANON";

    /* Kritik bolge kilidini alirken gecen sureyi olc ve deadlock modulune bildir */
    long lock_t0 = current_time_ms();
    deadlock_lock(tid, &buf->mutex, buf->name, false);
    metrics_record_lock_wait(current_time_ms() - lock_t0);

    /* Tampon tamamen bossa veri uretilene kadar kosul degiskeninde uyu */
    if (buf->count == 0 && system_running) {
        long block_t0 = current_time_ms();

        while (buf->count == 0 && system_running) {
            if (timeout_sec > 0 && (current_time_ms() - block_t0) >= (long)timeout_sec * 1000L) {
                break;
            }
            deadlock_cond_wait(tid, &buf->not_empty, &buf->mutex,
                               buf->name, DL_WAIT_EMPTY, 100);
        }

        deadlock_report_unblocked(tid);
        metrics_record_block_time(current_time_ms() - block_t0);
    }

    /* Sistem kapanmissa veya zaman asimi nedeniyle hala veri yoksa islemi iptal et */
    if (!system_running || buf->count == 0) {
        deadlock_unlock(tid, &buf->mutex, buf->name);
        return false;
    }

    /* Dairesel kuyruk (circular queue) okuma islemi */
    *item = buf->data[buf->out];
    buf->out = (buf->out + 1) % buf->capacity;
    buf->count--;

    metrics_record_consumed();
    log_event(tid, "Tampon %c -> %d okundu (doluluk: %d/%d)",
              buf->name, *item, buf->count, buf->capacity);

    /* Tampon dolu oldugu icin uyuyan bir uretici varsa uyandir */
    pthread_cond_signal(&buf->not_full);

    deadlock_unlock(tid, &buf->mutex, buf->name);
    return true;
}

/*
 * Kapanis sirasinda not_full veya not_empty uzerinde bekleyen tum is parcaciklarini
 * topluca uyandirir. Lost-wakeup onlemek icin mutex kilidi altinda cagrilir.
 */
void buffer_wake_all(BoundedBuffer *buf) {
    if (buf == NULL) {
        return;
    }

    pthread_mutex_lock(&buf->mutex);
    pthread_cond_broadcast(&buf->not_full);
    pthread_cond_broadcast(&buf->not_empty);
    pthread_mutex_unlock(&buf->mutex);
}