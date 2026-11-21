#include "ExtraEffects.h"
#include "RecordedModels.h"
#include <algorithm>
#include <cmath>

namespace nerve {
namespace {
constexpr double pi=3.14159265358979323846;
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

ExtraEffects::ExtraEffects(double sampleRate){
    rate=std::isfinite(sampleRate)&&sampleRate>=8000&&sampleRate<=384000?sampleRate:48000;
    parameterFollow=1-std::exp(-1/(rate*.020));
    envelopeAttack=1-std::exp(-1/(rate*.002));
    envelopeRelease=1-std::exp(-1/(rate*.070));
    noiseGateAttack=1-std::exp(-1/(rate*.001));
    noiseGateRelease=1-std::exp(-1/(rate*.004));
    noiseGateHoldSamples=std::max(1,int(std::round(rate*.004)));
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
    double noise=(whiteGain*white+pinkGain*pink)/std::sqrt(std::max(1.0,whiteGain*whiteGain+pinkGain*pinkGain));
    noise=noiseHighpass.tick(noise,0);noise=noiseLowpass.tick(noise,0);
    const double envelope=std::sqrt(detectorPower);
    // Follow controls level dynamics within a note. Even at zero Follow the
    // separate input gate closes completely during pauses; no free-running bed.
    const double follow=std::clamp((envelope-.00001)*4,0.0,1.0);
    noise*=.28*current.noiseLevel*noiseGate*lerp(1,follow,current.noiseFollow);
    noise=std::clamp(noise,-.75,.75);
    if(whiteGain>0||pinkGain>0)for(auto& value:input)value=float(double(value)+noise);
    else noise=0;
    const std::array<double,3> energy{noise*noise,scrapePower,drivePower};
    for(std::size_t i=0;i<energy.size();++i)activityPower[i]+=activityFollow*(energy[i]-activityPower[i]);
    return input;
}
std::array<float,3> ExtraEffects::activity() const{
    return {float(std::sqrt(std::max(0.0,activityPower[0]))),float(std::sqrt(std::max(0.0,activityPower[1]))),float(std::sqrt(std::max(0.0,activityPower[2])))};
}
}
