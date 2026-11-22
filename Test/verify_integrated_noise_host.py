"""Check source-bound Noise and compare the full 0.7.4 rack on actual Serum 2 audio."""

import argparse
import hashlib
import importlib.util
import json
import re
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf


ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / "build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe"
PLUGIN = ROOT / "build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3"
OUTPUT = ROOT / "Audition/v0.7.4/integrated_noise_host"
BANKS = Path.home() / "Music/Ego_Test_Banks"
BINARY = "Contents/x86_64-win/EgoNerve.vst3"
RATE = 48000
PRESETS = {"white": 12, "pink": 13}
TONE_PROBES = {"low_note": 250, "high_note": 1000}
DEMO_ORDER = ("dry", "0.7.3", "0.7.4")


def write_wave(path, audio, subtype="FLOAT"):
    sf.write(path, audio, RATE, subtype=subtype)


def plugin_identity(bundle, version):
    manifest = (bundle / "Contents/Resources/moduleinfo.json").read_text(encoding="utf-8")
    match = re.search(r'"Version"\s*:\s*"([^"]+)"', manifest)
    if not match or match[1] != version:
        raise ValueError(f"Expected EgoNerve {version} at {bundle}")
    return {"version": version, "bundle": str(bundle),
            "sha256": hashlib.sha256((bundle / BINARY).read_bytes()).hexdigest()}


def noise_settings(tracking=None, enabled=True, follow=100):
    settings = ["Output=0 dB", "Keep attack=0%", "Keep bass=On", "Noise level=65%",
                "Noise tone=80%", f"Noise follow={follow}%",
                f"Noise enabled={'On' if enabled else 'Off'}"]
    if tracking is not None:
        settings.append(f"Noise pitch tracking={'On' if tracking else 'Off'}")
    return settings


def render(host, bundle, program, source_file, target, frames, parameters=()):
    result = subprocess.run(
        [str(host), "--render", str(bundle), str(source_file), str(target), str(program), "0", *parameters],
        capture_output=True, text=True, timeout=90,
    )
    if result.returncode:
        raise RuntimeError(f"{target.name}: {result.stderr.strip()} {result.stdout.strip()}")
    processed, rate = sf.read(target, always_2d=True)
    assert rate == RATE and processed.shape == (frames, 2) and np.isfinite(processed).all(), target
    return processed


def rms(samples):
    return float(np.sqrt(np.mean(samples**2)))


def max_abs(samples):
    return float(np.max(np.abs(samples)))


def sine(frequency, seconds, amplitude):
    return amplitude * np.sin((2 * np.pi * frequency / RATE) * np.arange(round(seconds * RATE)))


def probe_audio():
    silence = np.zeros(round(0.173 * RATE))
    low = sine(TONE_PROBES["low_note"], 2.35, 0.23)
    high = sine(TONE_PROBES["high_note"], 2.35, 0.23)
    loud = sine(293.665, 0.373, 0.70) + sine(587.330, 0.373, 0.16)
    right = sine(659.255, 0.851, 0.22)
    quiet = sine(20, 1.25, 0.003)
    asymmetric = sine(370, 0.65, 0.22)
    parts = (
        ("leading_silence", silence, silence),
        ("low_note", low, low),
        ("high_note", high, high),
        ("loud_antiphase", loud, -loud),
        ("gap_after_loud_note", silence, silence),
        ("right_only", np.zeros_like(right), right),
        ("gap_after_right_only", silence, silence),
        ("quiet_bass", quiet, quiet),
        ("asymmetric_stereo", asymmetric * 0.125, asymmetric),
        ("tail_silence", silence, silence),
    )
    regions = {}
    start = 0
    for name, left, _ in parts:
        regions[name] = slice(start, start + len(left))
        start += len(left)
    return np.concatenate([np.column_stack((left, right)) for _, left, right in parts]).astype(np.float32), regions


