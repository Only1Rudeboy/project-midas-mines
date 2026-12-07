/**
 * port_modeltex.c - own textures for the OBJ model replacements (port_models.c).
 *
 * A replacement section can bind a BMP instead of its ROM texture:
 *
 *     Data/Models/<name>.bmp   (usemtl ... tex=<name>, an MTL map_Kd, or the
 *                               naming convention <model>_sec<N>.bmp)
 *
 * The BMP (uncompressed 4/8/24/32 bit) is converted ONCE into an N64 texture
 * like the ROM ones: CI4 (<= 16 colours) or CI8 (<= 256, more are reduced),
 * RGBA5551 palette (G_TT_RGBA16), power-of-two sides <= 128 px, and it must
 * fit TMEM next to its palette (CI8 <= 2048 texels, CI4 <= 4096). Colour still
 * comes from the vertex colours: the model's own combiner is not touched.
 *
 * Every picture gets a virtual texture number 0xD00..0xD3F (above MAX_TEXTURES
 * 0xBB9 and the 2699 ROM textures, below Train's 0xE00 aliases), served from
 * the persistent portModelTexPool like every model texture. The model's G_SETTEX words name that
 * number, and texLoad (image.c) asks portModelTexServe before the ROM table,
 * which lays the texture out in the pool exactly like texInflate would
 * (indices, then the palette, 8-byte aligned; one LOD).
 */
#include <stdio.h>
#include <stdlib.h>
#include <ultra64.h>
#include <PR/gbi.h>
#include "game/image.h"

extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern int   strcmp(const char *, const char *);
extern size_t strlen(const char *);

extern const char *portRootPath(const char *name); /* main.c */
extern void portConLogf(const char *fmt, ...);     /* port_console.c */
extern struct texpool *portModelTexPool(void);     /* objecthandler_2.c */

#define MT_FIRST  0xD00
#define MT_COUNT  0x40
#define MT_MAXDIM 128

typedef struct
{
    char name[64];
    s32  ok;         /* 1 converted, -1 failed (logged once) */
    s32  fmt;        /* requested: 0 auto, 4 CI4, 8 CI8 (MTL n64_format) */
    s32  w, h, depth; /* depth: G_IM_SIZ_4b / G_IM_SIZ_8b */
    s32  ncol;
    u8  *data;       /* indices + palette, as laid out in the pool */
    s32  bytes;
} ModelTex;

static ModelTex s_Tex[MT_COUNT];
static s32 s_NumTex;

static u32 rd16(const u8 *p) { return (u32) p[0] | ((u32) p[1] << 8); }
static u32 rd32(const u8 *p) { return rd16(p) | (rd16(p + 2) << 16); }

