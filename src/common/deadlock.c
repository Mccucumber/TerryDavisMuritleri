/* =============================================================================
 * deadlock.c - Kilitlenme (Deadlock) Tespit ve Izleme Modulu
 * -----------------------------------------------------------------------------
 * Sorumlu: Is Grubu 3
 *
 * YONTEM OZETI
 * ------------
 * Modul, her is parcacigi (dugum) icin "su an ne yapiyor" bilgisini tutar:
 * calisiyor, bir kilidi bekliyor, tampon dolu oldugu icin bekliyor veya
 * tampon bos oldugu icin bekliyor. Her kaynak (A, B tamponu) icin de kilidin
 * su an kimde oldugunu tutar. Bu iki bilgiden Bekleme Grafigi (Wait-for Graph)
 * kenarlari cikar:
 *
 *   - Kilit beklemesi  : T, R kilidini bekliyor ve kilit H'de ise  T -> H
 *                        (tek bir is parcacigini bekler: "VE" modeli)
 *   - Tampon dolu      : T, X tamponunda yer bekliyor ise, X'i tuketen her
 *                        is parcacigina kenar cizilir (herhangi biri yer
 *                        acarsa T devam eder: "VEYA" modeli)
 *   - Tampon bos       : T, X tamponunda veri bekliyor ise, X'i ureten her
 *                        is parcacigina kenar cizilir ("VEYA" modeli)
 *
 * Kilitlenme tespiti "indirgeme" (graph reduction) ile yapilir:
 *   1) Calisan (bloke olmayan) is parcaciklari "ilerleyebilir" isaretlenir.
 *      Esik suresinden kisa suredir bekleyenler de ilerleyebilir sayilir;
 *      boylece normal, kisa sureli beklemeler kilitlenme sanilmaz.
 *   2) Bekleyen bir is parcacigi, bekledigi is parcaciklarindan (VE icin tek
 *      sahip, VEYA icin en az biri) ilerleyebilir durumdaysa o da ilerleyebilir
 *      isaretlenir. Degisiklik kalmayana kadar tekrarlanir.
 *   3) Sonunda ilerleyebilir isaretlenemeyen bekleyen is parcaciklari,
 *      birbirini sonsuza kadar bekleyen kumedir: KILITLENME.
 * Ardindan bu kume icinde kilit kenarlari takip edilerek dongu (circular
 * wait) bulunur ve "C1 -(B)-> C2 -(A)-> C1" seklinde kullaniciya gosterilir.
 *
 * Tum ortak veriler tek bir modul kilidi (g_lock) ile korunur.
 * =============================================================================
 */
#include "deadlock.h"
#include "utils.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

/* Izleme is parcacigi ve loglarda kullanilan kimlik */
#define MON_ID "DL-MONITOR"

/* Uzun bir rapor satiri icin tampon boyutu */
#define LINE_LEN 512

/* ---------------------------------------------------------------------------
 * Veri yapilari
 * ------------------------------------------------------------------------- */

/* Bir is parcaciginin modul gozunden anlik durumu */
typedef enum {
    ST_RUNNING,    /* Calisiyor / uyuyor (sleep), kimseyi beklemiyor */
    ST_WAIT_LOCK,  /* Bir kaynagin kilidini bekliyor */
    ST_WAIT_FULL,  /* Tampon dolu oldugu icin bekliyor */
    ST_WAIT_EMPTY, /* Tampon bos oldugu icin bekliyor */
    ST_EXITED      /* Sonlandi */
} ThreadState;

/* Izlenen bir is parcacigi (bekleme grafiginin bir dugumu) */
typedef struct {
    char id[DL_ID_LEN];                /* "P1", "C3" gibi kimlik */
    char in_buf;                       /* Tukettigi tampon ('\0' = yok) */
    char out_buf;                      /* Urettigi tampon ('\0' = yok) */
    ThreadState state;                 /* Anlik durum */
    int wait_res;                      /* Bekledigi kaynagin indeksi */
    long long wait_since_us;           /* Beklemeye basladigi an (mikrosaniye) */
    long long total_blocked_us;        /* Toplam bekleme suresi */
    long long max_blocked_us;          /* En uzun tek bekleme */
    long wait_count;                   /* Kac kez bekledi */
    bool held[DL_MAX_RESOURCES];       /* Hangi kaynaklarin kilidini tutuyor */
    bool abort_requested;              /* Kurtarma icin geri cekilmesi istendi mi */
    int victim_count;                  /* Kac kez kurban secildi (adalet icin) */
    bool abortable;                    /* Su anki beklemesi kurtarmayi destekliyor mu */
    bool long_block_warned;            /* Bu bekleme icin uyari basildi mi */
} DlThread;

/* Izlenen bir kaynak (tampon kilidi) */
typedef struct {
    char name;                 /* 'A', 'B', ... */
    int holder;                /* Kilidi tutan is parcacigi indeksi, yoksa -1 */
    long requests;             /* Toplam kilit istegi (iptal edilenler dahil) */
    long acquisitions;         /* Basariyla alinan kilit sayisi */
    long contended;            /* Baskasi tutarken yapilan (cekismeli) istek sayisi */
    long long total_wait_us;   /* Kilit icin toplam bekleme suresi */
    int waiting_now;           /* Su an kilidi bekleyen is parcacigi sayisi */
    int max_waiting;           /* Ayni anda en fazla bekleyen sayisi */
    long win_req;              /* Son durum raporundan beri kilit istegi */
    long win_acq;              /* Son durum raporundan beri kilit alma */
    long win_contended;        /* Son durum raporundan beri cekismeli istek */
    long long win_wait_us;     /* Son durum raporundan beri bekleme suresi */
    long full_blocks;          /* "Tampon dolu" yuzunden bekleme sayisi */
    long empty_blocks;         /* "Tampon bos" yuzunden bekleme sayisi */
} DlResource;

