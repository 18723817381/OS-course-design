// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

// 每个物理页的引用计数，索引为 物理地址 / PGSIZE。
// 一个物理页可能被多个进程的页表同时映射（COW fork），
// 只有当映射数降到 0 时才能真正释放该页。
int refcnt[PHYSTOP / PGSIZE];

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  int idx = (uint64)pa / PGSIZE;

  // 整个判断+递减+释放必须在同一个临界区内完成，否则多核下
  // 两个 CPU 同时 kfree 同一物理页的不同映射时会破坏引用计数。
  acquire(&kmem.lock);

  // freerange 初始化时计数为 0，直接当作可释放。
  // .count>1 表示还有其它映射，只递减，不真正释放。
  if(refcnt[idx] > 1){
    refcnt[idx]--;
    release(&kmem.lock);
    return;
  }

  // 最后一个引用：真正归还到空闲链表。
  refcnt[idx] = 0;

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;
  r->next = kmem.freelist;
  kmem.freelist = r;

  release(&kmem.lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r)
    kmem.freelist = r->next;
  release(&kmem.lock);

  if(r){
    memset((char*)r, 5, PGSIZE); // fill with junk
    refcnt[(uint64)r / PGSIZE] = 1; // 新分配的页有一个引用者
  }
  return (void*)r;
}

// 增加一个物理页的引用计数（fork 共享页时调用）。
void
incref(void *pa)
{
  int idx = (uint64)pa / PGSIZE;
  acquire(&kmem.lock);
  refcnt[idx]++;
  release(&kmem.lock);
}

// 返回物理页当前的引用计数。
int
krefcount(void *pa)
{
  int idx = (uint64)pa / PGSIZE;
  acquire(&kmem.lock);
  int n = refcnt[idx];
  release(&kmem.lock);
  return n;
}

// Return the number of free physical pages times PGSIZE (bytes).
uint64
freemem(void)
{
  struct run *r;
  uint64 n = 0;

  acquire(&kmem.lock);
  for(r = kmem.freelist; r; r = r->next)
    n++;
  release(&kmem.lock);

  return n * PGSIZE;
}
