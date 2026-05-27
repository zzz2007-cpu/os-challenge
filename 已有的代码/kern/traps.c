#include <env.h>
#include <pmap.h>
#include <printk.h>
#include <trap.h>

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