/* BMP -> top-down RGBA8. Returns NULL with a reason. */
u8 *portModelTexReadBmp(const u8 *f, s32 size, s32 *ow, s32 *oh, char *err, size_t errsz)
{
    u32 off, hsz, bpp, comp, ncolors, stride, x, y;
    s32 w, h, topdown = 0;
    const u8 *pal;
    u8 *out;

    if (size < 54 || f[0] != 'B' || f[1] != 'M') { snprintf(err, errsz, "not a BMP"); return NULL; }
    off = rd32(f + 10); hsz = rd32(f + 14);
    if (hsz < 40) { snprintf(err, errsz, "old BMP header"); return NULL; }
    w = (s32) rd32(f + 18); h = (s32) rd32(f + 22);
    bpp = rd16(f + 28); comp = rd32(f + 30); ncolors = rd32(f + 46);
    if (h < 0) { h = -h; topdown = 1; }
    if (comp != 0 && !(comp == 3 && bpp == 32)) { snprintf(err, errsz, "compressed BMP (%u)", (unsigned) comp); return NULL; }
    if (bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) { snprintf(err, errsz, "%u-bit BMP unsupported", (unsigned) bpp); return NULL; }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) { snprintf(err, errsz, "bad size %dx%d", w, h); return NULL; }
    stride = (((u32) w * bpp + 31) / 32) * 4;
    if (off + stride * (u32) h > (u32) size) { snprintf(err, errsz, "truncated BMP"); return NULL; }
    if (ncolors == 0 && bpp <= 8) ncolors = 1u << bpp;
    pal = f + 14 + hsz;
    if (bpp <= 8 && (pal + ncolors * 4 > f + size)) { snprintf(err, errsz, "truncated palette"); return NULL; }
    out = (u8 *) malloc((size_t) w * (size_t) h * 4);
    if (out == NULL) { snprintf(err, errsz, "out of memory"); return NULL; }
    for (y = 0; y < (u32) h; y++)
    {
        const u8 *row = f + off + stride * (topdown ? y : (u32) h - 1 - y);
        u8 *o = out + (size_t) y * (size_t) w * 4;
        for (x = 0; x < (u32) w; x++, o += 4)
        {
            u32 idx;
            switch (bpp)
            {
            case 4:
            case 8:
                idx = bpp == 8 ? row[x] : (x & 1 ? row[x >> 1] & 15 : row[x >> 1] >> 4);
                if (idx >= ncolors) idx = 0;
                o[0] = pal[idx * 4 + 2]; o[1] = pal[idx * 4 + 1]; o[2] = pal[idx * 4 + 0]; o[3] = 255;
                break;
            case 24:
                o[0] = row[x * 3 + 2]; o[1] = row[x * 3 + 1]; o[2] = row[x * 3 + 0]; o[3] = 255;
                break;
            default:
                o[0] = row[x * 4 + 2]; o[1] = row[x * 4 + 1]; o[2] = row[x * 4 + 0];
                o[3] = (comp == 3 || hsz >= 56) ? row[x * 4 + 3] : 255;
                break;
            }
        }
    }
    /* an all-zero alpha channel is a BMP writer that leaves it unused */
    if (bpp == 32)
    {
        s32 i, any = 0;
        for (i = 0; i < w * h; i++) any |= out[i * 4 + 3];
        if (!any) for (i = 0; i < w * h; i++) out[i * 4 + 3] = 255;
    }
    *ow = w; *oh = h;
    return out;
}

static u16 to5551(const u8 *p)
{
    u32 r = ((u32) p[0] * 31 + 127) / 255, g = ((u32) p[1] * 31 + 127) / 255, b = ((u32) p[2] * 31 + 127) / 255;
    return (u16) ((r << 11) | (g << 6) | (b << 1) | (p[3] >= 128 ? 1 : 0));
}

static s32 dist5551(u16 a, u16 b)
{
    s32 dr = (s32) (a >> 11) - (s32) (b >> 11);
    s32 dg = (s32) ((a >> 6) & 31) - (s32) ((b >> 6) & 31);
    s32 db = (s32) ((a >> 1) & 31) - (s32) ((b >> 1) & 31);
    s32 da = ((s32) (a & 1) - (s32) (b & 1)) * 64;
    return dr * dr * 3 + dg * dg * 4 + db * db * 2 + da * da;
}

static s32 isPow2(s32 v) { return v > 0 && (v & (v - 1)) == 0; }

/**
 * RGBA8 -> N64 CI texture (indices + RGBA5551 palette, the texInflate pool
 * layout). Returns the byte count, or 0 with a reason. Host-testable.
 */
