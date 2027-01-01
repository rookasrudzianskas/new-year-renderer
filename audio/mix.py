"""Rebuild the 20-second stereo mix using Python 3, NumPy, SciPy and FFmpeg."""

from pathlib import Path
import subprocess

import numpy as np
from scipy import signal


HERE = Path(__file__).resolve().parent
FS = 48_000
DURATION = 20
N = FS * DURATION
TIME = np.arange(N) / FS

# Visual time, horizontal position, propagation delay, sound, playback rate, peak dB.
# The shells are heard from 95 to 170 m away. The stone is at the listener's feet.
SHELLS = [
    (-.55,  .37, .33, "willow", 1.18,  -7),
    ( .55, -.32, .36, "peony",  1.09,  -4),
    (1.48,  .28, .31, "pop",     .97,  -6),
    (1.78,  .54, .35, "willow", 1.34, -11),
    (2.92, -.09, .43, "willow",  .87,  -3),
    (4.65, -.65, .34, "pop",    1.20,  -7),
    (4.82,  .60, .40, "peony",  1.38, -11),
    (5.57,  .22, .30, "pop",     .79,  -5),
    (6.37, -.27, .39, "peony",   .93,  -5),
    (7.86,  .53, .28, "pop",    1.10,  -8),
    (8.13, -.57, .33, "willow", 1.07,  -7),
    (8.92,  .09, .42, "peony",   .83,  -2),
    (9.18, -.36, .34, "double", 1.16,  -7),
    (9.40,  .38, .32, "pop",     .90,  -6),
    (13.68, -.32, .45, "willow",  .94,  -7),
    (14.51,  .42, .39, "pop",     .89, -11),
    (15.60, -.09, .47, "peony",   .76,  -5),
    (16.32, -.53, .34, "pop",    1.16, -12),
    (16.48,  .60, .39, "willow", 1.29, -12),
    (17.68,  .23, .49, "double",  .83, -14),
]
SKIPS = [
    (11.34, -.55, "skim",    .77,  -4),
    (12.12, .045, "stone",   .87,  -6),
    (12.67, .405, "skim",   1.01,  -6),
    (13.04,  .60, "stone",  1.06,  -9),
    (13.28,  .70, "plunk",  1.16, -12),
]

# Edited stereo effects, sample-frame ranges [start, end). Each has 40 ms preroll.
BANK = {
    "willow": (0, 184320),
    "pop": (184320, 301440),
    "peony": (301440, 495360),
    "volley": (495360, 735360),
    "double": (735360, 948480),
    "chips": (948480, 1012800),
    "snap": (1012800, 1032672),
    "embers": (1032672, 1231392),
    "sparks": (1231392, 1598112),
    "lift": (1598112, 1763232),
    "whistle": (1763232, 1904352),
    "cheer": (1904352, 2477472),
    "air": (2477472, 3534432),
    "flight": (3534432, 3554592),
    "skim": (3554592, 3621792),
    "stone": (3621792, 3688512),
    "plunk": (3688512, 3740832),
    "lick": (3740832, 3797472),
    "wake": (3797472, 4095552),
    "splash": (4095552, 4164672),
}


def gain(db):
    return 10 ** (db / 20)


def curve(*keys):
    """Cosine interpolation in dB between automation breakpoints."""
    times, levels = np.array(keys).T
    t = np.interp(TIME, times, np.arange(len(times)))
    t = np.floor(t) + np.sin(np.pi * (t % 1) / 2) ** 2
    return gain(np.interp(t, np.arange(len(times)), levels))[:, None]


def decode():
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(HERE / "effects.flac"), "-f", "s16le", "-"
    ])
    samples = np.frombuffer(raw, dtype="<i2").reshape(-1, 2)
    assert len(samples) == max(end for _, end in BANK.values())
    return {key: samples[a:b].astype(float) / 32768 for key, (a, b) in BANK.items()}


def band(x, lo, hi):
    filt = signal.butter(2, (lo, hi), btype="bandpass", output="sos", fs=FS)
    return signal.sosfilt(filt, x, axis=0)


