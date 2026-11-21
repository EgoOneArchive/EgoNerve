"""Render the new modules through the actual VST3 and export matched A/B clips."""
import hashlib
import importlib.util
import json
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('audition',ROOT/'Test/render_audition.py')
audition=importlib.util.module_from_spec(spec);spec.loader.exec_module(audition)
host=ROOT/'build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe'
plugin=ROOT/'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
out=Path.home()/'Music/EgoNerve/0.7';out.mkdir(parents=True,exist_ok=True)
cases=[('white_noise','synth_dry',12),('pink_noise','synth_dry',13),
       ('metal_scrape','cowbell_dry',14),('rust_bass','808_dry',15),
       ('broken_lead','synth_dry',16),('bass_overload','808_dry',17)]
report={'version':'0.7.0','vst3_sha256':hashlib.sha256((plugin/'Contents/x86_64-win/EgoNerve.vst3').read_bytes()).hexdigest(),
        'rendered_through':'actual VST3','human_listening_acceptance':False,'cases':[]}
for name,source,program in cases:
    source_file=ROOT/'Audition/source'/(source+'.wav');wet_file=out/(name+'_wet.wav')
    subprocess.run([str(host),'--render',str(plugin),str(source_file),str(wet_file),str(program),'1'],check=True,timeout=45)
    dry,rate=sf.read(source_file,always_2d=True);wet,wet_rate=sf.read(wet_file,always_2d=True)
    assert rate==wet_rate==48000 and np.isfinite(wet).all()
    original=np.zeros_like(wet);original[:len(dry)]=dry
    signals={'original':original,'processed':wet}
    loudness={k:audition.k_weighted_loudness(v) for k,v in signals.items()}
    target=-18.0
    normalized={k:v*10**((target-loudness[k])/20) for k,v in signals.items()}
    maximum=max(audition.true_peak_estimate(v) for v in normalized.values())
    ceiling=10**(-1.5/20)
    if maximum>ceiling:target-=20*np.log10(maximum/ceiling)
    normalized={k:v*10**((target-loudness[k])/20) for k,v in signals.items()}
    sf.write(out/(name+'_compare.wav'),np.concatenate([normalized['original'],np.zeros((19200,2)),normalized['processed']]),rate,subtype='PCM_24')
    difference=float(np.sqrt(np.mean(np.square(original-wet))))
    assert difference>1e-4,'New preset does not alter input'
    report['cases'].append({'name':name,'program':program,'source':source,'order':['original','processed'],
        'difference_rms':difference,'raw_peak':float(np.max(np.abs(wet))),'target_lufs':target,
        'true_peak_dbtp':{k:float(20*np.log10(audition.true_peak_estimate(v))) for k,v in normalized.items()}})
(out/'AUDIO_AUDIT.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps(report,indent=2))
