"""Verify unaffected presets against0.7.1; White/Pink now intentionally close in gaps."""
import hashlib
import json
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf

ROOT = Path(__file__).resolve().parents[1]
host = ROOT / 'build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe'
old = Path('C:/Program Files/Common Files/VST3/EgoNerve.vst3')
new = ROOT / 'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
previous = json.loads((ROOT / 'BUILD_STATUS.json').read_text(encoding='utf-8'))
binary = 'Contents/x86_64-win/EgoNerve.vst3'
old_hash = hashlib.sha256((old / binary).read_bytes()).hexdigest()
assert previous['version'] == '0.7.1' and old_hash == previous['vst3_sha256'], 'Run before replacing the previous installed VST3'
out = ROOT / 'Audition/v0.7.2/legacy_comparison'
out.mkdir(parents=True, exist_ok=True)
checks = []
for program in range(18):
    clips = []
    for label, bundle in [('previous', old), ('current', new)]:
        target = out / f'{program}_{label}.wav'
        subprocess.run([str(host), '--render', str(bundle), str(ROOT / 'Audition/source/cowbell_dry.wav'),
                        str(target), str(program), '3'], check=True, timeout=45)
        data, rate = sf.read(target, always_2d=True)
        clips.append(data)
    maximum = float(np.max(np.abs(clips[0] - clips[1])))
    equal = bool(np.array_equal(*clips))
    checks.append({'program': program, 'byte_identical_float_audio': equal, 'maximum_difference': maximum})
    if program not in (12,13):assert equal, f'Unaffected preset {program} changed: max difference {maximum}'
    else:assert not equal, f'Input-gated Noise preset {program} did not change'
report = {'previous_version': previous['version'], 'previous_sha256': old_hash,
          'current_sha256': hashlib.sha256((new / binary).read_bytes()).hexdigest(), 'checks': checks}
(out / 'REPORT.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
print(json.dumps(report, indent=2))
