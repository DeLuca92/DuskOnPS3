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

/* Never memory: the display copies live in RSX memory, found by this address. */
#define TP3_XFB_PHYS 0x1F000000u
#define GP_RING_SIZE (1u << 20)

static int g_ready;
static volatile int g_draw_done;
static u32 g_presents;
void tp3_gx_trace(u32 n);

static void on_pe_finish(void) { g_draw_done = 1; }

/* The game's display copy source (GXSetDispCopySrc, patches/aurora/0003): Twilight Princess renders
 * a 608x448 EFB and the copy takes that rectangle; the XFB then has that size and the present scales
 * it to the screen. Zero until the game sets it: the size tp3_gx_present is given. */
static u32 g_disp_l, g_disp_t, g_disp_w, g_disp_h;

void tp3_gx_disp_copy_src(u32 left, u32 top, u32 wd, u32 ht)
{
    if (wd != g_disp_w || ht != g_disp_h || left != g_disp_l || top != g_disp_t) {
        tp3_log_c("gx: display copy source (%u, %u) %ux%u", left, top, wd, ht);
    }
    g_disp_l = left;
    g_disp_t = top;
    g_disp_w = wd;
    g_disp_h = ht;
}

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
    /* Host memory gets "physical" addresses on demand (melee_os_shim.c); the program image is
     * mapped first so its static vertex arrays and tables get the low slots. */
    ps3_mem_add_region((void*) 0x10000, 32u << 20);
    if (!gx_rsx_init()) {
        tp3_log_c("gx: melee-ps3 RSX backend failed to start");
        return 0;
    }
    gp_init(gx_rsx_backend(), GP_RING_SIZE);
    ps3_intr_set_handler(PS3_INTR_PE_FINISH, on_pe_finish);
    g_ready = 1;
    /* The GameCube's screen coordinates carry a fixed 342-pixel offset that GXInit announces with
     * GXSetScissorBoxOffset(0, 0) (BP 0x59 = 342 / 2 in X and Y); melee-ps3's backend subtracts it.
     * Aurora's GXInit leaves that call out (it handles the offset itself), so without this every
     * picture landed 342 pixels right and down: the small picture in the screen's corner. */
    put_bp(0x59u << 24 | (342u / 2) << 10 | (342u / 2));
    __GXPipeFlush();
    gp_fifo_sync();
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
    u32 l = 0, t = 0;

    if (g_disp_w != 0 && g_disp_h != 0) {
        l = g_disp_l;
        t = g_disp_t;
        efb_w = g_disp_w;
        efb_h = g_disp_h;
    }
    put_bp(0x49u << 24 | (t & 0x3FF) << 10 | (l & 0x3FF));
    put_bp(0x4Au << 24 | ((efb_h - 1) & 0x3FF) << 10 | ((efb_w - 1) & 0x3FF));
    put_bp(0x4Bu << 24 | (TP3_XFB_PHYS >> 5));
    put_bp(0x4Eu << 24);
    put_bp(0x52u << 24 | 1u << 14 | 1u << 11); /* display copy, then clear the EFB */
    gp_fifo_sync();
    gp_post_present(TP3_XFB_PHYS);
    if (++g_presents % 300 == 0) {
        GxRsxStats st;

        gx_rsx_get_stats(&st);
        tp3_log_c("gx stats at present %u: %u GX draws (%u vertices), %u RSX draws, %u dropped; "
                  "%u vertex / %u fragment programs; %u textures, %u uploads; %u EFB copies, %u XFB copies, "
                  "%u presents; unsupported 0x%x",
                  g_presents, st.draws, st.vertices, st.rsx_draws, st.dropped_draws, st.vertex_programs,
                  st.fragment_programs, st.textures, st.texture_uploads, st.efb_copies, st.xfb_copies, st.presents,
                  st.unsupported);
        if (g_presents == 300) {
            tp3_gx_trace(30);
        }
    }
}

void tp3_gx_stop(void)
{
    if (g_ready) {
        gp_stop();
        g_ready = 0;
    }
}

void tp3_gx_set_overlay(int on) { gx_rsx_set_overlay(on != 0); }

/* For the watchdog: where the GP thread is (melee-ps3's diagnostic block) and the RSX's state. */
#include <stdio.h>
#include "melee/gx/rsxdev.h"
#include "melee/os/diag.h"
void tp3_gx_diag(char* buf, unsigned size)
{
    static const char* waits[] = { "running", "ring data", "a display flip", "an RSX label" };
    char dev[192];
    unsigned w = ps3_diag.gp_wait;

    if (!g_ready) {
        snprintf(buf, size, "gx not started");
        return;
    }
    dev_debug_state(dev, sizeof dev);
    snprintf(buf, size, "GP %s%s, at %s, op 0x%02x, draw %u; %s", w < 4 ? "waits for " : "state ",
             w < 4 ? waits[w] : "?", ps3_diag.gp_site ? ps3_diag.gp_site : "-", ps3_diag.gp_op & 0xFF,
             ps3_diag.gp_draw, dev);
}
