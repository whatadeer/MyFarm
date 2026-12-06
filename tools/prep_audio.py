#!/usr/bin/env python3
"""Builds the game's sound-effect bank: sfx/<event>_<n>.pcm.

Every clip is mono PCM16 little-endian at 22050 Hz with no header (the
format core::audio::Clip and both platform backends load). Sources:

  * Kenney "Game Assets 1" audio (CC0)   -> itch/Kenney/Audio/...
  * Cup Nooble's Sprout Lands Sorry pack -> itch/SproutLands/Sprout Sorry pack/Audio
    (only where a clip genuinely fits the event)
  * procedural recipes in this file, for what neither pack has: animal
    calls, the four magic schools, snow/water footsteps, the level-up
    jingle, small UI plucks, and layers that make e.g. a chop sound woody.

The event list and variant counts MUST match core/sfx_bank.cpp's table;
tests/test_sfx_bank.cpp fails if a clip it names is missing.

Kenney's clips are Ogg Vorbis, which the standard library can't read, so
this runs in a small container with numpy + soundfile (the host needs
neither). From the repository root, in PowerShell:

    podman build -t myfarm-audio -f tools/audio.Containerfile tools
    podman run --rm -v "${PWD}:/project" -v "<path-to>/itch:/itch:ro" `
        myfarm-audio python -I tools/prep_audio.py --itch /itch

(`itch/` is gitignored; in a git worktree point --itch at the main
checkout's itch folder.) Output is deterministic: every procedural recipe
seeds its own RNG, so re-running it rewrites identical files.
"""

import argparse
import pathlib
import sys

import numpy as np

try:
    import soundfile as sf
except ImportError:  # pragma: no cover - explained in the docstring
    sys.exit("prep_audio.py needs numpy + soundfile; run it in the myfarm-audio container (see the docstring)")

SR = 22050
ROOT = pathlib.Path(__file__).resolve().parent.parent
SFX_DIR = ROOT / "sfx"

KENNEY = None  # set in main(): <itch>/Kenney/Audio
SORRY = None   # <itch>/SproutLands/Sprout Sorry pack/Audio

# --------------------------------------------------------------------------
# Loading and shaping helpers
# --------------------------------------------------------------------------


def resample(x, sr_in, sr_out):
    """Band-limited resample by FFT (zero-phase, no aliasing)."""
    if sr_in == sr_out or len(x) == 0:
        return x.astype(np.float64)
    n_out = max(1, int(round(len(x) * sr_out / sr_in)))
    pad = len(x) // 8 + 64  # zero padding keeps the circular FFT from wrapping the tail onto the head
    xp = np.concatenate([x, np.zeros(pad)])
    n_out_p = int(round(len(xp) * sr_out / sr_in))
    X = np.fft.rfft(xp)
    keep = n_out_p // 2 + 1
    Y = np.zeros(keep, dtype=complex)
    m = min(keep, len(X))
    Y[:m] = X[:m]
    y = np.fft.irfft(Y, n_out_p) * (n_out_p / len(xp))
    return y[:n_out]


def load(path):
    data, sr = sf.read(str(path), dtype="float64", always_2d=True)
    return resample(data.mean(axis=1), sr, SR)


def trim(x, thresh=0.02, lead=0.004, max_s=None, start_s=0.0):
    """Drop leading/trailing silence (relative to the peak), keep a short lead-in."""
    if start_s:
        x = x[int(start_s * SR):]
    a = np.abs(x)
    if a.max() <= 0:
        return x
    idx = np.nonzero(a > a.max() * thresh)[0]
    s = max(0, idx[0] - int(lead * SR))
    e = idx[-1] + int(0.02 * SR)
    x = x[s:e]
    if max_s is not None and len(x) > int(max_s * SR):
        x = x[: int(max_s * SR)]
    return x


def fade(x, fin=0.002, fout=0.02):
    x = x.copy()
    a = min(len(x), int(fin * SR))
    b = min(len(x), int(fout * SR))
    if a:
        x[:a] *= np.linspace(0, 1, a)
    if b:
        x[-b:] *= np.linspace(1, 0, b) ** 2
    return x


def _spectral(x, resp):
    n = len(x)
    pad = 2048
    X = np.fft.rfft(np.concatenate([x, np.zeros(pad)]))
    f = np.fft.rfftfreq(n + pad, 1.0 / SR)
    return np.fft.irfft(X * resp(f), n + pad)[:n]


def lp(x, fc, order=2):
    return _spectral(x, lambda f: 1.0 / np.sqrt(1.0 + (f / fc) ** (2 * order)))


def hp(x, fc, order=2):
    return _spectral(x, lambda f: 1.0 / np.sqrt(1.0 + (fc / np.maximum(f, 1e-3)) ** (2 * order)))


