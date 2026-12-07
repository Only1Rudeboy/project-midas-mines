/**
 * port_mineprops.c - dynamic visuals of the new Remote / Timed mine props.
 *
 * port_models.c swaps the stock PchrremotemineZ / PchrtimedmineZ meshes for
 * Data/Models/chr{remote,timed}mine[_hq].obj (variant: portModelVariant,
 * hq_mode). Those meshes carry the remote mine's six LEDs and the timed
 * mine's countdown ring (no LEDs, no blinking) as static, unlit geometry;
 * this file draws the lit parts on top, right after the model (propobj.c
 * chrobjRenderProp), in the prop's model space: the float modelview of the
 * matrix slot the replacement DL loads (model->render_pos, still float in
 * the opaque pass), scaled by 1/MP_PREC and loaded as a fresh Mtx:
 *
 *   Remote mine  planted (weapon timer >= 1, i.e. thrown and arming/armed):
 *                one LED lit at a time, order 4 -> 1 -> 0 -> 2 -> 5 -> 3,
 *                0.19 s per step. A slightly larger emissive cap encloses the
 *                LED of the mesh, so it reads lit from every side.
 *   Timed mine   armed: 30 ring segments (Rudi t175u), all lit at the throw
 *                and after each B press; each countdown tick (30 over the
 *                fuse, port_timedmine.c portTimedMineTicksDone: 6:00 / 3:00 /
 *                0:10, or a stock-fuse mine's weapon timer) turns one off, the
 *                last one going dark with the explosion. Green above 15 lit,
 *                yellow 6..15, red 5 and below.
 *   Proximity    arming (stock: 5 s after the throw, weapon timer > 1): the
 *   mine         eight sensor windows round the dome blink amber, 2 per
 *                second. Armed (timer 1, the stock trigger check runs): a red
 *                sweep runs round the windows (0.1 s each, with a fading
 *                trail) and the sensor dome flashes red every 1.2 s, fading
 *                out in between. Detection / detonation stay stock
 *                (propobj.c: Bond or a guard within 250 units, a moving door).
 *
 * Gates: single player; the prop's model must be drawing one of the four
 * mine OBJs right now (portModelActiveObj) - no floating LEDs over the ROM
 * model, nothing with GE_NOMODELS / hd_models=0. HQ / LQ layouts follow the
 * file that loaded (coordinates: export_obj.py, export_report.json).
 * Pickups lying in a level (timer < 0) and mines in Bond's hand (the held
 * Gremotemine / Gtimedmine models; stock GE does not draw mines in first
 * person anyway, WEAPONSTATBITFLAG_HIDE_FIRST_PERSON_HAND) stay dark: the
 * overlay starts with the throw (thrown props carry their timer from
 * gun.c, in flight and once stuck on a wall, floor or prop). A mine stuck on
 * a prop is drawn as that prop's child; propobj.c calls this for it too.
 *
 * GE_MINEPROPS_LOG=1 (diag): one line per mine kind and second with the
 * state drawn (lit LED / time left, segments, colour).
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <PR/gbi.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "port_mineprops.h"
#include "port_timedmine.h"
#include "mod_mines.h"

/* include/ shadows the hosted <string.h> for C files: declare what is used */
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern int   memcmp(const void *, const void *, size_t);
extern const char *portRootPath(const char *name);   /* main.c: <exe dir>/name */
extern int   strcmp(const char *, const char *);
extern char *strrchr(const char *, int);
extern char *strstr(const char *, const char *);

extern void *portAllocHigh(u32 size);
extern void matrix_4x4_f32_to_s32(f32 mf[4][4], s32 ms[4][4]);
extern Mtx *dynAllocateMatrix(void);
extern void portConLogf(const char *fmt, ...);
extern const char *portModelActiveObj(const ModelFileHeader *hdr, Gfx *mtxCmd);   /* port_models.c */
extern s32 getPlayerCount(void);
extern s32 g_GlobalTimer;

#define MP_PREC      8         /* Vtx positions = model units x 8, undone in the loaded matrix */
#define MP_LON       8         /* LED cap: 8 around ... */
#define MP_LAT       5         /* ... x 5 rings below the pole (0..100 degrees) */
#define MP_LED_VTX   (1 + MP_LAT * MP_LON)
#define MP_LED_GROW  1.40f     /* the lit cap encloses the mesh LED */
#define MP_RING_LIFT 0.25f     /* lit segments sit just above the unlit ones (tops at 14.05, rims 14.35 outside them) */
#define MP_TICKS     60.0f     /* g_GlobalTimer / weapon timer ticks per second */
#define MP_CHASE_S   0.19f
#define MP_PX_BLINK  15        /* proximity arming: amber on / off every 0.25 s (weapon timer ticks) */
#define MP_PX_SWEEP  0.10f     /* armed: s per window of the red sweep */
#define MP_PX_PULSE  1.20f     /* armed: dome flash period (s), with the sonar ping */

enum { MP_LQ, MP_HQ, MP_NQ };

/* chrremotemine(.obj | _hq.obj): LED index -> centre; radii per quality */
static const f32 kLedXZ[6][2] = {
    { 50.002f, 0.0f }, { 45.167f, -22.335f }, { 45.167f, 22.104f },
    { -52.002f, 0.0f }, { -47.166f, -22.335f }, { -47.166f, 22.104f },
};
static const f32 kLedY[MP_NQ][6] = {
    { 9.287f, 9.232f, 9.250f, 9.279f, 9.224f, 9.242f },   /* LQ */
    { 9.140f, 9.084f, 9.102f, 9.131f, 9.076f, 9.095f },   /* HQ */
};
static const f32 kLedR[MP_NQ][2] = { { 3.799f, 2.436f }, { 3.569f, 2.289f } };   /* xz, y */
static const s32 kChase[6] = { 4, 1, 0, 2, 5, 3 };

/* chrtimedmine(.obj | _hq.obj): the countdown ring */
#define MP_RING_CX    (-1.0f)
#define MP_RING_CZ    0.0f
#define MP_RING_Y     14.054f
#define MP_RING_IN    14.506f
#define MP_RING_OUT   23.716f
/* t175u: 30 segments in both (export_obj.py RING_*: 12 deg pitch, 8.4 deg
 * segments, 3.6 deg dark gaps), one per countdown tick */
static const s32 kRingN[MP_NQ] = { TIMEDMINE_TICKS, TIMEDMINE_TICKS };
static const f32 kRingPitch[MP_NQ] = { 12.0f, 12.0f };
static const f32 kRingWidth[MP_NQ] = { 8.4f, 8.4f };
static const f32 kRingStart[MP_NQ] = { 1.8f, 1.8f };
#define MP_RING_MAX TIMEDMINE_TICKS

/* chrproximitymine(.obj | _hq.obj): sensor dome and windows (export_report.json,
 * identical in HQ and LQ: one transform per model, fitted on the HQ mesh).
 * Window i is centred at angle 22.5 + 45 i degrees from +X toward +Z. */
#define MP_PX_CX      (-1.0f)
#define MP_PX_CZ      0.0f
#define MP_PX_DOME_Y  15.231f
#define MP_PX_DOME_R  11.973f
#define MP_PX_DOME_H  4.769f
#define MP_PX_WIN_Y   15.731f
#define MP_PX_WIN_R   19.572f
#define MP_PX_WIN_HT  3.224f   /* half size along the ring ... */
#define MP_PX_WIN_HD  2.072f   /* ... and across it */
#define MP_PX_WINS    8

static s32 sReady = -1;
static Gfx *sLedDl[MP_NQ][6];
static Gfx *sSegDl[MP_NQ][MP_RING_MAX];
static Gfx *sPxWinDl[MP_PX_WINS];
static Gfx *sPxDomeDl;

static s16 mpFix(f32 f)
{
    f *= MP_PREC;
    return (s16) (f < 0.0f ? f - 0.5f : f + 0.5f);
}

static void mpVtx(Vtx *v, f32 x, f32 y, f32 z, u8 r, u8 g, u8 b)
{
    v->v.ob[0] = mpFix(x);
    v->v.ob[1] = mpFix(y);
    v->v.ob[2] = mpFix(z);
    v->v.flag = 0;
    v->v.tc[0] = v->v.tc[1] = 0;
    v->v.cn[0] = r; v->v.cn[1] = g; v->v.cn[2] = b; v->v.cn[3] = 0xff;
}

