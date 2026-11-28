/* DuskOnPS3's glue between Aurora's GX FIFO and melee-ps3's GP decoder and RSX backend
 * (docs/M2_PLAN.md, steps 3-4):
 *   tp3_gx_init     region map for the GP's "physical" addresses, melee-ps3's RSX device and GP thread
 *   tp3_gx_submit   at Aurora's FIFO drain: the bytes as they are into the GP ring, then wait for them
 *   tp3_gx_present  at frame end: a display copy of the EFB (with its clear) and its present; Aurora's
 *                   GXCopyDisp writes nothing, as desktop Aurora presents the EFB itself
 * GPL-2.0 (DuskOnPS3, calling melee-ps3's interfaces). */
#include <stdlib.h>
#include <string.h>

#include <dolphin/types.h>
#include <gx_pipe.h>

#include "melee/gx/backend.h"
#include "melee/gx/fifo.h"
#include "melee/gx/gp.h"
#include "melee/os/intr.h"
#include "melee/os/mem.h"

void tp3_log_c(const char* fmt, ...);
uint64_t __ps3tc_heap_capacity(void) __attribute__((weak));

/* Never memory: the display copies live in RSX memory, found by this address. */
#define TP3_XFB_PHYS 0x1F000000u
#define GP_RING_SIZE (1u << 20)

static int g_ready;
static volatile int g_draw_done;

static void on_pe_finish(void) { g_draw_done = 1; }

static void put_bp(u32 v)
{
    u8* p = __GXPipeBegin();

    __GXPipeSt8(p, 0x61);
    __GXPipeSt32(p + 1, v); /* host order is big-endian on the PS3, as the GP reads it */
    __GXPipeEnd(p + 5);
}

int tp3_gx_init(void)
{
    if (g_ready) {
        return 1;
    }
    /* The malloc arena: one mapping around the first heap block. Covering 160 MiB on each side of
     * it costs nothing (addresses only) and holds the whole arena wherever the block falls in it. */
    {
        void* probe = malloc(64);
        uintptr_t at = (uintptr_t) probe;
        uint64_t cap = __ps3tc_heap_capacity ? __ps3tc_heap_capacity() : (160u << 20);
        uintptr_t span = (uintptr_t) (cap + (1u << 20));
        uintptr_t lo = at > span ? (at - span) & ~(uintptr_t) 0xFFFF : 0x10000;

        free(probe);
        if (!ps3_mem_add_region((void*) lo, (u32) (2 * span))) {
            tp3_log_c("gx: could not map the malloc arena");
        }
    }
    /* The program image (static vertex arrays and tables live in .data/.rodata). */
    if (!ps3_mem_add_region((void*) 0x10000, 64u << 20)) {
        tp3_log_c("gx: could not map the program image");
    }
    if (!gx_rsx_init()) {
        tp3_log_c("gx: melee-ps3 RSX backend failed to start");
        return 0;
    }
    gp_init(gx_rsx_backend(), GP_RING_SIZE);
    ps3_intr_set_handler(PS3_INTR_PE_FINISH, on_pe_finish);
    g_ready = 1;
    tp3_log_c("gx: melee-ps3 GP decoder and RSX backend running");
    return 1;
}

int tp3_gx_ready(void) { return g_ready; }

int tp3_gx_submit(const u8* data, u32 size)
{
    int done;

    if (!g_ready) {
        return 0;
    }
    while (size != 0) {
        u32 n = size < GX_PIPE_CMD_MAX ? size : GX_PIPE_CMD_MAX;
        u8* p = __GXPipeBegin();

        memcpy(p, data, n);
        __GXPipeEnd(p + n);
        data += n;
        size -= n;
    }
    gp_fifo_sync();
    done = g_draw_done;
    g_draw_done = 0;
    return done;
}

void tp3_gx_set_clear_color(u32 rgb)
{
    if (!g_ready) {
        return;
    }
    put_bp(0x4Fu << 24 | 0xFF00 | ((rgb >> 16) & 0xFF));        /* A, R */
    put_bp(0x50u << 24 | ((rgb >> 8) & 0xFF) << 8 | (rgb & 0xFF)); /* G, B */
}

void tp3_gx_present(u32 efb_w, u32 efb_h)
{
    if (!g_ready) {
        return;
    }
    put_bp(0x49u << 24);
    put_bp(0x4Au << 24 | ((efb_h - 1) & 0x3FF) << 10 | ((efb_w - 1) & 0x3FF));
    put_bp(0x4Bu << 24 | (TP3_XFB_PHYS >> 5));
    put_bp(0x4Eu << 24);
    put_bp(0x52u << 24 | 1u << 14 | 1u << 11); /* display copy, then clear the EFB */
    gp_fifo_sync();
    gp_post_present(TP3_XFB_PHYS);
}

void tp3_gx_stop(void)
{
    if (g_ready) {
        gp_stop();
        g_ready = 0;
    }
}

void tp3_gx_set_overlay(int on) { gx_rsx_set_overlay(on != 0); }
