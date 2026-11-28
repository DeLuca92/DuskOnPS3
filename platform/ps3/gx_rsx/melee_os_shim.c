/* The ps3/os services melee-ps3's GX code calls (platform/ps3/gx_rsx/melee/os/*.h), implemented for
 * DuskOnPS3. In melee-ps3 these belong to its own GameCube SDK layer (interrupt emulation, a UDP
 * log, memory-region tracking); DuskOnPS3 runs Aurora's SDK layer instead, so:
 *   diag      the shared diagnostic block exists; nothing reads it but the GX code itself
 *   log       ps3_log goes to the run log (/dev_hdd0/tmp/duskonps3.log)
 *   sync      PsMutex/PsCond/threads on pthreads (PS3DK's pthread shim)
 *   memory    "physical" addresses: registered host regions packed below PS3_PHYS_LIMIT (512 MiB),
 *             because the GP packs texture/TLUT/copy addresses as 24-bit counts of 32-byte units;
 *             write stamps per 4 KiB page for the GP's caches
 *   intr      PE token/finish "interrupts" become calls the Aurora glue registers
 * GPL-2.0 (DuskOnPS3, with melee-ps3's interfaces). */
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "melee/os/diag.h"
#include "melee/os/intr.h"
#include "melee/os/mem.h"
#include "melee/os/sync.h"
#include "melee/os/udplog.h"

void tp3_log_c(const char* fmt, ...); /* runtime/log.cpp */

Ps3Diag ps3_diag;

/* --- log --- */
void ps3_log_init(void) {}
void ps3_log(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    tp3_log_c("gx: %s", buf);
}
void ps3_log_text(const char* text, int len) { tp3_log_c("gx: %.*s", len, text); }

/* --- sync: the opaque storage holds a pthread object, created on first use --- */
_Static_assert(sizeof(((PsMutex*)0)->storage) >= sizeof(pthread_mutex_t), "PsMutex storage");
_Static_assert(sizeof(((PsCond*)0)->storage) >= sizeof(pthread_cond_t), "PsCond storage");
static pthread_mutex_t g_init_lock = PTHREAD_MUTEX_INITIALIZER;

static pthread_mutex_t* mtx(PsMutex* m) {
    if (!m->state) {
        pthread_mutex_lock(&g_init_lock);
        if (!m->state) {
            pthread_mutex_init((pthread_mutex_t*)m->storage, NULL);
            __sync_synchronize();
            m->state = 1;
        }
        pthread_mutex_unlock(&g_init_lock);
    }
    return (pthread_mutex_t*)m->storage;
}
static pthread_cond_t* cnd(PsCond* c) {
    if (!c->state) {
        pthread_mutex_lock(&g_init_lock);
        if (!c->state) {
            pthread_cond_init((pthread_cond_t*)c->storage, NULL);
            __sync_synchronize();
            c->state = 1;
        }
        pthread_mutex_unlock(&g_init_lock);
    }
    return (pthread_cond_t*)c->storage;
}
void ps_mutex_lock(PsMutex* m) { pthread_mutex_lock(mtx(m)); }
void ps_mutex_unlock(PsMutex* m) { pthread_mutex_unlock(mtx(m)); }
void ps_cond_wait(PsCond* c, PsMutex* m) { pthread_cond_wait(cnd(c), mtx(m)); }
void ps_cond_timedwait(PsCond* c, PsMutex* m, unsigned long long usec) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    unsigned long long ns = (unsigned long long)ts.tv_nsec + (usec % 1000000ull) * 1000ull;
    ts.tv_sec += (time_t)(usec / 1000000ull + ns / 1000000000ull);
    ts.tv_nsec = (long)(ns % 1000000000ull);
    pthread_cond_timedwait(cnd(c), mtx(m), &ts);
}
void ps_cond_signal(PsCond* c) { pthread_cond_signal(cnd(c)); }
void ps_cond_broadcast(PsCond* c) { pthread_cond_broadcast(cnd(c)); }

