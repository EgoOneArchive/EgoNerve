"""Audition only Metal: original input, previous body, new input transform."""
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
new = ROOT / 'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
old = Path('C:/Program Files/Common Files/VST3/EgoNerve.vst3')
previous = json.loads((ROOT / 'BUILD_STATUS.json').read_text(encoding='utf-8'))
binary = 'Contents/x86_64-win/EgoNerve.vst3'
assert previous['version'] == '0.4.0' and hashlib.sha256((old / binary).read_bytes()).hexdigest() == previous['vst3_sha256']
out = ROOT / 'Audition/v0.5/Metal'
out.mkdir(parents=True, exist_ok=True)
report = {'version': '0.5.0', 'rendered_through': 'actual VST3', 'human_listening_approval': False,
          'previous_vst3_sha256': previous['vst3_sha256'],
          'current_vst3_sha256': hashlib.sha256((new / binary).read_bytes()).hexdigest(),
          'settings': {'preset': 'Init', 'metal': 1, 'other_layers': 0, 'attack': 0, 'protect': 1, 'life': 0, 'output_db': 0, 'tune': 440, 'material': .25},
          'comparisons': {}}
for source in ('cowbell', 'synth', '808'):
    clips = {}
    for label, bundle in [('previous', old), ('current', new)]:
        target = out / f'{source}_{label}.wav'
        subprocess.run([str(host), '--render', str(bundle), str(ROOT / f'Audition/source/{source}_dry.wav'),
                        str(target), '7', '3', 'Metal=1', 'Metal tune=440', 'Material=0.25',
                        'Keep attack=0', 'Keep bass=1', 'Life=0'], check=True, timeout=45)
        clips[label], rate = sf.read(target, always_2d=True)
    raw, raw_rate = sf.read(ROOT / f'Audition/source/{source}_dry.wav', always_2d=True)
    assert raw_rate == rate
    clips['original'] = np.zeros_like(clips['current'])
    clips['original'][:len(raw)] = raw
    levels = {key: audition.k_weighted_loudness(value) for key, value in clips.items()}
    target_lufs = -18.0
    matched = {key: value * 10 ** ((target_lufs - levels[key]) / 20) for key, value in clips.items()}
    peak = max(audition.true_peak_estimate(value) for value in matched.values())
    if peak > 10 ** (-1.5 / 20):
        target_lufs -= 20 * np.log10(peak / 10 ** (-1.5 / 20))
    matched = {key: value * 10 ** ((target_lufs - levels[key]) / 20) for key, value in clips.items()}
    gap = np.zeros((round(rate * .4), 2))
    sf.write(out / f'{source}_compare.wav', np.concatenate([matched['original'], gap, matched['current']]), rate, subtype='PCM_24')
    sf.write(out / f'{source}_before_after.wav', np.concatenate([matched['previous'], gap, matched['current']]), rate, subtype='PCM_24')
    report['comparisons'][source] = {'segment_seconds': len(clips['current']) / rate,
        'compare_order': ['original', 'new Metal'], 'before_after_order': ['old Metal', 'new Metal'],
        'target_lufs': target_lufs, 'matching_gain_db': {key: target_lufs - levels[key] for key in clips},
        'true_peak_4x_dbtp': {key: float(20 * np.log10(audition.true_peak_estimate(value))) for key, value in matched.items()}}
(out / 'AUDIT.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
print(json.dumps(report, indent=2))