/* emissive LED cap: a hot white-red core at the top fading to deep red */
static Gfx *buildLed(f32 cx, f32 cy, f32 cz, f32 rxz, f32 ry, f32 grow)
{
    Vtx *v = (Vtx *) portAllocHigh(sizeof(Vtx) * MP_LED_VTX);
    Gfx *dl = (Gfx *) portAllocHigh(sizeof(Gfx) * (2 * MP_LAT + MP_LAT * MP_LON * 2 + 4)), *g = dl;
    s32 i, k;
    if (v == NULL || dl == NULL) return NULL;
    rxz *= grow; ry *= grow;
    mpVtx(&v[0], cx, cy + ry, cz, 255, 225, 205);
    for (k = 1; k <= MP_LAT; k++)
    {
        f32 pol = (f32) k * (100.0f / MP_LAT) * (f32) M_PI / 180.0f;
        f32 t = (f32) k / MP_LAT;
        u8 r = (u8) (255 - 25 * t), gg = (u8) (150 * (1.0f - t) * (1.0f - t) + 18), b = (u8) (120 * (1.0f - t) * (1.0f - t) + 12);
        for (i = 0; i < MP_LON; i++)
        {
            f32 az = (f32) i * 2.0f * (f32) M_PI / MP_LON;
            mpVtx(&v[1 + (k - 1) * MP_LON + i], cx + rxz * sinf(pol) * cosf(az), cy + ry * cosf(pol),
                  cz + rxz * sinf(pol) * sinf(az), r, gg, b);
        }
    }
    gSPVertex(g++, v, 1 + MP_LON, 0);
    for (i = 0; i < MP_LON; i++) gSP1Triangle(g++, 0, 1 + i, 1 + (i + 1) % MP_LON, 0);
    for (k = 1; k < MP_LAT; k++)
    {   /* rings k and k+1: 16 vertices in one load */
        gSPVertex(g++, &v[1 + (k - 1) * MP_LON], 2 * MP_LON, 0);
        for (i = 0; i < MP_LON; i++)
        {
            s32 a = i, b = (i + 1) % MP_LON;
            gSP1Triangle(g++, a, b, MP_LON + b, 0);
            gSP1Triangle(g++, a, MP_LON + b, MP_LON + a, 0);
        }
    }
    gSPEndDisplayList(g++);
    return dl;
}

/* one ring segment: an annular sector, MP_SEG_SPOKES spokes x inner/outer */
#define MP_SEG_SPOKES 4
static Gfx *buildSeg(f32 a0deg, f32 a1deg)
{
    Vtx *v = (Vtx *) portAllocHigh(sizeof(Vtx) * MP_SEG_SPOKES * 2);
    Gfx *dl = (Gfx *) portAllocHigh(sizeof(Gfx) * (2 + 2 * (MP_SEG_SPOKES - 1))), *g = dl;
    s32 i;
    if (v == NULL || dl == NULL) return NULL;
    for (i = 0; i < MP_SEG_SPOKES; i++)
    {
        f32 a = (a0deg + (a1deg - a0deg) * (f32) i / (f32) (MP_SEG_SPOKES - 1)) * (f32) M_PI / 180.0f;
        f32 c = cosf(a), s = sinf(a);
        mpVtx(&v[i * 2 + 0], MP_RING_CX + MP_RING_IN * c, MP_RING_Y + MP_RING_LIFT, MP_RING_CZ + MP_RING_IN * s, 215, 215, 215);
        mpVtx(&v[i * 2 + 1], MP_RING_CX + MP_RING_OUT * c, MP_RING_Y + MP_RING_LIFT, MP_RING_CZ + MP_RING_OUT * s, 255, 255, 255);
    }
    gSPVertex(g++, v, MP_SEG_SPOKES * 2, 0);
    for (i = 0; i < MP_SEG_SPOKES - 1; i++)
    {
        gSP1Triangle(g++, i * 2, i * 2 + 2, i * 2 + 3, 0);
        gSP1Triangle(g++, i * 2, i * 2 + 3, i * 2 + 1, 0);
    }
    gSPEndDisplayList(g++);
    return dl;
}

/* a proximity window's lit pane: a flat quad just above the window glass,
 * a little inside it so the dark frame stays round it */
static Gfx *buildPxWin(s32 i)
{
    Vtx *v = (Vtx *) portAllocHigh(sizeof(Vtx) * 4);
    Gfx *dl = (Gfx *) portAllocHigh(sizeof(Gfx) * 4), *g = dl;
    f32 a = (22.5f + 45.0f * (f32) i) * (f32) M_PI / 180.0f, c = cosf(a), sn = sinf(a);
    f32 x = MP_PX_CX + MP_PX_WIN_R * c, z = MP_PX_CZ + MP_PX_WIN_R * sn, y = MP_PX_WIN_Y + 0.2f;
    f32 tx = -sn * MP_PX_WIN_HT * 0.9f, tz = c * MP_PX_WIN_HT * 0.9f;   /* along the ring */
    f32 rx = c * MP_PX_WIN_HD * 0.85f, rz = sn * MP_PX_WIN_HD * 0.85f;  /* across it */
    if (v == NULL || dl == NULL) return NULL;
    mpVtx(&v[0], x - tx - rx, y, z - tz - rz, 255, 255, 255);
    mpVtx(&v[1], x + tx - rx, y, z + tz - rz, 255, 255, 255);
    mpVtx(&v[2], x + tx + rx, y, z + tz + rz, 255, 255, 255);
    mpVtx(&v[3], x - tx + rx, y, z - tz + rz, 255, 255, 255);
    gSPVertex(g++, v, 4, 0);
    gSP2Triangles(g++, 0, 1, 2, 0, 0, 2, 3, 0);
    gSPEndDisplayList(g++);
    return dl;
}

static s32 mpInit(void)
{
    s32 q, i;
    if (sReady >= 0) return sReady;
    sReady = 0;
    for (q = 0; q < MP_NQ; q++)
    {
        for (i = 0; i < 6; i++)
            if ((sLedDl[q][i] = buildLed(kLedXZ[i][0], kLedY[q][i], kLedXZ[i][1], kLedR[q][0], kLedR[q][1], MP_LED_GROW)) == NULL) return 0;
        for (i = 0; i < kRingN[q]; i++)
        {
            f32 a0 = kRingStart[q] + (f32) i * kRingPitch[q];
            if ((sSegDl[q][i] = buildSeg(a0, a0 + kRingWidth[q])) == NULL) return 0;
        }
    }
    for (i = 0; i < MP_PX_WINS; i++)
        if ((sPxWinDl[i] = buildPxWin(i)) == NULL) return 0;
    /* the dome glow: the LED cap shape, just over the smoked dome */
    if ((sPxDomeDl = buildLed(MP_PX_CX, MP_PX_DOME_Y, MP_PX_CZ, MP_PX_DOME_R, MP_PX_DOME_H, 1.05f)) == NULL) return 0;
    sReady = 1;
    return 1;
}

/* which of the mine OBJs the model is drawing: 0 none, 1 remote, 2 timed, 3 proximity; *q = HQ/LQ */
static s32 mpKind(const char *obj, s32 *q)
{
    const char *b = strrchr(obj, '/');
    b = b != NULL ? b + 1 : obj;
    if (strcmp(b, "chrremotemine.obj") == 0)    { *q = MP_LQ; return 1; }
    if (strcmp(b, "chrremotemine_hq.obj") == 0) { *q = MP_HQ; return 1; }
    if (strcmp(b, "chrtimedmine.obj") == 0)     { *q = MP_LQ; return 2; }
    if (strcmp(b, "chrtimedmine_hq.obj") == 0)  { *q = MP_HQ; return 2; }
    if (strcmp(b, "chrproximitymine.obj") == 0)    { *q = MP_LQ; return 3; }
    if (strcmp(b, "chrproximitymine_hq.obj") == 0) { *q = MP_HQ; return 3; }
    return 0;
}

/* the mpKind a weapon's prop must show (0 = not a mine of ours) */
static s32 mpWantKind(s32 weaponnum)
{
    return weaponnum == ITEM_REMOTEMINE ? 1 : weaponnum == ITEM_TIMEDMINE ? 2 : weaponnum == ITEM_PROXIMITYMINE ? 3 : 0;
}

