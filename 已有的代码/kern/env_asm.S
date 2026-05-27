#include <asm/asm.h>
#include <mmu.h>
#include <trap.h>
#include <kclock.h>

.text
LEAF(env_pop_tf)
.set reorder
.set at
	mtc0    a1, CP0_ENTRYHI
	move    sp, a0//栈指针sp指向这个进程保存的异常现场
	RESET_KCLOCK
	j       ret_from_exception//异常返回函数
END(env_pop_tf)
