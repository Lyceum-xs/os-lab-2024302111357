#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "kernel/fs.h"
#include "kernel/elf.h"
#include "kernel/param.h"
#include "user/user.h"

static char data[1024], got[1024];

static void check(int ok, const char *what)
{
  if (!ok) {
    printf("FSTEST FAIL %s\n", what);
    exit(1);
  }
}

static void reap(int pid)
{
  int status = -1;
  check(wait(&status) == pid && status == 0, "child exit");
}

static void regular(void)
{
  int fd = open("fst-file", O_CREATE | O_RDWR | O_TRUNC);
  check(fd >= 0, "create");
  check(write(fd, "abcdefgh", 8) == 8, "write");
  struct stat st;
  check(fstat(fd, &st) == 0 && st.type == T_FILE && st.size == 8 && st.nlink == 1,
        "initial metadata");
  close(fd);
  check(link("fst-file", "fst-link") == 0, "hard link");
  check(link("fst-file", "fst-link") == -1 && link("fst-file", "missing/x") == -1,
        "link rollback");
  fd = open("fst-link", O_RDWR);
  check(fd >= 0 && fstat(fd, &st) == 0 && st.nlink == 2, "linked metadata");
  check(unlink("fst-file") == 0 && unlink("fst-link") == 0, "unlink open file");
  check(open("fst-link", O_RDONLY) == -1 && fstat(fd, &st) == 0 && st.nlink == 0,
        "unlinked inode remains open");
  check(read(fd, got, 8) == 8 && !memcmp(got, "abcdefgh", 8), "read unlinked");
  check(write(fd, "tail", 4) == 4 && fstat(fd, &st) == 0 && st.size == 12,
        "write unlinked");
  check(close(fd) == 0 && close(fd) == -1, "last close");
  printf("FSTEST metadata link delayed-unlink PASS\n");
}

static void largefile(int blocks)
{
  int fd = open("fst-large", O_CREATE | O_RDWR | O_TRUNC);
  check(fd >= 0, "large create");
  for (int block = 0; block < blocks; block++) {
    for (int i = 0; i < sizeof(data); i++)
      data[i] = (char)(block * 7 + i);
    check(write(fd, data, sizeof(data)) == sizeof(data), "large write");
  }
  struct stat st;
  check(fstat(fd, &st) == 0 && st.size == blocks * sizeof(data), "large size");
  if (blocks == MAXFILE)
    check(write(fd, data, 1) == -1, "maximum file size");
  close(fd);
  fd = open("fst-large", O_RDONLY);
  check(fd >= 0, "large reopen");
  for (int block = 0; block < blocks; block++) {
    check(read(fd, got, sizeof(got)) == sizeof(got), "large read");
    for (int i = 0; i < sizeof(got); i++)
      check(got[i] == (char)(block * 7 + i), "large contents");
  }
  check(read(fd, got, 1) == 0, "EOF");
  close(fd);
  fd = open("fst-large", O_WRONLY | O_TRUNC);
  check(fd >= 0 && fstat(fd, &st) == 0 && st.size == 0, "truncate indirect blocks");
  close(fd);
  check(unlink("fst-large") == 0, "large cleanup");
  printf("FSTEST largefile PASS blocks=%d\n", blocks);
}

static void directories(void)
{
  check(mkdir("fst-dir") == 0 && mkdir("fst-dir/sub") == 0, "nested mkdir");
  check(link("fst-dir", "fst-dir-link") == -1, "directory hardlink rejected");
  check(open("fst-dir", O_RDWR) == -1 && unlink("fst-dir") == -1, "directory protection");
  check(chdir("fst-dir/sub") == 0, "chdir nested");
  int fd = open("../item", O_CREATE | O_RDWR);
  check(fd >= 0 && write(fd, "path", 4) == 4, "relative parent");
  close(fd);
  check(unlink(".") == -1 && unlink("..") == -1, "special directory entries");
  int pid = fork();
  check(pid >= 0, "cwd fork");
  if (!pid) {
    fd = open("../item", O_RDONLY);
    check(fd >= 0 && read(fd, got, 4) == 4 && !memcmp(got, "path", 4), "cwd inherited");
    close(fd);
    check(chdir("/") == 0, "child chdir");
    exit(0);
  }
  reap(pid);
  fd = open("../item", O_RDONLY);
  check(fd >= 0, "parent cwd unchanged");
  close(fd);
  check(chdir("/") == 0 && unlink("fst-dir/sub") == 0 &&
        unlink("fst-dir/item") == 0 && unlink("fst-dir") == 0, "directory cleanup");
  check(mkdir("fst-gone") == 0 && chdir("fst-gone") == 0 && unlink("/fst-gone") == 0,
        "unlink current directory");
  check(open("orphan", O_CREATE | O_RDWR) == -1 && mkdir("orphan") == -1 &&
        link("/hi", "orphan") == -1, "no creation in deleted directory");
  check(chdir("/") == 0, "release deleted cwd");
  printf("FSTEST directories cwd inheritance PASS\n");
}

