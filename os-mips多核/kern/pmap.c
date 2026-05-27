#include <bitops.h>
#include <env.h>
#include <malta.h>
#include <mmu.h>
#include <pmap.h>
#include <printk.h>
#include <error.h>
#include <spinlock.h>
/* These variables are set by mips_detect_memory(ram_low_size); */
static u_long memsize; /* Maximum physical address 总物理内存的字节数*/
u_long npage;		   /* Amount of memory(in pages) 总物理页数*/

struct Page *pages;	   // 一个大数组，数组中每一个元素对应一个物理页的管理信息，不是物理页本身
static u_long freemem; // 启动阶段下一个还没被分配的内核虚拟地址

struct Page_list page_free_list; /* Free list of physical pages空闲物理页链表 */
static spinlock_t page_free_lock;
static spinlock_t pmap_lock;

static int pgdir_walk_nolock(Pde *pgdir, u_long va, int create, Pte **ppte);
static struct Page *page_lookup_nolock(Pde *pgdir, u_long va, Pte **ppte);
static void page_decref_nolock(struct Page *pp);
static void page_remove_nolock(Pde *pgdir, u_int asid, u_long va);

/* Overview:
 *   Use '_memsize' from bootloader to initialize 'memsize' and
 *   calculate the corresponding 'npage' value.
 */
void mips_detect_memory(u_int _memsize)
{ // bootloader先探测了硬件内存，然后把结果传给内核，这个函数接过来，算一算有多少页
	/* Step 1: Initialize memsize. */
	memsize = _memsize;
	npage = memsize / PAGE_SIZE;
	/* Step 2: Calculate the corresponding 'npage' value. 以便后面分配空间*/
	/* Exercise 2.1: Your code here. */

	printk("Memory size: %lu KiB, number of pages: %lu\n", memsize / 1024, npage);
}

/* Lab 2 Key Code "alloc" */
/* Overview:
	Allocate `n` bytes physical memory with alignment `align`, if `clear` is set, clear the
	allocated memory.
	This allocator is used only while setting up virtual memory system.
	只会往前分配，不会释放，是页式内存管理机制之前使用的
   Post-Condition:
	If we're out of memory, should panic, else return this address of memory we have allocated.*/
void *alloc(u_int n, u_int align, int clear)
{
	extern char end[]; // 内核代码段，数据段等等结束后的第一个地址，end之前的空间已经被镜像给占了
	u_long alloced_mem;

	/* Initialize `freemem` if this is the first time. The first virtual address that the
	 * linker did *not* assign to any kernel code or global variables. */
	if (freemem == 0)
	{
		freemem = (u_long)end; // end
	} // 如果现在是第一次分配，那么把当前可分配位置设置成end

	/* Step 1: Round up `freemem` up to be aligned properly */
	freemem = ROUND(freemem, align); // 按n向上去等到边界，对齐

	/* Step 2: Save current value of `freemem` as allocated chunk. */
	alloced_mem = freemem; // 本次分配的起始地址

	/* Step 3: Increase `freemem` to record allocation. */
	freemem = freemem + n; // 从这里往后推进

	// Panic if we're out of memory.
	panic_on(PADDR(freemem) >= memsize); // 检查尾部是否越界

	/* Step 4: Clear allocated chunk if parameter `clear` is set. */
	if (clear)
	{
		memset((void *)alloced_mem, 0, n);
	} // 如果调用者要求清零，那就清零

	/* Step 5: return allocated chunk. */
	return (void *)alloced_mem; // 返回起始地址
}
/* End of Key Code "alloc" */

/* Overview:
	Set up two-level page table.
   Hint:
	You can get more details about `UPAGES` and `UENVS` in include/mmu.h. */
void mips_vm_init()
{
	/* Allocate proper size of physical memory for global array `pages`,
	 * for physical memory management. Then, map virtual address `UPAGES` to
	 * physical address `pages` allocated before. For consideration of alignment,
	 * you should round up the memory size before map. */
	pages = (struct Page *)alloc(npage * sizeof(struct Page), PAGE_SIZE, 1);
	printk("to memory %x for struct Pages.\n", freemem);
	printk("pmap.c:\t mips vm init success\n");
}