def bp(x, fc, q=2.0):
    return _spectral(x, lambda f: 1.0 / np.sqrt(1.0 + (q * (f / fc - fc / np.maximum(f, 1e-3))) ** 2))


def pitch(x, factor):
    """Varispeed: factor > 1 = higher and shorter."""
    return resample(x, SR * factor, SR)


def at(x, n):
    """Pad/crop to n samples."""
    if len(x) >= n:
        return x[:n]
    return np.concatenate([x, np.zeros(n - len(x))])


def layer(*parts):
    """parts: (signal, offset_seconds, gain)."""
    n = max(max(0, int(off * SR)) + len(sig) for sig, off, _ in parts)
    out = np.zeros(n)
    for sig, off, g in parts:
        o = max(0, int(off * SR))
        out[o:o + len(sig)] += sig * g
    return out


def space(x, delay=0.07, fb=0.35, wet=0.25, tail=0.5):
    """A little room: two feedback combs, low-passed."""
    x = np.concatenate([x, np.zeros(int(tail * SR))])
    out = x.copy()
    for d, g in ((delay, fb), (delay * 1.37, fb * 0.9)):
        n = int(d * SR)
        y = np.zeros_like(x)
        for i in range(0, len(x), n):
            seg = x[i:i + n]
            prev = y[i - n:i - n + len(seg)] if i >= n else np.zeros(len(seg))
            y[i:i + len(seg)] = seg + prev * g
        out += lp(y - x, 3500) * wet
    return out


def K(rel, **kw):
    x = load(KENNEY / rel)
    return shape(x, **kw)


def S(name, **kw):
    x = load(SORRY / name)
    return shape(x, **kw)


def shape(x, max_s=None, start_s=0.0, p=None, lpf=None, hpf=None, gain=1.0, thresh=0.02):
    x = trim(x, thresh=thresh, max_s=None, start_s=start_s)
    if p:
        x = pitch(x, p)
    if max_s is not None:
        x = x[: int(max_s * SR)]
    if lpf:
        x = lp(x, lpf)
    if hpf:
        x = hp(x, hpf)
    return fade(x) * gain


# --------------------------------------------------------------------------
# Procedural building blocks (each takes an explicit rng/seed)
# --------------------------------------------------------------------------


def t_axis(dur):
    return np.arange(int(dur * SR)) / SR


def env_exp(dur, tau, attack=0.002):
    t = t_axis(dur)
    e = np.exp(-t / tau)
    a = int(attack * SR)
    if a:
        e[:a] *= np.linspace(0, 1, a)
    return e


def env_ad(dur, attack, decay_tau):
    t = t_axis(dur)
    up = np.clip(t / max(attack, 1e-4), 0, 1)
    down = np.exp(-np.maximum(t - attack, 0) / decay_tau)
    return up * down


def sweep(dur, f0, f1, curve=1.0):
    t = t_axis(dur)
    x = (t / max(dur, 1e-9)) ** curve
    f = f0 + (f1 - f0) * x
    return 2 * np.pi * np.cumsum(f) / SR


def osc_sine(phase):
    return np.sin(phase)


def osc_saw(phase, harmonics=12):
    out = np.zeros_like(phase)
    for k in range(1, harmonics + 1):
        out += np.sin(k * phase) / k
    return out * 0.6


def noise(rng, dur):
    return rng.uniform(-1, 1, int(dur * SR))


def bell(freq, dur=1.2, tau=0.35, ratio=3.5, index=1.6):
    t = t_axis(dur)
    mod = np.sin(2 * np.pi * freq * ratio * t) * index * np.exp(-t * 7)
    return np.sin(2 * np.pi * freq * t + mod) * env_exp(dur, tau)


def pluck(freq, dur, rng, decay=0.996, bright=0.5):
    """Karplus-Strong, like the music synth's pluck."""
    n = max(2, int(round(SR / freq)))
    buf = lp(rng.uniform(-1, 1, n), SR * bright * 0.25 + 200)
    buf -= buf.mean()
    out = np.zeros(int(dur * SR))
    for i in range(len(out)):
        j = i % n
        out[i] = buf[j]
        buf[j] = 0.5 * decay * (buf[j] + buf[(j + 1) % n])
    return out


def knock(freq, tau=0.045, seed=0, dur=0.25):
    """A woody knock: a damped resonance excited by a click."""
    rng = np.random.default_rng(seed)
    exc = noise(rng, dur) * env_exp(dur, 0.004)
    body = bp(exc, freq, q=6.0) * 6
    tone = np.sin(2 * np.pi * freq * t_axis(dur)) * env_exp(dur, tau)
    return (body + tone * 0.6) * env_exp(dur, tau * 1.6, attack=0.0005)


