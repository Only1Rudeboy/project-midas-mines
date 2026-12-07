/**
 * port_models.c (mods/mines_only_v1) - OBJ replacement meshes for the three
 * mines, trimmed from the Project Midas model loader (facility_end/finale_v032
 * port_models.c, d738b216 + bc12ae7c + 35ea712b + 710814d5 secondary DLs).
 *
 * Only these ROM models are ever replaced, and only while the Mines mod is on
 * (mod_mines.c portMinesObjFor): PchrremotemineZ / PchrtimedmineZ /
 * PchrproximitymineZ (planted / pickup) and GremotemineZ / GtimedmineZ /
 * GproximitymineZ (held), from
 *
 *     <exe dir>/Data/Models/<base>[_hq].obj      (+ the mine_*.bmp pictures)
 *
 * Every other model of the game loads untouched, whatever lies in Data/Models.
 * A missing / broken OBJ keeps the original N64 mine.
 *
 * The new geometry is spliced into the original display list without changing
 * any render state:
 *
 *   The original DL is split into "sections". Each one is a run of state commands
 *   (othermode, combiner, texture, geometry mode, matrix ...), then geometry
 *   (G_VTX / TRI1 / TRI4). The OBJ assigns its faces to sections with
 *   "usemtl sec<N>_<lit|vcol>". The new top-level DL is
 *
 *     section 0 state, gSPDisplayList(body 0), section 1 state,
 *     gSPDisplayList(body 1), ..., original trailer, ENDDL
 *
 *   with the bodies built once in portAllocHigh memory (host pointers above
 *   0x10000000, as the renderer requires).
 *
 * OBJ conventions:
 *   v  x y z [r g b]   N64 model units; r g b 0..1 are the vertex colour
 *   vn x y z           the raw N64 normal / 127 (not renormalised)
 *   vt u v             texture coordinate, 0..1 = once across the section's texture
 *   usemtl secN_lit    vertex rgb := normal * 127 (lighting / texgen)
 *   usemtl secN_vcol   vertex rgb := colour * 255 (unlit vertex colour)
 *   f a/t/n ...        triangles, or polygons that get fan-split
 * Per-section options after the material name (first usemtl of a section wins):
 *   tex=<name>         own picture Data/Models/<name>.bmp (port_modeltex.c)
 *   rom=<num>          a ROM texture number instead
 *   wrap=mirror|wrap|clamp, base=<K>   (see port/assets/custom_props/README.md)
 *   "#@dl secondary"   rebuild the single DL node's Secondary DL (the held
 *                      GtimedmineZ keeps its mesh there)
 *
 * GE_NOMODELS=1 disables replacement (tests).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <PR/gbi.h>
#include "port_hostptr.h"
#include <gbi_extension.h> /* G_SETTEX texture types */

/* The repo's include/ shadows the hosted <string.h>/<math.h> for C TUs with
 * minimal libultra stubs, so declare the few hosted functions used here
 * (an implicit int declaration would truncate pointer returns). */
extern void *memset(void *, int, size_t);
extern int   strcmp(const char *, const char *);
extern int   strncmp(const char *, const char *, size_t);
extern char *strstr(const char *, const char *);
extern char *strtok(char *, const char *);
extern float sqrtf(float);

/* include/string.h declares strchr/strlen on unsigned char: local char versions */
static const char *pmChr(const char *s, char c)
{
    for (; *s; s++) if (*s == c) return s;
    return NULL;
}
static size_t pmLen(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

extern const char *portRootPath(const char *name); /* main.c: <exe dir>/name */
extern void *portAllocHigh(u32 size);              /* pcsched.c */
extern void portConLogf(const char *fmt, ...);     /* port_console.c */
extern s32 portModelTexBmp(const char *name, s32 fmt, s32 *w, s32 *h); /* port_modeltex.c */
extern s32 portModelTexSize(s32 num, s32 *w, s32 *h);         /* port_modeltex.c */
extern const char *portMinesObjFor(const char *base);         /* mod_mines.c: OBJ base for a mine model, NULL = keep the ROM model */

#define PORT_MODEL_DIR      "Data/Models"
#define PORT_MODEL_SECTIONS 64  /* v-piton v6: sections are also the draw order (guns draw without Z-buffer) */
#define PORT_MODEL_CACHE    64  /* mine props: world + held, HQ + LQ variants are separate entries */
#define PORT_MODEL_NODES    64
#define PORT_MODEL_MUZZLES  4
#define OP(g)               ((u8) ((g)->words.w0 >> 24))
#define OP_TRI4             0xB1
#define OP_SETTEX           0xC0

typedef struct
{
    char  name[64];
    Gfx  *origPrimary; /* the pristine compiled-in DL (key) */
    s32   useSec;      /* single-DL node: the replacement goes to the Secondary DL (held mines) */
    Gfx  *otherDl;     /* useSec: state-only copy of the Primary (its geometry would draw the ROM mesh), NULL = keep */
    Gfx  *colSec;      /* DLCOLLISION: geometry-free copy of the Secondary (PchrdoordecoderZ), NULL = keep */
    Gfx  *top;         /* replacement top-level DL, NULL = file absent/bad */
    Vtx  *verts;
    u32   numVerts;
    s32   precScale;   /* Vtx positions = model units x this (undone by a pushed scale matrix) */
    s32   tried;
    s32   multi;       /* OBJ addresses DL nodes by index ("usemtl dl<K>_sec<N>_...") */
    s32   nnodes;      /* multi: DL node count of the model */
    Gfx  *mtop[PORT_MODEL_NODES];   /* multi: per DL node, NULL = keep the ROM DL */
    Vtx  *mverts[PORT_MODEL_NODES];
    u32   mnum[PORT_MODEL_NODES];
    /* v-piton: single DLCOLLISION node */
    s32   collide;
    s32   extended;    /* v3-style OBJ (vt or mtllib): BBOX/radius/texture table follow the mesh */
    f32   origBounds[6];
    s32   haveOrigBounds;
    Vertex *colVerts;
    s16   numColVerts;
    s16  *pointUsage;
    f32   bounds[6];   /* xmin xmax ymin ymax zmin zmax of the new mesh */
    f32   radius;      /* max |v| */
    /* v-piton: header texture table incl. the ROM textures the new sections
     * name (rom:NNNN), NULL = keep the model's own */
    ModelFileTextures *texSnap; /* raw entries, copied over texTab on every load */
    ModelFileTextures *texTab;
    s32   numTex;
} ModelRepl;

static ModelRepl s_Repl[PORT_MODEL_CACHE];
/* v-piton: models without an OBJ (every served G/C/P file asks) */
#define PORT_MODEL_MISSES 256
static char s_Miss[PORT_MODEL_MISSES][64];
static s32  s_NumMiss;

/* muzzle points read from the OBJ comments, by OBJ base name */
static struct { char base[64]; f32 p[3]; s32 set; } s_Muzzle[PORT_MODEL_MUZZLES];

/* ---------------------------------------------------------------- OBJ --- */

typedef struct { s32 v, n, t, sec, lit, dl; } Corner;

typedef struct
{
    char tex[48];   /* own picture, "" = none */
    char mtl[48];   /* material name of the first usemtl (MTL map_Kd lookup) */
    s32  rom;       /* ROM texture number, 0 = keep */
    s32  fmt;       /* own picture: 0 auto, 4 = CI4, 8 = CI8 (MTL n64_format) */
    s32  mw, mh;    /* MTL n64_size, 0 = not given (checked against the BMP) */
    s32  wrap;      /* -1 keep, else G_TX_MIRROR / G_TX_WRAP / G_TX_CLAMP */
    s32  base;      /* -1 default */
    s32  seen;
    s32  hasEnt;    /* MTL comment "# {IMAGE_N, w, h, mip, type, depth, s, t}": the header table entry */
    ModelFileTextures ent;
} ObjSec;

typedef struct
{
    float *v;  s32 nv, cv;  /* xyz rgb per v (rgb = -1 when absent) */
    float *vn; s32 nn, cn;
    float *vt; s32 nt, ct;
    Corner *c; s32 nc, cc;  /* 3 per triangle */
    ObjSec sec[PORT_MODEL_NODES + 1][PORT_MODEL_SECTIONS]; /* [dl + 1][sec] */
    char  mtllib[64];
    f32   muzzle[3];
    s32   hasMuzzle;
    s32   anyVt;    /* a face used vt: a v3-style OBJ (MTL, bounds, texture table) */
    s32   wantSec;  /* "#@dl secondary": rebuild the node's Secondary DL instead of its Primary */
} ObjMesh;

static void *growArr(void *p, s32 *cap, s32 need, size_t elem)
{
    if (need <= *cap) return p;
    while (*cap < need) *cap = *cap ? *cap * 2 : 1024;
    return realloc(p, (size_t) *cap * elem);
}

static void objFree(ObjMesh *m)
{
    free(m->v); free(m->vn); free(m->vt); free(m->c);
    free(m);
}

static s32 objParseRef(const char *tok, s32 *vi, s32 *ti, s32 *ni)
{
    const char *s;
    *vi = atoi(tok);
    *ti = 0;
    *ni = 0;
    s = pmChr(tok, '/');
    if (s != NULL)
    {
        if (s[1] != '/') *ti = atoi(s + 1);
        s = pmChr(s + 1, '/');
        if (s != NULL) *ni = atoi(s + 1);
    }
    return *vi != 0;
}

/* "key=value" option of a usemtl line, copied without spaces; 1 = found */
static s32 optVal(const char *line, const char *key, char *out, size_t outsz)
{
    const char *p = line;
    size_t kl = pmLen(key), o = 0;
    while ((p = strstr(p, key)) != NULL)
    {
        if ((p == line || p[-1] == ' ' || p[-1] == '\t') && p[kl] == '=')
        {
            p += kl + 1;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && o + 1 < outsz) out[o++] = *p++;
            out[o] = 0;
            return 1;
        }
        p += kl;
    }
    return 0;
}

