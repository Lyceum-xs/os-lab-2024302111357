#include "types.h"
#include "param.h"
#include "course_sid.h"
#include "buf.h"
#include "defs.h"

#define LOG_PIN_CAP ((LAB6_BUF_SLOTS - 3 < LAB6_LOG_BLOCKS) ? (LAB6_BUF_SLOTS - 3) : LAB6_LOG_BLOCKS)
#define OP_MAX_BLOCKS ((LOG_PIN_CAP < MAXOPBLOCKS) ? LOG_PIN_CAP : MAXOPBLOCKS)

struct logheader { int n; uint block[LAB6_LOG_BLOCKS]; };
static struct {
  struct spinlock lock;
  uint start, dev, size, home_start;
  int outstanding, committing;
  struct logheader lh;
} logstate;

static void write_head(void)
{
  struct buf *b = bread(logstate.dev, logstate.start);
  memset(b->data, 0, BSIZE);
  memcpy(b->data, &logstate.lh, sizeof(logstate.lh));
  bwrite(b);
  brelse(b);
}

static void install_trans(int recovering)
{
  for (int i = 0; i < logstate.lh.n; i++) {
    struct buf *src = bread(logstate.dev, logstate.start + 1 + i);
    struct buf *dst = bread(logstate.dev, logstate.lh.block[i]);
    memcpy(dst->data, src->data, BSIZE);
    bwrite(dst);
    if (!recovering)
      bunpin(dst);
    brelse(src);
    brelse(dst);
    if (!recovering && i + 1 == (logstate.lh.n + 1) / 2 && crash_should_fire(4))
      crash_at(4);
  }
}

static void recover_from_log(void)
{
  struct buf *b = bread(logstate.dev, logstate.start);
  memcpy(&logstate.lh, b->data, sizeof(logstate.lh));
  brelse(b);
  if (logstate.lh.n < 0 || logstate.lh.n > LAB6_LOG_BLOCKS)
    panic("invalid log count");
  for (int i = 0; i < logstate.lh.n; i++) {
    if (logstate.lh.block[i] < logstate.home_start || logstate.lh.block[i] >= logstate.size)
      panic("invalid log block");
    for (int j = 0; j < i; j++)
      if (logstate.lh.block[j] == logstate.lh.block[i])
        panic("duplicate log block");
  }
  printf("LOG recovery n=%d replay=%d\n", logstate.lh.n, logstate.lh.n != 0);
  if (logstate.lh.n) {
    install_trans(1);
    logstate.lh.n = 0;
    write_head();
  }
}

void initlog(int dev, struct superblock *sb)
{
  if (sizeof(struct logheader) > BSIZE || sb->nlog != LAB6_LOG_BLOCKS + 1 ||
      sb->size != FSSIZE || sb->logstart != 2 || sb->inodestart != 2 + sb->nlog)
    panic("log geometry");
  initlock(&logstate.lock, "log");
  logstate.start = sb->logstart;
  logstate.home_start = sb->inodestart;
  logstate.dev = dev;
  logstate.size = sb->size;
  recover_from_log();
}

void begin_op(void)
{
  acquire(&logstate.lock);
  while (logstate.committing ||
         logstate.lh.n + (logstate.outstanding + 1) * OP_MAX_BLOCKS > LOG_PIN_CAP)
    sleep(&logstate, &logstate.lock);
  logstate.outstanding++;
  release(&logstate.lock);
}

void log_write(struct buf *b)
{
  if (!holdingsleep(&b->lock))
    panic("log_write buffer lock");
  acquire(&logstate.lock);
  if (!logstate.outstanding || logstate.committing || b->dev != logstate.dev ||
      b->blockno < logstate.home_start || b->blockno >= logstate.size)
    panic("log_write transaction");
  int i;
  for (i = 0; i < logstate.lh.n; i++)
    if (logstate.lh.block[i] == b->blockno)
      break;
  if (i == logstate.lh.n) {
    if (i >= LOG_PIN_CAP)
      panic("too big a transaction");
    logstate.lh.block[logstate.lh.n++] = b->blockno;
    bpin(b);
  }
  b->dirty = 1;
  release(&logstate.lock);
}

static void write_log(void)
{
  for (int i = 0; i < logstate.lh.n; i++) {
    struct buf *src = bread(logstate.dev, logstate.lh.block[i]);
    struct buf *dst = bread(logstate.dev, logstate.start + 1 + i);
    memcpy(dst->data, src->data, BSIZE);
    bwrite(dst);
    brelse(dst);
    brelse(src);
    if (i + 1 == (logstate.lh.n + 1) / 2 && crash_should_fire(1))
      crash_at(1);
  }
}

static void commit(void)
{
  if (!logstate.lh.n)
    return;
  write_log();
  if (crash_should_fire(2))
    crash_at(2);
  write_head(); /* Atomic commit point: all redo data precedes this header. */
  if (crash_should_fire(3))
    crash_at(3);
  install_trans(0);
  if (crash_should_fire(5))
    crash_at(5);
  logstate.lh.n = 0;
  write_head();
}

void end_op(void)
{
  acquire(&logstate.lock);
  if (!logstate.outstanding || logstate.committing)
    panic("end_op");
  if (--logstate.outstanding == 0) {
    logstate.committing = 1;
    release(&logstate.lock);
    commit();
    acquire(&logstate.lock);
    logstate.committing = 0;
  }
  wakeup(&logstate);
  release(&logstate.lock);
}

void log_sync(void)
{
  acquire(&logstate.lock);
  while (logstate.outstanding || logstate.committing)
    sleep(&logstate, &logstate.lock);
  release(&logstate.lock);
}

#ifdef LAB6_SELFTEST
void log_selftest(void)
{
  const uint block = FSSIZE - 2;
  static uchar saved[BSIZE];
  struct buf *b = bread(ROOTDEV, block);
  memcpy(saved, b->data, BSIZE);
  brelse(b);
  begin_op();
  b = bread(ROOTDEV, block);
  for (int i = 0; i < 5; i++) {
    b->data[0] = i + 1;
    log_write(b);
  }
  if (logstate.lh.n != 1 || b->refcnt != 2)
    panic("log absorption");
  brelse(b);
  end_op();
  for (int i = 0; i <= LAB6_BUF_SLOTS; i++)
    brelse(bread(ROOTDEV, FSSIZE - 32 - i));
  b = bread(ROOTDEV, block);
  if (b->data[0] != 5)
    panic("log persistence");
  brelse(b);
  begin_op();
  b = bread(ROOTDEV, block);
  memcpy(b->data, saved, BSIZE);
  log_write(b);
  brelse(b);
  end_op();
  printf("LOGTEST five-writes one-pin one-block persisted PASS cap=%d\n", LOG_PIN_CAP);
}
#endif
