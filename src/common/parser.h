#ifndef PARSER_H
#define PARSER_H

#define MAX_THREADS 64

typedef enum {
    THREAD_PRODUCER,
    THREAD_CONSUMER,
    THREAD_HYBRID // Hem tuketip hem ureten is parcacigi (orn: B>C3>A)
} ThreadRole;

typedef struct {
    char id[16];     // Orn: "P1", "C1", "C3"
    ThreadRole role; // Is parcacigi rolu
    char input_buf;  // Tuketim yaptigi tampon ('A', 'B' veya '\0')
    char output_buf; // Uretim yaptigi tampon ('A', 'B' veya '\0')
    int interval_ms; // Uretim/tuketim periyodu (ms)
} ThreadConfig;

typedef struct {
    int cap_A;        // A tamponu boyutu
    int cap_B;        // B tamponu boyutu
    int duration_sec; // Toplam calisma suresi (t)
    int thread_count; // Toplam is parcacigi sayisi
    ThreadConfig threads[MAX_THREADS];
} SystemConfig;

int parse_config_file(const char *filepath, SystemConfig *config);

#endif
