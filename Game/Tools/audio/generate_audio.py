#!/usr/bin/env python3
"""Procedural audio generator for Shadow Gods: music, ambience, SFX and UI sounds (all synthesised).

Usage:
  python3 generate_audio.py [--out <dir>] [--only Name1,Name2] [--jobs N] [--seed S]
  python3 generate_audio.py --selftest

Only numpy and scipy are used; no samples, no downloads. Every sound is original material.
Output is deterministic for a given --seed: every sound variant draws from its own random stream
(seeded from the seed, the sound name and the variant index), and the shared reverb impulse
responses from the seed and the room name, so --only and --jobs never change a file.

Per-continent sounds: every kingdoms/<continent>.py next to this file is imported after the
built-in catalogue and adds its own sounds with register_sound(...), so a continent's team never
edits this file. The built-in sounds and their order stay as they are; the extra sounds follow them.

The output root defaults to $SHADOWGODS_ART_ROOT/Source/Audio, else J:/ShadowGodsArt/Source/Audio
on Windows and /mnt/j/ShadowGodsArt/Source/Audio elsewhere. Layout (category = folder):
  Music/      Music_* loops (stereo) and Stinger_* one-shots (stereo)
  Ambience/   Amb_* loops (stereo) and Loop_Fire (mono loop)
  SFX/        mono one-shots; variant sets are <Name>_01.wav .. <Name>_NN.wav
  UI/         mono one-shots
  manifest.json   list of {name, category, loop, variants, channels, seconds, description},
                  built from the files on disk (seconds = longest variant)
All files are 16-bit PCM, 48 kHz.

Loops are rendered on a circular timeline: events, reverb tails and filter states wrap from the
end back onto the start, continuous layers use oscillators whose phase completes an integer
number of cycles and noise synthesised on the loop's own FFT grid, so the wrap point is
seamless. Music loops are an exact number of bars long and start on the downbeat; the riser that
leads into the downbeat of the combat/boss loops is level-matched to it. Ambience loops have no
musical grid, so the finished circular loop is rotated to start at a steady, transient-free point.

Mastering (per file): DC-blocking high-pass, then normalisation: loops and stingers to an
integrated loudness and sustained one-shots (casts, voices, chimes) to a momentary-max loudness,
both with the BS.1770-4 meter of review_audio.py; impact-type one-shots (hits, blocks, footsteps,
UI click...) by true peak only, so their transients stay natural and their loudness lands where it
falls (the game sets per-sound volumes). A look-ahead true-peak limiter (ceiling -1.5 dBTP,
wrap-around for loops) catches the rest (at most 2 dB on impacts), and one-shots get a trim of
leading silence and of the decayed tail.
"""
import argparse
import importlib.util
import json
import math
import os
import re
import sys
import tempfile
import time
import zlib
from concurrent.futures import ProcessPoolExecutor, as_completed
from functools import lru_cache

import numpy as np
from scipy import signal
from scipy.interpolate import CubicSpline
from scipy.io import wavfile
from scipy.ndimage import convolve1d, maximum_filter1d, minimum_filter1d

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from review_audio import (default_root, integrated_loudness, momentary_max,  # noqa: E402
                          seam_metrics, true_peak)

# Run as a script, this module is __main__ (__mp_main__ in a spawned worker). Register it under its
# own name too, so `from generate_audio import ...` in a kingdoms/ module gets this module rather
# than a second copy with its own catalogue.
sys.modules.setdefault('generate_audio', sys.modules[__name__])

SR = 48000
TAU = 2.0 * math.pi
NYQ = SR / 2.0
GENERATOR = 'shadow-gods generate_audio.py v1 (procedural, numpy/scipy)'
CEILING_DB = -1.5


# ------------------------------------------------------------------------------------- helpers

def ns(sec):
    return max(1, int(round(sec * SR)))


def tvec(n):
    return np.arange(n) / SR


def mtof(m):
    return 440.0 * 2.0 ** ((np.asarray(m, float) - 69.0) / 12.0)


def dbg(d):
    return 10.0 ** (d / 20.0)


def rng_for(seed, *keys):
    return np.random.default_rng([int(seed)] + [zlib.crc32(str(k).encode('utf-8')) for k in keys])


def smoothstep(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3.0 - 2.0 * x)


def norm(x, peak=1.0):
    m = float(np.abs(x).max())
    return x * (peak / m) if m > 0 else x


def pan(x, p):
    """Equal-power pan of a mono signal; p in [-1 (left), 1 (right)]."""
    th = (np.clip(p, -1.0, 1.0) + 1.0) * math.pi / 4.0
    return np.stack([x * np.cos(th), x * np.sin(th)])


def to_stereo(x):
    return pan(x, 0.0) if np.ndim(x) == 1 else x


def fit(x, n):
    """Cut or zero-pad the last axis to n samples."""
    m = x.shape[-1]
    if m >= n:
        return x[..., :n]
    pad = [(0, 0)] * (x.ndim - 1) + [(0, n - m)]
    return np.pad(x, pad)


# ----------------------------------------------------------------------------------- envelopes

def env_pts(n, pts):
    """Piecewise-linear envelope through (seconds, value) points; held beyond the ends."""
    return np.interp(tvec(n), [p[0] for p in pts], [p[1] for p in pts])


def env_exp(n, t60, delay=0.0):
    """Exponential decay reaching -60 dB after t60 seconds (starting after `delay`)."""
    t = np.maximum(tvec(n) - delay, 0.0)
    return np.exp(-6.9078 * t / t60)


def env_ar(n, attack, t60, curve=1.0):
    """Smooth rise over `attack` seconds, then exponential decay (t60)."""
    t = tvec(n)
    rise = smoothstep(t / max(attack, 1e-4)) ** curve
    return rise * np.exp(-6.9078 * np.maximum(t - attack, 0.0) / t60)


def env_swell(n, attack, hold, release, shape=1.0):
    """Smooth attack, hold, exponential-ish smooth release (all seconds)."""
    t = tvec(n)
    a = smoothstep(t / max(attack, 1e-4)) ** shape
    r = 1.0 - smoothstep((t - attack - hold) / max(release, 1e-4))
    return a * r * r


def fade(x, fin=0.0, fout=0.0):
    x = np.array(x, float, copy=True)
    n = x.shape[-1]
    if fin > 0:
        k = min(n, ns(fin))
        x[..., :k] *= 0.5 - 0.5 * np.cos(np.linspace(0.0, math.pi, k))
    if fout > 0:
        k = min(n, ns(fout))
        x[..., n - k:] *= 0.5 + 0.5 * np.cos(np.linspace(0.0, math.pi, k))
    return x


def soft_attack(x, sec=0.001):
    """Raised-cosine fade-in (removes digital onset clicks without dulling the transient)."""
    return fade(x, fin=sec)


# --------------------------------------------------------------------------------------- noise

def spectral_noise(rng, n, shape):
    """Gaussian noise with amplitude spectrum shape(f) (callable), unit std. Periodic over n."""
    m = n // 2 + 1
    spec = rng.standard_normal(m) + 1j * rng.standard_normal(m)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    spec *= shape(f)
    spec[0] = 0.0
    x = np.fft.irfft(spec, n)
    s = float(x.std())
    return x / s if s > 0 else x


def band_shape(lo, hi, edge=0.35, tilt=0.0):
    """Amplitude shape: flat between lo and hi with raised-cosine skirts `edge` octaves wide,
    times a tilt in dB/octave (relative to 1 kHz)."""
    def shape(f):
        lf = np.log2(np.maximum(f, 1.0))
        a = smoothstep((lf - (math.log2(lo) - edge)) / edge) * (1.0 - smoothstep((lf - math.log2(hi)) / edge))
        if tilt:
            a = a * (np.maximum(f, 1.0) / 1000.0) ** (tilt / 6.0206)
        return a
    return shape


def noise_band(rng, n, lo, hi, edge=0.35, tilt=0.0):
    return spectral_noise(rng, n, band_shape(lo, hi, edge, tilt))


def white(rng, n):
    return rng.standard_normal(n)


def lfo(rng, n, rate, periodic=False):
    """Smooth random control signal (~unit std) with about `rate` wiggles per second."""
    k = max(3, int(round(n / SR * rate)))
    vals = rng.standard_normal(k + (0 if periodic else 2))
    if periodic:
        xs = np.arange(k + 1) * (n / k)
        cs = CubicSpline(xs, np.append(vals, vals[0]), bc_type='periodic')
    else:
        xs = np.linspace(-n / k, n + n / k, len(vals))
        cs = CubicSpline(xs, vals)
    y = cs(np.arange(n, dtype=float))
    s = float(y.std())
    return (y - y.mean()) / s if s > 0 else y


def stereo_noise(rng, n, lo, hi, corr=0.6, edge=0.35, tilt=0.0):
    """Band noise pair with L/R correlation `corr`."""
    c = math.sqrt(max(corr, 0.0))
    s = math.sqrt(max(1.0 - corr, 0.0))
    common = noise_band(rng, n, lo, hi, edge, tilt)
    return np.stack([c * common + s * noise_band(rng, n, lo, hi, edge, tilt),
                     c * common + s * noise_band(rng, n, lo, hi, edge, tilt)])


# ---------------------------------------------------------------------------------- oscillators

def phase(f, n, ph0=0.0, periodic=False, rate=SR):
    """Running phase in cycles for frequency f (Hz, scalar or per-sample array) at sample `rate`.

    periodic=True scales the increments so the phase completes an integer number of cycles over
    the n samples: the oscillator then wraps seamlessly (used for loops)."""
    inc = np.array(np.broadcast_to(np.asarray(f, float), (n,)), float) / rate
    if periodic:
        total = float(inc.sum())
        inc *= max(1.0, round(total)) / total
    ph = np.empty(n)
    ph[0] = 0.0
    np.cumsum(inc[:-1], out=ph[1:])
    return ph + ph0, inc


def sine(f, n, ph0=0.0, periodic=False):
    ph, _ = phase(f, n, ph0, periodic)
    return np.sin(TAU * ph)


def _polyblep(t, dt):
    out = np.zeros_like(t)
    m = t < dt
    x = t[m] / dt[m]
    out[m] = x + x - x * x - 1.0
    m = t > 1.0 - dt
    x = (t[m] - 1.0) / dt[m]
    out[m] = x * x + x + x + 1.0
    return out


@lru_cache(maxsize=None)
def _decim_fir():
    """Half-band-ish decimation filter for the 2x oscillators: flat to ~19 kHz, >100 dB down at 24 kHz+."""
    return signal.firwin(127, 21000.0, fs=2 * SR, window=('kaiser', 10.0))


def decimate2(x2, periodic=False):
    """2x-rate signal -> SR. periodic=True treats the input as one period of a loop."""
    h = _decim_fir()
    m = x2.shape[-1] // 2
    if periodic:
        p = 128
        xx = np.concatenate([x2[..., -p:], x2, x2[..., :p]], axis=-1)
        return signal.resample_poly(xx, 1, 2, window=h, axis=-1)[..., p // 2:p // 2 + m]
    return signal.resample_poly(x2, 1, 2, window=h, axis=-1)[..., :m]


def _f2x(f, n):
    f = np.asarray(f, float)
    return np.repeat(np.broadcast_to(f, (n,)), 2) if f.ndim else f


def saw2x(f, n, ph0=0.0, periodic=False):
    """PolyBLEP sawtooth rendered at 2x the sample rate (2n samples); see decimate2."""
    ph, dt = phase(_f2x(f, n), 2 * n, ph0, periodic, rate=2 * SR)
    t = ph % 1.0
    return 2.0 * t - 1.0 - _polyblep(t, dt)


def pulse2x(f, n, width=0.5, ph0=0.0, periodic=False):
    ph, dt = phase(_f2x(f, n), 2 * n, ph0, periodic, rate=2 * SR)
    t1 = ph % 1.0
    t2 = (ph + width) % 1.0
    return (2.0 * t1 - _polyblep(t1, dt)) - (2.0 * t2 - _polyblep(t2, dt))


def saw(f, n, ph0=0.0, periodic=False):
    """Band-limited sawtooth: PolyBLEP at 2x rate, decimated through a 21 kHz FIR (f scalar or
    per-sample). Residual aliasing is below -50 dB up to ~3 kHz fundamentals (--selftest)."""
    return decimate2(saw2x(f, n, ph0, periodic), periodic)


def pulse(f, n, width=0.5, ph0=0.0, periodic=False):
    """Band-limited pulse wave (difference of two PolyBLEP saws, 2x oversampled)."""
    return decimate2(pulse2x(f, n, width, ph0, periodic), periodic)


def additive(f, n, amps, ph0=0.0, periodic=False, phases=None, fmax=17000.0):
    """Sum of harmonics k*f with amplitudes amps[k-1]; partials fade out above fmax (band-limited)."""
    ph, inc = phase(f, n, ph0, periodic)
    top = float(inc.max()) * SR
    out = np.zeros(n)
    for k, a in enumerate(amps, start=1):
        if a == 0.0:
            continue
        fk = k * top
        if fk >= fmax + 3000.0:
            break
        g = a if fk < fmax else a * (fmax + 3000.0 - fk) / 3000.0
        p = 0.0 if phases is None else phases[k - 1]
        out += g * np.sin(TAU * (k * ph + p))
    return out


def unison(rng, f, n, voices=5, cents=10.0, spread=0.7, drift=0.0, periodic=False, osc=saw2x):
    """Detuned stack of 2x-rate oscillators spread across the stereo field -> (2, n)."""
    f = np.asarray(f, float)
    acc = np.zeros((2, 2 * n))
    for i in range(voices):
        pos = (2.0 * i / (voices - 1) - 1.0) if voices > 1 else 0.0
        c = cents * pos + rng.uniform(-0.2, 0.2) * cents
        fi = f * 2.0 ** (c / 1200.0)
        if drift:
            fi = fi * 2.0 ** (drift * lfo(rng, n, 0.25, periodic) / 1200.0)
        th = (np.clip(spread * pos, -1.0, 1.0) + 1.0) * math.pi / 4.0
        s2 = osc(fi, n, rng.random(), periodic)
        acc[0] += math.cos(th) * s2
        acc[1] += math.sin(th) * s2
    return decimate2(acc, periodic) / math.sqrt(voices)


# ------------------------------------------------------------------------------------- filters

def biquad(kind, f0, q=0.7071, gain_db=0.0):
    """RBJ cookbook biquad (b, a). kinds: lp hp bp (0 dB peak) peak lowshelf highshelf notch."""
    f0 = min(max(f0, 5.0), NYQ * 0.95)
    w0 = TAU * f0 / SR
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2.0 * q)
    a_ = 10.0 ** (gain_db / 40.0)
    if kind == 'lp':
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == 'hp':
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == 'bp':
        b = [alpha, 0.0, -alpha]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == 'notch':
        b = [1.0, -2 * cw, 1.0]
        a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == 'peak':
        b = [1 + alpha * a_, -2 * cw, 1 - alpha * a_]
        a = [1 + alpha / a_, -2 * cw, 1 - alpha / a_]
    elif kind in ('lowshelf', 'highshelf'):
        sq = 2.0 * math.sqrt(a_) * alpha
        if kind == 'lowshelf':
            b = [a_ * ((a_ + 1) - (a_ - 1) * cw + sq), 2 * a_ * ((a_ - 1) - (a_ + 1) * cw),
                 a_ * ((a_ + 1) - (a_ - 1) * cw - sq)]
            a = [(a_ + 1) + (a_ - 1) * cw + sq, -2 * ((a_ - 1) + (a_ + 1) * cw), (a_ + 1) + (a_ - 1) * cw - sq]
        else:
            b = [a_ * ((a_ + 1) + (a_ - 1) * cw + sq), -2 * a_ * ((a_ - 1) + (a_ + 1) * cw),
                 a_ * ((a_ + 1) + (a_ - 1) * cw - sq)]
            a = [(a_ + 1) - (a_ - 1) * cw + sq, 2 * ((a_ - 1) - (a_ + 1) * cw), (a_ + 1) - (a_ - 1) * cw - sq]
    else:
        raise ValueError(kind)
    b = np.array(b) / a[0]
    a = np.array(a) / a[0]
    return b, a


def _run(sos, x, circular):
    if not circular:
        return signal.sosfilt(sos, x, axis=-1)
    warm = min(x.shape[-1], ns(4.0))
    xx = np.concatenate([x[..., -warm:], x], axis=-1)
    return signal.sosfilt(sos, xx, axis=-1)[..., warm:]


def filt(x, kind, f0, q=0.7071, gain_db=0.0, circular=False):
    """One RBJ biquad; circular=True filters a loop as if it had always been playing."""
    b, a = biquad(kind, f0, q, gain_db)
    return _run(np.concatenate([b, a])[None, :], x, circular)


def butter(x, kind, f, order=2, circular=False):
    """Butterworth lp/hp (f scalar) or bp (f = (lo, hi))."""
    btype = {'lp': 'lowpass', 'hp': 'highpass', 'bp': 'bandpass'}[kind]
    if kind == 'bp':
        f = (max(f[0], 5.0), min(f[1], NYQ * 0.95))
    else:
        f = min(max(f, 5.0), NYQ * 0.95)
    sos = signal.butter(order, f, btype, fs=SR, output='sos')
    return _run(sos, x, circular)


def tvf(x, kind, fc, q=0.7071, block=64):
    """Time-varying biquad: fc and q per sample (or scalar); coefficients updated every block."""
    x = np.asarray(x, float)
    n = x.shape[-1]
    fc = np.broadcast_to(np.asarray(fc, float), (n,))
    q = np.broadcast_to(np.asarray(q, float), (n,))
    y = np.empty_like(x)
    zi = np.zeros(x.shape[:-1] + (2,))
    for s in range(0, n, block):
        e = min(n, s + block)
        m = (s + e) // 2
        b, a = biquad(kind, float(fc[m]), float(q[m]))
        y[..., s:e], zi = signal.lfilter(b, a, x[..., s:e], axis=-1, zi=zi)
    return y


def comb(x, delay, fb):
    """Feedback comb (resonant tube colouring): y[n] = x[n] + fb * y[n - D]."""
    d = max(1, ns(delay))
    a = np.zeros(d + 1)
    a[0] = 1.0
    a[d] = -fb
    return signal.lfilter([1.0 - abs(fb)], a, x, axis=-1)