class Track:
    def __init__(self, library):
        self.fx = library
        self.wave = np.zeros((N, 2))

    def put(self, sound, at, x, db, rate=1., width=1., low=26, high=18000,
            offset=0., length=None, fade=.08, flip=False):
        """One sync point with independent distance, pitch, width and azimuth."""
        a = self.fx[sound][round(offset * FS):]
        if flip:
            a = a[:, ::-1]
        if rate != 1.:
            a = signal.resample_poly(a, 100, round(rate * 100), axis=0)
        a = band(a, low, high)
        if length:
            a = a[:round(length * FS)]
            m = min(len(a), round(fade * FS))
            a[-m:] *= np.cos(np.linspace(0, np.pi / 2, m))[:, None] ** 2
        if offset:
            m = min(len(a), 480)
            a[:m] *= np.sin(np.linspace(0, np.pi / 2, m))[:, None] ** 2
        a = (1 - width) * a.mean(axis=1, keepdims=True) + width * a
        start = round((at - .04 / rate) * FS)
        for ch, side in enumerate((-1, 1)):
            # Relative interaural delay is bounded by an ear-to-ear path of 18 cm.
            i = start + round(.00052 * FS * max(0, -side * x))
            j = min(i + len(a), N)
            if j > max(i, 0):
                volume = gain(db) * (1 + x * side) ** .5
                self.wave[max(0, i):j, ch] += volume * a[max(0, -i):j-i, ch]


def shoreline(src, decay, delay, high):
    """Diffuse, decorrelated late echoes from the tree line across the water."""
    rng = np.random.default_rng(180)
    t = np.arange(round(FS * decay)) / FS
    envelope = np.exp(-7 * t / decay) * (1 - np.exp(-110 * t))
    ir = rng.normal(size=(len(t), 2)) * envelope[:, None]
    ir /= np.sqrt((ir * ir).sum(axis=0))
    ir = np.pad(ir, ((round(FS * delay), 0), (0, 0)))
    wet = signal.oaconvolve(src.mean(axis=1, keepdims=True), ir, axes=0)[:N]
    return band(wet, 53, high)


def fireworks(fx):
    reports, tails = Track(fx), Track(fx)
    for i, (t, x, delay, sound, rate, db) in enumerate(SHELLS):
        arrival = t + delay
        reports.put(sound, arrival, x * .69, db, rate, flip=x < 0)
        # A much shorter, higher layer preserves the break on small speakers.
        reports.put("snap", arrival + .007, x * .89, db - 3 - i % 4,
                    rate * (1.25 if i % 2 else .92), low=320, high=12400, flip=x > 0)
        if sound in ("peony", "willow"):
            # A darker scatter from the opposite bank follows the direct sound.
            reports.put("pop", arrival + .16 + .17 * abs(x), -x * .55, db - 16,
                        rate * .76, high=2500, flip=x > 0)
        if i % 3 != 1:
            tails.put("chips", arrival + .31, x, db - 9, rate * 1.13, high=8900,
                      flip=i % 2)
    # The three little flowers beyond the bank are farther away. Filter
    # their reports and let the last two flicker through the main volley.
    for t, x, delay, effect, speed, level in [
        (15.31, -.73, .84, "snap", .83, -16),
        (16.71, .324, .87, "pop", 1.16, -19),
        (16.94, .441, .84, "snap", 1.08, -17)
    ]:
        reports.put(effect, t + delay, x * .81, level, speed,
                    width=.5, low=80, high=4400, flip=x < 0)
    # The last launch climbs while the camera settles across the water.
    tails.put("lift", 16.65, .25, -19, 1.27, low=150, high=5900, width=.57)
    tails.put("whistle", 16.88, .18, -32, 1.22, low=320, high=5300, width=.45)
    # Wind-borne glitter and the hiss of long-burning stars overlap the next shells.
    for at, x, db, speed in [
        (-.08, .42, -13, 1.28), (1.70, -.32, -15, 1.65), (3.98, -.12, -9, 1.06),
        (7.46, -.26, -11, 1.14), (9.80, .24, -12, .93), (14.79, -.35, -14, 1.24),
        (16.76, .07, -13, 1.07)
    ]:
        tails.put("embers", at, x, db, speed, high=8500, flip=x < 0)
        tails.put("sparks", at - .87, x * .65, db - 6, speed * 1.35,
                  high=8900, flip=x > 0)
    tails.put("embers", .48, -.51, -18, 1.68, offset=.66, high=9300)
    tails.put("embers", 5.67, .58, -16, 1.26, offset=1.28, high=10200)
    tails.put("chips", 9.96, -.35, -11, 1.37, high=8700)
    tails.put("embers", 17.72, .62, -17, 1.39, offset=1.16, high=7900)
    reports.put("volley", 4.65, -.02, -17, 1.02, high=5400)
    reports.put("double", 9.18, .18, -8, 1.28, high=7300)
    for at, x, speed in [(.22, .38, 1.22), (2.59, -.35, .89), (6.91, .21, 1.12),
                         (14.05, .02, .94)]:
        tails.put("lift", at, x, -12, speed)
    for at, x, speed in [(-.72, -.12, 1.21), (2.82, -.34, .86), (6.69, .29, 1.30),
                         (13.62, -.25, 1.19)]:
        tails.put("whistle", at, x, -28, speed)
    # Separate the air, weight and distant rumble of each shell.
    sky = reports.wave.copy()
    body = signal.butter(2, 75, fs=FS, output="sos")
    edge = signal.butter(2, 1600, btype="high", fs=FS, output="sos")
    sky += .43 * signal.sosfiltfilt(body, sky, axis=0)
    sky += .65 * signal.sosfiltfilt(edge, sky, axis=0)
    sky += tails.wave
    sky += .25 * shoreline(sky, 3.2, .119, 4900)
    # Shift auditory perspective to the wet impacts just before the first skip.
    return sky * curve((0, -1), (8.9, 0), (10.13, 0), (11.43, -15),
                       (12.99, -19), (14.06, -1), (17.76, -1), (20, -8))


