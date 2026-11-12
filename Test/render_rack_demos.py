"""Audition the compiled VST3 itself, not a separate approximation."""
import importlib.util
import json,re
from pathlib import Path
import subprocess
import numpy as np
import soundfile as sf

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('audition',ROOT/'Test/render_audition.py')
audition=importlib.util.module_from_spec(spec);spec.loader.exec_module(audition)
host=ROOT/'build/EgoNerveHost_artefacts/Release/EgoNerveHost.exe'
plugin=ROOT/'build/EgoNerve_artefacts/Release/VST3/EgoNerve.vst3'
version=re.search(r'project\(EgoNerve VERSION ([\d.]+)',(ROOT/'CMakeLists.txt').read_text()).group(1)
out=ROOT/('Audition/v'+'.'.join(version.split('.')[:2]))
out.mkdir(parents=True,exist_ok=True)
report={'version':version,'rendered_through':'actual VST3 binary in JUCE host','human_listening_approval':False,'comparisons':{}}
cases=(('cowbell',0,'Rust Bell'),('synth',2,'Haunted Lead'),('808',3,'Hollow 808'))
for source,program,name in cases:
    dry_file=ROOT/('Audition/source/'+source+'_dry.wav')
    processed=out/(source+'_processed.wav')
    subprocess.run([str(host),'--render',str(plugin),str(dry_file),str(processed),str(program),'3'],check=True,timeout=45)
    dry,rate=sf.read(dry_file,always_2d=True);wet,rate=sf.read(processed,always_2d=True)
    original=np.zeros_like(wet);original[:len(dry)]=dry
    values={'original':original,'processed':wet}
    levels={key:audition.k_weighted_loudness(value) for key,value in values.items()}
    target=-18.0
    normalized={key:value*10**((target-levels[key])/20) for key,value in values.items()}
    peak=max(audition.true_peak_estimate(value) for value in normalized.values())
    if peak>10**(-1.5/20):target-=20*np.log10(peak/10**(-1.5/20))
    normalized={key:value*10**((target-levels[key])/20) for key,value in values.items()}
    gap=np.zeros((round(rate*.4),2))
    compare=np.concatenate([normalized['original'],gap,normalized['processed']])
    sf.write(out/(source+'_compare.wav'),compare,rate,subtype='PCM_24')
    report['comparisons'][source]={'preset':name,'program':program,'segment_seconds':len(wet)/rate,'order':['original','processed'],'target_lufs':target,
        'matching_gain_db':{key:target-levels[key] for key in values},'source_difference_rms':float(np.sqrt(np.mean((original-wet)**2))),
        'true_peak_4x_dbtp':{key:float(20*np.log10(audition.true_peak_estimate(value))) for key,value in normalized.items()}}
(out/'AUDIT.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
print(json.dumps(report,indent=2))