/* a picture name: basename without directory and extension */
static void texName(const char *in, char *out, size_t outsz)
{
    const char *b = in, *p;
    size_t o = 0;
    for (p = in; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    for (p = b; *p && *p != '\r' && *p != '\n' && o + 1 < outsz; p++) out[o++] = *p;
    out[o] = 0;
    if (o > 4 && out[o - 4] == '.' && tolower((unsigned char) out[o - 3]) == 'b') out[o - 4] = 0;
}

static void objUsemtl(ObjMesh *m, const char *p, s32 sec, s32 dl)
{
    ObjSec *s = &m->sec[dl + 1][sec];
    char val[64];
    const char *n = p + 6;
    size_t o = 0;
    if (s->seen) return;
    s->seen = 1;
    s->wrap = -1;
    s->base = -1;
    while (*n == ' ' || *n == '\t') n++;
    while (*n && *n != ' ' && *n != '\t' && *n != '\r' && *n != '\n' && o + 1 < sizeof(s->mtl)) s->mtl[o++] = *n++;
    s->mtl[o] = 0;
    if (optVal(p, "tex", val, sizeof(val))) texName(val, s->tex, sizeof(s->tex));
    if (optVal(p, "rom", val, sizeof(val))) s->rom = (s32) strtol(val, NULL, 0);
    if (optVal(p, "base", val, sizeof(val))) s->base = atoi(val);
    if (optVal(p, "wrap", val, sizeof(val)))
    {
        s->wrap = strcmp(val, "mirror") == 0 ? G_TX_MIRROR : strcmp(val, "clamp") == 0 ? G_TX_CLAMP : G_TX_WRAP;
    }
}

/* MTL (stage_v3 keys): per material
 *   map_Kd rom:NNNN           keep / use ROM texture NNNN
 *   map_Kd <file>.bmp         own picture Data/Models/<file>.bmp
 *   n64_format ci4|ci8        own picture's N64 format (default: by colour count)
 *   n64_size W H              expected picture size (a mismatch is logged)
 *   n64_wrap mirror|wrap|clamp
 *   # {IMAGE_N, w, h, mip, type, depth, s, t}  (comment) header table entry for N;
 *                             its s/t flag 2 = the DL's mirror, as in the stock models
 * Only sections without tex=/rom= on their usemtl line take the MTL's word. */
static void mtlApply(ObjMesh *m, const char *mat, const char *tex, s32 rom, s32 fmt, s32 mw, s32 mh, s32 wrap,
                     const ModelFileTextures *ent)
{
    s32 d, s;
    if (mat[0] == 0) return;
    for (d = 0; d <= PORT_MODEL_NODES; d++)
        for (s = 0; s < PORT_MODEL_SECTIONS; s++)
        {
            ObjSec *os = &m->sec[d][s];
            if (!os->seen || os->tex[0] != 0 || os->rom != 0 || strcmp(os->mtl, mat) != 0) continue;
            if (rom > 0) os->rom = rom;
            else if (tex[0]) snprintf(os->tex, sizeof(os->tex), "%s", tex);
            os->fmt = fmt; os->mw = mw; os->mh = mh;
            if (ent != NULL) { os->ent = *ent; os->hasEnt = 1; }
            if (wrap >= 0 && os->wrap < 0) os->wrap = wrap;
        }
}

static void objLoadMtl(ObjMesh *m)
{
    char rel[160], line[512], cur[48] = "", tex[48] = "";
    s32 rom = 0, fmt = 0, mw = 0, mh = 0, wrap = -1, hasEnt = 0;
    ModelFileTextures ent;
    FILE *f;
    texName(m->mtllib, rel, sizeof(rel)); /* strip any directory (and nothing else: .mtl stays) */
    snprintf(line, sizeof(line), "%s/%s", PORT_MODEL_DIR, rel);
    f = fopen(portRootPath(line), "rb");
    if (f == NULL) { portConLogf("ge: models: %s missing\n", line); return; }
    while (fgets(line, sizeof(line), f) != NULL)
    {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, "newmtl", 6) == 0)
        {
            size_t o = 0;
            mtlApply(m, cur, tex, rom, fmt, mw, mh, wrap, hasEnt ? &ent : NULL);
            tex[0] = 0; rom = 0; fmt = 0; mw = mh = 0; wrap = -1; hasEnt = 0;
            p += 6;
            while (*p == ' ' || *p == '\t') p++;
            while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && o + 1 < sizeof(cur)) cur[o++] = *p++;
            cur[o] = 0;
        }
        else if (p[0] == '#' && cur[0] && strstr(p, "{IMAGE_") != NULL)
        {   /* the header table entry the asset names: {IMAGE_763, 32, 32, 0x06, 0x0, 0x02, 0x0, 0x0} */
            unsigned v[8];
            if (sscanf(strstr(p, "{IMAGE_") + 7, "%u , %i , %i , %i , %i , %i , %i , %i", &v[0], (int *) &v[1], (int *) &v[2], (int *) &v[3],
                       (int *) &v[4], (int *) &v[5], (int *) &v[6], (int *) &v[7]) == 8)
            {
                memset(&ent, 0, sizeof(ent));
                ent.TextureID = v[0]; ent.Width = (u8) v[1]; ent.Height = (u8) v[2]; ent.MipMapTiles = (u8) v[3];
                ent.Type = (u8) v[4]; ent.RenderDepth = (u8) v[5]; ent.sflags = (u8) v[6]; ent.tflags = (u8) v[7];
                hasEnt = 1;
            }
        }
        else if (strncmp(p, "map_Kd", 6) == 0)
        {
            p += 6;
            while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "rom:", 4) == 0) rom = (s32) strtol(p + 4, NULL, 0);
            else texName(p, tex, sizeof(tex));
        }
        else if (strncmp(p, "n64_format", 10) == 0)
        {
            fmt = strstr(p, "ci4") != NULL ? 4 : strstr(p, "ci8") != NULL ? 8 : 0;
        }
        else if (strncmp(p, "n64_size", 8) == 0)
        {
            if (sscanf(p + 8, "%d %d", &mw, &mh) != 2) mw = mh = 0;
        }
        else if (strncmp(p, "n64_wrap", 8) == 0)
        {
            wrap = strstr(p, "mirror") != NULL ? G_TX_MIRROR : strstr(p, "clamp") != NULL ? G_TX_CLAMP : G_TX_WRAP;
        }
    }
    mtlApply(m, cur, tex, rom, fmt, mw, mh, wrap, hasEnt ? &ent : NULL);
    fclose(f);
}

static s32 objLoad(const char *path, ObjMesh *m, char *err, size_t errsz)
{
    FILE *f = fopen(path, "rb");
    char line[512];
    s32 sec = 0, lit = 1, lineno = 0, dl = -1;

    memset(m, 0, sizeof(*m));
    if (f == NULL) return 0;

    while (fgets(line, sizeof(line), f) != NULL)
    {
        char *p = line;
        lineno++;
        while (*p == ' ' || *p == '\t') p++;
        if (p[0] == '#')
        {
            const char *q = strstr(p, "muzzle point");
            float x, y, z;
            if (q != NULL && (q = pmChr(q, '=')) != NULL && (q = pmChr(q, '(')) != NULL && sscanf(q, "(%f , %f , %f )", &x, &y, &z) == 3)
            {
                m->muzzle[0] = x; m->muzzle[1] = y; m->muzzle[2] = z; m->hasMuzzle = 1;
            }
            else if (strncmp(p, "#@muzzle", 8) == 0 && sscanf(p + 8, "%f %f %f", &x, &y, &z) == 3)
            {
                m->muzzle[0] = x; m->muzzle[1] = y; m->muzzle[2] = z; m->hasMuzzle = 1;
            }
            else if (strncmp(p, "#@dl secondary", 14) == 0)
            {
                m->wantSec = 1;
            }
        }
        else if (p[0] == 'v' && (p[1] == ' ' || p[1] == '\t'))
        {
            float x = 0, y = 0, z = 0, r = -1, g = -1, b = -1;
            if (sscanf(p + 2, "%f %f %f %f %f %f", &x, &y, &z, &r, &g, &b) < 3) goto bad;
            m->v = growArr(m->v, &m->cv, (m->nv + 1) * 6, sizeof(float));
            m->v[m->nv * 6 + 0] = x; m->v[m->nv * 6 + 1] = y; m->v[m->nv * 6 + 2] = z;
            m->v[m->nv * 6 + 3] = r; m->v[m->nv * 6 + 4] = g; m->v[m->nv * 6 + 5] = b;
            m->nv++;
        }
        else if (p[0] == 'v' && p[1] == 'n')
        {
            float x = 0, y = 0, z = 0;
            if (sscanf(p + 2, "%f %f %f", &x, &y, &z) != 3) goto bad;
            m->vn = growArr(m->vn, &m->cn, (m->nn + 1) * 3, sizeof(float));
            m->vn[m->nn * 3 + 0] = x; m->vn[m->nn * 3 + 1] = y; m->vn[m->nn * 3 + 2] = z;
            m->nn++;
        }
        else if (p[0] == 'v' && p[1] == 't')
        {
            float u = 0, v = 0;
            if (sscanf(p + 2, "%f %f", &u, &v) < 1) goto bad;
            m->vt = growArr(m->vt, &m->ct, (m->nt + 1) * 2, sizeof(float));
            m->vt[m->nt * 2 + 0] = u; m->vt[m->nt * 2 + 1] = v;
            m->nt++;
        }
        else if (strncmp(p, "mtllib", 6) == 0)
        {
            char *q = p + 6;
            size_t o = 0;
            while (*q == ' ' || *q == '\t') q++;
            while (*q && *q != '\r' && *q != '\n' && o + 1 < sizeof(m->mtllib)) m->mtllib[o++] = *q++;
            m->mtllib[o] = 0;
        }
        else if (strncmp(p, "usemtl", 6) == 0)
        {
            const char *s = strstr(p, "sec");
            const char *d = strstr(p, " dl");
            sec = s ? atoi(s + 3) : 0;
            dl = d ? atoi(d + 3) : -1;
            if (dl >= PORT_MODEL_NODES) goto bad;
            lit = strstr(p, "vcol") == NULL;
            if (sec < 0 || sec >= PORT_MODEL_SECTIONS) goto bad;
            objUsemtl(m, p, sec, dl);
        }
        else if (p[0] == 'f' && (p[1] == ' ' || p[1] == '\t'))
        {
            s32 vi[32], ti[32], ni[32], k = 0, t;
            char *tok = strtok(p + 2, " \t\r\n");
            while (tok != NULL && k < 32)
            {
                if (!objParseRef(tok, &vi[k], &ti[k], &ni[k])) goto bad;
                if (vi[k] < 0) vi[k] = m->nv + 1 + vi[k];
                if (ti[k] < 0) ti[k] = m->nt + 1 + ti[k];
                if (ni[k] < 0) ni[k] = m->nn + 1 + ni[k];
                if (vi[k] < 1 || vi[k] > m->nv || ni[k] > m->nn || ti[k] > m->nt) goto bad;
                k++;
                tok = strtok(NULL, " \t\r\n");
            }
            if (k < 3) goto bad;
            for (t = 1; t + 1 < k; t++)
            {
                s32 idx[3] = {0, t, t + 1}, j;
                m->c = growArr(m->c, &m->cc, m->nc + 3, sizeof(Corner));
                for (j = 0; j < 3; j++)
                {
                    Corner *c = &m->c[m->nc++];
                    c->v = vi[idx[j]] - 1; c->n = ni[idx[j]] - 1; c->t = ti[idx[j]] - 1; if (c->t >= 0) m->anyVt = 1;
                    c->sec = sec; c->lit = lit; c->dl = dl;
                }
            }
        }
    }
    fclose(f);
    if (m->mtllib[0]) objLoadMtl(m);
    return 1;
bad:
    snprintf(err, errsz, "parse error at line %d", lineno);
    fclose(f);
    free(m->v); free(m->vn); free(m->vt); free(m->c);
    m->v = m->vn = m->vt = NULL; m->c = NULL;
    return -1;
}

