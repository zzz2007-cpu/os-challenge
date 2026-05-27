#ifndef _ATOMIC_H_
#define _ATOMIC_H_

int atomic_add(volatile int *ptr, int value);
int atomic_sub(volatile int *ptr, int value);
int atomic_cas(volatile int *ptr, int old_value, int new_value);

static inline void smp_mb(void)
{
	asm volatile("sync" ::: "memory");
}

#endif
