"""Prepare real CC0 object recordings and estimate their dominant resonances.

These are recordings of object impacts, not calibrated room/space IRs.
Raw public previews and their source pages stay in Music/EgoNerve/_source_recordings.
"""
from pathlib import Path
import hashlib,json,math
import numpy as np
from scipy import signal
import soundfile as sf

ROOT=Path(__file__).resolve().parents[1]
RAW=Path.home()/'Music/EgoNerve/_source_recordings'
OUT=ROOT/'Assets'
OUT.mkdir(exist_ok=True)
sources=json.loads((RAW/'SOURCES.json').read_text())
prepared=[]
models=[]
for source in sources:
    audio,rate=sf.read(source['path'],always_2d=True)
    audio=audio.mean(axis=1)
    divisor=math.gcd(rate,48000)
    audio=signal.resample_poly(audio,48000//divisor,rate//divisor)
    audio=signal.sosfilt(signal.butter(3,100,fs=48000,btype='highpass',output='sos'),audio)
    hop=480;frames=len(audio)//hop
    energy=np.sqrt(np.square(audio[:frames*hop].reshape(frames,hop)).mean(axis=1))
    peaks,_=signal.find_peaks(energy,distance=50,prominence=max(1e-5,float(energy.max())*.06))
    if not len(peaks):peaks=np.array([int(energy.argmax())])
    choices=[]
    for peak in peaks:
        start=max(0,int(peak*hop)-960)
        sample=audio[start:start+48000]
        if len(sample)<12000:continue
        spectrum=np.abs(np.fft.rfft(sample[1440:1440+16384]*np.hanning(min(16384,len(sample)-1440)),32768))
        frequencies=np.fft.rfftfreq(32768,1/48000)
        candidates,_=signal.find_peaks(spectrum,distance=24,prominence=max(1e-8,spectrum.max()*.015))
        candidates=[i for i in candidates if 180<frequencies[i]<8500]
        if len(candidates)<8:continue
        strongest=sorted(candidates,key=lambda i:spectrum[i],reverse=True)[:8]
        tonal=sum(float(spectrum[i]**2) for i in strongest)/(float(np.square(spectrum).sum())+1e-20)
        # Prefer a sharp attack followed by a clearly resonant decay.
        early=np.sqrt(np.square(sample[:2400]).mean())
        late=np.sqrt(np.square(sample[12000:24000]).mean())
        score=tonal*min(8,float(early/max(late,1e-9)))
        choices.append((score,start,sample,strongest,frequencies,spectrum))
    if not choices:raise RuntimeError('Could not identify a usable recorded impact')
    _,start,sample,peaks,frequencies,spectrum=max(choices,key=lambda item:item[0])
    sample=sample[:43200].copy()
    sample*=np.minimum(1,np.arange(len(sample))/96)*np.minimum(1,(len(sample)-1-np.arange(len(sample)))/1440)
    sample=signal.sosfiltfilt(signal.butter(6,5500,fs=48000,output='sos'),sample)
    sample*=0.8/max(1e-12,float(np.abs(sample).max()))
    selected=sorted(peaks,key=lambda i:frequencies[i])
    values=[]
    for peak in selected:
        frequency=float(frequencies[peak])
        filtered=signal.sosfilt(signal.butter(2,[max(100,frequency-35),frequency+35],fs=48000,btype='bandpass',output='sos'),sample)
        bins=len(filtered)//480
        envelope=np.sqrt(np.square(filtered[:bins*480].reshape(bins,480)).mean(axis=1))
        begin=int(envelope[:20].argmax());indices=np.arange(begin,min(bins,begin+55))
        db=20*np.log10(np.maximum(envelope[indices],1e-9))
        keep=(db>float(db.max())-38)&(db<float(db.max())-2)
        slope=np.polyfit(indices[keep]*.01,db[keep],1)[0] if keep.sum()>6 else -100
        decay=float(np.clip(-60/slope if slope<-5 else .35,.08,2.5))
        values.append({'frequency_hz':frequency,'weight':float(spectrum[peak]),'t60_estimate_seconds':decay})
    weights=np.array([value['weight'] for value in values]);weights/=np.sqrt(np.mean(weights**2))
    fundamental=values[0]['frequency_hz']
    for value,weight in zip(values,weights):
        value['weight']=float(np.clip(weight,.2,2.0));value['ratio']=value['frequency_hz']/fundamental
    destination=OUT/(source['key']+'.wav')
    sf.write(destination,sample,48000,subtype='PCM_16')
    record=source|{'excerpt_start_seconds':start/48000,'excerpt_duration_seconds':len(sample)/48000,
        'prepared_file':destination.name,'prepared_sha256':hashlib.sha256(destination.read_bytes()).hexdigest(),
        'processing':'mono, DC/low cut, fades, 5.5 kHz antialias lowpass, peak-normalized, 48 kHz PCM16',
        'reference_frequency_hz':fundamental,'resonances':values,
        'analysis_limit':'Spectral peak and decay estimates from recordings, not calibrated impulse-response measurements'}
    prepared.append(record);models.append(values)
(OUT/'SOURCES.json').write_text(json.dumps(prepared,indent=2)+'\n',encoding='utf-8')
header=['// Generated from real CC0 object recordings; see Assets/SOURCES.json.','#pragma once','#include <array>','namespace nerve::recorded {','struct Model { std::array<double,8> ratio,weight,decay; };','inline const std::array<Model,2> models{{']
for values in models:
    arrays=[]
    for key in ('ratio','weight','t60_estimate_seconds'):arrays.append('{'+','.join(f'{value[key]:.9f}' for value in values)+'}')
    header.append('    {'+','.join(arrays)+'},')
header+=['}};','}']
(ROOT/'Source/RecordedModels.h').write_text('\n'.join(header)+'\n',encoding='utf-8')
print(json.dumps([{'source':row['key'],'excerpt_start':row['excerpt_start_seconds'],'base_hz':row['reference_frequency_hz'],'bytes':(OUT/row['prepared_file']).stat().st_size} for row in prepared],indent=2))
