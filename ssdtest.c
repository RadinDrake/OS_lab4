#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"
#include "fsstats.h"

#define TEST_BSIZE  512
#define NUM_BLOCKS  16

static char buf[TEST_BSIZE];

static void
print_stats(const char *title, struct fsstats *st, int logical_blocks)
{
  uint waf_int = 0;
  uint waf_frac = 0;

  if(logical_blocks > 0){
    waf_int = st->total_phys_writes / logical_blocks;
    waf_frac = ((st->total_phys_writes % logical_blocks) * 10) / logical_blocks;
  }

  printf(1, "=== %s ===\n", title);
  printf(1, "total_phys_writes : %d\n", st->total_phys_writes);
  printf(1, "log_data_writes   : %d\n", st->log_data_writes);
  printf(1, "log_head_writes   : %d\n", st->log_head_writes);
  printf(1, "home_data_writes  : %d\n", st->home_data_writes);
  printf(1, "trimmed_blocks    : %d\n", st->trimmed_blocks);
  printf(1, "ftl_gc_penalties  : %d\n", st->ftl_gc_penalties);
  printf(1, "WAF (%d blocks)   : %d.%d\n\n", logical_blocks, waf_int, waf_frac);
}

static int
write_blocks_separate(const char *path, char fill, int nblocks)
{
  int fd, i;

  fd = open(path, O_CREATE | O_WRONLY);
  if(fd < 0){
    printf(1, "ssdtest: open %s failed\n", path);
    return -1;
  }

  memset(buf, fill, TEST_BSIZE);
  for(i = 0; i < nblocks; i++){
    if(write(fd, buf, TEST_BSIZE) != TEST_BSIZE){
      printf(1, "ssdtest: write block %d to %s failed\n", i, path);
      close(fd);
      return -1;
    }
  }

  close(fd);
  return 0;
}

static void
test_invalid_addr(void)
{
  int r1, r2;

  r1 = fsstats(0, 0);
  r2 = fsstats((struct fsstats*)0x80000000, 1);

  if(r1 == -1 && r2 == -1){
    printf(1, "fsstats invalid-address check: PASS (null=%d, kern=%d)\n", r1, r2);
  } else {
    printf(1, "fsstats invalid-address check: FAIL (null=%d, kern=%d)\n", r1, r2);
  }
}

int
main(void)
{
  struct fsstats st;

  // Clean up any leftover test files from previous runs before resetting stats.
  unlink("ssd_f1");
  unlink("ssd_f2");

  // Phase 1: reset stats, create file, write 16 x 512B blocks with 16 write() calls.
  if(fsstats(&st, 1) < 0){
    printf(1, "ssdtest: phase 1 reset failed\n");
    exit();
  }
  if(write_blocks_separate("ssd_f1", 'A', NUM_BLOCKS) < 0){
    exit();
  }
  if(fsstats(&st, 0) < 0){
    printf(1, "ssdtest: phase 1 read failed\n");
    exit();
  }
  print_stats("Phase 1: 16 x 512B separate writes", &st, NUM_BLOCKS);

  // Phase 2: reset stats, unlink previous file, write a new 16-block file
  // to observe TRIMed blocks and FTL GC rewrite penalties.
  if(fsstats(&st, 1) < 0){
    printf(1, "ssdtest: phase 2 reset failed\n");
    exit();
  }
  if(unlink("ssd_f1") < 0){
    printf(1, "ssdtest: unlink ssd_f1 failed\n");
    exit();
  }
  if(write_blocks_separate("ssd_f2", 'B', NUM_BLOCKS) < 0){
    exit();
  }
  if(fsstats(&st, 0) < 0){
    printf(1, "ssdtest: phase 2 read failed\n");
    exit();
  }
  print_stats("Phase 2: unlink + 16 x 512B rewrite", &st, NUM_BLOCKS);

  unlink("ssd_f2");

  test_invalid_addr();

  exit();
}
