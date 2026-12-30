"""Writes RecompStation's interface sounds to assets/sounds/.

Every sound is synthesized here from sine tones and filtered noise; nothing is
sampled or taken from elsewhere. Run from the repository root:

    python3 tools/sounds/generate.py

Needs Python 3 with numpy and scipy (only to regenerate; the WAV files are
committed). The chosen set is "Glass, refined", with option A for opening a
game and for Play (approved 2026-11-24), "settle" for the system menu
(approved 2026-11-25) and "glass key" for the on-screen keyboard (approved
2026-12-30).
"""
import os
import sys

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import synth as base  # noqa: E402
import synth_glass2 as g2  # noqa: E402
import synth_glass3 as g3  # noqa: E402
import synth_pause as sp  # noqa: E402
import synth_typing as st  # noqa: E402

OUT = os.path.join(HERE, "..", "..", "assets", "sounds")
SR = base.SR


def write(name, y):
    path = os.path.normpath(os.path.join(OUT, name + ".wav"))
    wavfile.write(path, SR, (np.clip(y, -1, 1) * 32767).astype(np.int16))
    print(f"{name:12s} {1000 * len(y) / SR:5.0f} ms  peak {20 * np.log10(np.abs(y).max()):6.1f} dBFS")


def repitch(y, cents):
    """Resample to shift pitch slightly; used for the three Move variants."""
    factor = 2 ** (cents / 1200)
    idx = np.arange(0, len(y) - 1, factor)
    return np.stack([np.interp(idx, np.arange(len(y)), y[:, c]) for c in (0, 1)], axis=1)


def main():
    os.makedirs(OUT, exist_ok=True)
    # Edge (end of a row) was dropped on 2026-11-24: Move alone is enough.
    kept = {name: g2.finish(x, name) for name, x in g2.build().items()
            if name not in ("select", "launch", "edge")}
    base.LEVELS.update(g3.LEVELS)
    # Same random state as when the options were reviewed, so the files
    # match the approved sounds exactly.
    g2.rng = np.random.default_rng(29)
    chosen = g3.sounds()
    kept["select"] = g2.finish(chosen["glass2a-select"][1], "select")
    kept["launch"] = g2.finish(chosen["glass2a-launch"][1], "launch")

    move = kept.pop("move")
    # Three slightly different pitches, picked at random while scrolling, so
    # holding a direction never sounds mechanical.
    for i, cents in enumerate((-18, 0, 18), start=1):
        write(f"move-{i}", move if cents == 0 else repitch(move, cents))
    # Opening the system (pause) menu: option A, "settle" (approved
    # 2026-11-25). Made last, with its own random state, so every sound
    # above stays as approved.
    base.LEVELS.update(sp.LEVELS)
    kept["pause"] = g2.finish(sp.sounds()["pause-a-settle"], "pause")
    for name in sorted(kept):
        write(name, kept[name])
    # The on-screen keyboard: option A, "glass key" (approved 2026-12-30),
    # with its own random state. Letters in three pitches, like Move.
    base.LEVELS.update(st.LEVELS)
    typing = {name[2:]: g2.finish(x, name[2:].split("-", 1)[0] if name.endswith("type") else name[2:])
              for name, x in st.sounds().items() if name.startswith("a-")}
    for i, letter in enumerate(st.variants(typing["type"]), start=1):
        write(f"type-{i}", letter)
    write("type-space", typing["type-space"])
    write("type-delete", typing["type-delete"])


if __name__ == "__main__":
    main()
