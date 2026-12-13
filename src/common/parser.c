/*
 * parser.c - Yapilandirma Dosyasi Ayristiricisi
 * Sorumlu: Is Grubu 2
 *
 * Calisma sirasi:
 *   1) Dosya satir satir okunur; yorumlar ve bosluklar temizlenir.
 *   2) Her satir turune gore (boyut, baglanti, deger) islenir.
 *   3) Dosya bitince eksik veya tutarsiz tanim olup olmadigi kontrol edilir.
 * Satirlarin sirasi onemli degildir; "P1:2" satiri "P1>A" satirindan once gelebilir.
 */
#include "parser.h"
#include "utils.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOG_ID      "PARSER"
#define MAX_LINE    256 /* Bir satirda izin verilen en fazla karakter */
#define MIN_THREADS 3   /* Proje yonergesindeki en az is parcacigi sayisi */

/* Ayristirma suresince tutulan gecici durum */
typedef struct {
    SystemConfig cfg;
    bool linked[MAX_THREADS]; /* Is parcaciginin baglantisi (P1>A) tanimlandi mi? */
    bool nested_mode;         /* "mode:deadlock" satiri goruldu mu? */
    int line_no;              /* Hata mesajlari icin islenen satirin numarasi */
} ParserState;

/* Yorumu ve tum bosluk karakterlerini (satir sonlari dahil) yerinde siler. */
static void clean_line(char *line)
{
    char *comment = strstr(line, "//");
    if (comment != NULL) {
        *comment = '\0';
    }

    char *dst = line;
    for (const char *src = line; *src != '\0'; src++) {
        if (!isspace((unsigned char)*src)) {
            *dst++ = *src;
        }
    }
    *dst = '\0';
}

/* Metnin tamami pozitif bir tamsayi ise degeri yazar ve true dondurur. */
static bool parse_positive_int(const char *text, int *value)
{
    if (!isdigit((unsigned char)text[0])) {
        return false;
    }

    char *end = NULL;
    errno = 0;
    long number = strtol(text, &end, 10);
    if (errno != 0 || *end != '\0' || number <= 0 || number > INT_MAX) {
        return false;
    }
    *value = (int)number;
    return true;
}

/* Metin bir tampon adi mi ("A" veya "B")? */
static bool is_buffer_name(const char *text)
{
    return strcmp(text, "A") == 0 || strcmp(text, "B") == 0;
}

/* Metin, verilen harfle baslayip rakamlarla devam eden bir kimlik mi (P1, C10)? */
static bool is_thread_id(const char *text, char prefix)
{
    size_t len = strlen(text);
    if (text[0] != prefix || len < 2 || len >= sizeof(((ThreadConfig *)0)->id)) {
        return false;
    }
    return strspn(text + 1, "0123456789") == len - 1;
}

/* Kimligi verilen is parcacigini bulur, yoksa ekler. Yer kalmadiysa -1 dondurur. */
static int find_or_add_thread(ParserState *st, const char *id)
{
    for (int i = 0; i < st->cfg.thread_count; i++) {
        if (strcmp(st->cfg.threads[i].id, id) == 0) {
            return i;
        }
    }
    if (st->cfg.thread_count >= MAX_THREADS) {
        log_event(LOG_ID, "HATA (satir %d): en fazla %d is parcacigi tanimlanabilir",
                  st->line_no, MAX_THREADS);
        return -1;
    }

    int index = st->cfg.thread_count++;
    snprintf(st->cfg.threads[index].id, sizeof(st->cfg.threads[index].id), "%s", id);
    return index;
}

/* Tampon boyutu satiri: A[22] */
static bool parse_buffer_size(ParserState *st, char *line)
{
    char *open = strchr(line, '[');
    size_t len = strlen(line);
    int capacity = 0;

    if (line[len - 1] != ']') {
        log_event(LOG_ID, "HATA (satir %d): ']' eksik: %s", st->line_no, line);
        return false;
    }
    line[len - 1] = '\0';
    *open = '\0';

    if (!is_buffer_name(line) || !parse_positive_int(open + 1, &capacity)) {
        log_event(LOG_ID, "HATA (satir %d): tampon tanimi A[sayi] veya B[sayi] olmali",
                  st->line_no);
        return false;
    }

    int *target = (line[0] == 'A') ? &st->cfg.cap_A : &st->cfg.cap_B;
    if (*target != 0) {
        log_event(LOG_ID, "HATA (satir %d): %s tamponu iki kez tanimlanmis", st->line_no, line);
        return false;
    }
    *target = capacity;
    return true;
}

/* Baglanti satiri: P1>A (uretici), A>C1 (tuketici) veya B>C3>A (hibrit) */
static bool parse_link(ParserState *st, char *line)
{
    /* Satiri '>' karakterlerinden en fazla uc parcaya bol */
    char *first = line;
    char *second = strchr(line, '>');
    *second++ = '\0';
    char *third = strchr(second, '>');
    if (third != NULL) {
        *third++ = '\0';
    }

    const char *id = NULL;
    ThreadRole role;
    char input = '\0';
    char output = '\0';

    if (third == NULL && is_thread_id(first, 'P') && is_buffer_name(second)) {
        id = first;
        role = THREAD_PRODUCER;
        output = second[0];
    } else if (third == NULL && is_buffer_name(first) && is_thread_id(second, 'C')) {
        id = second;
        role = THREAD_CONSUMER;
        input = first[0];
    } else if (third != NULL && is_buffer_name(first) && is_thread_id(second, 'C') &&
               is_buffer_name(third) && first[0] != third[0]) {
        id = second;
        role = THREAD_HYBRID;
        input = first[0];
        output = third[0];
    } else {
        log_event(LOG_ID, "HATA (satir %d): gecersiz baglanti (ornek: P1>A, A>C1, B>C3>A)",
                  st->line_no);
        return false;
    }

    int index = find_or_add_thread(st, id);
    if (index < 0) {
        return false;
    }
    if (st->linked[index]) {
        log_event(LOG_ID, "HATA (satir %d): %s icin ikinci baglanti tanimlanmis",
                  st->line_no, id);
        return false;
    }

    ThreadConfig *tc = &st->cfg.threads[index];
    tc->role = role;
    tc->input_buf = input;
    tc->output_buf = output;
    st->linked[index] = true;
    return true;
}