static void descriptors(void)
{
  int fd = open("fst-fd", O_CREATE | O_RDWR | O_TRUNC);
  check(fd == 3 && write(fd, "abcdefgh", 8) == 8, "descriptor create");
  close(fd);
  fd = open("fst-fd", O_RDONLY);
  int alias = dup(fd);
  check(alias >= 0 && read(alias, got, 2) == 2 && !memcmp(got, "ab", 2), "dup read");
  check(read(fd, got, 2) == 2 && !memcmp(got, "cd", 2), "shared offset");
  close(alias);
  int pid = fork();
  check(pid >= 0, "descriptor fork");
  if (!pid) {
    char *args[] = {"fstest", "fdchild", 0};
    exec("/fstest", args);
    exit(1);
  }
  reap(pid);
  check(read(fd, got, 2) == 2 && !memcmp(got, "gh", 2), "fork exec shared offset");
  close(fd);
  int fds[NOFILE], n = 0;
  while (n < NOFILE && (fds[n] = open("fst-fd", O_RDONLY)) >= 0)
    n++;
  check(n == NOFILE - 3 && dup(0) == -1, "descriptor limit");
  check(open("fst-fd", O_WRONLY | O_TRUNC) == -1, "failed open must not truncate");
  for (int i = 0; i < n; i++)
    close(fds[i]);
  fd = open("fst-fd", O_RDONLY);
  struct stat st;
  check(fd >= 0 && fstat(fd, &st) == 0 && st.size == 8, "failed truncate preserved data");
  close(fd);
  check(unlink("fst-fd") == 0, "descriptor cleanup");
  check(dup(-1) == -1 && read(-1, got, 1) == -1 && write(0, got, 1) == -1,
        "bad descriptors");
  check(open("", O_RDONLY) == -1 && open("/", O_WRONLY) == -1, "bad open");
  check(crash_at(-1) == -1 && crash_at(6) == -1, "bad crash selectors");
  printf("FSTEST descriptors dup fork exec limits PASS\n");
}

static void rejected_elf(struct elfhdr *elf, struct proghdr *ph)
{
  int fd = open("fst-badelf", O_CREATE | O_WRONLY | O_TRUNC);
  check(fd >= 0 && write(fd, elf, sizeof(*elf)) == sizeof(*elf) &&
        write(fd, ph, sizeof(*ph)) == sizeof(*ph), "invalid ELF fixture");
  close(fd);
  char *args[] = {"fst-badelf", 0};
  check(exec("fst-badelf", args) == -1, "malformed ELF rejected");
  check(unlink("fst-badelf") == 0, "ELF cleanup");
}

static void executables(void)
{
  struct elfhdr elf;
  struct proghdr ph;
  memset(&elf, 0, sizeof(elf));
  memset(&ph, 0, sizeof(ph));
  rejected_elf(&elf, &ph);
  elf.magic = ELF_MAGIC;
  elf.elf[0] = 2; elf.elf[1] = 1; elf.elf[2] = 1;
  elf.type = 2; elf.machine = 243; elf.version = 1;
  elf.ehsize = sizeof(elf); elf.phentsize = sizeof(ph); elf.phnum = 1;
  elf.phoff = (uint64)-1;
  rejected_elf(&elf, &ph);
  elf.phoff = sizeof(elf);
  ph.type = ELF_PROG_LOAD; ph.flags = ELF_PROG_FLAG_READ | ELF_PROG_FLAG_EXEC;
  ph.memsz = (uint64)-1;
  rejected_elf(&elf, &ph);
  ph.memsz = 4096; ph.filesz = 1; ph.off = 10000;
  rejected_elf(&elf, &ph);
  ph.off = 0; ph.flags |= ELF_PROG_FLAG_WRITE;
  rejected_elf(&elf, &ph);
  ph.flags &= ~ELF_PROG_FLAG_WRITE; ph.filesz = 0; elf.entry = 8192;
  rejected_elf(&elf, &ph);
  check(exec("/", 0) == -1, "directory exec rejected");
  int src = open("/hi", O_RDONLY), dst = open("fst-copy", O_CREATE | O_WRONLY | O_TRUNC);
  check(src >= 0 && dst >= 0, "disk executable copy");
  int n;
  while ((n = read(src, data, sizeof(data))) > 0)
    check(write(dst, data, n) == n, "copy executable data");
  check(n == 0, "copy executable EOF");
  close(src); close(dst);
  int pid = fork();
  check(pid >= 0, "copied exec fork");
  if (!pid) {
    char *args[] = {"fst-copy", 0};
    exec("fst-copy", args);
    exit(1);
  }
  reap(pid);
  check(unlink("fst-copy") == 0 && sync() == 0, "copied exec cleanup");
  printf("FSTEST ELF validation and copied-disk-exec PASS\n");
}

static void diskfull(void)
{
  int files = 0, total = 0, exhausted = 0;
  for (int i = 0; i < 8 && !exhausted; i++) {
    char name[] = "fst-full0";
    name[8] += i;
    int fd = open(name, O_CREATE | O_RDWR | O_TRUNC);
    check(fd >= 0, "disk-full fixture");
    files++;
    int blocks = 0;
    for (; blocks < MAXFILE; blocks++) {
      int n = write(fd, data, sizeof(data));
      if (n < 0) {
        exhausted = 1;
        break;
      }
      check(n == sizeof(data), "disk-full write count");
      total++;
    }
    struct stat st;
    check(fstat(fd, &st) == 0 && st.size == blocks * sizeof(data), "disk-full inode size");
    close(fd);
  }
  check(exhausted && total > MAXFILE, "disk space exhausted");
  for (int i = 0; i < files; i++) {
    char name[] = "fst-full0";
    name[8] += i;
    check(unlink(name) == 0, "disk-full reclaim");
  }
  printf("FSTEST disk-full reclaim PASS blocks=%d\n", total);
}

int main(int argc, char **argv)
{
  if (argc == 2 && !strcmp(argv[1], "fdchild")) {
    check(read(3, got, 2) == 2 && !memcmp(got, "ef", 2), "fd survives exec");
    exit(0);
  }
  regular();
  largefile(16);
  largefile(MAXFILE);
  directories();
  descriptors();
  executables();
  diskfull();
  printf("FSTEST all PASS\n");
  exit(0);
}
