/* =============================================================================
 * test_deadlock.c - Kilitlenme Tespit Modulu Birim Testi
 * -----------------------------------------------------------------------------
 * Sorumlu: Is Grubu 3
 *
 * Bu program ana uygulamanin parcasi degildir; sadece deadlock.c modulunun
 * dogru calistigini gostermek icin yazilmistir. Bes senaryo calistirilir:
 *
 *   1) Zit sirali kilitleme (Deney 3'un kucuk modeli):
 *      C1 once A sonra B kilidini, C2 once B sonra A kilidini alir. Gercek bir
 *      kilitlenme olusur; izleyici donguyu bulmali ve kurban secerek kilitlenmeyi
 *      cozmelidir. Kilitler deadlock_lock / deadlock_unlock ile alinir.
 *
 *   2) Kapasite kilitlenmesi (Deney 5'in kucuk modeli), sadece bildirimlerle:
 *      C1 A'yi tuketip B'ye, C2 B'yi tuketip A'ya uretir; iki tampon da dolu.
 *
 *   3) Yanlis alarm olmamali:
 *      Tuketici bos tamponda bekler ama uretici calismaktadir.
 *
 *   4) Geri cekilemeyen is parcacigi kurban secilmemeli:
 *      Dongudeki is parcaciklari kilidi kurtarma destegi olmadan bekliyorsa
 *      kimseye geri cekilme istegi gonderilmemeli; kilitlenme baska yoldan
 *      cozuldugunde de geride bekleyen bir istek kalmamali.
 *
 *   5) Gercek tamponlarla kapasite kilitlenmesi:
 *      Iki kucuk sinirli tampon (kapasite 1, ikisi de dolu) ve
 *      deadlock_cond_wait sarmalayicisi ile gercek bir bekleme olusturulur.
 *
 * Derleme ve calistirma (proje kok dizininde):
 *   gcc -Wall -Wextra -pthread -Isrc/common tests/test_deadlock.c \
 *       src/common/deadlock.c src/common/utils.c -o test_deadlock
 *   ./test_deadlock
 * Tum testler gecerse cikis kodu 0'dir.
 * =============================================================================
 */
#include "deadlock.h"
#include "utils.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Basit sonuc yazdirma yardimcisi: gecerse 0, kalirsa 1 dondurur */
static int check(const char *name, bool ok)
{
    printf("%s  %s\n", ok ? "[GECTI]" : "[KALDI]", name);
    return ok ? 0 : 1;
}

/* =============================================================================
 * Senaryo 1: zit sirali kilitleme
 * ============================================================================= */

/* A ve B tamponlarinin kilitlerini temsil eden iki gercek kilit */
static pthread_mutex_t lock_a = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t lock_b = PTHREAD_MUTEX_INITIALIZER;

/* Senaryodaki is parcaciklarinin calismaya devam edip etmeyecegi */
static volatile bool scenario_running = true;

/* Her is parcaciginin iki kilidi de alip tamamladigi tur sayisi */
static int rounds_done[2];

/* Is parcacigina verilen parametreler: kimlik ve kilitlerin alinma sirasi */
typedef struct {
    const char *id;
    int index;
    pthread_mutex_t *first;
    char first_name;
    pthread_mutex_t *second;
    char second_name;
} LockOrderArgs;

static void *opposite_order_worker(void *arg)
{
    LockOrderArgs *a = (LockOrderArgs *)arg;
    while (scenario_running) {
        /* Ilk kilit: kurtarma gerekmez, cunku henuz baska kilit tutmuyoruz */
        deadlock_lock(a->id, a->first, a->first_name, false);
        usleep(20000); /* Diger is parcacigina ikinci kilidi kapma firsati ver */

        /* Ikinci kilit: kilitlenme olursa kurban secilebiliriz */
        if (!deadlock_lock(a->id, a->second, a->second_name, true)) {
            /* Kurban secildik: elimizdekini birakip biraz sonra tekrar dene */
            deadlock_unlock(a->id, a->first, a->first_name);
            usleep(40000 + (useconds_t)a->index * 15000);
            continue;
        }
        rounds_done[a->index]++;
        deadlock_unlock(a->id, a->second, a->second_name);
        deadlock_unlock(a->id, a->first, a->first_name);
        usleep(5000);
    }
    deadlock_report_exit(a->id);
    return NULL;
}

