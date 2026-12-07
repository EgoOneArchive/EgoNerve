#include "TextureRack.h"
#include "RecordedModels.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nerve {
namespace {
constexpr double pi=3.14159265358979323846;
float bounded(float value,float lo,float hi,float fallback=0){return std::isfinite(value)?std::clamp(value,lo,hi):fallback;}
float unit(float value){return bounded(value,0,1);}
double principal(double value){return std::remainder(value,2*pi);}
}

double scatterGrainSeconds(float milliseconds,bool sync,double tempo){
    if(!sync)return std::clamp(double(milliseconds)*0.001,0.025,0.240);
    constexpr std::array<double,5> beats{0.125,0.25,0.5,0.75,1};
    const int division=std::clamp(int(std::round((milliseconds-25)/215*4)),0,4);
    return 60/std::clamp(tempo,40.0,300.0)*beats[std::size_t(division)];
}

float TextureRack::Filter::tick(float input,int channel){
    const double y=b0*input+z1[channel];z1[channel]=b1*input-a1*y+z2[channel];z2[channel]=b2*input-a2*y;
    if(std::abs(z1[channel])<1e-25)z1[channel]=0;if(std::abs(z2[channel])<1e-25)z2[channel]=0;
    return float(y);
}
void TextureRack::Filter::highpass(double sr,double frequency,double q){
    const double w=2*pi*frequency/sr,c=std::cos(w),alpha=std::sin(w)/(2*q),a0=1+alpha;
    b0=(1+c)/(2*a0);b1=-(1+c)/a0;b2=b0;a1=-2*c/a0;a2=(1-alpha)/a0;
}
double TextureRack::MetalCarrier::tick(double smoothing){
    weight+=smoothing*(targetWeight-weight);
    const double value=cosine,nextCosine=c1*cosine-c2*sine;
    sine=c2*cosine+c1*sine;cosine=nextCosine;
    return value*weight;
}

