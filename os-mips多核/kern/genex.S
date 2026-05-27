#include <asm/asm.h>
#include <stackframe.h>

.macro BUILD_HANDLER exception handler
NESTED(handle_\exception, TF_SIZE + 8, zero)
	move    a0, sp
	addiu   sp, sp, -8
	jal     \handler
	addiu   sp, sp, 8
	j       ret_from_exception
END(handle_\exception)
.endm

.text
//从异常返回
FEXPORT(ret_from_exception)
	RESTORE_ALL
	eret

NESTED(handle_int, TF_SIZE, zero)
	mfc0    t0, CP0_CAUSE//记录异常原因
	mfc0    t2, CP0_STATUS//当前使能状态
	and     t0, t2//只保留已经发生并且允许响应的中断
	andi    t1, t0, STATUS_IM7//检查是不是七号中断
	bnez    t1, timer_irq//如果是timer中断，跳转到
timer_irq:
	li      a0, 0
	j       schedule//调用调度函数
END(handle_int)

BUILD_HANDLER tlb do_tlb_refill

#if !defined(LAB) || LAB >= 4
BUILD_HANDLER mod do_tlb_mod
BUILD_HANDLER sys do_syscall
#endif

BUILD_HANDLER reserved do_reserved
