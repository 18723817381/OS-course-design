#include "kernel/types.h"
#include "user/user.h"

int main()
{
  int p[2];
  pipe(p);
  int pid = fork();
  if(pid == 0){
    char buf[1];
    read(p[0], buf, 1);
    printf("%d: received ping\n", getpid());
    write(p[1], "a", 1);
    close(p[0]);
    close(p[1]);
    exit(0);
  } else {
    write(p[1], "a", 1);
    wait(0);
    char buf[1];
    read(p[0], buf, 1);
    printf("%d: received pong\n", getpid());
    close(p[0]);
    close(p[1]);
    exit(0);
  }
}
