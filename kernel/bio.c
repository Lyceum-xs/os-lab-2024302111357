#include "types.h"
#include "param.h"
#include "course_sid.h"
#include "buf.h"
#include "defs.h"

#if LAB6_REPLACE_POLICY != 1
#error This student implements FIFO replacement.
#endif

static struct {
  struct spinlock lock;
  struct buf buf[LAB6_BUF_SLOTS];
  uint64 seq, reads, writes;
} bcache;

void binit(void)
{
  initlock(&bcache.lock, "bcache");
  for (int i = 0; i < LAB6_BUF_SLOTS; i++)
    initsleeplock(&bcache.buf[i].lock, "buffer");
}

static struct buf *bget(uint dev, uint blockno)
{
  if (dev != ROOTDEV || blockno >= FSSIZE)
    panic("bget range");
  for (;;) {
    acquire(&bcache.lock);
    struct buf *victim = 0;
    for (int i = 0; i < LAB6_BUF_SLOTS; i++) {
      struct buf *b = &bcache.buf[i];
      if (b->dev == dev && b->blockno == blockno) {
        b->refcnt++;
        release(&bcache.lock);
        acquiresleep(&b->lock);
        return b;
      }
      if (!b->refcnt && (!victim || b->seq < victim->seq))
        victim = b;
    }
    if (!victim)
      panic("bget: no buffers");
    victim->refcnt = 1;
    if (victim->valid && victim->dirty) {
      /* Keep the old identity while disk I/O or old readers can still use it. */
      release(&bcache.lock);
      acquiresleep(&victim->lock);
      bwrite(victim);
      brelse(victim);
      continue; /* Recheck target identity and eligible victims after sleeping. */
    }
    victim->dev = dev;
    victim->blockno = blockno;
    victim->valid = victim->dirty = 0;
    victim->seq = ++bcache.seq;
    release(&bcache.lock);
    acquiresleep(&victim->lock);
    return victim;
  }
}

struct buf *bread(uint dev, uint blockno)
{
  struct buf *b = bget(dev, blockno);
  if (!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
    acquire(&bcache.lock);
    bcache.reads++;
    release(&bcache.lock);
  }
  return b;
}

void bwrite(struct buf *b)
{
  if (!holdingsleep(&b->lock))
    panic("bwrite lock");
  virtio_disk_rw(b, 1);
  b->dirty = 0;
  acquire(&bcache.lock);
  bcache.writes++;
  release(&bcache.lock);
}

void brelse(struct buf *b)
{
  if (!holdingsleep(&b->lock))
    panic("brelse lock");
  releasesleep(&b->lock);
  bunpin(b);
}

void bpin(struct buf *b)
{
  acquire(&bcache.lock);
  if (!b->refcnt)
    panic("bpin unowned");
  b->refcnt++;
  release(&bcache.lock);
}

void bunpin(struct buf *b)
{
  acquire(&bcache.lock);
  if (!b->refcnt)
    panic("bunpin underflow");
  b->refcnt--;
  release(&bcache.lock);
}

#ifdef LAB6_SELFTEST
static int cached(uint block)
{
  for (int i = 0; i < LAB6_BUF_SLOTS; i++)
    if (bcache.buf[i].dev == ROOTDEV && bcache.buf[i].blockno == block)
      return 1;
  return 0;
}

void bio_selftest(void)
{
  const uint base = FSSIZE - 64;
  struct buf *b = bread(ROOTDEV, 1);
  struct superblock sb;
  memcpy(&sb, b->data, sizeof(sb));
  brelse(b);
  b = bread(ROOTDEV, sb.bmapstart);
  for (uint n = base; n < FSSIZE; n++)
    if (b->data[n / 8] & (1U << (n % 8)))
      panic("bio selftest needs unused high blocks");
  brelse(b);
  uint64 reads = bcache.reads;
  b = bread(ROOTDEV, base);
  brelse(b);
  b = bread(ROOTDEV, base);
  brelse(b);
  if (bcache.reads != reads + 1)
    panic("bio cache hit");
  for (int i = 1; i < LAB6_BUF_SLOTS; i++)
    brelse(bread(ROOTDEV, base + i));
  b = bread(ROOTDEV, base); /* A hit must not refresh FIFO age. */
  static uchar saved[BSIZE];
  memcpy(saved, b->data, BSIZE);
  memset(b->data, 0x6b, BSIZE);
  b->dirty = 1;
  brelse(b);
  uint64 writes = bcache.writes;
  brelse(bread(ROOTDEV, base + LAB6_BUF_SLOTS));
  if (cached(base) || !cached(base + 1) || bcache.writes != writes + 1)
    panic("bio FIFO dirty eviction");
  b = bread(ROOTDEV, base);
  for (int i = 0; i < BSIZE; i++)
    if (b->data[i] != 0x6b)
      panic("bio dirty persistence");
  memcpy(b->data, saved, BSIZE);
  bwrite(b);
  brelse(b);
  printf("BIOTEST hit=1-read FIFO victim=%d dirty-writeback PASS slots=%d\n",
         base, LAB6_BUF_SLOTS);
}
#endif