def check_integration(source, wet, regions, context):
    assert np.all(wet[source == 0] == 0), (context, "An input-zero sample acquired Noise")
    assert np.all(np.sign(wet[source != 0]) == np.sign(source[source != 0])), (
        context, "Noise inverted the sign of a source sample"
    )
    antiphase = wet[regions["loud_antiphase"]]
    antiphase_error = max_abs(antiphase[:, 0] + antiphase[:, 1])
    assert antiphase_error <= 1e-7, (context, "Antiphase leaked into the mid channel", antiphase_error)
    delta = wet - source
    note_rms = {
        name: rms(delta[region]) for name, region in regions.items() if np.any(source[region])
    }
    for name, value in note_rms.items():
        minimum = 2e-6 if name == "quiet_bass" else 1e-4
        assert value > minimum, (context, name, "Insufficient Noise on source audio", value)
    stereo_delta = delta[regions["asymmetric_stereo"]]
    stereo_delta_ratio = rms(stereo_delta[:, 1]) / rms(stereo_delta[:, 0])
    assert stereo_delta_ratio > 2, (context, "Texture does not scale with the source channel", stereo_delta_ratio)
    return {"zero_samples_exact": int(np.count_nonzero(source == 0)), "sample_signs_preserved": True,
            "antiphase_max_error": antiphase_error, "wet_minus_dry_rms": note_rms,
            "louder_to_quieter_channel_delta_rms": stereo_delta_ratio}


