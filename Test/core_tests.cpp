#include "NerveCore.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::vector<float> signal(int rate,double frequency,double seconds=0.5){
    std::vector<float> audio(static_cast<std::size_t>(seconds*rate)*2);
    for(std::size_t n=0;n<audio.size()/2;++n)audio[2*n]=audio[2*n+1]=float(0.2*std::sin(6.283185307179586*frequency*double(n)/rate));
    return audio;
}
double rmsDifference(const std::vector<float>& a,const std::vector<float>& b,std::size_t start=0){
    double sum=0;for(std::size_t i=start;i<a.size();++i){const double d=double(a[i])-b[i];sum+=d*d;}
    return std::sqrt(sum/(a.size()-start));
}
}

int main(){try{
    for(int rate:{32000,44100,48000,96000,192000}){
        auto input=signal(rate,1000);std::vector<float> output(input.size());
        nerve::Engine bypass(rate);bypass.process(input.data(),output.data(),input.size()/2);
        require(output==input,"amount zero must be sample-identical");
        nerve::Engine engine(rate);engine.setParameters({0.9,0.85,0.5,1});engine.reset();
        engine.process(input.data(),output.data(),input.size()/2);
        require(rmsDifference(input,output,std::size_t(rate/5)*2)>0.008,"processing is inaudibly small on a sustained midrange tone");
        for(std::size_t n=0;n<output.size()/2;++n){
            require(std::isfinite(output[2*n]),"non-finite output");
            require(output[2*n]==output[2*n+1],"identical L/R must remain identical");
        }
        auto bass=signal(rate,60,1.0);output.resize(bass.size());engine.reset();
        engine.process(bass.data(),output.data(),bass.size()/2);
        require(rmsDifference(bass,output,std::size_t(rate/3)*2)<0.00002,"protected low-frequency tone changed");
        nerve::Engine whole(rate),blocked(rate);whole.setParameters({0.75,0.5,0.3,0.8});blocked.setParameters({0.75,0.5,0.3,0.8});
        whole.reset();blocked.reset();std::vector<float> a(input.size()),b=input;
        whole.process(input.data(),a.data(),input.size()/2);
        for(std::size_t frame=0;frame<input.size()/2;frame+=127){
            const auto count=std::min<std::size_t>(127,input.size()/2-frame);
            blocked.process(b.data()+frame*2,b.data()+frame*2,count);
        }
        require(a==b,"block-size or in-place processing mismatch");
        std::vector<float> silence(std::size_t(rate/2)*2,0),quiet(silence.size());
        engine.reset();engine.process(silence.data(),quiet.data(),silence.size()/2);
        require(quiet==silence,"silence must not generate audio");
        // A second onset while a tone is already sustaining must fade its wet
        // layer, not discontinuously erase it. Check residual curvature so a
        // smooth original attack is not mistaken for an effect-generated click.
        auto reattack=signal(rate,1000,0.9);
        const std::size_t onset=std::size_t(0.6*rate),ramp=std::size_t(0.001*rate);
        for(std::size_t frame=0;frame<reattack.size()/2;++frame){
            const double position=frame<onset?0:std::min(1.0,double(frame-onset)/ramp);
            const double amplitude=(0.04+0.20*position)/0.2;
            reattack[2*frame]*=float(amplitude);reattack[2*frame+1]=reattack[2*frame];
        }
        output.resize(reattack.size());engine.setParameters({0.95,0.94,0.5,1});engine.reset();
        engine.process(reattack.data(),output.data(),reattack.size()/2);
        double curvature=0;
        for(std::size_t frame=onset+2;frame<onset+std::size_t(0.030*rate);++frame){
            const double now=double(output[2*frame])-reattack[2*frame];
            const double prior=double(output[2*(frame-1)])-reattack[2*(frame-1)];
            const double older=double(output[2*(frame-2)])-reattack[2*(frame-2)];
            curvature=std::max(curvature,std::abs(now-2*prior+older));
        }
        // The gate's target changes at onset; its finite slope scales per sample
        // with 1/rate. An instantaneous mute instead has a rate-independent step.
        require(curvature<0.0028*48000.0/rate,"repeated-onset guard creates a discontinuity in the wet layer");
        std::cout<<"Repeated-onset residual curvature: "<<curvature<<"\n";
        std::cout<<rate<<" Hz: bypass, sub, stereo, in-place and block invariance OK\n";
    }
    std::mt19937 random(6172);std::uniform_real_distribution<float> noise(-0.4f,0.4f),parameter(0,1);
    nerve::Engine stress;std::vector<float> input(256),output(256);
    for(int block=0;block<1800;++block){
        for(auto& value:input)value=noise(random);
        stress.setParameters({parameter(random),parameter(random),parameter(random),parameter(random)});
        stress.process(input.data(),output.data(),128);
        for(auto value:output)require(std::isfinite(value)&&std::abs(value)<4,"parameter stress produced invalid output");
    }
    require(nerve_create(0)==nullptr&&nerve_create(std::numeric_limits<double>::quiet_NaN())==nullptr,"invalid sample rate accepted");
    std::cout<<"1800 automation blocks finite/bounded; invalid sample rates refused\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}return 0;}
