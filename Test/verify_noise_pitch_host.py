"""Measure audio-following White and Pink noise in the actual VST3 host."""

import argparse
import hashlib
import json
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_HOST = ROOT / "build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe"
DEFAULT_PLUGIN = ROOT / "build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3"
DEFAULT_OUTPUT = ROOT / "Audition/v0.7.3/noise_pitch_host"
BINARY_PATH = "Contents/x86_64-win/EgoNerve.vst3"
RATE = 48000
NOTE_LENGTH = int(1.40 * RATE)
SUB_BASS_NOTE_LENGTH = int(12 * RATE)
GAP_LENGTH = int(0.22 * RATE)
SETTLE = int(0.10 * RATE)
SUB_BASS_SETTLE = int(0.40 * RATE)
FFT_LENGTH = int(0.40 * RATE)
SUB_BASS_FFT_LENGTH = int(4.0 * RATE)
PRESETS = {"white": 12, "pink": 13}


def make_source():
    def note(midi, harmonics, length=NOTE_LENGTH):
        frequency = 440 * 2 ** ((midi - 69) / 12)
        phase = 2 * np.pi * frequency * np.arange(length) / RATE
        signal = sum(
            amplitude * np.sin(index * phase)
            for index, amplitude in enumerate(harmonics, 1)
        )
        return signal, frequency

    def stereo(left, right):
        return np.column_stack((left, right))

    def sine_note(name, midi, length=NOTE_LENGTH):
        signal, frequency = note(midi, (0.23,), length)
        return name, stereo(signal, signal), frequency

    low, low_hz = note(36, (0.24,))
    high, high_hz = note(84, (0.14, 0.32, 0.048))
    anti, anti_hz = note(43, (0.19, 0.10, 0.05))
    right, right_hz = note(73, (0.21, 0.08))
    quiet = np.zeros((GAP_LENGTH, 2))
    unpitched = np.random.default_rng(730).uniform(-0.35, 0.35, (NOTE_LENGTH, 2))
    time = np.arange(NOTE_LENGTH) / RATE
    above_range = 0.21 * np.sin(2 * np.pi * 15000 * time)
    parts = [
        ("lead silence", quiet, None),
        ("FL C3", stereo(low, low), low_hz),
        ("FL C7 legato / louder second harmonic", stereo(high, high), high_hz),
        ("gap after legato", quiet, None),
        ("FL G3 antiphase", stereo(anti, -anti), anti_hz),
        ("gap after antiphase", quiet, None),
        ("FL C#6 right only", stereo(np.zeros_like(right), right), right_hz),
        ("gap after right only", quiet, None),
        sine_note("FL C8", 96),
        ("gap before sub-bass", quiet, None),
        sine_note("FL C0", 0, SUB_BASS_NOTE_LENGTH),
        sine_note("FL C1 legato", 12, SUB_BASS_NOTE_LENGTH),
        ("gap after sub-bass", quiet, None),
        sine_note("FL C9", 108),
        sine_note("FL C10", 120),
        sine_note("FL G10", 127),
        ("unpitched input", unpitched, None),
        ("15000 Hz above tracking range", stereo(above_range, above_range), None),
        ("tail silence", quiet, None),
    ]
    offsets = np.cumsum([0, *(len(signal) for _, signal, _ in parts)])
    regions = {
        name: (slice(offsets[i], offsets[i + 1]), hz)
        for i, (name, _, hz) in enumerate(parts)
    }
    return np.concatenate([signal for _, signal, _ in parts]).astype(np.float32), regions


def render(host, plugin, program, source_file, source, target, tracking=None, noise=True):
    overrides = [
        "Output=0 dB",
        "Keep attack=0%",
        "Keep bass=On",
        f"Noise enabled={'On' if noise else 'Off'}",
        "Noise level=65%",
        "Noise tone=80%",
        "Noise follow=100%",
    ]
    if tracking is not None:
        overrides.append(f"Noise pitch tracking={'On' if tracking else 'Off'}")
    command = [str(host), "--render", str(plugin), str(source_file), str(target), str(program), "0", *overrides]
    result = subprocess.run(command, capture_output=True, text=True, timeout=60)
    if result.returncode:
        raise RuntimeError(f"{target.name} failed. {result.stderr.strip()} {result.stdout.strip()}")
    wet, sample_rate = sf.read(target, always_2d=True)
    assert sample_rate == RATE and wet.shape == source.shape and np.isfinite(wet).all(), target
    return wet