/* proximity mine state, shared by the overlay and the sound: 0 not planted,
 * 1 arming with the windows lit, 2 arming dark, 3 armed */
static s32 mpPxState(WeaponObjRecord *w)
{
    if (w->timer < 1) return 0;
    if (w->timer == 1) return 3;
    return ((w->timer / MP_PX_BLINK) & 1) == 0 ? 1 : 2;
}

static void mpMulf(f32 a[4][4], f32 b[4][4], f32 o[4][4])
{
    s32 i, j, k;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
        {
            f32 v = 0.0f;
            for (k = 0; k < 4; k++) v += a[i][k] * b[k][j];
            o[i][j] = v;
        }
}

/* the node's modelview (render_pos[idx], still float in the opaque pass: the
 * fixed-point conversion runs at the end of the prop's second pass) with the
 * Vtx precision undone, as one loaded matrix */
static Mtx *mpMatrix(Model *model, const Gfx *mtx)
{
    f32 l[4][4], o[4][4];
    u32 idx = (mtx->words.w1 & 0x00ffffffu) / sizeof(Mtx);
    Mtx *m;
    if (model->render_pos == NULL || model->obj == NULL || idx >= (u32) model->obj->numMatrices) return NULL;
    memset(l, 0, sizeof(l));
    l[0][0] = l[1][1] = l[2][2] = 1.0f / MP_PREC;
    l[3][3] = 1.0f;
    mpMulf(l, model->render_pos[idx].pos.m, o);
    if (!(o[3][2] == o[3][2])) return NULL;
    m = dynAllocateMatrix();
    if (m == NULL) return NULL;
    matrix_4x4_f32_to_s32(o, (s32 (*)[4]) m);
    return m;
}

static Gfx *mpBegin(Gfx *gdl, Mtx *m, s32 flat)
{
    gDPPipeSync(gdl++);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    if (flat)
    {   /* ring: the plain lit colour, no shading to darken it */
        gDPSetCombineLERP(gdl++, 0, 0, 0, PRIMITIVE, 0, 0, 0, 1, 0, 0, 0, PRIMITIVE, 0, 0, 0, 1);
    }
    else
    {
        gDPSetCombineLERP(gdl++, SHADE, 0, PRIMITIVE, 0, 0, 0, 0, 1, SHADE, 0, PRIMITIVE, 0, 0, 0, 0, 1);
    }
    gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gSPMatrix(gdl++, m, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    return gdl;
}

static Gfx *mpEnd(Gfx *gdl)
{
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    return gdl;
}

static s32 mpLogOn(void)
{
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_MINEPROPS_LOG"); on = e != NULL && e[0] != 0 && e[0] != '0'; }
    return on;
}

static s32 mpLogDue(s32 kind)
{
    static s32 last[6] = { -1000000, -1000000, -1000000, -1000000, -1000000, -1000000 };
    if (!mpLogOn() || (g_GlobalTimer - last[kind] < 60 && g_GlobalTimer >= last[kind])) return 0;
    last[kind] = g_GlobalTimer;
    return 1;
}

static void mpNoteObj(const char *obj, s32 kind, s32 q)
{
    static char seen[8][64];
    s32 i;
    for (i = 0; i < 8 && seen[i][0]; i++)
        if (strcmp(seen[i], obj) == 0) return;
    if (i == 8) return;
    snprintf(seen[i], sizeof(seen[i]), "%s", obj);
    portConLogf("ge: mineprops: %s overlay active on %s (%s layout)\n",
                kind == 1 ? "remote LED chase" : kind == 2 ? "timed countdown ring" : "proximity sensor",
                obj, q == MP_HQ ? "HQ" : "LQ");
}

/* stock-fuse timed mines: the fuse length seen at the first sight (the
 * overlay and mtStockTimed), k = countdown ticks played */
typedef struct { WeaponObjRecord *w; s32 fuse, k; } MtStock;   /* k: one per frame at most, like port_timedmine.c */
static MtStock sMtStock[8];

static MtStock *mpStockSlot(WeaponObjRecord *w, s32 make)
{
    s32 i, fr = -1;
    for (i = 0; i < 8; i++)
    {
        if (sMtStock[i].w == w) return &sMtStock[i];
        if (sMtStock[i].w == NULL && fr < 0) fr = i;
    }
    if (!make || fr < 0) return NULL;
    sMtStock[fr].w = w; sMtStock[fr].fuse = w->timer > 0 ? w->timer : 1; sMtStock[fr].k = 0;
    return &sMtStock[fr];
}

/* GE_MINEPROPS_LOG: every change of a timed mine's lit segment count as drawn */
static void mpRingNote(WeaponObjRecord *w, s32 q, s32 lit, s32 remain, s32 st)
{
    static struct { WeaponObjRecord *w; s32 lit; } seen[8];
    static s32 next;
    s32 i, prev = -1;
    if (!mpLogOn()) return;
    for (i = 0; i < 8; i++)
        if (seen[i].w == w) { prev = seen[i].lit; break; }
    if (i == 8) { i = next; next = (next + 1) % 8; seen[i].w = w; }
    if (prev == lit) return;
    seen[i].lit = lit;
    printf("mineprops: ring timed %s %d/%d drawn (remain %.2f s, step %d)%s\n", q == MP_HQ ? "HQ" : "LQ", (int) lit, TIMEDMINE_TICKS,
           (f32) remain / MP_TICKS, (int) st,
           prev < 0 ? " first" : lit > prev ? " (fuse restarted)" : lit == prev - 1 ? "" : " JUMP");
}

Gfx *portMinePropsDraw(PropRecord *prop, Gfx *gdl, s32 opaque)
{
    WeaponObjRecord *w;
    ModelFileHeader *hdr;
    const char *obj;
    Gfx mtx;
    Mtx *m;
    s32 kind, q = MP_LQ;

    if (!opaque || gdl == NULL || prop == NULL || prop->type != PROP_TYPE_WEAPON || prop->weapon == NULL) return gdl;
    w = prop->weapon;
    if (mpWantKind(w->weaponnum) == 0) return gdl;
    if (getPlayerCount() != 1 || w->model == NULL || (hdr = w->model->obj) == NULL) return gdl;
    obj = portModelActiveObj(hdr, &mtx);
    if (obj == NULL) return gdl;   /* ROM model / models off: the stock look, no overlay */
    kind = mpKind(obj, &q);
    if (kind == 0 || kind != mpWantKind(w->weaponnum)) return gdl;
    if (!mpInit() || (m = mpMatrix(w->model, &mtx)) == NULL) return gdl;
    mpNoteObj(obj, kind, q);

    if (kind == 3)
    {
        s32 st = mpPxState(w), i;
        if (st == 0) return gdl;   /* a pickup / the moment it goes off */
        if (st == 1)
        {   /* arming: all windows amber */
            gdl = mpBegin(gdl, m, 1);
            gDPSetPrimColor(gdl++, 0, 0, 255, 150, 20, 255);
            for (i = 0; i < MP_PX_WINS; i++) gSPDisplayList(gdl++, sPxWinDl[i]);
            gdl = mpEnd(gdl);
        }
        else if (st == 3)
        {   /* armed: red sweep with a trail, dome flash fading out */
            s32 k = (s32) ((f32) g_GlobalTimer / (MP_TICKS * MP_PX_SWEEP)) % MP_PX_WINS;
            f32 ph = (f32) g_GlobalTimer / (MP_TICKS * MP_PX_PULSE), fr = ph - (f32) (s32) ph, lv = 1.0f - fr;
            u8 b = (u8) (255.0f * (0.22f + 0.78f * lv * lv));
            if (k < 0) k += MP_PX_WINS;
            gdl = mpBegin(gdl, m, 1);
            gDPSetPrimColor(gdl++, 0, 0, 255, 36, 24, 255);
            gSPDisplayList(gdl++, sPxWinDl[k]);
            gDPSetPrimColor(gdl++, 0, 0, 120, 14, 10, 255);
            gSPDisplayList(gdl++, sPxWinDl[(k + MP_PX_WINS - 1) % MP_PX_WINS]);
            gdl = mpEnd(gdl);
            gdl = mpBegin(gdl, m, 0);
            gDPSetPrimColor(gdl++, 0, 0, b, b, b, 255);
            gSPDisplayList(gdl++, sPxDomeDl);
            gdl = mpEnd(gdl);
            if (mpLogDue(3))
                printf("mineprops: prox %s armed sweep window %d dome %d/255 (timer %d)\n", q == MP_HQ ? "HQ" : "LQ", (int) k, (int) b, (int) w->timer);
            return gdl;
        }
        if (mpLogDue(3))
            printf("mineprops: prox %s arming windows %s (timer %d)\n", q == MP_HQ ? "HQ" : "LQ", st == 1 ? "amber" : "dark", (int) w->timer);
        return gdl;
    }

    if (kind == 1)
    {
        s32 step, led;
        if (w->timer < 1) return gdl;   /* not planted: a pickup / the moment it goes off */
        step = (s32) ((f32) g_GlobalTimer / (MP_TICKS * MP_CHASE_S)) % 6;
        if (step < 0) step += 6;
        led = kChase[step];
        gdl = mpBegin(gdl, m, 0);
        gDPSetPrimColor(gdl++, 0, 0, 255, 255, 255, 255);
        gSPDisplayList(gdl++, sLedDl[q][led]);
        gdl = mpEnd(gdl);
        if (mpLogDue(0))
            printf("mineprops: remote %s step %d led %d (timer %d)\n", q == MP_HQ ? "HQ" : "LQ", (int) step, (int) led, (int) w->timer);
    }
    else
    {
        s32 remain = -1, fuse = 0, st = -1, i, lit, done;
        f32 secs;
        u8 r, g, b;
        if (portTimedMineInfo(w, &remain, &fuse, &st))
            done = portTimedMineTicks(w);
        else
        {
            MtStock *sk;
            if (w->timer < 0) return gdl;   /* not armed (a pickup) */
            remain = w->timer;              /* stock fuse (not 007 / module off) */
            sk = mpStockSlot(w, 1);
            done = sk != NULL ? sk->k : 0;
        }
        secs = (f32) remain / MP_TICKS;
        /* t175u: one segment per countdown tick still to come (the same count
         * the tick sound plays) */
        if (done < 0) done = 0;
        lit = TIMEDMINE_TICKS - done;
        if (lit > kRingN[q]) lit = kRingN[q];
        if (lit <= 5)       { r = 255; g = 24;  b = 16; }
        else if (lit <= 15) { r = 255; g = 214; b = 0; }
        else                { r = 30;  g = 255; b = 50; }
        mpRingNote(w, q, lit, remain, st);
        if (lit > 0)
        {
            gdl = mpBegin(gdl, m, 1);
            gDPSetPrimColor(gdl++, 0, 0, r, g, b, 255);
            for (i = 0; i < lit; i++) gSPDisplayList(gdl++, sSegDl[q][i]);
            gdl = mpEnd(gdl);
        }
        if (mpLogDue(1))
            printf("mineprops: timed %s remain %d:%02d (%d ticks, step %d) lit %d/%d %s\n", q == MP_HQ ? "HQ" : "LQ",
                   (int) (secs / 60.0f), (int) secs % 60, (int) remain, (int) st, (int) lit, (int) kRingN[q],
                   lit <= 5 ? "red" : lit <= 15 ? "yellow" : "green");
    }
    return gdl;
}

/* ------------------------------------------------------------- shot test --- */
/* Rudi 26.11.2026 (t168u): shot mines go off. Stock does that already: a
 * bullet hit on a thrown mine zeroes its timer (propobj.c objApplyDamage)
 * and the mine explodes. With the new OBJ the hit never registered: the shot
 * test walks the node's Primary DL for triangles and does not follow the
 * G_DL calls into the replacement bodies. For the three world mine OBJs
 * propobj.c propobjFindHit tests the pristine ROM DL instead - the stock
 * mesh, which the new one was fitted to (same bounding box), in the same
 * node matrix. Everything else (which hits count, damage, explosion, a tank
 * it sits on) stays stock. Returns that DL, or NULL = test the record as is. */
extern const char *portModelReplOrigDl(const struct ModelRoData_DisplayListRecord *rec, Gfx **orig);
Gfx *portMinePropsHitDl(const struct ModelRoData_DisplayListRecord *rec)
{
    Gfx *orig = NULL;
    const char *obj = portModelReplOrigDl(rec, &orig);
    s32 q;
    if (obj == NULL || orig == NULL || mpKind(obj, &q) == 0) return NULL;
    return orig;
}

/* ------------------------------------------------------------ tick sound --- */
/* Rudi 26.11.2026: the remote mine ticks with its LED chase, the timed mine
 * ticks with the same sound, faster and faster as its fuse runs down, and
 * climbs in pitch over the last 2 seconds (1.0 -> 1.8, t165u). The tick is the one of the preview film
 * (facility_end/remotemine_film compose.py): 8.5 kHz + a weaker 4.25 kHz
 * sine, 0.1 s, 3 ms edges. It is synthesised here and mixed into the 22050 Hz
 * stereo frame after the N64 synth (audio_pc.c portAudioPump ->
 * portMinePropsMix), at the SFX volume, attenuated with distance (the stock
 * curve, propobj.c sub_GAME_7F053894) and panned from the listener's view.
 * Only on thrown / placed mines that show the new OBJ (same gate as the
 * overlay); held mines, pickups, stock models: silent (the timed mine keeps
 * port_timedmine.c's stock beep then). */
#include "game/bondview.h"
#include "game/chrai.h"
extern s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high);
extern s32 portSfxVolumeRaw(void);
extern f32 sinf(f32);
extern f32 cosf(f32);
extern f32 sqrtf(f32);
extern f32 powf(f32, f32);