def sat(x, drive=1.0):
    """tanh saturation normalised so small signals keep unity gain."""
    return np.tanh(drive * x) / drive


# Formant tables (centre Hz, gain dB, bandwidth Hz) for five vowels and four voice types.
FORMANTS = {
    'bass': {'a': ([600, 1040, 2250, 2450, 2750], [0, -7, -9, -9, -20], [60, 70, 110, 120, 130]),
             'e': ([400, 1620, 2400, 2800, 3100], [0, -12, -9, -12, -18], [40, 80, 100, 120, 120]),
             'i': ([250, 1750, 2600, 3050, 3340], [0, -30, -16, -22, -28], [60, 90, 100, 120, 120]),
             'o': ([400, 750, 2400, 2600, 2900], [0, -11, -21, -20, -40], [40, 80, 100, 120, 120]),
             'u': ([350, 600, 2400, 2675, 2950], [0, -20, -32, -28, -36], [40, 80, 100, 120, 120])},
    'tenor': {'a': ([650, 1080, 2650, 2900, 3250], [0, -6, -7, -8, -22], [80, 90, 120, 130, 140]),
              'e': ([400, 1700, 2600, 3200, 3580], [0, -14, -12, -14, -20], [70, 80, 100, 120, 120]),
              'i': ([290, 1870, 2800, 3250, 3540], [0, -15, -18, -20, -30], [40, 90, 100, 120, 120]),
              'o': ([400, 800, 2600, 2800, 3000], [0, -10, -12, -12, -26], [40, 80, 100, 120, 120]),
              'u': ([350, 600, 2700, 2900, 3300], [0, -20, -17, -14, -26], [40, 60, 100, 120, 120])},
    'alto': {'a': ([800, 1150, 2800, 3500, 4950], [0, -4, -20, -36, -60], [80, 90, 120, 130, 140]),
             'e': ([400, 1600, 2700, 3300, 4950], [0, -24, -30, -35, -60], [60, 80, 120, 150, 200]),
             'i': ([350, 1700, 2700, 3700, 4950], [0, -20, -30, -36, -60], [50, 100, 120, 150, 200]),
             'o': ([450, 800, 2830, 3500, 4950], [0, -9, -16, -28, -55], [70, 80, 100, 130, 135]),
             'u': ([325, 700, 2530, 3500, 4950], [0, -12, -30, -40, -64], [50, 60, 170, 180, 200])},
    'soprano': {'a': ([800, 1150, 2900, 3900, 4950], [0, -6, -32, -20, -50], [80, 90, 120, 130, 140]),
                'e': ([350, 2000, 2800, 3600, 4950], [0, -20, -15, -40, -56], [60, 100, 120, 150, 200]),
                'i': ([270, 2140, 2950, 3900, 4950], [0, -12, -26, -26, -44], [60, 90, 100, 120, 120]),
                'o': ([450, 800, 2830, 3800, 4950], [0, -11, -22, -22, -50], [70, 80, 100, 130, 135]),
                'u': ([325, 700, 2700, 3800, 4950], [0, -16, -35, -40, -60], [50, 60, 170, 180, 200])},
}


def voice_for(midi):
    return 'bass' if midi < 50 else 'tenor' if midi < 58 else 'alto' if midi < 66 else 'soprano'


def formant(x, vowel, voice='tenor', shift=1.0, bw=1.0, circular=False):
    """Parallel band-pass formant filter bank (static vowel)."""
    fr, g, b = FORMANTS[voice][vowel]
    y = 0.0
    for f, gd, bwf in zip(fr, g, b):
        f = f * shift
        if f > NYQ * 0.9:
            continue
        y = y + dbg(gd) * filt(x, 'bp', f, f / (bwf * bw), circular=circular)
    return y


def formant_path(x, path, voice='tenor', shift=1.0, bw=1.0):
    """Formant filter bank morphing between vowels: path = [(seconds, vowel), ...]."""
    n = x.shape[-1]
    t = tvec(n)
    ts = [p[0] for p in path]
    tabs = [FORMANTS[voice][p[1]] for p in path]
    y = 0.0
    for k in range(5):
        fk = np.interp(t, ts, [tb[0][k] for tb in tabs]) * np.broadcast_to(shift, (n,))
        gk = dbg(np.interp(t, ts, [tb[1][k] for tb in tabs]))
        bk = np.interp(t, ts, [tb[2][k] for tb in tabs]) * bw
        y = y + gk * tvf(x, 'bp', fk, fk / bk)
    return y


# ------------------------------------------------------------------------------ modal synthesis

def modal(n, modes, attack=0.0005):
    """Sum of exponentially decaying sinusoids. modes: (freq Hz, amplitude, t60 s[, phase]).

    Struck modes start in sine phase (zero displacement), so the onset has no step; the attack
    ramp only rounds the first half millisecond. Click transients are added explicitly."""
    t = tvec(n)
    out = np.zeros(n)
    for m in modes:
        f, a, t60 = m[0], m[1], m[2]
        if f < 20.0 or f > 20000.0 or a == 0.0:
            continue
        k = min(n, ns(t60 * 1.6))
        p = m[3] if len(m) > 3 else 0.0
        out[:k] += a * np.sin(TAU * f * t[:k] + p) * np.exp(-6.9078 * t[:k] / t60)
    if attack:
        out *= 1.0 - np.exp(-t / attack)
    return out


BELL_RATIOS = [0.5, 1.0, 1.183, 1.506, 2.0, 2.514, 2.662, 3.011, 4.166, 5.433, 6.796, 8.215]
BELL_AMPS = [0.55, 1.0, 0.75, 0.42, 0.70, 0.30, 0.28, 0.22, 0.16, 0.10, 0.07, 0.05]


def bell_modes(rng, f, t60=4.0, bright=0.8, doublet=0.5):
    """Church-bell-like partials (hum, prime, minor third tierce, quint, nominal...) with beating
    doublets; brightness scales the upper partials, which also decay faster."""
    modes = []
    for i, (r, a) in enumerate(zip(BELL_RATIOS, BELL_AMPS)):
        fr = f * r * (1.0 + rng.normal(0.0, 0.0015))
        a = a * bright ** max(0, i - 3)
        d = t60 * (1.5 if r < 1.0 else r ** -0.6)
        modes.append((fr, a, d))
        if doublet:
            modes.append((fr + rng.choice([-1, 1]) * rng.uniform(0.3, 1.6), a * doublet, d * 0.85))
    return modes


def bell(rng, f, dur, t60=4.0, bright=0.8, doublet=0.5, strike=0.25, attack=0.0005):
    """Bell strike; a longer attack is a softer mallet. The buffer always covers the slowest
    partial (the hum rings 1.5 x t60), so `dur` is a minimum length."""
    n = ns(max(dur, 2.5 * t60))
    y = modal(n, bell_modes(rng, f, t60, bright, doublet), attack=attack)
    k = ns(0.04)
    hit = butter(white(rng, k), 'bp', (min(2 * f, 8000), min(14 * f, 14000))) * env_exp(k, 0.012)
    y[:k] += strike * norm(hit) * float(np.abs(y).max())
    return soft_attack(y, 0.0005)


def metal_modes(rng, f, count=12, t60=0.6, spread=0.06, tilt=0.8):
    """Inharmonic plate/anvil partials around f with random jitter."""
    base = [1.0, 1.594, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501, 4.060, 4.602, 5.132, 5.979, 6.75, 7.6]
    modes = []
    for i, r in enumerate(base[:count]):
        fr = f * r * (1.0 + rng.normal(0.0, spread / 3))
        a = rng.uniform(0.5, 1.0) * (1.0 / (1.0 + i * tilt))
        d = t60 * rng.uniform(0.6, 1.2) * (fr / f) ** -0.45
        modes.append((fr, a, d))
    return modes


def bar_modes(rng, f, t60=0.8, count=6, bright=0.7):
    """Free-free bar (blade) partials: strongly inharmonic, high ones decay quickly."""
    ratios = [1.0, 2.756, 5.404, 8.933, 13.344, 18.64]
    modes = []
    for i, r in enumerate(ratios[:count]):
        fr = f * r * (1.0 + rng.normal(0, 0.004))
        modes.append((fr, bright ** i, t60 * r ** -0.5))
    return modes


def wood_modes(rng, f, t60=0.08, count=4):
    ratios = [1.0, 2.57, 4.21, 5.93, 8.1]
    return [(f * r * (1.0 + rng.normal(0, 0.02)), (0.7 ** i) * rng.uniform(0.6, 1.0), t60 / (1 + 0.6 * i))
            for i, r in enumerate(ratios[:count])]


def membrane(rng, n, f_end, f_start, drop=0.03, t60=0.7, noise=0.3, noise_lp=900.0, click=0.15,
             ratios=((1.0, 1.0, 1.0), (1.594, 0.45, 0.5), (2.136, 0.3, 0.35), (2.653, 0.18, 0.25))):
    """Pitched-down drum membrane: modes with a fast exponential pitch drop, a low skin-noise burst
    and a short stick click."""
    t = tvec(n)
    fc = f_end + (f_start - f_end) * np.exp(-t / drop)
    ph = np.cumsum(fc) / SR
    y = np.zeros(n)
    for r, a, dsc in ratios:
        y += a * np.sin(TAU * r * ph) * np.exp(-6.9078 * t / (t60 * dsc))
    y = y / max(1e-9, float(np.abs(y).max()))
    if noise:
        y += noise * norm(butter(white(rng, n), 'lp', noise_lp)) * np.exp(-t / 0.03)
    if click:
        y += click * norm(butter(white(rng, n), 'bp', (1800.0, 6000.0))) * np.exp(-t / 0.002)
    return soft_attack(y, 0.0008)


# --------------------------------------------------------------------------------------- space

IR_SPECS = {
    # t60 at ~500 Hz, low (80 Hz) and high (8 kHz) t60, length, predelay, early reflections
    'hall': dict(t60=3.2, lo=3.9, hi=1.1, length=5.0, pre=0.022, er=9, er_span=0.085, er_gain=0.45,
                 lp=7500.0, hp=60.0, corr=0.25),
    'cave': dict(t60=4.6, lo=5.0, hi=1.4, length=6.0, pre=0.035, er=16, er_span=0.16, er_gain=0.6,
                 lp=5200.0, hp=45.0, corr=0.3),
    'open': dict(t60=1.5, lo=1.2, hi=0.45, length=2.2, pre=0.012, er=3, er_span=0.06, er_gain=0.22,
                 lp=6500.0, hp=90.0, corr=0.15),
    'chamber': dict(t60=1.1, lo=1.2, hi=0.45, length=1.6, pre=0.008, er=8, er_span=0.04, er_gain=0.45,
                    lp=8000.0, hp=100.0, corr=0.3),
    'room': dict(t60=0.55, lo=0.5, hi=0.25, length=0.9, pre=0.004, er=7, er_span=0.025, er_gain=0.5,
                 lp=9000.0, hp=120.0, corr=0.3),
}


@lru_cache(maxsize=None)
def get_ir(kind, seed):
    """Synthetic stereo impulse response (2, n), unit energy per channel.

    Late part: noise whose STFT frames decay with a frequency-dependent T60 (lows ring longer,
    highs die first), a short density build-up and a pre-delay; early part: a handful of discrete
    reflections at different times per channel. L/R share only `corr` of their noise (width)."""
    sp = IR_SPECS[kind]
    rng = rng_for(seed, 'IR', kind)
    n = ns(sp['length'])
    t = tvec(n)
    common = rng.standard_normal(n)
    pts_f = np.log([80.0, 500.0, 2000.0, 8000.0, 20000.0])
    pts_t = [sp['lo'], sp['t60'], 0.5 * (sp['t60'] + sp['hi']), sp['hi'], sp['hi'] * 0.5]
    chans = []
    for ch in range(2):
        w = math.sqrt(sp['corr']) * common + math.sqrt(1 - sp['corr']) * rng.standard_normal(n)
        f, tt, z = signal.stft(w, SR, nperseg=1024, noverlap=768)
        t60f = np.interp(np.log(np.maximum(f, 20.0)), pts_f, pts_t)
        z *= np.exp(-6.9078 * tt[None, :] / t60f[:, None])
        _, late = signal.istft(z, SR, nperseg=1024, noverlap=768)
        late = fit(late, n) * (1.0 - np.exp(-t / 0.018))
        ir = np.zeros(n)
        pre = ns(sp['pre'])
        ir[pre:] = late[:n - pre]
        late_rms = math.sqrt(float(np.mean(ir[pre:pre + ns(0.05)] ** 2)) + 1e-12)
        times = np.sort(rng.uniform(0.002, sp['er_span'], sp['er']))
        for k, tr in enumerate(times):
            i = ns(tr)
            g = sp['er_gain'] * late_rms * 9.0 * (0.8 ** k) * rng.choice([-1.0, 1.0])
            ir[i:i + 3] += g * np.array([0.5, 1.0, 0.5])
        ir = butter(butter(ir, 'lp', sp['lp']), 'hp', sp['hp'])
        chans.append(ir / math.sqrt(float((ir ** 2).sum())))
    return np.stack(chans)


def reverb(x, kind, seed, circular=False):
    """Wet signal of the convolution reverb -> (2, n) (circular: same length, tail wrapped)."""
    ir = get_ir(kind, seed)
    src = (x, x) if np.ndim(x) == 1 else (x[0], x[1])
    n = len(src[0])
    out = []
    for ch in range(2):
        if circular:
            h = ir[ch]
            if len(h) > n:
                h = np.pad(h, (0, (-len(h)) % n)).reshape(-1, n).sum(axis=0)
            out.append(np.fft.irfft(np.fft.rfft(src[ch], n) * np.fft.rfft(h, n), n))
        else:
            out.append(signal.fftconvolve(src[ch], ir[ch]))
    return np.stack(out)


def reverb_mono(x, kind, seed):
    return signal.fftconvolve(x, get_ir(kind, seed)[0])


# ---------------------------------------------------------------------------------------- mixing

class Track:
    """Mix buffer (channels, n). circular=True wraps anything past the end onto the start (loops);
    otherwise the buffer grows so nothing added is ever cut off (one-shots)."""

    def __init__(self, seconds_or_n, ch=2, circular=False):
        self.n = seconds_or_n if isinstance(seconds_or_n, (int, np.integer)) else ns(seconds_or_n)
        self.ch = ch
        self.circular = circular
        self.buf = np.zeros((ch, self.n))

    def add(self, sig, at=0.0, gain=1.0, p=0.0):
        """Add sig (mono or stereo) starting at `at` seconds (or an int sample index)."""
        sig = np.asarray(sig, float)
        if sig.ndim == 1:
            sig = pan(sig, p) if self.ch == 2 else sig[None, :]
        elif self.ch == 1:
            sig = sig.mean(axis=0, keepdims=True)
        sig = sig * gain
        pos = at if isinstance(at, (int, np.integer)) else int(round(at * SR))
        m = sig.shape[1]
        if self.circular:
            pos %= self.n
            done = 0
            while done < m:
                take = min(m - done, self.n - pos)
                self.buf[:, pos:pos + take] += sig[:, done:done + take]
                done += take
                pos = 0
        else:
            if pos < 0:
                sig = sig[:, -pos:]
                pos = 0
            end = pos + sig.shape[1]
            if end > self.n:
                self.buf = np.pad(self.buf, ((0, 0), (0, end - self.n)))
                self.n = end
            self.buf[:, pos:end] += sig
        return self

    def out(self):
        return self.buf[0] if self.ch == 1 else self.buf


# ------------------------------------------------------------------------------------ instruments

def choir(rng, midis, dur, vowel='a', vowel2=None, attack=2.0, release=3.0, singers=3, vib=10.0,
          spread=0.75, breath=0.06, detune=9.0, shift=1.0, morph=None):
    """Formant-filtered ensemble of detuned PolyBLEP saw 'singers' -> stereo (2, dur + release).

    morph (optional, per-sample 0..1) crossfades from vowel to vowel2."""
    n = ns(dur + release)
    t = tvec(n)
    groups = {}
    for j, m in enumerate(midis):
        f = float(mtof(m))
        p = spread * ((2.0 * j / (len(midis) - 1) - 1.0) if len(midis) > 1 else 0.0)
        sig = np.zeros(2 * n)
        for _ in range(singers):
            rate = rng.uniform(4.4, 5.6)
            vib_env = smoothstep((t - rng.uniform(0.2, 0.8)) / 1.2)
            cents = (rng.uniform(-detune, detune) + 3.0 * lfo(rng, n, 0.35)
                     + vib * rng.uniform(0.6, 1.0) * vib_env * np.sin(TAU * rate * t + rng.uniform(0, TAU)))
            sig += saw2x(f * 2.0 ** (cents / 1200.0), n, rng.random())
        v = voice_for(m)
        groups[v] = groups.get(v, 0.0) + pan(sig, p + rng.uniform(-0.1, 0.1))
    out = np.zeros((2, n))
    for v, sig2 in groups.items():
        sig = decimate2(sig2)
        if breath:
            sig = sig + breath * pan(noise_band(rng, n, 300, 6000), 0.0) * 3.0
        y = formant(sig, vowel, v, shift)
        if vowel2 is not None:
            y2 = formant(sig, vowel2, v, shift)
            mm = morph if morph is not None else 0.5
            y = y * (1.0 - mm) + y2 * mm
        out += y
    env = smoothstep(t / attack) * np.where(t > dur, np.exp(-6.9078 * (t - dur) / release), 1.0)
    out = butter(out, 'hp', 70.0) * env
    return out / math.sqrt(len(midis) * singers)


def strings_harmonic(rng, midi, dur, attack=3.0, release=4.0):
    """Cold flautando / harmonic string note: near-pure additive tone with slow vibrato and bow air."""
    n = ns(dur + release)
    t = tvec(n)
    f = float(mtof(midi))
    cents = 5.0 * np.sin(TAU * rng.uniform(4.0, 5.0) * t) * smoothstep(t / 2.0) + 2.0 * lfo(rng, n, 0.4)
    fr = f * 2.0 ** (cents / 1200.0)
    tone = additive(fr, n, [1.0, 0.10, 0.06, 0.025, 0.012], rng.random())
    air = filt(white(rng, n), 'bp', f, 6.0) * 0.25 + noise_band(rng, n, f * 1.5, min(f * 4, 12000)) * 0.03
    env = env_swell(n, attack, max(0.0, dur - attack), release, 1.5)
    bow = 1.0 + 0.15 * lfo(rng, n, 1.5)
    return (tone + air) * env * bow