def thud(f0=120, f1=50, dur=0.22, tau=0.07, seed=0):
    rng = np.random.default_rng(seed)
    body = np.sin(sweep(dur, f0, f1, 0.4)) * env_exp(dur, tau)
    grit = lp(noise(rng, dur), 900) * env_exp(dur, 0.02)
    return body + grit * 0.5


def grains(rng, dur, rate, glen=(0.001, 0.004), band=(1500, 6000), decay=None):
    """Granular crunch: many tiny filtered clicks."""
    out = np.zeros(int(dur * SR))
    t = 0.0
    while t < dur:
        t += rng.exponential(1.0 / rate)
        if t >= dur:
            break
        g = int(rng.uniform(*glen) * SR) + 2
        click = rng.uniform(-1, 1, g) * np.hanning(g)
        i = int(t * SR)
        amp = rng.uniform(0.3, 1.0) * (np.exp(-t / decay) if decay else 1.0)
        out[i:i + g] += click[: len(out) - i] * amp
    return bp(out, np.sqrt(band[0] * band[1]), q=0.8)


def bubble(rng, f0=500, f1=1100, dur=0.06):
    return np.sin(sweep(dur, f0, f1, 0.7)) * env_ad(dur, 0.004, dur / 3)


def formant(src, f1, f2, q1=4.0, q2=5.0, g2=0.6):
    return bp(src, f1, q1) + bp(src, f2, q2) * g2


# --------------------------------------------------------------------------
# Recipes for the procedural events
# --------------------------------------------------------------------------


def r_dirt(seed):
    rng = np.random.default_rng(seed)
    body = lp(noise(rng, 0.25), 1400) * env_ad(0.25, 0.008, 0.06)
    crunch = grains(rng, 0.2, 900, band=(800, 4000), decay=0.06)
    return layer((body, 0.0, 0.8), (crunch, 0.0, 1.2), (thud(140, 70, 0.2, 0.04, seed), 0.0, 0.5))


def r_snow_step(seed):
    rng = np.random.default_rng(seed)
    crunch = grains(rng, 0.2, 2200, glen=(0.0006, 0.002), band=(1800, 7000), decay=0.07)
    body = lp(noise(rng, 0.2), 900) * env_ad(0.2, 0.01, 0.05)
    squeak = np.sin(sweep(0.06, rng.uniform(1100, 1400), rng.uniform(900, 1100))) * env_ad(0.06, 0.01, 0.02)
    return layer((crunch, 0.0, 1.4), (body, 0.0, 0.6), (squeak, 0.0, 0.08))


def r_water_step(seed):
    rng = np.random.default_rng(seed)
    slosh = bp(noise(rng, 0.3), rng.uniform(700, 1000), q=1.2) * env_ad(0.3, 0.02, 0.07)
    parts = [(slosh, 0.0, 1.0)]
    for _ in range(2):
        parts.append((bubble(rng, rng.uniform(400, 600), rng.uniform(900, 1400), 0.05), rng.uniform(0.03, 0.12), 0.25))
    return layer(*parts)


def r_splash(seed):
    rng = np.random.default_rng(seed)
    burst = bp(noise(rng, 0.6), 2200, q=0.5) * env_ad(0.6, 0.006, 0.12)
    parts = [(burst, 0.0, 1.0), (thud(160, 80, 0.2, 0.05, seed), 0.0, 0.5)]
    for _ in range(5):
        parts.append((bubble(rng, rng.uniform(350, 600), rng.uniform(800, 1500), rng.uniform(0.04, 0.08)),
                      rng.uniform(0.05, 0.35), rng.uniform(0.15, 0.3)))
    return layer(*parts)


def r_plop(seed):
    rng = np.random.default_rng(seed)
    return layer((bubble(rng, 250, 700, 0.09), 0.0, 1.0), (lp(noise(rng, 0.12), 1500) * env_exp(0.12, 0.02), 0.0, 0.3))


def r_munch(seed):
    rng = np.random.default_rng(seed)
    parts = []
    for i in range(3):
        c = grains(rng, 0.07, 1800, glen=(0.0008, 0.003), band=(1200, 5000), decay=0.03)
        parts.append((c, i * 0.12 + rng.uniform(-0.01, 0.01), 1.0 - i * 0.15))
    return layer(*parts)


def r_gulp(seed):
    rng = np.random.default_rng(seed)
    g = formant(osc_saw(sweep(0.16, 420, 240)), 600, 1100) * env_ad(0.16, 0.01, 0.05)
    return layer((g, 0.0, 1.0), (g * 0.8, 0.2, 1.0), (bubble(rng, 300, 650, 0.06), 0.33, 0.3))


def r_pop(seed):
    rng = np.random.default_rng(seed)
    return np.sin(sweep(0.07, rng.uniform(380, 450), rng.uniform(950, 1150), 0.6)) * env_ad(0.07, 0.003, 0.02)