/* ------------------------------------------------------------ helpers --- */

static s16 clampS16(float f)
{
    long l = (long) (f >= 0.0f ? f + 0.5f : f - 0.5f);
    return (s16) (l < -32768 ? -32768 : l > 32767 ? 32767 : l);
}

static u8 normByte(float f)
{
    long l = (long) (f >= 0.0f ? f * 127.0f + 0.5f : f * 127.0f - 0.5f);
    return (u8) (s8) (l < -128 ? -128 : l > 127 ? 127 : l);
}

static u8 colByte(float f)
{
    long l = (long) (f * 255.0f + 0.5f);
    return (u8) (l < 0 ? 0 : l > 255 ? 255 : l);
}

static ModelNode *findSingleDlNode(ModelNode *root, s32 *count)
{
    ModelNode *n = root, *found = NULL;
    *count = 0;
    while (n != NULL)
    {
        if ((n->Opcode & 0xff) == MODELNODE_OPCODE_DL)
        {
            (*count)++;
            found = n;
        }
        if (n->Child != NULL) { n = n->Child; continue; }
        while (n != NULL && n->Next == NULL)
        {
            n = n->Parent;
            if (n == root) n = NULL;
        }
        if (n != NULL) n = n->Next;
    }
    return *count == 1 ? found : NULL;
}

/* all DL nodes in traversal order (the same order findSingleDlNode walks) */
static s32 findDlNodes(ModelNode *root, ModelNode **out, s32 max)
{
    ModelNode *n = root;
    s32 count = 0;
    while (n != NULL)
    {
        if ((n->Opcode & 0xff) == MODELNODE_OPCODE_DL)
        {
            if (count < max) out[count] = n;
            count++;
        }
        if (n->Child != NULL) { n = n->Child; continue; }
        while (n != NULL && n->Next == NULL)
        {
            n = n->Parent;
            if (n == root) n = NULL;
        }
        if (n != NULL) n = n->Next;
    }
    return count;
}

static s32 isGeom(u8 op)
{
    return op == G_VTX || op == (u8) G_TRI1 || op == OP_TRI4;
}

/* geometry commands in a DL: >0 yes, 0 none, -1 unreadable (sub-DL / no ENDDL) */
static s32 dlHasGeom(const Gfx *g)
{
    s32 n;
    if (g == NULL) return 0;
    for (n = 0; n <= 0x4000; n++)
    {
        u8 op = OP(&g[n]);
        if (op == (u8) G_ENDDL) return 0;
        if (op == G_DL) return -1;
        if (isGeom(op)) return 1;
    }
    return -1;
}

/* the DL without its geometry: keeps the matrix load and render state a
 * following DL may inherit (GtimedmineZ's Secondary relies on its Primary) */
static Gfx *dlStateCopy(const Gfx *g)
{
    s32 n = 0, k = 0;
    Gfx *out;
    while (OP(&g[n]) != (u8) G_ENDDL && n <= 0x4000) n++;
    out = (Gfx *) portAllocHigh((u32) (n + 1) * sizeof(Gfx));
    if (out == NULL || !PORT_IS_HOST_ADDR((uintptr_t) out)) return NULL;
    for (n = 0; OP(&g[n]) != (u8) G_ENDDL; n++)
        if (!isGeom(OP(&g[n]))) out[k++] = g[n];
    out[k] = g[n];
    return out;
}

/* dlStateCopy() without the G_SETTEX loads as well: nothing is drawn after
 * them, and the new texture table no longer has to hold the ROM textures */
static Gfx *dlStateCopyNoTex(const Gfx *g)
{
    s32 n, k = 0;
    Gfx *out = dlStateCopy(g);
    if (out == NULL) return NULL;
    for (n = 0; OP(&out[n]) != (u8) G_ENDDL; n++)
        if (OP(&out[n]) != OP_SETTEX) out[k++] = out[n];
    out[k] = out[n];
    return out;
}

/* the only DLCOLLISION node of a model with no DL node (world/pickup props) */
static ModelNode *findSingleColNode(ModelNode *root, s32 *count)
{
    ModelNode *n = root, *found = NULL;
    *count = 0;
    while (n != NULL)
    {
        if ((n->Opcode & 0xff) == MODELNODE_OPCODE_DLCOLLISION)
        {
            (*count)++;
            found = n;
        }
        if (n->Child != NULL) { n = n->Child; continue; }
        while (n != NULL && n->Next == NULL)
        {
            n = n->Parent;
            if (n == root) n = NULL;
        }
        if (n != NULL) n = n->Next;
    }
    return *count == 1 ? found : NULL;
}

static s32 fileExists(const char *rel)
{
    FILE *f = fopen(portRootPath(rel), "rb");
    if (f == NULL) return 0;
    fclose(f);
    return 1;
}

/* ------------------------------------------------------------- build --- */

/**
 * Builds the replacement top-level DL; returns NULL with a reason on failure.
 * texbase: the OBJ base name for the <base>_sec<N>.bmp convention (NULL = none).
 * collide: DLCOLLISION node - geometry inline, segment-4 vertex addresses,
 * whole model units (the collision table shares the positions).
 */