/* Overview:
 *   Initialize page structure and memory free list. The 'pages' array has one 'struct Page' entry
 * per physical page. Pages are reference counted, and free pages are kept on a linked list.
 *
 * Hint: Use 'LIST_INSERT_HEAD' to insert free pages to 'page_free_list'.
 */
void page_init(void)
{
	/* Step 1: Initialize page_free_list. */
	/* Hint: Use macro `LIST_INIT` defined in include/queue.h. */
	/* Exercise 2.3: Your code here. (1/4) */
	LIST_INIT(&page_free_list);
	/* Step 2: Align `freemem` up to multiple of PAGE_SIZE. */
	/* Exercise 2.3: Your code here. (2/4) */
	freemem = ROUND(freemem, PAGE_SIZE);
	/* Step 3: Mark all memory below `freemem` as used (set `pp_ref` to 1) */
	/* Exercise 2.3: Your code here. (3/4) */
	u_long used_page_num = PADDR(freemem) / PAGE_SIZE;
	for (int i = 0; i < used_page_num; i++)
	{
		pages[i].pp_ref = 1;
	}
	/* Step 4: Mark the other memory as free. */
	/* Exercise 2.3: Your code here. (4/4) */
	for (int i = used_page_num; i < npage; i++)
	{
		pages[i].pp_ref = 0;
		LIST_INSERT_HEAD(&page_free_list, &pages[i], pp_link);
	}
}

/* Overview:
 *   Allocate a physical page from free memory, and fill this page with zero.
 *
 * Post-Condition:
 *   If failed to allocate a new page (out of memory, there's no free page), return -E_NO_MEM.
 *   Otherwise, set the address of the allocated 'Page' to *pp, and return 0.
 *
 * Note:
 *   This does NOT increase the reference count 'pp_ref' of the page - the caller must do these if
 *   necessary (either explicitly or via page_insert).
 *
 * Hint: Use LIST_FIRST and LIST_REMOVE defined in include/queue.h.
 */
int page_alloc(struct Page **new)
{
	/* Step 1: Get a page from free memory. If fails, return the error code.*/
	struct Page *pp;
	/* Exercise 2.4: Your code here. (1/2) */
	spin_lock(&page_free_lock);
	if (LIST_EMPTY(&page_free_list))
	{
		spin_unlock(&page_free_lock);
		return -E_NO_MEM;
	}
	pp = LIST_FIRST(&page_free_list);
	LIST_REMOVE(pp, pp_link);
	spin_unlock(&page_free_lock);

	/* Step 2: Initialize this page with zero.
	 * Hint: use `memset`. */
	/* Exercise 2.4: Your code here. (2/2) */
	memset((void *)page2kva(pp), 0, PAGE_SIZE);
	*new = pp;
	return 0;
}

/* Overview:
 *   Release a page 'pp', mark it as free.
 *
 * Pre-Condition:
 *   'pp->pp_ref' is '0'.
 */
void page_free(struct Page *pp)
{
	assert(pp->pp_ref == 0);
	/* Just insert it into 'page_free_list'. */
	/* Exercise 2.5: Your code here. */
	spin_lock(&page_free_lock);
	LIST_INSERT_HEAD(&page_free_list, pp, pp_link);
	spin_unlock(&page_free_lock);
}

/* Overview:
 *   Given 'pgdir', a pointer to a page directory, 'pgdir_walk' returns a pointer to
 *   the page table entry for virtual address 'va'.
 *
 * Pre-Condition:
 *   'pgdir' is a two-level page table structure.
 *   'ppte' is a valid pointer, i.e., it should NOT be NULL.
 *
 * Post-Condition:
 *   If we're out of memory, return -E_NO_MEM.
 *   Otherwise, we get the page table entry, store
 *   the value of page table entry to *ppte, and return 0, indicating success.
 *
 * Hint:
 *   We use a two-level pointer to store page table entry and return a state code to indicate
 *   whether this function succeeds or not.
 */