def r_rustle(seed, dur=0.25):
    rng = np.random.default_rng(seed)
    return grains(rng, dur, 700, glen=(0.002, 0.008), band=(1500, 6000)) * env_ad(dur, 0.03, dur / 3)


def r_levelup():
    rng = np.random.default_rng(7)
    notes = [523.25, 659.25, 783.99, 1046.5]
    parts = []
    for i, f in enumerate(notes):
        parts.append((pluck(f, 0.7, rng, 0.997, 0.8), i * 0.085, 0.8))
        parts.append((bell(f * 2, 0.8, 0.25), i * 0.085, 0.18))
    for f in (523.25, 659.25, 783.99):
        parts.append((bell(f, 1.2, 0.45, ratio=2.0, index=0.8), 0.36, 0.3))
    return space(layer(*parts), 0.11, 0.3, 0.3)


def r_deny():
    t1 = np.sign(np.sin(sweep(0.09, 392, 392))) * env_ad(0.09, 0.004, 0.05)
    t2 = np.sign(np.sin(sweep(0.14, 294, 280))) * env_ad(0.14, 0.004, 0.06)
    return lp(layer((t1, 0.0, 1.0), (t2, 0.1, 1.0)), 1200) * 0.8


def r_hurt(seed):
    rng = np.random.default_rng(seed)
    return layer((thud(180, 60, 0.25, 0.06, seed), 0.0, 1.0),
                 (lp(noise(rng, 0.12), 2500) * env_exp(0.12, 0.02), 0.0, 0.5))


def r_poof(seed):
    rng = np.random.default_rng(seed)
    n = noise(rng, 0.5)
    # a falling low-pass: chop into segments with descending cutoff
    seg = len(n) // 8
    out = np.concatenate([lp(n[i * seg:(i + 1) * seg], 4000 * (0.65 ** i) + 200) for i in range(8)])
    return out * env_ad(len(out) / SR, 0.01, 0.12) + at(thud(140, 60, 0.2, 0.05, seed), len(out)) * 0.4


def r_chime_ding():
    return space(layer((bell(1318.5, 1.0, 0.4), 0.0, 0.8), (bell(1975.5, 0.8, 0.3), 0.05, 0.4)), 0.09, 0.3, 0.25)


def r_heart_sparkle():
    rng = np.random.default_rng(11)
    parts = [(bell(f, 0.7, 0.2), i * 0.07, 0.5) for i, f in enumerate([1318.5, 1568.0, 1975.5, 2637.0])]
    parts.append((grains(rng, 0.5, 300, band=(4000, 9000)) * env_ad(0.5, 0.05, 0.15), 0.0, 0.3))
    return space(layer(*parts), 0.1, 0.3, 0.3)


def r_ui_pluck(up):
    rng = np.random.default_rng(21 if up else 22)
    a, b = (659.25, 987.77) if up else (987.77, 659.25)
    return layer((pluck(a, 0.25, rng, 0.993, 0.6), 0.0, 0.7), (pluck(b, 0.3, rng, 0.993, 0.6), 0.06, 0.7))


# --- animals -------------------------------------------------------------


def r_cluck(seed):
    rng = np.random.default_rng(seed)
    parts = []
    t = 0.0
    n = rng.integers(2, 4)
    for i in range(n + 1):
        last = i == n
        dur = 0.16 if last else rng.uniform(0.05, 0.07)
        f0 = rng.uniform(420, 520)
        f1 = f0 * (1.5 if last else 0.85)
        src = osc_saw(sweep(dur, f0, f1, 0.5), 20) + noise(rng, dur) * 0.15
        v = formant(src, 1100, 2600, 3.0, 4.0, 0.5) * env_ad(dur, 0.006, dur / 2.5)
        parts.append((v, t, 1.0))
        t += dur + rng.uniform(0.04, 0.09)
    return layer(*parts)


def r_moo(seed):
    rng = np.random.default_rng(seed)
    dur = rng.uniform(1.0, 1.3)
    f = sweep(dur, rng.uniform(100, 115), rng.uniform(88, 96), 1.3)
    src = osc_saw(f, 30) * (1 + 0.03 * np.sin(2 * np.pi * 5 * t_axis(dur)))
    # "mm" closed, opening to "oo": crossfade a dark low-pass into the formant voice.
    openness = np.clip(t_axis(dur) / 0.35, 0, 1)
    voice = lp(src, 350) * (1 - openness) + formant(src, 520, 900, 3.0, 4.0, 0.5) * 1.6 * openness
    return voice * env_ad(dur, 0.12, dur / 2.2)


