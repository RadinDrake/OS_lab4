#ifndef _FSSTATS_H_
#define _FSSTATS_H_

#define BLK_CLEAN 0
#define BLK_VALID 1

struct fsstats {
  uint total_phys_writes;
  uint log_data_writes;
  uint log_head_writes;
  uint home_data_writes;
  uint trimmed_blocks;
  uint ftl_gc_penalties;
};

#endif
