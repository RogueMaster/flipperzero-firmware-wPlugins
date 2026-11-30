# Sound for the promo: the narration (build/vo-*.wav) placed on the timeline, plus effects
# synthesized here (no recordings, no music): button clicks, PTT clicks, a data warble while
# something transmits, chimes, terminal typing, reflector pings, and "73" in CW at the end.
# Cue times mirror promo.html (same scene-relative offsets). Writes build/mix.wav (24 kHz mono).
#   python art/video/audio.py   (needs numpy)
import json, os, wave
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, 'build')
SR = 24000
TL = json.load(open(os.path.join(BUILD, 'timeline.json')))
S = {s['id']: s for s in TL['scenes']}
at = lambda sid, u: S[sid]['start'] + u
N = int((TL['duration'] + 0.5) * SR)
mix = np.zeros(N)
rng = np.random.default_rng(73)

def db(x): return 10 ** (x / 20)
def put(sig, t, gain_db=0.0):
    i = int(t * SR)
    if i >= N: return
    sig = sig[: N - i]
    mix[i:i + len(sig)] += sig * db(gain_db)
def env(n, attack=0.005, release=0.03):
    e = np.ones(n); a, r = int(attack * SR), int(release * SR)
    if a: e[:a] = np.linspace(0, 1, a)
    if r: e[-r:] *= np.linspace(1, 0, r)
    return e
def tone(f, dur, decay=None):
    t = np.arange(int(dur * SR)) / SR
    s = np.sin(2 * np.pi * f * t)
    return s * (np.exp(-t / decay) if decay else env(len(t)))
def lowpass(x, fc):
    a = np.exp(-2 * np.pi * fc / SR); y = np.empty_like(x); acc = 0.0
    for i, v in enumerate(x): acc = (1 - a) * v + a * acc; y[i] = acc
    return y

def read_wav(path):
    with wave.open(path) as w:
        assert w.getframerate() == SR and w.getnchannels() == 1
        return np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float) / 32768

# narration, each line peak-normalized
for s in TL['scenes']:
    v = read_wav(os.path.join(BUILD, f"vo-{s['id']}.wav"))
    put(v / (np.abs(v).max() + 1e-9), s['vo_start'], -3)

# effects
click = lambda: tone(2200, 0.03, decay=0.006) + 0.5 * tone(1100, 0.03, decay=0.01)
ptt = lambda: lowpass(rng.standard_normal(int(0.05 * SR)) * np.exp(-np.arange(int(0.05 * SR)) / (0.008 * SR)), 2500)
def warble(dur):
    # GMSK-like: random bits at 4800 baud, smoothed, frequency-modulating an audio carrier
    n = int(dur * SR); bits = rng.integers(0, 2, int(dur * 4800) + 2) * 2 - 1
    f = lowpass(np.repeat(bits, SR // 4800 + 1)[:n].astype(float), 2400)
    ph = np.cumsum(2 * np.pi * (1300 + 700 * f) / SR)
    return np.sin(ph) * env(n, 0.04, 0.08) + 0.25 * lowpass(rng.standard_normal(n), 3000) * env(n, 0.04, 0.08)
def chime(f1, f2):
    a = tone(f1, 0.5, decay=0.18); b = tone(f2, 0.7, decay=0.25)
    out = np.zeros(int(0.85 * SR)); out[:len(a)] += a; out[int(0.11 * SR):int(0.11 * SR) + len(b)] += b
    return out
def whoosh(dur=0.5):
    n = int(dur * SR); x = rng.standard_normal(n)
    fc = np.linspace(300, 2500, n); y = np.empty(n); acc = 0.0
    for i in range(n):
        a = np.exp(-2 * np.pi * fc[i] / SR); acc = (1 - a) * x[i] + a * acc; y[i] = acc
    return y * np.sin(np.linspace(0, np.pi, n)) ** 2
def cw(text, wpm=20, f=800):
    dit = 1.2 / wpm; code = {'7': '--...', '3': '...--'}; segs = []
    for ch in text:
        for j, e in enumerate(code[ch]):
            segs.append((True, dit * (3 if e == '-' else 1))); segs.append((False, dit))
        segs[-1] = (False, dit * 3)
    out = []
    for on, d in segs:
        out.append(tone(f, d) * env(int(d * SR), 0.004, 0.004) if on else np.zeros(int(d * SR)))
    return np.concatenate(out)

for s in TL['scenes'][1:]:
    put(whoosh(), s['start'] - 0.2, -30)
for sid, u in [('minute', 0.15), ('freq', 1.2), ('freq', 1.6), ('freq', 3.0), ('keyup', 5.6), ('test', 0.3),
               ('test', 4.6), ('connect', 9.4), ('connect', 10.2)]:
    put(click(), at(sid, u), -14)
for sid, u in [('keyup', 1.0), ('keyup', 3.9), ('talk', 1.2), ('talk', 10.4)]:
    put(ptt(), at(sid, u), -12)
put(warble(2.75), at('keyup', 1.05), -27)       # your radio's DV key-up, heard faintly
put(warble(2.9), at('test', 0.7), -27)          # the Flipper's test burst
put(tone(1320, 0.6, decay=0.2), at('keyup', 4.2), -22)   # calibrated
put(chime(880, 1320), at('test', 4.7), -18)                # decoded
put(chime(1047, 1568), at('test', 5.2), -24)               # all set
for k in range(26):                                        # typing
    put(click() * 0.6, at('connect', 6.4) + k * 0.054 + rng.uniform(0, 0.02), -24)
for k, u in enumerate([8.0, 8.3, 8.6, 8.9]):
    put(tone(1760, 0.05, decay=0.015), at('connect', u), -30)
put(tone(988, 0.4, decay=0.12), at('talk', 5.0), -24)    # reflector lights up
for u in [6.2, 8.0, 8.4, 8.8, 9.2, 9.6, 10.0]:
    put(tone(1568 + 60 * (u - 6), 0.3, decay=0.08), at('talk', u), -30)
put(cw('73'), S['end']['vo_end'] + 0.4, -22)

peak = np.abs(mix).max()
if peak > 0.98: mix *= 0.98 / peak
with wave.open(os.path.join(BUILD, 'mix.wav'), 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes((mix * 32767).astype(np.int16).tobytes())
print('mix.wav', round(len(mix) / SR, 2), 's, peak', round(float(peak), 3))
