#include <spinlock.h>

void spin_lock(spinlock_t *lock)
{
	while (!atomic_cas(&lock->locked, 0, 1)) {
		while (lock->locked) {
			asm volatile("nop");
		}
	}
	smp_mb();
}

void spin_unlock(spinlock_t *lock)
{
	smp_mb();
	lock->locked = 0;
	smp_mb();
}