struct start_args {
    void (*fn)(void*);
    void* arg;
    const char* name;
};
static __thread const char* t_name = "game";
static void* thread_entry(void* p) {
    struct start_args a = *(struct start_args*)p;
    free(p);
    t_name = a.name;
    a.fn(a.arg);
    return NULL;
}
int ps_thread_start(void (*fn)(void* arg), void* arg, const char* name) {
    struct start_args* a = malloc(sizeof *a);
    if (!a) return -1;
    a->fn = fn;
    a->arg = arg;
    a->name = name;
    pthread_t t;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    const int rc = pthread_create(&t, &attr, thread_entry, a);
    pthread_attr_destroy(&attr);
    if (rc != 0) free(a);
    return rc;
}
const char* ps_thread_name(void) { return t_name; }
int ps_thread_set_priority(int priority) {
    (void)priority;
    return 0;
}

/* --- memory: host regions mapped to a compact "physical" space --- */
#define MAX_REGIONS 8
struct region {
    uintptr_t base;
    uint32_t size, phys;
};
static struct region g_regions[MAX_REGIONS];
static int g_region_count;
static uint32_t g_phys_next = 0x1000; /* 0 stays invalid */

bool ps3_mem_add_region(void* base, u32 size) {
    if (g_region_count == MAX_REGIONS || (uint64_t)g_phys_next + size > PS3_PHYS_LIMIT) return false;
    g_regions[g_region_count].base = (uintptr_t)base;
    g_regions[g_region_count].size = size;
    g_regions[g_region_count].phys = g_phys_next;
    g_region_count++;
    g_phys_next = (g_phys_next + size + 0xFFFFu) & ~0xFFFFu;
    tp3_log_c("gx memory: region %p + %u KiB -> physical 0x%08x", base, size >> 10,
              g_regions[g_region_count - 1].phys);
    return true;
}

/* Host pointer -> "physical" address (0 when outside every region). */
u32 tp3_gp_ptr_to_phys(void* p) {
    const uintptr_t a = (uintptr_t)p;
    for (int i = 0; i < g_region_count; i++)
        if (a >= g_regions[i].base && a - g_regions[i].base < g_regions[i].size)
            return g_regions[i].phys + (uint32_t)(a - g_regions[i].base);
    return 0;
}

/* "Physical" address -> host pointer (NULL when unmapped). */
void* tp3_gp_phys_to_ptr(u32 phys) {
    for (int i = 0; i < g_region_count; i++)
        if (phys >= g_regions[i].phys && phys - g_regions[i].phys < g_regions[i].size)
            return (void*)(g_regions[i].base + (phys - g_regions[i].phys));
    return NULL;
}

static volatile u16 g_mmio[0x4000];
volatile u16* ps3_mmio16(u32 paddr) { return &g_mmio[(paddr >> 1) & 0x3FFF]; }

/* Write stamps per 4 KiB physical page (512 MiB / 4 KiB = 128 Ki pages). */
#define PAGE_SHIFT 12
static u32 g_page_stamp[PS3_PHYS_LIMIT >> PAGE_SHIFT];
static volatile u32 g_stamp = 1;

void ps3_mem_written(const void* p, u32 size) {
    const u32 phys = tp3_gp_ptr_to_phys((void*)p);
    if (!phys || !size) return;
    const u32 s = __sync_add_and_fetch(&g_stamp, 1);
    for (u32 page = phys >> PAGE_SHIFT; page <= (phys + size - 1) >> PAGE_SHIFT; page++)
        g_page_stamp[page] = s;
}
u32 ps3_mem_stamp(void) { return g_stamp; }
bool ps3_mem_written_since(u32 paddr, u32 size, u32 stamp) {
    if (!size) return false;
    for (u32 page = paddr >> PAGE_SHIFT; page <= (paddr + size - 1) >> PAGE_SHIFT; page++)
        if ((page << PAGE_SHIFT) < PS3_PHYS_LIMIT && g_page_stamp[page] > stamp) return true;
    return false;
}

/* --- interrupts: the GP raises PE token/finish; the Aurora glue decides what they mean --- */
static Ps3IntrHandler g_handlers[PS3_INTR_COUNT];
void ps3_intr_init(void) {}
void ps3_intr_set_handler(int source, Ps3IntrHandler handler) {
    if (source >= 0 && source < PS3_INTR_COUNT) g_handlers[source] = handler;
}
void ps3_intr_raise(int source) {
    if (source >= 0 && source < PS3_INTR_COUNT && g_handlers[source]) g_handlers[source]();
}
void ps3_intr_alarms_ran(void) {}
