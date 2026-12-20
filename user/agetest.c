#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// 静态优先级 vs 带老化动态优先级的对比测试。
// 每轮让 3 个高优先级(10) 与 3 个低优先级(1) 进程同时起跑、跑相同的 CPU 负载。
// 负载分成 STAGES 个一小段，每跑完一段就通过管道报告一次；父进程按事件到达
// 顺序统计"低优先级第一次拿到 CPU 跑出一小段时，还有几个高优先级未完成"。
// 静态方案：低优先级基本饿到高优先级结束（该值 0，偶尔 1）；
// 动态方案：等待使低优先级逐步升级、占 CPU 使高优先级逐步降级，
// 于是低优先级能在多个高优先级仍运行时插队（该值通常为 3）。
// 判据是"动态值大于静态值"，并打印差值，用于对比两版差异。
#define HIGHPRIO 10
#define LOWPRIO 1
#define PER_GROUP 3
#define NPROCS (2 * PER_GROUP)
#define STAGES 16
#define WORK_UNIT 20000000

static void
workload(void)
{
  volatile uint64 x = 0;
  for(uint64 i = 0; i < WORK_UNIT; i++)
    x = x + i;
}

static void
child(int prio, int startfd, int readyfd, int resultfd)
{
  char c;

  if(setpriority(prio) < 0)
    exit(1);
  c = 'r';
  write(readyfd, &c, 1);
  if(read(startfd, &c, 1) != 1)
    exit(1);

  for(int s = 0; s < STAGES; s++){
    workload();
    // 'h'/'l' 表示跑完一小段，'H'/'L' 表示整个负载完成。
    c = (prio == HIGHPRIO) ? 'h' : 'l';
    if(s == STAGES - 1)
      c = (prio == HIGHPRIO) ? 'H' : 'L';
    write(resultfd, &c, 1);
  }
  exit(0);
}

// 返回低优先级首次报告进度时仍未完成的 HIGH 数量。
static int
run_case(int policy, int caseno)
{
  int start[2], ready[2], result[2];
  char c;
  int i, g, k, highleft = PER_GROUP, firstlowleft = -1;
  int nevents = 0, nfinish = 0;
  int t0;

  if(pipe(start) < 0 || pipe(ready) < 0 || pipe(result) < 0)
    exit(1);

  if(setschedpolicy(policy) < 0)
    exit(1);
  setpriority(0);

  for(g = 0; g < 2; g++){
    int prio = (g == 0) ? LOWPRIO : HIGHPRIO;
    for(k = 0; k < PER_GROUP; k++){
      int pid = fork();
      if(pid < 0)
        exit(1);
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
  for(i = 0; i < NPROCS; i++)
    if(read(ready[0], &c, 1) != 1)
      exit(1);
  close(ready[0]);

  t0 = uptime();
  printf("case %d: policy=%s start uptime=%d\n", caseno,
         policy ? "aging" : "static", t0);

  for(i = 0; i < NPROCS; i++){
    c = 'g';
    write(start[1], &c, 1);
  }
  close(start[1]);

  for(i = 0; i < NPROCS * STAGES; i++){
    if(read(result[0], &c, 1) != 1)
      break;
    nevents++;
    int high = (c == 'H' || c == 'h');
    int finish = (c == 'H' || c == 'L');
    if(c == 'H')
      highleft--;
    if(!high && firstlowleft < 0){
      firstlowleft = highleft;
      printf("case %d: first LOW progress with %d HIGH unfinished at uptime=%d\n",
             caseno, highleft, uptime());
    }
    if(finish){
      nfinish++;
      printf("case %d finish #%d: %s uptime=%d\n", caseno, nfinish,
             high ? "HIGH" : "LOW", uptime());
    }
  }
  close(result[0]);
  for(i = 0; i < NPROCS; i++)
    wait(0);

  printf("case %d: events=%d, first LOW progress with %d HIGH unfinished, elapsed=%d\n",
         caseno, nevents, firstlowleft, uptime() - t0);
  return firstlowleft;
}

int
main(int argc, char *argv[])
{
  int s = run_case(0, 0);   // 静态优先级基线
  int a = run_case(1, 1);   // 带老化的动态优先级
  setschedpolicy(0);        // 恢复默认静态方案

  printf("agetest: static first LOW progress / HIGH left = %d\n", s);
  printf("agetest: aging  first LOW progress / HIGH left = %d\n", a);
  printf("agetest: delta (aging - static) = %d\n", a - s);
  printf("agetest: %s (expect aging > static)\n", a > s ? "PASS" : "FAIL");
  exit(0);
}