static Gfx *buildReplacement(ModelRepl *r, Gfx *orig, const ObjMesh *m, s32 dl, const char *texbase, s32 collide,
                             char *err, size_t errsz, u32 *outTris, u32 *outLoads)
{
    s32 secStart[PORT_MODEL_SECTIONS], secEnd[PORT_MODEL_SECTIONS];
    s32 secAddTex[PORT_MODEL_SECTIONS]; /* v-piton: orig index of a G_SETTEX to clone into a state that has none, -1 = no */
    s32 secBase[PORT_MODEL_SECTIONS], secTex[PORT_MODEL_SECTIONS], secW[PORT_MODEL_SECTIONS], secH[PORT_MODEL_SECTIONS];
    s32 secWrap[PORT_MODEL_SECTIONS], secUsed[PORT_MODEL_SECTIONS], secHasVt[PORT_MODEL_SECTIONS], bodyLen[PORT_MODEL_SECTIONS];
    s32 nsec = 0, nout, n = 0, trailerStart, i, s, ntop, t;
    const s32 ntri = m->nc / 3;
    const ObjSec *osec = m->sec[dl + 1];
    Gfx *body[PORT_MODEL_SECTIONS] = {0};
    Gfx *top;
    Vtx *vbuf, *vp;
    u32 loads = 0, tris = 0;
    s32 precScale = 1;
    Mtx *precMtx = NULL;

    /* 1. split the original DL into state sections and geometry runs */
    {
        s32 inGeom = 0, curStart = 0;
        while (OP(&orig[n]) != (u8) G_ENDDL)
        {
            u8 op = OP(&orig[n]);
            if (n > 0x4000) { snprintf(err, errsz, "original DL has no ENDDL"); return NULL; }
            if (op == G_DL) { snprintf(err, errsz, "original DL calls sub-DLs (unsupported)"); return NULL; }
            if (isGeom(op))
            {
                if (!inGeom)
                {
                    if (nsec >= PORT_MODEL_SECTIONS) { snprintf(err, errsz, "too many DL sections"); return NULL; }
                    secStart[nsec] = curStart; secEnd[nsec] = n; nsec++;
                    inGeom = 1;
                }
            }
            else if (inGeom)
            {
                inGeom = 0;
                curStart = n;
            }
            n++;
        }
        trailerStart = inGeom ? n : curStart;
    }
    if (nsec == 0) { snprintf(err, errsz, "original DL has no geometry"); return NULL; }

    /* 1b. OBJ sections: the ROM ones, plus extra ones (secN >= nsec) that copy
     *     a ROM section's render state (base=K) - e.g. one per hand texture */
    memset(secUsed, 0, sizeof(secUsed));
    memset(secHasVt, 0, sizeof(secHasVt));
    nout = nsec;
    for (i = 0; i < m->nc; i++)
    {
        const Corner *c = &m->c[i];
        if (c->dl != dl) continue;
        secUsed[c->sec] = 1;
        if (c->t >= 0) secHasVt[c->sec] = 1;
        if (c->sec + 1 > nout) nout = c->sec + 1;
    }
    for (s = 0; s < nout; s++)
    {
        secBase[s] = s < nsec ? s : (osec[s].base >= 0 ? osec[s].base : 0);
        if (s >= nsec && secUsed[s] && (osec[s].base >= nsec || secBase[s] >= nsec))
        {
            snprintf(err, errsz, "OBJ sec%d: base=%d but the model has %d section(s)", s, secBase[s], nsec);
            return NULL;
        }
    }

    /* 1c. per section: texture override and the UV scale */
    for (s = 0; s < nout; s++)
    {
        s32 b = secBase[s], k, romNum = 0, romAt = -1, w = 0, h = 0;
        char conv[80] = "";
        secTex[s] = 0;
        secAddTex[s] = -1;
        secWrap[s] = osec[s].seen ? osec[s].wrap : -1;
        secW[s] = secH[s] = 32;
        if (s >= nsec && !secUsed[s]) continue;
        /* the ROM texture in effect for this section: its own G_SETTEX, else the last one before it */
        for (k = secEnd[b] - 1; k >= 0 && romNum == 0; k--)
            if (OP(&orig[k]) == OP_SETTEX) { romNum = (s32) (orig[k].words.w1 & 0xfff); romAt = k; }
        if (osec[s].seen && osec[s].tex[0])
        {
            secTex[s] = portModelTexBmp(osec[s].tex, osec[s].fmt, &w, &h);
            if (secTex[s] != 0 && osec[s].mw > 0 && (osec[s].mw != w || osec[s].mh != h))
                portConLogf("ge: models: sec%d: %s.bmp is %dx%d, the MTL says %dx%d - using the picture\n", s, osec[s].tex, w, h, osec[s].mw, osec[s].mh);
        }
        else if (osec[s].seen && osec[s].rom > 0)
        {
            secTex[s] = osec[s].rom & 0xfff;
            /* Bond's gun hand (1793..1798) is drawn mirrored by every stock gun (wppk, tt33, ...) */
            if (secWrap[s] < 0 && secTex[s] >= 1793 && secTex[s] <= 1798) secWrap[s] = G_TX_MIRROR;
            if (osec[s].hasEnt && osec[s].ent.TextureID == (u32) secTex[s])
            {   /* the asset's table entry: size, and wrap (table flag 2 <-> DL mirror, e.g. 2241, 1793..) */
                w = osec[s].ent.Width; h = osec[s].ent.Height;
                if (secWrap[s] < 0) secWrap[s] = osec[s].ent.sflags == 2 ? G_TX_MIRROR : G_TX_WRAP;
            }
            else if (secHasVt[s] && !portModelTexSize(secTex[s], &w, &h)) w = h = 0;
        }
        else if (texbase != NULL && secUsed[s])
        {
            char rel[160];
            if (dl >= 0) snprintf(conv, sizeof(conv), "%s_dl%d_sec%d", texbase, dl, s);
            else         snprintf(conv, sizeof(conv), "%s_sec%d", texbase, s);
            snprintf(rel, sizeof(rel), "%s/%s.bmp", PORT_MODEL_DIR, conv);
            if (fileExists(rel)) secTex[s] = portModelTexBmp(conv, 0, &w, &h);
        }
        if ((secTex[s] != 0 || secWrap[s] >= 0))
        {
            s32 has = 0;
            for (k = secStart[b]; k < secEnd[b]; k++) has |= OP(&orig[k]) == OP_SETTEX;
            if (!has && romAt >= 0)
            {   /* v-piton: the state inherits its texture (PchrsniperrifleZ sec1): give
                 * it its own copy of the texture command in effect, then retarget that */
                secAddTex[s] = romAt;
            }
            else if (!has)
            {
                portConLogf("ge: models: sec%d: its ROM state has no texture command - texture option ignored\n", s);
                secTex[s] = 0; secWrap[s] = -1; w = h = 0;
            }
        }
        if (secTex[s] == 0 && secHasVt[s] && romNum > 0 && !portModelTexSize(romNum, &w, &h)) w = h = 0;
        if (secHasVt[s])
        {
            if (w > 0 && h > 0) { secW[s] = w; secH[s] = h; }
            else portConLogf("ge: models: sec%d: texture size unknown - UVs scaled for 32x32\n", s);
        }
    }

    /* 2. vertex storage: worst case one Vtx per corner */
    {
        s32 own = 0;
        for (i = 0; i < m->nc; i++) own += m->c[i].dl == dl;
        if (own == 0) { snprintf(err, errsz, "no faces for this DL"); return NULL; }
        vbuf = (Vtx *) portAllocHigh((u32) (own + 16) * sizeof(Vtx));
    }
    if (vbuf == NULL) { snprintf(err, errsz, "out of memory"); return NULL; }
    if (!PORT_IS_HOST_ADDR((uintptr_t) vbuf)) { snprintf(err, errsz, "vertex buffer below 0x10000000"); return NULL; }
    vp = vbuf;

    /* 2b. sub-unit precision: Vtx positions are s16 model units, and a title
     *     logo close-up at 1440p maps one unit to ~0.5 x 1.1 px - rounding to
     *     whole units visibly wobbles fine curves. Store positions scaled by a
     *     power of two (as far as s16 allows) and undo it with one uniform
     *     scale pushed on the modelview stack around each body. Uniform scale
     *     is invisible to lighting/texgen (the light directions are
     *     renormalised in model space). GE_MODEL_PRECISION=0 turns it off.
     *     Not for DLCOLLISION: its collision table shares the positions. */
    {
        float maxabs = 1.0f;
        const char *e = getenv("GE_MODEL_PRECISION");
        for (i = 0; i < m->nc; i++)
        {
            const float *pv = &m->v[m->c[i].v * 6];
            s32 j;
            if (m->c[i].dl != dl) continue;
            for (j = 0; j < 3; j++)
            {
                float a = pv[j] < 0 ? -pv[j] : pv[j];
                if (a > maxabs) maxabs = a;
            }
        }
        precScale = 1;
        while (precScale < 16 && maxabs * (float) (precScale * 2) <= 30000.0f) precScale *= 2;
        if ((e != NULL && e[0] == '0') || collide) precScale = 1;
        if (precScale > 1)
        {
            u32 *w;
            s32 d;
            precMtx = (Mtx *) portAllocHigh(sizeof(Mtx));
            if (precMtx == NULL || !PORT_IS_HOST_ADDR((uintptr_t) precMtx)) { snprintf(err, errsz, "out of memory"); return NULL; }
            memset(precMtx, 0, sizeof(Mtx));
            w = (u32 *) precMtx; /* s15.16: words 0..7 integer halves, 8..15 fractions; element (i,j) in word i*2+j/2, high half for even j */
            for (d = 0; d < 4; d++)
            {
                u32 fixed = d == 3 ? 0x10000u : (u32) (65536 / precScale);
                u32 ip = fixed >> 16, fp = fixed & 0xffff;
                s32 wi = d * 2 + d / 2;
                if ((d & 1) == 0) { w[wi] |= ip << 16; w[8 + wi] |= fp << 16; }
                else              { w[wi] |= ip;       w[8 + wi] |= fp; }
            }
        }
    }

    /* 3. per section: greedy batches of <=16 distinct vertices, one G_VTX each,
     *    then the batch's triangles packed 4 per G_TRI4 (in file order).
     *    A vertex is distinct per (position, normal, texcoord). */
    for (s = 0; s < nout; s++)
    {
        s32 cap, nb = 0, own = 0;
        Gfx *b;
        bodyLen[s] = 0;
        if (s >= nsec && !secUsed[s]) continue;
        for (i = 0; i < ntri; i++) own += m->c[i * 3].sec == s && m->c[i * 3].dl == dl;
        cap = own * 2 + 16; /* v-piton v6: room for the matrix push/pop + check margin on 1-tri sections */
        b = (Gfx *) portAllocHigh((u32) cap * sizeof(Gfx));
        if (b == NULL || !PORT_IS_HOST_ADDR((uintptr_t) b)) { snprintf(err, errsz, "out of memory"); return NULL; }
        body[s] = b;
        if (precMtx != NULL)
        {
            gSPMatrix(&b[nb], precMtx, G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH); nb++;
        }

        t = 0;
        while (t < ntri)
        {
            s32 keys[16][3], nk = 0, first, last, q, np = 0;
            u8 tri[3];
            u32 w0 = 0, w1 = 0;
            Vtx *batch = vp;

            while (t < ntri && (m->c[t * 3].sec != s || m->c[t * 3].dl != dl)) t++;
            if (t >= ntri) break;

            /* collect triangles until the 17th distinct vertex */
            first = t;
            for (; t < ntri; t++)
            {
                const Corner *c = &m->c[t * 3];
                s32 j, k, need = 0;
                if (c->sec != s || c->dl != dl) continue;
                for (j = 0; j < 3; j++)
                {
                    s32 hit = 0;
                    for (k = 0; k < nk; k++)
                        if (keys[k][0] == c[j].v && keys[k][1] == c[j].n && keys[k][2] == c[j].t) { hit = 1; break; }
                    /* duplicate corners inside one triangle */
                    for (k = 0; k < j && !hit; k++)
                        if (c[k].v == c[j].v && c[k].n == c[j].n && c[k].t == c[j].t) hit = 1;
                    need += !hit;
                }
                if (nk + need > 16) break;
                for (j = 0; j < 3; j++)
                {
                    s32 hit = 0;
                    for (k = 0; k < nk; k++)
                        if (keys[k][0] == c[j].v && keys[k][1] == c[j].n && keys[k][2] == c[j].t) { hit = 1; break; }
                    if (!hit)
                    {
                        const float *pv = &m->v[c[j].v * 6];
                        Vtx *o = &batch[nk];
                        memset(o, 0, sizeof(*o));
                        o->v.ob[0] = clampS16(pv[0] * (float) precScale);
                        o->v.ob[1] = clampS16(pv[1] * (float) precScale);
                        o->v.ob[2] = clampS16(pv[2] * (float) precScale);
                        if (c[j].t >= 0)
                        {   /* OBJ v points up, N64 t runs down the picture rows */
                            const float *pt = &m->vt[c[j].t * 2];
                            o->v.tc[0] = clampS16(pt[0] * (float) (secW[s] * 32));
                            o->v.tc[1] = clampS16((1.0f - pt[1]) * (float) (secH[s] * 32));
                        }
                        if (c[j].lit)
                        {
                            const float *pn = c[j].n >= 0 ? &m->vn[c[j].n * 3] : NULL;
                            o->v.cn[0] = normByte(pn ? pn[0] : 0.0f);
                            o->v.cn[1] = normByte(pn ? pn[1] : 0.0f);
                            o->v.cn[2] = normByte(pn ? pn[2] : 1.0f);
                        }
                        else
                        {
                            o->v.cn[0] = colByte(pv[3] < 0 ? 1.0f : pv[3]);
                            o->v.cn[1] = colByte(pv[4] < 0 ? 1.0f : pv[4]);
                            o->v.cn[2] = colByte(pv[5] < 0 ? 1.0f : pv[5]);
                        }
                        o->v.cn[3] = 0xFF;
                        keys[nk][0] = c[j].v; keys[nk][1] = c[j].n; keys[nk][2] = c[j].t; nk++;
                    }
                }
            }
            last = t;
            vp += nk;

            if (collide)
            {   /* segment 4 = the node's (rw) vertex array, as the ROM DLCOLLISION DLs do */
                gSPVertex(&b[nb], (Vtx *) (uintptr_t) (0x04000000u + (u32) (batch - vbuf) * (u32) sizeof(Vtx)), nk, 0); nb++;
            }
            else
            {
                gSPVertex(&b[nb], batch, nk, 0); nb++;
            }
            loads++;
            for (q = first; q < last; q++)
            {
                const Corner *c = &m->c[q * 3];
                s32 j, k;
                if (c->sec != s || c->dl != dl) continue;
                for (j = 0; j < 3; j++)
                {
                    for (k = 0; k < nk; k++)
                        if (keys[k][0] == c[j].v && keys[k][1] == c[j].n && keys[k][2] == c[j].t) break;
                    tri[j] = (u8) k;
                }
                if (tri[0] == 0 && tri[1] == 0 && tri[2] == 0) continue; /* degenerate (and the TRI4 "empty" code) */
                w1 |= ((u32) tri[0] << (8 * np)) | ((u32) tri[1] << (8 * np + 4));
                w0 |= (u32) tri[2] << (4 * np);
                np++;
                tris++;
                if (np == 4)
                {
                    b[nb].words.w0 = ((u32) OP_TRI4 << 24) | w0; b[nb].words.w1 = w1; nb++;
                    np = 0; w0 = w1 = 0;
                }
            }
            if (np > 0)
            {
                b[nb].words.w0 = ((u32) OP_TRI4 << 24) | w0; b[nb].words.w1 = w1; nb++;
            }
            if (nb + 8 > cap) { snprintf(err, errsz, "internal: body overflow"); return NULL; }
        }
        if (precMtx != NULL)
        {
            gSPPopMatrix(&b[nb], G_MTX_MODELVIEW); nb++;
        }
        bodyLen[s] = nb;
        gSPEndDisplayList(&b[nb]); nb++;
    }

    /* 4. top-level DL: (base) state sections with G_DL calls (inline for
     *    DLCOLLISION), then the trailer. A section with its own texture gets
     *    its G_SETTEX number (and wrap mode) rewritten; the rest stays the ROM's. */
    ntop = 0;
    for (s = 0; s < nout; s++)
    {
        if (s >= nsec && !secUsed[s]) continue;
        ntop += (secEnd[secBase[s]] - secStart[secBase[s]]) + (collide ? bodyLen[s] : 1) + (secAddTex[s] >= 0);
    }
    ntop += (n - trailerStart) + 1;
    top = (Gfx *) portAllocHigh((u32) ntop * sizeof(Gfx));
    if (top == NULL || !PORT_IS_HOST_ADDR((uintptr_t) top)) { snprintf(err, errsz, "out of memory"); return NULL; }
    {
        Gfx *g = top;
        for (s = 0; s < nout; s++)
        {
            const s32 b = secBase[s], len = secEnd[b] - secStart[b];
            s32 k, last = -1;
            if (s >= nsec && !secUsed[s]) continue;
            memcpy(g, &orig[secStart[b]], (size_t) len * sizeof(Gfx));
            for (k = 0; k < len; k++) if (OP(&g[k]) == OP_SETTEX) last = k;
            if (secAddTex[s] >= 0) { g[len] = orig[secAddTex[s]]; last = len; }
            if (last >= 0 && secTex[s] != 0)
            {
                u32 w0 = g[last].words.w0;
                g[last].words.w1 = (g[last].words.w1 & 0xff000000u) | (u32) (secTex[s] & 0xfff); /* no detail texture */
                if ((w0 & 7) == TEXTURETYPE_DETAIL) w0 = (w0 & ~7u) | TEXTURETYPE_MIPMAP;
                g[last].words.w0 = w0;
            }
            if (last >= 0 && secWrap[s] >= 0)
            {
                g[last].words.w0 = (g[last].words.w0 & ~(0xfu << 20)) | ((u32) secWrap[s] << 22) | ((u32) secWrap[s] << 20);
            }
            g += len + (secAddTex[s] >= 0);
            if (collide)
            {
                memcpy(g, body[s], (size_t) bodyLen[s] * sizeof(Gfx));
                g += bodyLen[s];
            }
            else
            {
                gSPDisplayList(g, body[s]); g++;
            }
        }
        memcpy(g, &orig[trailerStart], (size_t) (n - trailerStart) * sizeof(Gfx));
        g += n - trailerStart;
        gSPEndDisplayList(g); g++;
    }

    r->verts = vbuf;
    r->numVerts = (u32) (vp - vbuf);
    r->precScale = precScale;
    *outTris = tris;
    *outLoads = loads;
    return top;
}

