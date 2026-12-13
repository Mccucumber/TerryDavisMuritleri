/*
 * consumer.c - Tuketici ve Hibrit Is Parcaciklari
 * Sorumlu: Is Grubu 2
 *
 * Uc calisma bicimi vardir:
 *   1) Tuketici (A>C1)   : tampondan veri alir ve isler.
 *   2) Hibrit   (B>C3>A) : veriyi alir, isler ve diger tampona yazar. Ayni anda
 *                          tek kilit tuttugu icin kilit dongusu olusturmaz.
 *   3) Ic ice kilitli hibrit (mode:deadlock, Deney 3): girdi tamponunun kilidini
 *      birakmadan cikti tamponunun kilidini de ister. A>C1>B ve B>C2>A kilitleri
 *      zit sirada aldigi icin dongusel bekleme, yani kilitlenme olusur.
 */
#include "common/buffer.h"
#include "common/deadlock.h"
#include "common/parser.h"
#include "common/utils.h"
#include "common/worker.h"

/* Kurban secilen is parcacigi, yeniden denemeden once kac periyot bekler */
#define BACKOFF_PERIODS 5

/* Veriyi isler: her asamada deger bir artar, boylece islendigi loglardan gorulur. */
static int process_item(int item)
{
    return item + 1;
}

/* Normal tuketici ve hibrit dongusu: al -> isle -> (hibritse) diger tampona yaz */
static void run_normal(const ThreadConfig *cfg, BoundedBuffer *input, BoundedBuffer *output)
{
    int item = 0;

    /* Sure siniri 0: veri gelene veya sistem durana kadar bekle */
    while (buffer_pop(input, &item, cfg->id, 0)) {
        log_event(cfg->id, "Tuketti: %d", item);
        worker_sleep_ms(cfg->interval_ms); /* Hesaplamayi simule et */

        if (output != NULL) {
            int result = process_item(item);
            log_event(cfg->id, "Isledi: %d -> %d", item, result);
            if (!buffer_push(output, result, cfg->id, 0)) {
                break; /* Sistem kapaniyor */
            }
        }
    }
}

/*
 * Tamponun kilidini alir, beklenen sureyi olcer ve olayi loglar.
 * can_abort true ise izleyici bizi kurban sectiginde false doner (kilit alinmamistir).
 */
static bool lock_buffer(const ThreadConfig *cfg, BoundedBuffer *buf, bool can_abort)
{
    log_event(cfg->id, "%c kilidini istiyor", buf->name);

    long start = current_time_ms();
    bool locked = deadlock_lock(cfg->id, &buf->mutex, buf->name, can_abort);
    metrics_record_lock_wait(current_time_ms() - start);

    if (locked) {
        log_event(cfg->id, "%c kilidini aldi", buf->name);
    }
    return locked;
}

/* Tamponun kilidini birakir ve olayi loglar. */
static void unlock_buffer(const ThreadConfig *cfg, BoundedBuffer *buf)
{
    log_event(cfg->id, "%c kilidini birakiyor", buf->name);
    deadlock_unlock(cfg->id, &buf->mutex, buf->name);
}

/*
 * Girdi tamponundaki en eski ogeyi isleyip cikti tamponuna tasir. Iki kilit de
 * cagirandadir; bu yuzden kilidi kendisi alan buffer_pop/push kullanilamaz.
 * Girdi bossa veya cikti doluysa hicbir sey degistirmeden doner.
 */
static void transfer_locked(const ThreadConfig *cfg, BoundedBuffer *input, BoundedBuffer *output)
{
    if (input->count == 0 || output->count == output->capacity) {
        log_event(cfg->id, "Aktarim yapilamadi (%c: %d/%d, %c: %d/%d)",
                  input->name, input->count, input->capacity,
                  output->name, output->count, output->capacity);
        return;
    }

    int item = input->data[input->out];
    input->out = (input->out + 1) % input->capacity;
    input->count--;
    metrics_record_consumed();
    pthread_cond_signal(&input->not_full);

    int result = process_item(item);
    output->data[output->in] = result;
    output->in = (output->in + 1) % output->capacity;
    output->count++;
    metrics_record_produced();
    pthread_cond_signal(&output->not_empty);

    log_event(cfg->id, "Aktardi: %c -> %d, %c <- %d",
              input->name, item, output->name, result);
}

/* Deney 3 dongusu: iki tamponun kilidi ic ice alinir (tut ve bekle) */
static void run_nested(const ThreadConfig *cfg, BoundedBuffer *input, BoundedBuffer *output)
{
    while (system_running) {
        lock_buffer(cfg, input, false);

        /* Ilk kilidi tutarken calis: digerinin ters kilidi almasina firsat verir */
        worker_sleep_ms(cfg->interval_ms);

        if (!lock_buffer(cfg, output, true)) {
            /* Kurban secildik: tuttugumuz kilidi birakip donguyu kiriyoruz */
            log_event(cfg->id, "Kurban secildi, geri cekiliyor");
            unlock_buffer(cfg, input);
            worker_sleep_ms(cfg->interval_ms * BACKOFF_PERIODS);
            continue;
        }

        transfer_locked(cfg, input, output);
        unlock_buffer(cfg, output);
        unlock_buffer(cfg, input);

        /* Kilitler birakildiktan sonra diger is parcaciklarina sira ver */
        worker_sleep_ms(cfg->interval_ms);
    }
}

void* consumer_routine(void *arg)
{
    const WorkerArgs *args = (const WorkerArgs *)arg;
    const ThreadConfig *cfg = args->config;
    BoundedBuffer *input = worker_get_buffer(args, cfg->input_buf);
    BoundedBuffer *output = worker_get_buffer(args, cfg->output_buf);

    if (input == NULL || (cfg->role == THREAD_HYBRID && output == NULL)) {
        log_event(cfg->id, "HATA: gerekli tampon bulunamadi, tuketici baslatilamadi");
        return NULL;
    }

    /* Izleyici, bekleme grafigini bu girdi/cikti bilgisiyle kurar */
    deadlock_register_thread(cfg->id, cfg->input_buf, cfg->output_buf);

    if (cfg->nested_lock) {
        run_nested(cfg, input, output);
    } else {
        run_normal(cfg, input, output);
    }

    deadlock_report_exit(cfg->id);
    return NULL;
}
