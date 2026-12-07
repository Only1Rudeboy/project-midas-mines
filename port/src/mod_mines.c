/**
 * mod_mines.c - "Mines" mod switch and the mine model list (see mod_mines.h).
 */
#include <ultra64.h>
#include <stdlib.h>
#include "mod_mines.h"

extern int strcmp(const char *, const char *);

static s32 s_On = 1;   /* midas.ini mod_mines */
static s32 s_Hq = 1;   /* midas.ini mines_hq */

s32  modMinesCfgGet(void) { return s_On; }
void modMinesCfgSet(s32 on) { s_On = on != 0; }
s32  modMinesHqGet(void) { return s_Hq; }
void modMinesHqSet(s32 on) { s_Hq = on != 0; }

/* world / pickup props (P...Z) and the held models (G...Z) */
static const char *const kMine[6][2] = {
    { "chrremotemine",    "chrremotemine_hq" },
    { "chrtimedmine",     "chrtimedmine_hq" },
    { "chrproximitymine", "chrproximitymine_hq" },
    { "remotemine",       "remotemine_hq" },
    { "timedmine",        "timedmine_hq" },
    { "proximitymine",    "proximitymine_hq" },
};

const char *portMinesObjFor(const char *base)
{
    s32 i;
    const char *e = getenv("GE_MOD_MINES");   /* tests: 0 / 1 override the ini */
    s32 on = e != NULL && e[0] != 0 ? e[0] != '0' : s_On;
    if (!on || base == NULL) return NULL;
    for (i = 0; i < 6; i++)
        if (strcmp(base, kMine[i][0]) == 0) return kMine[i][s_Hq ? 1 : 0];
    return NULL;
}
