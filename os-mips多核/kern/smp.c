#include <asm/cp0regdef.h>
#include <machine.h>
#include <printk.h>
#include <sched.h>
#include <smp.h>

struct CpuLocal cpu_locals[NR_CPUS];
volatile int smp_boot_magic;
volatile int smp_sched_ready;

static void smp_test_handler(u_int arg0, u_int arg1)
{
	(void)arg0;
	(void)arg1;
	printk("[%d] Received IPI message\n", smp_cpu_index());
}

void smp_bootstrap_cpu0(void)
{
	cpu_locals[0].cpu_id = 0;
	cpu_locals[0].initialized = 1;
	cpu_locals[0].cpu_curenv = NULL;
	cpu_locals[0].cpu_cur_pgdir = NULL;
	cpu_locals[0].cpu_sched_count = 0;
	cpu_locals[0].cpu_timer_irq_count = 0;
	cpu_locals[0].cpu_mailbox_ipi_count = 0;
	cpu_locals[0].cpu_tlb_shootdown_count = 0;
}

void smp_init(void)
{
	smp_bootstrap_cpu0();
	smp_boot_magic = SMP_BOOT_MAGIC;
	asm volatile("sync" ::: "memory");
	printk("[0] boot cpu initialized\n");
	printk("[0] starting secondary cpus\n");
}

void smp_start_schedulers(void)
{
	smp_sched_ready = 1;
	asm volatile("sync" ::: "memory");
}

void smp_group_function_call(smp_call_func_t func, u_int arg0, u_int arg1)
{
	for (int i = 0; i < NR_CPUS; i++) {
		if (i == smp_cpu_index() || !cpu_locals[i].initialized) {
			continue;
		}
		cpu_locals[i].call_func = func;
		cpu_locals[i].call_arg0 = arg0;
		cpu_locals[i].call_arg1 = arg1;
		asm volatile("sync" ::: "memory");
		cpu_locals[i].ipi_pending = IPI_CALL;
		asm volatile("sync" ::: "memory");
	}
}

void smp_poll_ipi(void)
{
	int id = smp_cpu_index();
	if (cpu_locals[id].ipi_pending == IPI_CALL) {
		smp_call_func_t func = cpu_locals[id].call_func;
		u_int arg0 = cpu_locals[id].call_arg0;
		u_int arg1 = cpu_locals[id].call_arg1;
		u_int count = ++cpu_locals[id].cpu_mailbox_ipi_count;
		cpu_locals[id].ipi_pending = IPI_NONE;
		asm volatile("sync" ::: "memory");
		if (count <= 8) {
			printk("[%d] mailbox/polling IPI_CALL count = %u\n", id, count);
		}
		if (func) {
			func(arg0, arg1);
		}
	}
}

void smp_test_ipi(void)
{
	printk("[0] Sending IPI message to slave CPUs\n");
	smp_group_function_call(smp_test_handler, 0, 0);
}

void smp_secondary_main(u_int id)
{
	if (id >= NR_CPUS) {
		id = 1;
	}
	cpu_locals[id].cpu_id = id;
	cpu_locals[id].cpu_curenv = NULL;
	cpu_locals[id].cpu_cur_pgdir = NULL;
	cpu_locals[id].cpu_sched_count = 0;
	cpu_locals[id].cpu_timer_irq_count = 0;
	cpu_locals[id].cpu_mailbox_ipi_count = 0;
	cpu_locals[id].cpu_tlb_shootdown_count = 0;
	while (smp_boot_magic != SMP_BOOT_MAGIC) {
		asm volatile("sync; nop" ::: "memory");
	}
	cpu_locals[id].initialized = 1;
	asm volatile("sync" ::: "memory");
	printk("[%d] secondary cpu initialized\n", id);
	while (!smp_sched_ready) {
		smp_poll_ipi();
		asm volatile("nop");
	}
	printk("[%d] entering scheduler\n", id);
	schedule(0);
}
