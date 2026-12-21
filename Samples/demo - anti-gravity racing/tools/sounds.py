"""The sounds of the demo, made by program (WAV, 16 bits mono, the game loads them with jo_audio_load_wav()): the turbine of
the player (a loop: its pitch follows the speed) and a hit (the scrape of a wall, also when a ship is hit)"""
import os
import wave

import numpy as np

RATE = 22050
TURBINE_SECONDS = 0.4                       # The loop: all its parts a whole number of turns in it (no click)
TURBINE_PARTIALS = ((110.0, 0.30), (220.0, 0.26), (330.0, 0.12), (660.0, 0.05), (662.5, 0.05))  # Hz, level: the hum
TURBINE_RUMBLE = 0.3                        # The noise of the air, under RUMBLE_CUT Hz
TURBINE_RUMBLE_CUT = 600.0
HIT_SECONDS = 0.3
HIT_BAND = (500.0, 3500.0)                  # The grind: a band of noise
HIT_RATTLE = 37.0                           # Hz: the scrape on the joints of the wall
HIT_DECAY = 9.0
PEAK = 0.9


def periodic_noise(n, cut, rng):
    """A noise that loops on n samples (random phases on the frequencies of the loop under cut)"""
    bins = np.arange(n // 2 + 1) * RATE / n
    spectrum = np.exp(2j * np.pi * rng.random(len(bins))) * (bins < cut) * (bins > 0)
    out = np.fft.irfft(spectrum, n)
    return out / np.abs(out).max()


def band_noise(n, low, high, rng):
    bins = np.fft.rfftfreq(n, 1.0 / RATE)
    spectrum = np.fft.rfft(rng.standard_normal(n)) * ((bins > low) & (bins < high))
    out = np.fft.irfft(spectrum, n)
    return out / np.abs(out).max()


def turbine(rng):
    n = int(RATE * TURBINE_SECONDS)
    t = np.arange(n) / RATE
    step = RATE / n
    out = sum(level * np.sin(2 * np.pi * round(f / step) * step * t) for f, level in TURBINE_PARTIALS)
    return out + TURBINE_RUMBLE * periodic_noise(n, TURBINE_RUMBLE_CUT, rng)


def hit(rng):
    n = int(RATE * HIT_SECONDS)
    t = np.arange(n) / RATE
    rattle = 0.6 + 0.4 * np.sign(np.sin(2 * np.pi * HIT_RATTLE * t))
    return band_noise(n, *HIT_BAND, rng) * rattle * np.exp(-t * HIT_DECAY)


def write(path, samples):
    pcm = (samples / np.abs(samples).max() * PEAK * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())


def write_all(directory):
    rng = np.random.default_rng(27)
    write(os.path.join(directory, 'TURBINE.WAV'), turbine(rng))
    write(os.path.join(directory, 'HIT.WAV'), hit(rng))
