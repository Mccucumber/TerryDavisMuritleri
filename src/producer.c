/*
 * producer.c - Uretici Is Parcacigi
 * Sorumlu: Is Grubu 2
 *
 * Her uretici, periyodu kadar araliklarla bir tamsayi uretir ve cikti
 * tamponuna ekler. Tampon doluysa buffer_push icinde yer acilana kadar bekler.
 */
#include "common/buffer.h"
#include "common/deadlock.h"
#include "common/parser.h"
#include "common/utils.h"
#include "common/worker.h"

#include <stdlib.h>

/* Degerin hangi ureticiden geldigi loglarda gorulsun: P2'nin 5. ogesi = 2000005 */
#define ITEM_ID_FACTOR 1000000
#define ITEM_ID_LIMIT  1000 /* int tasmasini onlemek icin kimlik numarasi siniri */

void* producer_routine(void *arg)
{
    const WorkerArgs *args = (const WorkerArgs *)arg;
    const ThreadConfig *cfg = args->config;
    BoundedBuffer *output = worker_get_buffer(args, cfg->output_buf);

    if (output == NULL) {
        log_event(cfg->id, "HATA: cikti tamponu bulunamadi, uretici baslatilamadi");
        return NULL;
    }

    /* Izleyici, tampon bos oldugunda kimin veri getirebilecegini bu kayittan bilir */
    deadlock_register_thread(cfg->id, '\0', cfg->output_buf);

    /* Kimlikteki numara ("P2" -> 2) uretilen degerlerin on ekini belirler */
    int base = (atoi(cfg->id + 1) % ITEM_ID_LIMIT) * ITEM_ID_FACTOR;
    int sequence = 0;

    while (system_running) {
        /* Uretim suresini simule et */
        worker_sleep_ms(cfg->interval_ms);
        if (!system_running) {
            break;
        }

        sequence = (sequence + 1) % ITEM_ID_FACTOR;
        int item = base + sequence;
        log_event(cfg->id, "Uretti: %d", item);

        /* Sure siniri 0: yer acilana veya sistem durana kadar bekle */
        if (!buffer_push(output, item, cfg->id, 0)) {
            break; /* Sistem kapaniyor */
        }
    }

    deadlock_report_exit(cfg->id);
    return NULL;
}
