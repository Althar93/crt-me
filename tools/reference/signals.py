"""The signal, in volts against time, from the source's output to the three gun drives.

A whole field is one long waveform with sync, burst and blanking, sampled at eight times the
colour subcarrier. Filters are analogue transfer functions applied to that waveform, so they
delay, ring and carry over from one line to the next as circuits do.

Not modelled: the sync separator and timebases (the set is taken as perfectly locked), and the
insides of any particular chip. All component values are assumed.
"""
import dataclasses

import numpy as np

TAU = 2.0 * np.pi
WHITE_VOLTS = 0.7  # picture: 0 V black, 0.7 V white
SYNC_VOLTS = -0.3
BURST_VOLTS = 0.15  # peak


@dataclasses.dataclass
class Standard:
    subcarrier_hz: float
    line_seconds: float
    lines: int  # in a whole field, blanking included
    samples: int  # per line: eight per subcarrier cycle
    sync_seconds: float
    burst_start: float
    burst_seconds: float
    active_start: float
    active_seconds: float
    pal: bool
    sound_hz: float  # sound carrier above the picture carrier
    luma_hz: float
    field_step: float  # colour phase from one field to the next, in cycles, as CRT-me has it

    @property
    def rate(self):
        return self.samples / self.line_seconds

    def at(self, seconds):
        return int(round(seconds * self.rate))


STANDARDS = {
    "pal": Standard(4433618.75, 64e-6, 312, 2270, 4.7e-6, 5.6e-6, 2.25e-6, 10.5e-6, 52e-6,
                    True, 6.0e6, 5.0e6,
                    312 * (1135 / 4 + 1 / 625) % 1),
    "ntsc": Standard(3579545.0, 227.5 / 3579545.0, 262, 1820, 4.7e-6, 5.3e-6, 2.5e-6, 9.4e-6,
                     52.6e-6, False, 4.5e6, 4.2e6, 0.75),
    # The VIC-II takes its line from the colour crystal: 283.5 subcarrier cycles.
    "c64": Standard(4433618.75, 283.5 / 4433618.75, 312, 2268, 4.7e-6, 5.6e-6, 2.25e-6,
                    10.5e-6, 52e-6, True, 6.0e6, 5.0e6, 0.0),
}


@dataclasses.dataclass
class Receiver:
    """The set's colour circuits and the state of the aerial."""
    bandpass_hz: float = 1.0e6  # either side of the subcarrier
    lowpass_hz: float = 1.3e6
    lowpass_q: float = 0.7
    colour_late: float = 0.25e-6  # colour arriving after brightness
    notch_q: float = 1.5  # brightness trap at the subcarrier
    noise: float = 0.02  # rms, relative to peak white
    ghost: float = 0.07
    ghost_seconds: float = 0.5e-6
    ghost_phase: float = 2.0  # radians, of the reflected carrier
    sound_level: float = 0.012


# ---- Filters -------------------------------------------------------------------------------

def filtered(wave, rate, response):
    """Passes a real waveform through `response`, a function of frequency in hertz."""
    frequencies = np.fft.rfftfreq(wave.size, 1.0 / rate)
    return np.fft.irfft(np.fft.rfft(wave) * response(frequencies), wave.size)


def gaussian(cutoff_hz):
    """A delay-equalised low-pass, -3 dB at the cut-off."""
    return lambda f: np.exp(-0.5 * np.log(2.0) * (f / cutoff_hz) ** 2)


def low_pass(cutoff_hz, q=0.7071):
    """Second-order analogue low-pass."""
    def response(f):
        s = 1j * f / cutoff_hz
        return 1.0 / (s * s + s / q + 1.0)
    return response


def band_pass(centre_hz, half_width_hz):
    """A tuned circuit: unit gain at the centre, -3 dB half_width_hz to either side."""
    q = centre_hz / (2.0 * half_width_hz)

    def response(f):
        s = 1j * f / centre_hz
        return (s / q) / (s * s + s / q + 1.0)
    return response


def notch(centre_hz, q):
    def response(f):
        s = 1j * f / centre_hz
        return (s * s + 1.0) / (s * s + s / q + 1.0)
    return response