/* "PgoldeneyelogoZ" -> "goldeneyelogo", "GpitongunZ" -> "pitongun" */
static void modelBaseName(const char *in, char *out, size_t outsz)
{
    size_t len = pmLen(in), i, o = 0;
    size_t b = 0, e = len;
    if (len > 2 && (in[0] == 'P' || in[0] == 'G' || in[0] == 'C') && in[len - 1] == 'Z') { b = 1; e = len - 1; }
    for (i = b; i < e && o + 1 < outsz; i++) out[o++] = (char) tolower((unsigned char) in[i]);
    out[o] = 0;
}

static ObjMesh *objNew(void)
{
    return (ObjMesh *) calloc(1, sizeof(ObjMesh));
}

/* v-piton: DLCOLLISION tables for the new mesh. Collision vertices = the
 * distinct positions (index = the first vertex there), point usage = the
 * chain of later vertices at the same position, -1 terminated. */
static s32 buildCollision(ModelRepl *r, char *err, size_t errsz)
{
    const u32 nv = r->numVerts;
    Vertex *v = (Vertex *) r->verts;
    s16 *pu;
    Vertex *cv;
    s32 ncv = 0;
    u32 i, j;

    if (nv == 0 || nv > 0x7fff) { snprintf(err, errsz, "%u vertices (DLCOLLISION max 32767)", (unsigned) nv); return 0; }
    pu = (s16 *) portAllocHigh(nv * sizeof(s16));
    cv = (Vertex *) portAllocHigh(nv * sizeof(Vertex));
    if (pu == NULL || cv == NULL) { snprintf(err, errsz, "out of memory"); return 0; }
    for (i = 0; i < nv; i++) pu[i] = -1;
    for (i = 0; i < nv; i++)
    {
        s32 seen = 0;
        for (j = 0; j < i && !seen; j++)
            seen = v[j].coord.x == v[i].coord.x && v[j].coord.y == v[i].coord.y && v[j].coord.z == v[i].coord.z;
        if (seen) continue;
        memset(&cv[ncv], 0, sizeof(Vertex));
        cv[ncv].coord = v[i].coord;
        cv[ncv].index = (s16) i;
        cv[ncv].CollisionRelatedNode = NULL;
        cv[ncv].CollisionRelatedIndex = -1;
        cv[ncv].CollisionReserved = 0;
        ncv++;
        {   /* chain i -> next same-position vertex -> ... */
            u32 prev = i;
            for (j = i + 1; j < nv; j++)
                if (v[j].coord.x == v[i].coord.x && v[j].coord.y == v[i].coord.y && v[j].coord.z == v[i].coord.z)
                {
                    pu[prev] = (s16) j;
                    prev = j;
                }
        }
    }
    r->colVerts = cv;
    r->numColVerts = (s16) ncv;
    r->pointUsage = pu;
    return 1;
}

static void meshBounds(ModelRepl *r)
{
    u32 i;
    f32 rad = 0.0f;
    for (i = 0; i < 6; i++) r->bounds[i] = 0.0f;
    for (i = 0; i < r->numVerts; i++)
    {
        const f32 x = (f32) r->verts[i].v.ob[0] / (f32) r->precScale;
        const f32 y = (f32) r->verts[i].v.ob[1] / (f32) r->precScale;
        const f32 z = (f32) r->verts[i].v.ob[2] / (f32) r->precScale;
        const f32 d = sqrtf(x * x + y * y + z * z);
        if (i == 0 || x < r->bounds[0]) r->bounds[0] = x;
        if (i == 0 || x > r->bounds[1]) r->bounds[1] = x;
        if (i == 0 || y < r->bounds[2]) r->bounds[2] = y;
        if (i == 0 || y > r->bounds[3]) r->bounds[3] = y;
        if (i == 0 || z < r->bounds[4]) r->bounds[4] = z;
        if (i == 0 || z > r->bounds[5]) r->bounds[5] = z;
        if (d > rad) rad = d;
    }
    r->radius = rad;
}

static ModelNode *nextNode(ModelNode *n)
{
    if (n->Child != NULL) return n->Child;
    while (n != NULL && n->Next == NULL) n = n->Parent;
    return n != NULL ? n->Next : NULL;
}

/* v-piton: the stock BBOX, kept for the union of a non-collision prop */
static void snapBounds(const ModelFileHeader *hdr, ModelRepl *r)
{
    ModelNode *n;
    for (n = hdr->RootNode; n != NULL && !r->haveOrigBounds; n = nextNode(n))
    {
        if ((n->Opcode & 0xff) == MODELNODE_OPCODE_BBOX && n->Data != NULL)
        {
            const struct bbox *b = &n->Data->BoundingBox.Bounds;
            r->origBounds[0] = b->xmin; r->origBounds[1] = b->xmax; r->origBounds[2] = b->ymin;
            r->origBounds[3] = b->ymax; r->origBounds[4] = b->zmin; r->origBounds[5] = b->zmax;
            r->haveOrigBounds = 1;
        }
    }
}

