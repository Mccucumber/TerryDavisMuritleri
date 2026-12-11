#ifndef UTILS_H
#define UTILS_H

#include <stdbool.h>

extern volatile bool system_running;

void log_event(const char *thread_id, const char *format, ...);
long current_time_ms(void);
void print_performance_report(double elapsed_sec);

#endif
