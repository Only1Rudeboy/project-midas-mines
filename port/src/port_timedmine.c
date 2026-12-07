/* port_timedmine.c (mods/mines_only_v1): countdown maths only, see the header.
 * From facility_end/finale_v032 port_timedmine.c (tickTable / TicksDone /
 * TickGap); the 6:00 fuse, the B-press steps and their hooks are not here. */
#include "ultra64.h"
#include "port_timedmine.h"

extern f32 powf(f32, f32);

#define MINE_SEC 60
#define TM_GAP_RATIO 16.0f
static f32 s_tickAt[TIMEDMINE_TICKS + 1];

static void tickTable(void)
{
    static s32 done;
    f32 r, rn;
    s32 k;
    if (done) return;
    r = powf(1.0f / TM_GAP_RATIO, 1.0f / (f32)(TIMEDMINE_TICKS - 1));
    rn = powf(r, (f32)TIMEDMINE_TICKS);
    for (k = 0; k <= TIMEDMINE_TICKS; k++)
        s_tickAt[k] = (1.0f - powf(r, (f32)k)) / (1.0f - rn);
    s_tickAt[0] = 0.0f;
    s_tickAt[TIMEDMINE_TICKS] = 1.0f;
    done = 1;
}

s32 portTimedMineTicksDone(s32 fuse, s32 remain)
{
    s32 el, k = 0;
    if (fuse <= 0 || remain <= 0) return TIMEDMINE_TICKS;
    el = fuse - remain;
    if (el <= 0) return 0;
    tickTable();
    while (k < TIMEDMINE_TICKS - 1 && el >= (s32)(s_tickAt[k + 1] * (f32)fuse + 0.5f)) k++;
    return k;
}

f32 portTimedMineTickGap(s32 fuse, s32 k)
{
    if (k < 1) k = 1;
    if (k > TIMEDMINE_TICKS) k = TIMEDMINE_TICKS;
    tickTable();
    return (s_tickAt[k] - s_tickAt[k - 1]) * (f32)fuse / (f32)MINE_SEC;
}

s32 portTimedMineInfo(const struct WeaponObjRecord *w, s32 *remain, s32 *fuse, s32 *step)
{
    (void) w; (void) remain; (void) fuse; (void) step;
    return 0;
}

s32 portTimedMineTicks(const struct WeaponObjRecord *w)
{
    (void) w;
    return -1;
}
