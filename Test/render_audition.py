"""Render and level-match the actual streaming C++ prototype on three local sources."""
from __future__ import annotations
import argparse
import ctypes
from fractions import Fraction
import hashlib
import json
import math
import time
from pathlib import Path

import mido
import numpy as np
from scipy import signal
import soundfile as sf

ROOT = Path(__file__).resolve().parents[1]
SR = 48000
DURATION = 4.4


def load(path):
    audio, rate = sf.read(path, dtype='float64', always_2d=True)
    if rate != SR:
        divisor = math.gcd(rate, SR)
        audio = signal.resample_poly(audio, SR // divisor, rate // divisor, axis=0)
    if audio.shape[1] == 1:
        audio = np.repeat(audio, 2, axis=1)
    return audio[:, :2]


def pitched(audio, semitones):
    ratio = Fraction(2 ** (-semitones / 12)).limit_denominator(2048)
    return signal.resample_poly(audio, ratio.numerator, ratio.denominator, axis=0)


def place(destination, sample, start, duration, gain=1):
    offset = int(round(start * SR))
    count = min(len(sample), int(round(duration * SR)), len(destination) - offset)
    if count <= 0:
        return
    voice = sample[:count].copy() * gain
    fade = min(int(SR * 0.005), count // 3)
    if fade:
        voice[:fade] *= np.linspace(0, 1, fade)[:, None]
        voice[-fade:] *= np.linspace(1, 0, fade)[:, None]
    destination[offset:offset + count] += voice


def headroom(audio):
    result = np.zeros((round(DURATION * SR), 2))
    count = min(len(audio), len(result))
    result[:count] = audio[:count]
    fade = min(480, count // 2)
    result[:fade] *= np.linspace(0, 1, fade)[:, None]
    result[-fade:] *= np.linspace(1, 0, fade)[:, None]
    peak = np.abs(result).max()
    if peak > 0:
        result *= 0.25 / peak
    return result.astype(np.float32)


def k_weighted_loudness(audio):
    # BS.1770 K-weighting coefficients for this exporter's fixed 48 kHz rate.
    weighted = signal.lfilter([1.53512485958697, -2.69169618940638, 1.19839281085285],
                             [1, -1.69065929318241, 0.73248077421585], audio, axis=0)
    weighted = signal.lfilter([1, -2, 1], [1, -1.99004745483398, 0.99007225036621], weighted, axis=0)
    block, hop = 19200, 4800
    energy = np.array([np.square(weighted[i:i + block]).mean(axis=0).sum()
                       for i in range(0, len(audio) - block + 1, hop)])
    loudness = -0.691 + 10 * np.log10(np.maximum(energy, 1e-30))
    absolute = energy[loudness > -70]
    if not len(absolute):
        return -np.inf
    relative = -0.691 + 10 * np.log10(absolute.mean()) - 10
    accepted = energy[(loudness > -70) & (loudness > relative)]
    return float(-0.691 + 10 * np.log10(accepted.mean()))


def true_peak_estimate(audio):
    return float(np.abs(signal.resample_poly(audio, 4, 1, axis=0)).max())


class Core:
    def __init__(self):
        self.library = ctypes.CDLL(str(ROOT / 'build/Release/EgoNerveCore.dll'))
        self.library.nerve_create.argtypes = [ctypes.c_double]
        self.library.nerve_create.restype = ctypes.c_void_p
        for name in ('nerve_destroy', 'nerve_reset'):
            getattr(self.library, name).argtypes = [ctypes.c_void_p]
        self.library.nerve_set.argtypes = [ctypes.c_void_p] + [ctypes.c_double] * 4
        self.library.nerve_process.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int]

    def render(self, audio, parameters):
        source = np.ascontiguousarray(audio, dtype=np.float32)
        output = np.empty_like(source)
        engine = self.library.nerve_create(SR)
        if not engine:
            raise RuntimeError('Could not create C++ DSP instance')
        try:
            self.library.nerve_set(engine, *(parameters[key] for key in ('amount', 'character', 'focus', 'attack')))
            self.library.nerve_reset(engine)
            self.library.nerve_process(engine, source.ctypes.data, output.ctypes.data, len(audio))
        finally:
            self.library.nerve_destroy(engine)
        assert np.isfinite(output).all()
        return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--music', type=Path, required=True)
    parser.add_argument('--cowbell', type=Path, required=True)
    args = parser.parse_args()
    out = ROOT / 'Audition'
    source_dir = out / 'source'
    source_dir.mkdir(parents=True, exist_ok=True)
    midi = args.music / '!Egoistyle/MIDI/Phonk/phonk_12.mid'
    cowbell = load(args.cowbell)
    cowbell_clip = np.zeros((round(DURATION * SR), 2))
    score = mido.MidiFile(midi)
    pending, notes, ticks = {}, [], 0
    for event in mido.merge_tracks(score.tracks):
        ticks += event.time
        beat = ticks / score.ticks_per_beat
        if event.type == 'note_on' and event.velocity:
            pending[(event.channel, event.note)] = (beat, event.velocity)
        elif event.type == 'note_off' or event.type == 'note_on' and not event.velocity:
            start = pending.pop((event.channel, event.note), None)
            if start and start[0] < 8:
                notes.append((start[0], min(beat, 8) - start[0], event.note, start[1]))
    cache = {}
    beat_seconds = 60 / 132
    for start, length, pitch, velocity in notes:
        if pitch not in cache:
            cache[pitch] = pitched(cowbell, pitch - 60)
        place(cowbell_clip, cache[pitch], 0.25 + start * beat_seconds,
              length * beat_seconds, (velocity / 127) ** 1.2)
    candidates = [p for p in args.music.rglob('necro 808 2.wav') if 'OLD' not in p.parts]
    if len(candidates) != 1:
        raise RuntimeError('Expected exactly one local necro 808 sample')
    bass_file = candidates[0]
    bass_sample = load(bass_file)
    bass = np.zeros_like(cowbell_clip)
    for start, duration, shift in ((0.25, 1.15, 0), (1.65, 0.8, 3), (2.85, 1.25, -2)):
        place(bass, pitched(bass_sample, shift), start, duration)
    synth_file = source_dir / 'synth_serum.wav'
    synth = load(synth_file)
    sources = {'cowbell': headroom(cowbell_clip), 'synth': headroom(synth), '808': headroom(bass)}
    core = Core()
    report = {'sample_rate': SR, 'prototype': 'C++ streaming core 0.1, not an installed VST3',
              'source_files_unchanged': True, 'sources': {}, 'order': ['original', 'soft', 'strong'],
              'level_matching': 'Scalar per variant, gated K-weighted loudness; no compression or limiter',
              'reference': 'Hoffman/Cook, DAFx 2008; original parallel residual/attack-protection implementation',
              'human_listening_approval': False, 'variants': {}}
    provenance = {'cowbell': [args.cowbell, midi], '808': [bass_file],
                  'synth': [synth_file, args.music / '!Egoistyle/Serum/Synth/Synth_23.fxp']}
    all_comparisons = []
    for name, source in sources.items():
        sf.write(source_dir / (name + '_dry.wav'), source, SR, subtype='FLOAT')
        focus = 0.25 if name == '808' else 0.5
        presets = {'original': {'amount': 0, 'character': 0.5, 'focus': focus, 'attack': 1},
                   'soft': {'amount': 0.55, 'character': 0.32, 'focus': focus, 'attack': 1},
                   'strong': {'amount': 0.95, 'character': 0.94, 'focus': focus, 'attack': 1}}
        started = time.perf_counter()
        raw = {kind: core.render(source, parameters) for kind, parameters in presets.items()}
        assert np.array_equal(raw['original'], source)
        elapsed = time.perf_counter() - started
        loudness = {kind: k_weighted_loudness(audio) for kind, audio in raw.items()}
        target = -18.0
        provisional = {kind: audio * 10 ** ((target - loudness[kind]) / 20) for kind, audio in raw.items()}
        peak = max(true_peak_estimate(audio) for audio in provisional.values())
        if peak > 10 ** (-1.5 / 20):
            target -= 20 * np.log10(peak / 10 ** (-1.5 / 20))
        matched = {kind: audio.astype(np.float64) * 10 ** ((target - loudness[kind]) / 20)
                   for kind, audio in raw.items()}
        variants = {}
        for kind, audio in matched.items():
            measured = k_weighted_loudness(audio)
            peak = 20 * np.log10(max(1e-20, true_peak_estimate(audio)))
            assert abs(measured - target) < 0.08 and peak <= -1.45
            sf.write(out / (name + '_' + kind + '.wav'), audio, SR, subtype='PCM_24')
            sf.write(source_dir / (name + '_' + kind + '_raw.wav'), raw[kind], SR, subtype='FLOAT')
            variants[kind] = {'parameters': presets[kind], 'loudness_lufs': measured,
                              'true_peak_4x_dbtp': peak, 'matching_gain_db': target - loudness[kind],
                              'raw_difference_rms': float(np.sqrt(np.mean((raw[kind] - source) ** 2)))}
        gap = np.zeros((round(SR * 0.35), 2))
        comparison = np.concatenate([matched['original'], gap, matched['soft'], gap, matched['strong']])
        sf.write(out / (name + '_compare.wav'), comparison, SR, subtype='PCM_24')
        all_comparisons.extend([comparison, np.zeros((SR, 2))])
        report['sources'][name] = [{'path': str(p), 'sha256': hashlib.sha256(p.read_bytes()).hexdigest()}
                                   for p in provenance[name]]
        report['variants'][name] = variants
        report['variants'][name]['three_renders_seconds'] = elapsed
        report['variants'][name]['target_lufs'] = target
    sf.write(out / 'EgoNerve_demo.wav', np.concatenate(all_comparisons[:-1]), SR, subtype='PCM_24')
    (out / 'AUDIT.json').write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    print(json.dumps({'files': [str(out / (name + '_compare.wav')) for name in sources],
                      'order': report['order'], 'loudness_match': 'within 0.08 LU', 'peak_limit_dbtp': -1.45}, indent=2))


if __name__ == '__main__':
    main()