static f32 meshDistFrom(const ModelRepl *r, const coord3d *o)
{
    u32 i;
    f32 best = 0.0f;
    for (i = 0; i < r->numVerts; i++)
    {
        const f32 x = (f32) r->verts[i].v.ob[0] / (f32) r->precScale - o->x;
        const f32 y = (f32) r->verts[i].v.ob[1] / (f32) r->precScale - o->y;
        const f32 z = (f32) r->verts[i].v.ob[2] / (f32) r->precScale - o->z;
        const f32 d = x * x + y * y + z * z;
        if (d > best) best = d;
    }
    return sqrtf(best);
}

/* v-piton: BBOX and culling radii follow the new mesh (v3-style OBJs and
 * DLCOLLISION props).
 *   BBOX: a DLCOLLISION prop gets the mesh bounds (its collision is the mesh);
 *         any other prop the union of the stock box and the mesh, so pickup /
 *         collision never shrink.
 *   radius (GROUP / GROUPSIMPLE, header): never below the stock value, and at
 *         least the mesh's reach both from the model origin (what the stock
 *         radii measure: PchrsniperrifleZ 616.9 = max |v| 617) and from the
 *         node's Origin (PchrsniperrifleZ: 666.7), plus one unit. */
static void noteStockHeader(ModelFileHeader *hdr);
static void applyBounds(ModelFileHeader *hdr, const ModelRepl *r)
{
    static const coord3d zero = {{{0.0f, 0.0f, 0.0f}}};
    ModelNode *n;
    f32 rad;
    noteStockHeader(hdr);
    rad = hdr->BoundingVolumeRadius;
    for (n = hdr->RootNode; n != NULL; n = nextNode(n))
    {
        const s32 op = n->Opcode & 0xff;
        if (n->Data == NULL) continue;
        if (op == MODELNODE_OPCODE_BBOX)
        {
            struct bbox *b = &n->Data->BoundingBox.Bounds;
            f32 v[6];
            s32 i;
            for (i = 0; i < 6; i++)
            {
                v[i] = r->bounds[i];
                if (!r->collide && r->haveOrigBounds)
                    v[i] = (i & 1) ? (r->origBounds[i] > v[i] ? r->origBounds[i] : v[i]) : (r->origBounds[i] < v[i] ? r->origBounds[i] : v[i]);
            }
            b->xmin = v[0]; b->xmax = v[1]; b->ymin = v[2]; b->ymax = v[3]; b->zmin = v[4]; b->zmax = v[5];
        }
        else if (op == MODELNODE_OPCODE_GROUP || op == MODELNODE_OPCODE_GROUPSIMPLE)
        {
            f32 *gr = op == MODELNODE_OPCODE_GROUP ? &n->Data->Group.BoundingVolumeRadius : &n->Data->GroupSimple.BoundingVolumeRadius;
            const coord3d *o = op == MODELNODE_OPCODE_GROUP ? &n->Data->Group.Origin : &n->Data->GroupSimple.Origin;
            f32 need = meshDistFrom(r, o);
            const f32 d0 = meshDistFrom(r, &zero);
            if (d0 > need) need = d0;
            need += 1.0f;
            if (*gr < need) *gr = need;
            if (*gr > rad) rad = *gr;
        }
    }
    if (r->radius + 1.0f > rad) rad = r->radius + 1.0f;
    hdr->BoundingVolumeRadius = rad;
}

/* v-piton: the header texture table of a v3-style OBJ = exactly the ROM
 * textures its new top DL names (the stock entries the mesh no longer uses go,
 * e.g. GpitongunZ's 1025/197, PchrsniperrifleZ's 764/2290..2292), so the texture
 * pass preloads them - HD t0NNNN.bmp included - like a stock model does and the
 * load-hitch pacing prices them. Entry per texture: the MTL's "# {IMAGE_N, ...}"
 * comment, else the model's own entry, else as the PP7 lists its hand
 * {N, w, h, 0x06, 0x0, 0x02, 0x2, 0x2}. Own pictures (>= MAX_TEXTURES) never go
 * in: a value that large reads as an already converted pointer there. No ROM
 * texture named (e.g. the glove variant) = the table stays as it is. */
static void buildTexTable(ModelRepl *r, const ModelFileHeader *hdr, const Gfx *top, const ObjMesh *m)
{
    s32 num[PORT_MODEL_SECTIONS * 2], n = 0, k, i;
    if (!r->extended) return;
    for (k = 0; k < 0x4000 && OP(&top[k]) != (u8) G_ENDDL; k++)
    {
        s32 x, have = 0;
        if (OP(&top[k]) != OP_SETTEX) continue;
        x = (s32) (top[k].words.w1 & 0xfff);
        if (x <= 0 || x >= (s32) MAX_TEXTURES) continue;
        for (i = 0; i < n && !have; i++) have = num[i] == x;
        if (!have && n < (s32) (sizeof(num) / sizeof(num[0]))) num[n++] = x;
    }
    if (n == 0) return;
    r->numTex = n;
    r->texSnap = (ModelFileTextures *) portAllocHigh((u32) n * sizeof(ModelFileTextures));
    r->texTab = (ModelFileTextures *) portAllocHigh((u32) n * sizeof(ModelFileTextures));
    if (r->texSnap == NULL || r->texTab == NULL) { r->texSnap = r->texTab = NULL; r->numTex = 0; return; }
    for (i = 0; i < n; i++)
    {
        ModelFileTextures *e = &r->texSnap[i];
        s32 d, s, found = 0, w = 32, h = 32;
        for (d = 0; d <= PORT_MODEL_NODES && !found; d++)
            for (s = 0; s < PORT_MODEL_SECTIONS && !found; s++)
                if (m->sec[d][s].hasEnt && m->sec[d][s].ent.TextureID == (u32) num[i]) { *e = m->sec[d][s].ent; found = 1; }
        for (k = 0; k < hdr->numtextures && !found; k++)
            if (hdr->Textures[k].TextureID == (u32) num[i]) { *e = hdr->Textures[k]; found = 1; }
        if (found) continue;
        portModelTexSize(num[i], &w, &h);
        memset(e, 0, sizeof(*e));
        e->TextureID = (u32) num[i];
        e->Width = (u8) w; e->Height = (u8) h;
        e->MipMapTiles = 0x06; e->Type = 0; e->RenderDepth = G_IM_SIZ_16b;
        e->sflags = 0x2; e->tflags = 0x2;
    }
}

/* v0.3.1 (Rudi: v0.3 crashed when Arkhangelsk was started a second time): the header of a ROM-served model is a
 * static record that the loader (objecthandler_2.c) reads on EVERY load - numtextures places Textures[] and the
 * RootNode inside the freshly loaded file. applyTexTable / applyBounds below change numtextures and the radius for
 * the replacement, so the next load of the same file (a restart, Mission Select again, a weapon reload) found the
 * root numtextures-delta x 12 bytes off (PchrsniperrifleZ: the BBOX node became the root -> no BBOX -> NULL deref in
 * moveToPad, signal 11). The stock values are remembered per header the first time and put back by
 * portModelHeaderPristine before every load, so each load starts from the stock header again. */
#define PORT_MODEL_HDRS 64
/* v0.3.1 (weapon switch fix): keyed by header AND model file name. The hand weapons all load through ONE header
 * per hand (gun.c copies the item's stock header into copy_of_body_obj_header[hand] before every load), so the
 * address alone matched the next weapon too: after the Piton Gun the fist / PPK got the Piton's numtextures ->
 * root off -> 0 verts ("could not be converted - rendering nothing", or a SIGSEGV in modelGetNodeRwData). */
static struct { ModelFileHeader *hdr; char name[32]; s16 numtextures; f32 radius; ModelFileTextures *tex; } s_Hdr[PORT_MODEL_HDRS];
static s32 s_NumHdr;
static const char *s_CurName = "";   /* the ROM file being replaced (portModelReplaceCompiled) */
static void noteStockHeader(ModelFileHeader *hdr)
{
    s32 i;
    for (i = 0; i < s_NumHdr; i++) if (s_Hdr[i].hdr == hdr && strcmp(s_Hdr[i].name, s_CurName) == 0) return;
    if (s_NumHdr >= PORT_MODEL_HDRS) { portConLogf("ge: models: header table full - a reload may misplace the model root\n"); return; }
    s_Hdr[s_NumHdr].hdr = hdr; snprintf(s_Hdr[s_NumHdr].name, sizeof s_Hdr[s_NumHdr].name, "%s", s_CurName);
    s_Hdr[s_NumHdr].numtextures = hdr->numtextures;
    s_Hdr[s_NumHdr].radius = hdr->BoundingVolumeRadius; s_Hdr[s_NumHdr].tex = hdr->Textures; s_NumHdr++;
}
/** objecthandler_2.c, before the model file `name` is (re)loaded into hdr: that model's stock header counts again.
 *  Only for the same file - another model loaded through the same header (the hand weapons) is left alone. 1 = restored. */
s32 portModelHeaderPristine(ModelFileHeader *hdr, const char *name)
{
    s32 i;
    if (name == NULL) return 0;
    for (i = 0; i < s_NumHdr; i++)
    {
        if (s_Hdr[i].hdr != hdr || strcmp(s_Hdr[i].name, name) != 0) continue;
        hdr->numtextures = s_Hdr[i].numtextures;
        hdr->BoundingVolumeRadius = s_Hdr[i].radius;
        hdr->Textures = s_Hdr[i].tex;
        return 1;
    }
    return 0;
}

/* v0.3.1: a ROM-served model that did not convert (objecthandler_2.c renders nothing) - counted for arkcheck */
static s32 s_ConvFail;
void portModelConvFailNote(const char *n) { s_ConvFail++; portConLogf("ge: models: conversion failure #%d (%s)\n", (int) s_ConvFail, n ? n : "?"); }
s32 portModelConvFailCount(void) { return s_ConvFail; }

static void applyTexTable(ModelFileHeader *hdr, const ModelRepl *r)
{
    s32 i;
    if (r->texTab == NULL) return;   /* (a live swap too: its texture pass follows, portModelHqLive) */
    noteStockHeader(hdr);
    for (i = 0; i < r->numTex; i++) r->texTab[i] = r->texSnap[i]; /* texLoad turns IDs into pointers */
    hdr->Textures = r->texTab;
    hdr->numtextures = r->numTex;
}

