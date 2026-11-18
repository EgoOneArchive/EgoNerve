#include <juce_cryptography/juce_cryptography.h>
#include <array>
#include <iostream>
int main(){juce::RSAKey pub,priv;std::array<int,8> s{173,281,379,487,593,691,787,883};juce::RSAKey::createKeyPair(pub,priv,2048,s.data(),8);juce::BigInteger n;n.parseString(pub.toString().fromFirstOccurrenceOf(",",false,false),16);std::cout<<"fixture modulus highestBit="<<n.getHighestBit()<<" bits="<<n.getHighestBit()+1<<"\n";return 0;}
