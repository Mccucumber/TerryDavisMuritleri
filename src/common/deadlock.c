#include "deadlock.h"

/* Kilitlenme tespit taslagi - Is Grubu 3 tarafindan doldurulacak */
void deadlock_monitor_init(void) {}
void deadlock_report_waiting(const char *thread_id, char resource_name) { (void)thread_id; (void)resource_name; }
void deadlock_report_acquired(const char *thread_id, char resource_name) { (void)thread_id; (void)resource_name; }
void deadlock_report_released(const char *thread_id, char resource_name) { (void)thread_id; (void)resource_name; }
bool deadlock_check_cycle(void) { return false; }
void deadlock_monitor_destroy(void) {}
