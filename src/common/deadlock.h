/* =============================================================================
 * deadlock.h - Kilitlenme (Deadlock) Tespit ve Izleme Modulu Arayuzu
 * -----------------------------------------------------------------------------
 * Sorumlu: Is Grubu 3
 *
 * Bu modul, uretici/tuketici is parcaciklarinin hangi kaynagi (A, B tamponu)
 * tuttugunu ve hangi kaynagi bekledigini takip eder. Bu bilgilerden bir
 * "Bekleme Grafigi" (Wait-for Graph) kurar ve arka planda calisan bir izleme
 * (monitor) is parcacigi ile periyodik olarak su durumlari tespit eder:
 *
 *   1) Dongusel bekleme (circular wait):
 *      Ornek: C1, A kilidini tutup B kilidini bekler; C2 ise B kilidini tutup
 *      A kilidini bekler  ->  C1 -> C2 -> C1 dongusu (Deney 3).
 *
 *   2) Kapasite kilitlenmesi:
 *      Is parcaciklari kilit yuzunden degil, tamponlar dolu/bos oldugu icin
 *      birbirini sonsuza kadar bekler (Deney 5'teki A -> B -> A dongusu).
 *
 *   3) Bloke olmus is parcaciklari:
 *      Uzun suredir bekleyen is parcaciklari icin uyari verilir.
 *
 *   4) Kaynak cekismesi (resource contention):
 *      Her kaynak icin kac kez kilit alindigi, bunlarin kacinda beklemek
 *      gerektigi ve ortalama bekleme suresi periyodik olarak raporlanir.
 *
 * -----------------------------------------------------------------------------
 * ENTEGRASYON REHBERI (Is Grubu 1 ve 2 icin)
 * -----------------------------------------------------------------------------
 * main.c (Is Grubu 1):
 *     deadlock_monitor_init();            // is parcaciklari baslamadan once
 *     ... is parcaciklarini baslat ...
 *     ... t saniye bekle ...
 *     deadlock_monitor_destroy();         // is parcaciklarini durdurmadan once
 *     deadlock_print_summary();           // performans raporu ile birlikte
 *
 * producer.c / consumer.c (Is Grubu 2), is parcacigi basinda bir kez:
 *     deadlock_register_thread("C3", 'B', 'A');   // B'yi tuketir, A'yi uretir
 *     deadlock_register_thread("P1", '\0', 'A');  // sadece A uretir
 *   ve is parcacigi sonlanirken:
 *     deadlock_report_exit("C3");
 *
 * buffer.c (Is Grubu 1) - ONERILEN KOLAY YOL: hazir sarmalayicilar
 * Asagidaki fonksiyonlar kilit/bekleme islemini yapar VE gerekli tum
 * bildirimleri kendisi gonderir; ayrica kanca cagirmaya gerek kalmaz.
 *
 *   pthread_mutex_lock(&buf->mutex)    yerine:
 *       deadlock_lock(tid, &buf->mutex, buf->name, false);
 *   pthread_mutex_unlock(&buf->mutex)  yerine:
 *       deadlock_unlock(tid, &buf->mutex, buf->name);
 *
 *   Tampon dolu beklemesi (bos icin not_empty ve DL_WAIT_EMPTY):
 *       while (buf->count == buf->capacity && system_running) {
 *           deadlock_cond_wait(tid, &buf->not_full, &buf->mutex,
 *                              buf->name, DL_WAIT_FULL, 100);
 *       }
 *       deadlock_report_unblocked(tid);   // dongu bittikten sonra BIR KEZ
 *
 * Kilitlenmeden kurtarma (Deney 3, ic ice kilit alan hibrit tuketici):
 *     if (!deadlock_lock(tid, &b->mutex, 'B', true)) {
 *         // Izleyici bizi kurban secti: elimizdeki A kilidini birak,
 *         // biraz bekle ve bastan tekrar dene.
 *         deadlock_unlock(tid, &a->mutex, 'A');
 *     }
 *
 * Elle kanca cagirmak isteyen icin (sarmalayici kullanmadan) sira:
 *     deadlock_report_waiting  -> pthread_mutex_lock   -> deadlock_report_acquired
 *     deadlock_report_released -> pthread_mutex_unlock
 *     deadlock_report_blocked  -> pthread_cond_wait... -> deadlock_report_unblocked
 * =============================================================================
 */
