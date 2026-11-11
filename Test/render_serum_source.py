"""Recreate the audition's Serum source without the old helper's quadratic encoding loop."""
import argparse
import importlib.util
import json
from pathlib import Path
import numpy as np
import soundfile as sf

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--music', type=Path, required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('serum_render', args.music / 'tools/serum_render.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


def fast_encode(data):
    size = len(data)
    source = np.frombuffer(data + b'\0' * ((-size) % 3), dtype=np.uint8).astype(np.uint32)
    values = source[0::3] | (source[1::3] << 8) | (source[2::3] << 16)
    indices = np.column_stack([values & 63, (values >> 6) & 63, (values >> 12) & 63,
                               (values >> 18) & 63]).reshape(-1)[:(size * 8 + 5) // 6]
    alphabet = np.frombuffer(module.TABLE.encode('ascii'), dtype=np.uint8)
    return str(size) + '.' + alphabet[indices].tobytes().decode('ascii')


for size in range(130):
    data = bytes((i * 117 + 31) % 256 for i in range(size))
    assert fast_encode(data) == module.jenc(data)
module.jenc = fast_encode
preset = args.music / '!Egoistyle/Serum/Synth/Synth_23.fxp'
module.plugin()
audio = module.render(preset.read_bytes()[60:], notes=((60, 0.10, 0.95), (63, 1.1, 1.75),
                                                       (67, 1.9, 2.7), (65, 2.85, 3.8)), seconds=4.4, sr=48000)
assert np.isfinite(audio).all() and float(np.abs(audio).max()) > 0.001
out = root / 'Audition/source'
out.mkdir(parents=True, exist_ok=True)
sf.write(out / 'synth_serum.wav', audio.T, 48000, subtype='FLOAT')
(out / 'synth_source.json').write_text(json.dumps({'preset': str(preset),
    'origin': 'Real Serum 2 VST3 offline render using an existing user preset',
    'notes_midi': [60, 63, 67, 65], 'metrics': module.describe(audio, 48000),
    'fast_state_encoding_matches_original': True}, ensure_ascii=False, indent=2), encoding='utf-8')