s32 portModelTexEncode(const u8 *rgba, s32 w, s32 h, s32 fmt, u8 **outData, s32 *outDepth, s32 *outNcol, char *err, size_t errsz)
{
    u16 *px, pal[256];
    s32 cnt[256], ncol = 0, i, n = w * h, depth, rowbytes, pixbytes, bytes, maxtex;
    const s32 maxcol = fmt == 4 ? 16 : 256;
    u8 *data;

    if (!isPow2(w) || !isPow2(h) || w > MT_MAXDIM || h > MT_MAXDIM)
    {
        snprintf(err, errsz, "%dx%d: sides must be powers of two <= %d", w, h, MT_MAXDIM);
        return 0;
    }
    px = (u16 *) malloc((size_t) n * sizeof(u16));
    if (px == NULL) { snprintf(err, errsz, "out of memory"); return 0; }
    for (i = 0; i < n; i++) px[i] = to5551(&rgba[i * 4]);

    /* exact palette while it fits */
    {
        u16 *uniq = (u16 *) malloc((size_t) n * sizeof(u16));
        s32 *ucnt = (s32 *) malloc((size_t) n * sizeof(s32));
        s32 nu = 0, k;
        if (uniq == NULL || ucnt == NULL) { free(uniq); free(ucnt); free(px); snprintf(err, errsz, "out of memory"); return 0; }
        for (i = 0; i < n; i++)
        {
            for (k = 0; k < nu && uniq[k] != px[i]; k++) {}
            if (k == nu) { uniq[nu] = px[i]; ucnt[nu] = 0; nu++; }
            ucnt[k]++;
        }
        if (nu <= maxcol)
        {
            for (k = 0; k < nu; k++) { pal[k] = uniq[k]; cnt[k] = ucnt[k]; }
            ncol = nu;
        }
        else
        {
            /* popularity: the most used colours, the rest mapped to the nearest */
            for (ncol = 0; ncol < maxcol; ncol++)
            {
                s32 best = -1;
                for (k = 0; k < nu; k++)
                    if (ucnt[k] >= 0 && (best < 0 || ucnt[k] > ucnt[best])) best = k;
                pal[ncol] = uniq[best]; cnt[ncol] = ucnt[best]; ucnt[best] = -1;
            }
        }
        free(uniq); free(ucnt);
    }

    depth = fmt == 4 ? G_IM_SIZ_4b : fmt == 8 ? G_IM_SIZ_8b : ncol <= 16 ? G_IM_SIZ_4b : G_IM_SIZ_8b;
    maxtex = depth == G_IM_SIZ_4b ? 4096 : 2048;
    rowbytes = depth == G_IM_SIZ_4b ? w / 2 : w;
    if (n > maxtex)
    {
        free(px);
        snprintf(err, errsz, "%dx%d %s does not fit TMEM with its palette (max %d texels)", w, h,
                 depth == G_IM_SIZ_4b ? "CI4" : "CI8", maxtex);
        return 0;
    }
    if (rowbytes % 8)
    {
        free(px);
        snprintf(err, errsz, "%d px wide is under one 8-byte TMEM line (CI4 needs >= 16, CI8 >= 8)", w);
        return 0;
    }
    pixbytes = rowbytes * h;
    bytes = pixbytes + ((ncol * 2 + 7) & ~7);
    data = (u8 *) malloc((size_t) bytes);
    if (data == NULL) { free(px); snprintf(err, errsz, "out of memory"); return 0; }
    memset(data, 0, (size_t) bytes);
    for (i = 0; i < n; i++)
    {
        s32 k, best = 0, bd = 0x7fffffff;
        for (k = 0; k < ncol; k++)
        {
            s32 d = pal[k] == px[i] ? -1 : dist5551(pal[k], px[i]);
            if (d < bd) { bd = d; best = k; if (d < 0) break; }
        }
        if (depth == G_IM_SIZ_4b) data[i >> 1] |= (u8) (i & 1 ? best : best << 4); /* high nibble first, as on the N64 */
        else data[i] = (u8) best;
    }
    for (i = 0; i < ncol; i++)
    {   /* the palette as native u16, as texInflate leaves it on PC */
        u16 c = pal[i];
        memcpy(data + pixbytes + i * 2, &c, 2);
    }
    (void) cnt;
    free(px);
    *outData = data;
    *outDepth = depth;
    *outNcol = ncol;
    return bytes;
}

