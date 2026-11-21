"""Verify that the real VST3 receives and applies all seven power parameters."""
import json
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf

root=Path(__file__).resolve().parents[1]
host=root/'build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe'
plugin=root/'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
source=root/'Audition/source/synth_dry.wav'
out=root/'Audition/v0.7.1/power_host';out.mkdir(parents=True,exist_ok=True)
dry,rate=sf.read(source,always_2d=True)
cases=[('nerve','Nerve','Nerve enabled'),('metal','Metal','Metal enabled'),
       ('scatter','Scatter','Scatter enabled'),('memory','Shadow','Memory enabled'),
       ('noise','Noise level','Noise enabled'),('scrape','Scrape amount','Scrape enabled'),
       ('overdrive','Overdrive amount','Overdrive enabled')]
checks=[]
for name,amount,power in cases:
    results={}
    for enabled in [True,False]:
        target=out/(name+('_on.wav' if enabled else '_off.wav'))
        subprocess.run([str(host),'--render',str(plugin),str(source),str(target),'7','0',
                        'Output=0 dB','Keep attack=0%','Keep bass=Off',amount+'=70%',power+('=On' if enabled else '=Off')],
                       check=True,capture_output=True,timeout=40)
        wet,wet_rate=sf.read(target,always_2d=True)
        assert wet_rate==rate and len(wet)==len(dry) and np.isfinite(wet).all()
        results[enabled]=float(np.sqrt(np.mean((wet[int(rate*.6):]-dry[int(rate*.6):])**2)))
    assert results[True]>1e-4,(name,'ON did not reach the actual VST3 processor',results)
    assert results[False]<1e-7,(name,'OFF did not mute the actual VST3 processor',results)
    checks.append({'layer':name,'on_difference_rms':results[True],'off_difference_rms':results[False]})
report={'all_seven_real_vst3_power_parameters':True,'checks':checks}
(out/'REPORT.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps(report,indent=2))
