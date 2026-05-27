#include <elf.h>
#include <pmap.h>
// 判断是不是ELF文件
const Elf32_Ehdr *elf_from(const void *binary, size_t size)
{
	const Elf32_Ehdr *ehdr = (const Elf32_Ehdr *)binary;
	if (size >= sizeof(Elf32_Ehdr) && ehdr->e_ident[EI_MAG0] == ELFMAG0 &&
		ehdr->e_ident[EI_MAG1] == ELFMAG1 && ehdr->e_ident[EI_MAG2] == ELFMAG2 &&
		ehdr->e_ident[EI_MAG3] == ELFMAG3 && ehdr->e_type == 2)
	{
		return ehdr;
	}
	return NULL;
}

/* Overview:
 *   load an elf format binary file. Map all section
 * at correct virtual address.
 *
 * Pre-Condition:
 *   `binary` can't be NULL and `size` is the size of binary.
 *
 * Post-Condition:
 *   Return 0 if success. Otherwise return < 0.
 *   If success, the entry point of `binary` will be stored in `start`
 */
// 把一个ELF段加载到内存
int elf_load_seg(Elf32_Phdr *ph, const void *bin, elf_mapper_t map_page, void *data)
{
	// 加载到哪个虚拟地址
	u_long va = ph->p_vaddr;
	// 这个段在ELF文件里多少字节
	size_t bin_size = ph->p_filesz;
	// 在内存多少字节
	size_t sgsize = ph->p_memsz;
	// 页表权限
	u_int perm = PTE_V;
	// 如果ELF段可写，那就加写权限
	if (ph->p_flags & PF_W)
	{
		perm |= PTE_D;
	}

	int r;
	size_t i;
	// 段起始虚拟地址在页内的偏移
	u_long offset = va - ROUNDDOWN(va, PAGE_SIZE);
	if (offset != 0)
	{
		if ((r = map_page(data, va, offset, perm, bin,
						  MIN(bin_size, PAGE_SIZE - offset))) != 0)
		{
			return r;
		}
	} // 特殊处理有偏移的情况

	/* Step 1: load all content of bin into memory. */
	for (i = offset ? MIN(bin_size, PAGE_SIZE - offset) : 0; i < bin_size; i += PAGE_SIZE)
	{
		if ((r = map_page(data, va + i, 0, perm, bin + i, MIN(bin_size - i, PAGE_SIZE))) !=
			0)
		{
			return r;
		}
	}

	/* Step 2: alloc pages to reach `sgsize` when `bin_size` < `sgsize`. segsize是这个段在内存应该占多少字节*/
	while (i < sgsize)
	{
		if ((r = map_page(data, va + i, 0, perm, NULL, MIN(sgsize - i, PAGE_SIZE))) != 0)
		{
			return r;
		}
		i += PAGE_SIZE;
	}
	return 0;
}