def average_spectrum(samples):
    length = RATE // 2
    window = np.hanning(length)
    frames = [samples[start:start + length] * window
              for start in range(0, len(samples) - length + 1, length // 2)]
    spectrum = np.mean(np.abs(np.fft.rfft(frames, axis=1))**2, axis=0)
    return np.fft.rfftfreq(length, 1 / RATE), spectrum


def check_pitch(source, tracking_on, tracking_off, regions, colour):
    metrics = {}
    for name, frequency in TONE_PROBES.items():
        region = regions[name]
        stable = slice(region.start + round(0.35 * RATE), region.stop)
        dry = source[stable, 0]
        wet_on, wet_off = tracking_on[stable, 0], tracking_off[stable, 0]
        frequencies, dry_psd = average_spectrum(dry)
        fundamental = np.argmin(np.abs(frequencies - frequency))
        note = {"input_fundamental_hz": frequency}
        for label, wet in (("tracking_on", wet_on), ("tracking_off", wet_off)):
            _, spectrum = average_spectrum(wet)
            peak = float(frequencies[np.argmax(spectrum)])
            fundamental_db = float(10 * np.log10(spectrum[fundamental] / dry_psd[fundamental]))
            assert abs(peak - frequency) <= 2 and abs(fundamental_db) < 2, (
                colour, name, label, "Fundamental changed", peak, fundamental_db
            )
            note[label] = {"dominant_frequency_hz": peak, "fundamental_delta_db": fundamental_db}

        _, tracked = average_spectrum(wet_on - dry)
        _, off = average_spectrum(wet_off - dry)
        offset = np.abs(frequencies - frequency)
        expected = 5 + 0.18 * frequency
        skirt = (offset >= 0.35 * expected) & (offset <= 1.9 * expected)
        gain = float(10 * np.log10(tracked[skirt].sum() / off[skirt].sum()))
        assert gain > 0.75, (colour, name, "PITCH did not strengthen the skirts around the source note", gain)
        added = np.maximum(0, tracked[skirt] - off[skirt])
        effective_bins = float(added.sum()**2 / np.dot(added, added))
        assert effective_bins > 5, (colour, name, "PITCH added a narrow line", effective_bins)
        note["sideband_gain_db"] = gain
        note["added_sideband_effective_bins"] = effective_bins
        note["added_sideband_mean_offset_hz"] = float(np.average(offset[skirt], weights=added))
        metrics[name] = note

    low, high = (metrics[name]["added_sideband_mean_offset_hz"] for name in TONE_PROBES)
    assert high > low * 2, (colour, "PITCH skirt offset did not move with the note", low, high)
    return metrics


def check_factory_presets(host, plugin, previous, output):
    source = ROOT / "Audition/source/cowbell_dry.wav"
    if not source.is_file():
        return {}
    audio, rate = sf.read(source, always_2d=True)
    assert audio.shape[1] == 2 and rate == RATE, source
    results = {}
    for program in (0, 6, 7, 14, 17):
        old = render(host, previous, program, source, output / f"program_{program}_0.7.3.wav", len(audio))
        new = render(host, plugin, program, source, output / f"program_{program}_0.7.4.wav", len(audio))
        delta = rms(new - old)
        results[program] = {"sample_exact": np.array_equal(old, new), "version_difference_rms": delta,
                            "wet_minus_dry_rms": rms(new - audio)}
        if program == 7:
            assert np.array_equal(new, audio) and np.array_equal(old, new), "Init is no longer dry"
        else:
            assert results[program]["wet_minus_dry_rms"] > 1e-4, (program, "Effect was bypassed")
        if program in (0, 6):
            assert delta > .0005, (program, "Combined factory chain did not change")
    return results


def serum_source(banks, preset_name, midi_name):
    import mido

    helper = banks / "Serum/_tools/host.py"
    spec = importlib.util.spec_from_file_location("serum_demo_host", helper)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    preset = banks / "ZAI_Sketches" / preset_name
    midi = banks / "ZAI_Sketches" / midi_name
    # Preserve event timings and velocities from the score, including its tempo map.
    messages = []
    position = 0.2
    for event in mido.MidiFile(midi):
        position += event.time
        if not event.is_meta:
            messages.append(event.copy(time=position))
    component = module.preset_component(preset)
    instrument = module.host.plugin()
    instrument.raw_state = module.host.with_component(component)
    instrument.reset()
    audio = instrument(messages, duration=position + 0.6, sample_rate=RATE, num_channels=2).T
    assert audio.ndim == 2 and audio.shape[1] == 2 and np.isfinite(audio).all(), preset
    peak = max_abs(audio)
    assert 0.001 < peak < 1.0 and rms(audio) > 0.001, (preset, "Serum render is silent or clipped", peak)
    expected_env = module.unpack(component)[1]["Env0"]["plainParams"]
    loaded_env = module.unpack(module.current_component())[1]["Env0"]["plainParams"]
    matched_fields = [field for field in ("kParamAttack", "kParamDecay", "kParamSustain", "kParamRelease")
                      if field in expected_env and field in loaded_env]
    assert len(matched_fields) >= 2 and all(
        np.isclose(expected_env[field], loaded_env[field], rtol=0.003, atol=0.0001) for field in matched_fields
    ), (preset, "Serum did not load the expected amplitude envelope")
    provenance = {
        "instrument": "Serum 2 VST3",
        "instrument_binary": str(module.host.SERUM2),
        "preset": str(preset), "preset_sha256": hashlib.sha256(preset.read_bytes()).hexdigest(),
        "midi": str(midi), "midi_sha256": hashlib.sha256(midi.read_bytes()).hexdigest(),
        "notes": sum(event.type == "note_on" and event.velocity > 0 for event in messages),
        "amp_envelope_fields_verified": matched_fields,
    }
    return (audio * (0.25 / peak)).astype(np.float32), provenance


def match_levels(variants):
    from render_audition import k_weighted_loudness, true_peak_estimate

    loudness = {label: k_weighted_loudness(audio) for label, audio in variants.items()}
    assert all(np.isfinite(value) for value in loudness.values()), loudness
    peaks = {label: 20 * np.log10(true_peak_estimate(audio)) for label, audio in variants.items()}
    target = float(min(-18.0, *(loudness[label] - peaks[label] - 1.5 for label in variants)))
    matched, measurements = {}, {}
    for label, audio in variants.items():
        gain = target - loudness[label]
        signal = audio.astype(np.float64) * 10**(gain / 20)
        measured = k_weighted_loudness(signal)
        peak = float(20 * np.log10(true_peak_estimate(signal)))
        assert abs(measured - target) < 0.1 and peak <= -1.49, (label, target, measured, peak)
        matched[label] = signal
        measurements[label] = {"loudness_lufs": measured, "true_peak_4x_dbtp": peak, "matching_gain_db": gain}
    return matched, measurements


def write_demos(host, plugin, previous, output, demo_dir, banks):
    demo_dir.mkdir(parents=True, exist_ok=True)
    clips = {
        "EDM_Lead": ("EDM/Lead_1.SerumPreset", "EDM/lead_1.mid"),
        "Glitchcore_Pluck": ("Glitchcore/Pluck_1.SerumPreset", "Glitchcore/pluck_1.mid"),
    }
    pause = np.zeros((round(0.4 * RATE), 2))
    settings = [
        "Output=0 dB", "Nerve=45%", "Character=64%", "Focus=47%",
        "Metal=46%", "Metal tune=480 Hz", "Material=36%",
        "Scatter=32%", "Grain size=57 ms", "Motion=24%",
        "Shadow=28%", "Decay=0.85 s", "Smear=44%", "Life=20%",
        "Scrape enabled=On", "Scrape amount=36%", "Scrape tone=62%", "Scrape chaos=44%",
        "Overdrive enabled=On", "Overdrive amount=31%", "Overdrive tone=54%", "Overdrive bass mode=Off",
        "Noise enabled=On", "White noise=On", "Pink noise=Off", "Noise pitch tracking=On",
        "Noise level=52%", "Noise tone=70%", "Noise follow=55%", "Keep attack=22%", "Keep bass=On",
    ]
    report = {"order": list(DEMO_ORDER), "pause_seconds": len(pause) / RATE,
              "plugin_parameters": settings, "sources": {}}
    for name, files in clips.items():
        dry, provenance = serum_source(banks, *files)
        dry_file = output / f"{name}_dry.wav"
        write_wave(dry_file, dry)
        variants = {"dry": dry}
        for label, bundle in (("0.7.3", previous), ("0.7.4", plugin)):
            target = output / f"{name}_full_chain_{label}_raw.wav"
            variants[label] = render(host, bundle, 7, dry_file, target, len(dry), settings)
            assert rms(variants[label] - dry) > 1e-3, (name, label, "Effects inactive")
        assert rms(variants["0.7.4"] - variants["0.7.3"]) > 1e-3, (name, "Plugin versions match")
        matched, measurements = match_levels(variants)
        for label, raw in variants.items():
            measurements[label]["raw_wet_minus_dry_rms"] = rms(raw - dry)
        comparison = np.concatenate((matched["dry"], pause, matched["0.7.3"], pause, matched["0.7.4"]))
        target = demo_dir / f"{name}_dry_0.7.3_0.7.4.wav"
        write_wave(target, comparison, subtype="PCM_24")
        provenance["full_chain_comparison"] = {"file": target.name, "versions": measurements}
        report["sources"][name] = provenance
    (demo_dir / "COMPARISONS.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, default=HOST)
    parser.add_argument("--plugin", type=Path, default=PLUGIN)
    parser.add_argument("--previous-plugin", type=Path, help="EgoNerve 0.7.3 VST3 bundle")
    parser.add_argument("--out", type=Path, default=OUTPUT)
    parser.add_argument("--demo-dir", type=Path, help="Destination for dry / 0.7.3 / 0.7.4 WAVs")
    parser.add_argument("--serum-banks", type=Path, default=BANKS)
    args = parser.parse_args()
    if args.demo_dir and not args.previous_plugin:
        parser.error("--demo-dir requires --previous-plugin")

    host, plugin, output = (path.resolve() for path in (args.host, args.plugin, args.out))
    previous = args.previous_plugin.resolve() if args.previous_plugin else None
    report = {"actual_vst3": True, "sample_rate": RATE, "plugin": plugin_identity(plugin, "0.7.4"), "checks": {}}
    if previous:
        report["previous_plugin"] = plugin_identity(previous, "0.7.3")
    output.mkdir(parents=True, exist_ok=True)
    source, regions = probe_audio()
    source_file = output / "integration_dry.wav"
    write_wave(source_file, source)
    for colour, program in PRESETS.items():
        def run(label, settings):
            return render(host, plugin, program, source_file, output / f"{colour}_{label}.wav", len(source), settings)

        muted = run("noise_disabled", noise_settings(enabled=False))
        assert np.array_equal(muted, source), (colour, "Noise off is not sample-exact", max_abs(muted - source))
        default = run("pitch_default", noise_settings())
        checks = {"noise_off_sample_exact": True, "settings": {}}
        for follow in (0, 100):
            on = run(f"pitch_on_follow_{follow}", noise_settings(tracking=True, follow=follow))
            off = run(f"pitch_off_follow_{follow}", noise_settings(tracking=False, follow=follow))
            for pitch, wet in (("on", on), ("off", off)):
                context = f"{colour}, PITCH {pitch}, FOLLOW {follow}%"
                checks["settings"][f"pitch_{pitch}_follow_{follow}"] = check_integration(source, wet, regions, context)
            if follow == 100:
                assert np.array_equal(default, on), (colour, "Factory PITCH is not on")
                checks["default_pitch_on"] = True
                checks["pitch"] = check_pitch(source, on, off, regions, colour)
        report["checks"][colour] = checks
    if previous:
        report["factory_presets"] = check_factory_presets(host, plugin, previous, output)
    destination = output / "REPORT.json"
    destination.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if args.demo_dir:
        report["serum_demos"] = write_demos(host, plugin, previous, output, args.demo_dir.resolve(), args.serum_banks)
        destination.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Integrated Noise host checks passed. Report: {destination}")


if __name__ == "__main__":
    main()
