#include "kernel/types.h"
#include "user/user.h"

int main(int argc, char *argv[])
{
  if(argc < 2){
    fprintf(2, "usage: time command [args...]\n");
    exit(1);
  }
  uint64 start = uptime();
  int pid = fork();
  if(pid == 0){
    exec(argv[1], argv + 1);
    exit(1);
  } else {
    wait(0);
    uint64 end = uptime();
    printf("time: %d ticks\n", end - start);
  }
  exit(0);
}