def lake(fx):
    air, distant, water = Track(fx), Track(fx), Track(fx)
    air.put("air", -.22, 0., -15, low=50)
    # Reveal the lake with the stone. Before then, only the wind bed is audible.
    air.wave = (band(air.wave, 50, 390) * curve((0, -6), (10.43, -6), (11.68, -60))
                + air.wave * curve((0, -65), (10.49, -65), (11.58, 0), (20, 2)))
    distant.put("cheer", -.23, -.23, -19, .98, high=3500)
    distant.put("cheer", -6.21, .29, -25, 1.10, high=2900, flip=True)
    distant.put("cheer", 15.18, .23, -24, .93, offset=7.19, high=2900, flip=True)
    crowd = distant.wave + .4 * shoreline(distant.wave, 2.4, .133, 2300)
    crowd *= curve((0, -2), (1.15, 1), (4.32, 0), (8.8, 2), (10.06, 1),
                   (11.3, -18), (13.96, -18), (15.69, 0), (19.8, -8))
    # A pass, five taps and a wake. The later hits are smaller, faster and farther away.
    t = SKIPS[0][0]
    water.put("flight", t - .208, -.74, -18, .70, width=.42)
    water.put("flight", t + .271, -.32, -25, .79, width=.42)
    water.put("wake", t + .21, -.08, -21, .87, high=12500)
    water.put("lick", 18.54, .21, -19, .84, high=9000)
    water.put("wake", 15.58, -.37, -23, .95, high=8300, offset=.48, flip=True)
    for i, (t, x, sound, rate, db) in enumerate(SKIPS):
        water.put(sound, t + .01, x, db, rate, width=.63, high=15000 - 900 * i,
                  flip=i % 2, length=[.74, .44, .33, .207, .89][i], fade=.12)
        if i < 4:
            water.put("splash", t - .02, x, db - 6, rate * 1.11, width=.42,
                      high=7500, length=.43 if i < 2 else .22, flip=i % 2)
            water.put("stone" if i % 2 == 0 else "skim", t + .011 + .002 * i, x, db - 4,
                      rate * .8, width=.58, high=10200, length=.20)
        else:
            water.put("stone", t + .018, x, db + 1, .69, width=.42, high=6500)
    surface = water.wave + .35 * shoreline(water.wave, 1.56, .058, 6500)
    return air.wave + crowd + surface


def master():
    fx = decode()
    mix = fireworks(fx) + lake(fx)
    mix *= curve((0., -70), (.074, 0), (19.23, 0), (19.82, -13), (20., -85))
    mix = band(mix, 22, 20300)
    # Soft saturation followed by headroom for intersample peaks and AAC.
    mix = np.tanh(mix * 1.38)
    mix *= gain(-1.6) / np.max(np.abs(mix))
    pcm = np.rint(mix * 2**31).astype("<i4")
    subprocess.run([
        "ffmpeg", "-v", "error", "-y", "-f", "s32le", "-ar", str(FS), "-ac", "2",
        "-i", "-", "-c:a", "flac", "-compression_level", "10",
        str(HERE / "midnight.flac")
    ], input=pcm.tobytes(), check=True)


if __name__ == "__main__":
    master()
