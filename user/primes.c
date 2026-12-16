#include "kernel/types.h"
#include "user/user.h"

void filter(int read_fd)
{
  int n;
  if(read(read_fd, &n, sizeof(n)) == 0){
    close(read_fd);
    return;
  }
  printf("prime %d\n", n);

  int p[2];
  pipe(p);
  int pid = fork();
  if(pid == 0){
    // child keeps only the read end of the new pipe
    close(read_fd);
    close(p[1]);
    filter(p[0]);
    exit(0);
  } else {
    // parent keeps only the write end of the new pipe
    close(p[0]);
    int x;
    while(read(read_fd, &x, sizeof(x)) > 0){
      if(x % n != 0){
        write(p[1], &x, sizeof(x));
      }
    }
    close(read_fd);
    close(p[1]);
    wait(0);
  }
}

int main()
{
  int p[2];
  pipe(p);
  int pid = fork();
  if(pid == 0){
    close(p[1]);
    filter(p[0]);
    exit(0);
  } else {
    close(p[0]);
    for(int i = 2; i <= 35; i++){
      write(p[1], &i, sizeof(i));
    }
    close(p[1]);
    wait(0);
  }
  exit(0);
}