/* ---------------------------------------------------------------------------
 * Modulun ortak durumu (hepsi g_lock ile korunur)
 * ------------------------------------------------------------------------- */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static DlThread g_threads[DL_MAX_THREADS];
static int g_thread_count = 0;
static DlResource g_res[DL_MAX_RESOURCES];
static int g_res_count = 0;
static bool g_roles_known = false;      /* En az bir is parcacigi rolunu bildirdi mi */

/* Ayarlar */
static int g_check_interval_ms = 200;
static int g_threshold_ms = 1000;
static int g_status_period_ms = 5000;

/* Istatistikler */
static int g_deadlock_count = 0;        /* Toplam kilitlenme olayi */
static int g_lock_cycle_count = 0;      /* Bunlardan kilit dongusu olanlar */
static int g_capacity_count = 0;        /* Bunlardan kapasite kilitlenmesi olanlar */
static int g_recovery_count = 0;        /* Kurbanin geri cekildigi kurtarmalar */
static uint64_t g_last_mask = 0;        /* Son tespit edilen kilitli kume (bit maskesi) */
static long long g_last_event_us = 0;   /* Son olayin raporlandigi an */
static long long g_start_us = 0;        /* Izlemenin basladigi an */
static long long g_latency_total_us = 0;/* Tespit gecikmelerinin toplami */
static long long g_latency_max_us = 0;  /* En uzun tespit gecikmesi */

/*
 * deadlock_lock / deadlock_unlock kilit alindi/birakildi loglarini bassin mi?
 * Her is parcacigi tarafindan kilitsiz okundugu icin atomik tutulur.
 */
static atomic_bool g_lock_logging = true;

/* Bekleme grafigi .dot dosyalarinin yazilacagi klasor ("" = yazma) */
static char g_graph_dir[256] = "";

/* Izleme is parcacigi */
static pthread_t g_monitor_thread;
static bool g_monitor_running = false;
static bool g_stop_requested = false;

/* ---------------------------------------------------------------------------
 * Yardimci fonksiyonlar
 * ------------------------------------------------------------------------- */

/* Simdiki zamani mikrosaniye olarak dondurur. */
static long long now_us(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000000LL + (long long)tv.tv_usec;
}

/* Is parcacigini kimliginden bulur; yoksa yeni kayit acar. g_lock tutulmali. */
static int find_or_add_thread(const char *thread_id)
{
    if (thread_id == NULL) {
        return -1;
    }
    for (int i = 0; i < g_thread_count; i++) {
        if (strncmp(g_threads[i].id, thread_id, DL_ID_LEN) == 0) {
            return i;
        }
    }
    if (g_thread_count >= DL_MAX_THREADS) {
        return -1; /* Tablo dolu: bu is parcacigi izlenemez */
    }
    DlThread *t = &g_threads[g_thread_count];
    memset(t, 0, sizeof(*t));
    strncpy(t->id, thread_id, DL_ID_LEN - 1);
    t->state = ST_RUNNING;
    t->wait_res = -1;
    return g_thread_count++;
}

/* Kaynagi adindan bulur; yoksa yeni kayit acar. g_lock tutulmali. */
static int find_or_add_resource(char name)
{
    if (name == '\0') {
        return -1;
    }
    for (int i = 0; i < g_res_count; i++) {
        if (g_res[i].name == name) {
            return i;
        }
    }
    if (g_res_count >= DL_MAX_RESOURCES) {
        return -1;
    }
    DlResource *r = &g_res[g_res_count];
    memset(r, 0, sizeof(*r));
    r->name = name;
    r->holder = -1;
    return g_res_count++;
}

/* Bir beklemenin suresini is parcacigi istatistiklerine ekler. g_lock tutulmali. */
static long long finish_wait(DlThread *t, long long now)
{
    long long waited = now - t->wait_since_us;
    if (waited < 0) {
        waited = 0;
    }
    t->total_blocked_us += waited;
    if (waited > t->max_blocked_us) {
        t->max_blocked_us = waited;
    }
    t->wait_count++;
    t->long_block_warned = false;
    return waited;
}

/* Bekleme durumunun okunabilir adi (log icin) */
static const char *wait_kind_text(ThreadState s)
{
    switch (s) {
    case ST_WAIT_LOCK:  return "kilidini bekliyor";
    case ST_WAIT_FULL:  return "tamponu DOLU, yer bekliyor";
    case ST_WAIT_EMPTY: return "tamponu BOS, veri bekliyor";
    default:            return "calisiyor";
    }
}

/* ---------------------------------------------------------------------------
 * Yasam dongusu
 * ------------------------------------------------------------------------- */

static void *monitor_routine(void *arg);

void deadlock_monitor_configure(int check_interval_ms, int threshold_ms, int status_period_ms)
{
    pthread_mutex_lock(&g_lock);
    if (check_interval_ms > 0) g_check_interval_ms = check_interval_ms;
    if (threshold_ms > 0)      g_threshold_ms = threshold_ms;
    if (status_period_ms > 0)  g_status_period_ms = status_period_ms;
    pthread_mutex_unlock(&g_lock);
}

void deadlock_set_graph_output(const char *directory)
{
    pthread_mutex_lock(&g_lock);
    if (directory == NULL) {
        g_graph_dir[0] = '\0';
    } else {
        snprintf(g_graph_dir, sizeof(g_graph_dir), "%s", directory);
    }
    pthread_mutex_unlock(&g_lock);
}

