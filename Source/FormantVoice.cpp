#include "FormantVoice.h"
#include <algorithm>
#include <cmath>

namespace nerve {
namespace {
constexpr double pi=3.14159265358979323846;
constexpr std::array<std::array<double,5>,5> vowels{{
    {730,1090,2440,3400,4500}, // AH
    {530,1840,2480,3500,4500}, // EH
    {390,1990,2550,3400,4500}, // EE
    {570, 840,2410,3300,4500}, // OH
    {440,1020,2240,3300,4500}  // OO
}};
constexpr std::array<double,5> weights{1,.52,.27,.13,.055};
float unit(float value,float fallback){return std::isfinite(value)?std::clamp(value,0.f,1.f):fallback;}
float clean(float value){return std::isfinite(value)?value:0.f;}
}
FormantVoice::FormantVoice(double sampleRate):rate(std::isfinite(sampleRate)&&sampleRate>=8000&&sampleRate<=384000?sampleRate:48000){
    follow=1-std::exp(-1/(rate*.020));powerFollow=1-std::exp(-1/(rate*.045));reset();
}
void FormantVoice::setParameters(const FormantParameters& p){
    target.amount=unit(p.amount,0);target.vowel=unit(p.vowel,0);target.throat=unit(p.throat,.5f);target.resonance=unit(p.resonance,.4f);target.enabled=p.enabled;
}
void FormantVoice::reset(){current=target;gain=target.enabled?1:0;filters={};power=0;activityLevel=0;}
std::array<float,2> FormantVoice::process(std::array<float,2> input){
    auto smooth=[this](float& value,float next){value+=float(follow*(next-value));if(std::abs(value-next)<1e-7)value=next;};
    smooth(current.amount,target.amount);smooth(current.vowel,target.vowel);smooth(current.throat,target.throat);smooth(current.resonance,target.resonance);
    gain+=follow*((target.enabled?1:0)-gain);if(std::abs(gain-(target.enabled?1:0))<1e-9)gain=target.enabled?1:0;
    const double vowel=current.vowel*4;
    const int first=std::min(3,int(vowel)),second=first+1;
    const double morph=vowel-first,scale=(.72+.65*current.throat),damping=1/(2.4+6.5*current.resonance);
    std::array<float,2> result{};double deltaPower=0;
    for(int channel=0;channel<2;++channel){
        const double dry=clean(input[channel]);
        double wet=0;
        for(std::size_t band=0;band<filters.size();++band){
            const double frequency=vowels[std::size_t(first)][band]+morph*(vowels[std::size_t(second)][band]-vowels[std::size_t(first)][band]);
            const double f=2*std::sin(pi*std::min(rate*.12,frequency*scale)/rate);
            auto& state=filters[band][std::size_t(channel)];
            const double high=dry-state.low-damping*state.band;
            state.band=std::clamp(state.band+f*high,-8.0,8.0);
            state.low=std::clamp(state.low+f*state.band,-8.0,8.0);
            wet+=weights[band]*state.band*damping;
        }
        // Keep a stable level across vowels; this is filtering, not added audio.
        wet=std::tanh(wet*1.35);
        const double amount=gain*current.amount;
        result[std::size_t(channel)]=float(dry+amount*(wet-dry));
        deltaPower+=std::pow(result[std::size_t(channel)]-dry,2)*.5;
    }
    power+=powerFollow*(deltaPower-power);activityLevel=float(std::sqrt(std::max(0.0,power)));
    return result;
}
}
