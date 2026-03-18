#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "kernel/riscv.h"

int
main(int argc, char *argv[])
{
  int SIZE = 20 * 4096;
  char* mem = sbrk(SIZE);
  if (mem == SBRK_ERROR) exit(1);
  int ok = 0;
  for(int i = 0; i < SIZE - 15; i++){
    if(memcmp(mem + i, "This may help.",14) == 0){
      if(ok) printf("%s\n",mem + i + 16);
      ok = 1;
    }
  }
  if(ok) exit(0);
  printf("failed!!!\n");
  exit(1);
}