def r_oink(seed):
    rng = np.random.default_rng(seed)
    parts = []
    for i in range(2):
        dur = rng.uniform(0.12, 0.18)
        src = osc_saw(sweep(dur, rng.uniform(170, 210), rng.uniform(140, 160)), 25)
        rasp = 1 + 0.6 * np.sign(np.sin(2 * np.pi * 38 * t_axis(dur)))
        v = formant(src * rasp + noise(rng, dur) * 0.3, 700, 1300, 3.0, 3.0) * env_ad(dur, 0.01, dur / 2)
        parts.append((v, i * rng.uniform(0.17, 0.24), 1.0 - 0.2 * i))
    return layer(*parts)


def r_meow(seed):
    rng = np.random.default_rng(seed)
    dur = rng.uniform(0.5, 0.65)
    t = t_axis(dur)
    x = t / dur
    f = 480 + 300 * np.sin(np.pi * np.clip(x * 1.2, 0, 1)) - 60 * x
    src = osc_saw(2 * np.pi * np.cumsum(f) / SR, 18)
    # "mi-aa-ow": formant glides up then down
    seg = len(src) // 6
    out = np.concatenate([bp(src[i * seg:(i + 1) * seg], c, 3.0) for i, c in
                          enumerate([1800, 1500, 1300, 1200, 950, 800])])
    return out * env_ad(len(out) / SR, 0.05, dur / 2.5) * 1.5


def r_howl(seed):
    rng = np.random.default_rng(seed)
    dur = rng.uniform(1.6, 2.0)
    t = t_axis(dur)
    x = t / dur
    f = np.where(x < 0.3, 380 + 240 * (x / 0.3), 620 - 140 * ((x - 0.3) / 0.7) ** 2)
    f = f * (1 + 0.012 * np.sin(2 * np.pi * 5.5 * t) * np.clip((x - 0.2) * 3, 0, 1))
    ph = 2 * np.pi * np.cumsum(f) / SR
    src = np.sin(ph) + 0.25 * np.sin(2 * ph) + 0.08 * np.sin(3 * ph)
    voice = lp(src, 1500) * env_ad(dur, 0.25, dur / 2.5)
    return space(voice, 0.13, 0.45, 0.35, tail=0.8)


def r_yip(seed):
    rng = np.random.default_rng(seed)
    dur = rng.uniform(0.1, 0.14)
    src = osc_saw(sweep(dur, rng.uniform(850, 950), rng.uniform(650, 750), 0.4), 14) + noise(rng, dur) * 0.2
    return formant(src, 1600, 2800, 2.5, 3.0, 0.5) * env_ad(dur, 0.006, dur / 2.5) * 1.3


# --- magic schools -------------------------------------------------------


def r_bloom(seed):
    """Bloom: life rising - a major arpeggio of soft bells over a leafy swell."""
    rng = np.random.default_rng(seed)
    root = [523.25, 587.33][seed % 2]
    ratios = [1, 1.25, 1.5, 2, 2.5]
    parts = [(bell(root * r, 0.9, 0.3, ratio=2.0, index=0.9), i * 0.06, 0.45) for i, r in enumerate(ratios)]
    air = bp(noise(rng, 0.9), 3000, q=0.7) * env_ad(0.9, 0.35, 0.2)
    parts.append((air, 0.0, 0.35))
    parts.append((r_rustle(seed + 100, 0.5), 0.05, 0.6))
    return space(layer(*parts), 0.09, 0.35, 0.3)


def r_frost(seed):
    """Frost: crystalline sparkles and a cold hiss falling in pitch."""
    rng = np.random.default_rng(seed)
    parts = []
    for _ in range(9):
        f = rng.uniform(2200, 5200)
        parts.append((bell(f, 0.5, rng.uniform(0.08, 0.2), ratio=1.41, index=0.6), rng.uniform(0, 0.45),
                      rng.uniform(0.15, 0.3)))
    hiss = noise(rng, 0.8)
    seg = len(hiss) // 6
    hiss = np.concatenate([bp(hiss[i * seg:(i + 1) * seg], 7000 * 0.8 ** i, 1.0) for i in range(6)])
    parts.append((hiss * env_ad(len(hiss) / SR, 0.03, 0.2), 0.0, 0.4))
    return space(layer(*parts), 0.12, 0.4, 0.35)


def r_ember(seed):
    """Ember: a fire whoosh that flares and settles, with crackles."""
    rng = np.random.default_rng(seed)
    n = noise(rng, 0.9)
    seg = len(n) // 9
    cut = [300, 600, 1400, 3000, 2600, 1800, 1200, 900, 700]
    whoosh = np.concatenate([lp(n[i * seg:(i + 1) * seg], c) for i, c in enumerate(cut)])
    whoosh *= env_ad(len(whoosh) / SR, 0.18, 0.25)
    crackle = grains(rng, 0.8, 40, glen=(0.0005, 0.002), band=(1500, 8000)) * 2
    rumble = lp(noise(rng, 0.9), 150) * env_ad(0.9, 0.1, 0.3)
    return layer((whoosh, 0.0, 1.0), (crackle, 0.1, 0.5), (rumble, 0.0, 0.8))


