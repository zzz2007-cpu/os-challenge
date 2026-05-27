# Lab2 宏速查表（pmap / mmu / queue）

这份表按“上机时最常用”的角度整理，优先覆盖你现在这批代码里真正会用到的宏。目标不是背定义，而是让你在写 `page_init / page_alloc / pgdir_walk / page_insert / page_lookup / page_remove` 时，看到宏就知道：

* 它处理的对象是什么
* 参数应该传什么
* 返回什么
* 常见用法是什么
* 最容易写错的点是什么

---

## 1. 先建立总图

Lab2 里你会反复在这几种东西之间转换：

```c
Page*  <->  PPN  <->  PA  <->  KVA
                    ^
                    |
                 PTE/PDE
```

以及反复对一个虚拟地址做拆分：

```c
VA = [ PDX | PTX | OFFSET ]
```

所以宏大体分成 5 类：

1. **地址拆分宏**：`PDX` `PTX` `PPN`
2. **地址转换宏**：`PADDR` `KADDR`
3. **页表项处理宏**：`PTE_ADDR` `PTE_FLAGS`
4. **页大小/对齐宏**：`PAGE_SIZE` `PGSHIFT` `ROUND`
5. **链表宏**：`LIST_*`

---

# 2. 最常用宏总表

| 宏名                | 作用                   | 常见参数     | 返回值/效果   | 最常见场景                |
| ----------------- | -------------------- | -------- | -------- | -------------------- |
| `PAGE_SIZE`       | 一页大小                 | 无        | 页字节数     | 分配/清零/按页计算           |
| `PGSHIFT`         | 页大小对应的位移             | 无        | 页偏移位数    | `ppn << PGSHIFT`     |
| `ROUND(x, n)`     | 向上按 `n` 对齐           | 地址/大小，边界 | 对齐后的值    | `freemem` 对齐         |
| `PPN(pa)`         | 从物理地址取物理页号           | 物理地址     | 页号       | `pa2page`            |
| `PDX(va)`         | 从虚拟地址取页目录索引          | 虚拟地址     | 一级索引     | `pgdir[PDX(va)]`     |
| `PTX(va)`         | 从虚拟地址取页表索引           | 虚拟地址     | 二级索引     | `pte_base[PTX(va)]`  |
| `PADDR(kva)`      | 内核虚拟地址转物理地址          | KVA      | 物理地址     | `PADDR(freemem)`     |
| `KADDR(pa)`       | 物理地址转内核虚拟地址          | 物理地址     | KVA      | 访问页表页/物理页            |
| `PTE_ADDR(x)`     | 取出 PDE/PTE 中保存的物理页基址 | PDE/PTE  | 物理页起始地址  | 由 PDE 找页表、由 PTE 找物理页 |
| `PTE_FLAGS(x)`    | 取出 PDE/PTE 的标志位      | PDE/PTE  | 低位权限/状态位 | 断言、检查标志              |
| `PTE_V`           | 有效位                  | 无        | 位掩码      | 判断映射/页表是否存在          |
| `PTE_C_CACHEABLE` | cacheable 属性位        | 无        | 位掩码      | 建 PDE/PTE            |
| `PDMAP`           | 一个页目录项覆盖的虚拟地址范围      | 无        | 通常 4MB   | 以 PDE 为单位理解地址空间      |

---

# 3. 地址与页号相关宏

## 3.1 `PAGE_SIZE`

### 含义

一页的大小，Lab2 一般是 4KB。

### 常见写法

```c
memset((void *)page2kva(pp), 0, PAGE_SIZE);
```

### 你什么时候用

* 清空一页
* 用地址/大小除以页大小得到页数
* 计算某页覆盖范围

### 常见错误

* 把 `PAGE_SIZE` 当成页数
* 和 `PGSHIFT` 混用

---

## 3.2 `PGSHIFT`

### 含义

页内偏移占多少位。若一页 4KB，则：

```c
PAGE_SIZE = 2^12
PGSHIFT   = 12
```

### 常见写法

```c
pa = ppn << PGSHIFT;
ppn = pa >> PGSHIFT;
```

### 你什么时候用

* 页号和物理地址互转
* 拼接/拆解地址时

### 常见错误

* `PAGE_SIZE` 和 `PGSHIFT` 混为一谈
* 该移位时写成乘除，该乘除时又忘了本质是页粒度

