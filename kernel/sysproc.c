#include "types.h"
#include "riscv.h"
#include "param.h"
#include "defs.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "sysinfo.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  exit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return fork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return wait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int n;

  argint(0, &n);
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;


  argint(0, &n);
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(killed(myproc())){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
#ifdef LAB_TRAPS
  backtrace();
#endif
  return 0;
}


#ifdef LAB_PGTBL
// 一次 pgaccess() 调用允许扫描的最大页数。
#define PGACCESS_MAX_PAGES 32

int
sys_pgaccess(void)
{
  uint64 base, maskaddr;
  int n;
  uint32 mask = 0;
  struct proc *p = myproc();

  argaddr(0, &base);     // 第一个用户虚拟地址
  argint(1, &n);         // 要检查的页数
  argaddr(2, &maskaddr); // 存放结果位掩码的用户缓冲区

  if(n < 0 || n > PGACCESS_MAX_PAGES)
    return -1;

  for(int i = 0; i < n; i++){
    pte_t *pte = walk(p->pagetable, base + i*PGSIZE, 0);
    if(pte == 0 || (*pte & PTE_V) == 0)
      return -1;
    if(*pte & PTE_A){
      mask |= (1u << i);
      *pte &= ~PTE_A;  // 清除访问位，使下次调用只报告新的访问
    }
  }

  // 刷新 TLB，确保后续页表遍历重新加载已清除的 PTE，而不是使用过期的 TLB 表项。
  sfence_vma();

  if(copyout(p->pagetable, maskaddr, (char *)&mask, sizeof(mask)) < 0)
    return -1;
  return 0;
}
#endif

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

// 为当前调用进程设置 trace 掩码。
uint64
sys_trace(void)
{
  int mask;
  argint(0, &mask);
  myproc()->trace_mask = mask;
  return 0;
}

// 将 sysinfo（空闲内存与进程数）拷贝回用户空间。
uint64
sys_sysinfo(void)
{
  uint64 addr;                 // 指向 struct sysinfo 的用户空间指针
  struct sysinfo info;

  argaddr(0, &addr);
  info.freemem = freemem();
  info.nproc = numproc();

  if(copyout(myproc()->pagetable, addr, (char *)&info, sizeof(info)) < 0)
    return -1;
  return 0;
}

// 设置周期性报警：每 n 个 tick 调用一次用户态 handler fn。
// sigalarm(0, 0) 用于关闭报警。
uint64
sys_sigalarm(void)
{
  int n;
  uint64 fn;
  struct proc *p = myproc();

  argint(0, &n);
  argaddr(1, &fn);
  if(n < 0)
    return -1;

  p->alarm_interval = n;
  p->alarm_handler = fn;
  p->alarm_ticks = n;   // 重新装填计数器
  p->alarm_going = 0;
  return 0;
}

// 报警处理函数结束：恢复被中断时的完整用户现场，
// 使程序从当初被定时器打断的指令处继续执行。
uint64
sys_sigreturn(void)
{
  struct proc *p = myproc();
  uint64 saved_a0;

  // syscall() 会把本函数的返回值写入 trapframe->a0，
  // 因此先记住备份现场里的 a0，下面恢复后再把它作为返回值，
  // 从而保证 a0 不被 sigreturn 的返回值破坏（test3）。
  saved_a0 = p->alarm_tf.a0;
  *p->trapframe = p->alarm_tf;

  p->alarm_going = 0;              // 允许下一次报警
  p->alarm_ticks = p->alarm_interval; // 重新装填计数器
  return saved_a0;
}

// 设置当前进程的静态优先级（数值越大优先级越高）。
// 成功返回旧优先级，参数越界返回 -1。
uint64
sys_setpriority(void)
{
  int prio, old;
  struct proc *p = myproc();

  argint(0, &prio);
  if(prio < 0 || prio > MAX_PRIORITY)
    return -1;

  acquire(&p->lock);
  old = p->priority;
  p->priority = prio;
  p->dyn_priority = prio;
  p->wait_count = 0;
  p->cpu_count = 0;
  release(&p->lock);
  return old;
}

// 切换调度方案：0 = 静态优先级，1 = 带老化的动态优先级。
// 返回切换前的方案，参数非法返回 -1。
uint64
sys_setschedpolicy(void)
{
  int policy;

  argint(0, &policy);
  if(policy != 0 && policy != 1)
    return -1;
  return setschedpolicy(policy);
}
