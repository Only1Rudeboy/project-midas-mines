/**
 * mod_mines.h - "Mines" mod (Project Midas, mods/mines_only_v1).
 *
 * New Remote, Timed and Proximity mines on the original game: new meshes and
 * textures (Data/Models, port_models.c), the remote mine's LED chase, the
 * timed mine's 30-segment countdown ring, the proximity mine's sensor lights
 * (port_mineprops.c) and the mine beep (Data/Sounds/remote_mine_beep.wav).
 * Gameplay stays stock: the same fuses, damage, triggers and pickups as the
 * N64 game.
 *
 * Switch: midas.ini [display] mod_mines=1 (default) / 0 = the original mines,
 * or Port Options -> "New Mines". mines_hq=1 (default) uses the *_hq meshes,
 * 0 the low-poly ones (ini only). Both take effect at the next model load
 * (next level start). Single player only (the overlay and beep).
 */
#ifndef MOD_MINES_H
#define MOD_MINES_H

#include <ultra64.h>

s32  modMinesCfgGet(void);
void modMinesCfgSet(s32 on);
s32  modMinesHqGet(void);
void modMinesHqSet(s32 on);

/* port_models.c: the OBJ base name (no .obj) for ROM model base `base`
 * ("chrremotemine", "timedmine", ...), NULL = not a mine / mod off. */
const char *portMinesObjFor(const char *base);

#endif