#define MT_RATE     22050.0f
#define MT_VOICES   8
#define MT_DUR      0.1f       /* film tick length */
#define MT_EDGE     0.003f
#define MT_GAIN     0.30f      /* film peak 0.56 -> ~0.17 full scale at full SFX volume, next to the mine */
#define MT_NEAR     1000.0f    /* attenuation: full inside 200, -> MT_FAR */
#define MT_FAR      1800.0f
#define MT_FA       8500.0f
#define MT_FB       4250.0f
#define MT_FMAX     10400.0f   /* below Nyquist of the 22050 Hz synth frame */
#define MT_HIGH_S   2.0f       /* timed mine: the pitch climbs over the last 2 s ... */
#define MT_HIGH_P   1.8f       /* ... from 1.0 to this at zero */

#define MT_SMAX     4410       /* real beep sample: at most 0.2 s at 22050 Hz */
#define MT_SFILE    "Data/Sounds/remote_mine_beep.wav"
#define MT_SRMS     0.30f      /* the sample is levelled to the synth tick's rms (peak ~0.56 -> same loudness) */
/* sampled voice (d != 0 in use): d[] is the beep already pitched / band-limited at 22050 Hz, played as is */
typedef struct { f32 fa, fb, gl, gr; s32 pos, len; s32 sampled; s16 d[MT_SMAX]; } MtVoice;
static MtVoice sMtVoice[MT_VOICES];
static MtVoice sMtQueue[16];
static volatile u32 sMtHead, sMtTail;
static s32 sMtTicks[2];        /* diag: ticks emitted (remote, timed) */
static s32 sMtMixed;           /* diag: voices started in the mix */

