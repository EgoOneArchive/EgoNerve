#include "NerveCore.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nerve {
namespace {
constexpr double pi=3.14159265358979323846;
double unit(double value,double fallback=0) {return std::isfinite(value)?std::clamp(value,0.0,1.0):fallback;}
double coefficient(double seconds,double rate) {return std::exp(-1.0/(seconds*rate));}
double follow(double value,double state,double decay) {return value>state?value:decay*state+(1-decay)*value;}
double clean(double value) {return std::abs(value)<1e-24?0:value;}
}

double Engine::Biquad::tick(double x,int channel) {
    const double y=b0*x+z1[channel];
    z1[channel]=clean(b1*x-a1*y+z2[channel]);
    z2[channel]=clean(b2*x-a2*y);
    return y;
}
void Engine::Biquad::clear(){z1={};z2={};}
void Engine::Biquad::highpass(double sr,double frequency,double q){
    const double w=2*pi*frequency/sr,c=std::cos(w),alpha=std::sin(w)/(2*q),a0=1+alpha;
    b0=(1+c)/(2*a0);b1=-(1+c)/a0;b2=b0;a1=-2*c/a0;a2=(1-alpha)/a0;
}
void Engine::Biquad::lowpass(double sr,double frequency,double q){
    const double w=2*pi*frequency/sr,c=std::cos(w),alpha=std::sin(w)/(2*q),a0=1+alpha;
    b0=(1-c)/(2*a0);b1=(1-c)/a0;b2=b0;a1=-2*c/a0;a2=(1-alpha)/a0;
}
void Engine::Biquad::bandpass(double sr,double frequency,double q){
    const double w=2*pi*frequency/sr,c=std::cos(w),alpha=std::sin(w)/(2*q),a0=1+alpha;
    b0=alpha/a0;b1=0;b2=-b0;a1=-2*c/a0;a2=(1-alpha)/a0;
}

Engine::Engine(double sampleRate):rate(sampleRate){
    if(!std::isfinite(rate)||rate<32000||rate>192000)throw std::invalid_argument("Supported sample rates: 32-192 kHz");
    constexpr std::array<double,4> highQ{0.509795579,0.601344887,0.899976223,2.562915448};
    constexpr std::array<double,2> lowQ{0.541196100,1.306562965};
    for(std::size_t i=0;i<highQ.size();++i){
        inputHighpass[i].highpass(rate,170,highQ[i]);
        outputHighpass[i].highpass(rate,170,highQ[i]);
    }
    for(std::size_t i=0;i<lowQ.size();++i){
        inputLowpass[i].lowpass(rate,std::min(11500.0,rate*0.38),lowQ[i]);
        outputLowpass[i].lowpass(rate,std::min(11500.0,rate*0.38),lowQ[i]);
    }
    for(std::size_t i=0;i<bands.size();++i){
        auto& band=bands[i];
        band.frequency=220*std::pow(2.0,double(i)/3.0);
        band.enabled=band.frequency<rate*0.41;
        band.filter.bandpass(rate,band.frequency,4.318473046);
        // Kameoka/Kuriyagawa spacing as used by Hoffman/Cook, DAFx 2008.
        // An input partial f produces sidebands f +/- m, separated by g(f).
        const double m=0.5*2.27*std::pow(band.frequency,0.477);
        band.phaseStep=2*pi*m/rate;
        const double cf=std::clamp(1-0.00083734*std::sqrt(band.frequency),0.05,0.99999);
        band.fastCoefficient=std::pow(cf,44100.0/rate);
        band.slowCoefficient=std::pow(band.fastCoefficient,1.0/50.0);
    }
    parameterCoefficient=coefficient(0.020,rate);
    fastCoefficient=coefficient(0.002,rate);
    slowAttack=coefficient(0.045,rate);slowRelease=coefficient(0.120,rate);
    gateCoefficient=coefficient(0.020,rate);
    gateFallCoefficient=coefficient(0.00075,rate);
    reset();
}

void Engine::reset(){
    for(auto& filter:inputHighpass)filter.clear();
    for(auto& filter:outputHighpass)filter.clear();
    for(auto& filter:inputLowpass)filter.clear();
    for(auto& filter:outputLowpass)filter.clear();
    std::size_t i=0;
    for(auto& band:bands){
        band.filter.clear();band.fast=band.slowIn=band.slowOut=0;
        band.phase=std::fmod(0.754877666*double(++i)*2*pi,2*pi);
    }
    fastEnergy=slowEnergy=0;gate=1;hold=0;sinceOnset=std::size_t(rate);onsetArmed=true;
    current=target;
}