/** v-piton: the muzzle point an OBJ recorded ("# muzzle point (beam origin) = (x, y, z)"). 1 = known. */
s32 portModelMuzzle(const char *base, f32 *out)
{
    s32 i;
    for (i = 0; i < PORT_MODEL_MUZZLES; i++)
    {
        if (s_Muzzle[i].set && strcmp(s_Muzzle[i].base, base) == 0)
        {
            out[0] = s_Muzzle[i].p[0]; out[1] = s_Muzzle[i].p[1]; out[2] = s_Muzzle[i].p[2];
            return 1;
        }
    }
    return 0;
}

static void noteMuzzle(const char *base, const ObjMesh *m)
{
    s32 i;
    if (!m->hasMuzzle) return;
    for (i = 0; i < PORT_MODEL_MUZZLES; i++)
    {
        if (!s_Muzzle[i].set || strcmp(s_Muzzle[i].base, base) == 0)
        {
            snprintf(s_Muzzle[i].base, sizeof(s_Muzzle[i].base), "%s", base);
            s_Muzzle[i].p[0] = m->muzzle[0]; s_Muzzle[i].p[1] = m->muzzle[1]; s_Muzzle[i].p[2] = m->muzzle[2];
            s_Muzzle[i].set = 1;
            return;
        }
    }
}

/* the replacement a node record draws right now (by its vertex table), NULL = none */
static ModelRepl *replOfVerts(const void *verts)
{
    s32 i;
    if (verts == NULL) return NULL;
    for (i = 0; i < PORT_MODEL_CACHE; i++)
        if (s_Repl[i].tried && s_Repl[i].top != NULL && !s_Repl[i].multi && (const void *) s_Repl[i].verts == verts) return &s_Repl[i];
    return NULL;
}

extern union ModelRwData *modelGetNodeRwData(Model *inst, ModelNode *node);

/** Which OBJ one model instance draws (DLCOLLISION: by its rw data, else the
 *  header record): "Data/Models/<obj>.obj", NULL = the ROM mesh. Diagnostics. */
const char *portModelInstObj(Model *m)
{
    ModelNode *node;
    s32 cnt, cc;
    const ModelRepl *r;
    if (m == NULL || m->obj == NULL || m->obj->RootNode == NULL) return NULL;
    node = findSingleDlNode(m->obj->RootNode, &cnt);
    if (node != NULL && node->Data != NULL) return (r = replOfVerts(node->Data->DisplayList.Vertices)) != NULL ? r->name : NULL;
    if (cnt != 0 || (node = findSingleColNode(m->obj->RootNode, &cc)) == NULL || node->Data == NULL) return NULL;
    r = replOfVerts(modelGetNodeRwData(m, node)->DisplayListCollisions.Vertices);
    return r != NULL ? r->name : NULL;
}

/**
 * Called by load_object_fill_header for compiled-in model files, after the
 * pointer promote and before the texture pass, and (v-piton) for ROM-served
 * G/C/P files after their conversion + promote. Safe on every load: the build
 * happens once per OBJ file, and every later load just points the node at the
 * cached DL again.
 */
void portModelReplaceCompiled(ModelFileHeader *hdr, const char *name)
{
    static s32 disabled = -1;
    ModelRepl *r = NULL;
    ModelNode *node;
    struct ModelRoData_DisplayListRecord *rec;
    s32 i, cnt;
    char base[64], obj[64], rel[128];

    s_CurName = name != NULL ? name : "";   /* v0.3.1: noteStockHeader keys on it */
    if (disabled < 0)
    {
        const char *e = getenv("GE_NOMODELS");
        disabled = e != NULL && e[0] != '0';
    }
    if (hdr == NULL || name == NULL || hdr->RootNode == NULL || disabled) return;

    /* mines only: the OBJ for this model (mod_mines.c: mod on, one of the six
     * mine models, HQ / low-poly per mines_hq); anything else stays ROM */
    modelBaseName(name, base, sizeof(base));
    {
        const char *v = portMinesObjFor(base);
        if (v == NULL) return;
        snprintf(obj, sizeof(obj), "%s", v);
        snprintf(rel, sizeof(rel), "%s/%s.obj", PORT_MODEL_DIR, obj);
    }

    for (i = 0; i < PORT_MODEL_CACHE; i++)
    {
        if (s_Repl[i].tried && strcmp(s_Repl[i].name, rel) == 0) { r = &s_Repl[i]; break; }
    }
    for (i = 0; r == NULL && i < s_NumMiss; i++)
    {
        if (strcmp(s_Miss[i], rel) == 0) return; /* v-piton: known to have no OBJ */
    }

    if (r == NULL)
    {
        char err[160] = "";
        ObjMesh *m;
        s32 rc;
        u32 tris = 0, loads = 0;

        for (i = 0; i < PORT_MODEL_CACHE && s_Repl[i].tried; i++) {}
        if (i == PORT_MODEL_CACHE)
        {
            static s32 warned;
            if (!warned++) portConLogf("ge: models: replacement cache full (%d) - %s keeps the ROM model\n", PORT_MODEL_CACHE, rel);
            return;
        }
        r = &s_Repl[i];
        memset(r, 0, sizeof(*r));
        r->tried = 1;
        snprintf(r->name, sizeof(r->name), "%s", rel);

        m = objNew();
        if (m == NULL) return;
        rc = objLoad(portRootPath(rel), m, err, sizeof(err));
        if (rc == 0)
        {   /* no replacement file: ROM model, silently. v-piton: the slot is
             * freed again - with every served G/C/P model passing through here
             * a remembered miss filled the 16 slots before the first OBJ - and
             * the miss goes to its own list so the next load skips the fopen */
            objFree(m);
            memset(r, 0, sizeof(*r));
            if (s_NumMiss < PORT_MODEL_MISSES) snprintf(s_Miss[s_NumMiss++], sizeof(s_Miss[0]), "%s", rel);
            return;
        }
        if (rc < 0)
        {
            portConLogf("ge: models: %s: %s - using the ROM model\n", rel, err);
            free(m);
            return;
        }
        noteMuzzle(base, m);
        for (i = 0; i < m->nc && m->c[i].dl < 0; i++) {}
        if (i < m->nc)
        {
            /* multi-node model (e.g. the BSP-sorted PnintendologoZ): every DL
             * node keeps its own state/matrix and BSP place, only its geometry
             * runs are re-tessellated from the faces tagged dl<K>. */
            ModelNode *nodes[PORT_MODEL_NODES];
            s32 k, nrep = 0;
            u32 vin = 0, vout = 0;
            cnt = findDlNodes(hdr->RootNode, nodes, PORT_MODEL_NODES);
            for (i = 0; i < m->nc; i++)
                if (m->c[i].dl < 0 || m->c[i].dl >= cnt) break;
            if (cnt > PORT_MODEL_NODES || i < m->nc)
            {
                portConLogf("ge: models: %s: OBJ addresses DL nodes the model does not have (%d nodes) - using the ROM model\n", rel, cnt);
                objFree(m);
                return;
            }
            r->multi = 1;
            r->nnodes = cnt;
            for (k = 0; k < cnt; k++)
            {
                u32 t1 = 0, l1 = 0;
                rec = &nodes[k]->Data->DisplayList;
                for (i = 0; i < m->nc && m->c[i].dl != k; i++) {}
                if (i == m->nc || nodes[k]->Data == NULL) continue;
                r->mtop[k] = buildReplacement(r, rec->Primary, m, k, obj, 0, err, sizeof(err), &t1, &l1);
                if (r->mtop[k] == NULL)
                {
                    /* all or nothing: a half-replaced model would mix two meshes */
                    portConLogf("ge: models: %s: DL node %d: %s - using the ROM model\n", rel, k, err);
                    memset(r->mtop, 0, sizeof(r->mtop));
                    nrep = 0;
                    break;
                }
                r->mverts[k] = r->verts;
                r->mnum[k] = r->numVerts;
                vin += rec->numVertices; vout += r->numVerts; tris += t1; loads += l1; nrep++;
            }
            if (nrep > 0)
                portConLogf("ge: models: %s replaced from %s (%d of %d DL nodes, %u -> %u verts, %u tris, %u loads)\n", name, rel,
                            (int) nrep, (int) cnt, (unsigned) vin, (unsigned) vout, (unsigned) tris, (unsigned) loads);
            objFree(m);
            r->top = nrep > 0 ? r->mtop[0] : NULL; /* non-NULL = active */
            if (nrep > 0 && r->top == NULL) r->top = (Gfx *) 1;
            goto apply;
        }
        node = findSingleDlNode(hdr->RootNode, &cnt);
        if (node == NULL && cnt == 0)
        {   /* v-piton: a world/pickup prop (GROUP -> BBOX -> DLCOLLISION) */
            s32 ccnt;
            node = findSingleColNode(hdr->RootNode, &ccnt);
            if (node != NULL) r->collide = 1;
        }
        if (node == NULL || node->Data == NULL)
        {
            portConLogf("ge: models: %s: model has %d DL nodes (need exactly 1, or a single DLCOLLISION) - using the ROM model\n", rel, cnt);
            objFree(m);
            return;
        }
        rec = &node->Data->DisplayList;   /* Primary/Secondary lead both record types */
        /* DLCOLLISION with a Secondary DL (PchrdoordecoderZ's side tab): its
         * G_VTX use segment 4 = the vertex table, which the replacement swaps
         * for the new mesh, so the Secondary would draw garbage. It gets a copy
         * without geometry and texture loads (render state only); collision
         * comes from the Primary/collision table as before. A Secondary that
         * calls sub-DLs still keeps the ROM model. */
        if (r->collide && node->Data->DisplayListCollisions.Secondary != NULL)
        {
            Gfx *sec = node->Data->DisplayListCollisions.Secondary;
            s32 sg = dlHasGeom(sec);
            if (sg > 0) r->colSec = dlStateCopyNoTex(sec);
            if (sg < 0 || (sg > 0 && r->colSec == NULL))
            {
                portConLogf("ge: models: %s: cannot split the DLCOLLISION secondary DL - using the ROM model\n", rel);
                objFree(m);
                return;
            }
        }
        r->origPrimary = rec->Primary;
        r->extended = m->anyVt || m->mtllib[0] != 0;
        /* held mines (GremotemineZ / GtimedmineZ): the mesh is in the Secondary
         * DL. Taken when the OBJ asks for it ("#@dl secondary") or the Primary
         * has no geometry at all (which used to fail); other models unchanged. */
        if (!r->collide && rec->Secondary != NULL && dlHasGeom(rec->Secondary) > 0 &&
            (m->wantSec || dlHasGeom(rec->Primary) == 0))
        {
            s32 pg = dlHasGeom(rec->Primary);
            r->useSec = 1;
            if (pg > 0) r->otherDl = dlStateCopy(rec->Primary);
            if (pg < 0 || (pg > 0 && r->otherDl == NULL))
            {
                portConLogf("ge: models: %s: cannot split the Primary DL - using the ROM model\n", rel);
                objFree(m);
                return;
            }
        }
        else if (m->wantSec)
        {
            portConLogf("ge: models: %s: \"#@dl secondary\" but the model has no Secondary geometry - using the ROM model\n", rel);
            objFree(m);
            return;
        }
        snapBounds(hdr, r);
        r->top = buildReplacement(r, r->useSec ? rec->Secondary : rec->Primary, m, -1, obj, r->collide, err, sizeof(err), &tris, &loads);
        if (r->top != NULL && r->collide && !buildCollision(r, err, sizeof(err))) r->top = NULL;
        if (r->top == NULL)
        {
            portConLogf("ge: models: %s: %s - using the ROM model\n", rel, err);
        }
        else
        {
            meshBounds(r);
            buildTexTable(r, hdr, r->top, m);
            if (r->collide)
                portConLogf("ge: models: %s replaced from %s (DLCOLLISION, %d -> %u verts, %d collision verts, %u tris, %u loads)\n",
                            name, rel, (int) node->Data->DisplayListCollisions.numVertices, (unsigned) r->numVerts,
                            (int) r->numColVerts, (unsigned) tris, (unsigned) loads);
            else
                portConLogf("ge: models: %s replaced from %s (%s%d -> %u verts, %u tris, %u loads, 1/%d unit precision)\n", name, rel,
                            r->useSec ? "secondary DL, " : "", (int) rec->numVertices, (unsigned) r->numVerts, (unsigned) tris,
                            (unsigned) loads, (int) r->precScale);
        }
        objFree(m);
        if (r->top != NULL && getenv("GE_MODELDEBUG") != NULL)
        {
            Gfx *g = r->top;
            u32 k;
            s32 mn[3] = {99999, 99999, 99999}, mx[3] = {-99999, -99999, -99999};
            for (k = 0; k < 64; k++)
            {
                portConLogf("ge: models: top[%u] %08x %08x\n", (unsigned) k, (unsigned) g[k].words.w0, (unsigned) g[k].words.w1);
                if (OP(&g[k]) == (u8) G_ENDDL) break;
                if (OP(&g[k]) == G_DL)
                {
                    Gfx *b = (Gfx *) (uintptr_t) g[k].words.w1;
                    u32 q;
                    for (q = 0; q < 6; q++)
                        portConLogf("ge: models:   body[%u] %08x %08x\n", (unsigned) q, (unsigned) b[q].words.w0, (unsigned) b[q].words.w1);
                }
            }
            for (k = 0; k < r->numVerts; k++)
            {
                s32 a;
                for (a = 0; a < 3; a++)
                {
                    if (r->verts[k].v.ob[a] < mn[a]) mn[a] = r->verts[k].v.ob[a];
                    if (r->verts[k].v.ob[a] > mx[a]) mx[a] = r->verts[k].v.ob[a];
                }
            }
            portConLogf("ge: models: vtx bbox x %d..%d y %d..%d z %d..%d; v0 %d %d %d cn %02x %02x %02x %02x\n",
                        mn[0], mx[0], mn[1], mx[1], mn[2], mx[2], r->verts[0].v.ob[0], r->verts[0].v.ob[1], r->verts[0].v.ob[2],
                        r->verts[0].v.cn[0], r->verts[0].v.cn[1], r->verts[0].v.cn[2], r->verts[0].v.cn[3]);
        }
    }

apply:
    if (r->top == NULL) return;
    if (r->multi)
    {
        ModelNode *nodes[PORT_MODEL_NODES];
        s32 k;
        if (findDlNodes(hdr->RootNode, nodes, PORT_MODEL_NODES) != r->nnodes) return;
        for (k = 0; k < r->nnodes; k++)
        {
            if (r->mtop[k] == NULL || nodes[k]->Data == NULL) continue;
            rec = &nodes[k]->Data->DisplayList;
            rec->Primary = r->mtop[k];
            rec->Vertices = (Vertex *) r->mverts[k];
            rec->numVertices = (u16) (r->mnum[k] > 0xFFFF ? 0xFFFF : r->mnum[k]);
        }
        return;
    }
    if (r->collide)
    {
        ModelRoData_DisplayList_CollisionRecord *col;
        s32 ccnt;
        node = findSingleDlNode(hdr->RootNode, &cnt);
        if (node != NULL || cnt != 0) return;
        node = findSingleColNode(hdr->RootNode, &ccnt);
        if (node == NULL || node->Data == NULL) return;
        col = &node->Data->DisplayListCollisions;
        /* every load: a ROM-served file arrives freshly converted */
        col->Primary = r->top;
        if (r->colSec != NULL) col->Secondary = r->colSec;
        col->Vertices = (Vertex *) r->verts;
        col->numVertices = (s16) r->numVerts;
        col->CollisionVertices = r->colVerts;
        col->numCollisionVertices = r->numColVerts;
        col->PointUsage = r->pointUsage;
        applyBounds(hdr, r);
        applyTexTable(hdr, r);
        return;
    }
    node = findSingleDlNode(hdr->RootNode, &cnt);
    if (node == NULL || node->Data == NULL) return;
    rec = &node->Data->DisplayList;
    /* every load: the node may still hold last visit's converted copy */
    if (r->useSec)
    {
        rec->Secondary = r->top;
        if (r->otherDl != NULL) rec->Primary = r->otherDl;
    }
    else
        rec->Primary = r->top;
    rec->Vertices = (Vertex *) r->verts;
    rec->numVertices = (u16) (r->numVerts > 0xFFFF ? 0xFFFF : r->numVerts);
    if (r->extended) applyBounds(hdr, r); /* v-piton: v3-style OBJs only, older ones as before */
    applyTexTable(hdr, r);
}