void deadlock_monitor_init(void)
{
    pthread_mutex_lock(&g_lock);
    /* Onceki calismadan kalan her seyi sifirla */
    memset(g_threads, 0, sizeof(g_threads));
    memset(g_res, 0, sizeof(g_res));
    g_thread_count = 0;
    g_res_count = 0;
    g_roles_known = false;
    g_deadlock_count = 0;
    g_lock_cycle_count = 0;
    g_capacity_count = 0;
    g_recovery_count = 0;
    g_last_mask = 0;
    g_last_event_us = 0;
    g_latency_total_us = 0;
    g_latency_max_us = 0;
    g_start_us = now_us();
    g_stop_requested = false;
    bool already_running = g_monitor_running;
    pthread_mutex_unlock(&g_lock);

    if (already_running) {
        return; /* Izleyici zaten calisiyor, ikinci kez baslatma */
    }

    if (pthread_create(&g_monitor_thread, NULL, monitor_routine, NULL) != 0) {
        log_event(MON_ID, "HATA: izleme is parcacigi baslatilamadi, kilitlenme izlenmeyecek");
        return;
    }
    pthread_mutex_lock(&g_lock);
    g_monitor_running = true;
    pthread_mutex_unlock(&g_lock);
    log_event(MON_ID, "Kilitlenme izleyici basladi (kontrol: %d ms, esik: %d ms)",
              g_check_interval_ms, g_threshold_ms);
}

void deadlock_monitor_destroy(void)
{
    pthread_mutex_lock(&g_lock);
    bool running = g_monitor_running;
    g_stop_requested = true;
    pthread_mutex_unlock(&g_lock);

    if (running) {
        pthread_join(g_monitor_thread, NULL);
        pthread_mutex_lock(&g_lock);
        g_monitor_running = false;
        pthread_mutex_unlock(&g_lock);
        log_event(MON_ID, "Kilitlenme izleyici durduruldu");
    }
}

/* ---------------------------------------------------------------------------
 * Is parcacigi kaydi
 * ------------------------------------------------------------------------- */

void deadlock_register_thread(const char *thread_id, char input_buf, char output_buf)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    if (t >= 0) {
        g_threads[t].in_buf = input_buf;
        g_threads[t].out_buf = output_buf;
        g_threads[t].state = ST_RUNNING;
        g_roles_known = true;
        /* Kaynaklari onceden kaydet ki ozet raporda gorunsunler */
        find_or_add_resource(input_buf);
        find_or_add_resource(output_buf);
    }
    pthread_mutex_unlock(&g_lock);
}

void deadlock_report_exit(const char *thread_id)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    if (t >= 0) {
        DlThread *th = &g_threads[t];
        if (th->state == ST_WAIT_LOCK && th->wait_res >= 0) {
            g_res[th->wait_res].waiting_now--;
        }
        /* Sonlanan is parcacigi hicbir kilidi tutamaz */
        for (int r = 0; r < g_res_count; r++) {
            if (g_res[r].holder == t) {
                g_res[r].holder = -1;
            }
            th->held[r] = false;
        }
        th->state = ST_EXITED;
        th->wait_res = -1;
    }
    pthread_mutex_unlock(&g_lock);
}

/* ---------------------------------------------------------------------------
 * Kilit (mutex) olaylari
 * ------------------------------------------------------------------------- */

void deadlock_report_waiting(const char *thread_id, char resource_name)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    int r = find_or_add_resource(resource_name);
    if (t >= 0 && r >= 0) {
        DlThread *th = &g_threads[t];
        DlResource *res = &g_res[r];
        th->state = ST_WAIT_LOCK;
        th->wait_res = r;
        th->wait_since_us = now_us();
        th->long_block_warned = false;
        th->abortable = false; /* deadlock_lock(..., true) bunu sonra acar */
        res->requests++;
        res->win_req++;
        res->waiting_now++;
        if (res->waiting_now > res->max_waiting) {
            res->max_waiting = res->waiting_now;
        }
        /* Kilit su an baska birindeyse bu istek cekismelidir */
        if (res->holder >= 0 && res->holder != t) {
            res->contended++;
            res->win_contended++;
        }
    }
    pthread_mutex_unlock(&g_lock);
}

void deadlock_report_acquired(const char *thread_id, char resource_name)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    int r = find_or_add_resource(resource_name);
    if (t >= 0 && r >= 0) {
        DlThread *th = &g_threads[t];
        DlResource *res = &g_res[r];
        /* Bu kilit icin bekleme kaydi varsa suresini hesapla */
        if (th->state == ST_WAIT_LOCK && th->wait_res == r) {
            long long waited = finish_wait(th, now_us());
            res->total_wait_us += waited;
            res->win_wait_us += waited;
            res->waiting_now--;
        }
        th->state = ST_RUNNING;
        th->wait_res = -1;
        th->abortable = false;
        th->held[r] = true;
        res->holder = t;
        res->acquisitions++;
        res->win_acq++;
    }
    pthread_mutex_unlock(&g_lock);
}

void deadlock_report_released(const char *thread_id, char resource_name)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    int r = find_or_add_resource(resource_name);
    if (t >= 0 && r >= 0) {
        g_threads[t].held[r] = false;
        if (g_res[r].holder == t) {
            g_res[r].holder = -1;
        }
    }
    pthread_mutex_unlock(&g_lock);
}

/* ---------------------------------------------------------------------------
 * Kosul (dolu/bos) beklemeleri
 * ------------------------------------------------------------------------- */