// 是干什么的？根据虚拟地址va，找到它对应的二级页表pte
static int pgdir_walk_nolock(Pde *pgdir, u_long va, int create, Pte **ppte)
{
	Pde *pgdir_entryp; // 指向一级页表的某个页目录项
	struct Page *pp;   // 如果要新建页表，就用它指向新分配的那个物理页

	/* Step 1: Get the corresponding page directory entry. */
	/* Exercise 2.6: Your code here. (1/3) */
	pgdir_entryp = &pgdir[PDX(va)]; // 虚拟地址分两段用，第一段决定去哪一个页表，第一段决定在页表里找第几个页表项

	/* Step 2: If the corresponding page table is not existent (valid) then:
	 *   * If parameter `create` is set, create one. Set the permission bits 'PTE_C_CACHEABLE |
	 *     PTE_V' for this new page in the page directory. If failed to allocate a new page (out
	 *     of memory), return the error.
	 *   * Otherwise, assign NULL to '*ppte' and return 0.
	 */
	/* Exercise 2.6: Your code here. (2/3) */
	if ((*pgdir_entryp & PTE_V) == 0) // 判断页表是否存在
	{
		if (!create)
		{
			*ppte = NULL;
			return 0;
		} // 如果不允许创建，不查，不创建
		if (page_alloc(&pp) < 0)
		{
			return -E_NO_MEM;
		} // 如果允许创建，就分配一个页表页
		pp->pp_ref++;										   // 引用计数加一
		*pgdir_entryp = page2pa(pp) | PTE_C_CACHEABLE | PTE_V; // 把新的页表挂在页目录项，加上有效位，cacheable位
	}

	/* Step 3: Assign the kernel virtual address of the page table entry to '*ppte'. */
	/* Exercise 2.6: Your code here. (3/3) */
	*ppte = (Pte *)KADDR(PTE_ADDR(*pgdir_entryp)) + PTX(va);
	// 二级页表的物理地址，转化为虚拟地址，再加上第几个
	return 0;
}

/* Overview:
 *   Map the physical page 'pp' at virtual address 'va'. The permission (the low 12 bits) of the
 *   page table entry should be set to 'perm | PTE_C_CACHEABLE | PTE_V'.
 *
 * Post-Condition:
 *   Return 0 on success
 *   Return -E_NO_MEM, if page table couldn't be allocated
 *
 * Hint:
 *   If there is already a page mapped at `va`, call page_remove() to release this mapping.
 *   The `pp_ref` should be incremented if the insertion succeeds.
 */
// page_insert = 往页表里插入一个映射
int page_insert(Pde *pgdir, u_int asid, struct Page *pp, u_long va, u_int perm)
{
	// asid是地址空间ID，用于TLB,pp是要映射的物理页，va是虚拟地址，perm是权限位
	Pte *pte;
	int r = 0;

	spin_lock(&pmap_lock);
	/* Step 1: Get corresponding page table entry. */
	pgdir_walk_nolock(pgdir, va, 0, &pte);

	if (pte && (*pte & PTE_V)) // 如果这个页表项已经有效
	{
		if (pa2page(PTE_ADDR(*pte)) != pp) // 如果原来映射的不是pp
		{
			page_remove_nolock(pgdir, asid, va); // 删掉
		}
		else
		{
			tlb_invalidate(asid, va); // 如果原来映射的就是pp，就更新权限
			*pte = page2pa(pp) | perm | PTE_C_CACHEABLE | PTE_V;
			spin_unlock(&pmap_lock);
			return 0;
		}
	}

	/* Step 2: Flush TLB with 'tlb_invalidate'. */
	/* Exercise 2.7: Your code here. (1/3) */
	tlb_invalidate(asid, va); // 把va对应的TLB缓存项作废
	/* Step 3: Re-get or create the page table entry. */
	/* If failed to create, return the error. */
	/* Exercise 2.7: Your code here. (2/3) */
	r = pgdir_walk_nolock(pgdir, va, 1, &pte);
	if (r < 0)
	{
		spin_unlock(&pmap_lock);
		return r;
	}
	/* Step 4: Insert the page to the page table entry with 'perm | PTE_C_CACHEABLE | PTE_V'
	 * and increase its 'pp_ref'. */
	/* Exercise 2.7: Your code here. (3/3) */
	*pte = page2pa(pp) | perm | PTE_C_CACHEABLE | PTE_V;
	pp->pp_ref++;
	spin_unlock(&pmap_lock);
	return 0;
}