TextureRack::TextureRack(double sampleRate):rate(sampleRate),nerveEngine(sampleRate),extraEffects(sampleRate),wornEffects(sampleRate),formantVoice(sampleRate),recordings(natural::library()){
    // Forward grains only. At 40 BPM, octave-up playback needs 1.5 s history.
    delay.resize(std::size_t(rate*2.2)+8);
    smooth=1-std::exp(-1/(rate*0.020));
    lifeFollow=1-std::exp(-1/(rate*0.180));
    metalWeightFollow=1-std::exp(-1/(rate*2*0.020));metalOversampling.initProcessing(1);
    constexpr std::array<double,4> q{0.509795579,0.601344887,0.899976223,2.562915448};
    for(std::size_t i=0;i<q.size();++i)postHighpass[i].highpass(rate,170,q[i]);
    for(int i=0;i<fftSize;++i)window[i]=float(0.5-0.5*std::cos(2*pi*i/fftSize));
    reset();
}
void TextureRack::reset(){
    current=target;current.mix=target.bypass?0.f:1.f;current.outputDb=target.bypass?0.f:target.outputDb;
    nerveEngine.setParameters({target.nerve,target.character,target.focus,0});nerveEngine.reset();
    auto extra=target.extra;extra.whiteNoise=extra.whiteNoise&&target.noiseOn;extra.pinkNoise=extra.pinkNoise&&target.noiseOn;
    extraEffects.setParameters(extra);extraEffects.reset();
    wornEffects.setParameters(target.worn);wornEffects.reset();
    formantVoice.setParameters(target.formant);formantVoice.reset();
    layerPower={target.nerveOn?1.f:0.f,target.metalOn?1.f:0.f,target.scatterOn?1.f:0.f,target.memoryOn?1.f:0.f};
    for(auto& f:postHighpass)f.clear();metalOversampling.reset();
    metalCarriers={};
    for(std::size_t i=0;i<metalCarriers.size();++i){const double initialPhase=(i+1)*2.399963229728653;metalCarriers[i].cosine=std::cos(initialPhase);metalCarriers[i].sine=std::sin(initialPhase);}
    std::fill(delay.begin(),delay.end(),std::array<float,2>{});grains={};writePosition=totalSamples=0;
    rng=0x6e657276;grainCountdown=0;inputEnvelope=fastPower=slowPower=0;attackGate=1;attackHold=0;sinceOnset=int(rate);onsetArmed=true;coreWasActive=false;
    lifeRng=0x4c696665;lifeValues={};lifeTargets={};lifeCountdown=0;
    history={};transform={};overlap={};held={};phase={};previousPhase={};advance={};blur={};
    historyPosition=overlapPosition=hop=0;spectralValid=false;spectralSamples=0;memoryReady=0;lastActivity={};
    updateMetal();for(auto& carrier:metalCarriers)carrier.weight=carrier.targetWeight;
}
void TextureRack::setParameters(RackParameters p,double tempo){
    p.nerve=unit(p.nerve);p.character=unit(p.character);p.focus=unit(p.focus);
    p.metal=unit(p.metal);p.tune=bounded(p.tune,110,1800,440);p.material=unit(p.material);
    p.scatter=unit(p.scatter);p.grainMs=bounded(p.grainMs,25,240,85);p.motion=unit(p.motion);
    p.shadow=unit(p.shadow);p.decay=bounded(p.decay,0.25f,8,2);p.smear=unit(p.smear);
    p.mix=1;p.outputDb=bounded(p.outputDb,-24,6);p.attack=unit(p.attack);p.protect=unit(p.protect);
    p.life=unit(p.life);
    p.extra.protect=p.protect;
    auto extra=p.extra;extra.whiteNoise=extra.whiteNoise&&p.noiseOn;extra.pinkNoise=extra.pinkNoise&&p.noiseOn;
    extraEffects.setParameters(extra);
    target=p;bpm=std::isfinite(tempo)?std::clamp(tempo,40.0,300.0):132;
    wornEffects.setParameters(p.worn);
    formantVoice.setParameters(p.formant);
}
void TextureRack::newLifeGesture(){
    // Keep this stream separate: Life=0 must not alter existing grain choices.
    auto next=[this]{lifeRng^=lifeRng<<13;lifeRng^=lifeRng>>17;lifeRng^=lifeRng<<5;return double(lifeRng)/4294967296.0;};
    for(auto& value:lifeTargets)value=2*next()-1;
    lifeCountdown=int(rate*(0.35+0.85*next()));
}
void TextureRack::tickLife(){
    if(--lifeCountdown<=0)newLifeGesture();
    for(std::size_t i=0;i<lifeValues.size();++i)lifeValues[i]+=lifeFollow*(lifeTargets[i]-lifeValues[i]);
}
void TextureRack::updateMetal(){
    const auto& metal=recorded::models[0];const auto& glass=recorded::models[1];
    for(std::size_t i=0;i<metalCarriers.size();++i){
        auto& carrier=metalCarriers[i];const double ratio=metal.ratio[i]+current.material*(glass.ratio[i]-metal.ratio[i]);
        double frequency=current.tune*ratio;
        double seconds=metal.decay[i]+current.material*(glass.decay[i]-metal.decay[i]);
        double measuredWeight=metal.weight[i]+current.material*(glass.weight[i]-metal.weight[i]);
        if(current.life>0){
            const double movement=current.life*lifeValues[i];
            // The profile modulates the input; it never triggers an impact.
            if(i>0)frequency*=std::exp2(35*movement/1200);
            seconds*=1+0.30*movement;measuredWeight*=1+0.35*movement;
            const double edgeFade=std::clamp((rate*.43-frequency)/(rate*.02),0.0,1.0);
            measuredWeight*=1-current.life+current.life*edgeFade;
        }
        const double edge=std::clamp((rate*.43-frequency)/(rate*.03),0.0,1.0);
        frequency=std::min(frequency,rate*0.43);
        carrier.c1=std::cos(pi*frequency/rate);carrier.c2=std::sin(pi*frequency/rate);
        carrier.targetWeight=edge*measuredWeight*std::sqrt(seconds/1.5)/std::sqrt(ratio);
    }
}
std::array<float,2> TextureRack::metalTick(std::array<float,2> input){
    // Multiplication transforms the source waveform. No recorded hit or
    // independently excited resonator is added to the audio path.
    float left=input[0],right=input[1];float* pointers[]{&left,&right};
    juce::dsp::AudioBlock<float> block(pointers,2,1);auto up=metalOversampling.processSamplesUp(block);
    for(std::size_t sample=0;sample<up.getNumSamples();++sample){
        double modulation=0,weights=0;
        for(auto& carrier:metalCarriers){modulation+=carrier.tick(metalWeightFollow);weights+=carrier.weight;}
        const float colour=float(modulation/std::max(1e-12,weights));
        for(std::size_t channel=0;channel<2;++channel)up.getChannelPointer(channel)[sample]*=colour;
    }
    metalOversampling.processSamplesDown(block);
    return {left,right};
}
double TextureRack::random(){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return double(rng)/4294967296.0;}
TextureRack::ScatterFrame TextureRack::scatterTick(std::array<float,2> input){
    delay[writePosition]=input;
    if(--grainCountdown<=0){
        const int duration=int(std::round(scatterGrainSeconds(current.grainMs,target.sync,bpm)*rate));
        grainCountdown=std::max(1,duration/3);
        if(inputEnvelope>0.00003&&totalSamples>std::size_t(rate*0.09)){
            auto available=std::find_if(grains.begin(),grains.end(),[](const Grain& grain){return !grain.active;});
            if(available!=grains.end()){
                double back=rate*(0.065+random()*0.40*current.motion);
                constexpr std::array<int,7> intervals{0,0,0,7,-7,12,-12};
                const int interval=intervals[std::min(6,int(random()*7))];
                double pitch=std::pow(2.0,interval*current.motion/12.0);
                if(current.life>0){back*=1+.25*current.life*lifeValues[8];pitch*=std::exp2(10*current.life*lifeValues[8]/1200);}
                const double actual=std::max(back,std::max(0.0,pitch-1)*duration+4);
                const double needed=actual+4;
                if(totalSamples>needed&&actual+std::max(0.0,1-pitch)*duration+4<delay.size()){
                    *available={true,double(writePosition)-actual,pitch,0,duration};
                    available->recordingPosition=random()*recordings.samples[0][0].size();
                    while(available->position<0)available->position+=delay.size();
                }
            }
        }
    }
    ScatterFrame result;
    double totalWindow=0;
    for(auto& grain:grains){
        if(!grain.active)continue;
        const double grainPhase=double(grain.age)/grain.length;
        const double weight=0.5-0.5*std::cos(2*pi*grainPhase);
        const auto first=std::size_t(grain.position)%delay.size(),second=(first+1)%delay.size();
        const double fraction=grain.position-std::floor(grain.position);
        const double reference=recordings.referenceHz[0]+current.material*(recordings.referenceHz[1]-recordings.referenceHz[0]);
        const double recordedStep=grain.step*(48000/rate)*current.tune/reference;
        const float metal=recordings.read(0,grain.recordingPosition,recordedStep),glass=recordings.read(1,grain.recordingPosition,recordedStep);
        const float realTexture=metal+current.material*(glass-metal);
        // The recorded surface bends the gain of each input grain. There is
        // no recorded layer to hear on its own when the grain is empty.
        const double surface=1+std::clamp(double(realTexture),-1.0,1.0)*(.8+.24*current.life*lifeValues[9]);
        for(int channel=0;channel<2;++channel){
            const double source=delay[first][channel]*(1-fraction)+delay[second][channel]*fraction;
            result.signal[channel]+=float(source*surface*weight);
        }
        grain.recordingPosition+=recordedStep;
        totalWindow+=weight;grain.position+=grain.step;
        while(grain.position<0)grain.position+=delay.size();
        while(grain.position>=delay.size())grain.position-=delay.size();
        if(++grain.age>=grain.length)grain.active=false;
    }
    result.coverage=float(std::min(1.0,totalWindow));
    if(totalWindow>1e-6)for(auto& value:result.signal)value=float(value/totalWindow);
    writePosition=(writePosition+1)%delay.size();return result;
}

