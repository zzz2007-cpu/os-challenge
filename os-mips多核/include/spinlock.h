#ifndef _SPINLOCK_H_
#define _SPINLOCK_H_

#include <atomic.h>

typedef struct spinlock {
	volatile int locked;
} spinlock_t;

#define SPINLOCK_INIT { 0 }

void spin_lock(spinlock_t *lock);
void spin_unlock(spinlock_t *lock);

#endif