def r_hollow(seed):
    """Hollow: a dark swell - detuned low drones and a sinking minor second."""
    rng = np.random.default_rng(seed)
    dur = 1.3
    t = t_axis(dur)
    base = [55.0, 61.7][seed % 2]
    drone = (np.sin(2 * np.pi * base * t) + np.sin(2 * np.pi * base * 1.013 * t) + 0.5 * np.sin(2 * np.pi * base * 2.01 * t))
    swell = np.clip(t / 0.6, 0, 1) ** 2 * np.exp(-np.maximum(t - 0.6, 0) / 0.25)
    breath = lp(noise(rng, dur), 600) * swell
    tones = layer((bell(base * 8, 0.8, 0.3, ratio=1.5, index=0.5), 0.45, 0.25),
                  (bell(base * 8 * 0.944, 0.9, 0.35, ratio=1.5, index=0.5), 0.65, 0.25))
    return space(layer((drone * swell * 0.5, 0.0, 1.0), (breath, 0.0, 0.6), (tones, 0.0, 1.0)), 0.15, 0.4, 0.3)


# --------------------------------------------------------------------------
# The bank. Order of variants doesn't matter; counts must match sfx_bank.cpp.
# --------------------------------------------------------------------------

STONE = "Foley sounds (85 sounds)/Stone and rocks (16 sounds)/"
SWORD = "Foley sounds (85 sounds)/Swords (30 sounds)/"
WOOSH = "Foley sounds (85 sounds)/Woosh (8 sounds)/"
BATH = "Foley sounds (85 sounds)/Bathroom (11 sounds)/"
RPG = "RPG sounds (50 sounds)/"
UI = "UI sounds (50 sounds)/"
RETRO = "Retro sounds (35 sounds)/"
STEEL = "Jingle sounds (85 sounds)/jingles_STEEL/"


