#include "kernel/types.h"
#include "user/user.h"
#include "kernel/fcntl.h"

static int
issep(char c)
{
  return c == ' ' || c == '\n' || c == '\r' || c == '\t' ||
         c == '-' || c == '.' || c == ',' || c == ':' ||
         c == ';' || c == '(' || c == ')' || c == '/';
}

static void
flushnum(int valid, int seen, int value)
{
  if(valid && seen && (value % 5 == 0 || value % 6 == 0))
    printf("%d\n", value);
}

static void
sixfive(int fd)
{
  char buf[512];
  int n;
  int valid = 1;
  int seen = 0;
  int value = 0;

  while((n = read(fd, buf, sizeof(buf))) > 0){
    for(int i = 0; i < n; i++){
      char c = buf[i];
      if(c >= '0' && c <= '9'){
        if(valid){
          seen = 1;
          value = value * 10 + c - '0';
        }
      } else if(issep(c)){
        flushnum(valid, seen, value);
        valid = 1;
        seen = 0;
        value = 0;
      } else {
        valid = 0;
      }
    }
  }

  flushnum(valid, seen, value);
}

int
main(int argc, char *argv[])
{
  int fd;

  if(argc < 2){
    fprintf(2, "Usage: sixfive file...\n");
    exit(1);
  }

  for(int i = 1; i < argc; i++){
    if((fd = open(argv[i], O_RDONLY)) < 0){
      fprintf(2, "sixfive: cannot open %s\n", argv[i]);
      exit(1);
    }
    sixfive(fd);
    close(fd);
  }

  exit(0);
}