void Engine::setParameters(Parameters parameters){
    target={unit(parameters.amount),unit(parameters.character,0.5),unit(parameters.focus,0.5),unit(parameters.attack,1)};
}

void Engine::process(const float* input,float* output,std::size_t frames){
    for(std::size_t n=0;n<frames;++n){
        std::array<double,2> dry{input[2*n],input[2*n+1]};
        for(auto& x:dry)if(!std::isfinite(x))x=0;
        const double smooth=1-parameterCoefficient;
        current.amount+=smooth*(target.amount-current.amount);
        current.character+=smooth*(target.character-current.character);
        current.focus+=smooth*(target.focus-current.focus);
        current.attack+=smooth*(target.attack-current.attack);
        if(target.amount==0&&std::abs(current.amount)<1e-12)current.amount=0;
        const double energy=(dry[0]*dry[0]+dry[1]*dry[1])*0.5;
        fastEnergy=fastCoefficient*fastEnergy+(1-fastCoefficient)*energy;
        const double slow=energy>slowEnergy?slowAttack:slowRelease;
        slowEnergy=slow*slowEnergy+(1-slow)*energy;
        if(fastEnergy<slowEnergy*1.35||fastEnergy<1e-9)onsetArmed=true;
        if(onsetArmed&&sinceOnset>std::size_t(rate*0.05)&&fastEnergy>std::max(1e-8,slowEnergy*3)){
            hold=std::size_t(rate*0.010);sinceOnset=0;onsetArmed=false;
        }
        ++sinceOnset;
        if(hold){--hold;gate*=gateFallCoefficient;}else gate=gateCoefficient*gate+(1-gateCoefficient);
        std::array<double,2> filtered=dry,delta{};
        for(int channel=0;channel<2;++channel){
            for(auto& filter:inputHighpass)filtered[channel]=filter.tick(filtered[channel],channel);
            for(auto& filter:inputLowpass)filtered[channel]=filter.tick(filtered[channel],channel);
        }
        const double focusFrequency=330*std::pow(24.0,current.focus);
        for(auto& band:bands){
            if(!band.enabled)continue;
            std::array<double,2> value{band.filter.tick(filtered[0],0),band.filter.tick(filtered[1],1)};
            const double envelope=std::sqrt((value[0]*value[0]+value[1]*value[1])*0.5);
            band.fast=follow(envelope,band.fast,band.fastCoefficient);
            band.slowIn=follow(envelope,band.slowIn,band.slowCoefficient);
            const double relative=std::clamp(band.fast/std::max(1e-10,band.slowIn),0.0,2.0);
            const double expansion=std::pow(relative,1.5*current.amount);
            const double expandedEnvelope=envelope*expansion;
            band.slowOut=follow(expandedEnvelope,band.slowOut,band.slowCoefficient);
            const double normalizer=std::clamp(band.slowIn/std::max(1e-10,band.slowOut),0.25,4.0);
            const double existing=std::clamp(expansion*normalizer-1,-1.0,3.0);
            const double octave=std::log2(band.frequency/focusFrequency);
            const double weight=std::exp(-0.5*std::pow(octave/1.75,2));
            const double oscillator=std::sin(band.phase);
            band.phase+=band.phaseStep;
            if(band.phase>=2*pi)band.phase-=2*pi;
            // Parallel residual: dry identity is exact at amount zero. Linked L/R
            // modulation preserves stereo coherence; no random per-channel phase.
            const double modulation=current.amount*weight*(0.90*current.character*oscillator+0.70*(1-current.character)*existing);
            for(int channel=0;channel<2;++channel)delta[channel]+=value[channel]*modulation;
        }
        const double attackGain=1-current.attack*(1-gate);
        for(int channel=0;channel<2;++channel){
            for(auto& filter:outputHighpass)delta[channel]=filter.tick(delta[channel],channel);
            for(auto& filter:outputLowpass)delta[channel]=filter.tick(delta[channel],channel);
            output[2*n+channel]=static_cast<float>(dry[channel]+delta[channel]*attackGain);
        }
    }
}
}

void* nerve_create(double rate){try{return new nerve::Engine(rate);}catch(...){return nullptr;}}
void nerve_destroy(void* engine){delete static_cast<nerve::Engine*>(engine);}
void nerve_reset(void* engine){if(engine)static_cast<nerve::Engine*>(engine)->reset();}
void nerve_set(void* engine,double amount,double character,double focus,double attack){if(engine)static_cast<nerve::Engine*>(engine)->setParameters({amount,character,focus,attack});}
void nerve_process(void* engine,const float* input,float* output,int frames){if(engine&&input&&output&&frames>0)static_cast<nerve::Engine*>(engine)->process(input,output,static_cast<std::size_t>(frames));}
