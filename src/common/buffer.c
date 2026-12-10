#include "buffer.h"
#include <stdlib.h>

/* Tampon olusturma taslagi - Is Grubu 1 tarafindan doldurulacak */
BoundedBuffer* buffer_create(char name, int capacity) { (void)name; (void)capacity; return NULL; }
void buffer_destroy(BoundedBuffer *buf) { (void)buf; }
bool buffer_push(BoundedBuffer *buf, int item, const char *thread_id, int timeout_sec) { (void)buf; (void)item; (void)thread_id; (void)timeout_sec; return false; }
bool buffer_pop(BoundedBuffer *buf, int *item, const char *thread_id, int timeout_sec) { (void)buf; (void)item; (void)thread_id; (void)timeout_sec; return false; }
