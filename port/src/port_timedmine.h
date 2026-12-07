/* port_timedmine.h (mods/mines_only_v1) - the timed mine's 30-tick countdown
 * maths for the ring and beep (port_mineprops.c). The fuse itself is the
 * original game's (gun.c / propobj.c untouched): this build has no 6:00
 * Arkhangelsk fuse, so portTimedMineInfo / portTimedMineTicks always report
 * "not a module mine" and the overlay follows the stock weapon timer. */
#ifndef PORT_TIMEDMINE_H
#define PORT_TIMEDMINE_H

#include <ultra64.h>

struct WeaponObjRecord;

#define TIMEDMINE_TICKS 30
/* ticks done (0..30) after fuse - remain of fuse ticks have run (60 Hz) */
s32 portTimedMineTicksDone(s32 fuse, s32 remain);
/* seconds from tick k-1 to tick k (k = 1..30) */
f32 portTimedMineTickGap(s32 fuse, s32 k);
/* always 0 / -1 here (stock fuse); kept so port_mineprops.c is the same file as on the Midas branches */
s32 portTimedMineInfo(const struct WeaponObjRecord *w, s32 *remain, s32 *fuse, s32 *step);
s32 portTimedMineTicks(const struct WeaponObjRecord *w);

#endif
