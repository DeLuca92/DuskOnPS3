/* C library functions the PS3 newlib build leaves out but its headers declare.
 * flockfile/funlockfile: newlib's own definitions (libc/stdio/flockfile.c), built from the lock
 * macros the same libc uses internally (sys/stdio.h); fmt's print(FILE*) path takes the stream
 * lock through them (as in DuskOnVita's compat/newlib_gaps.c, MIT).
 * pread: positioned read for Borealis' random-access files. lv2 has no pread syscall in newlib;
 * this seeks and reads under no lock, which is enough for Borealis' single-reader use. */
#include <stdio.h>
#include <sys/stdio.h>
#include <sys/types.h>
#include <unistd.h>

void flockfile(FILE *fp) { _flockfile(fp); }
void funlockfile(FILE *fp) { _funlockfile(fp); }

ssize_t pread(int fd, void *buf, size_t count, off_t offset) {
    const off_t here = lseek(fd, 0, SEEK_CUR);
    if (lseek(fd, offset, SEEK_SET) < 0) return -1;
    const ssize_t n = read(fd, buf, count);
    if (here >= 0) lseek(fd, here, SEEK_SET);
    return n;
}