def brass(rng, midis, dur, attack=0.35, release=0.8, bright=1.0, voices=4):
    """Brass-like swell: detuned saw stacks through a lowpass that opens with the amplitude."""
    n = ns(dur + release)
    t = tvec(n)
    stack = np.zeros((2, n))
    for m in midis:
        stack += unison(rng, float(mtof(m)) * 2.0 ** (rng.normal(0, 3) / 1200), n, voices, 7.0, 0.5)
    env = smoothstep(t / attack) ** 1.6 * np.where(t > dur, np.exp(-6.9078 * (t - dur) / release), 1.0)
    env = env * (1.0 + 0.25 * np.exp(-((t - attack * 0.9) / (attack * 0.6)) ** 2))   # sforzando bloom
    fc = 180.0 + 2600.0 * bright * env ** 1.5
    y = tvf(stack, 'lp', fc, 0.9)
    y = sat(y * env * 1.6, 1.3)
    return butter(y, 'hp', 50.0) / math.sqrt(len(midis))


def spiccato(rng, midi, dur=0.24, bright=1.0):
    """Short bowed low-string note: saw stack, plucky envelope, darkening filter, bow scratch."""
    n = ns(dur + 0.25)
    t = tvec(n)
    f = float(mtof(midi))
    st = unison(rng, f, n, 3, 6.0, 0.3)
    env = smoothstep(t / 0.006) * np.exp(-6.9078 * t / dur)
    bright_part = butter(st, 'lp', 2200.0 * bright)
    dark_part = butter(st, 'lp', 500.0)
    k = np.exp(-t / 0.05)
    y = (dark_part + (bright_part - dark_part) * k) * env
    scratch = norm(butter(white(rng, n), 'bp', (1500.0, 5000.0))) * np.exp(-t / 0.008) * 0.08
    return butter(y + pan(scratch, rng.uniform(-0.3, 0.3)), 'hp', 35.0)


def taiko(rng, size=1.0, vel=1.0):
    """Large pitched-down drum hit (mono): low body, skin noise and stick attack."""
    n = ns(1.6 * size)
    f_end = rng.uniform(52.0, 60.0) / size
    y = membrane(rng, n, f_end, f_end * rng.uniform(1.6, 1.9), drop=0.035, t60=0.8 * size,
                 noise=0.55, noise_lp=1600.0, click=0.22 + 0.12 * vel)
    y = filt(y, 'peak', 700.0 / size, 1.0, 4.0)
    return sat(y * (0.6 + 0.6 * vel), 1.5)


def shime(rng, vel=1.0):
    """Small high drum (mid accents)."""
    n = ns(0.5)
    f_end = rng.uniform(170.0, 195.0)
    return membrane(rng, n, f_end, f_end * 1.35, drop=0.015, t60=0.25, noise=0.4, noise_lp=2500.0,
                    click=0.25) * vel


def frame_drum(rng, vel=1.0):
    """Frame drum / snare-like accent: skin tone + rattly bright noise."""
    n = ns(0.6)
    t = tvec(n)
    skin = membrane(rng, n, rng.uniform(150, 175), 240.0, drop=0.01, t60=0.22, noise=0.0, click=0.0)
    rattle = norm(butter(white(rng, n), 'bp', (1400.0, 7000.0))) * np.exp(-t / 0.07)
    rattle *= 1.0 + 0.5 * np.sin(TAU * rng.uniform(60, 90) * t)
    return soft_attack((skin * 0.8 + rattle * 0.7) * vel, 0.0005)


def boom(rng, f_end=34.0, f_start=70.0, t60=2.2):
    """Huge low impact: sub sweep, low noise thump and a dull click."""
    n = ns(t60 * 1.3)
    t = tvec(n)
    fc = f_end + (f_start - f_end) * np.exp(-t / 0.12)
    sub = np.sin(TAU * np.cumsum(fc) / SR) * np.exp(-6.9078 * t / t60)
    thump = norm(butter(white(rng, n), 'lp', 180.0)) * np.exp(-t / 0.09)
    crack = norm(butter(white(rng, n), 'bp', (300.0, 2500.0))) * np.exp(-t / 0.012)
    return soft_attack(sat(sub * 1.4 + thump * 0.6 + crack * 0.18, 1.2), 0.001)


def riser(rng, dur, lo=300.0, hi=5000.0):
    """Noise swell with a rising band-pass, peaking at the very end (into a downbeat)."""
    n = ns(dur)
    t = tvec(n) / dur
    fc = lo * (hi / lo) ** (t ** 1.5)
    y = tvf(np.stack([white(rng, n), white(rng, n)]), 'bp', fc, 1.4)
    return fade(y * (0.02 + t ** 2.5), fout=0.006)


def organ(n, midis, periodic=True, amps=(1.0, 0.55, 0.35, 0.3, 0.0, 0.18, 0.0, 0.12)):
    y = np.zeros(n)
    for m in midis:
        y += additive(float(mtof(m)), n, list(amps), 0.13 * m, periodic=periodic)
    return y / len(midis)


def anvil(rng, f0=None, t60=1.1):
    f0 = f0 or rng.uniform(700.0, 1100.0)
    n = ns(t60 * 1.4)
    y = modal(n, metal_modes(rng, f0, 12, t60, 0.08, 0.5))
    t = tvec(n)
    hit = norm(butter(white(rng, n), 'hp', 3000.0)) * np.exp(-t / 0.002) * 0.4 * float(np.abs(y).max())
    return soft_attack(y + hit, 0.0003)


def drip(rng):
    """Water drip: a tiny damped resonance whose pitch rises quickly (bubble), plus a click."""
    n = ns(0.12)
    t = tvec(n)
    f0 = rng.uniform(750.0, 1500.0)
    fc = f0 * (1.0 + rng.uniform(0.6, 1.2) * (1.0 - np.exp(-t / rng.uniform(0.008, 0.02))))
    y = np.sin(TAU * np.cumsum(fc) / SR) * np.exp(-t / rng.uniform(0.015, 0.035))
    y += 0.15 * norm(butter(white(rng, n), 'hp', 3000.0)) * np.exp(-t / 0.0008)
    return soft_attack(y, 0.0004)


def creak(rng, dur):
    """Wood creak: stick-slip pulse train with wandering rate through wooden body resonances."""
    n = ns(dur)
    t = tvec(n)
    rate = rng.uniform(25.0, 45.0) * (1.0 + 0.5 * lfo(rng, n, 3.0) * 0.5) * (1.0 + 0.6 * t / dur)
    ph = np.cumsum(np.maximum(rate, 5.0)) / SR
    idx = np.nonzero(np.diff(np.floor(ph)) > 0)[0]
    pulses = np.zeros(n)
    pulses[idx] = rng.uniform(0.4, 1.0, len(idx))
    burst = np.exp(-np.arange(ns(0.0015)) / ns(0.0004))
    exc = np.convolve(pulses, burst)[:n] * white(rng, n) * 0.5 + np.convolve(pulses, burst)[:n]
    body = sum(g * filt(exc, 'bp', f, q) for f, q, g in
               ((rng.uniform(280, 360), 9.0, 1.0), (rng.uniform(650, 800), 10.0, 0.8),
                (rng.uniform(1200, 1500), 8.0, 0.5), (rng.uniform(2200, 2700), 6.0, 0.3)))
    return body * env_swell(n, dur * 0.3, dur * 0.3, dur * 0.4)


def crackle(rng, big=False):
    """Fire crackle: a sharp tick, or (big) a pop with a short resonant body."""
    if not big:
        n = ns(0.012)
        t = tvec(n)
        y = butter(white(rng, n), 'bp', (rng.uniform(1500, 3000), rng.uniform(5000, 9000))) * np.exp(-t / rng.uniform(0.0006, 0.002))
        return y
    n = ns(0.06)
    t = tvec(n)
    y = modal(n, [(rng.uniform(900, 2500), 1.0, rng.uniform(0.01, 0.03)),
                  (rng.uniform(2500, 5000), 0.5, rng.uniform(0.006, 0.015))])
    y += 0.6 * norm(butter(white(rng, n), 'hp', 1200.0)) * np.exp(-t / 0.002)
    y += 0.4 * norm(butter(white(rng, n), 'lp', 400.0)) * np.exp(-t / 0.01)
    return y


def grains(rng, n, rate, lo, hi, dur_ms=(0.6, 3.0), amp_decay=None, start=0.0, length=None):
    """Granular texture: short band-passed noise ticks at a Poisson rate (gravel, rustle, rattle)."""
    out = np.zeros(n)
    length = length if length is not None else n / SR - start
    count = rng.poisson(rate * length)
    times = start + np.sort(rng.uniform(0, length, count))
    for tm in times:
        k = ns(rng.uniform(*dur_ms) / 1000.0)
        g = rng.uniform(0.3, 1.0)
        if amp_decay:
            g *= math.exp(-(tm - start) / amp_decay)
        u = (tm - start) / max(length, 1e-6)
        g *= 0.5 + 0.5 * math.cos(math.pi * min(1.0, max(0.0, (u - 0.6) / 0.4)))   # fade out, no hard stop
        i = ns(tm)
        if i + k >= n:
            continue
        out[i:i + k] += g * np.hanning(k) * white(rng, k)
    return butter(out, 'bp', (lo, hi))


def breath_noise(rng, n, vowel_path, voice='soprano', lo=400.0):
    """Whisper-like formant noise morphing through vowels."""
    src = noise_band(rng, n, lo, 9000.0, tilt=-1.0)
    return formant_path(src, vowel_path, voice, bw=2.5)


def tremolo_strings(rng, midis, dur, attack=0.6, release=1.0, rate=13.0):
    """High string section tremolo: saw stacks with jittered fast bowing tremolo, violin-body EQ."""
    n = ns(dur + release)
    t = tvec(n)
    out = np.zeros((2, n))
    for j, m in enumerate(midis):
        st = unison(rng, float(mtof(m)), n, 3, 8.0, 0.6)
        ph = np.cumsum(rate * (1.0 + 0.15 * lfo(rng, n, 2.0))) / SR + rng.random()
        trem = 0.55 + 0.45 * np.abs(np.sin(math.pi * ph)) ** 0.7
        out += pan(np.ones(n), 0.5 * (2 * j / max(1, len(midis) - 1) - 1))[:, :] * st * trem
    out = filt(filt(out, 'peak', 2800.0, 1.2, 5.0), 'peak', 450.0, 1.0, 3.0)
    out = butter(butter(out, 'lp', 6500.0), 'hp', 250.0)
    env = env_swell(n, attack, dur - attack, release, 1.5)
    return out * env / math.sqrt(len(midis))


def match_seam(main, extra, lo=0.1, hi=1.5):
    """Gain for a stem that leads into the loop point (e.g. a riser) so that the RMS of the last
    100 ms of main + g * extra matches the first 100 ms: no level jump across the wrap."""
    w = ns(0.1)
    best, best_err = lo, 1e9
    for g in np.linspace(lo, hi, 141):
        head = float(np.mean((main[:, :w] + g * extra[:, :w]) ** 2))
        tail = float(np.mean((main[:, -w:] + g * extra[:, -w:]) ** 2))
        err = abs(10.0 * math.log10(tail / head))
        if err < best_err:
            best, best_err = g, err
    return best


def best_rotation(x, hop=0.01):
    """Start offset for a circular loop with no musical grid: where the 100 ms before and after the
    wrap point have the same level and no transient sits near it. Returns the rotated loop."""
    x2 = np.atleast_2d(x)
    p = (x2 ** 2).sum(axis=0)
    n = len(p)
    w = ns(0.1)
    ce = np.concatenate(([0.0], np.cumsum(np.concatenate([p[-w:], p, p[:w]]))))
    off = np.arange(0, n, ns(hop))
    tail_e = ce[off + w] - ce[off]
    head_e = ce[off + 2 * w] - ce[off + w]
    diff = np.abs(10.0 * np.log10((head_e + 1e-20) / (tail_e + 1e-20)))
    peak = maximum_filter1d(np.abs(x2).max(axis=0), 2 * w + 1, mode='wrap')[off]
    crest = 20.0 * np.log10(peak / np.sqrt((head_e + tail_e) / (2 * w) + 1e-20))
    score = diff + 0.5 * np.maximum(crest - 12.0, 0.0)
    o = int(off[int(np.argmin(score))])
    return np.roll(x, -o, axis=-1)


def mixbus(x, low_db=-3.0, high_db=4.0, circular=False, low_f=140.0, high_f=2800.0):
    """Gentle tilt EQ on a mix: low shelf cut and high shelf lift."""
    y = filt(x, 'lowshelf', low_f, 0.7, low_db, circular=circular)
    return filt(y, 'highshelf', high_f, 0.7, high_db, circular=circular)


# ---------------------------------------------------------------------------------------- music

CHORDS = {
    'Dm': [50, 57, 62, 65], 'Eb': [51, 58, 63, 67], 'Gm': [50, 55, 58, 62], 'Bb': [50, 53, 58, 62],
    'Cm': [48, 55, 60, 63], 'DmCl': [50, 51, 57, 58], 'BbCl': [46, 47, 53, 54], 'GmCl': [43, 44, 50, 51],
}
ROOTS = {'Dm': 38, 'Eb': 39, 'Gm': 43, 'Bb': 34, 'Cm': 36, 'DmCl': 38, 'BbCl': 34, 'GmCl': 43}


