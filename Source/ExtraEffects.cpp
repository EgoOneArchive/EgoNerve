#include "ExtraEffects.h"
#include "RecordedModels.h"
#include <algorithm>
#include <cmath>

namespace nerve {
namespace {
constexpr double pi=3.14159265358979323846;
double supportedRate(double rate){return std::isfinite(rate)&&rate>=8000&&rate<=384000?rate:48000;}
float unit(float v,float fallback){return std::isfinite(v)?std::clamp(v,0.f,1.f):fallback;}
double finiteSample(float v){return std::isfinite(v)?double(v):0.0;}
double lerp(double a,double b,double fraction){return a+fraction*(b-a);}
double roundFold(double x){
    // Bounded, continuous folding. Oversampling reduces (but cannot eliminate)
    // aliasing in this deliberately abrasive nonlinear transfer function.
    return std::asin(std::sin(x))*(2/pi);
}
}

double ExtraEffects::Biquad::tick(double input,int channel){
    const double output=b0*input+z1[std::size_t(channel)];
    z1[std::size_t(channel)]=b1*input-a1*output+z2[std::size_t(channel)];
    z2[std::size_t(channel)]=b2*input-a2*output;
    if(std::abs(z1[std::size_t(channel)])<1e-25)z1[std::size_t(channel)]=0;
    if(std::abs(z2[std::size_t(channel)])<1e-25)z2[std::size_t(channel)]=0;
    return output;
}
void ExtraEffects::Biquad::highpass(double sampleRate,double frequency){
    const double w=2*pi*std::clamp(frequency,5.0,sampleRate*.40)/sampleRate;
    const double cosine=std::cos(w),alpha=std::sin(w)/std::sqrt(2.0),a0=1+alpha;
    b0=(1+cosine)/(2*a0);b1=-(1+cosine)/a0;b2=b0;
    a1=-2*cosine/a0;a2=(1-alpha)/a0;
}
void ExtraEffects::Biquad::lowpass(double sampleRate,double frequency,double q){
    const double angle=2*pi*frequency/sampleRate;
    const double cosine=std::cos(angle),alpha=std::sin(angle)/(2*q);
    const double a0=1+alpha;
    b0=(1-cosine)/(2*a0);b1=2*b0;b2=b0;
    a1=-2*cosine/a0;a2=(1-alpha)/a0;
}
double ExtraEffects::OnePole::tick(double input,int channel){
    auto& state=memory[std::size_t(channel)];state+=coefficient*(input-state);
    if(std::abs(state)<1e-25)state=0;
    return state;
}
void ExtraEffects::OnePole::lowpass(double sampleRate,double frequency){
    coefficient=1-std::exp(-2*pi*std::clamp(frequency,5.0,sampleRate*.45)/sampleRate);
}
double ExtraEffects::DCBlock::tick(double input,int channel){
    const auto ch=std::size_t(channel);
    double output=input-previousInput[ch]+pole*previousOutput[ch];
    if(std::abs(output)<1e-25)output=0;
    previousInput[ch]=input;previousOutput[ch]=output;return output;
}

ExtraEffects::PitchTracker::PitchTracker(double sampleRate,Band pitchBand):band(pitchBand){
    double windowSeconds=.022,hopSeconds=.008;
    if(band==Band::sub){
        stride=std::max(1,int(std::round(sampleRate/1600)));
        minimumHz=8;maximumHz=44;
        windowSeconds=.070;hopSeconds=.016;
    }else if(band==Band::high){
        // Preserve enough samples per cycle to reach MIDI 127 at normal DAW rates.
        stride=std::max(1,int(sampleRate/40000));
        minimumHz=1900;maximumHz=12650;
        windowSeconds=.008;hopSeconds=.009;
    }else{
        stride=std::max(1,int(std::round(sampleRate/12000)));
        minimumHz=28;maximumHz=2400;
    }
    analysisRate=sampleRate/stride;
    window=int(std::round(analysisRate*windowSeconds));
    hop=int(std::round(analysisRate*hopSeconds));
    longestLag=int(std::ceil(analysisRate/minimumHz));
    maximumHz=std::min(maximumHz,analysisRate*.44);
    if(band==Band::high){
        filterCount=stride>1?3:0;
        const double cutoff=std::min(15000.0,analysisRate*.38);
        antiAlias[0].lowpass(sampleRate,cutoff,.5176381);
        antiAlias[1].lowpass(sampleRate,cutoff,.7071068);
        antiAlias[2].lowpass(sampleRate,cutoff,1.9318517);
    }else{
        const double cutoff=std::min(band==Band::sub?240.0:3200.0,analysisRate*.37);
        antiAlias[0].lowpass(sampleRate,cutoff,.5411961);
        antiAlias[1].lowpass(sampleRate,cutoff,1.306563);
    }
}

void ExtraEffects::PitchTracker::reset(){
    // Old history is excluded by filled and overwritten on the next note.
    for(auto& filter:antiAlias)filter.clear();
    phase=position=filled=elapsed=missedFrames=0;
    frequency=singleToneHz=pending=accumulatedPower=0;
}

void ExtraEffects::PitchTracker::push(std::array<float,2> input){
    const bool store=++phase==stride;
    for(int channel=0;channel<2;++channel){
        double sample=std::clamp(finiteSample(input[std::size_t(channel)]),-16.0,16.0);
        accumulatedPower+=sample*sample;
        for(int i=0;i<filterCount;++i)sample=antiAlias[std::size_t(i)].tick(sample,channel);
        if(store){
            auto& buffer=history[std::size_t(channel)];
            buffer[std::size_t(position)]=buffer[std::size_t(position+historySize)]=float(sample);
        }
    }
    if(!store)return;
    phase=0;
    inputPower[std::size_t(position)]=inputPower[std::size_t(position+historySize)]=float(accumulatedPower/stride);
    accumulatedPower=0;
    position=(position+1)%historySize;
    filled=std::min(filled+1,historySize);
    if(++elapsed<hop)return;
    elapsed=0;

    const double candidate=estimate(singleToneHz);
    if(candidate>0 && frequency>0 && std::abs(candidate-frequency)<.025*frequency){
        frequency=lerp(frequency,candidate,.45);
        pending=0;
        missedFrames=0;
    }else if(candidate>0 && pending>0 && std::abs(candidate-pending)<.05*pending){
        frequency=candidate;
        pending=0;
        missedFrames=0;
    }else{
        pending=candidate;
        // Drop a stale note even when every frame suggests a different pitch.
        if(frequency>0 && ++missedFrames>=(candidate==0?2:3))frequency=0;
    }
}

double ExtraEffects::PitchTracker::estimate(double& directPitch) const{
    directPitch=0;
    const int lastLag=std::min(longestLag+1,filled-window-2);
    if(lastLag<=2)return 0;
    const int start=historySize+position-window;
    const float* left=history[0].data()+start;
    const float* right=history[1].data()+start;
    double sumLeft=0,sumRight=0,power=0,rawPower=0;
    for(int i=0;i<window;++i){
        sumLeft+=left[i];sumRight+=right[i];power+=left[i]*left[i]+right[i]*right[i];
        rawPower+=inputPower[std::size_t(start+i)];
    }
    const double acPower=power-(sumLeft*sumLeft+sumRight*sumRight)/window;
    // Reject near-DC and residual aliases when nearly all power was removed
    // before downsampling. A quiet but genuinely periodic bass still passes.
    if(acPower<std::max(window*1e-10,rawPower*.0025))return 0;

    if(band==Band::high){
        // A single bright partial can have fewer than four samples per
        // cycle. Its second-order recurrence estimates the shortest period
        // directly, including out-of-range tones that must not fold down.
        double centerPower=0,neighborPower=0,dot=0;
        for(int channel=0;channel<2;++channel){
            const double mean=(channel==0?sumLeft:sumRight)/window;
            const float* signal=channel==0?left:right;
            for(int i=1;i<window-1;++i){
                const double center=signal[i]-mean;
                const double neighbors=signal[i-1]+signal[i+1]-2*mean;
                centerPower+=center*center;
                neighborPower+=neighbors*neighbors;
                dot+=center*neighbors;
            }
        }
        if(centerPower>1e-12 && neighborPower-dot*dot/centerPower<.005*centerPower){
            const double measured=analysisRate*std::acos(std::clamp(dot/(2*centerPower),-1.0,1.0))/(2*pi);
            directPitch=measured;
            return measured>=minimumHz&&measured<=maximumHz?measured:0;
        }
    }

    // YIN's cumulative mean normalized difference. Compare L and R
    // separately so that an out-of-phase stereo source cannot cancel itself.
    // de Cheveigne and Kawahara (2002), doi:10.1121/1.1458024.
    std::array<float,historySize> normalized;
    normalized[0]=1;
    double cumulative=0;
    for(int lag=1;lag<=lastLag;++lag){
        double difference=0;
        for(int i=0;i<window;++i){
            const float dl=left[i]-left[i-lag],dr=right[i]-right[i-lag];
            difference+=dl*dl+dr*dr;
        }
        cumulative+=difference;
        normalized[std::size_t(lag)]=cumulative>1e-15?float(lag*difference/cumulative):1;
    }
    struct Trough {double period=0,score=1;};
    auto trough=[&](int lag){
        const auto index=std::size_t(lag);
        const double before=normalized[index-1],value=normalized[index],after=normalized[index+1];
        if(value>before||value>=after)return Trough{};
        const double offset=.5*(before-after)/(before+after-2*value);
        return Trough{lag+offset,std::max(0.0,value-.25*(before-after)*offset)};
    };
    auto fractionalError=[&](double period){
        const int lag=int(period);
        const float t=float(period-lag);
        // Four-point interpolation of the delayed waveform scores a
        // fractional cycle fairly against an almost integer multiple.
        const float w0=-t*(t-1)*(t-2)/6;
        const float w1=(t+1)*(t-1)*(t-2)/2;
        const float w2=-(t+1)*t*(t-2)/2;
        const float w3=(t+1)*t*(t-1)/6;
        double error=0,delayedPower=0;
        for(const auto* channel:{left,right}){
            const auto* delayed=channel-lag;
            for(int i=0;i<window;++i){
                const float value=w0*delayed[i+1]+w1*delayed[i]+w2*delayed[i-1]+w3*delayed[i-2];
                const float delta=channel[i]-value;
                error+=delta*delta;
                delayedPower+=value*value;
            }
        }
        return error/(power+delayedPower);
    };
    auto refine=[&](Trough candidate){
        Trough best{candidate.period,fractionalError(candidate.period)};
        for(double offset:{-.4,-.2,.2,.4}){
            const double trial=std::clamp(candidate.period+offset,1.5,double(lastLag));
            const double score=fractionalError(trial);
            if(score<best.score)best={trial,score};
        }
        const double before=fractionalError(std::max(1.5,best.period-.12));
        const double after=fractionalError(std::min(double(lastLag),best.period+.12));
        const double curvature=before+after-2*best.score;
        if(curvature>1e-12){
            const double correction=.12*std::clamp(.5*(before-after)/curvature,-1.0,1.0);
            const double trial=std::clamp(best.period+correction,1.5,double(lastLag));
            const double score=fractionalError(trial);
            if(score<best.score)best={trial,score};
        }
        return best;
    };

    Trough chosen;
    for(int lag=2;lag<lastLag;++lag){
        auto candidate=trough(lag);
        if(candidate.period>0&&candidate.period<24&&candidate.score<.35)candidate=refine(candidate);
        if(candidate.score<.16){
            chosen=candidate;
            break;
        }
    }
    if(chosen.period==0)return 0;
    // A dominant overtone may give an early dip. Prefer a multiple of its
    // period only when it explains substantially more of the waveform.
    const auto first=chosen;
    for(int multiple=2;multiple<=4 && chosen.score>.018;++multiple){
        const double expected=first.period*multiple;
        const int begin=std::max(2,int(std::floor(expected*.95)));
        const int end=std::min(lastLag-1,int(std::ceil(expected*1.05)));
        for(int lag=begin;lag<=end;++lag){
            auto candidate=trough(lag);
            if(first.period<24&&candidate.period>0&&candidate.score<.35)candidate=refine(candidate);
            if(candidate.score<chosen.score*.42&&candidate.score+.018<chosen.score)chosen=candidate;
        }
    }
    const double detected=analysisRate/chosen.period;
    return detected>=minimumHz&&detected<=maximumHz?detected:0;
}

ExtraEffects::ExtraEffects(double sampleRate):rate(supportedRate(sampleRate)),
    subPitch(rate,PitchTracker::Band::sub),midPitch(rate,PitchTracker::Band::mid),highPitch(rate,PitchTracker::Band::high){
    parameterFollow=1-std::exp(-1/(rate*.020));
    envelopeAttack=1-std::exp(-1/(rate*.002));
    envelopeRelease=1-std::exp(-1/(rate*.070));
    noiseGateAttack=1-std::exp(-1/(rate*.001));
    noiseGateRelease=1-std::exp(-1/(rate*.004));
    noiseGateHoldSamples=std::max(1,int(std::round(rate*.004)));
    pitchHoldSamples=std::max(1,int(std::round(rate*.022)));
    pitchMixStep=1-std::exp(-1/(rate*.005));
    pitchFrequencyStep=1-std::exp(-16/(rate*.004));
    activityFollow=1-std::exp(-1/(rate*.045));
    motionFollow=1-std::exp(-1/(rate*.0009));
    scrapeDC.pole=driveDC.pole=std::exp(-2*pi*8/rate);
    scrapeOversampling.initProcessing(1);driveOversampling.initProcessing(1);
    // A parallel one-pole approximation to a -3 dB/octave pink spectrum.
    // All corner frequencies stay in Hz. Analytic covariance normalization
    // keeps its long-term RMS close to white noise at every supported rate.
    constexpr std::array<double,6> corners{25,80,255,810,2580,8200};
    for(std::size_t i=0;i<corners.size();++i){
        pinkPole[i]=std::exp(-2*pi*std::min(rate*.40,corners[i])/rate);
        pinkWeight[i]=std::sqrt(corners[0]/corners[i]);
    }
    double variance=0;
    for(std::size_t i=0;i<corners.size();++i)for(std::size_t j=0;j<corners.size();++j)
        variance+=pinkWeight[i]*pinkWeight[j]*(1-pinkPole[i])*(1-pinkPole[j])/(1-pinkPole[i]*pinkPole[j]);
    pinkNormalization=1/std::sqrt(std::max(1e-12,variance));
    for(auto& filter:scrapeInputHighpass)filter.highpass(rate,140);
    for(auto& filter:scrapeResidualHighpass)filter.highpass(rate,140);
    for(auto& filter:driveResidualHighpass)filter.highpass(rate,135);
    driveBassLowpass.lowpass(rate,135);
    reset();
}
void ExtraEffects::setParameters(const ExtraParameters& p){
    target=p;
    target.noiseLevel=unit(p.noiseLevel,.22f);target.noiseTone=unit(p.noiseTone,.55f);target.noiseFollow=unit(p.noiseFollow,1);
    target.scrape=unit(p.scrape,.55f);target.scrapeTone=unit(p.scrapeTone,.6f);target.scrapeMotion=unit(p.scrapeMotion,.5f);
    target.drive=unit(p.drive,.55f);target.driveTone=unit(p.driveTone,.5f);target.driveBias=unit(p.driveBias,.5f);
    target.protect=unit(p.protect,1);
}
void ExtraEffects::reset(){
    current=target;
    whiteGain=target.whiteNoise?1:0;pinkGain=target.pinkNoise?1:0;
    scrapeGain=target.scrapeOn?1:0;driveGain=target.driveOn?1:0;bassMode=target.driveBass?1:0;
    noiseRng=0x57484954;scrapeRng=0x53435250;samples=0;
    detectorPower=motion=motionTarget=0;motionCountdown=0;
    noiseGate=0;noiseGateHold=0;
    subPitch.reset();midPitch.reset();highPitch.reset();
    trackingPitch=false;pitchHold=0;detectedPitch=0;
    pitchMix=pitchLogFrequency=resonatorI1=resonatorI2=0;
    pinkMemory={};activityPower={};
    for(auto& filter:scrapeInputHighpass)filter.clear();
    for(auto& filter:scrapeResidualHighpass)filter.clear();
    for(auto& filter:driveResidualHighpass)filter.clear();
    scrapeLowpass.clear();driveLowpass.clear();driveBassLowpass.clear();noiseLowpass.clear();noiseHighpass.clear();
    scrapeDC.clear();driveDC.clear();scrapeOversampling.reset();driveOversampling.reset();
    for(std::size_t i=0;i<scrapePhase.size();++i)scrapePhase[i]=std::fmod((i+1)*2.399963229728653,2*pi);
    updateFilters();
}
void ExtraEffects::followParameters(){
    auto follow=[this](float& value,float next){
        value+=float(parameterFollow*(double(next)-value));
        if(std::abs(value-next)<1e-7f)value=next;
    };
    follow(current.noiseLevel,target.noiseLevel);follow(current.noiseTone,target.noiseTone);follow(current.noiseFollow,target.noiseFollow);
    follow(current.scrape,target.scrape);follow(current.scrapeTone,target.scrapeTone);follow(current.scrapeMotion,target.scrapeMotion);
    follow(current.drive,target.drive);follow(current.driveTone,target.driveTone);follow(current.driveBias,target.driveBias);follow(current.protect,target.protect);
    auto switchFollow=[this](double& value,bool on){
        const double next=on?1:0;value+=parameterFollow*(next-value);
        if(std::abs(value-next)<1e-9)value=next;
    };
    switchFollow(whiteGain,target.whiteNoise);switchFollow(pinkGain,target.pinkNoise);
    switchFollow(scrapeGain,target.scrapeOn);switchFollow(driveGain,target.driveOn);switchFollow(bassMode,target.driveBass);
}
void ExtraEffects::updateFilters(){
    scrapeLowpass.lowpass(rate,1900*std::pow(8.0,current.scrapeTone));
    driveLowpass.lowpass(rate,1200*std::pow(13.0,current.driveTone));
    noiseLowpass.lowpass(rate,1100*std::pow(16.0,current.noiseTone));
    // White remains broadband at high Tone, while Keep Bass can remove its
    // low-frequency wash. Pink is a coloured-noise approximation, not a recording.
    noiseHighpass.highpass(rate,lerp(18,135,current.protect));
}
double ExtraEffects::nextNoise(){
    noiseRng^=noiseRng<<13;noiseRng^=noiseRng>>17;noiseRng^=noiseRng<<5;
    return 2*(double(noiseRng)/4294967296.0)-1;
}
double ExtraEffects::nextScrape(){
    scrapeRng^=scrapeRng<<13;scrapeRng^=scrapeRng>>17;scrapeRng^=scrapeRng<<5;
    return 2*(double(scrapeRng)/4294967296.0)-1;
}
double ExtraEffects::whiteAndPink(double& pink){
    const double white=nextNoise();pink=0;
    for(std::size_t i=0;i<pinkMemory.size();++i){
        pinkMemory[i]=(1-pinkPole[i])*white+pinkPole[i]*pinkMemory[i];
        pink+=pinkWeight[i]*pinkMemory[i];
    }
    pink*=pinkNormalization;return white;
}

void ExtraEffects::updateNoiseResonator(){
    // Modulation spreads the source's harmonics by an amount relative to
    // the note. Tuning the modulator itself to f0 would add an octave and DC.
    const double frequency=5+.18*std::exp2(pitchLogFrequency);
    const double angle=2*pi*frequency/rate;
    const double q=1.7-.55*current.noiseTone;
    const double g=std::tan(.5*angle),damping=1/q;
    resonatorA1=1/(1+g*(g+damping));
    resonatorA2=g*resonatorA1;
    resonatorA3=g*resonatorA2;

    // Normalize the resonant band for its bandwidth and the White/Pink
    // spectrum there. Otherwise high notes and low pink notes jump in level.
    const double alpha=.5*damping*std::sin(angle);
    double real=whiteGain,imaginary=0;
    if(pinkGain>0){
        const double cosAngle=std::cos(angle),sinAngle=std::sin(angle);
        for(std::size_t i=0;i<pinkPole.size();++i){
            const double re=1-pinkPole[i]*cosAngle,im=pinkPole[i]*sinAngle;
            const double gain=pinkGain*pinkNormalization*pinkWeight[i]*(1-pinkPole[i])/(re*re+im*im);
            real+=gain*re;
            imaginary-=gain*im;
        }
    }
    const double blendNorm=std::sqrt(std::max(1.0,whiteGain*whiteGain+pinkGain*pinkGain));
    const double colourResponse=std::max(.25,std::hypot(real,imaginary)/blendNorm);
    resonatorScale=.66*damping*std::sqrt((1+alpha)/alpha)/colourResponse;
}

double ExtraEffects::tuneNoise(double rawNoise,double broadband,std::array<float,2> detector){
    if(noiseGateHold>0)pitchHold=pitchHoldSamples;
    else if(pitchHold>0)--pitchHold;
    if(target.noisePitch&&pitchHold>0&&(target.whiteNoise||target.pinkNoise)){
        trackingPitch=true;
        subPitch.push(detector);midPitch.push(detector);highPitch.push(detector);
    }else if(trackingPitch){
        trackingPitch=false;
        subPitch.reset();midPitch.reset();highPitch.reset();
    }

    // The mid range has the best harmonic discrimination. The outer bands
    // cover notes it cannot resolve, each with an appropriate time window.
    double trackedHz=midPitch.frequency;
    if(highPitch.singleToneHz>2400){
        // A clean high tone has a direct period measurement on the original
        // band. Reject any lower octave reported by downsampled searches.
        const double error=std::abs(highPitch.frequency-highPitch.singleToneHz);
        trackedHz=error<.025*highPitch.singleToneHz?highPitch.frequency:0;
    }else if(trackedHz==0){
        trackedHz=highPitch.frequency>0?highPitch.frequency:subPitch.frequency;
    }
    detectedPitch=noiseGateHold>0?trackedHz:0;
    pitchMix+=pitchMixStep*((trackedHz>0?.74:0)-pitchMix);
    if(pitchMix<1e-6){
        pitchMix=pitchLogFrequency=resonatorI1=resonatorI2=0;
        return broadband;
    }
    if(pitchLogFrequency==0||((samples&15)==0&&trackedHz>0)){
        const double targetLog=std::log2(trackedHz);
        pitchLogFrequency=pitchLogFrequency==0?targetLog:lerp(pitchLogFrequency,targetLog,pitchFrequencyStep);
        updateNoiseResonator();
    }

    // State-variable bandpass with a smoothed centre. The resonant colour
    // is driven by the actual random noise, never by a periodic oscillator.
    const double relative=rawNoise-resonatorI2;
    const double band=resonatorA1*resonatorI1+resonatorA2*relative;
    const double low=resonatorI2+resonatorA2*resonatorI1+resonatorA3*relative;
    resonatorI1=2*band-resonatorI1;
    resonatorI2=2*low-resonatorI2;
    const double pitched=std::clamp(band*resonatorScale,-2.5,2.5);
    return lerp(broadband,pitched,pitchMix);
}

std::array<float,2> ExtraEffects::scrapeSample(std::array<float,2> input){
    std::array<float,2> source=input;
    for(int channel=0;channel<2;++channel){
        const double boundedInput=std::clamp(finiteSample(input[std::size_t(channel)]),-16.0,16.0);
        double filtered=boundedInput;
        for(auto& filter:scrapeInputHighpass)filtered=filter.tick(filtered,channel);
        source[std::size_t(channel)]=float(std::clamp(lerp(boundedInput,filtered,current.protect),-16.0,16.0));
    }
    float left=source[0],right=source[1];float* pointers[]{&left,&right};
    juce::dsp::AudioBlock<float> block(pointers,2,1);
    auto up=scrapeOversampling.processSamplesUp(block);
    const double chaos=current.scrapeMotion;
    if(--motionCountdown<=0){
        motionTarget=nextScrape();
        motionCountdown=std::max(1,int(rate*(.002+.011*(nextScrape()+1)*.5)));
    }
    motion+=motionFollow*(motionTarget-motion);
    const double amount=current.scrape;
    const double drive=1+28*amount*amount;
    const double base=130*std::pow(16.0,current.scrapeTone)*(1+.18*chaos*motion);
    const double envelope=std::sqrt(std::max(0.0,detectorPower));
    const auto& model=recorded::models[0];
    constexpr std::array<double,5> weights{.34,1,.19,.61,.44};
    for(std::size_t sample=0;sample<up.getNumSamples();++sample){
        double carrier=0,weight=0;
        for(std::size_t i=0;i<scrapePhase.size();++i){
            const double ratio=model.ratio[i];
            const double frequency=std::min(rate*.43,base*ratio*(1+.12*chaos*envelope));
            scrapePhase[i]+=2*pi*frequency/(rate*double(up.getNumSamples()));
            if(scrapePhase[i]>=2*pi)scrapePhase[i]-=2*pi;
            carrier+=weights[i]*std::cos(scrapePhase[i]);weight+=weights[i];
        }
        carrier/=weight;
        for(std::size_t channel=0;channel<2;++channel){
            const double x=std::clamp(double(up.getChannelPointer(channel)[sample]),-16.0,16.0);
            // Irregular carrier multiplication and folding reshape this exact
            // source. Neither the carrier nor its chaos is ever added alone.
            const double modulation=.38+1.85*carrier+.22*chaos*motion;
            const double excitation=x*modulation*drive;
            const double soft=std::tanh(excitation);
            const double folded=roundFold(excitation*(1+chaos));
            const double shaped=.64*lerp(soft,folded,.65*chaos*amount);
            up.getChannelPointer(channel)[sample]=float(shaped-x);
        }
    }
    scrapeOversampling.processSamplesDown(block);
    std::array<float,2> result=input;
    for(int channel=0;channel<2;++channel){
        const auto ch=std::size_t(channel);
        double residue=scrapeDC.tick(ch==0?left:right,channel),protectedResidue=residue;
        for(auto& filter:scrapeResidualHighpass)protectedResidue=filter.tick(protectedResidue,channel);
        residue=lerp(residue,protectedResidue,current.protect);
        residue=scrapeLowpass.tick(residue,channel);
        result[ch]=float(double(input[ch])+scrapeGain*amount*std::clamp(residue,-2.0,2.0));
    }
    return result;
}
std::array<float,2> ExtraEffects::driveSample(std::array<float,2> input){
    std::array<float,2> source=input;
    for(int channel=0;channel<2;++channel){
        const auto ch=std::size_t(channel);
        const double boundedInput=std::clamp(finiteSample(input[ch]),-16.0,16.0);
        const double low=driveBassLowpass.tick(boundedInput,channel);
        source[ch]=float(std::clamp(boundedInput-bassMode*low,-16.0,16.0));
    }
    float left=source[0],right=source[1];float* pointers[]{&left,&right};
    juce::dsp::AudioBlock<float> block(pointers,2,1);
    auto up=driveOversampling.processSamplesUp(block);
    const double amount=current.drive,gain=1+42*amount*amount;
    const double bias=(current.driveBias-.5)*1.5;
    const double silenceOffset=std::tanh(bias);
    const double compensation=.80/(1+.45*amount);
    for(std::size_t sample=0;sample<up.getNumSamples();++sample)for(std::size_t channel=0;channel<2;++channel){
        const double x=std::clamp(double(up.getChannelPointer(channel)[sample]),-16.0,16.0);
        // Removing tanh(bias) keeps a silent channel silent for every Bias.
        const double shaped=compensation*(std::tanh(gain*x+bias)-silenceOffset);
        up.getChannelPointer(channel)[sample]=float(shaped-x);
    }
    driveOversampling.processSamplesDown(block);
    std::array<float,2> result=input;
    const double preserve=std::max(bassMode,double(current.protect));
    for(int channel=0;channel<2;++channel){
        const auto ch=std::size_t(channel);
        double residue=driveDC.tick(ch==0?left:right,channel),protectedResidue=residue;
        for(auto& filter:driveResidualHighpass)protectedResidue=filter.tick(protectedResidue,channel);
        residue=lerp(residue,protectedResidue,preserve);
        residue=driveLowpass.tick(residue,channel);
        result[ch]=float(double(input[ch])+driveGain*amount*std::clamp(residue,-2.0,2.0));
    }
    return result;
}
std::array<float,2> ExtraEffects::process(std::array<float,2> input,std::array<float,2> detector){
    for(auto& value:input)if(!std::isfinite(value))value=0;
    followParameters();
    if((samples++&63)==0)updateFilters();
    const double detectorPeak=std::max(std::abs(finiteSample(detector[0])),std::abs(finiteSample(detector[1])));
    // This detector is the original instrument input, before spectral/grain
    // tails or distortion. Noise must not feed itself or keep playing in gaps.
    // A short hold bridges waveform zero crossings, including low bass notes.
    if(detectorPeak>0.00005)noiseGateHold=noiseGateHoldSamples;
    else if(noiseGateHold>0)--noiseGateHold;
    const double noiseGateTarget=noiseGateHold>0?1:0;
    noiseGate+=(noiseGateTarget>noiseGate?noiseGateAttack:noiseGateRelease)*(noiseGateTarget-noiseGate);
    if(noiseGateTarget==0&&noiseGate<1e-7)noiseGate=0;
    const double power=std::min(64.0,detectorPeak*detectorPeak);
    detectorPower+=(power>detectorPower?envelopeAttack:envelopeRelease)*(power-detectorPower);
    if(detectorPower<1e-20)detectorPower=0;
    const auto original=input;
    if(scrapeGain>0)input=scrapeSample(input);
    double scrapePower=0;for(int ch=0;ch<2;++ch)scrapePower+=std::pow(double(input[std::size_t(ch)])-original[std::size_t(ch)],2)*.5;
    const auto beforeDrive=input;
    if(driveGain>0)input=driveSample(input);
    double drivePower=0;for(int ch=0;ch<2;++ch)drivePower+=std::pow(double(input[std::size_t(ch)])-beforeDrive[std::size_t(ch)],2)*.5;
    double pink=0;const double white=whiteAndPink(pink);
    const double rawNoise=(whiteGain*white+pinkGain*pink)/std::sqrt(std::max(1.0,whiteGain*whiteGain+pinkGain*pinkGain));
    const double broadband=noiseHighpass.tick(rawNoise,0);
    const double noise=tuneNoise(rawNoise,noiseLowpass.tick(broadband,0),detector);
    const double envelope=std::sqrt(detectorPower);
    const double follow=std::min(1.0,1.8*std::sqrt(envelope));
    const double presence=std::max(whiteGain,pinkGain);
    const double strength=current.noiseLevel*presence*noiseGate*lerp(1,follow,current.noiseFollow);
    double noisePower=0;
    if(strength>0){
        // The coloured control moves the gain and knee of one shaping curve
        // for both channels. The curve is odd and maps zero to zero.
        const double movement=std::clamp(2*noise,-1.0,1.0);
        const double gain=1+.67*strength*movement;
        const double knee=strength*(.62+.36*movement);
        const double reference=std::max(.025,1.4*envelope);
        for(auto& value:input){
            const double driven=gain*value;
            const double normalized=driven/reference;
            const double shaped=driven/std::sqrt(1+knee*normalized*normalized);
            const double change=shaped-value;
            noisePower+=.5*change*change;
            value=float(shaped);
        }
    }
    const std::array<double,3> energy{noisePower,scrapePower,drivePower};
    for(std::size_t i=0;i<energy.size();++i)activityPower[i]+=activityFollow*(energy[i]-activityPower[i]);
    return input;
}
std::array<float,3> ExtraEffects::activity() const{
    return {float(std::sqrt(std::max(0.0,activityPower[0]))),float(std::sqrt(std::max(0.0,activityPower[1]))),float(std::sqrt(std::max(0.0,activityPower[2])))};
}
}
