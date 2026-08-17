#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fs.h"
#include "kernel/fcntl.h"
#include "kernel/param.h"
#include "user/user.h"

static char*
basename(char *path)
{
  char *p;

  for(p = path + strlen(path); p >= path && *p != '/'; p--)
    ;
  return p + 1;
}

static void
runexec(char *path, char **cmd, int ncmd)
{
  char *args[MAXARG];
  int pid;

  if(ncmd + 1 >= MAXARG){
    fprintf(2, "find: too many exec arguments\n");
    return;
  }

  for(int i = 0; i < ncmd; i++)
    args[i] = cmd[i];
  args[ncmd] = path;
  args[ncmd + 1] = 0;

  pid = fork();
  if(pid < 0){
    fprintf(2, "find: fork failed\n");
    return;
  }
  if(pid == 0){
    exec(cmd[0], args);
    fprintf(2, "find: exec %s failed\n", cmd[0]);
    exit(1);
  }
  wait(0);
}

static void
match(char *path, int doexec, char **cmd, int ncmd)
{
  if(doexec)
    runexec(path, cmd, ncmd);
  else
    printf("%s\n", path);
}

static void
find(char *path, char *target, int doexec, char **cmd, int ncmd)
{
  char buf[512], *p;
  int fd;
  struct dirent de;
  struct stat st;

  if((fd = open(path, O_RDONLY)) < 0){
    fprintf(2, "find: cannot open %s\n", path);
    return;
  }

  if(fstat(fd, &st) < 0){
    fprintf(2, "find: cannot stat %s\n", path);
    close(fd);
    return;
  }

  switch(st.type){
  case T_FILE:
  case T_DEVICE:
    if(strcmp(basename(path), target) == 0)
      match(path, doexec, cmd, ncmd);
    break;

  case T_DIR:
    if(strlen(path) + 1 + DIRSIZ + 1 > sizeof(buf)){
      fprintf(2, "find: path too long\n");
      break;
    }
    strcpy(buf, path);
    p = buf + strlen(buf);
    if(p > buf && *(p - 1) != '/')
      *p++ = '/';
    while(read(fd, &de, sizeof(de)) == sizeof(de)){
      if(de.inum == 0)
        continue;
      if(strcmp(de.name, ".") == 0 || strcmp(de.name, "..") == 0)
        continue;
      memmove(p, de.name, DIRSIZ);
      p[DIRSIZ] = 0;
      if(stat(buf, &st) < 0){
        fprintf(2, "find: cannot stat %s\n", buf);
        continue;
      }
      if(strcmp(basename(buf), target) == 0)
        match(buf, doexec, cmd, ncmd);
      if(st.type == T_DIR)
        find(buf, target, doexec, cmd, ncmd);
    }
    break;
  }

  close(fd);
}

int
main(int argc, char *argv[])
{
  int doexec = 0;
  int execpos = 0;
  char *cmd[MAXARG];
  int ncmd = 0;

  if(argc < 3){
    fprintf(2, "Usage: find path name [-exec command args...]\n");
    exit(1);
  }

  for(int i = 3; i < argc; i++){
    if(strcmp(argv[i], "-exec") == 0){
      doexec = 1;
      execpos = i;
      break;
    }
  }

  if(doexec){
    if(execpos + 1 >= argc){
      fprintf(2, "find: missing command after -exec\n");
      exit(1);
    }
    for(int i = execpos + 1; i < argc && ncmd < MAXARG - 2; i++)
      cmd[ncmd++] = argv[i];
    cmd[ncmd] = 0;
  }

  find(argv[1], argv[2], doexec, cmd, ncmd);
  exit(0);
}