std::array<float,2> TextureRack::shadowTick(std::array<float,2> input){
    std::array<float,2> result{};
    for(int channel=0;channel<2;++channel){
        history[channel][historyPosition]=input[channel];
        result[channel]=overlap[channel][overlapPosition];overlap[channel][overlapPosition]=0;
    }
    historyPosition=(historyPosition+1)%fftSize;overlapPosition=(overlapPosition+1)%olaSize;++spectralSamples;
    if(++hop==hopSize){hop=0;spectralFrame();}
    return result;
}
void TextureRack::spectralFrame(){
    const double decay=std::exp(std::log(0.001)*hopSize/(rate*current.decay));
    const double smear=current.life>0?std::clamp(current.smear+.20*current.life*lifeValues[9],0.0,1.0):current.smear;
    double totalEnergy=0;
    for(int channel=0;channel<2;++channel){
        auto& work=transform[channel];work.fill(0);
        for(int i=0;i<fftSize;++i){work[i]=history[channel][(historyPosition+i)%fftSize]*window[i];totalEnergy+=work[i]*work[i];}
        fft.performRealOnlyForwardTransform(work.data(),true);
    }
    const bool mayCapture=spectralSamples>=fftSize&&totalEnergy>1e-7;
    const bool capture=target.freeze&&!spectralValid&&mayCapture;
    for(int channel=0;channel<2;++channel){
        auto& work=transform[channel];
        for(int k=0;k<bins;++k){
            const double real=work[2*k],imaginary=work[2*k+1],magnitude=std::hypot(real,imaginary);
            const double inputPhase=std::atan2(imaginary,real),expected=2*pi*k*hopSize/fftSize;
            const double delta=expected+principal(inputPhase-previousPhase[channel][k]-expected);
            previousPhase[channel][k]=float(inputPhase);
            const double decayed=held[channel][k]*decay;
            if(capture||(!target.freeze&&magnitude>decayed)){
                held[channel][k]=float(magnitude);phase[channel][k]=float(inputPhase);
                advance[channel][k]=float(magnitude>1e-6?delta:expected);
            }else{
                if(!target.freeze)held[channel][k]=float(decayed);
                const double wander=smear*0.035*std::sin(double(k)*2.3999632297);
                phase[channel][k]=float(principal(phase[channel][k]+advance[channel][k]+wander));
            }
        }
        for(int k=0;k<bins;++k){
            const float neighbor=(held[channel][std::max(0,k-1)]+held[channel][std::min(bins-1,k+1)])*0.5f;
            const float blurDepth=current.life>0?float(smear)*0.24f:current.smear*0.24f;
            blur[channel][k]=held[channel][k]+blurDepth*(neighbor-held[channel][k]);
        }
        work.fill(0);
        for(int k=1;k<bins-1;++k){work[2*k]=blur[channel][k]*std::cos(phase[channel][k]);work[2*k+1]=blur[channel][k]*std::sin(phase[channel][k]);}
        fft.performRealOnlyInverseTransform(work.data());
        for(int i=0;i<fftSize;++i)overlap[channel][(overlapPosition+i)%olaSize]+=work[i]*window[i]*(2.0f/3.0f);
    }
    if(mayCapture)spectralValid=true;
}

