#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// 静态优先级调度验证程序。
// 让 3 个高优先级进程与 3 个低优先级进程同时就绪、跑相同的 CPU 密集负载，
// 用完成顺序和 uptime 记录现象。默认 CPUS=3 时高优先级进程会一直占住 CPU，
// 因此前 NPROC_PER_GROUP 个完成者应全部来自高优先级组，最后打印 PASS。
#define HIGHPRIO 10
#define LOWPRIO 1
#define NPROC_PER_GROUP 3
#define NPROCS (2 * NPROC_PER_GROUP)
#define ITERATIONS 100000000

static void
workload(void)
{
  volatile uint64 x = 0;
  for(uint64 i = 0; i < ITERATIONS; i++)
    x = x + i;
}

static void
child(int prio, int startfd, int readyfd, int resultfd)
{
  char c;

  if(setpriority(prio) < 0){
    printf("priotest: setpriority(%d) failed\n", prio);
    exit(1);
  }

  // 告诉父进程优先级已设置好，然后等待统一的起跑信号。
  c = 'r';
  write(readyfd, &c, 1);
  if(read(startfd, &c, 1) != 1)
    exit(1);

  workload();

  c = (prio == HIGHPRIO) ? 'H' : 'L';
  write(resultfd, &c, 1);
  exit(0);
}

int
main(int argc, char *argv[])
{
  int start[2], ready[2], result[2];
  char c;
  int i, g, k, highfirst = 1, nread = 0;

  if(pipe(start) < 0 || pipe(ready) < 0 || pipe(result) < 0){
    printf("priotest: pipe failed\n");
    exit(1);
  }

  setpriority(0);  // 父进程只负责记录，设为最低优先级以免干扰竞争

  for(g = 0; g < 2; g++){
    int prio = (g == 0) ? LOWPRIO : HIGHPRIO;
    for(k = 0; k < NPROC_PER_GROUP; k++){
      int pid = fork();
      if(pid < 0){
        printf("priotest: fork failed\n");
        exit(1);
      }
      if(pid == 0){
        close(start[1]);
        close(ready[0]);
        close(result[0]);
        child(prio, start[0], ready[1], result[1]);
      }
    }
  }

  close(start[0]);
  close(ready[1]);
  close(result[1]);

  // 等所有子进程都完成 setpriority 后再放行。
  for(i = 0; i < NPROCS; i++)
    if(read(ready[0], &c, 1) != 1)
      exit(1);
  close(ready[0]);

  printf("priotest: %d HIGH(prio=%d) + %d LOW(prio=%d), start uptime=%d\n",
         NPROC_PER_GROUP, HIGHPRIO, NPROC_PER_GROUP, LOWPRIO, uptime());

  for(i = 0; i < NPROCS; i++){
    c = 'g';
    write(start[1], &c, 1);
  }
  close(start[1]);

  for(i = 0; i < NPROCS; i++){
    if(read(result[0], &c, 1) != 1)
      break;
    nread++;
    printf("finish #%d: %s priority uptime=%d\n", i + 1,
           c == 'H' ? "HIGH" : "LOW", uptime());
    if(i < NPROC_PER_GROUP && c == 'L')
      highfirst = 0;
  }
  close(result[0]);

  for(i = 0; i < NPROCS; i++)
    wait(0);

  printf("priotest: %s (first %d finishes all HIGH: %s)\n",
         (nread == NPROCS && highfirst) ? "PASS" : "FAIL",
         NPROC_PER_GROUP, highfirst ? "yes" : "no");
  exit(0);
}