#ifndef DEADLOCK_H
#define DEADLOCK_H

#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>

/* Izlenebilecek en fazla is parcacigi ve kaynak (tampon) sayisi */
#define DL_MAX_THREADS   64
#define DL_MAX_RESOURCES 8
/* Is parcacigi kimligi icin ayrilan en fazla karakter sayisi ("P1", "C10") */
#define DL_ID_LEN        16

/* Bir is parcaciginin tampon kosulu yuzunden neden bekledigi */
typedef enum {
    DL_WAIT_FULL,  /* Tampon dolu: uretici, bir tuketicinin yer acmasini bekler */
    DL_WAIT_EMPTY  /* Tampon bos: tuketici, bir ureticinin veri koymasini bekler */
} DlWaitType;

/* ---------------------- Yasam dongusu ---------------------- */

/* Modulun tum durumunu sifirlar ve arka plandaki izleme is parcacigini baslatir. */
void deadlock_monitor_init(void);

/*
 * Izleme ayarlarini degistirir (istege bagli, init'ten ONCE cagrilmali).
 * Sifir veya negatif verilen deger degistirilmez.
 *   check_interval_ms : grafigin kac ms'de bir kontrol edilecegi (varsayilan 200)
 *   threshold_ms      : bir beklemenin "kalici" sayilmasi icin gereken sure
 *                       (varsayilan 1000); kisa sureli normal beklemeler
 *                       kilitlenme sanilmasin diye kullanilir
 *   status_period_ms  : kaynak cekismesi ozetinin kac ms'de bir basilacagi
 *                       (varsayilan 5000)
 */
void deadlock_monitor_configure(int check_interval_ms, int threshold_ms, int status_period_ms);

/*
 * Her kilitlenme olayinda bekleme grafigini Graphviz (.dot) dosyasi olarak
 * verilen klasore yazar: <klasor>/kilitlenme_01.dot, kilitlenme_02.dot ...
 * Klasor onceden var olmalidir. NULL veya "" verilirse dosya yazilmaz
 * (varsayilan). Resme cevirmek icin: dot -Tpng kilitlenme_01.dot -o graf.png
 */
void deadlock_set_graph_output(const char *directory);

/* Izleme is parcacigini durdurur ve bekler (join). Ozet icin deadlock_print_summary. */
void deadlock_monitor_destroy(void);

/* ---------------------- Is parcacigi kaydi ---------------------- */

/*
 * Is parcacigini, tukettigi (input_buf) ve urettigi (output_buf) tampon ile
 * kaydeder. Tampon yoksa '\0' verilir. Bu bilgi, "tampon dolu/bos" beklemelerinde
 * kimin kimi bekledigini bulmak icin kullanilir.
 */
void deadlock_register_thread(const char *thread_id, char input_buf, char output_buf);

/* Is parcacigi sonlandiginda cagrilir; tuttugu kaynaklar serbest sayilir. */
void deadlock_report_exit(const char *thread_id);

/* ---------------------- Kilit (mutex) olaylari ---------------------- */

/* Is parcacigi, resource_name kaynaginin kilidini istemek uzere. */
void deadlock_report_waiting(const char *thread_id, char resource_name);

/* Is parcacigi kilidi aldi. */
void deadlock_report_acquired(const char *thread_id, char resource_name);

/* Is parcacigi kilidi birakmak uzere. */
void deadlock_report_released(const char *thread_id, char resource_name);

/* ---------------------- Kosul (dolu/bos) beklemeleri ---------------------- */

/*
 * Is parcacigi, tampon dolu/bos oldugu icin kosul degiskeninde beklemeye
 * basliyor. pthread_cond_wait kilidi gecici olarak biraktigi icin modul de
 * kilidi serbest sayar.
 */
