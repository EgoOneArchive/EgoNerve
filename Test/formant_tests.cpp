#include "FormantVoice.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::vector<float> source(double rate){std::vector<float> data(std::size_t(rate)*2);for(std::size_t i=0;i<data.size()/2;++i){const double t=double(i)/rate;data[2*i]=data[2*i+1]=float(.08*std::sin(6.283185307179586*110*t)+.04*std::sin(6.283185307179586*440*t)+.02*std::sin(6.283185307179586*1320*t));}return data;}
std::vector<float> render(double rate,nerve::FormantParameters p,const std::vector<float>& input){nerve::FormantVoice fx(rate);fx.setParameters(p);fx.reset();std::vector<float> out(input.size());for(std::size_t i=0;i<input.size()/2;++i){auto frame=fx.process({input[2*i],input[2*i+1]});out[2*i]=frame[0];out[2*i+1]=frame[1];}return out;}
double difference(const std::vector<float>& a,const std::vector<float>& b,std::size_t first){double sum=0;for(std::size_t i=2*first;i<a.size();++i)sum+=std::pow(double(a[i])-b[i],2);return std::sqrt(sum/(a.size()-2*first));}
}
int main(){try{
 for(double rate:{32000.0,48000.0,96000.0}){
  const auto dry=source(rate);const std::vector<float> silence(dry.size(),0);
  nerve::FormantParameters off;require(render(rate,off,dry)==dry,"disabled Throat is not dry");
  nerve::FormantParameters p;p.amount=.8f;p.vowel=.37f;p.throat=.56f;p.resonance=.62f;p.enabled=true;
  const auto wet=render(rate,p,dry);require(difference(dry,wet,std::size_t(rate*.1))>.003,"Throat has no audible formant transformation");
  require(wet==render(rate,p,dry),"Throat is not deterministic");require(render(rate,p,silence)==silence,"Throat generates audio from silence");
  auto vowel=p;vowel.vowel=.9f;require(difference(wet,render(rate,vowel,dry),std::size_t(rate*.1))>.001,"Vowel morph is cosmetic");
  auto throat=p;throat.throat=.1f;require(difference(wet,render(rate,throat,dry),std::size_t(rate*.1))>.001,"Throat size is cosmetic");
  for(std::size_t i=0;i<wet.size();++i){require(std::isfinite(wet[i])&&std::abs(wet[i])<=1,"Throat output invalid");if(i%2==0)require(wet[i]==wet[i+1],"Throat decorrelates identical channels");}
  std::cout<<rate<<" Hz: audible formants, morph, dry/silence, stereo and determinism OK\n";
 }
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}return 0;}
