#include "WornEffects.h"
#include <algorithm>
#include <cmath>

namespace nerve {
namespace {
constexpr double pi=3.14159265358979323846;
float unit(float value,float fallback){return std::isfinite(value)?std::clamp(value,0.f,1.f):fallback;}
double clean(float value){return std::isfinite(value)?double(value):0;}
}

WornEffects::WornEffects(double sampleRate):rate(std::isfinite(sampleRate)&&sampleRate>=8000&&sampleRate<=384000?sampleRate:48000){
    follow=1-std::exp(-1/(rate*.020));
    activityFollow=1-std::exp(-1/(rate*.045));
    delay.resize(std::size_t(rate*.10)+8);
    reset();
}
void WornEffects::setParameters(const WornParameters& p){
    target=p;
    target.warp=unit(p.warp,0);target.warpWear=unit(p.warpWear,.5f);
    target.warpRate=std::isfinite(p.warpRate)?std::clamp(p.warpRate,.05f,12.f):.35f;
    target.circuit=unit(p.circuit,0);target.circuitTone=unit(p.circuitTone,.6f);target.circuitChaos=unit(p.circuitChaos,.5f);
}
void WornEffects::reset(){
    current=target;warpGain=target.warpOn?1:0;circuitGain=target.circuitOn?1:0;phase=drift=driftTarget=warpPower=circuitPower=0;
    contact=contactTarget=1;envelope=0;warpCountdown=circuitCountdown=0;writePosition=0;
    rng=0x574f524e;activityPower={};std::fill(delay.begin(),delay.end(),std::array<float,2>{});
}
double WornEffects::random(){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return double(rng)/4294967296.0;}
std::array<float,2> WornEffects::warpSample(std::array<float,2> input){
    delay[writePosition]=input;
    const double hz=.05*std::pow(240.0,current.warpRate);
    phase+=2*pi*hz/rate;if(phase>=2*pi)phase-=2*pi;
    if(--warpCountdown<=0){driftTarget=2*random()-1;warpCountdown=std::max(1,int(rate*(.08+.35*random())));}
    drift+=follow*.12*(driftTarget-drift);
    const double depth=current.warp*current.warp;
    const double offset=rate*(.006+depth*(.008+.006*current.warpWear)*std::sin(phase)+depth*.003*current.warpWear*drift);
    double read=double(writePosition)+double(delay.size())-offset;
    while(read>=delay.size())read-=delay.size();
    const auto first=std::size_t(read),second=(first+1)%delay.size();
    const double fraction=read-std::floor(read);
    std::array<float,2> result;
    for(int ch=0;ch<2;++ch){
        const double delayed=double(delay[first][ch])*(1-fraction)+delay[second][ch]*fraction;
        // Worn tape loses a little level with the modulation, without adding noise.
        const double worn=delayed*(1-.13*depth*current.warpWear*(.5+.5*std::sin(phase+1.7)));
        result[ch]=float(double(input[ch])+warpGain*current.warp*(worn-input[ch]));
    }
    writePosition=(writePosition+1)%delay.size();return result;
}
std::array<float,2> WornEffects::circuitSample(std::array<float,2> input,std::array<float,2> detector){
    const double peak=std::max(std::abs(clean(detector[0])),std::abs(clean(detector[1])));
    envelope+=((peak>envelope?1-std::exp(-1/(rate*.002)):1-std::exp(-1/(rate*.055))))*(peak-envelope);
    if(--circuitCountdown<=0){
        const double activity=std::clamp(envelope*5,0.0,1.0);
        const double gap=.012+(1-current.circuit)*.20;
        circuitCountdown=std::max(1,int(rate*gap*(.35+1.3*random())));
        // Breaks happen only while an actual input is present. Chaos varies both
        // their depth and duration; no independent crackle is added to silence.
        contactTarget=activity>.005&&random()<(.22+.65*current.circuit)?1-(.45+.55*random())*current.circuit:1;
        if(current.circuitChaos<.5&&contactTarget<1)contactTarget=1-(1-contactTarget)*(2*current.circuitChaos);
    }
    contact+=follow*(3+7*current.circuitChaos)*(contactTarget-contact);
    if(std::abs(contact-contactTarget)<1e-7)contact=contactTarget;
    const double edge=(2*random()-1)*current.circuitTone*current.circuitChaos*(1-contact)*.35;
    const double gain=1+circuitGain*(std::clamp(contact+edge,0.0,1.15)-1);
    return {float(clean(input[0])*gain),float(clean(input[1])*gain)};
}
std::array<float,2> WornEffects::process(std::array<float,2> input,std::array<float,2> detector){
    auto smooth=[this](float& value,float next){value+=float(follow*(next-value));if(std::abs(value-next)<1e-7)value=next;};
    smooth(current.warp,target.warp);smooth(current.warpRate,target.warpRate);smooth(current.warpWear,target.warpWear);
    smooth(current.circuit,target.circuit);smooth(current.circuitTone,target.circuitTone);smooth(current.circuitChaos,target.circuitChaos);
    warpGain+=follow*((target.warpOn?1:0)-warpGain);circuitGain+=follow*((target.circuitOn?1:0)-circuitGain);
    if(std::abs(warpGain-(target.warpOn?1:0))<1e-9)warpGain=target.warpOn?1:0;
    if(std::abs(circuitGain-(target.circuitOn?1:0))<1e-9)circuitGain=target.circuitOn?1:0;
    const auto beforeWarp=input;input=warpSample(input);
    double wp=0;for(int ch=0;ch<2;++ch)wp+=.5*std::pow(double(input[ch])-beforeWarp[ch],2);
    const auto beforeCircuit=input;input=circuitSample(input,detector);
    double cp=0;for(int ch=0;ch<2;++ch)cp+=.5*std::pow(double(input[ch])-beforeCircuit[ch],2);
    warpPower+=activityFollow*(wp-warpPower);circuitPower+=activityFollow*(cp-circuitPower);
    return input;
}
std::array<float,2> WornEffects::activity() const{return {float(std::sqrt(std::max(0.0,warpPower))),float(std::sqrt(std::max(0.0,circuitPower)))};}
}
