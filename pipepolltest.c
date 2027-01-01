#include "types.h"
#include "stat.h"
#include "user.h"

int
main(void)
{
  int p1[2], p2[2];
  int pid1, pid2;
  int mask, n;
  char buf[128];

  if(pipe(p1) < 0 || pipe(p2) < 0){
    printf(1, "pipepolltest: pipe failed\n");
    exit();
  }

  // Validation checks: invalid fd, non-pipe fd, and non-readable pipe fd
  if(pipepoll(-1, p2[0]) != -1 ||
     pipepoll(0, p2[0]) != -1 ||
     pipepoll(p1[1], p2[0]) != -1 ||
     pipepoll(p1[0], p2[1]) != -1){
    printf(1, "pipepolltest: validation check FAILED\n");
    exit();
  }
  printf(1, "pipepolltest: validation check PASS\n");

  // Child 1: keeps pipe 1 open and stays silent for a while
  pid1 = fork();
  if(pid1 < 0){
    printf(1, "pipepolltest: fork 1 failed\n");
    exit();
  }
  if(pid1 == 0){
    close(p1[0]);
    close(p2[0]);
    close(p2[1]);
    sleep(150);
    close(p1[1]);
    exit();
  }

  // Child 2: writes a message to pipe 2 and then closes it
  pid2 = fork();
  if(pid2 < 0){
    printf(1, "pipepolltest: fork 2 failed\n");
    exit();
  }
  if(pid2 == 0){
    char *msg = "hello from child 2";
    close(p1[0]);
    close(p1[1]);
    close(p2[0]);
    sleep(20);
    write(p2[1], msg, strlen(msg));
    sleep(20);
    close(p2[1]);
    exit();
  }

  // Parent: poll both pipes without blocking behind silent child 1
  close(p1[1]);
  close(p2[1]);

  int got_msg = 0;
  int got_eof = 0;

  while(!got_eof){
    mask = pipepoll(p1[0], p2[0]);
    if(mask < 0){
      printf(1, "pipepolltest: pipepoll returned error %d\n", mask);
      exit();
    }

    if(mask & 2){
      n = read(p2[0], buf, sizeof(buf) - 1);
      if(n > 0){
        buf[n] = '\0';
        printf(1, "pipepolltest: received from child 2 (mask=%d): %s\n", mask, buf);
        got_msg = 1;
      } else if(n == 0){
        printf(1, "pipepolltest: received EOF on pipe 2 (mask=%d)\n", mask);
        got_eof = 1;
      }
    }

    if(mask & 1){
      printf(1, "pipepolltest: unexpected readiness on pipe 1 (mask=%d)\n", mask);
      exit();
    }
  }

  close(p1[0]);
  close(p2[0]);
  wait();
  wait();

  if(got_msg && got_eof)
    printf(1, "pipepolltest: PASS\n");
  else
    printf(1, "pipepolltest: FAIL\n");

  exit();
}
