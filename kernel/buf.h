#ifndef BUF_H
#define BUF_H
#include "types.h"
#include "sleeplock.h"
#include "fs.h"

struct buf {
  int valid, disk, dirty;
  uint dev, blockno, refcnt;
  struct sleeplock lock;
  uint64 seq;
  uchar data[BSIZE];
};
#endif
