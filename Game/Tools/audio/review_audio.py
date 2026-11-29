#!/usr/bin/env python3
"""Objective review of the generated Shadow Gods audio (nobody has to listen to check it).

Usage:
  python3 review_audio.py [folder] [--out <dir>] [--no-sheets]
  python3 review_audio.py --selftest

The folder defaults to the generator's output root ($SHADOWGODS_ART_ROOT/Source/Audio, else
J:/ShadowGodsArt/Source/Audio, /mnt/j/... outside Windows). Every *.wav below it is measured;
the category is the first sub-folder (Music, Ambience, SFX, UI) and the loop flag comes from
manifest.json (fallback: Music_*/Amb_*/Loop_* loop, everything else is a one-shot).

Writes into <folder>/_review (or --out):
  metrics.json        one object per file: all measurements plus a PASS/FAIL/INFO per check
  metrics.md          the same as a table (one row per file) with a summary on top
  sheet_<cat>.png     contact sheet per category: per file a waveform, a log-frequency
                      spectrogram (colour range: the file's own maximum down 75 dB) and an inset
                      (first 30 ms of a one-shot / +-20 ms around the wrap point of a loop),
                      labelled with the key metrics. Categories with more
                      than 24 files continue on sheet_<cat>_2.png, sheet_<cat>_3.png, ...
Exit code 1 if any check FAILs.

Checks (per file):
  peak        sample peak <= -1.0 dBFS and true peak (4x oversampled) <= -1.0 dBTP
  dc          |DC offset| < 0.001 on every channel
  loudness    files >= 3 s: integrated loudness (ITU-R BS.1770-4: K-weighting, 400 ms blocks with
              75 % overlap, -70 LUFS absolute gate, -10 LU relative gate) within +-1.5 LU of the
              category target (stingers: reported only). Shorter files: momentary-max loudness
              (400 ms window, signal surrounded by silence) inside the SFX window (UI: UI window).
              Mono files are measured as one channel (G = 1), as BS.1770 defines.
  seam        loops: |x[0] - x[-1]| per channel <= 2 x the 99th percentile of the adjacent-sample
              differences within +-100 ms of the wrap point, and RMS(last 100 ms) vs
              RMS(first 100 ms) within 2 dB
  onset/tail  one-shots: leading silence (time until |x| first reaches peak - 30 dB) < 10 ms
              (stingers < 50 ms) and the peak of the last 10 ms below -60 dBFS
  stereo      stereo files: Pearson correlation of L and R > 0.2
  spectrum    spectral centroid, % of energy below 40 Hz (FAIL above 35 % on non-music: mud) and
              above 12 kHz (FAIL above 25 % on non-UI: harsh)
"""
import argparse
import json
import math
import os
import sys

import numpy as np
from scipy import signal
from scipy.io import wavfile

# Loudness targets (LUFS). Integrated targets apply to files >= 3 s, windows to shorter files.
TARGET_TOL = 1.5
INTEGRATED_TARGETS = {'Music_Explore': -23.0, 'Music_Combat': -19.0, 'Music_Boss': -18.0,
                      'Loop_Fire': -26.0}
AMBIENCE_TARGET = -28.0
STINGER_RANGE = (-18.0, -16.0)
SFX_WINDOW = (-24.0, -8.0)
UI_WINDOW = (-26.0, -12.0)
CATEGORIES = ('Music', 'Ambience', 'SFX', 'UI')
SHEET_PAGE = 24


def default_root():
    root = os.environ.get('SHADOWGODS_ART_ROOT', '').strip()
    if root:
        if os.name != 'nt' and len(root) > 2 and root[1] == ':' and root[0].isalpha():
            root = '/mnt/%s/%s' % (root[0].lower(), root[3:].replace('\\', '/'))
        return os.path.join(root, 'Source', 'Audio')
    return 'J:/ShadowGodsArt/Source/Audio' if os.name == 'nt' else '/mnt/j/ShadowGodsArt/Source/Audio'


# ------------------------------------------------------------------------------ ITU-R BS.1770-4

