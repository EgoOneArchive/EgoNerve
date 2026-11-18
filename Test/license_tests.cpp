#include "License.h"
#include <iostream>
#include <stdexcept>

namespace {
void require(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
juce::String sign(const juce::var& claims,const juce::RSAKey& key){
    const auto body=juce::JSON::toString(claims,true);
    juce::String encoded="1";for(int i=0;i<202;++i)encoded+="ff";
    encoded+="003031300d060960864801650304020105000420"+juce::SHA256(body.toRawUTF8(),body.getNumBytesAsUTF8()).toHexString();
    juce::BigInteger value;value.parseString(encoded,16);require(key.applyToValue(value),"fixture signing failed");
    const auto hex=value.toString(16).paddedLeft('0',512);juce::MemoryBlock signature;signature.loadFromHexString(hex);
    auto* envelope=new juce::DynamicObject();envelope->setProperty("payload",juce::Base64::toBase64(body.toRawUTF8(),std::size_t(body.getNumBytesAsUTF8())));
    envelope->setProperty("signature",juce::Base64::toBase64(signature.getData(),signature.getSize()));return juce::JSON::toString(juce::var(envelope),true);
}
}
int main(int argc,char** argv){try{
    if(argc==2&&juce::String(argv[1])=="--runtime"){
        egonerve::License license;const auto until=juce::Time::getMillisecondCounterHiRes()+20000;
        while(!license.allowed()&&juce::Time::getMillisecondCounterHiRes()<until)juce::Thread::sleep(20);
        require(license.allowed(),"runtime activation/checkpoint not ready");
        std::cout<<"Runtime licence and protected clock checkpoint verified\n";return 0;
    }
    if(argc==2){
        juce::int64 expiry=0;
        require(egonerve::License::verify(juce::File(juce::String::fromUTF8(argv[1])).loadFileAsString(),egonerve::License::machineId(),juce::Time::currentTimeMillis()/1000,expiry),"production signed licence refused");
        std::cout<<"Production server signature and device binding verified\n";return 0;
    }
    juce::RSAKey publicKey,privateKey;
    std::array<int,8> seeds{173,281,379,487,593,691,787,883};
    // JUCE's two 1024-bit primes may produce a 2047-bit modulus. The
    // production verifier deliberately requires the full RSA2048 size.
    juce::BigInteger modulus;
    for(int attempt=0;attempt<32;++attempt){
        for(auto& seed:seeds)seed+=17;
        juce::RSAKey::createKeyPair(publicKey,privateKey,2048,seeds.data(),int(seeds.size()));
        modulus.parseString(publicKey.toString().fromFirstOccurrenceOf(",",false,false),16);
        if(modulus.getHighestBit()==2047)break;
    }
    require(modulus.getHighestBit()==2047,"fixture failed to produce a full RSA2048 modulus");
    const juce::String device="00112233445566778899AABBCCDDEEFF";
    constexpr juce::int64 now=1800000000;
    auto* object=new juce::DynamicObject();juce::var claims(object);
    object->setProperty("product","egonerve");object->setProperty("edition","full");object->setProperty("hwid",device);
    object->setProperty("iat",now-60);object->setProperty("exp",now+3600);
    juce::int64 expiry=0;
    auto valid=[&](const juce::String& doc){return egonerve::License::verifyFor(doc,device,now,expiry,"egonerve",publicKey.toString());};
    const auto good=sign(claims,privateKey);require(valid(good)&&expiry==now+3600,"signed valid licence refused");
    require(!egonerve::License::verifyFor(good,"FFEEDDCCBBAA99887766554433221100",now,expiry,"egonerve",publicKey.toString())&&expiry==0,"wrong machine accepted");
    require(!egonerve::License::verifyFor(good,device,now+3600,expiry,"egonerve",publicKey.toString()),"expired licence accepted");
    require(!egonerve::License::verifyFor(good,device,now-361,expiry,"egonerve",publicKey.toString()),"future issue time accepted");
    require(!valid("{}")&&!valid("not json")&&!valid(juce::String::repeatedString("a",8193)),"malformed document accepted");
    require(!egonerve::License::verifyFor(good,"",now,expiry,"egonerve",publicKey.toString()),"empty machine accepted");
    auto tampered=juce::JSON::parse(good);tampered.getDynamicObject()->setProperty("payload",juce::Base64::toBase64("{}",2));
    require(!valid(juce::JSON::toString(tampered)),"tampered payload accepted");
    tampered=juce::JSON::parse(good);auto signature=tampered["signature"].toString();
    signature=juce::String(signature[0]=='A'?"B":"A")+signature.substring(1);tampered.getDynamicObject()->setProperty("signature",signature);
    require(!valid(juce::JSON::toString(tampered)),"tampered signature accepted");
    object->setProperty("product","egoair");require(!valid(sign(claims,privateKey)),"other product accepted");object->setProperty("product","egonerve");
    object->setProperty("edition","trial");require(!valid(sign(claims,privateKey)),"other edition accepted");object->setProperty("edition","full");
    object->setProperty("exp",now+30*86400);require(!valid(sign(claims,privateKey)),"overlong validity accepted");
    object->setProperty("exp",now-60);require(!valid(sign(claims,privateKey)),"nonpositive validity accepted");
    object->setProperty("exp",juce::String(now+3600));require(!valid(sign(claims,privateKey)),"string expiry accepted");
    object->setProperty("exp",now+3600);object->setProperty("iat",0);require(!valid(sign(claims,privateKey)),"zero issue time accepted");
    juce::String wrongKey=publicKey.toString().upToFirstOccurrenceOf(",",true,false)+"b"+publicKey.toString().fromFirstOccurrenceOf(",",false,false).substring(1);
    require(!egonerve::License::verifyFor(good,device,now,expiry,"egonerve",wrongKey),"wrong signing key accepted");
    std::cout<<"RSA2048 signature, product, edition, device, expiry, issue time, bounded parsing and tamper checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<"\n";return 1;}}
