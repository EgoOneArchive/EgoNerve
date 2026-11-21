"""Exercise note/gap noise behaviour in the actual VST3, including quiet low bass."""
import hashlib
import json
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf

root=Path(__file__).resolve().parents[1]
out=root/'Audition/v0.7.2/note_gate_host';out.mkdir(parents=True,exist_ok=True)
host=root/'build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe'
plugin=root/'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
rate=48000;lead=int(.2*rate);note=int(.15*rate);period=2*note
source=np.zeros((lead+4*period,2),dtype=np.float32)
for index,(frequency,amplitude) in enumerate([(440,.25),(60,.2),(20,.003),(880,.8)]):
    start=lead+index*period;t=np.arange(note)/rate
    wave=amplitude*np.sin(2*np.pi*frequency*t)
    source[start:start+note]=wave[:,None]
source_file=out/'notes_dry.wav';sf.write(source_file,source,rate,subtype='FLOAT')
checks=[]
for colour in ['white','pink','both']:
    for follow in [0,50,100]:
        target=out/(colour+'_'+str(follow)+'.wav')
        subprocess.run([str(host),'--render',str(plugin),str(source_file),str(target),'7','0',
            'Output=0 dB','Keep attack=0%','Keep bass=Off','Noise enabled=On','Noise level=65%',
            'Noise tone=80%','Noise follow='+str(follow)+'%',
            'White noise='+('Off' if colour=='pink' else 'On'),
            'Pink noise='+('Off' if colour=='white' else 'On')],check=True,capture_output=True,timeout=40)
        wet,sr=sf.read(target,always_2d=True)
        assert sr==rate and wet.shape==source.shape and np.isfinite(wet).all()
        assert np.all(wet[:lead]==0),'Noise exists before the first note'
        note_rms=[]
        for index in range(4):
            start=lead+index*period
            signal=wet[start+int(.04*rate):start+int(.12*rate)]-source[start+int(.04*rate):start+int(.12*rate)]
            note_rms.append(float(np.sqrt(np.mean(signal**2))))
            assert note_rms[-1]>2e-5,'Noise does not open on a note, including quiet20Hz bass'
            gap=wet[start+note+int(.1*rate):start+period]
            assert np.all(gap==0),(colour,follow,'Noise persists in an empty note gap')
        checks.append({'colour':colour,'follow':follow,'note_difference_rms':note_rms,'silent_gaps_exact_zero':True})
        if colour=='white' and follow==100:
            demo=Path.home()/'Music/EgoNerve/0.7.2';demo.mkdir(parents=True,exist_ok=True)
            sf.write(demo/'noise_notes_compare.wav',np.concatenate([source,np.zeros((int(rate*.35),2)),wet]),rate,subtype='PCM_24')
report={'version':'0.7.2','actual_vst3':True,'vst3_sha256':hashlib.sha256((plugin/'Contents/x86_64-win/EgoNerve.vst3').read_bytes()).hexdigest(),
        'quiet_20hz_bass':True,'colours_follow_cases':9,'checks':checks,'limitation':'Audio input activity; no direct Piano Roll MIDI events'}
(out/'REPORT.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps({'version':'0.7.2','actual_vst3':True,'cases':9,'quiet_20hz_bass':True,'silent_gaps_exact_zero':True}))