/* audio_pc.c portAudioPump, right after the synth (and the train PA) */
void portMinePropsMix(s16 *buf, u32 samples)
{
    s32 v;
    u32 i;
    if (buf == NULL) return;
    while (sMtTail != sMtHead)
    {
        MtVoice *q = &sMtQueue[sMtTail & 15];
        s32 k, pick = 0;
        for (k = 0; k < MT_VOICES; k++)
        {
            if (sMtVoice[k].pos >= sMtVoice[k].len) { pick = k; break; }
            if (sMtVoice[k].pos > sMtVoice[pick].pos) pick = k;   /* all busy: the one nearest its end */
        }
        sMtVoice[pick] = *q;
        sMtTail++;
        if (mpLogOn() && (sMtMixed++ % 25) == 0)   /* diag: the voices do reach the synth frame */
            printf("mineprops: tick mixed #%d %.0f/%.0f Hz len %d gain L %.3f R %.3f\n", (int) sMtMixed,
                   q->fa, q->fb, (int) q->len, q->gl, q->gr);
    }
    for (v = 0; v < MT_VOICES; v++)
    {
        MtVoice *m = &sMtVoice[v];
        f32 dur;
        if (m->pos >= m->len) continue;
        dur = (f32) m->len / MT_RATE;
        if (m->sampled)
        {
            for (i = 0; i < samples && m->pos < m->len; i++, m->pos++)
            {
                f32 s = (f32) m->d[m->pos];
                s32 l = buf[i * 2] + (s32) (s * m->gl), r = buf[i * 2 + 1] + (s32) (s * m->gr);
                buf[i * 2] = (s16) (l > 32767 ? 32767 : l < -32768 ? -32768 : l);
                buf[i * 2 + 1] = (s16) (r > 32767 ? 32767 : r < -32768 ? -32768 : r);
            }
            continue;
        }
        for (i = 0; i < samples && m->pos < m->len; i++, m->pos++)
        {
            f32 t = (f32) m->pos / MT_RATE, e = t < dur - t ? t : dur - t, s;
            s32 l, r;
            e = e / MT_EDGE; if (e > 1.0f) e = 1.0f;
            s = (0.4f * sinf(6.2831853f * m->fa * t) + 0.16f * sinf(6.2831853f * m->fb * t)) * e * 32767.0f;
            l = buf[i * 2] + (s32) (s * m->gl); r = buf[i * 2 + 1] + (s32) (s * m->gr);
            buf[i * 2] = (s16) (l > 32767 ? 32767 : l < -32768 ? -32768 : l);
            buf[i * 2 + 1] = (s16) (r > 32767 ? 32767 : r < -32768 ? -32768 : r);
        }
    }
}

/* ---- real remote-mine beep (Rudi 07.12.2026, t1181u): one clean beep of the
 * film-quality recording, Data/Sounds/remote_mine_beep.wav next to the exe (not in git).
 * 16-bit PCM, mono or stereo, any rate; resampled to 22050 Hz mono (windowed sinc),
 * levelled to MT_SRMS rms (peak capped at 0.80). Missing / unreadable: the synthesised tick as before. */
static f32 sMtSrc[MT_SMAX];
static s32 sMtSrcN;
static s32 sMtSrcState;   /* 0 not tried, 1 loaded, -1 missing / bad */

static u32 mtRd32(const unsigned char *b) { return (u32) b[0] | ((u32) b[1] << 8) | ((u32) b[2] << 16) | ((u32) b[3] << 24); }

static s32 mtLoadBeep(void)
{
    FILE *f;
    unsigned char hdr[12], ck[8];
    s32 ch = 0, bits = 0, tag = 0, have = 0;
    u32 rate = 0, dlen = 0;
    long dpos = 0;
    s32 nin, i, nout;
    f32 *in, ratio, fc, peak = 0.0f, sq = 0.0f, gn;
    if (sMtSrcState != 0) return sMtSrcState > 0;
    sMtSrcState = -1;
    f = fopen(portRootPath(MT_SFILE), "rb");
    if (f == NULL) { portConLogf("ge: mineprops: %s not found - synth tick fallback\n", MT_SFILE); return 0; }
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) goto bad;
    while (fread(ck, 1, 8, f) == 8)
    {
        u32 n = mtRd32(ck + 4);
        if (memcmp(ck, "fmt ", 4) == 0 && n >= 16)
        {
            unsigned char fm[16];
            if (fread(fm, 1, 16, f) != 16) goto bad;
            tag = fm[0] | (fm[1] << 8); ch = fm[2] | (fm[3] << 8); rate = mtRd32(fm + 4); bits = fm[14] | (fm[15] << 8);
            have |= 1;
            fseek(f, (long) (n - 16 + (n & 1)), SEEK_CUR);
        }
        else if (memcmp(ck, "data", 4) == 0) { dpos = ftell(f); dlen = n; have |= 2; break; }
        else fseek(f, (long) (n + (n & 1)), SEEK_CUR);
    }
    if (have != 3 || (tag != 1 && tag != 0xFFFE) || bits != 16 || (ch != 1 && ch != 2) || rate < 8000 || rate > 192000) goto bad;
    nin = (s32) (dlen / (u32) (2 * ch));
    if (nin > (s32) (rate / 2)) nin = (s32) (rate / 2);   /* the first 0.5 s at most */
    if (nin < 16) goto bad;
    in = (f32 *) malloc((size_t) nin * sizeof(f32));
    if (in == NULL) goto bad;
    fseek(f, dpos, SEEK_SET);
    for (i = 0; i < nin; i++)
    {
        unsigned char b[4];
        s32 a, c;
        if (fread(b, 1, (size_t) (2 * ch), f) != (size_t) (2 * ch)) { nin = i; break; }
        a = (s16) (b[0] | (b[1] << 8));
        c = ch == 2 ? (s16) (b[2] | (b[3] << 8)) : a;
        in[i] = (f32) (a + c) * (0.5f / 32768.0f);
    }
    fclose(f); f = NULL;
    ratio = (f32) rate / MT_RATE;
    nout = (s32) ((f32) nin / ratio);
    if (nout > MT_SMAX) nout = MT_SMAX;
    fc = ratio > 1.0f ? 0.46f / ratio : 0.46f;   /* cycles per input sample */
    if (rate == 22050) for (i = 0; i < nout; i++) sMtSrc[i] = in[i];   /* already at the mix rate: taken 1:1, no filter */
    else for (i = 0; i < nout; i++)
    {
        f32 x = (f32) i * ratio, acc = 0.0f;
        s32 k, c = (s32) x, hw = (s32) (12.0f * (ratio > 1.0f ? ratio : 1.0f));
        for (k = c - hw; k <= c + hw; k++)
        {
            f32 d = (f32) k - x, a = 6.2831853f * fc * d, h, w;
            if (k < 0 || k >= nin) continue;
            h = d > -0.0001f && d < 0.0001f ? 2.0f * fc : sinf(a) / (3.14159265f * d);
            w = 0.5f + 0.5f * cosf(3.14159265f * d / ((f32) hw + 1.0f));
            acc += in[k] * h * w;
        }
        sMtSrc[i] = acc;
    }
    free(in);
    /* trim trailing silence (keep the tail), level to rms */
    sMtSrcN = nout;
    for (i = 0; i < nout; i++) { f32 a = sMtSrc[i] < 0 ? -sMtSrc[i] : sMtSrc[i]; sq += sMtSrc[i] * sMtSrc[i]; if (a > peak) peak = a; }
    if (peak < 0.001f) goto bad2;
    gn = MT_SRMS / sqrtf(sq / (f32) nout);
    if (peak * gn > 0.80f) gn = 0.80f / peak;
    for (i = 0; i < nout; i++) sMtSrc[i] *= gn;
    sMtSrcState = 1;
    portConLogf("ge: mineprops: %s loaded: %u Hz %dch -> %d samples at 22050 Hz (%.3f s), peak %.2f rms %.2f\n", MT_SFILE, (unsigned) rate, (int) ch,
                (int) nout, (f32) nout / MT_RATE, peak * gn, sqrtf(sq / (f32) nout) * gn);
    return 1;
bad2:
    portConLogf("ge: mineprops: %s is silent - synth tick fallback\n", MT_SFILE);
    return 0;
bad:
    if (f != NULL) fclose(f);
    portConLogf("ge: mineprops: %s is not a usable 16-bit PCM wav - synth tick fallback\n", MT_SFILE);
    return 0;
}

/* render the beep at a pitch (resampling, 4th-order low-pass below the new Nyquist
 * when it climbs) into a voice; maxDur caps the length (fade out at the cut) */
