"""Each note of bassline.wav against the tune: the fundamental's peak in a note's spectrum.

Run where ./bassline wrote its file: python3 probe/pitch.py build/bassline.wav
"""

import sys

import numpy as np

STEP = 6000
TUNE = [33, 33, 45, 33, 36, 33, 45, 48, 33, 33, 45, 33, 31, 31, 43, 38]
SIZE = 1 << 20

left = np.fromfile(sys.argv[1], dtype="<f4", offset=44).reshape(-1, 2)[:, 0]
hertz = np.fft.rfftfreq(SIZE, 1 / 48000)
worst = 0.0
for note in range(len(left) // STEP):
    want = 440 * 2 ** ((TUNE[note % 16] - 69) / 12)
    frames = left[note * STEP : (note + 1) * STEP]
    spectrum = np.abs(np.fft.rfft(frames * np.hanning(STEP), SIZE))
    near = (hertz > want * 0.8) & (hertz < want * 1.2)
    got = hertz[near][np.argmax(spectrum[near])]
    worst = max(worst, abs(1200 * np.log2(got / want)))
print(f"{len(left) // STEP} notes, the furthest from the tune by {worst:.1f} cents")
