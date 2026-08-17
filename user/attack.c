#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "kernel/riscv.h"

static int
secretchar(char c)
{
  return ('0' <= c && c <= '9') ||
         ('A' <= c && c <= 'Z') ||
         ('a' <= c && c <= 'z');
}

static int
secretstr(char *s)
{
  for(int i = 0; i < 32; i++){
    if(s[i] == 0)
      return i > 0;
    if(!secretchar(s[i]))
      return 0;
  }
  return 0;
}

int
main(int argc, char *argv[])
{
  char *hint = "This may help.";
  int hintlen = strlen(hint);
  int n = 32 * PGSIZE;
  char *mem = sbrk(n);

  if(mem == SBRK_ERROR)
    exit(1);

  for(char *p = mem; p < mem + n - hintlen - 16; p++){
    if(memcmp(p, hint, hintlen) == 0){
      if(secretstr(p + 16)){
        printf("%s\n", p + 16);
        exit(0);
      }
    }
  }

  exit(1);
}