/** Registers Data/Models/<name>.bmp (fmt 0 auto, 4 CI4, 8 CI8); returns its texture number, 0 = unusable (logged once). */
s32 portModelTexBmp(const char *name, s32 fmt, s32 *ow, s32 *oh)
{
    char rel[160], err[160] = "";
    s32 i, size, w = 0, h = 0, bytes, depth = 0, ncol = 0;
    FILE *f;
    u8 *file = NULL, *rgba = NULL, *data = NULL;
    ModelTex *t;

    for (i = 0; i < s_NumTex; i++)
    {
        if (strcmp(s_Tex[i].name, name) == 0 && s_Tex[i].fmt == fmt)
        {
            if (s_Tex[i].ok <= 0) return 0;
            *ow = s_Tex[i].w; *oh = s_Tex[i].h;
            return MT_FIRST + i;
        }
    }
    if (s_NumTex >= MT_COUNT || strlen(name) >= sizeof(s_Tex[0].name)) return 0;
    t = &s_Tex[s_NumTex];
    memset(t, 0, sizeof(*t));
    snprintf(t->name, sizeof(t->name), "%s", name);
    t->ok = -1;
    t->fmt = fmt;
    s_NumTex++;

    snprintf(rel, sizeof(rel), "Data/Models/%s.bmp", name);
    f = fopen(portRootPath(rel), "rb");
    if (f == NULL) { portConLogf("ge: models: %s missing - section keeps its ROM texture\n", rel); return 0; }
    fseek(f, 0, SEEK_END);
    size = (s32) ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size > 0 && size < 4 * 1024 * 1024) file = (u8 *) malloc((size_t) size);
    if (file == NULL || fread(file, 1, (size_t) size, f) != (size_t) size) snprintf(err, sizeof(err), "unreadable");
    fclose(f);
    if (err[0] == 0) rgba = portModelTexReadBmp(file, size, &w, &h, err, sizeof(err));
    free(file);
    if (rgba == NULL)
    {
        portConLogf("ge: models: %s: %s - section keeps its ROM texture\n", rel, err);
        return 0;
    }
    bytes = portModelTexEncode(rgba, w, h, fmt, &data, &depth, &ncol, err, sizeof(err));
    free(rgba);
    if (bytes == 0)
    {
        portConLogf("ge: models: %s: %s - section keeps its ROM texture\n", rel, err);
        return 0;
    }
    t->ok = 1; t->w = w; t->h = h; t->depth = depth; t->ncol = ncol; t->data = data; t->bytes = bytes;
    portConLogf("ge: models: %s -> texture %#x (%dx%d %s, %d colours)\n", rel, MT_FIRST + (s32) (t - s_Tex), w, h,
                depth == G_IM_SIZ_4b ? "CI4" : "CI8", ncol);
    *ow = w; *oh = h;
    return MT_FIRST + (s32) (t - s_Tex);
}

/** texLoad hook: 1 = served (or refused) one of our numbers. */
s32 portModelTexServe(s32 num, struct texpool *pool, s32 *updateword)
{
    const ModelTex *m;
    s16 *texnumptr;
    struct tex *tex;

    if (num < MT_FIRST || num >= MT_FIRST + MT_COUNT) return 0;
    if (pool == NULL) return 0;
    m = &s_Tex[num - MT_FIRST];
    if (num - MT_FIRST >= s_NumTex || m->ok <= 0 || texFreeBytesInBuffer(pool) < m->bytes + 8 + (s32) sizeof(struct tex) + 0x40)
    {
        static s32 warned;
        if (warned++ < 4) portConLogf("ge: models: texture %#x unavailable\n", num);
        *updateword = osVirtualToPhysical(pool->start);
        return 1;
    }
    texnumptr = (s16 *) pool->leftpos;
    *texnumptr = (s16) num;
    pool->leftpos += 8;
    pool->rightpos--;
    tex = pool->rightpos;
    memset(tex, 0, sizeof(*tex));
    tex->texturenum = num;
    tex->data = pool->leftpos;
    tex->width = (u8) m->w;
    tex->height = (u8) m->h;
    tex->unk0a = (u8) (m->ncol - 1);
    tex->maxlod = 1;
    tex->gbiformat = G_IM_FMT_CI;
    tex->depth = m->depth;
    tex->lutmodeindex = G_TT_RGBA16 >> G_MDSFT_TEXTLUT;
    tex->hasExplicitLods = 0;
    memcpy(pool->leftpos, m->data, (size_t) m->bytes);
    pool->leftpos += (m->bytes + 7) & ~7;
    *updateword = osVirtualToPhysical(tex->data);
    return 1;
}

/** Size of a ROM (or our) texture, for the OBJ UV -> N64 s/t scale. 1 = known. */
s32 portModelTexSize(s32 num, s32 *w, s32 *h)
{
    struct tex *t;
    struct texpool *pool;
    if (num >= MT_FIRST && num < MT_FIRST + s_NumTex && s_Tex[num - MT_FIRST].ok > 0)
    {
        *w = s_Tex[num - MT_FIRST].w; *h = s_Tex[num - MT_FIRST].h;
        return 1;
    }
    if (num <= 0 || num >= 0xBB9) return 0;
    pool = portModelTexPool();
    texLoadFromTextureNum(num, pool);  /* the expansion pass would load it into this pool anyway */
    t = texFindInPool(num, pool);
    if (t == NULL || t->width == 0 || t->height == 0) return 0;
    *w = t->width; *h = t->height;
    return 1;
}