def music_explore(c):
    """60 BPM, 32 bars (128 s): sub drone, choir chords every 4 bars, bell toll every 16 s,
    cold high string harmonics and a faint wind bed."""
    rng, seed = c.rng, c.seed
    bar = 4.0
    L = ns(32 * bar)
    dry = Track(L, circular=True)
    send = Track(L, circular=True)
    # drone on D: D2 with a slowly beating partner over a little D1, saturated so it reaches small
    # speakers (frequencies complete whole cycles over the loop)
    swell = 0.75 + 0.25 * lfo(rng, L, 1.0 / 16.0, periodic=True)
    drone = (0.25 * sine(36.71, L, 0.0, True) + 0.2 * sine(36.71 + 0.125, L, 0.3, True)
             + 0.6 * sine(73.42, L, 0.1, True) + 0.45 * sine(73.42 + 0.0625, L, 0.6, True)
             + 0.12 * sine(110.0, L, 0.2, True))
    drone = sat(drone * 1.1, 1.8) * swell
    dry.add(to_stereo(drone) * 0.30)
    low_str = unison(rng, 73.42, L, 4, 5.0, 0.4, drift=2.0, periodic=True)
    low_str = butter(low_str, 'lp', 420.0, circular=True) * (0.6 + 0.4 * swell)
    dry.add(low_str, gain=0.16)
    send.add(low_str, gain=0.08)
    # choir: 8 chords of 4 bars, Phrygian cadence Eb -> Dm across the loop point
    prog = ['Dm', 'Eb', 'Gm', 'Dm', 'Bb', 'Gm', 'Cm', 'Eb']
    for k, name in enumerate(prog):
        notes = CHORDS[name] + [ROOTS[name]]
        dur = 4 * bar
        n_ch = ns(dur + 6.0)
        tt = tvec(n_ch)
        morph = 0.5 - 0.5 * np.cos(TAU * tt / (dur + 6.0))
        ch = choir(rng, notes, dur, 'u', 'a', attack=5.0, release=6.0, singers=2, vib=9.0, detune=11.0,
                   morph=morph * rng.uniform(0.6, 0.95), breath=0.08)
        ch = butter(ch, 'lp', 5500.0)
        dry.add(ch, k * dur, 1.3)
        send.add(ch, k * dur, 1.0)
    # distant bell toll every 16 s (offset so it never sits on the loop point)
    for k in range(8):
        b = bell(rng, 146.83 * (1.0 + rng.normal(0, 0.001)), 9.0, t60=7.0, bright=0.75, strike=0.25)
        b = butter(b, 'lp', 3500.0) * rng.uniform(0.8, 1.0)
        p = rng.uniform(-0.35, 0.35)
        dry.add(b, 6.0 + 16.0 * k, 0.16, p)
        send.add(b, 6.0 + 16.0 * k, 0.40, p)
    # occasional high cold string harmonics (chord tones two octaves up)
    for tm in (10.0, 31.0, 50.0, 71.0, 93.0, 113.0):
        name = prog[int(tm // 16) % 8]
        m = int(rng.choice(CHORDS[name][1:])) + 24
        while m > 90:
            m -= 12
        h = strings_harmonic(rng, m, rng.uniform(6.0, 9.0), attack=3.5, release=4.0)
        p = rng.uniform(-0.6, 0.6)
        dry.add(h, tm, 0.09, p)
        send.add(h, tm, 0.12, p)
    # faint wind bed
    wind = stereo_noise(rng, L, 250.0, 3000.0, corr=0.5, tilt=-2.0)
    gust = 0.5 + 0.5 * np.tanh(lfo(rng, L, 0.06, periodic=True))
    dry.add(wind * (0.012 + 0.025 * gust))
    out = dry.buf + 0.55 * reverb(send.buf, 'hall', seed, circular=True)
    return mixbus(out, -3.0, 3.0, circular=True)


def _drum_kit(rng, count=4):
    """Round-robin drum samples (generated once per track)."""
    return {
        'taiko': [taiko(rng, 1.0, 1.0) for _ in range(count)],
        'taiko_hi': [taiko(rng, 0.7, 0.9) for _ in range(count)],
        'shime': [shime(rng) for _ in range(count)],
        'frame': [frame_drum(rng) for _ in range(count)],
    }


def _hit(track, send, rng, kit, kind, at, vel, p=0.0, wet=0.25):
    s = kit[kind][int(rng.integers(len(kit[kind])))]
    at = at + rng.normal(0, 0.003)
    track.add(s, at, vel, p)
    send.add(s, at, vel * wet, p)


def music_combat(c):
    """96 BPM, 32 bars of 4/4 (exactly 80 s)."""
    rng, seed = c.rng, c.seed
    beat = 60.0 / 96.0
    bar = 4 * beat
    s16 = beat / 4
    L = ns(32 * bar)
    dry = Track(L, circular=True)
    send = Track(L, circular=True)
    kit = _drum_kit(rng)
    prog = ['Dm', 'Dm', 'Eb', 'Dm', 'Dm', 'Bb', 'Eb', 'Cm', 'Gm', 'Eb', 'Bb', 'Cm', 'Dm', 'Eb', 'Dm', 'Eb']
    taiko_a = [(0, 1.0), (6, 0.65), (8, 0.9), (11, 0.6), (14, 0.75)]
    taiko_b = [(0, 1.0), (3, 0.6), (6, 0.7), (8, 0.95), (10, 0.6), (11, 0.65), (14, 0.8)]
    shime_p = [(2, 0.35), (4, 0.5), (7, 0.3), (10, 0.35), (12, 0.5), (15, 0.3)]
    riff = [0, 0, 12, 0, 1, 0, -2, 0]
    dg = 0.55                                                  # drum bus gain
    for b in range(32):
        phrase = b // 8
        t0 = b * bar
        energy = [0.75, 0.9, 1.0, 1.0][phrase]
        chord = prog[b // 2]
        pat = taiko_a if (b % 2 == 0 or phrase == 0) else taiko_b
        last = b == 31
        for step, v in pat:
            if last and step >= 8:
                continue
            _hit(dry, send, rng, kit, 'taiko', t0 + step * s16, dg * v * energy, rng.uniform(-0.15, 0.15))
        if phrase > 0:
            for step, v in shime_p:
                if last and step >= 8:
                    continue
                _hit(dry, send, rng, kit, 'shime', t0 + step * s16, dg * v * energy * 0.7, 0.35, 0.2)
            for step in (4, 12):
                if not (last and step == 12):
                    _hit(dry, send, rng, kit, 'frame', t0 + step * s16, dg * 0.8 * energy, -0.25, 0.3)
        if b % 8 == 0:
            bm = boom(rng)
            dry.add(bm, t0, 0.45)
            send.add(bm, t0, 0.3)
        root = ROOTS[chord]
        for e in range(8):
            if last and e >= 4:
                continue
            note = spiccato(rng, root + riff[e], 0.22, 1.2 + 0.3 * energy)
            acc = 1.0 if e in (0, 3, 6) else 0.7
            dry.add(note, t0 + e * 2 * s16, 0.42 * acc * energy)
            send.add(note, t0 + e * 2 * s16, 0.10 * acc)
        if phrase > 0 and (b % 2 == 0 or phrase == 3):
            notes = [n - 12 for n in CHORDS[chord][:3]]
            st = brass(rng, notes, bar * 0.9, attack=0.45, release=0.7, bright=1.1 + 0.3 * energy)
            dry.add(st, t0, 0.24 * energy)
            send.add(st, t0, 0.16)
    for k, chord in enumerate(prog):
        ch = choir(rng, CHORDS[chord], 2 * bar, 'a' if k % 4 < 2 else 'o', attack=0.9, release=1.6,
                   singers=3, vib=8.0, breath=0.08)
        ch = butter(ch, 'lp', 6000.0)
        dry.add(ch, k * 2 * bar, 0.75)
        send.add(ch, k * 2 * bar, 0.6)
        if k >= 4 and k % 2 == 0:                               # high string tremolo, phrases 2-4
            hs = tremolo_strings(rng, [CHORDS[chord][2] + 12, CHORDS[chord][3] + 12], 4 * bar - 0.3,
                                 attack=1.5, release=0.8)
            dry.add(hs, k * 2 * bar, 0.16)
            send.add(hs, k * 2 * bar, 0.14)
    t0 = 31 * bar                                               # fill into the loop point
    for i in range(8):
        v = 0.6 + 0.4 * i / 7
        _hit(dry, send, rng, kit, 'taiko_hi' if i % 2 else 'taiko', t0 + (8 + i) * s16, dg * v, 0.3 * (-1) ** i)
    for i in range(16):
        _hit(dry, send, rng, kit, 'frame', t0 + 2 * beat + i * s16 / 2, dg * (0.3 + 0.7 * (i / 15) ** 1.5), 0.2)
    out = mixbus(dry.buf + 0.4 * reverb(send.buf, 'hall', seed, circular=True), -2.0, 3.0, circular=True)
    rise = Track(L, circular=True).add(riser(rng, 2 * beat), L - ns(2 * beat)).buf
    rise = mixbus(rise + 0.4 * 0.5 * reverb(rise, 'hall', seed, circular=True), -2.0, 3.0, circular=True)
    return out + match_seam(out, rise) * rise


def music_boss(c):
    """112 BPM, 32 bars (~68.57 s): faster drums, organ/brass drone, chanting cluster choir, anvils."""
    rng, seed = c.rng, c.seed
    beat = 60.0 / 112.0
    bar = 4 * beat
    s16 = beat / 4
    L = ns(32 * bar)
    dry = Track(L, circular=True)
    send = Track(L, circular=True)
    kit = _drum_kit(rng)
    prog = ['DmCl', 'DmCl', 'BbCl', 'DmCl', 'GmCl', 'BbCl', 'DmCl', 'Eb',
            'DmCl', 'DmCl', 'BbCl', 'GmCl', 'DmCl', 'Eb', 'DmCl', 'Eb']
    t = tvec(L)
    org = organ(L, [26, 38, 45, 50])
    org_sw = 0.8 + 0.2 * lfo(rng, L, 1.0 / 8.0, periodic=True)
    org = org * org_sw * (1.0 + 0.04 * np.sin(TAU * round(5.5 * L / SR) / (L / SR) * t))
    org = butter(org, 'lp', 2500.0, circular=True)
    dry.add(to_stereo(org), 0, 0.20)
    send.add(to_stereo(org), 0, 0.10)
    bed = unison(rng, 73.42, L, 5, 9.0, 0.6, drift=3.0, periodic=True)
    bed = sat(butter(bed, 'lp', 900.0, circular=True) * 2.0, 1.5)
    dry.add(bed, 0, 0.09)
    taiko_p = [(0, 1.0), (2, 0.5), (3, 0.7), (6, 0.8), (8, 0.95), (10, 0.55), (11, 0.7), (12, 0.6), (14, 0.85), (15, 0.5)]
    riff = [0, 1, 0, 12, 0, 1, 0, -2, 0, 1, 0, 12, 0, 3, 1, 0]
    dg = 0.5
    for b in range(32):
        t0 = b * bar
        phrase = b // 8
        energy = [0.85, 0.95, 1.0, 1.0][phrase]
        chord = prog[b // 2]
        last = b == 31
        for step, v in taiko_p:
            if last and step >= 8:
                continue
            kind = 'taiko' if v >= 0.7 else 'taiko_hi'
            _hit(dry, send, rng, kit, kind, t0 + step * s16, dg * v * energy, rng.uniform(-0.2, 0.2))
        for step in range(16):
            if step % 2 == 1 and not (last and step >= 8):
                _hit(dry, send, rng, kit, 'shime', t0 + step * s16, dg * 0.4 * energy, 0.4, 0.15)
        for step in (4, 12):
            if not (last and step == 12):
                _hit(dry, send, rng, kit, 'frame', t0 + step * s16, dg * 0.85 * energy, -0.3, 0.3)
        if b % 8 == 0:
            bm = boom(rng, 36.0, 75.0, 2.0)
            dry.add(bm, t0, 0.45)
            send.add(bm, t0, 0.3)
        if b % 2 == 1 and not last:
            for step, f0 in ((6, 880.0), (14, 784.0 if b % 4 == 1 else 932.0)):
                a = anvil(rng, f0 * rng.uniform(0.99, 1.01), 0.9)
                p = rng.uniform(-0.5, 0.5)
                dry.add(a, t0 + step * s16, 0.13, p)
                send.add(a, t0 + step * s16, 0.12, p)
        root = ROOTS[chord]
        for e in range(16):
            if last and e >= 8:
                continue
            note = spiccato(rng, root + riff[e], 0.16, 1.4)
            acc = 1.0 if e % 4 == 0 else 0.65
            dry.add(note, t0 + e * s16, 0.32 * acc * energy)
            send.add(note, t0 + e * s16, 0.06)
        if b % 4 == 2 and phrase > 0:
            st = brass(rng, [n - 12 for n in CHORDS[chord][:3]], 2 * bar * 0.9, attack=0.8, release=0.8, bright=1.3)
            dry.add(st, t0, 0.22)
            send.add(st, t0, 0.15)
    for k, chord in enumerate(prog):
        dur = 2 * bar
        ch_a = choir(rng, CHORDS[chord], dur, 'a', 'o', attack=0.05, release=0.6, singers=3, vib=6.0,
                     breath=0.06)
        n = ch_a.shape[1]
        tt = tvec(n)
        eighth = beat / 2
        pos = tt / eighth
        frac = pos % 1.0
        idx = np.floor(pos).astype(int)
        accents = np.where(idx % 4 == 0, 1.0, np.where(idx % 2 == 0, 0.75, 0.55))
        gate = (smoothstep(frac / 0.12) * (1.0 - smoothstep((frac - 0.55) / 0.4)) * 0.85 + 0.15) * accents
        gate = np.where(tt < dur, gate, gate[min(n - 1, ns(dur) - 1)] * np.exp(-(tt - dur) / 0.3))
        y = butter(ch_a * gate, 'lp', 6000.0)
        dry.add(y, k * dur, 0.85)
        send.add(y, k * dur, 0.6)
        if k % 2 == 1:
            hs = tremolo_strings(rng, [CHORDS[chord][1] + 12, CHORDS[chord][2] + 12], 2 * dur - 0.2,
                                 attack=0.8, release=0.6, rate=15.0)
            dry.add(hs, (k - 1) * dur, 0.16)
            send.add(hs, (k - 1) * dur, 0.12)
    t0 = 31 * bar
    for i in range(8):
        _hit(dry, send, rng, kit, 'taiko' if i % 2 == 0 else 'taiko_hi', t0 + (8 + i) * s16,
             dg * (0.65 + 0.35 * i / 7), 0.3 * (-1) ** i)
    for i in range(16):
        _hit(dry, send, rng, kit, 'frame', t0 + 2 * beat + i * s16 / 2, dg * (0.35 + 0.65 * (i / 15) ** 1.5), 0.2)
    out = mixbus(dry.buf + 0.45 * reverb(send.buf, 'hall', seed, circular=True), -2.0, 3.0, circular=True)
    rise = Track(L, circular=True).add(riser(rng, 2 * beat, 250.0, 6000.0), L - ns(2 * beat)).buf
    rise = mixbus(rise + 0.45 * 0.5 * reverb(rise, 'hall', seed, circular=True), -2.0, 3.0, circular=True)
    return out + match_seam(out, rise) * rise


# ------------------------------------------------------------------------------------- stingers

def _finish_stinger(tr, send, seed, wet=0.6, kind='hall'):
    """Dry mix plus the full (untruncated) reverb of the send bus."""
    w = reverb(send.buf, kind, seed)
    return fit(tr.buf, w.shape[1]) + wet * w


def stinger_death(c):
    rng = c.rng
    tr, send = Track(9.0), Track(9.0)
    bm = boom(rng, 40.0, 85.0, 2.4)
    tr.add(bm, 0.0, 0.55)
    send.add(bm, 0.0, 0.35)
    notes = [50, 53, 57, 62]
    n = ns(5.5)
    t = tvec(n)
    glide = -3.0 * smoothstep((t - 0.6) / 3.8)                       # descends a minor third
    sig = np.zeros((2, n))
    for j, m in enumerate(notes):
        for _ in range(3):
            cents = rng.uniform(-8, 8) + 7.0 * np.sin(TAU * rng.uniform(4.5, 5.5) * t) * smoothstep(t - 0.5)
            fr = mtof(m) * 2.0 ** ((glide * 100.0 + cents) / 1200.0)
            sig += pan(saw(fr, n, rng.random()), 0.7 * (2 * j / 3 - 1))
    y = formant(sig, 'o', 'tenor') * 0.6 + formant(sig, 'u', 'bass') * 0.6
    env = smoothstep(t / 0.5) * (1.0 - smoothstep((t - 1.0) / 4.3)) ** 1.5
    y = butter(y * env, 'lp', 3000.0) / 4.0
    tr.add(y, 0.08, 0.9)
    send.add(y, 0.08, 1.0)
    return _finish_stinger(tr, send, c.seed, 0.6)


def stinger_victory(c):
    rng = c.rng
    tr, send = Track(10.0), Track(10.0)
    steps = [(0.0, [50, 57, 62, 65], 'o'), (1.6, [46, 53, 58, 62], 'a'), (3.0, [48, 55, 60, 64], 'a'),
             (4.2, [50, 57, 62, 66], 'a')]
    for k, (tm, notes, vw) in enumerate(steps):
        last = k == len(steps) - 1
        dur = (steps[k + 1][0] - tm + 0.3) if not last else 1.5
        ch = choir(rng, notes, dur, vw, attack=0.25 if k == 0 else 0.4, release=1.1 if last else 0.6,
                   singers=4, vib=9.0)
        g = [0.55, 0.7, 0.85, 1.0][k]
        tr.add(ch, tm, g)
        send.add(ch, tm, g * 0.8)
    for tm, m, g in ((0.0, 62, 0.6), (1.6, 65, 0.6), (3.0, 67, 0.7), (4.2, 74, 1.0), (4.45, 78, 0.6), (4.7, 81, 0.5)):
        b = bell(rng, float(mtof(m)), 4.0, t60=2.6, bright=0.85, strike=0.2)
        p = rng.uniform(-0.4, 0.4)
        tr.add(b, tm, 0.12 * g, p)
        send.add(b, tm, 0.10 * g, p)
    low = boom(rng, 40.0, 70.0, 1.6)
    tr.add(low, 4.2, 0.35)
    return _finish_stinger(tr, send, c.seed, 0.55)


def stinger_quest(c):
    rng = c.rng
    tr, send = Track(6.0), Track(6.0)
    pad = choir(rng, [50, 57, 62, 64, 65], 1.4, 'u', attack=0.25, release=1.0, singers=2, vib=6.0, breath=0.03)
    tr.add(butter(pad, 'lp', 2800.0), 0.0, 0.55)
    send.add(pad, 0.0, 0.5)
    for tm, m in ((0.0, 69), (0.42, 74)):
        b = bell(rng, float(mtof(m)), 3.0, t60=1.8, bright=0.8, strike=0.3)
        p = -0.25 if tm == 0 else 0.25
        tr.add(b, tm, 0.22, p)
        send.add(b, tm, 0.16, p)
    return _finish_stinger(tr, send, c.seed, 0.5)


def stinger_levelup(c):
    rng = c.rng
    tr, send = Track(6.0), Track(6.0)
    notes = [62, 65, 69, 74]
    for k, m in enumerate(notes):
        tm = 0.15 * k ** 1.15
        b = bell(rng, float(mtof(m)), 3.0, t60=1.5 + 0.25 * k, bright=0.9, strike=0.35)
        n = len(b)
        t = tvec(n)
        shimmer = sum(np.sin(TAU * float(mtof(m)) * r * t + rng.uniform(0, TAU)) for r in (2.0, 2.003, 3.0))
        shimmer = shimmer * env_ar(n, 0.08, 1.4) * (1 + 0.3 * np.sin(TAU * 7.0 * t))
        y = b + 0.05 * shimmer
        p = -0.45 + 0.3 * k
        tr.add(y, tm, 0.2 * (0.8 + 0.1 * k), p)
        send.add(y, tm, 0.2, p)
    pad = choir(rng, [50, 57, 62, 69], 1.2, 'a', attack=0.4, release=0.9, singers=2, vib=7.0)
    tr.add(pad, 0.0, 0.35)
    send.add(pad, 0.0, 0.3)
    n = ns(2.4)
    sp = grains(rng, n, 30.0, 4000.0, 10000.0, (1.0, 4.0)) * env_ar(n, 0.3, 2.0)
    tr.add(pan(sp, 0.3), 0.1, 0.15)
    send.add(pan(sp, -0.3), 0.1, 0.15)
    return _finish_stinger(tr, send, c.seed, 0.5)


# -------------------------------------------------------------------------------------- ambience

def wind_bed(rng, n, level=1.0, gust_rate=0.1, bands=None, corr=0.55, gustiness=0.65, swell_depth=0.3):
    """Multi-band periodic wind: each band's level follows a shared gust envelope, higher bands
    react more strongly (gusts get brighter), plus per-band flutter."""
    bands = bands or [(60, 160, 1.0), (140, 350, 0.9), (300, 700, 0.6), (600, 1400, 0.35),
                      (1200, 2800, 0.16), (2500, 5500, 0.06)]
    gust = 0.5 + 0.5 * np.tanh(1.2 * lfo(rng, n, gust_rate, periodic=True))
    swell = 1.0 - swell_depth + swell_depth * np.tanh(lfo(rng, n, gust_rate / 4.0, periodic=True))
    out = np.zeros((2, n))
    for b, (lo, hi, g) in enumerate(bands):
        x = stereo_noise(rng, n, lo, hi, corr, edge=0.6)
        flutter = 1.0 + 0.12 * lfo(rng, n, 0.8 + 0.4 * b, periodic=True)
        resp = (1.0 - gustiness) + gustiness * gust ** (1.0 + 0.6 * b)
        out += g * x * resp * flutter
    return out * swell * level


def whistle(rng, dur):
    """Thin wind whistle: narrow resonant noise with a wandering centre."""
    n = ns(dur)
    f0 = rng.uniform(800.0, 1300.0)
    fc = f0 * 2.0 ** (0.25 * lfo(rng, n, 0.6))
    y = tvf(white(rng, n), 'bp', fc, 45.0, block=128)
    return norm(y) * env_swell(n, dur * 0.4, dur * 0.2, dur * 0.4, 1.5)


def amb_wind(c):
    rng, seed = c.rng, c.seed
    L = ns(60.0)
    tr = Track(L, circular=True)
    w = wind_bed(rng, L, 1.0, 0.1, gustiness=0.7)
    tr.add(w)
    for tm in (14.0, 41.0):
        d = rng.uniform(4.0, 6.0)
        tr.add(whistle(rng, d), tm, 0.10, rng.uniform(-0.6, 0.6))
    out = tr.buf + 0.25 * reverb(tr.buf, 'open', seed, circular=True)
    return out


def _fire(rng, n, crackle_rate=6.0, roar=1.0, flame=1.0, ch=2, distant=False):
    """Fire: low roar with slow flicker, fluttering flame band, Poisson crackles in clusters."""
    tr = Track(n, ch=ch, circular=True)
    flick = 0.6 + 0.4 * np.tanh(lfo(rng, n, 1.5, periodic=True))
    r = noise_band(rng, n, 45.0, 350.0, edge=0.8, tilt=-3.0) * flick
    f = noise_band(rng, n, 300.0, 2600.0, edge=1.0, tilt=-3.0) * (0.25 + 0.75 * np.clip(0.5 + 0.5 * lfo(rng, n, 7.0, periodic=True), 0, 1) ** 2)
    tr.add(r, 0, 0.35 * roar)
    tr.add(f, 0, 0.18 * flame)
    count = rng.poisson(crackle_rate * n / SR)
    for _ in range(count):
        tm = rng.uniform(0, n / SR)
        burst = int(rng.integers(1, 6)) if rng.random() < 0.3 else 1
        for k in range(burst):
            big = rng.random() < 0.18
            s = crackle(rng, big)
            g = rng.lognormal(-1.2, 0.6) * (1.8 if big else 1.2)
            tr.add(s, tm + k * rng.uniform(0.008, 0.05), g, rng.uniform(-0.5, 0.5))
    y = tr.out()
    if distant:
        y = butter(y, 'lp', 2500.0, circular=True)
    return y


def amb_village(c):
    rng, seed = c.rng, c.seed
    L = ns(60.0)
    tr = Track(L, circular=True)
    tr.add(wind_bed(rng, L, 0.45, 0.09, gustiness=0.5))
    fire = _fire(rng, L, 7.0, 0.5, 0.6, distant=True)
    tr.add(fire, 0, 0.8)
    times = np.sort(rng.uniform(0, 60.0, 7))
    for tm in times:
        cr = creak(rng, rng.uniform(0.4, 1.0))
        tr.add(cr, tm, 0.5, rng.uniform(-0.7, 0.7))
    return tr.buf + 0.3 * reverb(tr.buf, 'open', seed, circular=True)


def owl(rng):
    """Distant owl-like hoot: two short and one long breathy low tone, falling slightly."""
    tr = Track(2.5, ch=1)
    f0 = rng.uniform(330.0, 400.0)
    for k, (tm, d) in enumerate(((0.0, 0.18), (0.32, 0.16), (0.62, 0.6))):
        n = ns(d + 0.1)
        t = tvec(n)
        fr = f0 * (1.0 - 0.06 * smoothstep(t / (d + 0.1))) * (1.04 if k == 2 else 1.0)
        tone = additive(fr, n, [1.0, 0.12, 0.05], rng.random())
        air = formant(white(rng, n), 'u', 'alto') * 0.05
        tr.add((tone + air) * env_swell(n, 0.04, d - 0.04, 0.1), tm, 1.0)
    return tr.out()


def chirp_train(rng, dur):
    """Insect: trains of short pulses on a high carrier, grouped into chirps."""
    n = ns(dur)
    t = tvec(n)
    fc = rng.uniform(4200.0, 5400.0)
    carrier = np.sin(TAU * fc * t) + 0.15 * np.sin(TAU * 2 * fc * t + 0.3)
    prate = rng.uniform(28.0, 40.0)
    pulse_env = np.clip(np.sin(TAU * prate * t), 0, None) ** 3
    period = rng.uniform(0.45, 0.8)
    pulses = int(rng.integers(3, 6))
    chirp_gate = ((t % period) < pulses / prate).astype(float)
    chirp_gate = np.convolve(chirp_gate, np.hanning(ns(0.004)) / np.hanning(ns(0.004)).sum(), 'same')
    return carrier * pulse_env * chirp_gate * env_swell(n, 0.5, dur - 1.5, 1.0)


def amb_forest(c):
    rng, seed = c.rng, c.seed
    L = ns(60.0)
    tr = Track(L, circular=True)
    tr.add(wind_bed(rng, L, 0.25, 0.15, gustiness=0.6, swell_depth=0.12))
    gust = 0.5 + 0.5 * np.tanh(1.2 * lfo(rng, L, 0.18, periodic=True))
    flutter = np.clip(0.55 + 0.45 * lfo(rng, L, 11.0, periodic=True), 0.0, None) ** 1.5
    leaves = stereo_noise(rng, L, 1300.0, 6500.0, corr=0.35, edge=0.9, tilt=-2.0)
    tr.add(leaves * (0.3 + 0.7 * gust ** 2) * (0.4 + 0.6 * flutter), 0, 0.5)
    rust = np.stack([grains(rng, L, 30.0, 1500.0, 6000.0, (0.5, 2.0)) for _ in range(2)])
    tr.add(rust * (0.3 + gust ** 2), 0, 0.4)
    for tm in (5.0, 22.0, 38.0, 51.0):
        d = rng.uniform(4.0, 8.0)
        tr.add(chirp_train(rng, d), tm + rng.uniform(-2, 2), 0.05, rng.uniform(-0.8, 0.8))
    o = owl(rng)
    o = butter(o, 'lp', 1500.0)
    p = rng.uniform(-0.5, 0.5)
    tr.add(o, 30.0, 0.16, p)
    out = tr.buf + 0.3 * reverb(tr.buf, 'open', seed, circular=True)
    return out


def amb_barrow(c):
    rng, seed = c.rng, c.seed
    L = ns(60.0)
    dry = Track(L, circular=True)
    send = Track(L, circular=True)
    rumble = stereo_noise(rng, L, 42.0, 80.0, corr=0.7, edge=0.15)
    rumble = rumble * (0.75 + 0.25 * np.tanh(lfo(rng, L, 0.1, periodic=True)))
    hum = (sine(55.0, L, 0.0, True) + 0.5 * sine(73.42, L, 0.4, True) + 0.25 * sine(110.0, L, 0.1, True))
    hum = hum * (0.6 + 0.4 * np.tanh(lfo(rng, L, 0.05, periodic=True)))
    dry.add(rumble, 0, 0.2)
    dry.add(to_stereo(hum), 0, 0.08)
    tm = 0.7
    while tm < 58.5:
        d = drip(rng)
        p = rng.uniform(-0.8, 0.8)
        g = rng.uniform(0.25, 0.6)
        dry.add(d, tm, g * 2.2, p)
        send.add(d, tm, g * 5.0, p)
        tm += rng.uniform(1.3, 5.5)
    for k in range(4):
        dur = rng.uniform(2.5, 4.5)
        n = ns(dur)
        vow = list(rng.choice(['a', 'e', 'i', 'o', 'u'], 4))
        path = [(i * dur / 3.0, v) for i, v in enumerate(vow)]
        w = breath_noise(rng, n, path, 'soprano', 500.0) * env_swell(n, dur * 0.35, dur * 0.2, dur * 0.45)
        tm = 4.0 + k * 15.0 + rng.uniform(-2, 2)
        p = rng.uniform(-0.7, 0.7)
        dry.add(w, tm, 0.10, p)
        send.add(w, tm, 0.12, p)
    wet = reverb(send.buf, 'cave', seed, circular=True)
    return dry.buf + 0.5 * wet + 0.08 * reverb(dry.buf, 'cave', seed, circular=True)


def loop_fire(c):
    rng = c.rng
    n = ns(8.0)
    return _fire(rng, n, 9.0, 1.0, 1.0, ch=1)


# ------------------------------------------------------------------------------------------- SFX

def whoosh(rng, dur, lo, hi, peak=0.45, q=1.6, start=0.15, whistle_amt=0.25, air_lo=0.0):
    """Band-passed noise sweep with a rise/fall; starts audibly at t=0 (start = initial level)."""
    n = ns(dur)
    u = tvec(n) / dur
    gamma = math.log(0.5) / math.log(peak)
    bump = np.sin(math.pi * np.clip(u, 0, 1) ** gamma)
    fc = lo * (hi / lo) ** bump
    env = (start + (1.0 - start) * bump ** 1.5) * (1.0 - smoothstep((u - 0.7) / 0.22))
    src = white(rng, n)
    y = tvf(src, 'bp', fc, q)
    if whistle_amt:
        y += whistle_amt * tvf(white(rng, n), 'bp', fc * 2.1, 9.0)
    if air_lo:
        y += air_lo * butter(white(rng, n), 'lp', 250.0) * bump
    return y * env


def sfx_swing_light(c):
    rng, v = c.rng, c.v
    dur = [0.26, 0.30, 0.33, 0.28][v]
    lo = [550.0, 480.0, 620.0, 520.0][v] * rng.uniform(0.95, 1.05)
    hi = [2600.0, 2200.0, 3200.0, 2900.0][v]
    pk = [0.42, 0.5, 0.38, 0.46][v]
    y = whoosh(rng, dur + 0.05, lo, hi, pk, q=[1.8, 1.4, 2.2, 1.6][v], start=0.18, whistle_amt=0.3)
    return y


def sfx_swing_heavy(c):
    rng, v = c.rng, c.v
    dur = [0.48, 0.55, 0.6][v]
    y = whoosh(rng, dur + 0.05, [260.0, 230.0, 300.0][v], [1300.0, 1100.0, 1500.0][v],
               [0.45, 0.52, 0.48][v], q=1.3, start=0.2, whistle_amt=0.15, air_lo=0.9)
    return sat(y * 1.5, 1.2)


def sfx_hit_flesh(c):
    rng, v = c.rng, c.v
    n = ns(0.35)
    t = tvec(n)
    f = [95.0, 80.0, 110.0, 88.0][v] * rng.uniform(0.95, 1.05)
    thud = membrane(rng, n, f, f * 1.6, drop=0.02, t60=0.16, noise=0.6, noise_lp=500.0, click=0.0)
    slice_at = [0.004, 0.0, 0.010, 0.006][v]
    k = ns(0.16)
    sl = butter(white(rng, k), 'bp', ([1500, 1800, 1200, 2000][v], [5200, 6000, 4500, 6500][v]))
    sl *= env_ar(k, 0.003, [0.09, 0.07, 0.12, 0.08][v])
    sl *= 1.0 + 0.6 * np.sign(np.sin(TAU * rng.uniform(25, 45) * tvec(k))) * np.exp(-tvec(k) / 0.05)
    wet = formant(white(rng, k), 'o', 'tenor', shift=rng.uniform(0.8, 1.2)) * env_ar(k, 0.01, 0.12)
    y = thud * 0.75
    y[ns(slice_at):ns(slice_at) + k] += 0.5 * norm(sl) + 0.35 * norm(wet)
    return sat(y * 1.4, 1.3) * np.exp(-t / 0.5)


def sfx_hit_armor(c):
    rng, v = c.rng, c.v
    n = ns(0.75)
    t = tvec(n)
    f0 = [520.0, 640.0, 470.0, 760.0][v] * rng.uniform(0.97, 1.03)
    ring = modal(n, metal_modes(rng, f0, 12, [0.42, 0.35, 0.5, 0.3][v], 0.1, 0.55))
    ring = norm(ring)
    tr = norm(butter(white(rng, n), 'hp', 2500.0)) * np.exp(-t / 0.003)
    body = membrane(rng, n, 120.0, 180.0, drop=0.01, t60=0.12, noise=0.5, noise_lp=1200.0, click=0.0)
    y = 0.55 * ring + 0.5 * tr + 0.45 * body
    return sat(y * 1.2, 1.2)


def sfx_hit_bone(c):
    rng, v = c.rng, c.v
    n = ns(0.45)
    t = tvec(n)
    crack = norm(butter(white(rng, n), 'bp', (1200.0, 7000.0))) * np.exp(-t / 0.007)
    crack += 0.8 * norm(modal(n, wood_modes(rng, [950.0, 1150.0, 1350.0][v], 0.09)))
    thud = membrane(rng, n, 140.0, 220.0, drop=0.008, t60=0.1, noise=0.4, noise_lp=900.0, click=0.0)
    rattle = np.zeros(n)
    for k in range([12, 15, 10][v]):
        tm = rng.uniform(0.01, 0.26) ** 1.1
        m = ns(0.05)
        i = ns(tm)
        if i + m < n:
            ping = modal(m, wood_modes(rng, rng.uniform(1300, 3000), 0.035, 3)) * math.exp(-tm / 0.15)
            rattle[i:i + m] += ping * rng.uniform(0.3, 0.9)
    return sat(crack * 0.6 + thud * 0.5 + norm(rattle) * 0.5, 1.5)


def sfx_block_shield(c):
    rng, v = c.rng, c.v
    n = ns(0.8)
    t = tvec(n)
    f_w = [140.0, 125.0, 160.0][v]
    wood = modal(n, wood_modes(rng, f_w, 0.14, 4)) + 0.5 * norm(butter(white(rng, n), 'lp', 900.0)) * np.exp(-t / 0.02)
    thump = membrane(rng, n, f_w * 0.7, f_w, drop=0.01, t60=0.15, noise=0.4, noise_lp=600.0, click=0.1)
    clang = modal(n, metal_modes(rng, [820.0, 700.0, 960.0][v], 10, 0.38, 0.08, 0.6))
    y = 0.6 * norm(wood) + 0.6 * thump + 0.35 * norm(clang)
    return sat(y * 1.3, 1.3)


def sfx_block_weapon(c):
    rng, v = c.rng, c.v
    n = ns(0.75)
    t = tvec(n)
    f0 = [1150.0, 980.0, 1320.0][v] * rng.uniform(0.98, 1.02)
    ring = modal(n, bar_modes(rng, f0, [0.5, 0.55, 0.45][v], 5, 0.75))
    ring += 0.6 * modal(n, bar_modes(rng, f0 * rng.uniform(1.37, 1.45), 0.4, 4, 0.7))
    hit = norm(butter(white(rng, n), 'hp', 2000.0)) * np.exp(-t / 0.002)
    k = ns(0.12)
    sc_env = env_ar(k, 0.01, 0.1) * (1.0 + 0.8 * np.abs(np.sin(TAU * rng.uniform(70, 110) * tvec(k))))
    scrape = tvf(white(rng, k), 'bp', np.linspace(3500.0, 2200.0, k) * rng.uniform(0.9, 1.1), 3.0) * sc_env
    y = 0.6 * norm(ring) + 0.4 * hit
    s0 = ns([0.01, 0.02, 0.005][v])
    y[s0:s0 + k] += 0.35 * norm(scrape)
    return y


def sfx_block_perfect(c):
    rng, v = c.rng, c.v
    n = ns(1.4)
    t = tvec(n)
    f0 = [1760.0, 1975.5][v]                                          # A6 / B6 with fifth and octave
    pure = modal(n, [(f0, 1.0, 1.0), (f0 * 2.0, 0.25, 0.5), (f0 * 3.0, 0.08, 0.25),
                     (f0 * 1.5, 0.45, 0.85), (f0 * 0.5, 0.35, 1.1)])
    shimmer = np.zeros(n)
    for r in (2.0, 2.997, 4.0, 3.0):
        shimmer += np.sin(TAU * f0 * r * t + rng.uniform(0, TAU)) * (1 + np.sin(TAU * rng.uniform(5, 9) * t)) * 0.5
    shimmer *= env_ar(n, 0.05, 0.9) * 0.08
    hit = norm(butter(white(rng, n), 'hp', 4000.0)) * np.exp(-t / 0.0015) * 0.25
    y = norm(pure) + shimmer + hit
    return tail(y, 'chamber', 0.12, c.seed)


def sfx_guard_break(c):
    rng, v = c.rng, c.v
    n = ns(1.2)
    t = tvec(n)
    impact = norm(butter(white(rng, n), 'bp', (250.0, 7000.0))) * np.exp(-t / 0.045)
    crunch = grains(rng, n, 900.0, 800.0, 6000.0, (0.5, 2.5), 0.12, 0.0, 0.35)
    low = fit(boom(rng, 48.0, 95.0, 0.8), n)
    rattle = np.zeros(n)
    for k in range(18):
        tm = rng.uniform(0.0, 0.5) ** 1.3
        m = ns(0.25)
        i = ns(tm)
        if i + m < n:
            ping = modal(m, metal_modes(rng, rng.uniform(900, 2600), 6, 0.14, 0.1, 0.8))
            rattle[i:i + m] += ping * rng.uniform(0.3, 1.0) * math.exp(-tm / 0.3)
    clang = modal(n, metal_modes(rng, [380.0, 430.0][v], 12, 0.5, 0.1, 0.5))
    y = 0.7 * impact + 0.35 * norm(crunch) + 0.25 * low + 0.5 * norm(rattle) + 0.45 * norm(clang)
    return sat(y * 1.4, 1.4)


def sfx_dodge(c):
    rng, v = c.rng, c.v
    dur = [0.38, 0.42, 0.36][v]
    n = ns(dur + 0.1)
    t = tvec(n)
    cloth = whoosh(rng, dur, [220.0, 260.0, 200.0][v], [1100.0, 1300.0, 950.0][v], 0.4, q=1.0, start=0.25,
                   whistle_amt=0.0, air_lo=0.5)
    cloth = fit(cloth, n) * (1.0 + 0.5 * lfo(rng, n, 25.0))
    scuff_at = dur * [0.7, 0.75, 0.65][v]
    sc = grains(rng, n, 400.0, 600.0, 3500.0, (0.5, 2.0), 0.05, scuff_at, 0.12)
    sc += norm(butter(white(rng, n), 'bp', (300.0, 1500.0))) * np.exp(-np.maximum(t - scuff_at, 0) / 0.04) * (t >= scuff_at) * 0.3
    return norm(cloth) + 0.45 * norm(sc)


def _footstep(rng, v, hard):
    n = ns(0.4)
    t = tvec(n)
    heel_toe = [0.0, 0.025, 0.04, 0.018, 0.0, 0.03][v]
    if hard:
        f = rng.uniform(95.0, 120.0)
        thump = membrane(rng, n, f, f * 1.4, drop=0.006, t60=0.06, noise=0.5, noise_lp=1500.0, click=0.3)
        stone = modal(n, [(rng.uniform(600, 900), 0.8, 0.05), (rng.uniform(1300, 1900), 0.6, 0.04),
                          (rng.uniform(2300, 3400), 0.4, 0.025), (rng.uniform(4000, 5200), 0.2, 0.015)])
        grit = grains(rng, n, 400.0, 2000.0, 7000.0, (0.3, 1.2), 0.04, 0.0, 0.08)
        y = 0.6 * thump + 0.4 * norm(stone) + 0.3 * norm(grit)
        if heel_toe:
            i = ns(heel_toe)
            y[i:] += 0.35 * fit(norm(stone) * 0.5 + 0.5 * norm(grit), n - i)
        return sat(tail(y, 'room', 0.18, 0), 1.3)
    f = rng.uniform(70.0, 95.0)
    thump = membrane(rng, n, f, f * 1.3, drop=0.01, t60=0.09, noise=0.9, noise_lp=600.0, click=0.0)
    crunch = grains(rng, n, rng.uniform(900, 1400), 700.0, 5000.0, (0.6, 3.0), 0.07, 0.0, 0.24)
    y = 0.55 * norm(thump) + 0.6 * norm(crunch)
    if heel_toe:
        i = ns(heel_toe)
        y[i:] += 0.35 * fit(norm(crunch), n - i)
    return sat(y * np.exp(-t / 0.1), 1.4)


def sfx_footstep_dirt(c):
    return _footstep(c.rng, c.v, False)


def sfx_footstep_stone(c):
    return _footstep(c.rng, c.v, True)


def sfx_jump(c):
    rng, v = c.rng, c.v
    n = ns(0.3)
    t = tvec(n)
    rustle = grains(rng, n, 700.0, 900.0, 6000.0, (0.4, 1.5), 0.1, 0.0, 0.22)
    swish = whoosh(rng, 0.25, [400.0, 350.0][v], [1800.0, 1500.0][v], 0.35, q=1.0, start=0.3, whistle_amt=0.0)
    return 0.6 * norm(rustle) + 0.6 * norm(fit(swish, n)) * np.exp(-t / 0.3)


def sfx_land(c):
    rng, v = c.rng, c.v
    n = ns(0.4)
    t = tvec(n)
    thud = membrane(rng, n, [62.0, 70.0][v], 120.0, drop=0.015, t60=0.12, noise=0.7, noise_lp=500.0, click=0.0)
    scuff = grains(rng, n, 600.0, 800.0, 4500.0, (0.4, 2.0), 0.06, 0.005, 0.18)
    return 0.8 * norm(thud) + 0.45 * norm(scuff) * np.exp(-t / 0.15)


def sfx_bodyfall(c):
    rng, v = c.rng, c.v
    n = ns(1.0)
    t = tvec(n)
    y = np.zeros(n)
    for tm, g, f in ((0.0, 1.0, 60.0), ([0.16, 0.2][v], 0.6, 75.0)):
        i = ns(tm)
        th = membrane(rng, n - i, f, f * 1.6, drop=0.02, t60=0.18, noise=0.8, noise_lp=450.0, click=0.0)
        y[i:] += g * norm(th)
    gear = np.zeros(n)
    for k in range(18):
        tm = rng.uniform(0.0, 0.55) ** 1.2
        m = ns(0.12)
        i = ns(tm)
        if i + m < n:
            gear[i:i + m] += modal(m, metal_modes(rng, rng.uniform(1800, 3800), 5, 0.06, 0.15, 1.0)) * rng.uniform(0.2, 1.0) * math.exp(-tm / 0.35)
    cloth = grains(rng, n, 500.0, 500.0, 3500.0, (0.5, 2.0), 0.15, 0.0, 0.4)
    return 0.8 * y + 0.25 * norm(gear) + 0.25 * norm(cloth)


def sfx_stagger(c):
    rng, v = c.rng, c.v
    n = ns(0.75)
    t = tvec(n)
    thump = membrane(rng, n, [55.0, 62.0][v], 110.0, drop=0.02, t60=0.25, noise=0.6, noise_lp=400.0, click=0.05)
    wob_rate = [7.0, 5.5][v]
    f = 58.0 * (1.0 + 0.15 * np.sin(TAU * wob_rate * t) * np.exp(-t / 0.3)) * (1.0 - 0.12 * t)
    wobble = np.sin(TAU * np.cumsum(f) / SR) * env_ar(n, 0.03, 0.6) * (0.7 + 0.3 * np.sin(TAU * wob_rate * t))
    muffle = butter(white(rng, n), 'lp', 600.0) * env_ar(n, 0.02, 0.35)
    return sat(0.8 * norm(thump) + 0.7 * wobble + 0.25 * norm(muffle), 1.3)


def creature(rng, dur, f_pts, vowel_path, shift=0.62, rough=0.5, sub=0.5, breath=0.4, voice='bass',
             amp_pts=None):
    """Creature voice: saw stack + subharmonic with a pitch contour and jitter, rough AM,
    breath noise, through a morphing (downshifted) formant bank, saturated."""
    n = ns(dur + 0.12)                       # envelopes end at dur; the rest lets the formants ring out
    t = tvec(n)
    f = env_pts(n, f_pts) * 2.0 ** ((8.0 * lfo(rng, n, 9.0) + 4.0 * lfo(rng, n, 30.0)) / 1200.0)
    src = unison(rng, f, n, 3, 14.0, 0.0).mean(axis=0) * 1.4
    src += sub * saw(f * 0.5, n, rng.random())
    src *= 1.0 + rough * lfo(rng, n, 38.0)
    src += breath * white(rng, n)
    y = formant_path(src, vowel_path, voice, shift=shift, bw=1.6)
    amp = env_pts(n, amp_pts) if amp_pts else env_swell(n, 0.06, dur * 0.6, dur * 0.35)
    return sat(norm(y) * amp * 1.8, 1.6)


def sfx_roar_beast(c):
    rng = c.rng
    return creature(rng, 2.0, [(0, 75), (0.25, 110), (0.9, 120), (1.5, 85), (2.0, 60)],
                    [(0, 'o'), (0.3, 'a'), (1.2, 'a'), (2.0, 'o')], shift=0.6, rough=0.6, sub=0.7, breath=0.5,
                    amp_pts=[(0, 0.35), (0.06, 0.8), (0.3, 1.0), (1.2, 0.9), (1.6, 0.35), (1.85, 0.06), (2.0, 0.0)])


def sfx_growl_beast(c):
    rng, v = c.rng, c.v
    base = [58.0, 66.0][v]
    return creature(rng, 0.95, [(0, base), (0.3, base * 1.15), (0.95, base * 0.9)],
                    [(0, 'u'), (0.4, 'o'), (0.95, 'u')], shift=0.55, rough=0.9, sub=0.9, breath=0.35,
                    amp_pts=[(0, 0.4), (0.05, 0.9), (0.5, 1.0), (0.75, 0.3), (0.9, 0.04), (0.95, 0.0)])


def sfx_groan_undead(c):
    rng, v = c.rng, c.v
    n = ns(1.45)
    t = tvec(n)
    f0 = [128.0, 112.0][v]
    f = f0 * 2.0 ** (env_pts(n, [(0, -1.0), (0.4, 1.5), (1.3, -3.0)]) / 12.0)
    src = saw(f, n, rng.random()) + 0.6 * saw(f * 1.006, n, rng.random()) + 0.35 * white(rng, n)
    y = formant_path(src, [(0, 'o'), (0.6, 'u'), (1.3, 'u')], 'tenor', shift=0.9, bw=1.3)
    y = comb(norm(y), [0.0045, 0.0062][v], 0.6)
    y *= env_pts(n, [(0, 0.3), (0.12, 0.9), (0.5, 1.0), (1.0, 0.45), (1.25, 0.08), (1.38, 0.0)])
    ring = y * np.sin(TAU * [37.0, 43.0][v] * t)
    return norm(y) + norm(ring) * 0.2


def sfx_death_undead(c):
    """Bone collapse: an accelerating cascade of dry bone clacks over a clatter bed, then the skull
    and armour hit the ground."""
    rng = c.rng
    n = ns(1.3)
    t = tvec(n)
    y = np.zeros(n)
    tm, k = 0.0, 0
    while tm < 0.62:
        m = ns(0.12)
        i = ns(tm)
        g = (1.0 if k == 0 else rng.uniform(0.35, 0.9)) * (1.0 - 0.45 * tm / 0.62)
        f = rng.uniform(700, 2200)
        clack = modal(m, wood_modes(rng, f, rng.uniform(0.04, 0.08), 4))
        clack += 0.5 * norm(butter(white(rng, m), 'bp', (f, min(4 * f, 9000.0)))) * np.exp(-tvec(m) / 0.003)
        y[i:i + m] += g * norm(clack)
        tm += rng.exponential(0.03) + 0.012
        k += 1
    clatter = grains(rng, n, 500.0, 600.0, 5000.0, (0.5, 2.0), 0.4, 0.0, 0.65)
    first = membrane(rng, n, 150.0, 260.0, drop=0.008, t60=0.08, noise=0.4, noise_lp=1500.0, click=0.2)
    land = ns(0.6)
    th = membrane(rng, n - land, 95.0, 160.0, drop=0.01, t60=0.14, noise=0.6, noise_lp=700.0, click=0.15)
    y[land:] += 0.7 * norm(th)
    dust = noise_band(rng, n, 800.0, 5000.0, edge=0.8) * env_ar(n, 0.1, 0.8) * 0.015
    return sat(0.8 * y + 0.35 * norm(clatter) + 0.45 * norm(first) + dust, 1.3)


def sfx_death_beast(c):
    rng = c.rng
    return creature(rng, 1.8, [(0, 120), (0.2, 105), (0.9, 70), (1.5, 48), (1.8, 42)],
                    [(0, 'a'), (0.5, 'o'), (1.2, 'u'), (1.8, 'u')], shift=0.62, rough=0.8, sub=0.6, breath=0.6,
                    amp_pts=[(0, 0.5), (0.05, 1.0), (0.6, 0.8), (1.25, 0.35), (1.6, 0.05), (1.8, 0.0)])


def sfx_death_warden(c):
    rng, seed = c.rng, c.seed
    n = ns(2.4)
    tr = Track(n, ch=1)
    bm = boom(rng, 44.0, 90.0, 1.3)
    gong = modal(ns(2.0), metal_modes(rng, 92.0, 12, 1.5, 0.08, 0.35))
    tr.add(bm, 0.0, 0.9)
    tr.add(norm(gong) * 0.55, 0.0)
    ch = choir(rng, [38, 45, 50, 51], 0.9, 'u', 'o', attack=0.3, release=0.8, singers=3, vib=6.0).mean(axis=0)
    tr.add(norm(ch) * 0.45, 0.12)
    y = tr.out()
    return tail(y, 'chamber', 0.25, seed)


def sparkles(rng, n, rate, lo=3000.0, hi=8000.0, rise=None):
    """Tiny bright pings at a Poisson rate (magic sparkle)."""
    out = np.zeros(n)
    count = rng.poisson(rate * n / SR)
    for _ in range(count):
        tm = rng.uniform(0, n / SR)
        if rise is not None and rng.random() > (tm / (n / SR)) ** rise:
            continue
        m = ns(0.06)
        i = ns(tm)
        if i + m < n:
            f = rng.uniform(lo, hi)
            ping = np.sin(TAU * f * tvec(m)) * np.exp(-tvec(m) / 0.012) * (1.0 - np.exp(-tvec(m) / 0.0006))
            out[i:i + m] += rng.uniform(0.3, 1.0) * ping
    return out


def sfx_cast_charge(c):
    rng = c.rng
    n = ns(1.15)
    t = tvec(n)
    u = t / 1.0
    f = 293.66 * 2.0 ** (smoothstep(u) ** 1.4)
    tone = np.zeros(n)
    for r, a in ((1.0, 1.0), (1.5, 0.5), (2.0, 0.6), (3.0, 0.25)):
        for d in (-6, 0, 6):
            tone += a * np.sin(TAU * np.cumsum(f * r * 2 ** (d / 1200.0)) / SR + rng.uniform(0, TAU))
    trem = 1.0 + 0.35 * np.sin(TAU * np.cumsum(4.0 + 14.0 * u) / SR)
    noise = tvf(white(rng, n), 'bp', 800.0 * 2.0 ** (2.5 * u), 2.0)
    sp = sparkles(rng, n, 50.0, 3000.0, 7500.0, rise=1.5)
    env = (0.3 + 0.7 * smoothstep(u) ** 1.2) * (1.0 - smoothstep((t - 1.0) / 0.13))
    return (norm(tone) * trem * 0.6 + 0.3 * norm(noise) + 0.25 * norm(sp)) * env


def sfx_cast_release(c):
    rng, v = c.rng, c.v
    n = ns(0.6)
    t = tvec(n)
    sw = whoosh(rng, 0.5, [500.0, 420.0][v], [4500.0, 3800.0][v], 0.12, q=1.3, start=0.7, whistle_amt=0.2)
    sw = fit(sw, n)
    f = [1300.0, 1050.0][v] * np.exp(-t / 0.09) + 180.0
    zap = np.sin(TAU * np.cumsum(f) / SR + 2.5 * np.sin(TAU * np.cumsum(f * 1.41) / SR)) * env_ar(n, 0.003, 0.25)
    return 0.6 * norm(sw) + 0.45 * zap


def sfx_bolt_impact(c):
    rng, v = c.rng, c.v
    n = ns(0.7)
    t = tvec(n)
    bm = fit(boom(rng, 55.0, 120.0, 0.45), n)
    burst = norm(butter(white(rng, n), 'bp', (600.0, 8000.0))) * np.exp(-t / 0.03)
    sp = sparkles(rng, n, 90.0, 2500.0, 7000.0) * np.exp(-t / 0.2)
    f = [900.0, 700.0][v] * np.exp(-t / 0.15) + 120.0
    ringmod = np.sin(TAU * np.cumsum(f) / SR) * np.sin(TAU * [233.0, 277.0][v] * t) * env_ar(n, 0.002, 0.35)
    y = sat((0.6 * bm + 0.5 * burst + 0.25 * norm(sp) + 0.3 * ringmod) * 1.3, 1.2)
    return tail(y, 'room', 0.2, c.seed)


def sfx_heal(c):
    rng = c.rng
    n = ns(1.6)
    tr = Track(n, ch=1)
    for k, m in enumerate((62, 66, 69, 74)):
        b = bell(rng, float(mtof(m)), 1.5, t60=1.1, bright=0.55, doublet=0.3, strike=0.03, attack=0.003)
        tr.add(b, 0.09 * k, 0.35 + 0.05 * k)
    pad_n = ns(1.3)
    pad = sum(additive(float(mtof(m)), pad_n, [1.0, 0.3, 0.12, 0.05], rng.random()) for m in (50, 57, 62, 66))
    tr.add(pad * env_swell(pad_n, 0.12, 0.4, 0.7) * 0.12, 0.0)
    tr.add(sparkles(rng, ns(1.2), 40.0, 3500.0, 8000.0) * 0.25, 0.05)
    return tail(tr.out(), 'chamber', 0.15, c.seed)


def sfx_ward(c):
    rng = c.rng
    n = ns(1.8)
    tr = Track(n, ch=1)
    b = bell(rng, 293.66, 1.6, t60=1.3, bright=0.7, strike=0.35)
    tr.add(norm(b) * 0.6, 0.0)
    ch = choir(rng, [50, 57, 62, 64], 0.8, 'a', attack=0.3, release=0.6, singers=3, vib=7.0).mean(axis=0)
    tr.add(norm(ch) * 0.8, 0.0)
    sw = tvf(white(rng, ns(0.6)), 'bp', np.geomspace(600.0, 3000.0, ns(0.6)), 1.5) * env_swell(ns(0.6), 0.25, 0.05, 0.3)
    tr.add(norm(sw) * 0.2, 0.0)
    return tail(tr.out(), 'chamber', 0.15, c.seed)


def sfx_shadowstep(c):
    rng = c.rng
    n = ns(0.75)
    t = tvec(n)
    d = 0.34
    k = ns(d)
    u = tvec(k) / d
    rev = tvf(white(rng, k), 'bp', 400.0 * 2.0 ** (2.2 * u), 1.2) * (0.18 + 0.82 * u ** 2.5)
    rev = fade(rev, fout=0.004)
    y = np.zeros(n)
    y[:k] += norm(rev)
    puff_n = n - k
    pt = tvec(puff_n)
    puff = butter(white(rng, puff_n), 'lp', 380.0) * env_ar(puff_n, 0.004, 0.25)
    tone = np.sin(TAU * np.cumsum(95.0 * np.exp(-pt / 0.2) + 45.0) / SR) * env_ar(puff_n, 0.003, 0.3)
    y[k:] += 0.6 * norm(puff) + 0.5 * tone
    return y


def sfx_potion_drink(c):
    rng = c.rng
    n = ns(1.05)
    tr = Track(n, ch=1)
    pn = ns(0.16)
    pt = tvec(pn)
    pop = tvf(white(rng, pn), 'bp', 950.0 * np.exp(-pt / 0.03) + 450.0, 7.0) * np.exp(-pt / 0.012)
    pop = norm(pop) + 0.5 * norm(butter(white(rng, pn), 'hp', 2000.0)) * np.exp(-pt / 0.0015)
    pop += 0.4 * norm(butter(white(rng, pn), 'lp', 300.0)) * np.exp(-pt / 0.01)
    tr.add(pop, 0.0, 0.8)
    for tm in (0.28, 0.5, 0.73):
        gn = ns(0.16)
        gt = tvec(gn)
        f = rng.uniform(170.0, 230.0) * (1.0 + 0.9 * (1.0 - np.exp(-gt / 0.04)))
        glug = np.sin(TAU * np.cumsum(f) / SR) * env_ar(gn, 0.01, 0.1)
        throat = formant(white(rng, gn), 'o', 'bass', shift=0.8) * env_ar(gn, 0.015, 0.1)
        tr.add(0.5 * glug + 0.6 * norm(throat), tm + rng.uniform(-0.02, 0.02), 0.7)
    return tr.out()


def sfx_shrine_rest(c):
    rng = c.rng
    n = ns(2.6)
    tr = Track(n, ch=1)
    b = bell(rng, 146.83, 2.6, t60=1.9, bright=0.6, strike=0.25)
    tr.add(norm(b), 0.0, 0.8)
    m = ns(2.0)
    u = tvec(m) / 2.0
    air = tvf(white(rng, m), 'bp', 500.0 * 2.0 ** (1.8 * np.sin(math.pi * u)), 1.2) * np.sin(math.pi * u) ** 1.5
    tr.add(norm(air) * 0.35, 0.02)
    return tail(tr.out(), 'chamber', 0.12, c.seed)


def sfx_coins(c):
    rng, v = c.rng, c.v
    n = ns(0.65)
    y = np.zeros(n)
    count = [5, 7][v]
    tm = 0.0
    for k in range(count):
        m = ns(0.25)
        i = ns(tm)
        f = rng.uniform(2600.0, 3800.0)
        modes = [(f * r * (1 + rng.normal(0, 0.01)), a, d) for r, a, d in
                 ((1.0, 1.0, 0.18), (1.59, 0.6, 0.12), (2.14, 0.45, 0.09), (2.65, 0.3, 0.07))]
        ping = modal(m, modes) * rng.uniform(0.4, 1.0) * (1.0 if k == 0 else 0.8)
        if i + m <= n:
            y[i:i + m] += ping
        tm += rng.uniform(0.03, 0.09)
    return y


# -------------------------------------------------------------------------------------------- UI

def ui_click(c):
    """Soft felt/wood press-and-release 'tock-tick' (no beep): two damped modal taps."""
    rng = c.rng
    n = ns(0.2)
    t = tvec(n)
    tr = Track(n, ch=1)
    for tm, g, f in ((0.0, 1.0, 760.0), (0.045, 0.55, 1020.0)):
        k = ns(0.14)
        tk = tvec(k)
        tap = modal(k, [(f, 1.0, 0.05), (f * 2.4, 0.3, 0.025), (f * 0.5, 0.6, 0.07), (f * 3.9, 0.08, 0.012)])
        body = butter(white(rng, k), 'lp', 1800.0) * np.exp(-tk / 0.006)
        tr.add(norm(tap) + 0.45 * norm(body), tm, g)
    return butter(tr.out(), 'lp', 5000.0) * np.exp(-t / 0.2)


def ui_confirm(c):
    rng = c.rng
    n = ns(0.9)
    tr = Track(n, ch=1)
    for tm, m in ((0.0, 81), (0.07, 86)):
        b = bell(rng, float(mtof(m)), 0.8, t60=0.7, bright=0.5, doublet=0.2, strike=0.05, attack=0.002)
        tr.add(norm(b), tm, 0.5)
    return butter(tr.out(), 'lp', 7000.0)


def ui_error(c):
    """Low muted wooden thunk (dull, no tone to speak of)."""
    rng = c.rng
    n = ns(0.3)
    t = tvec(n)
    body = membrane(rng, n, 120.0, 175.0, drop=0.012, t60=0.09, noise=0.7, noise_lp=700.0, click=0.0,
                    ratios=((1.0, 1.0, 1.0), (2.31, 0.35, 0.5), (3.9, 0.15, 0.3)))
    knock = modal(n, wood_modes(rng, 310.0, 0.05, 3))
    return butter(norm(body) + 0.3 * norm(knock) * np.exp(-t / 0.03), 'lp', 1800.0)


def ui_talent_unlock(c):
    rng = c.rng
    n = ns(1.4)
    tr = Track(n, ch=1)
    for k, m in enumerate((74, 78, 81, 88)):
        b = bell(rng, float(mtof(m)), 1.3, t60=0.95, bright=0.75, doublet=0.3, strike=0.15)
        tr.add(norm(b), 0.04 * k, 0.4)
    tr.add(sparkles(rng, ns(0.9), 60.0, 4000.0, 9000.0) * 0.3, 0.05)
    return tail(tr.out(), 'chamber', 0.12, c.seed)


# --------------------------------------------------------------------------------------- catalog

# (name, category, channels, loop, variants, loudness, function, description)
# loudness: ('I', LUFS) integrated target (loops, stingers); ('M', LUFS) momentary-max target (sustained
# one-shots); ('P', dB) impact-type one-shots: true-peak normalised to CEILING_DB, allowing at most
# that many dB of limiting on the first transient and no compression, so their loudness is natural.
CATALOG = [
    ('Music_Explore', 'Music', 2, True, 1, ('I', -23.0), music_explore,
     'Exploration loop, 32 bars at 60 BPM (128 s): beating sub drone on D, dark choir pad through '
     'Dm-Eb-Gm-Dm-Bb-Gm-Cm-Eb, distant bell toll every 16 s, cold string harmonics, faint wind.'),
    ('Music_Combat', 'Music', 2, True, 1, ('I', -19.0), music_combat,
     'Combat loop, 96 BPM, 32 bars (80 s): taiko ostinato, frame-drum accents, low string spiccato, '
     'brass swells, choir pad, boom on every 8-bar phrase, fill into the loop point.'),
    ('Music_Boss', 'Music', 2, True, 1, ('I', -18.0), music_boss,
     'Boss loop, 112 BPM, 32 bars (68.57 s): driving taiko 16ths, organ/brass drone, chanting choir '
     'on minor-second clusters, anvil hits.'),
    ('Stinger_Death', 'Music', 2, False, 1, ('I', -17.0), stinger_death,
     'Player death: deep boom, then a minor choir chord sliding down a minor third into silence.'),
    ('Stinger_Victory', 'Music', 2, False, 1, ('I', -17.0), stinger_victory,
     'Boss defeated: rising choir Dm-Bb-C resolving to D major (Picardy third) with bells.'),
    ('Stinger_Quest', 'Music', 2, False, 1, ('I', -17.0), stinger_quest,
     'Quest update: two bell strikes (A, D) over a soft choir pad chord.'),
    ('Stinger_LevelUp', 'Music', 2, False, 1, ('I', -17.0), stinger_levelup,
     'Level up: ascending shimmering bell arpeggio D-F-A-D over a soft D chord.'),
    ('Amb_Wind', 'Ambience', 2, True, 1, ('I', -28.0), amb_wind,
     'Open land at dusk: low gusting wind with slow swells and a rare thin whistle (60 s loop).'),
    ('Amb_Village', 'Ambience', 2, True, 1, ('I', -28.0), amb_village,
     'Village: lighter wind, distant fire crackle, sparse wood creaks (60 s loop).'),
    ('Amb_Forest', 'Ambience', 2, True, 1, ('I', -28.0), amb_forest,
     'Forest: fluttering wind in leaves, sparse insect chirps, a rare distant owl-like hoot (60 s loop).'),
    ('Amb_Barrow', 'Ambience', 2, True, 1, ('I', -28.0), amb_barrow,
     'Barrow tomb: 40-80 Hz rumble and hum, water drips in a cave reverb, faint whisper-like air (60 s loop).'),
    ('Loop_Fire', 'Ambience', 1, True, 1, ('I', -26.0), loop_fire,
     'Brazier/torch: low roar, fluttering flame and crackles; mono 8 s loop for a positional emitter.'),
    ('Swing_Light', 'SFX', 1, False, 4, ('M', -14.0), sfx_swing_light, 'Light sword whoosh.'),
    ('Swing_Heavy', 'SFX', 1, False, 3, ('M', -13.0), sfx_swing_heavy, 'Heavy weapon whoosh, bigger and lower.'),
    ('Hit_Flesh', 'SFX', 1, False, 4, ('P', 1.5), sfx_hit_flesh, 'Dull body thud with a wet slice.'),
    ('Hit_Armor', 'SFX', 1, False, 4, ('P', 1.5), sfx_hit_armor, 'Metal armour impact: transient and inharmonic ring.'),
    ('Hit_Bone', 'SFX', 1, False, 3, ('P', 1.5), sfx_hit_bone, 'Dry bone crack with rattle (undead).'),
    ('Block_Shield', 'SFX', 1, False, 3, ('P', 1.5), sfx_block_shield, 'Shield block: wooden thump and metal boss clang.'),
    ('Block_Weapon', 'SFX', 1, False, 3, ('P', 1.5), sfx_block_weapon, 'Blade-on-blade parry: bright ring and short scrape.'),
    ('Block_Perfect', 'SFX', 1, False, 2, ('P', 1.5), sfx_block_perfect, 'Perfect block: pure bright ting with a shimmer tail.'),
    ('Guard_Break', 'SFX', 1, False, 2, ('P', 1.5), sfx_guard_break, 'Guard break crash: heavy impact, low boom, metal rattle.'),
    ('Dodge', 'SFX', 1, False, 3, ('P', 1.5), sfx_dodge, 'Dodge roll: cloth/body whoosh and a soft ground scuff.'),
    ('Footstep_Dirt', 'SFX', 1, False, 6, ('P', 2.0), sfx_footstep_dirt, 'Footstep on soft dirt/gravel.'),
    ('Footstep_Stone', 'SFX', 1, False, 6, ('P', 1.5), sfx_footstep_stone, 'Footstep on stone with a tiny tail.'),
    ('Jump', 'SFX', 1, False, 2, ('P', 1.5), sfx_jump, 'Jump: cloth rustle.'),
    ('Land', 'SFX', 1, False, 2, ('P', 1.5), sfx_land, 'Landing: thud and scuff.'),
    ('BodyFall', 'SFX', 1, False, 2, ('P', 1.5), sfx_bodyfall, 'Body hitting the ground with gear rattle.'),
    ('Stagger', 'SFX', 1, False, 2, ('P', 1.5), sfx_stagger, 'Heavy disorienting thump with a low wobble.'),
    ('Roar_Beast', 'SFX', 1, False, 1, ('M', -11.0), sfx_roar_beast, 'Big beast roar with a pitch contour.'),
    ('Growl_Beast', 'SFX', 1, False, 2, ('M', -13.0), sfx_growl_beast, 'Low rough beast growl.'),
    ('Groan_Undead', 'SFX', 1, False, 2, ('M', -14.0), sfx_groan_undead, 'Hollow eerie undead moan.'),
    ('Death_Undead', 'SFX', 1, False, 1, ('P', 1.5), sfx_death_undead, 'Undead death: bone collapse rattle.'),
    ('Death_Beast', 'SFX', 1, False, 1, ('M', -12.0), sfx_death_beast, 'Beast death: dying roar falling in pitch.'),
    ('Death_Warden', 'SFX', 1, False, 1, ('M', -12.0), sfx_death_warden, 'Boss death: deep metallic boom with a fading dark choir.'),
    ('Cast_Charge', 'SFX', 1, False, 1, ('M', -14.0), sfx_cast_charge, 'Spell charge: rising magical shimmer.'),
    ('Cast_Release', 'SFX', 1, False, 2, ('M', -13.0), sfx_cast_release, 'Spell release: arcane whoosh/zap.'),
    ('Bolt_Impact', 'SFX', 1, False, 2, ('P', 1.5), sfx_bolt_impact, 'Magic bolt impact burst.'),
    ('Heal', 'SFX', 1, False, 1, ('M', -14.0), sfx_heal, 'Heal: warm rising chime chord with sparkle.'),
    ('Ward', 'SFX', 1, False, 1, ('M', -13.5), sfx_ward, 'Ward: choir-like swell and bell.'),
    ('ShadowStep', 'SFX', 1, False, 1, ('M', -14.0), sfx_shadowstep, 'Shadow step: reversed whoosh and a dark puff.'),
    ('Potion_Drink', 'SFX', 1, False, 1, ('P', 1.5), sfx_potion_drink, 'Potion: cork pop and gulps.'),
    ('Shrine_Rest', 'SFX', 1, False, 1, ('M', -14.0), sfx_shrine_rest, 'Shrine rest: sacred low bell and airy whoosh.'),
    ('Coins', 'SFX', 1, False, 2, ('P', 1.5), sfx_coins, 'Coin clinks.'),
    ('UI_Click', 'UI', 1, False, 1, ('P', 2.0), ui_click, 'Short soft click.'),
    ('UI_Confirm', 'UI', 1, False, 1, ('M', -16.0), ui_confirm, 'Soft confirm chime.'),
    ('UI_Error', 'UI', 1, False, 1, ('P', 1.5), ui_error, 'Low muted thunk.'),
    ('Talent_Unlock', 'UI', 1, False, 1, ('M', -14.0), ui_talent_unlock, 'Talent unlocked: bright magical chord.'),
]
CAT = {e[0]: e for e in CATALOG}
BUILTIN_SOUNDS = len(CATALOG)


# --------------------------------------------------------------------- per-continent sound modules
# Extra sounds live in kingdoms/<module>.py next to this file, one module per continent
# (ashveil.py, thistlewind.py, tidemarch.py, sunwound.py), so a team adds its music sets
# (Music_<C>_Explore/Combat/Boss) and ambience beds (Amb_<Zone>) without editing this file. A
# module imports what it needs from here (`from generate_audio import register_sound, ...`) and
# calls register_sound(...) at import time. The modules load in file-name order after the built-in
# catalogue, so the built-in sounds and their order never change; --only takes the extra names like
# any other, and the manifest lists them after the built-in ones.
EXTENSION_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'kingdoms')
CATEGORIES = ('Music', 'Ambience', 'SFX', 'UI')
SOUND_NAME = re.compile(r'^[A-Z][A-Za-z0-9]*(?:_[A-Za-z0-9]+)*$')
_SOUND_SOURCE = {}          # extra sound name -> the module that registered it
_LOADING = []               # the kingdoms/ module being imported, for error messages


def register_sound(name, category, channels, loop, variants, loudness, fn, description, cost=1):
    """Add a sound from a kingdoms/ module to the catalogue, with the fields of a CATALOG entry
    (see the comment above CATALOG), and return the entry. cost is its relative render time, used
    only to start long renders first. Raises ValueError for a malformed or already-taken name
    (built-in or another module's) and for any field outside what the renderer accepts."""
    where = _LOADING[-1] if _LOADING else 'register_sound'

    def bad(message):
        return ValueError('%s: sound %r: %s' % (where, name, message))

    if not isinstance(name, str) or not SOUND_NAME.match(name):
        raise bad('names are letters and digits in underscore-separated words, starting with a capital')
    if name in CAT:
        raise bad('already defined in %s' % _SOUND_SOURCE.get(name, 'generate_audio.py'))
    if category not in CATEGORIES:
        raise bad('category must be one of %s' % ', '.join(CATEGORIES))
    if channels not in (1, 2):
        raise bad('channels must be 1 or 2')
    if not isinstance(loop, bool):
        raise bad('loop must be True or False')
    if not isinstance(variants, int) or isinstance(variants, bool) or not 1 <= variants <= 99:
        raise bad('variants must be a whole number from 1 to 99')
    if not (isinstance(loudness, tuple) and len(loudness) == 2 and loudness[0] in ('I', 'M', 'P')
            and isinstance(loudness[1], (int, float)) and not isinstance(loudness[1], bool)):
        raise bad("loudness must be ('I' | 'M' | 'P', number)")
    if not callable(fn):
        raise bad('needs a render function')
    if not isinstance(description, str) or not description.strip():
        raise bad('needs a description')
    if not isinstance(cost, (int, float)) or isinstance(cost, bool) or cost <= 0:
        raise bad('cost must be a positive number')
    entry = (name, category, channels, loop, variants, (loudness[0], float(loudness[1])), fn, description)
    CATALOG.append(entry)
    CAT[name] = entry
    COST[name] = cost
    _SOUND_SOURCE[name] = where
    return entry


def load_extensions(folder=EXTENSION_DIR):
    """Import every <folder>/*.py once, in file-name order (names starting with '_' are skipped), and
    return their names. An error in a module stops the tool: its sounds would otherwise drop out of
    the manifest without a word."""
    loaded = []
    if not os.path.isdir(folder):
        return loaded
    for fname in sorted(os.listdir(folder)):
        if not fname.endswith('.py') or fname.startswith('_'):
            continue
        stem = fname[:-3]
        modname = 'generate_audio_ext_%s_%08x' % (stem, zlib.crc32(os.path.abspath(folder).encode('utf-8')))
        if modname not in sys.modules:
            spec = importlib.util.spec_from_file_location(modname, os.path.join(folder, fname))
            module = importlib.util.module_from_spec(spec)
            sys.modules[modname] = module
            _LOADING.append(os.path.join(os.path.basename(folder), fname))
            try:
                spec.loader.exec_module(module)
            except BaseException:
                del sys.modules[modname]
                raise
            finally:
                _LOADING.pop()
        loaded.append(stem)
    return loaded


# -------------------------------------------------------------------------------------- mastering

def limiter(x, ceiling_db=CEILING_DB, circular=False, look=0.0015, hold=0.004):
    """Look-ahead true-peak limiter: gain from the 4x-oversampled peak envelope, spread with a
    min-filter (look-ahead + hold) and smoothed with a Hann window no wider than that, so the gain
    never exceeds the required value at any peak."""
    x2 = np.atleast_2d(x)
    pad = 64
    if circular:
        xp = np.concatenate([x2[:, -pad:], x2, x2[:, :pad]], axis=1)
    else:
        xp = np.pad(x2, ((0, 0), (pad, pad)))
    up = np.abs(signal.resample_poly(xp, 4, 1, axis=1)).max(axis=0)
    env = up[:len(up) // 4 * 4].reshape(-1, 4).max(axis=1)[pad:pad + x2.shape[1]]
    env = np.maximum(env, np.abs(x2).max(axis=0))
    g = np.minimum(1.0, dbg(ceiling_db) / np.maximum(env, 1e-12))
    w = 2 * ns(look) + ns(hold) + 1
    mode = 'wrap' if circular else 'nearest'
    gm = minimum_filter1d(g, w, mode=mode)
    k = np.hanning(ns(look) * 2 + 3)[1:-1]
    gs = convolve1d(gm, k / k.sum(), mode=mode)
    y = x2 * gs
    return y[0] if np.ndim(x) == 1 else y


def compress(x, reduce_db, ratio=3.0, win=0.02):
    """Smooth downward compressor (symmetric look-ahead): the gain follows a windowed peak
    envelope above a threshold set so the loudest part is reduced by about reduce_db."""
    x2 = np.atleast_2d(x)
    k = max(3, ns(win))
    env = convolve1d(maximum_filter1d(np.abs(x2).max(axis=0), k, mode='nearest'),
                     np.hanning(k + 2)[1:-1] / np.hanning(k + 2)[1:-1].sum(), mode='nearest')
    thr = float(env.max()) * dbg(-reduce_db / (1.0 - 1.0 / ratio))
    g = np.where(env > thr, (np.maximum(env, 1e-12) / thr) ** (1.0 / ratio - 1.0), 1.0)
    g = convolve1d(g, np.hanning(k + 2)[1:-1] / np.hanning(k + 2)[1:-1].sum(), mode='nearest')
    y = x2 * g
    return y[0] if np.ndim(x) == 1 else y


def master(x, loop, kind, target):
    """High-pass, DC removal, normalisation (integrated / momentary loudness, or true peak for
    impact-type sounds), true-peak limiting, one-shot trimming."""
    x = np.asarray(x, float)
    x = butter(x, 'hp', 22.0 if loop else 30.0, order=2, circular=loop)
    if loop:
        x = x - x.mean(axis=-1, keepdims=True)
    ceiling = dbg(CEILING_DB)
    if kind == 'P':
        # impact-type one-shot: peak normalisation; `target` dB of the peak go into the limiter
        x = x * (ceiling * dbg(target) / true_peak(x))
        if target > 0.0:
            x = limiter(x, CEILING_DB - 0.1)
        x = remove_dc_oneshot(trim(x))
        tp = true_peak(x)
        if tp > ceiling:
            x *= ceiling / tp
        return x, target, 0.0
    meas = (lambda y: integrated_loudness(y, SR)) if kind == 'I' else (lambda y: momentary_max(y, SR))
    comp = 0.0
    if not loop:
        # one-shots: if the target loudness would need more than ~3 dB of peak limiting, first
        # lower the peak-to-loudness ratio with the smooth compressor (like an SFX bus compressor)
        for _ in range(3):
            need = 20.0 * math.log10(true_peak(x) / ceiling) + target - meas(x)
            if need <= 3.0:
                break
            x = compress(x, need - 2.5)
            comp += need - 2.5
    x = x * dbg(target - meas(x))
    overshoot = max(0.0, 20.0 * math.log10(true_peak(x) / ceiling))
    for _ in range(8 if loop else 25):
        lv = meas(x)
        x = x * dbg(target - lv)
        if true_peak(x) > ceiling:
            x = limiter(x, CEILING_DB - 0.1, circular=loop)
        if abs(meas(x) - target) < 0.05 and true_peak(x) <= ceiling * 1.005:
            break
    if not loop:
        x = remove_dc_oneshot(trim(x))
    tp = true_peak(x)
    if tp > ceiling:
        x *= ceiling / tp
    return x, overshoot, comp


def trim(x):
    """Remove leading silence (keep 0.5 ms before the onset) and the decayed tail (below -68 dBFS),
    then fade the last 25 ms (already inaudible)."""
    env = np.abs(np.atleast_2d(x)).max(axis=0)
    peak = float(env.max())
    i0 = int(np.argmax(env >= peak * dbg(-50.0)))
    i0 = max(0, i0 - ns(0.0005))
    above = np.nonzero(env > dbg(-68.0))[0]
    i1 = min(len(env), (int(above[-1]) if len(above) else len(env)) + ns(0.03))
    y = x[..., i0:i1]
    return fade(y, fin=0.0005 if i0 > 0 else 0.0, fout=0.025)


def remove_dc_oneshot(x):
    """Remove the mean of a one-shot with a Hann-shaped (sub-audible) correction that is zero at
    both ends, so the onset and the silent tail stay untouched."""
    n = x.shape[-1]
    w = np.hanning(n + 2)[1:-1]
    return x - x.mean(axis=-1, keepdims=True) * (w / w.mean())


def tail(y, kind, wet, seed):
    """One-shot plus its full (untruncated) mono reverb tail."""
    w = reverb_mono(y, kind, seed)
    return np.pad(y, (0, len(w) - len(y))) + wet * w


class Ctx:
    def __init__(self, name, variant, seed):
        self.name = name
        self.v = variant
        self.seed = seed
        self.rng = rng_for(seed, name, variant)


def render(name, variant, seed):
    """Render one sound variant -> (float array (ch, n) or (n,), info)."""
    _, cat, ch, loop, nvar, (kind, target), fn, _ = CAT[name]
    raw = fn(Ctx(name, variant, seed))
    raw = np.asarray(raw, float)
    if ch == 1 and raw.ndim == 2:
        raw = raw.mean(axis=0)
    if ch == 2 and raw.ndim == 1:
        raw = to_stereo(raw)
    if loop and cat == 'Ambience':
        raw = best_rotation(raw)
    tail_db = None
    if not loop:
        env = np.abs(np.atleast_2d(raw)).max(axis=0)
        tail_db = 20 * math.log10(max(float(env[-ns(0.01):].max()) / max(float(env.max()), 1e-12), 1e-9))
    if not loop:
        raw = np.pad(raw, [(0, 0)] * (raw.ndim - 1) + [(0, ns(0.1))])     # room for the trim fade
    y, overshoot, comp = master(raw, loop, kind, target)
    return y, {'rawTailDb': tail_db, 'limitDb': overshoot, 'compDb': comp}


def file_name(name, variant, nvar):
    return '%s.wav' % name if nvar == 1 else '%s_%02d.wav' % (name, variant + 1)


def write_wav(path, x):
    pcm = np.clip(np.round(np.asarray(x) * 32767.0), -32768, 32767).astype(np.int16)
    wavfile.write(path, SR, pcm.T if pcm.ndim == 2 else pcm)


def build(name, variant, seed, out_root):
    t0 = time.time()
    _, cat, ch, loop, nvar, (kind, target), _, _ = CAT[name]
    y, info = render(name, variant, seed)
    folder = os.path.join(out_root, cat)
    os.makedirs(folder, exist_ok=True)
    fn = file_name(name, variant, nvar)
    write_wav(os.path.join(folder, fn), y)
    lv = integrated_loudness(y, SR) if kind == 'I' else momentary_max(y, SR)
    if kind == 'P':
        kind = 'M'                                     # reported as measured momentary max
    info.update({'file': '%s/%s' % (cat, fn), 'seconds': y.shape[-1] / SR, 'loudness': lv, 'kind': kind,
                 'truePeakDb': 20 * math.log10(true_peak(y)), 'time': time.time() - t0})
    return name, variant, info


def write_manifest(out_root):
    """Manifest from the files on disk (so --only runs keep a complete, truthful manifest)."""
    items = []
    for name, cat, ch, loop, nvar, _, _, desc in CATALOG:
        secs = []
        chans = ch
        for v in range(nvar):
            p = os.path.join(out_root, cat, file_name(name, v, nvar))
            if os.path.exists(p):
                rate, data = wavfile.read(p, mmap=True)
                secs.append(data.shape[0] / float(rate))
                chans = 1 if data.ndim == 1 else data.shape[1]
        if len(secs) != nvar:
            print('manifest: %s incomplete on disk (%d/%d files), skipped' % (name, len(secs), nvar))
            continue
        items.append({'name': name, 'category': cat, 'loop': loop, 'variants': nvar, 'channels': chans,
                      'seconds': round(max(secs), 3), 'description': desc})
    with open(os.path.join(out_root, 'manifest.json'), 'w', encoding='utf-8') as fh:
        json.dump(items, fh, indent=2)
        fh.write('\n')
    return len(items)


# --------------------------------------------------------------------------------------- selftest

def _alias_ratio_db(x, f0):
    """Energy outside the harmonic bins of f0 relative to the total (dB), Blackman-Harris window
    (sidelobes -92 dB), 1 s of signal."""
    n = len(x)
    spec = np.abs(np.fft.rfft(x * signal.windows.blackmanharris(n))) ** 2
    freqs = np.fft.rfftfreq(n, 1.0 / SR)
    harm = np.zeros_like(spec, bool)
    for k in range(1, int(NYQ // f0) + 1):
        harm |= np.abs(freqs - k * f0) <= 6.0
    return 10 * math.log10(spec[~harm].sum() / spec.sum())


def selftest(seed=1):
    ok = True

    def check(cond, msg):
        nonlocal ok
        print(('ok   ' if cond else 'FAIL ') + msg)
        ok &= bool(cond)

    n = SR
    for f0, limit in ((440.7, -58.0), (2793.3, -48.0)):
        naive = 2.0 * ((np.arange(n) * f0 / SR) % 1.0) - 1.0
        r_naive = _alias_ratio_db(naive, f0)
        r_blep = _alias_ratio_db(saw(f0, n), f0)
        check(r_blep < limit, 'saw @%.0f Hz: aliasing %.1f dB (naive saw %.1f dB, limit %.0f)'
              % (f0, r_blep, r_naive, limit))
        r_pulse = _alias_ratio_db(pulse(f0, n, 0.3), f0)
        check(r_pulse < limit + 3.0, 'pulse @%.0f Hz: aliasing %.1f dB' % (f0, r_pulse))
        r_add = _alias_ratio_db(additive(f0, n, [1.0 / k for k in range(1, 60)]), f0)
        check(r_add < -80.0, 'additive saw @%.0f Hz: aliasing %.1f dB' % (f0, r_add))
    sweep = saw(np.geomspace(100.0, 4000.0, n), n)
    hi = np.abs(np.fft.rfft(sweep[n // 2:] * np.hanning(n // 2)))
    check(np.isfinite(sweep).all() and hi.max() > 0, 'saw accepts per-sample frequency (sweep)')
    # periodic oscillators and noise wrap seamlessly
    m = ns(1.37)
    for label, sig in (('saw', saw(97.3, m, 0.2, periodic=True)), ('sine', sine(41.7, m, 0.0, periodic=True)),
                       ('noise', noise_band(rng_for(seed, 't'), m, 200, 2000)),
                       ('lfo', lfo(rng_for(seed, 'l'), m, 3.0, periodic=True))):
        _, ratio, _ = seam_metrics(sig[None, :], SR)
        check(ratio <= 2.0, 'periodic %s seam ratio %.2f' % (label, ratio))
    # a full circular loop render: wrapped event, circular filter and reverb
    rng = rng_for(seed, 'loop')
    L = ns(3.0)
    tr = Track(L, circular=True)
    tr.add(to_stereo(saw(110.0, L, 0.0, True)) * 0.2)
    tr.add(bell(rng, 440.0, 1.5, 1.2), 2.4, 0.5)                    # straddles the wrap point
    y = butter(tr.buf, 'lp', 2000.0, circular=True) + 0.4 * reverb(tr.buf, 'hall', seed, circular=True)
    _, ratio, ht = seam_metrics(y, SR)
    check(ratio <= 2.0 and abs(ht) < 2.0, 'circular loop render: seam ratio %.2f, head/tail %+.2f dB' % (ratio, ht))
    lin = Track(L)
    lin.add(to_stereo(saw(110.0, L, 0.0, True)) * 0.2)
    lin.add(bell(rng, 440.0, 1.5, 1.2), 2.4, 0.5)
    _, bad, _ = seam_metrics(butter(fit(lin.buf, L), 'lp', 2000.0), SR)
    check(bad > 2.0, 'non-circular render is detected as a seam (ratio %.1f)' % bad)
    # modal synthesis: decay time and band limit
    md = modal(SR, [(1000.0, 1.0, 0.5), (30000.0, 1.0, 0.5)])
    e1 = np.abs(md[ns(0.1):ns(0.11)]).max()
    e2 = np.abs(md[ns(0.35):ns(0.36)]).max()
    t60 = 0.25 * 60.0 / (20 * math.log10(e1 / e2))
    check(abs(t60 - 0.5) < 0.05, 'modal partial t60 %.3f s (expect 0.5), ultrasonic mode dropped' % t60)
    # reverb decay (Schroeder backward integration of the 'hall' IR)
    ir = get_ir('hall', seed)[0]
    edc = np.cumsum((ir ** 2)[::-1])[::-1]
    edc_db = 10 * np.log10(edc / edc[0])
    i5, i35 = int(np.argmax(edc_db < -5)), int(np.argmax(edc_db < -35))
    t60r = 2.0 * (i35 - i5) / SR
    check(1.8 < t60r < 4.0, "'hall' IR T30-based T60 %.2f s" % t60r)
    irs = get_ir('hall', seed)
    corr = float(np.corrcoef(irs[0], irs[1])[0, 1])
    check(abs(corr) < 0.5, "'hall' IR L/R correlation %.2f (decorrelated)" % corr)
    # limiter
    spiky = rng_for(seed, 'lim').standard_normal(SR) * 0.1
    spiky[::4000] = 1.4
    lim = limiter(spiky, -1.5)
    check(20 * math.log10(true_peak(lim)) <= -1.4, 'limiter true peak %.2f dBTP' % (20 * math.log10(true_peak(lim))))
    # mastering targets and determinism
    a, _ = render('UI_Click', 0, seed)
    b, _ = render('UI_Click', 0, seed)
    c2, _ = render('UI_Click', 0, seed + 1)
    check(np.array_equal(a, b) and not np.array_equal(a, c2), 'render is deterministic per seed')
    tp_a = 20 * math.log10(true_peak(a))
    check(abs(tp_a - CEILING_DB) < 0.15, 'UI_Click (impact) peak-normalised to %.2f dBTP' % tp_a)
    conf, _ = render('UI_Confirm', 0, seed)
    check(abs(momentary_max(conf, SR) - CAT['UI_Confirm'][5][1]) < 0.2,
          'UI_Confirm loudness-normalised to %.2f LUFS' % momentary_max(conf, SR))
    _selftest_extensions(check, seed)
    print('SELFTEST', 'PASS' if ok else 'FAIL')
    return ok


def _selftest_extensions(check, seed):
    """The per-continent modules: built-in sounds first, every extra name unique, a taken or
    malformed entry refused, and a module in a scratch folder registers a sound that renders."""
    extra = [e[0] for e in CATALOG[BUILTIN_SOUNDS:]]
    check(len(CAT) == len(CATALOG) and all(CAT[e[0]] is e for e in CATALOG),
          'sound modules: %s; %d built-in sound(s), %d extra' % (', '.join(EXTENSIONS) or 'none', BUILTIN_SOUNDS, len(extra)))
    refused = 0
    for args in ((CATALOG[0][0], 'UI', 1, False, 1, ('P', 2.0), ui_click, 'taken'),
                 ('UI_Odd', 'Voice', 1, False, 1, ('P', 2.0), ui_click, 'unknown category'),
                 ('UI_Odd', 'UI', 1, False, 0, ('P', 2.0), ui_click, 'no variants')):
        try:
            register_sound(*args)
        except ValueError:
            refused += 1
    check(refused == 3 and 'UI_Odd' not in CAT, 'register_sound refuses a taken name and bad fields (%d of 3)' % refused)
    before = len(CATALOG)
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, 'zz_selftest.py'), 'w', encoding='utf-8') as fh:
            fh.write('from generate_audio import register_sound, ui_click\n'
                     "register_sound('UI_SelftestModule', 'UI', 1, False, 1, ('P', 2.0), ui_click, 'selftest')\n")
        try:
            loaded = load_extensions(tmp)
            y, _ = render('UI_SelftestModule', 0, seed)
            check(loaded == ['zz_selftest'] and CATALOG[-1][0] == 'UI_SelftestModule' and y.size > 0
                  and abs(20 * math.log10(true_peak(y)) - CEILING_DB) < 0.15,
                  'a module sound loads and renders (%s, %.2f s)' % (loaded, y.shape[-1] / SR))
        finally:
            for entry in CATALOG[before:]:
                CAT.pop(entry[0], None)
                COST.pop(entry[0], None)
                _SOUND_SOURCE.pop(entry[0], None)
            del CATALOG[before:]
            for key in [k for k in sys.modules if k.startswith('generate_audio_ext_zz_selftest_')]:
                del sys.modules[key]


# ------------------------------------------------------------------------------------------- main

COST = {'Music_Explore': 100, 'Music_Combat': 90, 'Music_Boss': 90, 'Amb_Barrow': 40, 'Amb_Forest': 40,
        'Amb_Wind': 30, 'Amb_Village': 30, 'Stinger_Victory': 10}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', default=None, help='output root (default: %s)' % default_root())
    ap.add_argument('--only', default='', help='comma-separated sound names')
    ap.add_argument('--jobs', type=int, default=min(8, os.cpu_count() or 1), help='parallel processes')
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--selftest', action='store_true')
    args = ap.parse_args(argv)
    if args.selftest:
        return 0 if selftest(args.seed) else 1
    out = args.out or default_root()
    names = [e[0] for e in CATALOG]
    if args.only:
        want = [s.strip() for s in args.only.split(',') if s.strip()]
        bad = [w for w in want if w not in CAT]
        if bad:
            ap.error('unknown sound(s): %s' % ', '.join(bad))
        names = want
    todo = [(n, v) for n in names for v in range(CAT[n][4])]
    todo.sort(key=lambda nv: -COST.get(nv[0], 1))
    os.makedirs(out, exist_ok=True)
    t0 = time.time()
    done = 0
    if args.jobs > 1 and len(todo) > 1:
        with ProcessPoolExecutor(max_workers=args.jobs) as ex:
            futs = [ex.submit(build, n, v, args.seed, out) for n, v in todo]
            for f in as_completed(futs):
                _report(*f.result())
                done += 1
    else:
        for n, v in todo:
            _report(*build(n, v, args.seed, out))
            done += 1
    count = write_manifest(out)
    print('done: %d file(s) in %.1fs, manifest lists %d sound(s) -> %s' % (done, time.time() - t0, count, out))
    return 0


def _report(name, variant, info):
    warn = ''
    if info.get('rawTailDb') is not None and info['rawTailDb'] > -55.0:
        warn = '  WARNING raw render still at %.0f dB at its end (lengthen buffer)' % info['rawTailDb']
    print('%-28s %6.2fs  %s %6.1f LUFS  TP %5.1f dBTP  comp %4.1f  limit %4.1f dB  %5.1fs%s' % (
        info['file'], info['seconds'], info['kind'], info['loudness'], info['truePeakDb'], info['compDb'],
        info['limitDb'], info['time'], warn), flush=True)


# Last, once every name above exists for the modules to import (workers load them too).
EXTENSIONS = load_extensions()


if __name__ == '__main__':
    sys.exit(main())
