#ifndef __SCHED_H__
#define __SCHED_H__

void schedule(int yield) __attribute__((noreturn));
void sched_lock_acquire(void);
void sched_lock_release(void);

#endif /* __SCHED_H__ */