void TextureRack::process(const float* input,float* output,std::size_t frames){
    std::array<double,4> activitySum{};
    const double fastC=std::exp(-1/(rate*0.002)),slowC=std::exp(-1/(rate*0.045));
    const double gateDown=std::exp(-1/(rate*0.00075)),gateUp=std::exp(-1/(rate*0.020));
    const double envDecay=std::exp(-1/(rate*0.18));
    for(std::size_t n=0;n<frames;++n){
        auto follow=[this](float& value,float next){
            const float updated=value+float(smooth*(next-value));
            // Once a float can no longer move by one smoothing step, jump
            // the remaining fraction so full Amount can fully replace dry.
            value=updated==value||std::abs(updated-next)<1e-7f?next:updated;
        };
        follow(current.nerve,target.nerve);follow(current.metal,target.metal);follow(current.tune,target.tune);follow(current.material,target.material);
        follow(current.scatter,target.scatter);follow(current.grainMs,target.grainMs);follow(current.motion,target.motion);
        follow(current.shadow,target.shadow);follow(current.decay,target.decay);follow(current.smear,target.smear);
        follow(current.mix,target.bypass?0:target.mix);follow(current.outputDb,target.bypass?0:target.outputDb);follow(current.attack,target.attack);follow(current.protect,target.protect);
        follow(current.life,target.life);tickLife();
        follow(layerPower[0],target.nerveOn?1.f:0.f);follow(layerPower[1],target.metalOn?1.f:0.f);
        follow(layerPower[2],target.scatterOn?1.f:0.f);follow(layerPower[3],target.memoryOn?1.f:0.f);
        if((totalSamples&63)==0)updateMetal();
        if((totalSamples&1023)==0)for(auto& carrier:metalCarriers){const double norm=std::hypot(carrier.cosine,carrier.sine);carrier.cosine/=norm;carrier.sine/=norm;}
        std::array<float,2> dry{input[2*n],input[2*n+1]};
        for(auto& value:dry)if(!std::isfinite(value))value=0;
        const double power=0.5*(double(dry[0])*dry[0]+double(dry[1])*dry[1]);
        fastPower=fastC*fastPower+(1-fastC)*power;slowPower=slowC*slowPower+(1-slowC)*power;
        if(fastPower<slowPower*1.35||fastPower<1e-9)onsetArmed=true;
        if(onsetArmed&&sinceOnset>int(rate*0.05)&&fastPower>std::max(1e-8,slowPower*3)){
            attackHold=int(rate*0.010);sinceOnset=0;onsetArmed=false;
            newLifeGesture();
        }
        if(sinceOnset<int(rate*2))++sinceOnset;
        if(attackHold){--attackHold;attackGate*=gateDown;}else attackGate=gateUp*attackGate+(1-gateUp);
        inputEnvelope=std::max(std::sqrt(power),inputEnvelope*envDecay);
        auto signal=dry;
        auto applyStage=[&](std::size_t index,const std::array<float,2>& processed,double amount){
            if(amount<=0)return;
            for(std::size_t channel=0;channel<2;++channel){
                const double delta=(double(processed[channel])-signal[channel])*amount;
                activitySum[index]+=delta*delta;
                signal[channel]=amount==1?processed[channel]:float(double(signal[channel])+delta);
            }
        };

        auto nerveOutput=signal;
        float character=target.character,focus=target.focus;
        if(current.life>0){character=unit(float(character+.14*current.life*lifeValues[9]));focus=unit(float(focus+.07*current.life*lifeValues[8]));}
        nerveEngine.setParameters({target.nerve,character,focus,0});
        if(current.nerve>1e-7||target.nerve>1e-7)nerveEngine.process(signal.data(),nerveOutput.data(),1);
        applyStage(0,nerveOutput,layerPower[0]);

        const auto metal=metalTick(signal);
        const double metalAmount=double(layerPower[1])*current.metal;
        const double squared=metalAmount*metalAmount;
        // Move progressively from the original carrier to the modulation.
        // Keep the direct path outside the oversampler for intermediate settings.
        const double carrier=1-metalAmount*(.38+.62*squared*squared);
        if(metalAmount>0)for(std::size_t channel=0;channel<2;++channel){
            const double value=carrier*signal[channel]+metalAmount*metal[channel];
            const double delta=value-signal[channel];
            activitySum[1]+=delta*delta;
            signal[channel]=float(value);
        }

        const auto scatter=scatterTick(signal);
        applyStage(2,scatter.signal,double(layerPower[2])*current.scatter*scatter.coverage);

        const auto memory=shadowTick(signal);
        follow(memoryReady,spectralValid?1.f:0.f);
        applyStage(3,memory,double(layerPower[3])*current.shadow*memoryReady);

        const bool coreActive=(current.nerve>0&&layerPower[0]>0) || metalAmount>0
            || (current.scatter>0&&layerPower[2]>0) || (current.shadow>0&&layerPower[3]>0);
        if(coreActive){
            for(int channel=0;channel<2;++channel){
                const float difference=signal[channel]-dry[channel];
                float protectedDifference=difference;
                for(auto& filter:postHighpass)protectedDifference=filter.tick(protectedDifference,channel);
                signal[channel]=float(signal[channel]+double(current.protect)*(protectedDifference-difference));
            }
        }else if(coreWasActive){
            for(auto& filter:postHighpass)filter.clear();
        }
        coreWasActive=coreActive;

        signal=wornEffects.process(signal,dry);
        signal=formantVoice.process(signal);
        const auto transformed=extraEffects.process(signal,dry);
        const double amount=double(current.mix)*(1-current.attack*(1-attackGate));
        const double gain=std::pow(10.0,current.outputDb/20.0);
        for(int channel=0;channel<2;++channel){
            // The original only re-enters for transient protection or bypass.
            const double value=amount==1?transformed[channel]:double(dry[channel])+amount*(double(transformed[channel])-dry[channel]);
            output[2*n+channel]=float(value*gain);
        }
        ++totalSamples;
    }
    for(std::size_t i=0;i<activitySum.size();++i)lastActivity[i]=frames?float(std::sqrt(activitySum[i]/(frames*2))):0;
    const auto extraActivity=extraEffects.activity();
    for(std::size_t i=0;i<extraActivity.size();++i)lastActivity[4+i]=extraActivity[i]*current.mix;
    const auto wornActivity=wornEffects.activity();
    for(std::size_t i=0;i<wornActivity.size();++i)lastActivity[7+i]=wornActivity[i]*current.mix;
    lastActivity[9]=formantVoice.activity()*current.mix;
}
}