void deadlock_report_blocked(const char *thread_id, char resource_name, DlWaitType type)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    int r = find_or_add_resource(resource_name);
    if (t >= 0 && r >= 0) {
        DlThread *th = &g_threads[t];
        ThreadState new_state = (type == DL_WAIT_FULL) ? ST_WAIT_FULL : ST_WAIT_EMPTY;
        /*
         * Ayni bekleme icin tekrar cagrildiysa (ornegin dongu icinde) baslangic
         * zamanini koru; aksi halde bekleme suresi hic esige ulasamazdi.
         */
        if (th->state != new_state || th->wait_res != r) {
            th->state = new_state;
            th->wait_res = r;
            th->wait_since_us = now_us();
            th->long_block_warned = false;
            if (type == DL_WAIT_FULL) {
                g_res[r].full_blocks++;
            } else {
                g_res[r].empty_blocks++;
            }
        }
        /* pthread_cond_wait beklerken kilidi birakir */
        th->held[r] = false;
        if (g_res[r].holder == t) {
            g_res[r].holder = -1;
        }
    }
    pthread_mutex_unlock(&g_lock);
}

void deadlock_report_unblocked(const char *thread_id)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    if (t >= 0) {
        DlThread *th = &g_threads[t];
        int r = th->wait_res;
        if (th->state == ST_WAIT_LOCK && r >= 0) {
            /* Kilit beklemesi iptal edildi (kurtarma): kilit alinmadi */
            g_res[r].total_wait_us += finish_wait(th, now_us());
            g_res[r].waiting_now--;
        } else if ((th->state == ST_WAIT_FULL || th->state == ST_WAIT_EMPTY) && r >= 0) {
            /* Kosul beklemesinden donuldu: pthread_cond_wait kilidi geri aldi */
            finish_wait(th, now_us());
            th->held[r] = true;
            g_res[r].holder = t;
        }
        if (th->state != ST_EXITED) {
            th->state = ST_RUNNING;
        }
        th->wait_res = -1;
        th->abortable = false;
    }
    pthread_mutex_unlock(&g_lock);
}

/* ---------------------------------------------------------------------------
 * Hazir sarmalayicilar (kilit + bildirim tek cagrida)
 * ------------------------------------------------------------------------- */

/* Simdiden ms milisaniye sonrasini mutlak zaman olarak hesaplar
 * (pthread_*_timed* fonksiyonlari CLOCK_REALTIME tabanli mutlak zaman ister). */
static void abs_time_after_ms(struct timespec *ts, int ms)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    long long nsec = (long long)tv.tv_usec * 1000LL + (long long)ms * 1000000LL;
    ts->tv_sec = tv.tv_sec + (time_t)(nsec / 1000000000LL);
    ts->tv_nsec = (long)(nsec % 1000000000LL);
}

/* Bekleyen is parcaciginin kurtarmayi destekledigini isaretler. */
static void mark_abortable(const char *thread_id)
{
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    if (t >= 0 && g_threads[t].state == ST_WAIT_LOCK) {
        g_threads[t].abortable = true;
    }
    pthread_mutex_unlock(&g_lock);
}

bool deadlock_lock(const char *thread_id, pthread_mutex_t *mutex, char resource_name,
                   bool allow_abort)
{
    deadlock_report_waiting(thread_id, resource_name);
    if (allow_abort) {
        mark_abortable(thread_id);
    }

    /*
     * Kilidi kisa sureli denemelerle iste: her deneme arasinda izleyicinin
     * bizi kurban secip secmedigine bakabilmek icin surekli bloke olmayiz.
     */
    for (;;) {
        struct timespec ts;
        abs_time_after_ms(&ts, 20);
        int rc = pthread_mutex_timedlock(mutex, &ts);
        if (rc != 0 && rc != ETIMEDOUT) {
            /* Beklenmeyen hata: zamanli kilit desteklenmiyorsa normal kilide don */
            pthread_mutex_lock(mutex);
            rc = 0;
        }
        if (rc == 0) {
            deadlock_report_acquired(thread_id, resource_name);
            /* Senkronizasyon logu: kilit alindiktan sonra, hala kritik bolgedeyken */
            if (atomic_load(&g_lock_logging)) {
                log_event(thread_id, "%c kilidini aldi", resource_name);
            }
            return true;
        }
        if (allow_abort && deadlock_should_abort(thread_id)) {
            deadlock_report_unblocked(thread_id); /* Bekleme iptal: kilit alinmadi */
            if (atomic_load(&g_lock_logging)) {
                log_event(thread_id, "%c kilidini beklemekten vazgecti (kilitlenme kurtarma)",
                          resource_name);
            }
            return false;
        }
    }
}

void deadlock_unlock(const char *thread_id, pthread_mutex_t *mutex, char resource_name)
{
    /*
     * Log kilit birakilmadan ONCE basilir: boylece ayni kilidi hemen ardindan
     * alan baska bir is parcaciginin "aldi" satiri, bu "birakti" satirindan
     * once ekrana cikamaz ve loglarin sirasi gercek siraya uyar.
     */
    if (atomic_load(&g_lock_logging)) {
        log_event(thread_id, "%c kilidini birakti", resource_name);
    }
    deadlock_report_released(thread_id, resource_name);
    pthread_mutex_unlock(mutex);
}

void deadlock_set_lock_logging(bool enabled)
{
    atomic_store(&g_lock_logging, enabled);
}

int deadlock_cond_wait(const char *thread_id, pthread_cond_t *cond, pthread_mutex_t *mutex,
                       char resource_name, DlWaitType type, int timeout_ms)
{
    struct timespec ts;
    deadlock_report_blocked(thread_id, resource_name, type);
    abs_time_after_ms(&ts, timeout_ms > 0 ? timeout_ms : 100);
    int rc = pthread_cond_timedwait(cond, mutex, &ts);

    /*
     * pthread_cond_timedwait donuste kilidi yeniden almistir. Bekleme henuz
     * bitmemis olabilir (dongu tekrar cagiracak), bu yuzden durumu "bekliyor"
     * olarak birakip sadece kilidin tekrar bizde oldugunu kaydediyoruz.
     */
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    int r = find_or_add_resource(resource_name);
    if (t >= 0 && r >= 0) {
        g_threads[t].held[r] = true;
        g_res[r].holder = t;
    }
    pthread_mutex_unlock(&g_lock);
    return rc;
}