/* Lab 2 Key Code "page_lookup" */
/*Overview:
	Look up the Page that virtual address `va` map to.
  Post-Condition:
	Return a pointer to corresponding Page, and store it's page table entry to *ppte.
	If `va` doesn't mapped to any Page, return NULL.*/
static struct Page *page_lookup_nolock(Pde *pgdir, u_long va, Pte **ppte)
{
	struct Page *pp;
	Pte *pte;

	/* Step 1: Get the page table entry. */
	pgdir_walk_nolock(pgdir, va, 0, &pte); // 去看看有没有等登记信息

	/* Hint: Check if the page table entry doesn't exist or is not valid. */
	if (pte == NULL || (*pte & PTE_V) == 0) // 页表不存在或者有登记，但是无效映射
	{
		return NULL;
	}

	/* Step 2: Get the corresponding Page struct. */
	/* Hint: Use function `pa2page`, defined in include/pmap.h . */
	pp = pa2page(*pte); // 查到了，返回对应的物理页
	if (ppte)
	{
		*ppte = pte;
	} // 返回页表项地址

	return pp;
}

struct Page *page_lookup(Pde *pgdir, u_long va, Pte **ppte) // 给你一个虚拟地址，查到现在映射到哪一块物理内存
{
	struct Page *pp;

	spin_lock(&pmap_lock);
	pp = page_lookup_nolock(pgdir, va, ppte);
	spin_unlock(&pmap_lock);
	return pp;
}
/* End of Key Code "page_lookup" */

/* Overview:
 *   Decrease the 'pp_ref' value of Page 'pp'.
 *   When there's no references (mapped virtual address) to this page, release it.
 */
static void page_decref_nolock(struct Page *pp)
{
	assert(pp->pp_ref > 0);

	/* If 'pp_ref' reaches to 0, free this page. */
	if (--pp->pp_ref == 0)
	{
		page_free(pp);
	}
}

void page_decref(struct Page *pp) // 把这个物理页的引用次数减一，如果减去完后变成了0，说明没人用了，释放
{
	spin_lock(&pmap_lock);
	page_decref_nolock(pp);
	spin_unlock(&pmap_lock);
}

/* Lab 2 Key Code "page_remove" */
// Overview:
//   Unmap the physical page at virtual address 'va'.
static void page_remove_nolock(Pde *pgdir, u_int asid, u_long va)
{
	Pte *pte;

	/* Step 1: Get the page table entry, and check if the page table entry is valid. */
	struct Page *pp = page_lookup_nolock(pgdir, va, &pte);
	if (pp == NULL)
	{
		return;
	}

	/* Step 2: Decrease reference count on 'pp'. */
	page_decref_nolock(pp);

	/* Step 3: Flush TLB. */
	*pte = 0;
	tlb_invalidate(asid, va);
	return;
}

void page_remove(Pde *pgdir, u_int asid, u_long va) // 把va这个虚拟地址的映射删掉
{
	spin_lock(&pmap_lock);
	page_remove_nolock(pgdir, asid, va);
	spin_unlock(&pmap_lock);
}
/* End of Key Code "page_remove" */

