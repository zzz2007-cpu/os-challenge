#include <asm/asm.h>

.text

LEAF(atomic_add)
	sync
1:
	ll      v0, 0(a0)
	addu    t0, v0, a1
	sc      t0, 0(a0)
	beqz    t0, 1b
	nop
	sync
	jr      ra
	nop
END(atomic_add)

LEAF(atomic_sub)
	sync
1:
	ll      v0, 0(a0)
	subu    t0, v0, a1
	sc      t0, 0(a0)
	beqz    t0, 1b
	nop
	sync
	jr      ra
	nop
END(atomic_sub)

LEAF(atomic_cas)
	sync
1:
	ll      t0, 0(a0)
	bne     t0, a1, 2f
	nop
	move    t1, a2
	sc      t1, 0(a0)
	beqz    t1, 1b
	nop
	li      v0, 1
	sync
	jr      ra
	nop
2:
	move    v0, zero
	sync
	jr      ra
	nop
END(atomic_cas)