/* ---------------------------------------------------------------------------
 * Tespit algoritmasi
 * ------------------------------------------------------------------------- */

/* Is parcacigi bir sekilde bekliyor mu? */
static bool is_waiting(const DlThread *t)
{
    return t->state == ST_WAIT_LOCK || t->state == ST_WAIT_FULL || t->state == ST_WAIT_EMPTY;
}

/*
 * j, i'nin bekledigi is parcaciklarindan biri mi? (bekleme grafiginde i -> j
 * kenari var mi). g_lock tutulmali.
 */
static bool waits_for(int i, int j)
{
    const DlThread *t = &g_threads[i];
    const DlThread *o = &g_threads[j];
    if (i == j || t->wait_res < 0) {
        return false;
    }
    char name = g_res[t->wait_res].name;
    switch (t->state) {
    case ST_WAIT_LOCK:
        return g_res[t->wait_res].holder == j;
    case ST_WAIT_FULL:
        return o->in_buf == name;   /* j bu tampondan tuketerek yer acabilir */
    case ST_WAIT_EMPTY:
        return o->out_buf == name;  /* j bu tampona uretebilir */
    default:
        return false;
    }
}

/*
 * Indirgeme algoritmasi. Kalici olarak ilerleyemeyen (kilitli) is
 * parcaciklarinin bit maskesini dondurur. g_lock tutulmali.
 */
static uint64_t compute_deadlocked_set(long long now)
{
    bool can_progress[DL_MAX_THREADS];
    long long threshold_us = (long long)g_threshold_ms * 1000LL;

    /* 1) Baslangic: calisanlar ve kisa suredir bekleyenler ilerleyebilir */
    for (int i = 0; i < g_thread_count; i++) {
        const DlThread *t = &g_threads[i];
        if (t->state == ST_RUNNING) {
            can_progress[i] = true;
        } else if (t->state == ST_EXITED) {
            can_progress[i] = false;
        } else if (now - t->wait_since_us < threshold_us) {
            can_progress[i] = true;
        } else if (t->state == ST_WAIT_LOCK && g_res[t->wait_res].holder < 0) {
            can_progress[i] = true;   /* Kilit bos, birazdan alacak */
        } else if (t->state != ST_WAIT_LOCK && !g_roles_known) {
            can_progress[i] = true;   /* Roller bilinmiyor: tahmin yurutme */
        } else {
            can_progress[i] = false;
        }
    }

    /* 2) Ilerleyebilen birini bekleyen de ilerleyebilir; sabitlenene kadar yay */
    bool changed = true;
    while (changed) {
        changed = false;
        for (int i = 0; i < g_thread_count; i++) {
            if (can_progress[i] || !is_waiting(&g_threads[i])) {
                continue;
            }
            for (int j = 0; j < g_thread_count; j++) {
                if (can_progress[j] && waits_for(i, j)) {
                    can_progress[i] = true;
                    changed = true;
                    break;
                }
            }
        }
    }

    /* 3) Geriye kalan bekleyenler kilitlenmis kumedir */
    uint64_t mask = 0;
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        if (!can_progress[i] && is_waiting(&g_threads[i])) {
            mask |= (1ULL << i);
        }
    }
    return mask;
}

/*
 * Kilitli kume icinde kilit kenarlarini (T -> kilidin sahibi) takip ederek
 * bir dongu arar. Dongu bulunursa dugumleri cycle[] dizisine yazar ve
 * uzunlugunu dondurur, yoksa 0. g_lock tutulmali.
 */
static int find_lock_cycle(uint64_t mask, int cycle[DL_MAX_THREADS])
{
    for (int start = 0; start < g_thread_count && start < 64; start++) {
        if (!(mask & (1ULL << start)) || g_threads[start].state != ST_WAIT_LOCK) {
            continue;
        }
        /* Kilit kenarlarinin her dugumden en fazla bir cikisi vardir: zinciri izle */
        int path[DL_MAX_THREADS];
        int len = 0;
        int cur = start;
        while (cur >= 0 && len < DL_MAX_THREADS && g_threads[cur].state == ST_WAIT_LOCK) {
            for (int k = 0; k < len; k++) {
                if (path[k] == cur) {
                    /* cur'a geri donduk: path[k..len-1] bir dongudur */
                    int n = 0;
                    for (int m = k; m < len; m++) {
                        cycle[n++] = path[m];
                    }
                    return n;
                }
            }
            path[len++] = cur;
            cur = g_res[g_threads[cur].wait_res].holder;
        }
    }
    return 0;
}

/* Kilitli kumedeki bir is parcaciginin neyi bekledigini tek satirda yazar. */
static void describe_waiter(int i, long long now, char *out, size_t out_len)
{
    const DlThread *t = &g_threads[i];
    const DlResource *r = &g_res[t->wait_res];
    long long waited_ms = (now - t->wait_since_us) / 1000LL;
    int n = snprintf(out, out_len, "%s: %c %s (%lld ms)", t->id, r->name,
                     wait_kind_text(t->state), waited_ms);

    if (t->state == ST_WAIT_LOCK && r->holder >= 0) {
        n += snprintf(out + n, out_len - (size_t)n, " -> sahibi %s", g_threads[r->holder].id);
    } else {
        /* VEYA beklemesi: bekledigi tum is parcaciklarini listele */
        n += snprintf(out + n, out_len - (size_t)n, " -> bekledikleri: ");
        bool any = false;
        for (int j = 0; j < g_thread_count && (size_t)n < out_len; j++) {
            if (waits_for(i, j)) {
                n += snprintf(out + n, out_len - (size_t)n, "%s%s", any ? "," : "",
                              g_threads[j].id);
                any = true;
            }
        }
        if (!any && (size_t)n < out_len) {
            snprintf(out + n, out_len - (size_t)n, "(kimse yok)");
        }
    }
}

