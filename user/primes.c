#include "kernel/types.h"
#include "user/user.h"

void filter(int p_left)
{
  int n;
  if(read(p_left, &n, sizeof(n)) == 0){
    close(p_left);
    return;
  }
  printf("prime %d\n", n);
  int p[2];
  pipe(p);
  int pid = fork();
  if(pid == 0){
    close(p_left);
    filter(p[0]);
    close(p[0]);
    close(p[1]);
    exit(0);
  } else {
    close(p[0]);
    int x;
    while(read(p_left, &x, sizeof(x)) > 0){
      if(x % n != 0){
        write(p[1], &x, sizeof(x));
      }
    }
    close(p_left);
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
    filter(p[0]);
    close(p[0]);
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
