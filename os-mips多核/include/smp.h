#ifndef _SMP_H_
#define _SMP_H_

#include <mmu.h>
#include <types.h>

#define NR_CPUS 2
#define SMP_BOOT_MAGIC 0x534d5031
#define IPI_NONE 0
#define IPI_CALL 2

struct Env;

typedef void (*smp_call_func_t)(u_int, u_int);

struct CpuLocal {
	volatile int cpu_id;
	volatile int initialized;
	volatile int ipi_pending;
	volatile smp_call_func_t call_func;
	volatile u_int call_arg0;
	volatile u_int call_arg1;
	struct Env *cpu_curenv;
	Pde *cpu_cur_pgdir;
	int cpu_sched_count;
	u_int cpu_timer_irq_count;
	u_int cpu_mailbox_ipi_count;
	u_int cpu_tlb_shootdown_count;
};

extern struct CpuLocal cpu_locals[NR_CPUS];
extern volatile int smp_boot_magic;
extern volatile int smp_sched_ready;

static inline int cpu_id(void)
{
	u_int ebase;
	asm volatile("mfc0 %0, $15, 1" : "=r"(ebase));
	return ebase & 0x3ff;
}

static inline int smp_cpu_index(void)
{
	int id = cpu_id();
	return id < NR_CPUS ? id : 0;
}

static inline struct CpuLocal *thiscpu(void)
{
	return &cpu_locals[smp_cpu_index()];
}

static inline u_long smp_kstacktop(void)
{
	return KSTACKTOP - smp_cpu_index() * KSTKSIZE;
}

#define curenv (thiscpu()->cpu_curenv)
#define cur_pgdir (thiscpu()->cpu_cur_pgdir)

void smp_bootstrap_cpu0(void);
void smp_init(void);
void smp_start_schedulers(void);
void smp_secondary_main(u_int id) __attribute__((noreturn));
void smp_group_function_call(smp_call_func_t func, u_int arg0, u_int arg1);
void smp_poll_ipi(void);
void smp_test_ipi(void);

#endif
