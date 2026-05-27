#include <lib.h>

int main(void)
{
	u_int envid = syscall_getenvid();

	for (int i = 0; i < 3; i++) {
		debugf("smptest env %08x iter %d\n", envid, i);
		for (volatile int spin = 0; spin < 3000000; spin++) {
		}
		syscall_yield();
	}
	debugf("smptest env %08x done\n", envid);
	return 0;
}