/* Deger satiri: t:60 (sure), P1:2 (periyot) veya mode:deadlock */
static bool parse_value(ParserState *st, char *line)
{
    char *text = strchr(line, ':');
    *text++ = '\0';

    if (strcmp(line, "mode") == 0) {
        if (strcmp(text, "deadlock") != 0) {
            log_event(LOG_ID, "HATA (satir %d): bilinmeyen mod: %s", st->line_no, text);
            return false;
        }
        st->nested_mode = true;
        return true;
    }

    int value = 0;
    if (!parse_positive_int(text, &value)) {
        log_event(LOG_ID, "HATA (satir %d): '%s' icin pozitif bir tamsayi bekleniyor",
                  st->line_no, line);
        return false;
    }

    int *target = NULL;
    if (strcmp(line, "t") == 0) {
        target = &st->cfg.duration_sec;
    } else if (is_thread_id(line, 'P') || is_thread_id(line, 'C')) {
        int index = find_or_add_thread(st, line);
        if (index < 0) {
            return false;
        }
        target = &st->cfg.threads[index].interval_ms;
    } else {
        log_event(LOG_ID, "HATA (satir %d): bilinmeyen ad: %s", st->line_no, line);
        return false;
    }

    if (*target != 0) {
        log_event(LOG_ID, "HATA (satir %d): '%s' degeri iki kez verilmis", st->line_no, line);
        return false;
    }
    *target = value;
    return true;
}

/* Temizlenmis bir satiri turune gore ilgili fonksiyona yonlendirir. */
static bool parse_line(ParserState *st, char *line)
{
    if (line[0] == '\0') {
        return true; /* Bos satir veya sadece yorum */
    }
    if (strchr(line, '[') != NULL) {
        return parse_buffer_size(st, line);
    }
    if (strchr(line, '>') != NULL) {
        return parse_link(st, line);
    }
    if (strchr(line, ':') != NULL) {
        return parse_value(st, line);
    }
    log_event(LOG_ID, "HATA (satir %d): anlasilamayan satir: %s", st->line_no, line);
    return false;
}

/* Adi verilen tamponun boyutu tanimlanmis mi? '\0' "tampon yok" demektir, gecerlidir. */
static bool buffer_is_usable(const SystemConfig *cfg, char name)
{
    return name == '\0' || (name == 'A' && cfg->cap_A > 0) || (name == 'B' && cfg->cap_B > 0);
}

/* Dosya bittikten sonra eksik tanimlari denetler ve kilitlenme modunu uygular. */
static bool validate_config(ParserState *st)
{
    SystemConfig *cfg = &st->cfg;

    if (cfg->duration_sec == 0) {
        log_event(LOG_ID, "HATA: calisma suresi (t:sayi) tanimlanmamis");
        return false;
    }
    if (cfg->thread_count < MIN_THREADS) {
        log_event(LOG_ID, "HATA: en az %d is parcacigi gerekli, %d tane tanimli",
                  MIN_THREADS, cfg->thread_count);
        return false;
    }

    for (int i = 0; i < cfg->thread_count; i++) {
        ThreadConfig *tc = &cfg->threads[i];
        if (!st->linked[i]) {
            log_event(LOG_ID, "HATA: %s icin baglanti tanimlanmamis", tc->id);
            return false;
        }
        if (tc->interval_ms == 0) {
            log_event(LOG_ID, "HATA: %s icin periyot tanimlanmamis (ornek: %s:10)",
                      tc->id, tc->id);
            return false;
        }
        if (!buffer_is_usable(cfg, tc->input_buf) || !buffer_is_usable(cfg, tc->output_buf)) {
            log_event(LOG_ID, "HATA: %s boyutu tanimlanmamis bir tampon kullaniyor", tc->id);
            return false;
        }
        tc->nested_lock = st->nested_mode && tc->role == THREAD_HYBRID;
    }
    return true;
}

int parse_config_file(const char *filepath, SystemConfig *config)
{
    if (filepath == NULL || config == NULL) {
        return -1;
    }

    FILE *file = fopen(filepath, "r");
    if (file == NULL) {
        log_event(LOG_ID, "HATA: %s acilamadi (%s)", filepath, strerror(errno));
        return -1;
    }

    ParserState st;
    memset(&st, 0, sizeof(st));

    char line[MAX_LINE];
    bool ok = true;
    while (ok && fgets(line, sizeof(line), file) != NULL) {
        st.line_no++;
        /* Satir sonu yoksa ve dosya bitmediyse satir diziye sigmamistir */
        if (strchr(line, '\n') == NULL && !feof(file)) {
            log_event(LOG_ID, "HATA (satir %d): satir cok uzun (en fazla %d karakter)",
                      st.line_no, MAX_LINE - 2);
            ok = false;
            break;
        }
        clean_line(line);
        ok = parse_line(&st, line);
    }

    if (ok && ferror(file)) {
        log_event(LOG_ID, "HATA: %s okunurken hata olustu", filepath);
        ok = false;
    }
    fclose(file);

    if (!ok || !validate_config(&st)) {
        return -1;
    }

    *config = st.cfg;
    return 0;
}