void* nerve_rack_create(double rate){try{return new nerve::TextureRack(rate);}catch(...){return nullptr;}}
void nerve_rack_destroy(void* rack){delete static_cast<nerve::TextureRack*>(rack);}
void nerve_rack_reset(void* rack){if(rack)static_cast<nerve::TextureRack*>(rack)->reset();}
void nerve_rack_set(void* rack,const float* v,int count,double bpm){
    if(!rack||!v||(count!=19&&count!=20&&count!=34&&count!=39&&count!=40&&count!=48&&count!=53))return;
    nerve::RackParameters p;p.nerve=v[0];p.character=v[1];p.focus=v[2];p.metal=v[3];p.tune=v[4];p.material=v[5];
    p.scatter=v[6];p.grainMs=v[7];p.motion=v[8];p.shadow=v[9];p.decay=v[10];p.smear=v[11];p.mix=v[12];p.outputDb=v[13];
    p.attack=v[14];p.protect=v[15];p.sync=v[16]>=0.5f;p.freeze=v[17]>=0.5f;p.bypass=v[18]>=0.5f;
    if(count>=20)p.life=v[19];
    if(count>=34){
        p.extra.noiseLevel=v[20];p.extra.noiseTone=v[21];p.extra.noiseFollow=v[22];p.extra.whiteNoise=v[23]>=.5f;p.extra.pinkNoise=v[24]>=.5f;
        p.extra.scrape=v[25];p.extra.scrapeTone=v[26];p.extra.scrapeMotion=v[27];p.extra.scrapeOn=v[28]>=.5f;
        p.extra.drive=v[29];p.extra.driveTone=v[30];p.extra.driveBias=v[31];p.extra.driveOn=v[32]>=.5f;p.extra.driveBass=v[33]>=.5f;
    }
    if(count>=39){p.nerveOn=v[34]>=.5f;p.metalOn=v[35]>=.5f;p.scatterOn=v[36]>=.5f;p.memoryOn=v[37]>=.5f;p.noiseOn=v[38]>=.5f;}
    if(count>=40)p.extra.noisePitch=v[39]>=.5f;
    if(count>=48){
        p.worn.warp=v[40];p.worn.warpRate=v[41];p.worn.warpWear=v[42];p.worn.warpOn=v[43]>=.5f;
        p.worn.circuit=v[44];p.worn.circuitTone=v[45];p.worn.circuitChaos=v[46];p.worn.circuitOn=v[47]>=.5f;
    }
    if(count==53){
        p.formant.amount=v[48];p.formant.vowel=v[49];p.formant.throat=v[50];p.formant.resonance=v[51];p.formant.enabled=v[52]>=.5f;
    }
    static_cast<nerve::TextureRack*>(rack)->setParameters(p,bpm);
}
void nerve_rack_process(void* rack,const float* input,float* output,int frames){if(rack&&input&&output&&frames>0)static_cast<nerve::TextureRack*>(rack)->process(input,output,std::size_t(frames));}
