#include "kernel/types.h"
#include "user/user.h"

#define MAXARG 16

int main(int argc, char *argv[])
{
  if(argc < 2){
    exit(1);
  }
  char *args[MAXARG];
  int i;
  for(i = 1; i < argc; i++){
    args[i-1] = argv[i];
  }
  char buf[256];
  int pos = 0;
  while(read(0, buf + pos, 1) > 0){
    if(buf[pos] == '\n'){
      buf[pos] = 0;
      args[argc - 1] = buf;
      args[argc] = 0;
      int pid = fork();
      if(pid == 0){
        exec(argv[1], args);
        exit(1);
      } else {
        wait(0);
      }
      pos = 0;
    } else {
      pos++;
    }
  }
  exit(0);
}