static void mtRenderBeep(MtVoice *q, f32 pitch, f32 maxDur)
{
    static f32 tmp[MT_SMAX];
    s32 i, n, cut;
    f32 *src = sMtSrc;
    if (pitch < 0.25f) pitch = 0.25f;
    if (pitch > 4.0f) pitch = 4.0f;
    if (pitch > 1.01f)
    {   /* RBJ low-pass, two stages, cutoff = 0.92 x the Nyquist of the source domain after the shift */
        f32 fc = 0.92f * (MT_RATE * 0.5f) / pitch, w0 = 6.2831853f * fc / MT_RATE, al = sinf(w0) / (2.0f * 0.7071f), c = cosf(w0);
        f32 b0 = (1.0f - c) * 0.5f / (1.0f + al), b1 = (1.0f - c) / (1.0f + al), b2 = b0, a1 = -2.0f * c / (1.0f + al), a2 = (1.0f - al) / (1.0f + al);
        s32 st;
        for (i = 0; i < sMtSrcN; i++) tmp[i] = sMtSrc[i];
        for (st = 0; st < 2; st++)
        {
            f32 x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            for (i = 0; i < sMtSrcN; i++)
            {
                f32 x0 = tmp[i], y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                x2 = x1; x1 = x0; y2 = y1; y1 = y0; tmp[i] = y0;
            }
        }
        src = tmp;
    }
    n = (s32) ((f32) sMtSrcN / pitch);
    cut = (s32) (maxDur * MT_RATE);
    if (cut < 1) cut = 1;
    if (n > cut) n = cut; else cut = n;
    if (n > MT_SMAX) n = MT_SMAX;
    for (i = 0; i < n; i++)
    {
        f32 x = (f32) i * pitch, fr, y0, y1, y2, y3, v;
        s32 k = (s32) x;
        fr = x - (f32) k;
        y0 = k > 0 ? src[k - 1] : 0.0f; y1 = k < sMtSrcN ? src[k] : 0.0f;
        y2 = k + 1 < sMtSrcN ? src[k + 1] : 0.0f; y3 = k + 2 < sMtSrcN ? src[k + 2] : 0.0f;
        v = y1 + 0.5f * fr * (y2 - y0 + fr * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + fr * (3.0f * (y1 - y2) + y3 - y0)));
        if (i > n - 1 - (s32) (MT_EDGE * MT_RATE) && n == cut)   /* truncated: fade out like the synth edge */
            v *= (f32) (n - 1 - i) / (MT_EDGE * MT_RATE);
        v *= 32767.0f;
        q->d[i] = (s16) (v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (s32) v);
    }
    q->len = n;
}

/* queue one tick at a world position; returns the distance gain (0 = out of range).
 * useBeep: the real beep sample (when loaded) instead of the synthesised tick */
static f32 mtEmitEx(coord3d *pos, f32 pitch, f32 dur, f32 gain, s32 useBeep)
{
    static MtVoice q;   /* the queue is single-writer (the game thread) */
    f32 att, g, lat = 0.0f, a;
    u32 h = sMtHead;
    Mtxf *vw = currentPlayerGetViewToWorldMtxf();
    att = (f32) sub_GAME_7F053894(pos, MT_NEAR, MT_FAR) / 32767.0f;
    if (att <= 0.002f) return 0.0f;
    g = MT_GAIN * gain * att * (f32) portSfxVolumeRaw() / 32767.0f;
    if (vw != NULL)
    {
        f32 dx = pos->x - vw->m[3][0], dy = pos->y - vw->m[3][1], dz = pos->z - vw->m[3][2];
        f32 d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d > 1.0f) lat = (dx * vw->m[0][0] + dy * vw->m[0][1] + dz * vw->m[0][2]) / d * 0.7f;
    }
    a = (lat + 1.0f) * 0.7853982f;   /* equal power, centre = 0.707 each side */
    q.gl = g * cosf(a) * 1.4142136f;
    q.gr = g * sinf(a) * 1.4142136f;
    q.fa = MT_FA * pitch; if (q.fa > MT_FMAX) q.fa = MT_FMAX;
    q.fb = MT_FB * pitch;
    q.pos = 0;
    if (useBeep == 2 && mtLoadBeep())
    {   /* remote mine: the sample 1:1 - no pitch, no filter, no envelope; only gain / pan (and the load-time level) */
        s32 i, n = sMtSrcN < MT_SMAX ? sMtSrcN : MT_SMAX;
        q.sampled = 1;
        for (i = 0; i < n; i++)
        {
            f32 v = sMtSrc[i] * 32767.0f;
            q.d[i] = (s16) (v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (s32) v);
        }
        q.len = n;
    }
    else if (useBeep && mtLoadBeep())
    {
        q.sampled = 1;
        if (dur > MT_DUR) dur = MT_DUR;   /* same tick length as the synth (0.1 s) */
        if (dur < 0.02f) dur = 0.02f;
        mtRenderBeep(&q, pitch, dur);
    }
    else
    {
        q.sampled = 0;
        if (dur > MT_DUR) dur = MT_DUR;
        if (dur < 0.02f) dur = 0.02f;
        q.len = (s32) (dur * MT_RATE);
    }
    if (h - sMtTail >= 16) return att;
    memcpy(&sMtQueue[h & 15], &q, sizeof(MtVoice) - (q.sampled ? 0 : sizeof(q.d)));
    __sync_synchronize();
    sMtHead = h + 1;
    return att;
}

static f32 mtEmit(coord3d *pos, f32 pitch, f32 dur, f32 gain)
{
    return mtEmitEx(pos, pitch, dur, gain, 0);
}

/* the new mesh of this kind (1 remote, 2 timed, 3 proximity) is on the prop right now */
static s32 mpActiveKind(WeaponObjRecord *w, s32 *q)
{
    const char *obj;
    s32 k, qq = MP_LQ;
    if (w == NULL || w->model == NULL || w->model->obj == NULL || getPlayerCount() != 1) return 0;
    if ((obj = portModelActiveObj(w->model->obj, NULL)) == NULL) return 0;
    k = mpKind(obj, &qq);
    if (k == 0 || k != mpWantKind(w->weaponnum)) return 0;
    if (q) *q = qq;
    return k;
}

/* Rudi 26.11.2026 (t165u): no jump - the pitch climbs gently from 1.0 at 2 s
 * left to 1.8 at zero (linear in the time left) */
static f32 mpTimedPitch(f32 secs)
{
    if (secs >= MT_HIGH_S) return 1.0f;
    if (secs < 0.0f) secs = 0.0f;
    return 1.0f + (MT_HIGH_P - 1.0f) * (1.0f - secs / MT_HIGH_S);
}

/* port_timedmine.c beepTick, for a mine its fuse module owns: 1 = ticked here
 * (no stock beep), 0 = play the stock beep (stock model / models off) */
s32 portMinePropsTimedOwns(WeaponObjRecord *w)
{
    return w != NULL && w->prop != NULL && mpActiveKind(w, NULL) == 2;
}

s32 portMinePropsTimedTick(WeaponObjRecord *w, s32 remain, f32 gap, s32 k)
{
    PropRecord *p;
    f32 secs = (f32) remain / MP_TICKS, pitch, att;
    if (w == NULL || (p = w->prop) == NULL || mpActiveKind(w, NULL) != 2) return 0;
    pitch = mpTimedPitch(secs);
    att = mtEmitEx(&p->pos, pitch, gap * 0.7f, 1.0f, 1);
    sMtTicks[1]++;
    if (mpLogOn())
        printf("mineprops: tick timed %d/%d ring %d/%d remain %.2f s gap %.3f s pitch %.2f gain %.2f\n", (int) k, TIMEDMINE_TICKS,
               (int) (TIMEDMINE_TICKS - k), TIMEDMINE_TICKS, secs, gap, pitch, att);
    return 1;
}

/* stock-fuse timed mines (the fuse module off: not 007 / GE_TIMEDMINE=0):
 * the same 30-tick countdown over whatever stock timer the mine got (its
 * timer at the first sight = the fuse; sMtStock sits above the overlay) */
static s32 sMtPulseNew;   /* this tick starts a new proximity dome flash */

static void mtStockTimed(WeaponObjRecord *w, PropRecord *p, s32 dt)
{
    MtStock *s = mpStockSlot(w, 1);
    s32 k;
    (void) dt;
    if (s == NULL) return;
    k = portTimedMineTicksDone(s->fuse, w->timer);
    if (k <= s->k) return;
    k = ++s->k;
    {
        f32 secs = (f32) w->timer / MP_TICKS, gap = portTimedMineTickGap(s->fuse, k), pitch = mpTimedPitch(secs);
        f32 att = mtEmitEx(&p->pos, pitch, gap * 0.7f, 1.0f, 1);
        sMtTicks[1]++;
        if (mpLogOn())
            printf("mineprops: tick timed (stock fuse) %d/%d ring %d/%d remain %.2f s gap %.3f s pitch %.2f gain %.2f\n", (int) k,
                   TIMEDMINE_TICKS, (int) (TIMEDMINE_TICKS - k), TIMEDMINE_TICKS, secs, gap, pitch, att);
    }
}

