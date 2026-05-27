#include <env.h>
#include <pmap.h>
#include <printk.h>
#include <smp.h>
#include <trap.h>
#include <asm/cp0regdef.h>

extern void handle_int(void);
extern void handle_tlb(void);
extern void handle_sys(void);
extern void handle_mod(void);
extern void handle_reserved(void);
// 是一个长度为32的数组，数组中每一个元素都是一个函数指针
void (*exception_handlers[32])(void) = {
    [0 ... 31] = handle_reserved, // 所有未知异常，交给保留异常处理函数
    [0] = handle_int,             // 覆盖0号，时钟中断等等
    [2 ... 3] = handle_tlb,
#if !defined(LAB) || LAB >= 4
    [1] = handle_mod, // 表示TLBstore异常
    [8] = handle_sys, // 表示系统调用
#endif
};

/* Overview:
 *   The fallback handler when an unknown exception code is encountered.
 *   'genex.S' wraps this function in 'handle_reserved'.
 */
void do_reserved(struct Trapframe *tf)
{
    print_tf(tf);
    panic("Unknown ExcCode %2d", (tf->cp0_cause >> 2) & 0x1f);
}

int do_interrupt(struct Trapframe *tf)
{
    u_int pending = tf->cp0_cause & tf->cp0_status;
    int cpu = smp_cpu_index();

    smp_poll_ipi();

    if (pending & STATUS_IM7) {
        u_int count = ++thiscpu()->cpu_timer_irq_count;
        if (count <= 5) {
            printk("[%d] timer irq count = %u env=%08x\n", cpu, count,
                   curenv ? curenv->env_id : 0);
        }
        return 1;
    }

    if (pending) {
        static u_int unknown_irq_count[NR_CPUS];
        u_int count = ++unknown_irq_count[cpu];
        if (count <= 3) {
            printk("[%d] unknown irq pending=%08x count=%u\n", cpu, pending, count);
        }
    }
    return 0;
}
