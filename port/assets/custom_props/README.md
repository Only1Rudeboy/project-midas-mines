# Mines mod assets (project-midas-mines)

The 22 files in `Models/` are the new Remote, Timed and Proximity mines: one low-poly
mesh and one `*_hq` mesh each, for the planted / pickup prop (`chr*.obj`) and the
model Bond holds (`remotemine.obj`, `timedmine.obj`, `proximitymine.obj`), plus the
CI4 pictures they use (`mine_*_lq.bmp`, `mine_*_hq.bmp`). They contain no ROM data.

**The mine models and textures (remote, timed, proximity) were made for Project Midas
by Rudeboy and are free for anyone to use, modify and share in their own mods. No
permission or credit is required.**

Install: copy `Models/*` to `<game folder>/Data/Models/` and
`Data/Sounds/remote_mine_beep.wav` (repo root) to `<game folder>/Data/Sounds/`.

## Mine sound

- `Data/Sounds/remote_mine_beep.wav` (16-bit PCM, 22050 Hz mono) is the beep.
- Remote Mine: the beep plays on every LED chase step (every 0.19 s) while it is planted.
- Timed Mine: the same beep is its countdown tick (30 ticks over the original fuse,
  faster and faster, pitch rising over the last 2 seconds).
- Proximity Mine: built-in arming tick and sonar ping.
- Missing / unreadable wav: a built-in synthesised tick is used instead.
- `port/tools/minebeep/cut_beep.py` re-creates the wav from the original recording.