---

## 3.3 `PPN(pa)`

### 含义

从物理地址中取“物理页号”。

### 输入

* `pa`：物理地址

### 输出

* `pa` 属于第几个物理页

### 常见写法

```c
return &pages[PPN(pa)];
```

### 典型理解

```c
PPN(pa) = pa / PAGE_SIZE
```

通常实现上等价于右移 `PGSHIFT` 位。

### 常见错误

* 对虚拟地址用 `PPN`
* 忘了它处理的是**物理地址**

---

## 3.4 `PDX(va)`

### 含义

从虚拟地址取 **一级页表索引 / 页目录索引**。

### 输入

* `va`：虚拟地址

### 输出

* 这个虚拟地址应该走哪个页目录项

### 常见写法

```c
pgdir_entryp = &pgdir[PDX(va)];
```

### 你什么时候用

* `pgdir_walk`
* 手推二级页表地址转换

### 常见错误

* 误以为它直接得到物理页号
* 和 `PTX(va)` 写反

---

## 3.5 `PTX(va)`

### 含义

从虚拟地址取 **二级页表索引**。

### 输入

* `va`：虚拟地址

### 输出

* 在对应二级页表里的第几个表项

### 常见写法

```c
*ppte = (Pte *)KADDR(PTE_ADDR(*pgdir_entryp)) + PTX(va);
```

### 常见错误

* 和 `PDX` 混淆
* 误以为这里加的是字节偏移；其实这里是 `Pte*` 指针加数组下标

---

# 4. 地址转换宏

## 4.1 `PADDR(kva)`

### 含义

把 **内核虚拟地址** 转成 **物理地址**。

### 输入

* `kva`：通常位于 `kseg0` 的内核虚拟地址

### 输出

* 对应物理地址

### 常见写法

```c
u_long used_page_num = PADDR(freemem) / PAGE_SIZE;
panic_on(PADDR(freemem) >= memsize);
```

### 为什么需要它

`freemem`、`alloc()` 返回值这些通常是 **内核虚拟地址**，但你在算“已经用了多少个物理页”时，必须先转成物理地址。

### 常见错误

* 对用户态虚拟地址乱用 `PADDR`
* 忘了它只适合固定映射区域的 KVA
* 直接 `freemem / PAGE_SIZE`，这会把虚拟地址当物理地址，错得很离谱

---

## 4.2 `KADDR(pa)`

### 含义

把 **物理地址** 转成 **内核虚拟地址**。

### 输入

* `pa`：物理地址

### 输出

* 能在内核里直接访问的虚拟地址

### 常见写法

```c
p = (Pte *)KADDR(PTE_ADDR(*pgdir));
memset((void *)page2kva(pp), 0, PAGE_SIZE);
```

### 为什么需要它

页目录项 / 页表项里存的是物理地址，但内核要解引用访问它们时，必须先转成 KVA。

### 常见错误

* 把 `PTE_ADDR(*pgdir)` 直接强转成指针去用，不先 `KADDR`
* 忘了物理地址不能直接当 C 指针解引用

---

# 5. 页表项处理宏

## 5.1 `PTE_V`

### 含义

页目录项 / 页表项的 **有效位**。

### 常见写法

```c
if (!(*pgdir & PTE_V)) return ~0;
if ((*pgdir_entryp & PTE_V) == 0) { ... }
if (pte == NULL || (*pte & PTE_V) == 0) return NULL;
```

### 你什么时候用

* 判断某张二级页表是否存在
* 判断某个页表项是否建立了映射

### 常见错误

* 把“页表不存在”和“页不存在”混成一回事
* 只检查 `pte != NULL`，不检查 `PTE_V`

---

## 5.2 `PTE_C_CACHEABLE`

### 含义

页目录项/页表项的缓存属性位，表示该页可缓存。

### 常见写法

```c
*pgdir_entryp = page2pa(pp) | PTE_C_CACHEABLE | PTE_V;
*pte = page2pa(pp) | perm | PTE_C_CACHEABLE | PTE_V;
```

### 你什么时候用

* 新建 PDE
* 新建 PTE

### 常见错误

* 建映射时只写 `perm | PTE_V`，忘了 `PTE_C_CACHEABLE`

---

## 5.3 `PTE_ADDR(x)`

### 含义

从 PDE/PTE 中取出“高位地址部分”，也就是对齐后的物理页基址。