def group_delay(response, at_hz):
    step = 1000.0
    turn = np.angle(response(np.array([at_hz + step]))[0] / response(np.array([at_hz - step]))[0])
    return -turn / (TAU * 2.0 * step)


def delayed(wave, rate, seconds):
    return filtered(wave, rate, lambda f: np.exp(-1j * TAU * f * seconds))


# ---- The source and its encoder ------------------------------------------------------------

def timebase(std):
    """Seconds since the start of the field, for every sample."""
    return np.arange(std.lines * std.samples) / std.rate


def first_picture_line(std, picture_lines):
    return (std.lines - picture_lines) // 2


def held(picture, std):
    """The source's video DACs: each pixel held for its share of the active line.

    picture is (lines, pixels, 3); the result is (3, field samples), 0..1.
    """
    picture_lines, pixels, _ = picture.shape
    start, count = std.at(std.active_start), std.at(std.active_seconds)
    edges = np.arange(count + 1) * pixels / count
    cells = np.arange(pixels)
    share = np.minimum(edges[1:, None], cells + 1) - np.maximum(edges[:-1, None], cells)
    share = np.clip(share, 0.0, None) * count / pixels
    field = np.zeros((std.lines, std.samples, 3))
    first = first_picture_line(std, picture_lines)
    field[first:first + picture_lines, start:start + count] = np.einsum("sp,lpc->lsc", share, picture)
    return field.reshape(-1, 3).T


def v_switch(std):
    """PAL turns the sign of V over on alternate lines."""
    line = np.arange(std.lines)
    sign = np.where(line % 2 == 0, 1.0, -1.0) if std.pal else np.ones(std.lines)
    return np.repeat(sign, std.samples)


def gate(std, start, seconds):
    """1 during the same stretch of every line."""
    line = np.zeros(std.samples)
    line[std.at(start):std.at(start + seconds)] = 1.0
    return np.tile(line, std.lines)


def carrier_angle(std, picture_lines, field_number):
    """The source's colour carrier at every sample. Its phase against the picture is a matter of
    when the source was switched on; it is zero at the picture's first pixel, as in CRT-me.
    """
    first_pixel = first_picture_line(std, picture_lines) * std.line_seconds + std.active_start
    turns = std.subcarrier_hz * (timebase(std) - first_pixel) + field_number * std.field_step
    return TAU * turns


def encode(rgb, std, angle):
    """Luma (with sync) and modulated chroma, in volts, as the source puts them out."""
    r, g, b = rgb
    y = 0.299 * r + 0.587 * g + 0.114 * b
    u, v = 0.492 * (b - y), 0.877 * (r - y)
    rate = std.rate
    y = filtered(y, rate, gaussian(std.luma_hz))
    if std.pal:
        u = filtered(u, rate, gaussian(1.3e6))
        v = filtered(v, rate, gaussian(1.3e6))
    else:
        # NTSC sends I and Q, turned 33 degrees from V and U, at different bandwidths.
        sine, cosine = np.sin(np.radians(33)), np.cos(np.radians(33))
        i = filtered(v * cosine - u * sine, rate, gaussian(1.3e6))
        q = filtered(v * sine + u * cosine, rate, gaussian(0.4e6))
        u, v = q * cosine - i * sine, q * sine + i * cosine

    switch = v_switch(std)
    chroma = WHITE_VOLTS * (u * np.sin(angle) + switch * v * np.cos(angle))
    # The burst is at 180 degrees; PAL swings it 45 degrees either way, along with V.
    swing = np.radians(45) if std.pal else 0.0
    burst = BURST_VOLTS * np.sin(angle + np.pi - switch * swing)
    chroma += burst * gate(std, std.burst_start, std.burst_seconds)
    luma = WHITE_VOLTS * y + SYNC_VOLTS * gate(std, 0.0, std.sync_seconds)
    return luma, chroma


# ---- Aerial --------------------------------------------------------------------------------

