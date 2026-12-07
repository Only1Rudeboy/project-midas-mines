#!/usr/bin/env python3
"""Reproduce Rudi's approved beep cut and the game file (Rudi 07.12.2026, t1187u).

  cut_beep.py <remote_mine_real.wav> <out_game_22050.wav> [out_clean_44100.wav]

single_beep_clean.wav = his first beep cut 1:1 from remote_mine_real.wav
(44.1 kHz stereo -> mono mean of L/R), start sample 8769 (0.19884 s),
5013 samples (0.114 s), 2 ms (88 samples) linear fade in/out, no gain.
The game file Data/Sounds/remote_mine_beep.wav is that cut resampled to
22050 Hz with scipy resample_poly (Kaiser-windowed polyphase), nothing else -
the game sets the level at load (rms 0.30 = the old synth tick, peak cap 0.80).
The WAVs are NOT committed (no .wav in git).
"""
import sys, wave
import numpy as np
from scipy.signal import resample_poly

START, N, FADE = 8769, 5013, 88
src, dst = sys.argv[1], sys.argv[2]
clean = sys.argv[3] if len(sys.argv) > 3 else None
w = wave.open(src)
assert w.getframerate() == 44100 and w.getsampwidth() == 2
d = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float64).reshape(-1, w.getnchannels()).mean(1) / 32768.0
x = d[START:START + N].copy()
f = np.ones(N); f[:FADE] = np.linspace(0, 1, FADE); f[-FADE:] = np.linspace(1, 0, FADE)
x *= f

def write(path, y, sr):
    o = wave.open(path, 'wb'); o.setnchannels(1); o.setsampwidth(2); o.setframerate(sr)
    o.writeframes((np.clip(y, -1, 32767 / 32768) * 32767).astype('<i2').tobytes()); o.close()

if clean:
    write(clean, x, 44100)
y = resample_poly(x, 1, 2)
write(dst, y, 22050)
print("wrote", dst, len(y), "samples", round(len(y) / 22050, 4), "s, peak", round(float(np.abs(y).max()), 3), "rms", round(float(np.sqrt((y ** 2).mean())), 3))
