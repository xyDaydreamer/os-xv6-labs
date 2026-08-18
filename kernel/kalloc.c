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

#define NPAGES ((PHYSTOP - KERNBASE) / PGSIZE)

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

struct {
  struct spinlock lock;
  int count[NPAGES];
} krefs;

static int
refindex(void *pa)
{
  return ((uint64)pa - KERNBASE) / PGSIZE;
}

static void
refset(void *pa, int n)
{
  acquire(&krefs.lock);
  krefs.count[refindex(pa)] = n;
  release(&krefs.lock);
}

void
kinit()
{
  initlock(&kmem.lock, "kmem");
  initlock(&krefs.lock, "krefs");
  freerange(end, (void*)PHYSTOP);
}

void
kaddref(void *pa)
{
  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kaddref");

  acquire(&krefs.lock);
  if(krefs.count[refindex(pa)] < 1)
    panic("kaddref count");
  krefs.count[refindex(pa)]++;
  release(&krefs.lock);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE){
    refset(p, 1);
    kfree(p);
  }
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

  acquire(&krefs.lock);
  if(krefs.count[refindex(pa)] < 1)
    panic("kfree count");
  krefs.count[refindex(pa)]--;
  if(krefs.count[refindex(pa)] > 0){
    release(&krefs.lock);
    return;
  }
  release(&krefs.lock);

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
}

int
krefcnt(void *pa)
{
  int n;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("krefcnt");
  acquire(&krefs.lock);
  n = krefs.count[refindex(pa)];
  release(&krefs.lock);
  return n;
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
    refset((void*)r, 1);
    memset((char*)r, 5, PGSIZE); // fill with junk
  }
  return (void*)r;
}