### 输入

* 一个 PDE 或 PTE

### 输出

* 去掉低位标志位后得到的物理地址

### 常见写法

```c
p = (Pte *)KADDR(PTE_ADDR(*pgdir));
return PTE_ADDR(p[PTX(va)]);
assert(PTE_ADDR(boot_pgdir[0]) == page2pa(pp0));
```

### 为什么重要

PDE/PTE 里是“物理地址 + 标志位”混在一起存的。你要取地址，必须先用 `PTE_ADDR` 去掉低位标志。

### 常见错误

* 直接把 `*pte` 当物理地址用
* 忘记 PDE/PTE 低位不是纯地址，而是权限/状态位

---

## 5.4 `PTE_FLAGS(x)`

### 含义

取 PDE/PTE 里的低位标志位。

### 常见写法

```c
assert(PTE_FLAGS(boot_pgdir[0]) == (PTE_C_CACHEABLE | PTE_V));
assert(PTE_FLAGS(*(Pte *)page2kva(pp0)) == (PTE_C_CACHEABLE | PTE_V));
```

### 你什么时候用

* 断言页表项权限/状态是否正确
* 调试 PDE/PTE 是否按预期写入

### 常见错误

* 拿它去比较地址
* 不清楚地址部分和标志部分是拆开的

---

## 5.5 `PDMAP`

### 含义

一个 PDE 覆盖的虚拟地址空间大小。

### 在二级页表 4KB 页大小、4B 表项下

* 一个页表页有 1024 个 PTE
* 每个 PTE 映射 4KB
* 所以一个 PDE 管 1024 × 4KB = 4MB

### 常见用途

```c
assert(page_insert(boot_pgdir, 0, pp0, PDMAP, 0) < 0);
```

### 直观理解

* `0x0` 和 `PAGE_SIZE` 还在同一个 PDE 管辖范围
* `PDMAP` 正好跳到下一个 PDE 对应的 4MB 区域开头

### 常见错误

* 以为它是页大小
* 以为它是页目录项个数

---

# 6. 对齐相关宏

## 6.1 `ROUND(x, n)`

### 含义

把 `x` 向上取整到 `n` 的整数倍。

### 输入

* `x`：地址或大小
* `n`：对齐边界，通常是 2 的幂，比如 `PAGE_SIZE`

### 输出

* 对齐后的值

### 常见写法

```c
freemem = ROUND(freemem, align);
freemem = ROUND(freemem, PAGE_SIZE);
```

### 为什么重要

页式管理要求按整页处理。如果 `freemem` 不按页对齐，后面 `PADDR(freemem)/PAGE_SIZE` 会错。

### 常见错误

* 忘记对齐 `freemem`
* 用错成“向下取整”

---

# 7. queue.h 里的 LIST 宏（你上机最常用的）

这部分最容易乱，因为它是“用宏模拟链表操作”。你现在 Lab2 里真正高频用的是下面这些。

---

## 7.1 `LIST_HEAD(name, type)`

### 含义

定义链表头结构体类型。

### 你的代码里

```c
LIST_HEAD(Page_list, Page);
```

展开后等价于：

```c
struct Page_list {
    struct Page *lh_first;
};
```

### 常见用法

```c
struct Page_list page_free_list;
```

### 作用

定义“链表头长什么样”。

---

## 7.2 `LIST_ENTRY(type)`

### 含义

定义一个节点在链表里需要携带的链接字段。

### 你的代码里

```c
typedef LIST_ENTRY(Page) Page_LIST_entry_t;
```

再用于：

```c
struct Page {
    Page_LIST_entry_t pp_link;
    u_short pp_ref;
};
```

### 展开后大意

```c
struct {
    struct Page *le_next;
    struct Page **le_prev;
}
```

### 作用

让 `struct Page` 具备被挂进链表的能力。

### 关键理解

`le_prev` 不是“前驱节点指针”，而是“前一个 next 指针的地址”。这正是 O(1) 删除的关键。

---

## 7.3 `LIST_INIT(head)`

### 含义

初始化链表为空。

### 输入

* `head`：链表头指针

### 常见写法

```c
LIST_INIT(&page_free_list);
```

### 效果

等价于：

```c
page_free_list.lh_first = NULL;
```

### 场景

* `page_init`
* 临时建立测试链表

---