def aerial(wave, std, receiver, seed=0):
    """Sends composite video over the air and detects it again.

    Worked on the carrier's envelope: a complex waveform centred on the picture carrier. White
    takes the least carrier and sync the most. The IF filter passes one whole sideband and only
    0.75 MHz of the other. The detector is quasi-synchronous, as in sets with an IF chip: it
    takes the part of the signal in step with a carrier regenerated by a narrow tuned circuit.
    A plain diode (envelope) detector would darken sharp edges and strong colours.
    """
    rate = std.rate
    black, white = 0.76, 0.125
    per_volt = (black - white) / WHITE_VOLTS
    t = timebase(std)
    carrier = (black - wave * per_volt).astype(complex)
    reflected = np.roll(carrier, int(round(receiver.ghost_seconds * rate)))
    carrier += receiver.ghost * np.exp(1j * receiver.ghost_phase) * reflected
    carrier += receiver.sound_level * np.exp(1j * TAU * std.sound_hz * t)
    random = np.random.default_rng(seed)
    noise = random.standard_normal(t.size) + 1j * random.standard_normal(t.size)
    # Scaled so that the noise left in the video band has the stated rms.
    carrier += noise * receiver.noise * (black - white) * np.sqrt(rate / (2.0 * std.luma_hz))

    f = np.fft.fftfreq(t.size, 1.0 / rate)
    nyquist_slope = np.clip((f + 0.75e6) / 1.5e6, 0.0, 1.0)
    upper = 1.0 / np.sqrt(1.0 + (np.maximum(f, 0.0) / (std.luma_hz * 1.15)) ** 16)
    passed = np.fft.ifft(np.fft.fft(carrier) * nyquist_slope * upper)
    tuned = 1.0 / (1.0 + 1j * f / 0.5e6)  # either side of the carrier, -3 dB
    regenerated = np.fft.ifft(np.fft.fft(passed) * tuned)
    # The slope halves the carrier but leaves one sideband whole, hence the 2.
    detected = 2.0 * np.real(passed * np.conj(regenerated) / np.abs(regenerated))
    # Automatic gain: the set turns the signal up or down until the sync tips are the right height.
    tips = gate(std, 1.0e-6, std.sync_seconds - 2.0e-6) > 0
    detected *= (black - SYNC_VOLTS * per_volt) / detected[tips].mean()
    return (black - detected) / per_volt


# ---- The set -------------------------------------------------------------------------------

def lines_of(wave, std):
    return wave.reshape(std.lines, std.samples)


def clamped(wave, std):
    """Black level restored from the back porch of each line."""
    after_burst = std.at(std.burst_start + std.burst_seconds)
    porch = lines_of(wave, std)[:, after_burst:std.at(std.active_start - 0.3e-6)]
    return (lines_of(wave, std) - porch.mean(axis=1, keepdims=True)).ravel()


def locked_to_burst(chroma, std, angle):
    """The regenerated subcarrier's angle, and the gain the burst's strength asks for.

    angle is the oscillator running free; the bursts say how far out it is.
    """
    window = gate(std, std.burst_start + 0.4e-6, std.burst_seconds - 0.6e-6)
    seen = lines_of(2.0 * chroma * window * np.exp(-1j * angle), std).sum(axis=1)
    seen /= lines_of(window, std).sum(axis=1)
    # The oscillator follows the average of many bursts, which also cancels the PAL swing.
    keep = np.exp(-1.0 / 8.0)  # a loop of about eight lines
    held_value = seen[:16].mean()
    followed = np.empty_like(seen)
    for line, value in enumerate(seen):
        held_value = keep * held_value + (1.0 - keep) * value
        followed[line] = held_value
    # A burst of amplitude A at phase p was measured as (A / i) * exp(i p), and p is 180 degrees.
    error = np.angle(followed * 1j * -1.0)
    amplitude = np.abs(followed) / (np.cos(np.radians(45)) if std.pal else 1.0)
    gain = BURST_VOLTS / np.maximum(amplitude, 0.02)
    return angle + np.repeat(error, std.samples), np.repeat(gain, std.samples)