static int scenario_opposite_order(void)
{
    int failures = 0;
    printf("\n=== Senaryo 1: Zit sirali kilitleme (Deney 3 modeli) ===\n");
    deadlock_monitor_init();
    deadlock_register_thread("C1", 'A', 'B');
    deadlock_register_thread("C2", 'B', 'A');

    LockOrderArgs a1 = {"C1", 0, &lock_a, 'A', &lock_b, 'B'};
    LockOrderArgs a2 = {"C2", 1, &lock_b, 'B', &lock_a, 'A'};
    pthread_t t1, t2;
    scenario_running = true;
    pthread_create(&t1, NULL, opposite_order_worker, &a1);
    pthread_create(&t2, NULL, opposite_order_worker, &a2);

    sleep(4);
    scenario_running = false;
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);
    deadlock_monitor_destroy();

    int count = deadlock_get_count();
    failures += check("Dongusel bekleme tespit edildi", count >= 1);
    failures += check("Kurtarma sonrasi iki is parcacigi da ilerledi (ac kalan yok)",
                      rounds_done[0] >= 1 && rounds_done[1] >= 1);
    printf("      (kilitlenme sayisi: %d, tamamlanan tur: C1=%d C2=%d)\n",
           count, rounds_done[0], rounds_done[1]);
    deadlock_print_summary();
    return failures;
}

/* =============================================================================
 * Senaryo 2: kapasite kilitlenmesi (sadece bildirimlerle)
 * ============================================================================= */
static int scenario_capacity_reports(void)
{
    printf("\n=== Senaryo 2: Kapasite kilitlenmesi (Deney 5 modeli) ===\n");
    /* Bu senaryoda bekleme grafigini .dot dosyasina da yazdir */
    const char *dot_path = "tests/kilitlenme_01.dot";
    remove(dot_path);
    deadlock_set_graph_output("tests");
    deadlock_monitor_init();
    deadlock_register_thread("C1", 'A', 'B'); /* A'yi tuketir, B'ye uretir */
    deadlock_register_thread("C2", 'B', 'A'); /* B'yi tuketir, A'ya uretir */
    /* Ikisi de urettigi tampon dolu oldugu icin bekliyor */
    deadlock_report_blocked("C1", 'B', DL_WAIT_FULL);
    deadlock_report_blocked("C2", 'A', DL_WAIT_FULL);
    usleep(600000); /* esikten (300 ms) uzun bekle; izleyici kendisi yakalamali */
    int failures = check("Kapasite kilitlenmesi tespit edildi", deadlock_get_count() == 1);

    /* Tespit gecikmesi esikten (300 ms) kisa olamaz, birkac kontrol
     * araligindan (100 ms) fazla da gecikmemeli */
    double latency = deadlock_get_avg_detection_ms();
    printf("      (tespit gecikmesi: %.1f ms)\n", latency);
    failures += check("Tespit gecikmesi makul (300-600 ms arasi)",
                      latency >= 300.0 && latency <= 600.0);

    /* Grafik dosyasi yazilmis ve iki kenari da iceriyor olmali */
    FILE *f = fopen(dot_path, "r");
    bool edge1 = false, edge2 = false;
    if (f != NULL) {
        char row[256];
        while (fgets(row, sizeof(row), f) != NULL) {
            if (strstr(row, "\"C1\" -> \"C2\"") != NULL) edge1 = true;
            if (strstr(row, "\"C2\" -> \"C1\"") != NULL) edge2 = true;
        }
        fclose(f);
        remove(dot_path); /* testin biraktigi dosyayi temizle */
    }
    failures += check("Bekleme grafigi .dot dosyasina dogru yazildi", edge1 && edge2);

    deadlock_set_graph_output(NULL);
    deadlock_report_unblocked("C1");
    deadlock_report_unblocked("C2");
    deadlock_monitor_destroy();
    return failures;
}

/* =============================================================================
 * Senaryo 3: yanlis alarm olmamali
 * ============================================================================= */
static int scenario_no_false_alarm(void)
{
    printf("\n=== Senaryo 3: Normal bekleme (kilitlenme yok) ===\n");
    deadlock_monitor_init();
    deadlock_register_thread("P1", '\0', 'A'); /* calisan uretici */
    deadlock_register_thread("C1", 'A', '\0'); /* bos tamponda bekleyen tuketici */
    deadlock_report_blocked("C1", 'A', DL_WAIT_EMPTY);
    usleep(600000);
    bool found = deadlock_check_cycle();
    int failures = check("Uretici calisirken yanlis alarm verilmedi",
                         !found && deadlock_get_count() == 0);
    deadlock_report_unblocked("C1");
    deadlock_monitor_destroy();
    return failures;
}

/* =============================================================================
 * Senaryo 4: geri cekilemeyen is parcacigi kurban secilmemeli
 * ============================================================================= */
