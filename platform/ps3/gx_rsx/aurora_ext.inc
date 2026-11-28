/* DuskOnPS3: Aurora's FIFO extension commands for melee-ps3's GP decoder (included by gx/gp.c).
 *
 * Aurora (Dusklight's GameCube SDK layer) writes a GameCube-format FIFO, except where a desktop port
 * has no physical memory to point registers at: there it writes opcode GX_AURORA (0x50), a u16
 * sub-command and a payload with host pointers (payload table in docs/M2_PLAN.md). This turns each
 * into the register state the GP decoder and melee-ps3's backend expect:
 *   - host pointers become "physical" addresses through DuskOnPS3's region map (melee_os_shim.c);
 *   - texture objects fill the image address register Aurora leaves empty;
 *   - TLUT loads are run here, with the address and the size in 32-byte lines the hardware uses
 *     (Aurora's BP 0x65 carries entries - 1, and its address comes after it);
 *   - texture copies get the format bits in BP 0x52 that GXSetTexCopyDst would have set (Aurora keeps
 *     the format in its extension command only); depth copies switch the PE format for the copy;
 *   - sized and indexed draws become ordinary draws.
 * GPL-2.0 (DuskOnPS3, inside melee-ps3's decoder). */

#include <stdlib.h>


void tp3_log_c(const char* fmt, ...);
void tp3_gx_offscreen_begin(u32 w, u32 h);
void tp3_gx_offscreen_end(void);

#define AURORA_OP 0x50

/* The format bits of BP 0x52 for a texture copy, from the last LOAD_COPY_DST (as GXSetTexCopyDst). */
static u32 aurora_copy_bits;
static bool aurora_copy_z;
static u32 aurora_logged; /* one bit per kind of note written to the log */

static void aurora_note(u32 bit, const char* what, u32 value)
{
    if (!(aurora_logged & bit)) {
        aurora_logged |= bit;
        tp3_log_c("gx: Aurora %s (0x%x); further ones not logged", what, value);
    }
}

static inline u32 be64_low(const u8* p)
{
    /* Host pointers are 32-bit on the PS3; Aurora writes them as u64. */
    return be32(p + 4);
}

static u32 aurora_phys(u32 ptr, const char* what)
{
    u32 phys;

    if (ptr == 0) {
        return 0;
    }
    phys = OSCachedToPhysical((void*) (uintptr_t) ptr); /* tp3_gp_ptr_to_phys */
    if (phys == 0) {
        stats.bad_addresses++;
        aurora_note(1u << 0, what, ptr);
    }
    return phys;
}

/* Dusklight names some EFB copy textures by small numbers instead of memory (m_Do_graphic.cpp's blur
 * and depth-of-field passes: GXCopyTex((void*) 0..3 or 100) and GXInitTexObj with the same number);
 * Aurora keys copies by that value. Below the program image (0x10000) nothing is memory, so those
 * values get their own 1 MiB each in physical slot 30 (never mapped to host memory, melee_os_shim.c):
 * before, 0 meant "no address" and 1, 2, 3 all landed on one 32-byte unit, so each pass overwrote the
 * other's texture. */
#define AURORA_COPY_ID_BASE 0x1E000000u

static u32 aurora_tex_phys(u32 ptr, const char* what)
{
    if (ptr < 0x10000) {
        return AURORA_COPY_ID_BASE + (ptr < 15 ? ptr : 15) * 0x100000u;
    }
    return aurora_phys(ptr, what);
}

static void aurora_bp(u32 reg, u32 value)
{
    Gens g;

    gens_load(&g);
    bp_store(&g, (reg << 24) | (value & 0xFFFFFF));
    gens_store(&g);
}

static void aurora_copy_dst(u32 fmt, bool mipmap)
{
    u32 pe = fmt & 0xF, bits = 0;

    if (fmt == 0x13 /* GX_TF_Z16 */) {
        pe = 0xB;
    }
    switch (fmt) {
    case 0x0: /* GX_TF_I4 */
    case 0x1: /* GX_TF_I8 */
    case 0x2: /* GX_TF_IA4 */
    case 0x3: /* GX_TF_IA8 */
    case 0x26: /* GX_CTF_YUVA8 */
        bits |= 3u << 15;
        break;
    default:
        bits |= 2u << 15;
        break;
    }
    bits |= ((pe >> 3) & 1) << 3;
    bits |= (pe & 7) << 4;
    bits |= (mipmap ? 1u : 0u) << 9;
    aurora_copy_bits = bits;
    aurora_copy_z = (fmt & 0x10) != 0; /* _GX_TF_ZTF */
}