## 7.4 `LIST_EMPTY(head)`

### 含义

判断链表是否为空。

### 返回

* 真：空
* 假：非空

### 常见写法

```c
if (LIST_EMPTY(&page_free_list)) {
    return -E_NO_MEM;
}
```

### 场景

* `page_alloc` 取空闲页前先判断

---

## 7.5 `LIST_FIRST(head)`

### 含义

取链表第一个节点。

### 返回

* 第一个元素指针
* 若空则为 `NULL`

### 常见写法

```c
pp = LIST_FIRST(&page_free_list);
```

### 场景

* 从 free_list 头部拿空闲页

---

## 7.6 `LIST_NEXT(elm, field)`

### 含义

取当前节点的后继节点。

### 输入

* `elm`：当前节点
* `field`：结构体里用于挂链表的字段名，比如 `pp_link`

### 常见写法

```c
p = LIST_NEXT(p, pp_link);
```

### 场景

* 手动遍历链表

---

## 7.7 `LIST_INSERT_HEAD(head, elm, field)`

### 含义

把元素插到链表头。

### 输入

* `head`：链表头
* `elm`：要插入的节点
* `field`：链接字段名

### 常见写法

```c
LIST_INSERT_HEAD(&page_free_list, &pages[i], pp_link);
LIST_INSERT_HEAD(&page_free_list, pp, pp_link);
```

### 场景

* `page_init`：把空闲页全部挂进 free_list
* `page_free`：释放物理页时挂回空闲链表

### 常见错误

* `head` 传成对象而不是地址
* `field` 写成类型名而不是字段名

---

## 7.8 `LIST_REMOVE(elm, field)`

### 含义

把一个节点从链表中删除。

### 输入

* `elm`：要删除的节点
* `field`：链接字段名

### 常见写法

```c
LIST_REMOVE(pp, pp_link);
```

### 场景

* `page_alloc`：从 free_list 摘掉一个空闲页

### 关键理解

它能 O(1) 删除，不需要遍历，就是因为 `le_prev` 存的是“指向前一个 next 的指针地址”。

---

## 7.9 `LIST_INSERT_AFTER(listelm, elm, field)`

### 含义

把 `elm` 插到 `listelm` 后面。

### 场景

主要出现在测试代码里，不是 Lab2 主流程高频宏。

### 常见写法

```c
LIST_INSERT_AFTER(&test_pages[4], q, pp_link);
```

---

## 7.10 `LIST_FOREACH(var, head, field)`

### 含义

正向遍历链表。

### 写法

```c
LIST_FOREACH(p, &page_free_list, pp_link) {
    ...
}
```

### 说明

你当前代码里更多是手写 `while + LIST_NEXT`，但这个宏也很实用。

---

# 8. 这些宏在各函数里的典型组合

## 8.1 `page_init`

会用到：

* `LIST_INIT`
* `ROUND`
* `PADDR`
* `PAGE_SIZE`
* `LIST_INSERT_HEAD`

典型思路：

```c
LIST_INIT(&page_free_list);
freemem = ROUND(freemem, PAGE_SIZE);
used_page_num = PADDR(freemem) / PAGE_SIZE;
...
LIST_INSERT_HEAD(&page_free_list, &pages[i], pp_link);
```

---

## 8.2 `page_alloc`

会用到：

* `LIST_EMPTY`
* `LIST_FIRST`
* `LIST_REMOVE`
* `page2kva`
* `PAGE_SIZE`

典型思路：

```c
if (LIST_EMPTY(&page_free_list)) return -E_NO_MEM;
pp = LIST_FIRST(&page_free_list);
LIST_REMOVE(pp, pp_link);
memset((void *)page2kva(pp), 0, PAGE_SIZE);
```

---

## 8.3 `pgdir_walk`

会用到：

* `PDX`
* `PTX`
* `PTE_V`
* `PTE_ADDR`
* `KADDR`
* `PTE_C_CACHEABLE`

典型思路：

```c
pgdir_entryp = &pgdir[PDX(va)];
if ((*pgdir_entryp & PTE_V) == 0) {
    ...
    *pgdir_entryp = page2pa(pp) | PTE_C_CACHEABLE | PTE_V;
}
*ppte = (Pte *)KADDR(PTE_ADDR(*pgdir_entryp)) + PTX(va);
```

---

## 8.4 `page_insert`

会用到：