/* i -> j kenarinin etiketi: "B kilidi", "A dolu" veya "A bos". g_lock tutulmali. */
static void edge_label(int i, char *out, size_t out_len)
{
    const DlThread *t = &g_threads[i];
    char name = g_res[t->wait_res].name;
    const char *kind = t->state == ST_WAIT_LOCK ? "kilidi"
                     : t->state == ST_WAIT_FULL ? "dolu" : "bos";
    snprintf(out, out_len, "%c %s", name, kind);
}

/*
 * Kilitlenmis kumenin bekleme grafigini Graphviz (.dot) dosyasina yazar.
 * Kilit kenarlari duz, VEYA (tampon dolu/bos) kenarlari kesikli cizilir;
 * dongu kenarlari kirmizi ve kalin gosterilir. g_lock tutulmali.
 */
static void write_graph_dot(uint64_t mask, const int *cycle, int cycle_len, long long now)
{
    if (g_graph_dir[0] == '\0') {
        return; /* Dosya ciktisi kapali */
    }

    char path[300];
    snprintf(path, sizeof(path), "%s/kilitlenme_%02d.dot", g_graph_dir, g_deadlock_count);
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        log_event(MON_ID, "UYARI: bekleme grafigi dosyasi acilamadi: %s", path);
        return;
    }

    fprintf(f, "digraph kilitlenme_%02d {\n", g_deadlock_count);
    fprintf(f, "  rankdir=LR;\n");
    fprintf(f, "  label=\"Kilitlenme #%d - %s\";\n", g_deadlock_count,
            cycle_len > 0 ? "Dongusel bekleme" : "Kapasite kilitlenmesi");
    fprintf(f, "  node [shape=ellipse, fontname=\"Helvetica\"];\n");
    fprintf(f, "  edge [fontname=\"Helvetica\", fontsize=10];\n");

    /* Dugumler: kilitli olanlar kirmizi, bekledikleri diger is parcaciklari gri */
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        bool member = (mask & (1ULL << i)) != 0;
        bool target = false;
        for (int j = 0; !member && j < g_thread_count && j < 64; j++) {
            if ((mask & (1ULL << j)) && waits_for(j, i)) {
                target = true;
            }
        }
        if (member) {
            fprintf(f, "  \"%s\" [style=filled, fillcolor=\"#f4cccc\", label=\"%s\\n%lld ms\"];\n",
                    g_threads[i].id, g_threads[i].id,
                    (now - g_threads[i].wait_since_us) / 1000LL);
        } else if (target) {
            fprintf(f, "  \"%s\" [style=filled, fillcolor=\"#eeeeee\"];\n", g_threads[i].id);
        }
    }

    /* Kenarlar: kilitli her is parcacigindan bekledigi is parcaciklarina */
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        if (!(mask & (1ULL << i))) {
            continue;
        }
        char label[32];
        edge_label(i, label, sizeof(label));
        for (int j = 0; j < g_thread_count && j < 64; j++) {
            if (!waits_for(i, j)) {
                continue;
            }
            bool in_cycle = false;
            for (int k = 0; k < cycle_len; k++) {
                if (cycle[k] == i && cycle[(k + 1) % cycle_len] == j) {
                    in_cycle = true;
                }
            }
            fprintf(f, "  \"%s\" -> \"%s\" [label=\"%s\"%s%s];\n",
                    g_threads[i].id, g_threads[j].id, label,
                    g_threads[i].state == ST_WAIT_LOCK ? "" : ", style=dashed",
                    in_cycle ? ", color=red, penwidth=2" : "");
        }
    }
    fprintf(f, "}\n");
    fclose(f);
    log_event(MON_ID, "    Bekleme grafigi dosyaya yazildi: %s", path);
}