/* proximity mine sound, same tick voice: a soft low tick with every amber
 * flash while it arms, one bright chirp when it is armed, then a quiet low
 * sonar ping with each dome flash (every 1.2 s) */
#define MT_PX_ARM_P    0.75f
#define MT_PX_ARM_G    0.55f
#define MT_PX_CHIRP_P  1.25f
#define MT_PX_PING_P   0.62f
#define MT_PX_PING_G   0.35f
typedef struct { WeaponObjRecord *w; s32 st; } MtProx;
static MtProx sMtProx[8];

static void mtProx(WeaponObjRecord *w, PropRecord *p, s32 newPulse)
{
    s32 i, fr = -1, st = mpPxState(w);
    MtProx *x = NULL;
    for (i = 0; i < 8; i++)
    {
        if (sMtProx[i].w == w) { x = &sMtProx[i]; break; }
        if (sMtProx[i].w == NULL && fr < 0) fr = i;
    }
    if (x == NULL)
    {
        if (fr < 0) return;
        x = &sMtProx[fr]; x->w = w; x->st = 0;
    }
    if (st == 1 && x->st != 1)
    {
        f32 a = mtEmit(&p->pos, MT_PX_ARM_P, 0.06f, MT_PX_ARM_G);
        if (mpLogOn()) printf("mineprops: tick prox arming (timer %d) pitch %.2f gain %.2f\n", (int) w->timer, MT_PX_ARM_P, a);
    }
    else if (st == 3 && x->st != 3)
    {
        f32 a = mtEmit(&p->pos, MT_PX_CHIRP_P, MT_DUR, 1.0f);
        if (mpLogOn()) printf("mineprops: tick prox armed (chirp) pitch %.2f gain %.2f\n", MT_PX_CHIRP_P, a);
    }
    else if (st == 3 && newPulse)
    {
        f32 a = mtEmit(&p->pos, MT_PX_PING_P, 0.08f, MT_PX_PING_G);
        if (mpLogOn() && mpLogDue(4)) printf("mineprops: tick prox ping pitch %.2f gain %.2f\n", MT_PX_PING_P, a);
    }
    x->st = st;
}

static void mtWalk(PropRecord *p, s32 depth, s32 step, s32 newStep, s32 dt, s32 *nRemote, f32 *loud)
{
    for (; p != NULL && depth < 8; p = depth == 0 ? p->next : p->prev)   /* child lists run along ->prev */
    {
        if (p->type == PROP_TYPE_WEAPON && p->weapon != NULL)
        {
            WeaponObjRecord *w = p->weapon;
            if (w->weaponnum == ITEM_REMOTEMINE && w->timer >= 1 && newStep && mpActiveKind(w, NULL) == 1)
            {   /* one tick per LED chase step (0.19 s); the real beep sample when loaded, else the synth tick */
                f32 a = mtEmitEx(&p->pos, 1.0f, MT_DUR, 1.0f, 2);
                (*nRemote)++;
                if (a > *loud) *loud = a;
            }
            else if (w->weaponnum == ITEM_TIMEDMINE && w->timer >= 0 && !portTimedMineInfo(w, NULL, NULL, NULL)
                     && mpActiveKind(w, NULL) == 2)
                mtStockTimed(w, p, dt);
            else if (w->weaponnum == ITEM_PROXIMITYMINE && w->timer >= 1 && mpActiveKind(w, NULL) == 3)
                mtProx(w, p, sMtPulseNew);
        }
        if (p->child != NULL) mtWalk(p->child, depth + 1, step, newStep, dt, nRemote, loud);
    }
}

static void mpTickSounds(void)
{
    static s32 lastStep = -1;
    s32 step = (s32) ((f32) g_GlobalTimer / (MP_TICKS * MP_CHASE_S)) % 6, nRemote = 0, i, dt;
    f32 loud = 0.0f;
    extern s32 g_ClockTimer;
    if (getPlayerCount() != 1) return;
    if (step < 0) step += 6;
    dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    for (i = 0; i < 8; i++)   /* stock-fuse slots whose mine is gone */
        if (sMtStock[i].w != NULL && (sMtStock[i].w->timer < 0 || sMtStock[i].w->weaponnum != ITEM_TIMEDMINE)) sMtStock[i].w = NULL;
    for (i = 0; i < 8; i++)   /* proximity slots whose mine went off / was picked up */
        if (sMtProx[i].w != NULL && (sMtProx[i].w->timer < 1 || sMtProx[i].w->weaponnum != ITEM_PROXIMITYMINE)) sMtProx[i].w = NULL;
    {
        static s32 lastPulse = -1;
        s32 pulse = (s32) ((f32) g_GlobalTimer / (MP_TICKS * MP_PX_PULSE));
        sMtPulseNew = pulse != lastPulse;
        lastPulse = pulse;
    }
    mtWalk(g_ActivePropsHead, 0, step, step != lastStep, dt, &nRemote, &loud);
    if (step != lastStep && nRemote > 0)
    {
        sMtTicks[0]++;
        if (mpLogOn() && (sMtTicks[0] <= 12 || mpLogDue(2)))   /* the first two chase rounds in full, then throttled */
            printf("mineprops: tick remote step %d led %d frame %d mines %d gain %.2f (ticks %d)\n", (int) step, (int) kChase[step],
                   (int) g_GlobalTimer, (int) nRemote, loud, (int) sMtTicks[0]);
    }
    lastStep = step;
}

/* ------------------------------------------------------------ self-check --- */
#ifdef MIDAS_DEV_HARNESS
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/chrai.h"
#include "game/gun.h"
#include "game/bondinv.h"
#include "game/matrixmath.h"
extern s32 g_ClockTimer;
extern s32 g_RemoteMineOwnerTriggerFlag;
extern s32 get_cur_playernum(void);

static WeaponObjRecord *mpSpawn(PROP model, s32 item, f32 fwd, f32 side, s32 timer, s32 module)
{
    PropRecord *pl = g_CurrentPlayer->prop;
    WeaponObjRecord *w = (WeaponObjRecord *) create_new_item_instance_of_model(model, item);
    f32 th = g_CurrentPlayer->vv_theta * (f32) M_PI / 180.0f;
    f32 fx = -sinf(th), fz = cosf(th);   /* b3cYawTo convention */
    coord3d pos, vel;
    Mtxf ident;
    if (w == NULL || w->prop == NULL) return NULL;
    pos = pl->pos;
    pos.x += fx * fwd + fz * side;
    pos.z += fz * fwd - fx * side;
    vel.x = vel.y = vel.z = 0.0f;
    w->prop->stan = pl->stan;
    w->runtime_bitflags &= ~(RUNTIMEBITFLAG_OWNER);
    w->runtime_bitflags |= (u32) get_cur_playernum() << RUNTIMEBITSHIFT_OWNER;
    matrix_4x4_set_identity(&ident);
    w->timer = (s16) timer;
    (void) module;
    gunInitProjectileObject((ObjectRecord *) w, &pos, pl->stan, &ident, &vel, &ident, pl);
    return w;
}

static s32 mpAlive(WeaponObjRecord *w)
{
    PropRecord *p;
    for (p = g_ActivePropsHead; p != NULL; p = p->next)
        if (p->type == PROP_TYPE_WEAPON && p->weapon == w) return 1;
    return 0;
}

static void mpStatus(s32 t, WeaponObjRecord *rw, WeaponObjRecord *tw)
{
    PropRecord *p;
    for (p = g_ActivePropsHead; p != NULL; p = p->next)
    {
        WeaponObjRecord *w;
        const char *obj;
        s32 rem = -1, fuse = 0, st = -1, mod;
        if (p->type != PROP_TYPE_WEAPON || (w = p->weapon) == NULL) continue;
        if (w->weaponnum != ITEM_REMOTEMINE && w->weaponnum != ITEM_TIMEDMINE) continue;
        obj = w->model != NULL ? portModelActiveObj(w->model->obj, NULL) : NULL;
        mod = w->weaponnum == ITEM_TIMEDMINE && portTimedMineInfo(w, &rem, &fuse, &st);
        printf("mineprops: check: t=%.1f %s mine%s timer %d model %s", t / MP_TICKS,
               w->weaponnum == ITEM_REMOTEMINE ? "remote" : "timed", (w == rw || w == tw) ? " (check)" : "",
               (int) w->timer, obj ? obj : "ROM");
        if (mod) printf(" getter remain %d fuse %d step %d", (int) rem, (int) fuse, (int) st);
        printf(" pos %.0f %.0f %.0f (Bond eye %.0f %.0f %.0f)\n", p->pos.x, p->pos.y, p->pos.z,
               g_CurrentPlayer->prop->pos.x, g_CurrentPlayer->prop->pos.y, g_CurrentPlayer->prop->pos.z);
    }
}

