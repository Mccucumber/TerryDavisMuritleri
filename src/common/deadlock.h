#ifndef DEADLOCK_H
#define DEADLOCK_H

#include <stdbool.h>

/* Kilitlenme izleme ve tespit modulu arayuzu */
void deadlock_monitor_init(void);
void deadlock_report_waiting(const char *thread_id, char resource_name);
void deadlock_report_acquired(const char *thread_id, char resource_name);
void deadlock_report_released(const char *thread_id, char resource_name);
bool deadlock_check_cycle(void);
void deadlock_monitor_destroy(void);

#endif