void deadlock_report_blocked(const char *thread_id, char resource_name, DlWaitType type);

/*
 * Bekleme bitti. Kosul beklemesinden donuldugunde kilit yeniden alinmis
 * sayilir. Kilit beklemesi iptal edildiyse (kurtarma) sadece bekleme silinir.
 */
void deadlock_report_unblocked(const char *thread_id);

/* ---------------------- Hazir sarmalayicilar ---------------------- */

/*
 * Kilidi alir ve izleme modulune gerekli tum bildirimleri yapar.
 *   allow_abort = false : kilit alinana kadar bekler, her zaman true doner.
 *   allow_abort = true  : beklerken izleyici bu is parcacigini kilitlenme
 *                         kurbani secerse beklemeyi birakir ve false doner
 *                         (kilit ALINMAMISTIR). Cagiran, tuttugu diger
 *                         kilitleri birakip daha sonra tekrar denemelidir.
 */
bool deadlock_lock(const char *thread_id, pthread_mutex_t *mutex, char resource_name,
                   bool allow_abort);

/* Kilidi birakir ve izleme modulune bildirir. */
void deadlock_unlock(const char *thread_id, pthread_mutex_t *mutex, char resource_name);

/*
 * deadlock_lock / deadlock_unlock'in senkronizasyon loglarini acar/kapatir
 * (varsayilan: ACIK). Log bicimi, log_event uzerinden:
 *     [P1        ] A kilidini aldi
 *     [P1        ] A kilidini birakti
 *     [C3        ] B kilidini beklemekten vazgecti (kilitlenme kurtarma)
 * Kilidi bu fonksiyonlarla alan kodun ayrica ayni logu basmasina gerek yoktur.
 * Not: deadlock_cond_wait icinde pthread_cond_timedwait'in kilidi gecici olarak
 * birakip geri almasi loglanmaz; bu, beklemenin bir parcasidir.
 * Cok yuksek yukte cikti hacmini azaltmak icin false verilebilir.
 */
void deadlock_set_lock_logging(bool enabled);

/*
 * Kosul degiskeninde EN FAZLA timeout_ms kadar bekler (tampon dolu/bos).
 * Cagrilmadan once mutex alinmis olmalidir; donuste mutex yine alinmistir.
 * Kosul hala saglanmiyorsa tekrar cagrilmak uzere bir while dongusu icinde
 * kullanilir; dongu bitince deadlock_report_unblocked BIR KEZ cagrilir.
 * Donus: 0 = sinyal geldi, ETIMEDOUT = sure doldu, diger = pthread hata kodu.
 */
int deadlock_cond_wait(const char *thread_id, pthread_cond_t *cond, pthread_mutex_t *mutex,
                       char resource_name, DlWaitType type, int timeout_ms);

/* ---------------------- Tespit ve raporlama ---------------------- */

/*
 * Bekleme grafigini bir kez kontrol eder. Kalici kilitlenme varsa ayrintilari
 * loglar ve true dondurur. Izleme is parcacigi bunu periyodik cagirir; testler
 * dogrudan da cagirabilir.
 */
bool deadlock_check_cycle(void);

/*
 * Izleme modulu bu is parcacigini dongunun kurbani (victim) olarak sectiyse
 * true dondurur (ve istegi temizler). Kurtarma destekleyen kod kullanir.
 */
bool deadlock_should_abort(const char *thread_id);

/* Program basindan beri tespit edilen kilitlenme olayi sayisi. */
int deadlock_get_count(void);

/*
 * Kilitlenmenin olusmasi ile tespit edilmesi arasinda gecen ortalama sure (ms).
 * Hic kilitlenme yoksa 0 dondurur.
 */
double deadlock_get_avg_detection_ms(void);

/* Kilitlenme sayilari, kaynak cekismesi ve bloke sureleri ozetini basar. */
void deadlock_print_summary(void);
/* Ayni ozeti verilen akisa (ekran veya dosya) yazar */
void deadlock_write_summary(FILE *out);

#endif /* DEADLOCK_H */
