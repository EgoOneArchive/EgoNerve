#include "WornEffects.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
std::vector<float> tone(double rate,double seconds=2){
    std::vector<float> data(std::size_t(rate*seconds)*2);
    for(std::size_t i=0;i<data.size()/2;++i)data[2*i]=data[2*i+1]=float(.2*std::sin(6.283185307179586*431*double(i)/rate));
    return data;
}
double difference(const std::vector<float>& a,const std::vector<float>& b,std::size_t first){
    double power=0;for(std::size_t i=2*first;i<a.size();++i)power+=std::pow(double(a[i])-b[i],2);
    return std::sqrt(power/(a.size()-2*first));
}
std::vector<float> render(double rate,nerve::WornParameters p,const std::vector<float>& input,int block=0){
    nerve::WornEffects effect(rate);effect.setParameters(p);effect.reset();std::vector<float> output(input.size());
    const auto run=[&](std::size_t first,std::size_t count){
        for(std::size_t i=first;i<first+count;++i){
            const std::array<float,2> frame{input[2*i],input[2*i+1]};
            const auto result=effect.process(frame,frame);output[2*i]=result[0];output[2*i+1]=result[1];
        }
    };
    if(block==0)run(0,input.size()/2);
    else for(std::size_t i=0;i<input.size()/2;i+=std::size_t(block)){
        const auto count=std::min<std::size_t>(std::size_t(block),input.size()/2-i);
        effect.setParameters(p);run(i,count);
    }
    return output;
}
}
int main(){try{
    for(double rate:{32000.0,48000.0,96000.0}){
        const auto input=tone(rate);const std::vector<float> silence(input.size(),0);
        nerve::WornParameters off;
        require(render(rate,off,input)==input,"disabled worn effects are not exact dry");
        require(render(rate,off,silence)==silence,"disabled worn effects generate silence noise");
        nerve::WornParameters warp;warp.warp=.8f;warp.warpRate=.48f;warp.warpWear=.8f;warp.warpOn=true;
        const auto moved=render(rate,warp,input);
        require(difference(input,moved,std::size_t(rate*.2))>.005,"Warp has no audible pitch movement");
        require(render(rate,warp,silence)==silence,"Warp generates audio from silence");
        require(moved==render(rate,warp,input,127),"Warp depends on host block size");
        nerve::WornParameters circuit;circuit.circuit=.85f;circuit.circuitTone=.75f;circuit.circuitChaos=.8f;circuit.circuitOn=true;
        const auto broken=render(rate,circuit,input);
        require(difference(input,broken,std::size_t(rate*.2))>.005,"Circuit has no audible contact interruptions");
        require(render(rate,circuit,silence)==silence,"Circuit generates audio from silence");
        require(broken==render(rate,circuit,input,127),"Circuit depends on host block size");
        for(const auto* audio:{&moved,&broken})for(std::size_t i=0;i<audio->size();++i){
            require(std::isfinite((*audio)[i])&&std::abs((*audio)[i])<1,"Worn effects output is invalid");
            if(i%2==0)require((*audio)[i]==(*audio)[i+1],"Worn effects decorrelate identical channels");
        }
        std::cout<<rate<<" Hz: dry/silence, audible WARP/CIRCUIT, stereo and block invariance OK\n";
    }
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}return 0;}
