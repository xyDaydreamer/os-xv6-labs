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

#define STEAL_BATCH 64

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem[NCPU];

static void
push_free(int cpu, struct run *r)
{
  r->next = kmem[cpu].freelist;
  kmem[cpu].freelist = r;
}

static struct run*
pop_free(int cpu)
{
  struct run *r;

  r = kmem[cpu].freelist;
  if(r)
    kmem[cpu].freelist = r->next;
  return r;
}

static int
try_acquire_kmem(struct spinlock *lk)
{
  push_off();
  if(holding(lk))
    panic("try_acquire_kmem");

  if(lk->locked){
    pop_off();
    return 0;
  }

#ifdef LAB_LOCK
  __sync_fetch_and_add(&(lk->n), 1);
#endif

  if(__sync_lock_test_and_set(&lk->locked, 1) != 0){
#ifdef LAB_LOCK
    __sync_fetch_and_add(&(lk->nts), 1);
#endif
    pop_off();
    return 0;
  }

  __sync_synchronize();
  lk->cpu = mycpu();
  return 1;
}

static void
put_batch(int preferred, struct run *head, struct run *tail)
{
  if(head == 0)
    return;

  for(int off = 0; off < NCPU; off++){
    int cpu = (preferred + off) % NCPU;

    if(try_acquire_kmem(&kmem[cpu].lock)){
      if(head == tail){
        push_free(cpu, head);
      } else {
        tail->next = kmem[cpu].freelist;
        kmem[cpu].freelist = head;
      }
      release(&kmem[cpu].lock);
      return;
    }
  }

  acquire(&kmem[preferred].lock);
  if(head == tail){
    push_free(preferred, head);
  } else {
    tail->next = kmem[preferred].freelist;
    kmem[preferred].freelist = head;
  }
  release(&kmem[preferred].lock);
}

void
kinit()
{
  for(int i = 0; i < NCPU; i++)
    initlock(&kmem[i].lock, "kmem");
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
  int cpu;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  push_off();
  cpu = cpuid();
  put_batch(cpu, r, r);
  pop_off();
}

static struct run*
steal_pages(int cpu)
{
  struct run *head, *tail, *r;
  int n, saw_locked;

  do {
    saw_locked = 0;
    for(int off = 1; off < NCPU; off++){
      int i = (cpu + off) % NCPU;

      if(!try_acquire_kmem(&kmem[i].lock)){
        saw_locked = 1;
        continue;
      }

      head = kmem[i].freelist;
      if(head == 0){
        release(&kmem[i].lock);
        continue;
      }

      tail = head;
      n = 1;
      while(n < STEAL_BATCH && tail->next){
        tail = tail->next;
        n++;
      }
      kmem[i].freelist = tail->next;
      tail->next = 0;
      release(&kmem[i].lock);

      r = head;
      head = r->next;
      r->next = 0;
      if(head)
        put_batch(cpu, head, tail);
      return r;
    }
  } while(saw_locked);

  return 0;
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;
  int cpu;

  push_off();
  cpu = cpuid();
  r = 0;

  if(try_acquire_kmem(&kmem[cpu].lock)){
    r = pop_free(cpu);
    release(&kmem[cpu].lock);
  }

  if(r == 0){
    r = steal_pages(cpu);
    if(r == 0){
      acquire(&kmem[cpu].lock);
      r = pop_free(cpu);
      release(&kmem[cpu].lock);
    }
  }

  pop_off();

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}