def bank():
    """event -> list of zero-arg callables producing float signals."""
    chop = lambda p, s: lambda: layer((K(RPG + "chop.ogg", p=p), 0.0, 1.0), (knock(520 * p, 0.04, s), 0.0, 0.5))
    mine = lambda a, b: lambda: layer((K(SWORD + a), 0.0, 0.8), (K(STONE + b), 0.0, 0.9))
    grass = lambda n, s: lambda: layer((K(RPG + n, lpf=2200), 0.0, 0.8), (r_rustle(s, 0.15), 0.0, 0.35))
    wood = lambda n, s, f: lambda: layer((K(RPG + n, lpf=3000), 0.0, 0.45), (knock(f, 0.03, s), 0.0, 0.8))
    return {
        "till": [lambda: layer((K(STONE + "stoneDragHit1.ogg", max_s=0.3, lpf=2800), 0.0, 0.8), (r_dirt(1), 0.0, 0.7)),
                 lambda: layer((K(STONE + "stoneDragHit2.ogg", max_s=0.3, lpf=2800), 0.0, 0.8), (r_dirt(2), 0.0, 0.7)),
                 lambda: layer((K(STONE + "stoneDragHit3.ogg", max_s=0.3, lpf=2800), 0.0, 0.8), (r_dirt(3), 0.0, 0.7))],
        "dig": [lambda: layer((K(STONE + "stoneDrag1.ogg", max_s=0.35, lpf=2400), 0.0, 0.7), (r_dirt(11), 0.0, 1.0)),
                lambda: layer((K(STONE + "stoneDrag2.ogg", max_s=0.35, lpf=2400), 0.0, 0.7), (r_dirt(12), 0.0, 1.0)),
                lambda: layer((K(STONE + "stoneDrag4.ogg", max_s=0.35, lpf=2400), 0.0, 0.7), (r_dirt(13), 0.0, 1.0))],
        "chop": [chop(1.0, 1), chop(0.89, 2), chop(1.12, 3)],
        "mine": [mine("swordStone1.ogg", "stoneHit1.ogg"), mine("swordStone2.ogg", "stoneHit2.ogg"),
                 mine("swordStone3.ogg", "stoneHit4.ogg"), mine("swordStone4.ogg", "stoneHit5.ogg")],
        "demolish": [lambda: layer((K(RPG + "doorClose_4.ogg", max_s=0.45), 0.0, 1.0), (thud(110, 50, 0.3, 0.08, 1), 0.0, 0.6)),
                     lambda: layer((K(STONE + "stonesHit1.ogg"), 0.0, 0.9), (K(STONE + "rockHit2.ogg"), 0.04, 0.8),
                                   (thud(100, 45, 0.3, 0.08, 2), 0.0, 0.6)),
                     lambda: layer((K(RPG + "bookPlace2.ogg", p=0.7), 0.0, 1.0), (K(STONE + "stonesHit2.ogg"), 0.03, 0.7))],
        "plant": [lambda: S("blup_1.wav"),
                  lambda: layer((K(RPG + "cloth2.ogg", lpf=3000, max_s=0.25), 0.0, 0.8), (r_dirt(21), 0.0, 0.5),
                                (r_pop(21), 0.08, 0.25)),
                  lambda: layer((K(RPG + "cloth3.ogg", lpf=3000, max_s=0.25), 0.0, 0.8), (r_dirt(22), 0.0, 0.5),
                                (r_pop(22), 0.08, 0.25))],
        "place": [lambda: K(RPG + "bookPlace1.ogg"), lambda: K(RPG + "bookPlace2.ogg"), lambda: K(RPG + "bookPlace3.ogg")],
        "harvest": [lambda: S("bing_1.wav"),
                    lambda: layer((K(RPG + "cloth1.ogg", max_s=0.3), 0.0, 0.7), (r_pop(31), 0.05, 0.6)),
                    lambda: layer((K(RPG + "cloth4.ogg", max_s=0.3), 0.0, 0.9), (r_pop(32), 0.05, 0.6))],
        "levelup": [r_levelup, lambda: K(STEEL + "jingles_STEEL06.ogg", thresh=0.01)],
        "deny": [lambda: S("boo_1.wav"), r_deny],
        "ui": [lambda: K(UI + "click1.ogg"), lambda: K(UI + "click3.ogg"), lambda: K(UI + "switch11.ogg")],
        "bite": [lambda: layer((K(BATH + "drip2.ogg", p=0.55), 0.0, 1.0), (r_plop(41), 0.0, 0.6)),
                 lambda: layer((K(BATH + "drip3.ogg", p=0.5), 0.0, 1.0), (r_plop(42), 0.0, 0.6))],
        "splash": [lambda: layer((K(BATH + "sinkWater1.ogg", max_s=0.5), 0.0, 0.7), (r_splash(51), 0.0, 0.6)),
                   lambda: layer((K(BATH + "sinkWater4.ogg", max_s=0.5), 0.0, 0.7), (r_splash(52), 0.0, 0.6)),
                   lambda: r_splash(53)],
        "eat": [lambda: r_munch(61), lambda: r_munch(62), lambda: r_gulp(63)],
        "hurt": [lambda: S("boo_2.wav"), lambda: r_hurt(71)],
        "hit": [lambda: layer((K(SWORD + "sword1.ogg"), 0.0, 0.6), (thud(170, 70, 0.18, 0.04, 81), 0.0, 0.8)),
                lambda: layer((K(SWORD + "sword4.ogg"), 0.0, 0.6), (thud(160, 65, 0.18, 0.04, 82), 0.0, 0.8)),
                lambda: layer((K(SWORD + "sword8.ogg"), 0.0, 0.6), (thud(180, 70, 0.18, 0.04, 83), 0.0, 0.8))],
        "kill": [lambda: S("punch_6.wav"), lambda: r_poof(91)],
        "bonk": [lambda: K(STONE + "rockHit1.ogg"), lambda: K(STONE + "rockHit2.ogg"), lambda: K(STONE + "stoneHit3.ogg")],
        "mail": [lambda: K(RPG + "bookFlip1.ogg"), lambda: K(RPG + "bookFlip2.ogg"), lambda: K(RPG + "bookFlip3.ogg")],
        "chime": [lambda: S("flute_2.wav"), r_chime_ding],
        "tame": [lambda: S("flute_3.wav"), r_heart_sparkle],
        "descend": [lambda: layer((K(RPG + "creak2.ogg"), 0.0, 0.8), (K(RETRO + "rumble1.ogg", lpf=900), 0.1, 0.6)),
                    lambda: layer((K(RPG + "creak1.ogg"), 0.0, 0.8), (K(RETRO + "rumble2.ogg", lpf=900), 0.1, 0.6))],
        "step_grass": [grass("footstep04.ogg", 101), grass("footstep05.ogg", 102), grass("footstep06.ogg", 103),
                       grass("footstep09.ogg", 104)],
        "step_path": [lambda: K(RPG + "footstep00.ogg"), lambda: K(RPG + "footstep01.ogg"),
                      lambda: K(RPG + "footstep02.ogg"), lambda: K(RPG + "footstep03.ogg")],
        "step_wood": [wood("footstep07.ogg", 111, 330), wood("footstep08.ogg", 112, 380),
                      lambda: knock(355, 0.035, 113)],
        "step_snow": [lambda: r_snow_step(121), lambda: r_snow_step(122), lambda: r_snow_step(123)],
        "step_water": [lambda: r_water_step(131), lambda: r_water_step(132), lambda: r_water_step(133)],
        "door_open": [lambda: K(RPG + "doorOpen_1.ogg"), lambda: K(RPG + "doorOpen_2.ogg")],
        "door_close": [lambda: K(RPG + "doorClose_1.ogg"), lambda: K(RPG + "doorClose_2.ogg"),
                       lambda: K(RPG + "doorClose_3.ogg")],
        "gate": [lambda: layer((K(RPG + "creak1.ogg"), 0.0, 0.9), (K(RPG + "metalLatch.ogg"), 0.3, 0.6)),
                 lambda: layer((K(RPG + "creak3.ogg"), 0.0, 0.9), (K(RPG + "metalLatch.ogg", p=0.9), 0.18, 0.6))],
        "water_pour": [lambda: K(BATH + "sinkWater2.ogg", max_s=1.0), lambda: K(BATH + "sinkWater3.ogg", max_s=1.0)],
        "swing": [lambda: K(WOOSH + "woosh1.ogg"), lambda: K(WOOSH + "woosh3.ogg"), lambda: K(WOOSH + "woosh6.ogg"),
                  lambda: K(WOOSH + "woosh8.ogg")],
        "ui_open": [lambda: K(RPG + "bookOpen.ogg"), lambda: r_ui_pluck(True)],
        "ui_close": [lambda: K(RPG + "bookClose.ogg"), lambda: r_ui_pluck(False)],
        "ui_select": [lambda: K(UI + "rollover1.ogg"), lambda: K(UI + "switch17.ogg")],
        "cluck": [lambda: r_cluck(141), lambda: r_cluck(142), lambda: r_cluck(143)],
        "moo": [lambda: r_moo(151), lambda: r_moo(152)],
        "oink": [lambda: r_oink(161), lambda: r_oink(162), lambda: r_oink(163)],
        "meow": [lambda: r_meow(171), lambda: r_meow(172)],
        "howl": [lambda: r_howl(181), lambda: r_howl(182)],
        "yip": [lambda: r_yip(191), lambda: r_yip(192), lambda: r_yip(193)],
        "cast_bloom": [lambda: r_bloom(200), lambda: r_bloom(201)],
        "cast_frost": [lambda: r_frost(210), lambda: r_frost(211)],
        "cast_ember": [lambda: r_ember(220), lambda: r_ember(221)],
        "cast_hollow": [lambda: r_hollow(230), lambda: r_hollow(231)],
    }