/* Yeni bir kilitlenme olayini ayrintili olarak loglar. g_lock tutulmali. */
static void report_deadlock(uint64_t mask, long long now)
{
    char line[LINE_LEN];
    int members = 0;
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        if (mask & (1ULL << i)) members++;
    }

    int cycle[DL_MAX_THREADS];
    int cycle_len = find_lock_cycle(mask, cycle);

    g_deadlock_count++;

    /* Ilk olay, tespit aninda kullaniciya ekranda da gosterilir */
    const bool show = (g_deadlock_count == 1);
    if (show) {
        log_set_echo(true);
    }

    if (cycle_len > 0) {
        g_lock_cycle_count++;
    } else {
        g_capacity_count++;
    }

    log_event(MON_ID, "!!! KILITLENME TESPIT EDILDI (#%d) - %d is parcacigi kalici olarak bloke",
              g_deadlock_count, members);
    log_event(MON_ID, "    Tur: %s", cycle_len > 0
              ? "Dongusel bekleme (kilitler zit sirada alinmis)"
              : "Kapasite kilitlenmesi (tamponlar dolu/bos, kimse ilerleyemiyor)");

    /*
     * Tespit gecikmesi: kilitlenme, kumedeki SON is parcacigi beklemeye
     * basladiginda tamamlanmistir; o andan simdiye kadar gecen sure.
     */
    long long formed_us = 0;
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        if ((mask & (1ULL << i)) && g_threads[i].wait_since_us > formed_us) {
            formed_us = g_threads[i].wait_since_us;
        }
    }
    long long latency_us = now - formed_us;
    g_latency_total_us += latency_us;
    if (latency_us > g_latency_max_us) {
        g_latency_max_us = latency_us;
    }
    log_event(MON_ID, "    Tespit gecikmesi: %lld ms (kilitlenme olustuktan sonra)",
              latency_us / 1000LL);

    /* Bekleme grafiginin kilitli kismini yazdir */
    log_event(MON_ID, "    Bekleme grafigi:");
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        if (mask & (1ULL << i)) {
            describe_waiter(i, now, line, sizeof(line));
            log_event(MON_ID, "      %s", line);
        }
    }
    write_graph_dot(mask, cycle, cycle_len, now);

    /* Dongu varsa okunabilir sekilde yazdir: C1 -(B)-> C2 -(A)-> C1 */
    if (cycle_len > 0) {
        int n = 0;
        for (int k = 0; k < cycle_len && (size_t)n < sizeof(line); k++) {
            const DlThread *t = &g_threads[cycle[k]];
            n += snprintf(line + n, sizeof(line) - (size_t)n, "%s -(%c)-> ",
                          t->id, g_res[t->wait_res].name);
        }
        if ((size_t)n < sizeof(line)) {
            snprintf(line + n, sizeof(line) - (size_t)n, "%s", g_threads[cycle[0]].id);
        }
        log_event(MON_ID, "    Dongu: %s", line);

        /*
         * Kurtarma: donguyu kirmak icin bir kurban sec. Sadece beklemesi
         * kurtarmayi destekleyen (deadlock_lock(..., true) ile bekleyen) is
         * parcaciklari aday olabilir. Ayni is parcacigi hep kurban olup ac
         * kalmasin (starvation) diye once en az kurban secilmis olan,
         * esitlikte en az kilit tutan is parcacigi secilir.
         */
        int victim = -1;
        int victim_held = 0;
        for (int k = 0; k < cycle_len; k++) {
            const DlThread *c = &g_threads[cycle[k]];
            if (!c->abortable) {
                continue;
            }
            int held = 0;
            for (int r = 0; r < g_res_count; r++) {
                if (c->held[r]) held++;
            }
            if (victim < 0 ||
                c->victim_count < g_threads[victim].victim_count ||
                (c->victim_count == g_threads[victim].victim_count && held < victim_held)) {
                victim = cycle[k];
                victim_held = held;
            }
        }
        if (victim >= 0) {
            g_threads[victim].abort_requested = true;
            g_threads[victim].victim_count++;
            log_event(MON_ID, "    Kurtarma: %s kurban secildi, kilitlerini birakip yeniden denemesi istendi",
                      g_threads[victim].id);
        } else {
            log_event(MON_ID, "    Kurtarma yapilamadi: dongudeki hicbir is parcacigi geri cekilmeyi desteklemiyor");
        }
    }

    if (show) {
        log_event(MON_ID, "    (Sonraki olaylar log dosyasina yazilir, sayilari ozette verilir)");
        log_set_echo(false);
    }
}

/* Esikten cok daha uzun bekleyen (ama kilitli olmayan) is parcaciklari icin uyari. */
static void warn_long_blocks(uint64_t mask, long long now)
{
    long long limit_us = (long long)g_threshold_ms * 3000LL; /* esigin 3 kati */
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        DlThread *t = &g_threads[i];
        if (!is_waiting(t) || t->long_block_warned || (mask & (1ULL << i))) {
            continue;
        }
        long long waited = now - t->wait_since_us;
        if (waited >= limit_us) {
            t->long_block_warned = true;
            log_event(MON_ID, "UYARI: %s, %lld ms'dir bloke (%c %s); bekledikleri hala calisiyor",
                      t->id, waited / 1000LL, g_res[t->wait_res].name, wait_kind_text(t->state));
        }
    }
}

bool deadlock_check_cycle(void)
{
    pthread_mutex_lock(&g_lock);
    long long now = now_us();
    uint64_t mask = compute_deadlocked_set(now);

    if (mask != 0) {
        /*
         * Yeni olay mi? Kume degistiyse veya kumedeki bir is parcacigi son
         * rapordan SONRA beklemeye basladiysa (cozulup yeniden kilitlendi) yenidir.
         */
        bool is_new = (mask != g_last_mask);
        for (int i = 0; !is_new && i < g_thread_count && i < 64; i++) {
            if ((mask & (1ULL << i)) && g_threads[i].wait_since_us > g_last_event_us) {
                is_new = true;
            }
        }
        if (is_new) {
            report_deadlock(mask, now);
            g_last_event_us = now;
        }
    } else if (g_last_mask != 0) {
        log_event(MON_ID, "Kilitlenme cozuldu, tum is parcaciklari yeniden ilerleyebiliyor");
    }
    g_last_mask = mask;

    /*
     * Kurban secilip istegi henuz kullanmamis ama artik kilitli kumede
     * olmayan is parcaciklarinin istegini temizle; aksi halde ileride hic
     * ilgisi olmayan bir anda sebepsiz yere geri cekilebilirlerdi.
     */
    for (int i = 0; i < g_thread_count && i < 64; i++) {
        if (g_threads[i].abort_requested && !(mask & (1ULL << i))) {
            g_threads[i].abort_requested = false;
        }
    }

    warn_long_blocks(mask, now);
    pthread_mutex_unlock(&g_lock);
    return mask != 0;
}

bool deadlock_should_abort(const char *thread_id)
{
    bool abort_now = false;
    pthread_mutex_lock(&g_lock);
    int t = find_or_add_thread(thread_id);
    if (t >= 0 && g_threads[t].abort_requested) {
        g_threads[t].abort_requested = false;
        g_recovery_count++;
        abort_now = true;
    }
    pthread_mutex_unlock(&g_lock);
    return abort_now;
}

double deadlock_get_avg_detection_ms(void)
{
    pthread_mutex_lock(&g_lock);
    double avg = g_deadlock_count > 0
               ? (double)g_latency_total_us / 1000.0 / (double)g_deadlock_count
               : 0.0;
    pthread_mutex_unlock(&g_lock);
    return avg;
}