def k_weighting(fs):
    """The two K-weighting biquads (pre-filter shelf, RLB high-pass) for sample rate fs.

    Derived from the analog prototypes of the BS.1770 filters; at 48 kHz they reproduce the
    coefficient tables printed in the recommendation (checked by --selftest)."""
    f0, gain_db, q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    k = math.tan(math.pi * f0 / fs)
    vh = 10.0 ** (gain_db / 20.0)
    vb = vh ** 0.4996667741545416
    a0 = 1.0 + k / q + k * k
    b1 = np.array([(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0])
    a1 = np.array([1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0])
    f0, q = 38.13547087602444, 0.5003270373238773
    k = math.tan(math.pi * f0 / fs)
    a0 = 1.0 + k / q + k * k
    b2 = np.array([1.0, -2.0, 1.0])
    a2 = np.array([1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0])
    return (b1, a1), (b2, a2)


def _as_channels(x):
    x = np.asarray(x, np.float64)
    return x[None, :] if x.ndim == 1 else x


def _kw_power(x, fs):
    """K-weighted signal power summed over channels (all channel weights G = 1), per sample."""
    x = _as_channels(x)
    (b1, a1), (b2, a2) = k_weighting(fs)
    y = signal.lfilter(b2, a2, signal.lfilter(b1, a1, x, axis=-1), axis=-1)
    return (y * y).sum(axis=0)


def _window_means(p, win, hop):
    """Mean of p over windows of `win` samples taken every `hop` samples (start 0)."""
    if len(p) < win:
        return np.zeros(0)
    c = np.concatenate(([0.0], np.cumsum(p)))
    starts = np.arange(0, len(p) - win + 1, hop)
    return (c[starts + win] - c[starts]) / win


def _lufs(z):
    return -0.691 + 10.0 * np.log10(np.maximum(z, 1e-20))


def integrated_loudness(x, fs):
    """BS.1770-4 gated integrated loudness in LUFS (-inf-like -120 for silence)."""
    p = _kw_power(x, fs)
    win = int(round(0.4 * fs))
    z = _window_means(p, win, int(round(0.1 * fs)))
    if len(z) == 0:
        return -120.0
    l = _lufs(z)
    z = z[l > -70.0]
    if len(z) == 0:
        return -120.0
    gamma_r = _lufs(z.mean()) - 10.0
    z2 = z[_lufs(z) > gamma_r]
    return float(_lufs(z2.mean())) if len(z2) else -120.0


def momentary_max(x, fs, hop_s=0.005):
    """Maximum momentary loudness (400 ms rectangular window), signal surrounded by silence."""
    x = _as_channels(x)
    pad = np.zeros((x.shape[0], int(round(0.4 * fs))))
    p = _kw_power(np.concatenate([pad, x, pad], axis=1), fs)
    z = _window_means(p, int(round(0.4 * fs)), max(1, int(round(hop_s * fs))))
    return float(_lufs(z.max())) if len(z) else -120.0


def true_peak(x, oversample=4):
    """Peak of the 4x oversampled signal (linear)."""
    x = _as_channels(x)
    y = signal.resample_poly(x, oversample, 1, axis=-1)
    return float(max(np.abs(y).max(), np.abs(x).max()))


def db(v):
    return 20.0 * math.log10(max(float(v), 1e-12))


# ----------------------------------------------------------------------------------- measuring

def read_wav(path):
    fs, data = wavfile.read(path)
    if data.dtype == np.int16:
        x = data.astype(np.float64) / 32768.0
    elif data.dtype == np.int32:
        x = data.astype(np.float64) / 2147483648.0
    elif data.dtype == np.uint8:
        x = (data.astype(np.float64) - 128.0) / 128.0
    else:
        x = data.astype(np.float64)
    x = x.T if x.ndim == 2 else x[None, :]
    return fs, x


def seam_metrics(x, fs):
    """Wrap-point continuity of a loop: jump ratio and head/tail RMS difference (dB)."""
    w = int(round(0.1 * fs))
    ratios, jumps = [], []
    for ch in x:
        around = np.concatenate([ch[-w:], ch[:w]])
        d = np.abs(np.diff(around))
        d = np.delete(d, w - 1)                     # the wrap itself is not part of "typical"
        typical = float(np.percentile(d, 99))
        jump = abs(float(ch[0] - ch[-1]))
        jumps.append(jump)
        ratios.append(jump / max(typical, 1e-7) if jump > 3e-5 else 0.0)
    head = math.sqrt(float(np.mean(x[:, :w] ** 2)) + 1e-20)
    tail = math.sqrt(float(np.mean(x[:, -w:] ** 2)) + 1e-20)
    return max(jumps), max(ratios), 20.0 * math.log10(tail / head)


def spectrum_metrics(x, fs):
    mono = x.mean(axis=0)
    nper = min(len(mono), 16384)
    f, pxx = signal.welch(mono, fs, nperseg=nper, noverlap=nper // 2, detrend=False)
    total = float(pxx.sum()) + 1e-30
    centroid = float((f * pxx).sum() / total)
    return centroid, 100.0 * float(pxx[f < 40.0].sum()) / total, 100.0 * float(pxx[f > 12000.0].sum()) / total


def loudness_rule(name, category, seconds):
    """(kind, lo, hi, enforce): kind 'I' integrated or 'M' momentary max."""
    if seconds >= 3.0:
        if name in INTEGRATED_TARGETS:
            t = INTEGRATED_TARGETS[name]
            return 'I', t - TARGET_TOL, t + TARGET_TOL, True
        if name.startswith('Amb_'):
            return 'I', AMBIENCE_TARGET - TARGET_TOL, AMBIENCE_TARGET + TARGET_TOL, True
        if name.startswith('Stinger_'):
            return 'I', STINGER_RANGE[0], STINGER_RANGE[1], False
        return 'I', None, None, False
    lo, hi = UI_WINDOW if category == 'UI' else SFX_WINDOW
    return 'M', lo, hi, True


def measure(path, rel, category, loop, name):
    fs, x = read_wav(path)
    nch, n = x.shape
    sec = n / float(fs)
    m = {'file': rel.replace('\\', '/'), 'name': name, 'category': category, 'channels': nch,
         'sampleRate': fs, 'seconds': round(sec, 4), 'loop': bool(loop)}
    checks = {}
    peak = float(np.abs(x).max())
    tp = true_peak(x)
    m['samplePeakDb'] = round(db(peak), 2)
    m['truePeakDb'] = round(db(tp), 2)
    checks['peak'] = 'PASS' if (m['samplePeakDb'] <= -1.0 and m['truePeakDb'] <= -1.0) else 'FAIL'
    dc = float(np.abs(x.mean(axis=1)).max())
    m['dcOffset'] = round(dc, 6)
    checks['dc'] = 'PASS' if dc < 0.001 else 'FAIL'

    m['momentaryMaxLufs'] = round(momentary_max(x, fs), 2)
    m['integratedLufs'] = round(integrated_loudness(x, fs), 2) if sec >= 3.0 else None
    kind, lo, hi, enforce = loudness_rule(name, category, sec)
    val = m['integratedLufs'] if kind == 'I' else m['momentaryMaxLufs']
    m['loudnessKind'] = 'integrated' if kind == 'I' else 'momentaryMax'
    m['loudness'] = val
    m['loudnessTarget'] = None if lo is None else [lo, hi]
    if lo is None or not enforce:
        checks['loudness'] = 'INFO'
    else:
        checks['loudness'] = 'PASS' if lo <= val <= hi else 'FAIL'

    if loop:
        jump, ratio, ht = seam_metrics(x, fs)
        m['seamJump'] = round(jump, 6)
        m['seamRatio'] = round(ratio, 3)
        m['headTailDb'] = round(ht, 2)
        checks['seam'] = 'PASS' if (ratio <= 2.0 and abs(ht) <= 2.0) else 'FAIL'
    else:
        env = np.abs(x).max(axis=0)
        idx = int(np.argmax(env >= peak * 10.0 ** (-30.0 / 20.0)))
        m['leadMs'] = round(1000.0 * idx / fs, 2)
        tail = env[-int(round(0.01 * fs)):]
        m['tailDb'] = round(db(tail.max()), 1)
        lead_max = 50.0 if name.startswith('Stinger_') else 10.0
        checks['onset'] = 'PASS' if m['leadMs'] < lead_max else 'FAIL'
        checks['tail'] = 'PASS' if m['tailDb'] < -60.0 else 'FAIL'

    if nch == 2:
        l, r = x[0] - x[0].mean(), x[1] - x[1].mean()
        den = math.sqrt(float((l * l).sum()) * float((r * r).sum())) + 1e-20
        m['lrCorrelation'] = round(float((l * r).sum()) / den, 3)
        checks['stereo'] = 'PASS' if m['lrCorrelation'] > 0.2 else 'FAIL'
    else:
        m['lrCorrelation'] = None

    cen, lo40, hi12 = spectrum_metrics(x, fs)
    m['centroidHz'] = round(cen, 1)
    m['below40Pct'] = round(lo40, 2)
    m['above12kPct'] = round(hi12, 2)
    mud = category != 'Music' and lo40 > 35.0
    harsh = category != 'UI' and hi12 > 25.0
    checks['spectrum'] = 'FAIL' if (mud or harsh) else 'PASS'
    m['checks'] = checks
    m['result'] = 'FAIL' if 'FAIL' in checks.values() else 'PASS'
    return m, x, fs


# ------------------------------------------------------------------------------------- sheets

def _spectrogram_image(x, fs, cols=420, rows=110, fmin=20.0):
    mono = x.mean(axis=0)
    n = len(mono)
    nper = 2048 if n > 4 * 48000 else 1024
    hop = max(64, (n - nper) // cols) if n > nper else 64
    if n < nper:
        mono = np.concatenate([mono, np.zeros(nper - n)])
    f, t, z = signal.stft(mono, fs, window='hann', nperseg=nper, noverlap=max(0, nper - hop),
                          boundary=None, padded=False)
    mag = np.abs(z) * 2.0 / (0.5 * nper)               # ~1.0 for a full-scale sine
    dbm = 20.0 * np.log10(np.maximum(mag, 1e-7))
    logf = np.geomspace(fmin, fs / 2.0, rows)
    img = np.empty((rows, dbm.shape[1]))
    for j in range(dbm.shape[1]):
        img[:, j] = np.interp(logf, f, dbm[:, j])
    return img, (t[0] if len(t) else 0.0, t[-1] if len(t) else n / fs)


def _envelope(ch, cols):
    n = len(ch)
    edges = np.linspace(0, n, cols + 1).astype(int)
    lo = np.array([ch[a:max(b, a + 1)].min() for a, b in zip(edges[:-1], edges[1:])])
    hi = np.array([ch[a:max(b, a + 1)].max() for a, b in zip(edges[:-1], edges[1:])])
    return lo, hi


def _label(m):
    loud = m['loudness']
    kind = 'I' if m['loudnessKind'] == 'integrated' else 'Mmax'
    s = '%s  %.2fs %s  %s %.1f LUFS  TP %.1f' % (m['name'] if m.get('variantOf') is None else m['stem'],
                                                   m['seconds'], 'st' if m['channels'] == 2 else 'mono',
                                                   kind, loud if loud is not None else float('nan'), m['truePeakDb'])
    if m['loop']:
        s += '  seam %.2f/%+.1fdB' % (m['seamRatio'], m['headTailDb'])
    else:
        s += '  lead %.1fms' % m['leadMs']
    if m['channels'] == 2:
        s += '  corr %.2f' % m['lrCorrelation']
    fails = [k for k, v in m['checks'].items() if v == 'FAIL']
    s += '  ' + ('FAIL: ' + ','.join(fails) if fails else 'PASS')
    return s, bool(fails)


def make_sheets(entries, out_dir):
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    from matplotlib import gridspec
    paths = []
    for cat in CATEGORIES + tuple(sorted({e[0]['category'] for e in entries} - set(CATEGORIES))):
        items = [e for e in entries if e[0]['category'] == cat]
        if not items:
            continue
        pages = [items[i:i + SHEET_PAGE] for i in range(0, len(items), SHEET_PAGE)]
        for pi, page in enumerate(pages):
            ncols = 3 if len(page) > 4 else 2
            nrows = (len(page) + ncols - 1) // ncols
            height = 2.45 * nrows + 0.25
            fig = plt.figure(figsize=(6.2 * ncols, height), dpi=100, facecolor='#141414')
            outer = gridspec.GridSpec(nrows, ncols, figure=fig, left=0.02, right=0.99, top=1.0 - 0.3 / height,
                                      bottom=0.25 / height, wspace=0.08, hspace=0.32)
            for k, (m, x, fs) in enumerate(page):
                cell = gridspec.GridSpecFromSubplotSpec(2, 2, subplot_spec=outer[k // ncols, k % ncols],
                                                        height_ratios=[1.0, 1.6], width_ratios=[4.0, 1.0],
                                                        hspace=0.06, wspace=0.04)
                axw = fig.add_subplot(cell[0, 0])
                axi = fig.add_subplot(cell[0, 1])
                axs = fig.add_subplot(cell[1, :])
                for ax in (axw, axi, axs):
                    ax.set_facecolor('#0b0b0b')
                    for sp in ax.spines.values():
                        sp.set_color('#444444')
                    ax.tick_params(colors='#888888', labelsize=6, length=2)
                cols = 600
                tt = np.linspace(0, m['seconds'], cols)
                for ci, col in zip(range(x.shape[0]), ('#7fb3ff', '#ffb070')):
                    lo, hi = _envelope(x[ci], cols)
                    axw.fill_between(tt, lo, hi, color=col, alpha=0.55 if x.shape[0] == 2 else 0.8, lw=0)
                axw.axhline(10 ** (-1 / 20), color='#aa3333', lw=0.5)
                axw.axhline(-10 ** (-1 / 20), color='#aa3333', lw=0.5)
                axw.set_ylim(-1.02, 1.02)
                axw.set_xlim(0, m['seconds'])
                axw.set_xticks([])
                axw.set_yticks([-1, 0, 1])
                text, failed = _label(m)
                axw.set_title(text, fontsize=7, color='#ff6060' if failed else '#dddddd', loc='left', pad=2)
                # inset: first 30 ms (one-shot) or +-20 ms around the wrap (loop)
                if m['loop']:
                    w = int(0.02 * fs)
                    seg = np.concatenate([x[:, -w:], x[:, :w]], axis=1)
                    ti = (np.arange(seg.shape[1]) - w) * 1000.0 / fs
                    axi.axvline(0, color='#aa3333', lw=0.6)
                    axi.set_title('wrap +-20ms', fontsize=6, color='#999999', pad=2)
                else:
                    w = int(0.03 * fs)
                    seg = x[:, :w]
                    ti = np.arange(seg.shape[1]) * 1000.0 / fs
                    axi.set_title('first 30ms', fontsize=6, color='#999999', pad=2)
                amp = max(float(np.abs(seg).max()), 1e-4)
                for ci, col in zip(range(seg.shape[0]), ('#7fb3ff', '#ffb070')):
                    axi.plot(ti, seg[ci], color=col, lw=0.5)
                axi.set_ylim(-amp * 1.1, amp * 1.1)
                axi.set_yticks([])
                axi.set_xticks([])
                img, (t0, t1) = _spectrogram_image(x, fs)
                top = float(np.percentile(img, 99.8)) + 3.0          # colour range relative to the file
                axs.imshow(img, origin='lower', aspect='auto', cmap='magma', vmin=top - 75.0, vmax=top,
                           extent=(0, m['seconds'], 0, img.shape[0]), interpolation='nearest')
                rows = img.shape[0]
                lf = np.log(20.0), np.log(fs / 2.0)
                ticks = [100, 1000, 10000]
                axs.set_yticks([(math.log(f) - lf[0]) / (lf[1] - lf[0]) * rows for f in ticks])
                axs.set_yticklabels(['100', '1k', '10k'])
                axs.tick_params(axis='x', labelsize=6)
            fig.patch.set_facecolor('#141414')
            suffix = '' if pi == 0 else '_%d' % (pi + 1)
            p = os.path.join(out_dir, 'sheet_%s%s.png' % (cat, suffix))
            fig.savefig(p, facecolor=fig.get_facecolor())
            plt.close(fig)
            paths.append(p)
    return paths


# ------------------------------------------------------------------------------------- report

def load_manifest(root):
    p = os.path.join(root, 'manifest.json')
    if not os.path.exists(p):
        return {}
    with open(p, encoding='utf-8') as fh:
        data = json.load(fh)
    items = data if isinstance(data, list) else data.get('sounds', [])
    return {d['name']: d for d in items}


def write_markdown(path, metrics, root):
    npass = sum(1 for m in metrics if m['result'] == 'PASS')
    lines = ['# Shadow Gods audio review', '',
             'Folder: `%s`  ' % root,
             'Files: %d, PASS %d, FAIL %d' % (len(metrics), npass, len(metrics) - npass), '',
             'Loudness: `I` = integrated (BS.1770-4, gated), `M` = momentary max (400 ms). '
             'Seam = jump ratio / RMS last-vs-first 100 ms. Lead = leading silence (to peak - 30 dB). '
             'Tail = peak of the last 10 ms.', '',
             '| File | Ch | Sec | Peak dBFS | TP dBTP | DC | Loudness LUFS | Target | Seam | Lead ms | '
             'Tail dB | Corr | Centroid Hz | <40Hz % | >12k % | Result |',
             '|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|']
    for m in metrics:
        tgt = '-' if m['loudnessTarget'] is None else '%.1f..%.1f%s' % (
            m['loudnessTarget'][0], m['loudnessTarget'][1], '' if m['checks']['loudness'] != 'INFO' else ' (info)')
        seam = '%.2f / %+.1f' % (m['seamRatio'], m['headTailDb']) if m['loop'] else '-'
        fails = [k for k, v in m['checks'].items() if v == 'FAIL']
        lines.append('| %s | %d | %.2f | %.1f | %.1f | %.5f | %s %.1f | %s | %s | %s | %s | %s | %.0f | %.1f | %.1f | %s |' % (
            m['file'], m['channels'], m['seconds'], m['samplePeakDb'], m['truePeakDb'], m['dcOffset'],
            'I' if m['loudnessKind'] == 'integrated' else 'M', m['loudness'], tgt, seam,
            '-' if m['loop'] else '%.1f' % m['leadMs'], '-' if m['loop'] else '%.0f' % m['tailDb'],
            '-' if m['lrCorrelation'] is None else '%.2f' % m['lrCorrelation'],
            m['centroidHz'], m['below40Pct'], m['above12kPct'],
            'PASS' if not fails else 'FAIL (%s)' % ', '.join(fails)))
    with open(path, 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(lines) + '\n')


def review(root, out_dir, sheets=True):
    manifest = load_manifest(root)
    files = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if not d.startswith('_'))
        for fn in sorted(filenames):
            if fn.lower().endswith('.wav'):
                files.append(os.path.join(dirpath, fn))
    if not files:
        print('no .wav files under', root)
        return 1
    os.makedirs(out_dir, exist_ok=True)
    order = {c: i for i, c in enumerate(CATEGORIES)}
    entries = []
    for p in files:
        rel = os.path.relpath(p, root)
        parts = rel.replace('\\', '/').split('/')
        category = parts[0] if len(parts) > 1 else 'Other'
        stem = os.path.splitext(parts[-1])[0]
        base = stem
        if len(stem) > 3 and stem[-3] == '_' and stem[-2:].isdigit() and stem[:-3] in manifest:
            base = stem[:-3]
        info = manifest.get(base)
        loop = bool(info['loop']) if info else base.startswith(('Music_', 'Amb_', 'Loop_'))
        m, x, fs = measure(p, rel, category, loop, base)
        m['stem'] = stem
        m['variantOf'] = base if base != stem else None
        entries.append((m, x, fs))
    entries.sort(key=lambda e: (order.get(e[0]['category'], 99), e[0]['file']))
    metrics = [e[0] for e in entries]
    with open(os.path.join(out_dir, 'metrics.json'), 'w', encoding='utf-8') as fh:
        json.dump(metrics, fh, indent=1)
        fh.write('\n')
    write_markdown(os.path.join(out_dir, 'metrics.md'), metrics, root)
    if sheets:
        for p in make_sheets(entries, out_dir):
            print('sheet:', p)
    nfail = 0
    for m in metrics:
        fails = [k for k, v in m['checks'].items() if v == 'FAIL']
        nfail += bool(fails)
        print('%-28s %-4s %6.2fs  %s %6.1f LUFS  TP %6.1f  %s' % (
            m['stem'], 'st' if m['channels'] == 2 else 'mono', m['seconds'],
            'I' if m['loudnessKind'] == 'integrated' else 'M', m['loudness'], m['truePeakDb'],
            'PASS' if not fails else 'FAIL ' + ','.join(fails)))
    print('%d file(s): %d PASS, %d FAIL  -> %s' % (len(metrics), len(metrics) - nfail, nfail, out_dir))
    return 1 if nfail else 0


def selftest():
    ok = True
    fs = 48000
    (b1, a1), (b2, a2) = k_weighting(fs)
    ref_b1 = [1.53512485958697, -2.69169618940638, 1.19839281085285]
    ref_a1 = [1.0, -1.69065929318241, 0.73248077421585]
    ref_a2 = [1.0, -1.99004745483398, 0.99007225036621]
    err = max(np.abs(b1 - ref_b1).max(), np.abs(a1 - ref_a1).max(), np.abs(a2 - ref_a2).max())
    print('K-weighting coefficient error vs BS.1770 table: %.2e' % err)
    ok &= err < 1e-6
    t = np.arange(10 * fs) / fs
    s = np.sin(2 * np.pi * 997.0 * t)
    lone = integrated_loudness(np.stack([s, np.zeros_like(s)]), fs)
    both = integrated_loudness(np.stack([s, s]) * 10 ** (-20 / 20), fs)
    print('997 Hz 0 dBFS sine, left only: %.2f LUFS (expect -3.01)' % lone)
    print('997 Hz -20 dBFS sine, both channels: %.2f LUFS (expect -20.0)' % both)
    ok &= abs(lone + 3.01) < 0.05 and abs(both + 20.0) < 0.05
    gated = integrated_loudness(np.stack([np.concatenate([s[:5 * fs] * 0.1, np.zeros(5 * fs)])] * 2), fs)
    # 47 full blocks + 3 partial blocks (3/4, 1/2, 1/4 tone) pass the gates: 10*log10(48.5/50)
    print('5 s tone + 5 s silence: %.2f LUFS (gates drop the silence, expect -20.13)' % gated)
    ok &= abs(gated + 20.132) < 0.02
    tp = true_peak(np.sin(2 * np.pi * (fs / 4) * np.arange(4800) / fs + np.pi / 4))
    print('fs/4 sine sampled at 45 degrees: sample peak 0.707, true peak %.3f (expect ~1.0)' % tp)
    ok &= tp > 0.97
    print('SELFTEST', 'PASS' if ok else 'FAIL')
    return ok


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('folder', nargs='?', default=None, help='audio root (default: generator output root)')
    ap.add_argument('--out', default=None, help='report folder (default <folder>/_review)')
    ap.add_argument('--no-sheets', action='store_true', help='skip the contact sheets')
    ap.add_argument('--selftest', action='store_true')
    args = ap.parse_args(argv)
    if args.selftest:
        return 0 if selftest() else 1
    root = args.folder or default_root()
    return review(root, args.out or os.path.join(root, '_review'), sheets=not args.no_sheets)


if __name__ == '__main__':
    sys.exit(main())
