"""Two options for the on-screen keyboard's sounds (user, 2026-12-30), built
from the Glass parts so they sit with the rest of the set. Each option has
a letter key in three slightly different pitches (picked at random, as Move
is, so fast typing never sounds mechanical), Space and Delete.

  A, glass key: a felt tap with a tiny, very short E6 bell; Space a lower
     B5, Delete a quick falling B6 to E6.
  B, soft click: mostly the felt tap, like a quiet real key, with only a
     hint of tone; Space a deeper, wider click, Delete a muted double click.

Both sit a little under Move, since typing is the most frequent sound.

    python3 tools/sounds/synth_typing.py [output folder]

Writes each sound, plus demo-a.wav and demo-b.wav: "mario party" typed at
an easy pace, with two Deletes.
"""
import os
import sys

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import synth as base  # noqa: E402
import synth_glass2 as g2  # noqa: E402
from synth import SR, note, place, lowpass  # noqa: E402

LEVELS = {"type": -14, "type-space": -14, "type-delete": -14}


def repitch(y, cents):
    factor = 2 ** (cents / 1200)
    idx = np.arange(0, len(y) - 1, factor)
    return np.stack([np.interp(idx, np.arange(len(y)), y[:, c]) for c in (0, 1)], axis=1)


def sounds():
    rng = np.random.default_rng(53)
    g2.rng = rng
    thin = ((1, 1.0), (2.0, 0.04))
    s = {}
    # A, glass key
    s["a-type"] = g2.stereo_air(place([(0.0, g2.tap(0.22, centre=3000)),
                                       (0.002, 0.55 * g2.bell(note("E6"), 0.07, 0.018, attack=0.002,
                                                              partials=thin))], 0.07),
                                length=0.1, mix=0.08)
    s["a-type-space"] = g2.stereo_air(place([(0.0, g2.tap(0.24, centre=1800)),
                                             (0.002, 0.6 * g2.bell(note("B5"), 0.09, 0.024, attack=0.002,
                                                                   partials=thin))], 0.09),
                                      length=0.12, mix=0.09)
    s["a-type-delete"] = g2.stereo_air(place([(0.0, g2.tap(0.18, centre=2600)),
                                              (0.0, 0.5 * g2.bell(note("B6"), 0.05, 0.014, attack=0.002,
                                                                  partials=thin)),
                                              (0.035, 0.5 * g2.bell(note("E6"), 0.06, 0.018, attack=0.002,
                                                                    partials=thin))], 0.1),
                                       length=0.1, mix=0.08)
    # B, soft click
    body = lambda f, dur: lowpass(g2.bell(f, dur, 0.008, attack=0.001, partials=((1, 1.0),)), 3000)
    s["b-type"] = g2.stereo_air(place([(0.0, g2.tap(0.3, dur=0.015, centre=3400)),
                                       (0.0, 0.18 * body(note("E5"), 0.03))], 0.04),
                                length=0.06, mix=0.06)
    s["b-type-space"] = g2.stereo_air(place([(0.0, g2.tap(0.32, dur=0.02, centre=1700)),
                                             (0.0, 0.25 * body(note("B4"), 0.04))], 0.05),
                                      length=0.08, mix=0.08, width=0.9)
    s["b-type-delete"] = g2.stereo_air(place([(0.0, g2.tap(0.26, dur=0.012, centre=2800)),
                                              (0.04, g2.tap(0.2, dur=0.012, centre=2200))], 0.06),
                                       length=0.06, mix=0.06)
    return s


def variants(x):
    return [x if c == 0 else repitch(x, c) for c in (-30, 0, 30)]


def demo(finished, prefix):
    """'mario party' at about 6 keys a second, then two Deletes."""
    rng = np.random.default_rng(7)
    letters = variants(finished[prefix + "type"])
    parts, t = [], 0.3
    for ch in "mario party":
        sound = finished[prefix + "type-space"] if ch == " " else letters[rng.integers(3)]
        parts.append((t, sound))
        t += 0.16 + rng.uniform(-0.03, 0.03)
    t += 0.35
    for _ in range(2):
        parts.append((t, finished[prefix + "type-delete"]))
        t += 0.22
    total = int(SR * (t + 0.4))
    out = np.zeros((total, 2))
    for start, x in parts:
        i = int(SR * start)
        out[i:i + len(x)] += x[: total - i]
    return out


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "out-typing"
    os.makedirs(out, exist_ok=True)
    base.LEVELS.update(LEVELS)
    finished = {}
    for name, x in sounds().items():
        level = name.split("-", 1)[1]
        finished[name] = g2.finish(x, level)
        # A click this short reads louder than its 30 ms loudness says (its
        # peak would be near -4 dBFS), so B sits 6 dB lower.
        if name.startswith("b-"):
            finished[name] = finished[name] * 10 ** (-6 / 20)
    for name, y in finished.items():
        wavfile.write(os.path.join(out, name + ".wav"), SR, (np.clip(y, -1, 1) * 32767).astype(np.int16))
        print(f"{name:16s} {1000 * len(y) / SR:5.0f} ms  peak {20 * np.log10(np.abs(y).max()):6.1f} dBFS")
    for prefix in ("a-", "b-"):
        y = demo(finished, prefix)
        wavfile.write(os.path.join(out, "demo-" + prefix[0] + ".wav"), SR,
                      (np.clip(y, -1, 1) * 32767).astype(np.int16))


if __name__ == "__main__":
    main()