* `PTE_V`
* `PTE_ADDR`
* `PTE_C_CACHEABLE`

典型思路：

```c
if (pte && (*pte & PTE_V)) { ... }
*pte = page2pa(pp) | perm | PTE_C_CACHEABLE | PTE_V;
```

---

## 8.5 `page_lookup`

会用到：

* `PTE_V`

典型思路：

```c
pgdir_walk(pgdir, va, 0, &pte);
if (pte == NULL || (*pte & PTE_V) == 0) return NULL;
```

---

## 8.6 `va2pa`

会用到：

* `PDX`
* `PTX`
* `PTE_V`
* `PTE_ADDR`
* `KADDR`

它本质是在手动走一遍页表：

```c
pgdir = &pgdir[PDX(va)];
if (!(*pgdir & PTE_V)) return ~0;
p = (Pte *)KADDR(PTE_ADDR(*pgdir));
if (!(p[PTX(va)] & PTE_V)) return ~0;
return PTE_ADDR(p[PTX(va)]);
```

---

# 9. 最容易混的几组宏

## 9.1 `PADDR` vs `KADDR`

| 宏          | 方向        | 输入     | 输出     |
| ---------- | --------- | ------ | ------ |
| `PADDR(x)` | KVA -> PA | 内核虚拟地址 | 物理地址   |
| `KADDR(x)` | PA -> KVA | 物理地址   | 内核虚拟地址 |

口诀：

* `PADDR`：去掉内核映射外衣
* `KADDR`：给物理地址套上内核可访问外衣

---

## 9.2 `PDX` vs `PTX`

| 宏         | 作用              |
| --------- | --------------- |
| `PDX(va)` | 取一级索引，决定找哪个 PDE |
| `PTX(va)` | 取二级索引，决定找哪个 PTE |

口诀：

* `PDX`：Directory index
* `PTX`：Page table index

---

## 9.3 `PTE_ADDR` vs `PTE_FLAGS`

| 宏              | 取什么    |
| -------------- | ------ |
| `PTE_ADDR(x)`  | 高位地址部分 |
| `PTE_FLAGS(x)` | 低位标志部分 |

口诀：

* `ADDR` 看地址
* `FLAGS` 看权限

---

## 9.4 `PAGE_SIZE` vs `PGSHIFT`

| 宏           | 含义         |
| ----------- | ---------- |
| `PAGE_SIZE` | 一页多少字节     |
| `PGSHIFT`   | 页大小对应多少位偏移 |

口诀：

* 大小看 `PAGE_SIZE`
* 位移看 `PGSHIFT`

---

# 10. 上机时最实用的速记版

## 10.1 页表地址拆分

```c
PDX(va)   // 先找哪个页目录项
PTX(va)   // 再找页表里的哪个表项
```

## 10.2 PDE/PTE 取地址/标志

```c
PTE_ADDR(x)   // 去掉低位权限，留下物理地址
PTE_FLAGS(x)  // 只看低位权限
PTE_V         // 有效位
```

## 10.3 KVA / PA 互转

```c
PADDR(kva)    // 内核虚拟地址 -> 物理地址
KADDR(pa)     // 物理地址 -> 内核虚拟地址
```

## 10.4 链表最常用

```c
LIST_INIT(&head)
LIST_EMPTY(&head)
LIST_FIRST(&head)
LIST_INSERT_HEAD(&head, elm, field)
LIST_REMOVE(elm, field)
LIST_NEXT(elm, field)
```

---

# 11. 你现在阶段最该背熟的宏清单

必须看到就会用的：

```c
PAGE_SIZE
PGSHIFT
ROUND
PADDR
KADDR
PPN
PDX
PTX
PTE_V
PTE_ADDR
PTE_FLAGS
PTE_C_CACHEABLE
LIST_INIT
LIST_EMPTY
LIST_FIRST
LIST_INSERT_HEAD
LIST_REMOVE
LIST_NEXT
```

这批熟了，Lab2 主体就不会再因为宏而卡住。

---

# 12. 最后给你一句总口诀

```c
地址拆分靠 PDX/PTX
物理虚拟互转靠 PADDR/KADDR
页表项拆地址和权限靠 PTE_ADDR/PTE_FLAGS
链表拿页靠 LIST_FIRST / LIST_REMOVE
链表放页靠 LIST_INSERT_HEAD
```
