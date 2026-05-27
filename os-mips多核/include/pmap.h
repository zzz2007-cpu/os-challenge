#ifndef _PMAP_H_
#define _PMAP_H_

#include <mmu.h>
#include <printk.h>
#include <queue.h>
#include <types.h>

extern Pde *cur_pgdir;

LIST_HEAD(Page_list, Page);
/*
struct Page_list {
	struct Page *lh_first;
}
*/
typedef LIST_ENTRY(Page) Page_LIST_entry_t;
/*
struct {
	struct Page *le_next;
	struct Page **le_prev;
}
*/

struct Page
{
	Page_LIST_entry_t pp_link; /* free list link */
	/*链表节点字段，把这个页放到空闲链表里*/

	// Ref is the count of pointers (usually in page table entries)
	// to this page.  This only holds for pages allocated using
	// page_alloc.  Pages allocated at boot time using pmap.c's "alloc"
	// do not have valid reference count fields.

	u_short pp_ref; // 多少个页表项指向这个物理页
};

extern struct Page *pages;				// Page数组的首地址
extern struct Page_list page_free_list; // 空闲链表头，没使用的物理页都串在这里

static inline u_long page2ppn(struct Page *pp)
{
	return pp - pages;
} // Page结构体指针转化为页号

static inline u_long page2pa(struct Page *pp)
{
	return page2ppn(pp) << PGSHIFT;
} // 把页描述结构体指针转化为物理地址，物理地址等于页号乘以页的大小

static inline struct Page *pa2page(u_long pa)
{
	if (PPN(pa) >= npage)
	{
		panic("pa2page called with invalid pa: %x", pa);
	}
	return &pages[PPN(pa)];
} // 把物理地址转回到Page*，PPN是页的编号

static inline u_long page2kva(struct Page *pp)
{
	return KADDR(page2pa(pp));
} // 物理页对应到内核虚拟地址

static inline u_long va2pa(Pde *pgdir, u_long va)
{
	Pte *p;

	pgdir = &pgdir[PDX(va)];
	if (!(*pgdir & PTE_V))
	{
		return ~0;
	}
	p = (Pte *)KADDR(PTE_ADDR(*pgdir));
	if (!(p[PTX(va)] & PTE_V))
	{
		return ~0;
	}
	return PTE_ADDR(p[PTX(va)]);
} // 给一个页目录和虚拟地址，查它映射到哪一个物理地址

void mips_detect_memory(u_int _memsize);
void mips_vm_init(void);
void mips_init(u_int argc, char **argv, char **penv, u_int ram_low_size);
void page_init(void);
void *alloc(u_int n, u_int align, int clear);

int page_alloc(struct Page **pp);
void page_free(struct Page *pp);
void page_decref(struct Page *pp);
int page_insert(Pde *pgdir, u_int asid, struct Page *pp, u_long va, u_int perm);
struct Page *page_lookup(Pde *pgdir, u_long va, Pte **ppte);
void page_remove(Pde *pgdir, u_int asid, u_long va);

extern struct Page *pages;

void physical_memory_manage_check(void);
void page_check(void);

#endif /* _PMAP_H_ */
