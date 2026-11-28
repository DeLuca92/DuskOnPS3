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

/* Thread stacks. std::thread (libstdc++) creates every thread with default attributes, which on the
 * PS3 means a 64 KiB stack (PS3DK docs/sdk/pthreads.md); desktop threads get 8 MiB, and Dusklight's
 * loader, decompression, DVD and audio threads were written for that. pthread_create is wrapped at
 * link time (-Wl,--wrap=pthread_create): a thread created without an explicit stack size gets
 * 512 KiB. Stacks come from the process's user memory outside the malloc arena (about 33 MiB with
 * the 180 MiB arena), enough for the twenty-odd threads the game starts. */
#include <pthread.h>

#define TP3_DEFAULT_STACK (512u * 1024u)

int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg);

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg) {
    if (attr) {
        size_t size = 0;
        if (pthread_attr_getstacksize(attr, &size) == 0 && size >= TP3_DEFAULT_STACK)
            return __real_pthread_create(thread, attr, start, arg);
    }
    pthread_attr_t own;
    pthread_attr_init(&own);
    if (attr) {
        int detach = PTHREAD_CREATE_JOINABLE;
        if (pthread_attr_getdetachstate(attr, &detach) == 0) pthread_attr_setdetachstate(&own, detach);
    }
    pthread_attr_setstacksize(&own, TP3_DEFAULT_STACK);
    const int rc = __real_pthread_create(thread, &own, start, arg);
    pthread_attr_destroy(&own);
    return rc;
}