void physical_memory_manage_check(void)
{
	struct Page *pp, *pp0, *pp1, *pp2;
	struct Page_list fl;
	int *temp;

	// should be able to allocate three pages
	pp0 = pp1 = pp2 = 0;
	assert(page_alloc(&pp0) == 0);
	assert(page_alloc(&pp1) == 0);
	assert(page_alloc(&pp2) == 0);

	assert(pp0);
	assert(pp1 && pp1 != pp0);
	assert(pp2 && pp2 != pp1 && pp2 != pp0);

	// temporarily steal the rest of the free pages
	fl = page_free_list;
	// now this page_free list must be empty!!!!
	LIST_INIT(&page_free_list);
	// should be no free memory
	assert(page_alloc(&pp) == -E_NO_MEM);

	temp = (int *)page2kva(pp0);
	// write 1000 to pp0
	*temp = 1000;
	// free pp0
	page_free(pp0);
	printk("The number in address temp is %d\n", *temp);

	// alloc again
	assert(page_alloc(&pp0) == 0);
	assert(pp0);

	// pp0 should not change
	assert(temp == (int *)page2kva(pp0));
	// pp0 should be zero
	assert(*temp == 0);

	page_free_list = fl;
	page_free(pp0);
	page_free(pp1);
	page_free(pp2);
	struct Page_list test_free;
	struct Page *test_pages;
	test_pages = (struct Page *)alloc(10 * sizeof(struct Page), PAGE_SIZE, 1);
	LIST_INIT(&test_free);
	// LIST_FIRST(&test_free) = &test_pages[0];
	int i, j = 0;
	struct Page *p, *q;
	for (i = 9; i >= 0; i--)
	{
		test_pages[i].pp_ref = i;
		// test_pages[i].pp_link=NULL;
		// printk("0x%x  0x%x\n",&test_pages[i], test_pages[i].pp_link.le_next);
		LIST_INSERT_HEAD(&test_free, &test_pages[i], pp_link);
		// printk("0x%x  0x%x\n",&test_pages[i], test_pages[i].pp_link.le_next);
	}
	p = LIST_FIRST(&test_free);
	int answer1[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
	assert(p != NULL);
	while (p != NULL)
	{
		// printk("%d %d\n",p->pp_ref,answer1[j]);
		assert(p->pp_ref == answer1[j++]);
		// printk("ptr: 0x%x v: %d\n",(p->pp_link).le_next,((p->pp_link).le_next)->pp_ref);
		p = LIST_NEXT(p, pp_link);
	}
	// insert_after test
	int answer2[] = {0, 1, 2, 3, 4, 20, 5, 6, 7, 8, 9};
	q = (struct Page *)alloc(sizeof(struct Page), PAGE_SIZE, 1);
	q->pp_ref = 20;

	// printk("---%d\n",test_pages[4].pp_ref);
	LIST_INSERT_AFTER(&test_pages[4], q, pp_link);
	// printk("---%d\n",LIST_NEXT(&test_pages[4],pp_link)->pp_ref);
	p = LIST_FIRST(&test_free);
	j = 0;
	// printk("into test\n");
	while (p != NULL)
	{
		//      printk("%d %d\n",p->pp_ref,answer2[j]);
		assert(p->pp_ref == answer2[j++]);
		p = LIST_NEXT(p, pp_link);
	}

	printk("physical_memory_manage_check() succeeded\n");
}

void page_check(void)
{
	struct Page *pp, *pp0, *pp1, *pp2;
	struct Page_list fl;

	// should be able to allocate a page for directory
	assert(page_alloc(&pp) == 0);
	Pde *boot_pgdir = (Pde *)page2kva(pp);

	// should be able to allocate three pages
	pp0 = pp1 = pp2 = 0;
	assert(page_alloc(&pp0) == 0);
	assert(page_alloc(&pp1) == 0);
	assert(page_alloc(&pp2) == 0);

	assert(pp0);
	assert(pp1 && pp1 != pp0);
	assert(pp2 && pp2 != pp1 && pp2 != pp0);

	// temporarily steal the rest of the free pages
	fl = page_free_list;
	// now this page_free list must be empty!!!!
	LIST_INIT(&page_free_list);

	// should be no free memory
	assert(page_alloc(&pp) == -E_NO_MEM);

	// there is no free memory, so we can't allocate a page table
	assert(page_insert(boot_pgdir, 0, pp1, 0x0, 0) < 0);

	// free pp0 and try again: pp0 should be used for page table
	page_free(pp0);
	assert(page_insert(boot_pgdir, 0, pp1, 0x0, 0) == 0);
	assert(PTE_FLAGS(boot_pgdir[0]) == (PTE_C_CACHEABLE | PTE_V));
	assert(PTE_ADDR(boot_pgdir[0]) == page2pa(pp0));
	assert(PTE_FLAGS(*(Pte *)page2kva(pp0)) == (PTE_C_CACHEABLE | PTE_V));

	printk("va2pa(boot_pgdir, 0x0) is %x\n", va2pa(boot_pgdir, 0x0));
	printk("page2pa(pp1) is %x\n", page2pa(pp1));
	//  printk("pp1->pp_ref is %d\n",pp1->pp_ref);
	assert(va2pa(boot_pgdir, 0x0) == page2pa(pp1));
	assert(pp1->pp_ref == 1);

	// should be able to map pp2 at PAGE_SIZE because pp0 is already allocated for page table
	assert(page_insert(boot_pgdir, 0, pp2, PAGE_SIZE, 0) == 0);
	assert(va2pa(boot_pgdir, PAGE_SIZE) == page2pa(pp2));
	assert(pp2->pp_ref == 1);

	// should be no free memory
	assert(page_alloc(&pp) == -E_NO_MEM);

	printk("start page_insert\n");
	// should be able to map pp2 at PAGE_SIZE because it's already there
	assert(page_insert(boot_pgdir, 0, pp2, PAGE_SIZE, 0) == 0);
	assert(va2pa(boot_pgdir, PAGE_SIZE) == page2pa(pp2));
	assert(pp2->pp_ref == 1);

	// pp2 should NOT be on the free list
	// could happen in ref counts are handled sloppily in page_insert
	assert(page_alloc(&pp) == -E_NO_MEM);

	// should not be able to map at PDMAP because need free page for page table
	assert(page_insert(boot_pgdir, 0, pp0, PDMAP, 0) < 0);

	// insert pp1 at PAGE_SIZE (replacing pp2)
	assert(page_insert(boot_pgdir, 0, pp1, PAGE_SIZE, 0) == 0);

	// should have pp1 at both 0 and PAGE_SIZE, pp2 nowhere, ...
	assert(va2pa(boot_pgdir, 0x0) == page2pa(pp1));
	assert(va2pa(boot_pgdir, PAGE_SIZE) == page2pa(pp1));
	// ... and ref counts should reflect this
	assert(pp1->pp_ref == 2);
	printk("pp2->pp_ref %d\n", pp2->pp_ref);
	assert(pp2->pp_ref == 0);
	printk("end page_insert\n");

	// pp2 should be returned by page_alloc
	assert(page_alloc(&pp) == 0 && pp == pp2);

	// unmapping pp1 at 0 should keep pp1 at PAGE_SIZE
	page_remove(boot_pgdir, 0, 0x0);
	assert(va2pa(boot_pgdir, 0x0) == ~0);
	assert(va2pa(boot_pgdir, PAGE_SIZE) == page2pa(pp1));
	assert(pp1->pp_ref == 1);
	assert(pp2->pp_ref == 0);

	// unmapping pp1 at PAGE_SIZE should free it
	page_remove(boot_pgdir, 0, PAGE_SIZE);
	assert(va2pa(boot_pgdir, 0x0) == ~0);
	assert(va2pa(boot_pgdir, PAGE_SIZE) == ~0);
	assert(pp1->pp_ref == 0);
	assert(pp2->pp_ref == 0);

	// so it should be returned by page_alloc
	assert(page_alloc(&pp) == 0 && pp == pp1);

	// should be no free memory
	assert(page_alloc(&pp) == -E_NO_MEM);

	// forcibly take pp0 back
	assert(PTE_ADDR(boot_pgdir[0]) == page2pa(pp0));
	boot_pgdir[0] = 0;
	assert(pp0->pp_ref == 1);
	pp0->pp_ref = 0;

	// give free list back
	page_free_list = fl;

	// free the pages we took
	page_free(pp0);
	page_free(pp1);
	page_free(pp2);
	page_free(pa2page(PADDR(boot_pgdir)));

	printk("page_check() succeeded!\n");
}
