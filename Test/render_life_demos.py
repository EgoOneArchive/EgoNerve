"""Compare Life off/on through the actual VST3, with scalar loudness matching."""
import hashlib
import importlib.util
import json
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('audition', ROOT / 'Test/render_audition.py')
audition = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audition)
host = ROOT / 'build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe'
plugin = ROOT / 'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
out = ROOT / 'Audition/v0.4/Life'
out.mkdir(parents=True, exist_ok=True)
cases = [('cowbell', 8, 'Living Metal', .8), ('synth', 9, 'Glass Thread', .7),
         ('808', 10, 'Nervous Pulse', .95), ('synth', 11, 'Worn Signal', .85)]
report = {'rendered_through': 'actual VST3', 'human_listening_approval': False,
          'vst3_sha256': hashlib.sha256((plugin / 'Contents/x86_64-win/EgoNerve.vst3').read_bytes()).hexdigest(),
          'comparisons': {}}
for source, program, name, amount in cases:
    clips = {}
    stem = name.lower().replace(' ', '_')
    for label, life in [('off', 0), ('on', amount)]:
        target = out / f'{stem}_{label}.wav'
        subprocess.run([str(host), '--render', str(plugin), str(ROOT / f'Audition/source/{source}_dry.wav'),
                        str(target), str(program), '3', f'Life={life}'], check=True, timeout=45)
        clips[label], rate = sf.read(target, always_2d=True)
        assert np.isfinite(clips[label]).all()
    levels = {label: audition.k_weighted_loudness(data) for label, data in clips.items()}
    target_lufs = -18.0
    matched = {label: data * 10 ** ((target_lufs - levels[label]) / 20) for label, data in clips.items()}
    peak = max(audition.true_peak_estimate(data) for data in matched.values())
    if peak > 10 ** (-1.5 / 20):
        target_lufs -= 20 * np.log10(peak / 10 ** (-1.5 / 20))
    matched = {label: data * 10 ** ((target_lufs - levels[label]) / 20) for label, data in clips.items()}
    compare = np.concatenate([matched['off'], np.zeros((round(rate * .4), 2)), matched['on']])
    sf.write(out / f'{stem}_compare.wav', compare, rate, subtype='PCM_24')
    difference = float(np.sqrt(np.mean((clips['on'] - clips['off']) ** 2)))
    assert difference > 1e-5, f'Life has negligible effect in {name}'
    report['comparisons'][name] = {'source': source, 'life_on': amount, 'order': ['Life off', 'Life on'],
        'segment_seconds': len(clips['on']) / rate, 'difference_rms': difference, 'target_lufs': target_lufs,
        'matching_gain_db': {label: target_lufs - levels[label] for label in clips},
        'true_peak_4x_dbtp': {label: float(20 * np.log10(audition.true_peak_estimate(data))) for label, data in matched.items()}}
(out / 'AUDIT.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
print(json.dumps(report, indent=2))