def finish(x, max_s=3.0):
    """Trim, fade, and level: peak at -1dBFS unless that would make it far
    louder than its neighbours (RMS capped), so the sfx table's volumes
    mean the same thing for a click and for a long whoosh."""
    x = np.asarray(x, dtype=np.float64)
    x = x - np.mean(x) if len(x) > 2000 else x
    x = trim(x, thresh=0.01, lead=0.002)
    x = fade(x[: int(max_s * SR)], 0.001, 0.025)
    peak = np.abs(x).max()
    rms = np.sqrt(np.mean(x * x))
    if peak <= 0:
        return x
    g = min(0.89 / peak, 0.22 / max(rms, 1e-6))
    return x * g


def write_pcm(path, x):
    pcm = np.clip(np.round(x * 32767.0), -32768, 32767).astype("<i2")
    path.write_bytes(pcm.tobytes())


def main():
    global KENNEY, SORRY
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--itch", default=str(ROOT / "itch"), help="folder holding Kenney/ and SproutLands/")
    ap.add_argument("--only", nargs="*", help="regenerate just these events")
    args = ap.parse_args()
    itch = pathlib.Path(args.itch)
    KENNEY = itch / "Kenney" / "Audio"
    SORRY = itch / "SproutLands" / "Sprout Sorry pack" / "Audio"
    for d in (KENNEY, SORRY):
        if not d.is_dir():
            sys.exit(f"missing {d} - extract the packs into itch/ first (see CREDITS.md)")

    SFX_DIR.mkdir(exist_ok=True)
    events = bank()
    wanted = set(args.only or events)
    if not args.only:
        for old in SFX_DIR.glob("*.pcm"):
            old.unlink()
    total = 0
    for name, variants in events.items():
        if name not in wanted:
            continue
        for i, make in enumerate(variants, 1):
            x = finish(make())
            out = SFX_DIR / f"{name}_{i}.pcm"
            write_pcm(out, x)
            total += len(x) * 2
            print(f"wrote sfx/{out.name:22s} {len(x) / SR:5.2f}s")
    print(f"{total / 1024:.0f} KiB of clips")


if __name__ == "__main__":
    main()
