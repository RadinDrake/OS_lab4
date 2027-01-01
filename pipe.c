#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "fs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"

#define PIPESIZE 512

struct pipe {
  struct spinlock lock;
  char data[PIPESIZE];
  uint nread;     // number of bytes read
  uint nwrite;    // number of bytes written
  int readopen;   // read fd is still open
  int writeopen;  // write fd is still open
  void *pollchan; // sleep channel for pipepoll waiter
};

static struct spinlock pipepoll_lock = {
  .name = "pipepoll",
};

static int
pipeready(struct pipe *p)
{
  return (p->nread != p->nwrite) || (p->writeopen == 0);
}

int
pipealloc(struct file **f0, struct file **f1)
{
  struct pipe *p;

  p = 0;
  *f0 = *f1 = 0;
  if((*f0 = filealloc()) == 0 || (*f1 = filealloc()) == 0)
    goto bad;
  if((p = (struct pipe*)kalloc()) == 0)
    goto bad;
  p->readopen = 1;
  p->writeopen = 1;
  p->nwrite = 0;
  p->nread = 0;
  p->pollchan = 0;
  initlock(&p->lock, "pipe");
  (*f0)->type = FD_PIPE;
  (*f0)->readable = 1;
  (*f0)->writable = 0;
  (*f0)->pipe = p;
  (*f1)->type = FD_PIPE;
  (*f1)->readable = 0;
  (*f1)->writable = 1;
  (*f1)->pipe = p;
  return 0;

//PAGEBREAK: 20
 bad:
  if(p)
    kfree((char*)p);
  if(*f0)
    fileclose(*f0);
  if(*f1)
    fileclose(*f1);
  return -1;
}

void
pipeclose(struct pipe *p, int writable)
{
  void *chan = 0;

  acquire(&p->lock);
  if(writable){
    p->writeopen = 0;
    wakeup(&p->nread);
    chan = p->pollchan;
    p->pollchan = 0;
  } else {
    p->readopen = 0;
    wakeup(&p->nwrite);
  }
  if(p->readopen == 0 && p->writeopen == 0){
    release(&p->lock);
    kfree((char*)p);
  } else
    release(&p->lock);

  if(chan){
    acquire(&pipepoll_lock);
    wakeup(chan);
    release(&pipepoll_lock);
  }
}

//PAGEBREAK: 40
int
pipewrite(struct pipe *p, char *addr, int n)
{
  int i;
  void *chan = 0;

  acquire(&p->lock);
  for(i = 0; i < n; i++){
    while(p->nwrite == p->nread + PIPESIZE){  //DOC: pipewrite-full
      if(p->readopen == 0 || myproc()->killed){
        release(&p->lock);
        return -1;
      }
      wakeup(&p->nread);
      if(p->pollchan){
        chan = p->pollchan;
        p->pollchan = 0;
        release(&p->lock);
        acquire(&pipepoll_lock);
        wakeup(chan);
        release(&pipepoll_lock);
        acquire(&p->lock);
        continue;
      }
      sleep(&p->nwrite, &p->lock);  //DOC: pipewrite-sleep
    }
    p->data[p->nwrite++ % PIPESIZE] = addr[i];
  }
  wakeup(&p->nread);  //DOC: pipewrite-wakeup1
  if(i > 0 && p->pollchan){
    chan = p->pollchan;
    p->pollchan = 0;
  }
  release(&p->lock);
  if(chan){
    acquire(&pipepoll_lock);
    wakeup(chan);
    release(&pipepoll_lock);
  }
  return n;
}

int
piperead(struct pipe *p, char *addr, int n)
{
  int i;

  acquire(&p->lock);
  while(p->nread == p->nwrite && p->writeopen){  //DOC: pipe-empty
    if(myproc()->killed){
      release(&p->lock);
      return -1;
    }
    sleep(&p->nread, &p->lock); //DOC: piperead-sleep
  }
  for(i = 0; i < n; i++){  //DOC: piperead-copy
    if(p->nread == p->nwrite)
      break;
    addr[i] = p->data[p->nread++ % PIPESIZE];
  }
  wakeup(&p->nwrite);  //DOC: piperead-wakeup
  release(&p->lock);
  return i;
}

int
pipepoll(struct pipe *p1, struct pipe *p2)
{
  struct pipe *first, *second;
  struct proc *curproc = myproc();
  int mask;

  // Edge case: both descriptors refer to the same pipe.
  if(p1 == p2){
    acquire(&p1->lock);
    while(!pipeready(p1)){
      if(curproc->killed){
        release(&p1->lock);
        return -1;
      }
      sleep(&p1->nread, &p1->lock);
    }
    if(curproc->killed){
      release(&p1->lock);
      return -1;
    }
    release(&p1->lock);
    return 3;
  }

  // Canonical lock order by pipe address to avoid deadlock.
  if(p1 < p2){
    first = p1;
    second = p2;
  } else {
    first = p2;
    second = p1;
  }

  acquire(&pipepoll_lock);
  for(;;){
    acquire(&first->lock);
    acquire(&second->lock);

    if(p1->pollchan == curproc)
      p1->pollchan = 0;
    if(p2->pollchan == curproc)
      p2->pollchan = 0;

    if(curproc->killed){
      release(&second->lock);
      release(&first->lock);
      release(&pipepoll_lock);
      return -1;
    }

    mask = 0;
    if(pipeready(p1))
      mask |= 1;
    if(pipeready(p2))
      mask |= 2;

    if(mask != 0){
      release(&second->lock);
      release(&first->lock);
      release(&pipepoll_lock);
      return mask;
    }

    p1->pollchan = curproc;
    p2->pollchan = curproc;

    release(&second->lock);
    release(&first->lock);

    sleep(curproc, &pipepoll_lock);
  }
}