int deadlock_get_count(void)
{
    pthread_mutex_lock(&g_lock);
    int c = g_deadlock_count;
    pthread_mutex_unlock(&g_lock);
    return c;
}

/* ---------------------------------------------------------------------------
 * Raporlama
 * ------------------------------------------------------------------------- */

/* Periyodik kaynak cekismesi ozeti (izleyici cagirir). g_lock tutulmali. */
static void print_contention_status(void)
{
    int blocked = 0;
    for (int i = 0; i < g_thread_count; i++) {
        if (is_waiting(&g_threads[i])) blocked++;
    }
    log_event(MON_ID, "Durum: %d/%d is parcacigi bekliyor, toplam kilitlenme: %d",
              blocked, g_thread_count, g_deadlock_count);

    for (int r = 0; r < g_res_count; r++) {
        DlResource *res = &g_res[r];
        double pct = res->win_req > 0 ? 100.0 * (double)res->win_contended / (double)res->win_req : 0.0;
        double avg_us = res->win_req > 0 ? (double)res->win_wait_us / (double)res->win_req : 0.0;
        log_event(MON_ID, "  Kaynak %c: %ld istek, %ld kilit alma, %%%.1f cekismeli, ort. bekleme %.1f us, "
                  "su an bekleyen %d, sahibi %s",
                  res->name, res->win_req, res->win_acq, pct, avg_us, res->waiting_now,
                  res->holder >= 0 ? g_threads[res->holder].id : "-");
        res->win_req = 0;
        res->win_acq = 0;
        res->win_contended = 0;
        res->win_wait_us = 0;
    }
}

void deadlock_print_summary(void)
{
    deadlock_write_summary(stdout);
}

void deadlock_write_summary(FILE *out)
{
    pthread_mutex_lock(&g_lock);
    double elapsed_min = (double)(now_us() - g_start_us) / 60000000.0;

    fprintf(out, "\n================ KILITLENME ANALIZI OZETI ================\n");
    fprintf(out, "Tespit edilen kilitlenme olayi : %d", g_deadlock_count);
    if (elapsed_min > 0.0) {
        fprintf(out, "  (dakikada %.2f)", (double)g_deadlock_count / elapsed_min);
    }
    fprintf(out, "\n  - Dongusel bekleme (kilit)   : %d\n", g_lock_cycle_count);
    fprintf(out, "  - Kapasite kilitlenmesi      : %d\n", g_capacity_count);
    fprintf(out, "Kurtarma (kurban geri cekildi) : %d\n", g_recovery_count);
    if (g_deadlock_count > 0) {
        fprintf(out, "Tespit gecikmesi               : ort. %.1f ms, en fazla %.1f ms\n",
               (double)g_latency_total_us / 1000.0 / (double)g_deadlock_count,
               (double)g_latency_max_us / 1000.0);
    }

    fprintf(out, "\n%-7s %10s %11s %10s %8s %13s %10s %10s %9s\n", "Kaynak", "Istek", "Kilit alma",
           "Cekismeli", "Oran(%)", "Ort.bekl(us)", "Maks.bekl", "Dolu bkl.", "Bos bkl.");
    for (int r = 0; r < g_res_count; r++) {
        const DlResource *res = &g_res[r];
        double pct = res->requests > 0 ? 100.0 * (double)res->contended / (double)res->requests : 0.0;
        double avg = res->requests > 0 ? (double)res->total_wait_us / (double)res->requests : 0.0;
        fprintf(out, "%-7c %10ld %11ld %10ld %8.1f %13.1f %10d %10ld %9ld\n", res->name, res->requests,
               res->acquisitions, res->contended, pct, avg, res->max_waiting,
               res->full_blocks, res->empty_blocks);
    }

    fprintf(out, "\n%-10s %12s %16s %16s %16s\n", "Is parc.", "Bekleme", "Toplam bloke(ms)",
           "Ort. bloke(ms)", "Maks. bloke(ms)");
    for (int i = 0; i < g_thread_count; i++) {
        const DlThread *t = &g_threads[i];
        double avg = t->wait_count > 0 ? (double)t->total_blocked_us / 1000.0 / (double)t->wait_count : 0.0;
        fprintf(out, "%-10s %12ld %16.1f %16.3f %16.1f\n", t->id, t->wait_count,
               (double)t->total_blocked_us / 1000.0, avg, (double)t->max_blocked_us / 1000.0);
    }
    fprintf(out, "==========================================================\n");
    fflush(out);
    pthread_mutex_unlock(&g_lock);
}

/* ---------------------------------------------------------------------------
 * Izleme (monitor) is parcacigi
 * ------------------------------------------------------------------------- */

static void *monitor_routine(void *arg)
{
    (void)arg;
    long long last_status = now_us();

    for (;;) {
        /* Durdurma istegine hizli tepki icin kisa adimlarla uyu */
        pthread_mutex_lock(&g_lock);
        int interval = g_check_interval_ms;
        pthread_mutex_unlock(&g_lock);
        for (int slept = 0; slept < interval; slept += 50) {
            pthread_mutex_lock(&g_lock);
            bool stop = g_stop_requested;
            pthread_mutex_unlock(&g_lock);
            if (stop) {
                return NULL;
            }
            usleep((useconds_t)((interval - slept < 50 ? interval - slept : 50) * 1000));
        }

        deadlock_check_cycle();

        long long now = now_us();
        pthread_mutex_lock(&g_lock);
        if (now - last_status >= (long long)g_status_period_ms * 1000LL) {
            print_contention_status();
            last_status = now;
        }
        pthread_mutex_unlock(&g_lock);
    }
    return NULL;
}