/**
 * Which OBJ replacement a loaded single-DL model is drawing right now:
 * "Data/Models/<obj>.obj", or NULL for the ROM mesh (no file, GE_NOMODELS,
 * mod off, a failed build). Dynamic overlays (port_mineprops.c) use it so
 * they never float over a stock model, and to pick the HQ/LQ layout.
 * mtxCmd (may be NULL): receives the replacement's first modelview LOAD
 * (no push), so an overlay draws in exactly the node's matrix; none = NULL.
 */
static s32 findMtxCmd(const Gfx *g, Gfx *out, s32 depth)
{
    s32 n;
    for (n = 0; n <= 0x4000 && OP(&g[n]) != (u8) G_ENDDL; n++)
    {
        if (OP(&g[n]) == (u8) G_MTX)
        {   /* the node's modelview LOAD - not the precision scale pushed around the bodies (MUL) */
#ifdef F3DEX_GBI_2
            u32 p = (g[n].words.w0 & 0xff) ^ G_MTX_PUSH;
#else
            u32 p = (g[n].words.w0 >> 16) & 0xff;
#endif
            if ((p & G_MTX_LOAD) && !(p & G_MTX_PROJECTION) && !(p & G_MTX_PUSH)) { *out = g[n]; return 1; }
        }
        if (OP(&g[n]) == (u8) G_DL && depth < 2 && PORT_IS_HOST_ADDR((uintptr_t) g[n].words.w1) &&
            findMtxCmd((const Gfx *) (uintptr_t) g[n].words.w1, out, depth + 1))
            return 1;
    }
    return 0;
}

const char *portModelActiveObj(const ModelFileHeader *hdr, Gfx *mtxCmd)
{
    ModelNode *node;
    struct ModelRoData_DisplayListRecord *rec;
    s32 i, cnt;
    if (hdr == NULL || hdr->RootNode == NULL) return NULL;
    node = findSingleDlNode(hdr->RootNode, &cnt);
    if (node == NULL || node->Data == NULL) return NULL;
    rec = &node->Data->DisplayList;
    for (i = 0; i < PORT_MODEL_CACHE; i++)
    {
        const ModelRepl *r = &s_Repl[i];
        if (!r->tried || r->top == NULL || r->multi || r->collide) continue;
        /* the DL pointers move (the per-load texture conversion copies them,
         * modelNodeReplaceGdl), the vertex table the apply step set does not */
        if (r->verts == NULL || rec->Vertices != (Vertex *) r->verts) continue;
        if (mtxCmd != NULL && !findMtxCmd(r->top, mtxCmd, 0) &&
            !(r->useSec && r->otherDl != NULL && findMtxCmd(r->otherDl, mtxCmd, 0)))
            return NULL;
        return r->name;
    }
    return NULL;
}

/**
 * The replacement a single-DL record is drawing (same match as
 * portModelActiveObj, by the vertex table the apply step set): its OBJ name,
 * and in *orig the pristine ROM Primary DL. That DL still addresses the ROM
 * vertices through rec->BaseAddr (only rec->Vertices moves), so the shot test
 * (propobj.c propobjFindHit -> bgTestHitOnObj, which does not follow G_DL
 * into the replacement bodies) can run on the stock mesh. port_mineprops.c
 * decides which models use it. NULL = not a replacement / Secondary-DL one.
 */
const char *portModelReplOrigDl(const struct ModelRoData_DisplayListRecord *rec, Gfx **orig)
{
    s32 i;
    if (rec == NULL || rec->Vertices == NULL) return NULL;
    for (i = 0; i < PORT_MODEL_CACHE; i++)
    {
        const ModelRepl *r = &s_Repl[i];
        if (!r->tried || r->top == NULL || r->multi || r->collide || r->useSec || r->origPrimary == NULL) continue;
        if (r->verts == NULL || rec->Vertices != (Vertex *) r->verts) continue;
        if (orig != NULL) *orig = r->origPrimary;
        return r->name;
    }
    return NULL;
}