static int scenario_stale_abort(void)
{
    printf("\n=== Senaryo 4: Geri cekilemeyen is parcacigi kurban secilmiyor ===\n");
    deadlock_monitor_init();

    /* C1 A'yi, C2 B'yi tutuyor; sonra capraz olarak birbirinin kilidini bekliyorlar */
    deadlock_report_acquired("C1", 'A');
    deadlock_report_acquired("C2", 'B');
    deadlock_report_waiting("C1", 'B');
    deadlock_report_waiting("C2", 'A');
    usleep(600000); /* izleyici donguyu bulur; ama kimse geri cekilemez */

    /* Kilitlenme baska yoldan cozuluyor:
     * C2 beklemeyi birakip B'yi serbest birakiyor, C1 B'yi aliyor. */
    deadlock_report_unblocked("C2");
    deadlock_report_released("C2", 'B');
    deadlock_report_acquired("C1", 'B');
    usleep(300000); /* izleyici en az bir kez daha kontrol etsin */

    int failures = check("Kilitlenme tespit edildi", deadlock_get_count() == 1);
    bool stale = deadlock_should_abort("C1") || deadlock_should_abort("C2");
    failures += check("Kimseye gecersiz geri cekilme istegi kalmadi", !stale);
    deadlock_monitor_destroy();
    return failures;
}

/* =============================================================================
 * Senaryo 5: gercek tamponlarla kapasite kilitlenmesi
 * ============================================================================= */

/* Test icin en kucuk sinirli tampon: sadece doluluk sayaci tutulur */
typedef struct {
    char name;
    int count;
    int capacity;
    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;
} MiniBuffer;

static MiniBuffer buf_a = {'A', 1, 1, PTHREAD_MUTEX_INITIALIZER,
                           PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER};
static MiniBuffer buf_b = {'B', 1, 1, PTHREAD_MUTEX_INITIALIZER,
                           PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER};

/* Hibrit is parcacigi: elinde bir oge var, once onu cikis tamponuna koymaya calisir */
typedef struct {
    const char *id;
    MiniBuffer *in;
    MiniBuffer *out;
} HybridArgs;

static void *hybrid_worker(void *arg)
{
    HybridArgs *h = (HybridArgs *)arg;
    deadlock_register_thread(h->id, h->in->name, h->out->name);

    /* Cikis tamponuna yaz: dolu oldugu surece bekle (sarmalayici ile) */
    deadlock_lock(h->id, &h->out->mutex, h->out->name, false);
    while (h->out->count == h->out->capacity && scenario_running) {
        deadlock_cond_wait(h->id, &h->out->not_full, &h->out->mutex,
                           h->out->name, DL_WAIT_FULL, 100);
    }
    deadlock_report_unblocked(h->id); /* dongu bitti: bekleme sona erdi */
    if (h->out->count < h->out->capacity) {
        h->out->count++;
        pthread_cond_signal(&h->out->not_empty);
    }
    deadlock_unlock(h->id, &h->out->mutex, h->out->name);

    deadlock_report_exit(h->id);
    return NULL;
}

static int scenario_capacity_real(void)
{
    printf("\n=== Senaryo 5: Gercek tamponlarla kapasite kilitlenmesi ===\n");
    deadlock_monitor_init();
    scenario_running = true;

    HybridArgs h1 = {"C1", &buf_a, &buf_b}; /* A'yi tuketir, B'ye uretir */
    HybridArgs h2 = {"C2", &buf_b, &buf_a}; /* B'yi tuketir, A'ya uretir */
    pthread_t t1, t2;
    pthread_create(&t1, NULL, hybrid_worker, &h1);
    pthread_create(&t2, NULL, hybrid_worker, &h2);

    usleep(800000); /* iki tampon da dolu: ikisi de sonsuza kadar bekler */
    int count = deadlock_get_count();

    /* Kapatma: is parcaciklarini uyandirip sonlandir */
    scenario_running = false;
    pthread_cond_broadcast(&buf_a.not_full);
    pthread_cond_broadcast(&buf_b.not_full);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);
    deadlock_monitor_destroy();

    return check("Gercek tamponlarda kapasite kilitlenmesi tespit edildi", count == 1);
}

int main(void)
{
    int failures = 0;

    /* Testlerin hizli bitmesi icin kisa sureler kullan */
    deadlock_monitor_configure(100, 300, 1000);

    /* Senkronizasyon loglarinin bicimini goster (tek bir al/birak) */
    printf("\n=== Kilit loglari ornegi ===\n");
    deadlock_lock("P1", &lock_a, 'A', false);
    deadlock_unlock("P1", &lock_a, 'A');

    /* Senaryolarda cikti kalabalik olmasin diye kilit loglarini kapat */
    deadlock_set_lock_logging(false);

    failures += scenario_opposite_order();
    failures += scenario_capacity_reports();
    failures += scenario_no_false_alarm();
    failures += scenario_stale_abort();
    failures += scenario_capacity_real();

    printf("\nSonuc: %s (%d basarisiz)\n", failures == 0 ? "TUM TESTLER GECTI" : "HATA VAR", failures);
    return failures == 0 ? 0 : 1;
}