/* BP 0x52 as GXCopyTex would have written it: Aurora's value plus the destination format. */
static u32 aurora_copy_value(u32 v)
{
    if ((v >> 14) & 1) {
        return v; /* display copy (DuskOnPS3's own, gx_glue.c) */
    }
    return (v & ~((3u << 15) | (1u << 3) | (7u << 4) | (1u << 9))) | aurora_copy_bits;
}

/* Scratch for indexed draws expanded into plain vertex runs. */
static u8* aurora_expand;
static u32 aurora_expand_size;

static u8* aurora_scratch(u32 size)
{
    if (size > aurora_expand_size) {
        free(aurora_expand);
        aurora_expand = malloc(size);
        aurora_expand_size = aurora_expand != NULL ? size : 0;
    }
    return aurora_expand;
}

/* One extension command, after its opcode byte. False when the stream ended inside it. */
static bool aurora_command(Src* s)
{
    const u8* p;
    u32 sub;

    if ((p = take(s, 2)) == NULL) {
        return false;
    }
    sub = be16(p);
    if ((sub & 0xFFF0) == 0x0010) { /* LOAD_ARRAYBASE + CP array index */
        u32 idx = sub & 0xF, ptr, size, le;
        Gens g;

        if ((p = take(s, 13)) == NULL) {
            return false;
        }
        ptr = be64_low(p);
        size = be32(p + 8);
        le = p[12];
        (void) size;
        if (le) {
            aurora_note(1u << 1, "little-endian vertex array", idx);
        }
        gens_load(&g);
        cp_write(&g, CP_ARRAY_BASE + idx, aurora_phys(ptr, "vertex array outside the mapped regions"));
        gens_store(&g);
        return true;
    }
    switch (sub) {
    case 0x0001: /* LOAD_VIEWPORT_RENDER: Aurora's render scaling; the XF viewport is used */
        return take(s, 24) != NULL;
    case 0x0002: /* LOAD_SCISSOR_RENDER: idem with the BP scissor */
        return take(s, 16) != NULL;
    case 0x0003: /* LOAD_PROJECTION_FULL */
        aurora_note(1u << 2, "full projection matrix (not applied yet)", 0);
        return take(s, 64) != NULL;
    case 0x0020: /* DEBUG_GROUP_PUSH */
    case 0x0022: { /* DEBUG_MARKER_INSERT */
        u32 len;

        if ((p = take(s, 2)) == NULL) {
            return false;
        }
        len = be16(p);
        return len == 0 || take(s, len) != NULL;
    }
    case 0x0021: /* DEBUG_GROUP_POP */
        return true;
    case 0x0030: { /* LOAD_TEXOBJ: id, ptr, w, h, fmt, tlut, mips, object id, data version */
        u32 id, ptr, phys, reg;

        if ((p = take(s, 34)) == NULL) {
            return false;
        }
        id = p[0] & 7;
        ptr = be64_low(p + 1);
        phys = aurora_tex_phys(ptr, "texture outside the mapped regions");
        reg = id < 4 ? 0x94 + id : 0xB4 + (id - 4); /* TX_SETIMAGE3 for the map */
        aurora_bp(reg, phys >> 5);
        return true;
    }
    case 0x0031: { /* LOAD_TLUT: index, ptr, format, entries, object id, data version */
        u32 idx, ptr, entries;

        if ((p = take(s, 23)) == NULL) {
            return false;
        }
        idx = p[0];
        ptr = be64_low(p + 1);
        entries = be16(p + 13);
        aurora_bp(0x64, aurora_phys(ptr, "TLUT outside the mapped regions") >> 5);
        aurora_bp(BP_LOAD_TLUT1, (idx & 0x3FF) | (((entries + 15) / 16) & 0x7FF) << 10);
        if (backend->tlut_load != NULL) {
            ps3_diag.gp_site = "TLUT load";
            backend->tlut_load(&state);
        }
        return true;
    }
    case 0x0032: /* DESTROY_TEXOBJ */
    case 0x0033: /* DESTROY_TLUT */
        return take(s, 4) != NULL;
    case 0x0034: /* DESTROY_COPY_TEX */
        return take(s, 8) != NULL;
    case 0x0035: { /* LOAD_COPY_SRC: left, top, width, height */
        u32 l, t, w, h;

        if ((p = take(s, 16)) == NULL) {
            return false;
        }
        l = be32(p);
        t = be32(p + 4);
        w = be32(p + 8);
        h = be32(p + 12);
        aurora_bp(0x49, (l & 0x3FF) | (t & 0x3FF) << 10);
        aurora_bp(0x4A, ((w - 1) & 0x3FF) | ((h - 1) & 0x3FF) << 10);
        return true;
    }
    case 0x0036: /* LOAD_COPY_DST: width, height, format, mipmap */
        if ((p = take(s, 13)) == NULL) {
            return false;
        }
        aurora_copy_dst(be32(p + 8), p[12] != 0);
        return true;
    case 0x0037: /* LOAD_COPY_DEST: ptr (the BP 0x52 copy follows) */
        if ((p = take(s, 8)) == NULL) {
            return false;
        }
        aurora_bp(0x4B, aurora_tex_phys(be64_low(p), "copy destination outside the mapped regions") >> 5);
        return true;
    case 0x0038: /* REQUEST_DEPTH_SNAPSHOT: GXPeekZ reads nothing yet */
        return true;
    case 0x0039: /* BEGIN_OFFSCREEN: width, height (backend.c: a second EFB target) */
        if ((p = take(s, 8)) == NULL) {
            return false;
        }
        tp3_gx_offscreen_begin(be32(p), be32(p + 4));
        return true;
    case 0x003A: /* END_OFFSCREEN: back to the main EFB, as it was */
        tp3_gx_offscreen_end();
        return true;
    case 0x0040: { /* DRAW_SIZED: draw opcode, byte length, vertex data */
        u32 op, len, size, count;
        int vat;

        if ((p = take(s, 5)) == NULL) {
            return false;
        }
        op = p[0];
        len = be32(p + 1);
        vat = op & 7;
        size = gp_vertex_size(&state, vat);
        if (len == 0) {
            return true;
        }
        if ((p = take(s, len)) == NULL) {
            return false;
        }
        if (size == 0 || len % size != 0) {
            aurora_note(1u << 4, "sized draw that is not whole vertices", len);
            return true;
        }
        count = len / size;
        stats.draws++;
        stats.vertices += count;
        ps3_diag.gp_site = "draw";
        backend->draw(&state, (op >> 3) & 7, vat, count, p);
        return true;
    }
    case 0x0041: { /* DRAW_INDEXED: opcode, u16 vertices, u32 indices, host-endian u16 indices, vertices */
        u32 op, nv, ni, size, i;
        u16* idx;
        u8* out;
        int vat;

        if ((p = take(s, 7)) == NULL) {
            return false;
        }
        op = p[0];
        nv = be16(p + 1);
        ni = be32(p + 3);
        vat = op & 7;
        size = gp_vertex_size(&state, vat);
        if (ni == 0) {
            return nv == 0 || (size != 0 && take(s, nv * size) != NULL);
        }
        /* take() pointers last until the next take: keep the indices first. */
        if ((p = take(s, ni * 2)) == NULL) {
            return false;
        }
        out = aurora_scratch(ni * 2 + ni * (size ? size : 1));
        if (out == NULL) {
            return take(s, nv * size) != NULL;
        }
        idx = (u16*) out;
        memcpy(idx, p, ni * 2);
        if (size == 0 || (p = take(s, nv * size)) == NULL) {
            return size == 0;
        }
        out += ni * 2;
        for (i = 0; i < ni; i++) {
            u32 k = idx[i] < nv ? idx[i] : 0;
            memcpy(out + i * size, p + k * size, size);
        }
        stats.draws++;
        stats.vertices += ni;
        ps3_diag.gp_site = "draw";
        backend->draw(&state, (op >> 3) & 7, vat, ni, out);
        return true;
    }
    case 0x1000: /* GX2_SET_POLYGON_OFFSET */
        return take(s, 20) != NULL;
    default:
        /* The payload size is unknown, so the stream position is lost, as with an unknown opcode. */
        stats.unknown_opcodes++;
        aurora_note(1u << 5, "unknown extension command", sub);
        return true;
    }
}