def rms(samples):
    return float(np.sqrt(np.mean(samples**2)))


def power_spectrum(samples, fft_length=FFT_LENGTH):
    window = np.hanning(fft_length)[:, None]
    frames = []
    for start in range(0, len(samples) - fft_length + 1, fft_length // 2):
        frame = samples[start:start + fft_length]
        transformed = np.fft.rfft((frame - frame.mean(axis=0)) * window, axis=0)
        frames.append(np.abs(transformed)**2)
    return np.fft.rfftfreq(fft_length, 1 / RATE), np.mean(frames, axis=(0, 2))


def band(frequencies, spectrum, low, high):
    return spectrum[(frequencies >= low) & (frequencies <= high)]


def db_ratio(numerator, denominator):
    return float(10 * np.log10(max(numerator, 1e-30) / max(denominator, 1e-30)))


def pitch_metrics(frequencies, spectrum, frequency):
    bin_width = frequencies[1]
    width = max(3 * bin_width, frequency * 0.055)
    center = band(frequencies, spectrum, frequency - width, frequency + width)
    lower = band(frequencies, spectrum, frequency * 0.65, frequency * 0.83).mean()
    upper = band(frequencies, spectrum, frequency * 1.19, frequency * 1.37).mean()
    shoulders = np.sqrt(lower * upper)
    search = (frequencies >= frequency * 0.77) & (frequencies <= frequency * 1.23)
    smoothing_radius = max(1, round(frequency * 0.01 / bin_width))
    weights = 1 + smoothing_radius - np.abs(np.arange(-smoothing_radius, smoothing_radius + 1))
    smoothed = np.convolve(spectrum, weights / weights.sum(), mode="same")
    peak = float(frequencies[search][np.argmax(smoothed[search])])
    peak_band = band(frequencies, spectrum, frequency - 2 * width, frequency + 2 * width)
    return {
        "peak_hz": peak,
        "center_over_shoulders_db": db_ratio(center.mean(), shoulders),
        # A stable sinusoid occupies roughly two effective bins with a Hann window.
        "effective_peak_bins": float(peak_band.sum()**2 / max(np.dot(peak_band, peak_band), 1e-30)),
    }


def check_pitch(colour, name, frequency, processed, broadband, fft_length):
    tracked = pitch_metrics(*power_spectrum(processed, fft_length), frequency)
    off = pitch_metrics(*power_spectrum(broadband, fft_length), frequency)
    context = (colour, name, tracked, off)
    tracked_rms = rms(processed)
    assert tracked_rms > 1e-4, ("Noise floor is too low on a note", context)
    assert abs(tracked["peak_hz"] - frequency) <= max(3 * RATE / fft_length, frequency * 0.10), (
        "Peak misses the fundamental", context
    )
    assert tracked["center_over_shoulders_db"] > 2.5, ("No spectral peak at the fundamental", context)
    assert tracked["center_over_shoulders_db"] - off["center_over_shoulders_db"] > 2.5, (
        "Tracking Off retains the fundamental peak", context
    )
    assert tracked["effective_peak_bins"] > 3.0, ("The resonant noise collapsed to a sinusoidal line", context)
    return {
        "input": name,
        "fundamental_hz": frequency,
        "fft_window_ms": int(1000 * fft_length / RATE),
        "tracked_rms": tracked_rms,
        "broadband_rms": rms(broadband),
        "tracked": tracked,
        "tracking_off": off,
    }


def check_unpitched(colour, processed, broadband):
    frequencies, tracked_psd = power_spectrum(processed)
    _, off_psd = power_spectrum(broadband)
    bounds = (45, 90, 180, 360, 720, 1440, 2880, 5760, 11520, 23040)
    octave_differences = [
        db_ratio(band(frequencies, tracked_psd, low, high).sum(), band(frequencies, off_psd, low, high).sum())
        for low, high in zip(bounds, bounds[1:])
    ]
    broadband_rms = rms(broadband)
    assert broadband_rms > 1e-4, (colour, "Broadband noise is muted on non-tonal input")
    assert max(map(abs, octave_differences)) < 1.5, (colour, "Non-tonal input did not fall back", octave_differences)
    return {"octave_edges_hz": bounds, "tracking_on_vs_off_db": octave_differences, "broadband_rms": broadband_rms}


def write_demo(directory, colour, source, broadband, tracked, regions):
    directory.mkdir(parents=True, exist_ok=True)
    end = regions["gap after legato"][0].stop
    pause = np.zeros((int(0.35 * RATE), 2))
    # Dry, legacy broadband, then pitched. Each excerpt contains the same legato change.
    comparison = np.concatenate((source[:end], pause, broadband[:end], pause, tracked[:end]))
    sf.write(directory / f"noise_pitch_{colour}_compare.wav", comparison, RATE, subtype="PCM_24")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, default=DEFAULT_HOST)
    parser.add_argument("--plugin", type=Path, default=DEFAULT_PLUGIN)
    parser.add_argument("--previous-plugin", type=Path, help="Optional 0.7.2 VST3 bundle for exact legacy comparison")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--demo-dir", type=Path, help="Optional destination for dry / broadband / pitched WAV comparisons")
    args = parser.parse_args()

    host, plugin, out = (path.resolve() for path in (args.host, args.plugin, args.out))
    out.mkdir(parents=True, exist_ok=True)
    source, regions = make_source()
    source_file = out / "noise_pitch_dry.wav"
    sf.write(source_file, source, RATE, subtype="FLOAT")
    report = {
        "version": "0.7.3",
        "actual_vst3": True,
        "vst3_sha256": hashlib.sha256((plugin / BINARY_PATH).read_bytes()).hexdigest(),
        "sample_rate": RATE,
        "keep_bass": True,
        "settling_time_ms": int(1000 * SETTLE / RATE),
        "sub_bass_settling_time_ms": int(1000 * SUB_BASS_SETTLE / RATE),
        "checks": {},
    }
    previous = args.previous_plugin.resolve() if args.previous_plugin else None
    if previous:
        report["previous_vst3_sha256"] = hashlib.sha256((previous / BINARY_PATH).read_bytes()).hexdigest()
    for colour, program in PRESETS.items():
        dry = render(host, plugin, program, source_file, source, out / f"{colour}_noise_muted.wav", noise=False)
        tracked = render(host, plugin, program, source_file, source, out / f"{colour}_default.wav")
        explicit = render(host, plugin, program, source_file, source, out / f"{colour}_tracking_on.wav", tracking=True)
        broadband = render(host, plugin, program, source_file, source, out / f"{colour}_tracking_off.wav", tracking=False)
        assert np.max(np.abs(dry - source)) < 1e-7, (colour, "Muted Noise preset is not dry")
        assert np.array_equal(tracked, explicit), (colour, "Factory preset does not default to pitch tracking")
        tracked_residue = tracked - dry
        broadband_residue = broadband - dry
        checks = {"preset_defaults_to_tracking_on": True, "silent_gaps_exact_zero": True, "notes": []}
        for name, (region, frequency) in regions.items():
            sub_bass = frequency is not None and frequency < 30
            settle = SUB_BASS_SETTLE if sub_bass else SETTLE
            stable = slice(region.start + settle, region.stop)
            if frequency:
                fft_length = SUB_BASS_FFT_LENGTH if sub_bass else FFT_LENGTH
                checks["notes"].append(check_pitch(
                    colour, name, frequency, tracked_residue[stable], broadband_residue[stable], fft_length
                ))
            elif "silence" not in name and not name.startswith("gap"):
                checks.setdefault("broadband_fallback", {})[name] = check_unpitched(
                    (colour, name), tracked_residue[stable], broadband_residue[stable]
                )
            else:
                silence = region if region.start == 0 else stable
                assert not np.any(tracked[silence]) and not np.any(broadband[silence]), (
                    colour, name, "Noise remains in a gap"
                )
        if previous:
            legacy = render(host, previous, program, source_file, source, out / f"{colour}_v0.7.2.wav")
            assert np.array_equal(broadband, legacy), (colour, "Tracking Off differs from the 0.7.2 VST3")
            checks["tracking_off_matches_0_7_2_exactly"] = True
        if args.demo_dir:
            write_demo(args.demo_dir, colour, source, broadband, tracked, regions)
        report["checks"][colour] = checks

    (out / "REPORT.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