def decode(luma, chroma_in, std, receiver, composite, free_running):
    """Y, U and V, 0..1, from what arrives on the wire."""
    rate = std.rate
    tuned = band_pass(std.subcarrier_hz, receiver.bandpass_hz)
    detector = low_pass(receiver.lowpass_hz, receiver.lowpass_q)
    chroma = filtered(chroma_in, rate, tuned)
    angle, gain = locked_to_burst(chroma, std, free_running)
    chroma = chroma * gain * gate_picture(std)

    if std.pal:
        # The glass delay line holds 283.5 subcarrier cycles. The difference of the direct and
        # delayed signals leaves U, and the sum leaves V.
        before = np.roll(chroma, int(round(283.5 * rate / std.subcarrier_hz)))
        u_wave, v_wave = 0.5 * (chroma - before), 0.5 * (chroma + before)
    else:
        u_wave = v_wave = chroma
    u = filtered(2.0 * u_wave * np.sin(angle), rate, detector) / WHITE_VOLTS
    v = filtered(2.0 * v_wave * np.cos(angle), rate, detector) / WHITE_VOLTS * v_switch(std)

    if composite:
        luma = filtered(luma, rate, notch(std.subcarrier_hz, receiver.notch_q))
    # The brightness delay line makes up all but colour_late of the colour circuits' delay.
    wait = group_delay(tuned, std.subcarrier_hz) + group_delay(detector, 1000.0) - receiver.colour_late
    luma = delayed(luma, rate, max(wait, 0.0))
    y = clamped(luma, std) / WHITE_VOLTS
    # Line everything up with the picture's place again.
    return (delayed(y, rate, -wait), delayed(u, rate, -wait), delayed(v, rate, -wait))


def gate_picture(std):
    """Colour is blanked outside the active line."""
    return gate(std, std.active_start - 0.3e-6, std.active_seconds + 0.6e-6)


def received_rgb(picture, std_name, connection, receiver, field_number=0, seed=0):
    """What reaches the video amplifiers: (3, lines, samples) of 0..1 drive, picture part only."""
    std = STANDARDS[std_name]
    rgb = held(picture, std)
    if connection != "rgb":
        angle = carrier_angle(std, picture.shape[0], field_number)
        luma, chroma = encode(rgb, std, angle)
        if connection == "svideo":
            y, u, v = decode(luma, chroma, std, receiver, False, angle)
        else:
            wire = luma + chroma
            if connection == "rf":
                wire = aerial(wire, std, receiver, seed)
            y, u, v = decode(wire, wire, std, receiver, True, angle)
        r = y + v / 0.877
        b = y + u / 0.492
        rgb = np.array([r, (y - 0.299 * r - 0.114 * b) / 0.587, b])

    first = first_picture_line(std, picture.shape[0])
    start, count = std.at(std.active_start), std.at(std.active_seconds)
    return rgb.reshape(3, std.lines, std.samples)[:, first:first + picture.shape[0], start:start + count]


def video_amplifier(drive, seconds_per_sample, sigma_seconds, rise_seconds=80e-9, fall_seconds=120e-9):
    """The amplifiers that swing the cathodes: finite bandwidth, then a limit on how fast the
    output can move. It falls more slowly than it rises. rise and fall are for full swing.
    """
    # The bandwidth is that of a Gaussian of the set's stated softness.
    cutoff = np.sqrt(np.log(2.0)) / (TAU * sigma_seconds)
    rate = 1.0 / seconds_per_sample
    pad = 64
    wide = np.pad(drive, ((0, 0), (0, 0), (pad, pad)))
    f = np.fft.rfftfreq(wide.shape[2], seconds_per_sample)
    wide = np.fft.irfft(np.fft.rfft(wide, axis=2) * gaussian(cutoff)(f), wide.shape[2], axis=2)
    up = 1.0 / (rise_seconds * rate)
    down = 1.0 / (fall_seconds * rate)
    out = np.empty_like(wide)
    level = wide[..., 0].copy()
    for n in range(wide.shape[2]):
        level += np.clip(wide[..., n] - level, -down, up)
        out[..., n] = level
    return out[..., pad:-pad]
