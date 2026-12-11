#include "utils.h"
#include <stdio.h>
#include <stdarg.h>
#include <sys/time.h>

volatile bool system_running = true;

/* Zaman damgali loglama taslagi - Is Grubu 1 tarafindan genisletilecek */
void log_event(const char *thread_id, const char *format, ...) {
    va_list args;
    printf("[%s] ", thread_id);
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    printf("\n");
}

long current_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000L) + (tv.tv_usec / 1000L);
}

void print_performance_report(double elapsed_sec) {
    printf("Toplam sure: %.2f sn\n", elapsed_sec);
}
