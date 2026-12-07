/* port_mineprops.c - dynamic visuals of the Remote and Timed mine OBJ props
 * (Data/Models/chrremotemine[_hq].obj, chrtimedmine[_hq].obj):
 *   Remote mine: the six LEDs chase 4 -> 1 -> 0 -> 2 -> 5 -> 3, 0.19 s a step,
 *                while the mine is planted (thrown / armed).
 *   Timed mine:  the countdown ring shows the time left, 1 degree = 1 second
 *                (6:00 = full ring), 72 segments (HQ) / 36 (LQ); red at
 *                <= 1:00, yellow at <= 3:00, green above.
 * Drawn only while port_models.c has the new mesh in place (never on the ROM
 * model, never with GE_NOMODELS / hd_models=0) and in the layout of the
 * variant that loaded (HQ / LQ). Single player only. */
#ifndef PORT_MINEPROPS_H
#define PORT_MINEPROPS_H

#include <ultra64.h>

struct PropRecord;

/* propobj.c chrobjRenderProp, right after the prop's model was drawn, and
 * sub_GAME_7F04AC20 for child props (a mine stuck on a tank or door).
 * opaque: 1 = the opaque pass of a fully visible prop (the only one drawn). */
Gfx *portMinePropsDraw(struct PropRecord *prop, Gfx *gdl, s32 opaque);

/* propobj.c, once per game frame (the object tick): the mine sounds. Dev
 * builds (MIDAS_DEV_HARNESS): GE_MINEPROPS_CHECK=1 the floor self-check
 * (remote, timed and proximity mines planted ahead of Bond). */
void portMinePropsTick(void);

struct ModelRoData_DisplayListRecord;
/* propobj.c propobjFindHit: for a world mine OBJ, the stock ROM DL to run
 * the bullet test on (the replacement's bodies sit behind G_DL calls the
 * test does not follow); NULL = test the record as is. */
Gfx *portMinePropsHitDl(const struct ModelRoData_DisplayListRecord *rec);

struct WeaponObjRecord;
/* port_timedmine.c: 1 while the prop shows the new Timed Mine OBJ (HQ or
 * LQ, single player) - its countdown then runs the 30-tick ring and sound */
s32 portMinePropsTimedOwns(struct WeaponObjRecord *w);
/* port_timedmine.c, countdown tick k (1..30) of a mine it owns the fuse of
 * (portMinePropsTimedOwns): plays the tick. gap: seconds since the previous
 * one. 1 = played, 0 = not the new OBJ. */
s32 portMinePropsTimedTick(struct WeaponObjRecord *w, s32 remain, f32 gap, s32 k);

/* audio_pc.c portAudioPump: mixes the mine ticks into the 22050 Hz stereo
 * frame (interleaved s16, samples = frames) after the synth. */
void portMinePropsMix(s16 *buf, u32 samples);

#endif