/* Run with GE_STAGE=<level> (no --arkcheck: nobody moves Bond). After the
 * intro: both mines given and held in turn (held models load), a remote
 * (armed) and a timed mine planted ahead in view, then the timed fuse is
 * stepped 6:00 -> 3:00 -> 0:10 with the harness press, the remote set off, the
 * timed one left to explode (stock fuse; GE_MINEPROPS_TIMEDTIMER=<ticks> makes
 * it short). mods/mines_only_v1: a proximity mine is planted further ahead too. */
/* GE_MINEPROPS_RESTART=n (dev): after the check the same stage is started
 * again n times in this session (boss.c bossSetLoadedStage: the stage is
 * unloaded and loaded again) and the check runs again on the fresh level. */
static s32 sCdT, sCdTt, sCdPhase, sCdLogT, sCdFp, sCdRuns, sCdLastTimer = -1;
static WeaponObjRecord *sCdRw, *sCdTw, *sCdPw;
static void mpCheckDam(void)
{
#define t sCdT
#define tt sCdTt
#define phase sCdPhase
#define logT sCdLogT
#define fp sCdFp
#define rw sCdRw
#define tw sCdTw
#define pw sCdPw
    const char *e;
    (void) e;
    if (sCdLastTimer >= 0 && g_GlobalTimer < sCdLastTimer && phase >= 9 && phase != 99)
    {   /* a new level load (the global timer starts again): run the check again */
        printf("mineprops: check: level reloaded (run %d)\n", (int) sCdRuns + 1);
        t = tt = logT = fp = 0; phase = 0; rw = tw = pw = NULL;
    }
    sCdLastTimer = g_GlobalTimer;
    if (phase == 9)
    {
        const char *r = getenv("GE_MINEPROPS_RESTART");
        if (r != NULL && sCdRuns < atoi(r))
        {
            extern void bossSetLoadedStage(s32 stage);
            extern s32 g_StageNum;
            sCdRuns++;
            printf("mineprops: check: restart %d - loading stage %d again\n", (int) sCdRuns, (int) g_StageNum);
            bossSetLoadedStage(g_StageNum);   /* boss.c main loop: unload this stage, load it again (same session) */
            phase = 10;
        }
        else phase = 99;
        return;
    }
    if (phase >= 9 || g_CurrentPlayer == NULL || g_CurrentPlayer->prop == NULL) return;
    g_PlayerInvincible = 1;   /* dev check: Bond stands next to both explosions */
    if (g_ClockTimer > 0) { t += g_ClockTimer; tt += g_ClockTimer; }
    if (phase < 3)
    {
        if (g_CameraMode != CAMERAMODE_FP) { fp = 0; return; }   /* intro / cutscene: wait */
        if (g_ClockTimer > 0) fp += g_ClockTimer;
        if (fp < 90) { t = 0; return; }
    }
    else g_CurrentPlayer->vv_verta = -72.0f;   /* look at the floor ahead, where the mines are */
    if (phase >= 3 && tt >= logT) { logT = tt + 60; mpStatus(tt, rw, tw); }
    switch (phase)
    {
    case 0:   /* both mines into the inventory, the remote one in hand: the held model loads */
        bondinvAddInvItem(ITEM_REMOTEMINE); give_cur_player_ammo(AMMO_REMOTEMINE, 4);
        bondinvAddInvItem(ITEM_TIMEDMINE);  give_cur_player_ammo(AMMO_TIMEDMINE, 4);
        currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_REMOTEMINE);
        printf("mineprops: check: gave remote + timed mines, equipping the remote mine\n");
        phase = 1; t = 0; return;
    case 1:
        if (t < 150) return;
        if (t - g_ClockTimer < 150)
            printf("mineprops: check: held remote mine in hand: right hand weapon %d\n", (int) getCurrentPlayerWeaponId(GUNRIGHT));
        if (t < 240) return;
        currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_TIMEDMINE);
        phase = 2; t = 0; return;
    case 2:
        if (t < 150) return;
        if (t - g_ClockTimer < 150)
            printf("mineprops: check: held timed mine in hand: right hand weapon %d\n", (int) getCurrentPlayerWeaponId(GUNRIGHT));
        if (t < 240) return;
        e = NULL;
        rw = mpSpawn(PROP_CHRREMOTEMINE, ITEM_REMOTEMINE, 40.0f, -11.0f, 2, 0);
        pw = mpSpawn(PROP_CHRPROXIMITYMINE, ITEM_PROXIMITYMINE, 330.0f, 0.0f, 2 * 60, 0);   /* arming 2 s, then armed (timer 1); outside the stock 250-unit trigger */
        {   /* GE_MINEPROPS_TIMEDTIMER=<ticks>: short stock fuse so the 30 beep ticks (and the pitch climb) play within the check */
            const char *tt = getenv("GE_MINEPROPS_TIMEDTIMER");
            tw = mpSpawn(PROP_CHRTIMEDMINE, ITEM_TIMEDMINE, 40.0f, 11.0f, tt != NULL && atoi(tt) > 0 ? atoi(tt) : 32000, !(e && e[0] && e[0] != '0'));
        }
        printf("mineprops: check: planted remote %s, timed %s, proximity %s (timed fuse: stock timer)\n", rw ? "ok" : "FAILED",
               tw ? "ok" : "FAILED", pw ? "ok" : "FAILED");
        if (pw != NULL && pw->model != NULL)
        {
            const char *po = portModelActiveObj(pw->model->obj, NULL);
            printf("mineprops: check: proximity model %s\n", po ? po : "ROM");
        }
        phase = 3; t = 0; tt = 0; logT = 0; return;
    case 3:   /* 6:00: full green ring, LED chase */
        if (t < 5 * 60) return;
        printf("mineprops: check: proximity timer %d (%s)\n", pw && mpAlive(pw) ? (int) pw->timer : -1,
               pw && mpAlive(pw) ? (pw->timer == 1 ? "armed" : "arming") : "gone");
        phase = 4; t = 0; return;
    case 4:   /* 3:00: half ring, yellow */
        if (t < 4 * 60) return;
        phase = 5; t = 0; return;
    case 5:   /* 0:10: red, a few segments; the remote goes off at 3 s, the timed one at 10 s */
        if (t >= 3 * 60 && rw != NULL && mpAlive(rw) && rw->timer != 0)
        {
            rw->timer = 0;   /* what the detonator does for its owner's remote mines (propobj.c) */
            printf("mineprops: check: remote detonated (timer 0)\n");
        }
        if (t < 13 * 60) return;
        printf("mineprops: check: remote mine %s, timed mine %s, proximity mine %s\n", rw && mpAlive(rw) ? "STILL THERE" : "gone (exploded)",
               tw && mpAlive(tw) ? "STILL THERE" : "gone (exploded)", pw && mpAlive(pw) ? "still there (armed)" : "gone");
        printf("mineprops: check: done\n");
        phase = 9; return;
    }
#undef t
#undef tt
#undef phase
#undef logT
#undef fp
#undef rw
#undef tw
#undef pw
}
#endif /* MIDAS_DEV_HARNESS (dam check) */

void portMinePropsTick(void)
{
    {   /* Mines mod off: nothing (the models are the ROM ones then anyway) */
        extern s32 modMinesCfgGet(void);
        if (!modMinesCfgGet()) return;
    }
    mpTickSounds();
#ifdef MIDAS_DEV_HARNESS
    {
        static s32 mode = -1;
        if (mode < 0) { const char *e = getenv("GE_MINEPROPS_CHECK"); mode = e != NULL ? atoi(e) : 0; }
        if (mode == 1) mpCheckDam();
    }
#endif
}
