#include "License.h"
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
constexpr juce::int64 now=1800000000;
const juce::String device="00112233445566778899AABBCCDDEEFF";
int checks=0,rejected=0,accepted=0;
void require(bool pass,const juce::String& message){++checks;if(!pass)throw std::runtime_error(message.toStdString());}
juce::BigInteger integer(const juce::String& hex){juce::BigInteger n;n.parseString(hex,16);return n;}
juce::MemoryBlock bytes(const juce::BigInteger& value){juce::MemoryBlock b;b.loadFromHexString(value.toString(16).paddedLeft('0',512));return b;}
juce::var claims(){auto* c=new juce::DynamicObject();c->setProperty("product","egonerve");c->setProperty("edition","full");c->setProperty("hwid",device);c->setProperty("iat",now-60);c->setProperty("exp",now+3600);return juce::var(c);}
juce::String envelope(const juce::MemoryBlock& body,const juce::MemoryBlock& signature){
    auto* e=new juce::DynamicObject();e->setProperty("payload",juce::Base64::toBase64(body.getData(),body.getSize()));e->setProperty("signature",juce::Base64::toBase64(signature.getData(),signature.getSize()));return juce::JSON::toString(juce::var(e),true);
}
juce::MemoryBlock digestBlock(const juce::MemoryBlock& body){
    juce::String hex="1";for(int i=0;i<202;++i)hex+="ff";
    hex+="003031300d060960864801650304020105000420"+juce::SHA256(body).toHexString();return bytes(integer(hex));
}
juce::String signBody(const juce::String& text,const juce::RSAKey& privateKey){
    const juce::MemoryBlock body(text.toRawUTF8(),std::size_t(text.getNumBytesAsUTF8()));
    auto value=integer(juce::String::toHexString(digestBlock(body).getData(),256,0));
    require(privateKey.applyToValue(value),"test fixture signing failed");return envelope(body,bytes(value));
}
juce::String sign(const juce::var& c,const juce::RSAKey& privateKey){return signBody(juce::JSON::toString(c,true),privateKey);}
struct Keys {
    juce::RSAKey pub,priv;juce::BigInteger modulus;
    explicit Keys(int salt){
        std::array<int,8> seeds{173,281,379,487,593,691,787,883};
        for(int attempt=0;attempt<32;++attempt){
            for(auto& seed:seeds)seed+=17+salt;
            juce::RSAKey::createKeyPair(pub,priv,2048,seeds.data(),int(seeds.size()));
            modulus=integer(pub.toString().fromFirstOccurrenceOf(",",false,false));if(modulus.getHighestBit()==2047)break;
        }
        require(modulus.getHighestBit()==2047,"full-size test RSA2048 fixture unavailable");
    }
};
}

int main(int argc,char** argv){try{
    Keys keys(0);const auto good=sign(claims(),keys.priv);juce::int64 expiry=0;
    auto verify=[&](const juce::String& text,juce::int64 time=now,const juce::String& hw=device){return egonerve::License::verifyFor(text,hw,time,expiry,"egonerve",keys.pub.toString());};
    auto deny=[&](const juce::String& text,const juce::String& name){expiry=123;const bool ok=verify(text);require(!ok&&expiry==0,name);++rejected;};
    auto allow=[&](const juce::String& text,const juce::String& name){require(verify(text),name);++accepted;};
    allow(good,"valid signed fixture refused");
    auto e=juce::JSON::parse(good);juce::MemoryOutputStream bodyStream,sigStream;
    require(juce::Base64::convertFromBase64(bodyStream,e["payload"].toString()),"body fixture decode");
    require(juce::Base64::convertFromBase64(sigStream,e["signature"].toString()),"signature fixture decode");
    const auto body=bodyStream.getMemoryBlock(),signature=sigStream.getMemoryBlock();
    for(std::size_t i=0;i<signature.getSize();++i){auto changed=signature;static_cast<unsigned char*>(changed.getData())[i]^=0x80;deny(envelope(body,changed),"one-byte signature mutation accepted at"+juce::String(int(i)));}
    for(std::size_t size=0;size<256;++size)deny(envelope(body,juce::MemoryBlock(signature.getData(),size)),"truncated signature accepted");
    auto extended=signature;extended.append("x",1);deny(envelope(body,extended),"257byte signature accepted");
    deny(envelope(body,juce::MemoryBlock(256,true)),"zero signature accepted");
    deny(envelope(body,bytes(keys.modulus)),"signature equal to modulus accepted");
    auto plus=integer(juce::String::toHexString(signature.getData(),256,0));plus+=keys.modulus;
    if(plus.getHighestBit()<=2047)deny(envelope(body,bytes(plus)),"valid signature plus modulus accepted");
    for(std::size_t i=0;i<body.getSize();++i){auto changed=body;static_cast<unsigned char*>(changed.getData())[i]^=1;deny(envelope(changed,signature),"unsigned payload mutation accepted");}
    for(const auto* malformed:{"","not json","null","false","true","42","[]","{}","{\"payload\":null,\"signature\":null}","{\"payload\":[],\"signature\":{}}","{\"payload\":\"!\",\"signature\":\"!\"}"})deny(malformed,"malformed envelope accepted");
    for(const char* field:{"payload","signature"}){
        auto changed=juce::JSON::parse(good);changed.getDynamicObject()->removeProperty(field);deny(juce::JSON::toString(changed),"missing envelope field accepted");
        for(const auto& value:std::array<juce::var,4>{juce::var(12),juce::var(true),juce::var(),juce::var(juce::Array<juce::var>{})}){changed=juce::JSON::parse(good);changed.getDynamicObject()->setProperty(field,value);deny(juce::JSON::toString(changed),"wrong envelope field type accepted");}
    }
    deny(juce::String::repeatedString("x",8193),"oversized document accepted");
    deny(signBody(juce::String::repeatedString(" ",4097),keys.priv),"oversized signed body accepted");
    for(const char* invalid:{"null","true","[]","{}","not json"})deny(signBody(invalid,keys.priv),"signed nonclaims body accepted");
    for(const char* field:{"product","edition","hwid","iat","exp"}){
        auto c=claims();c.getDynamicObject()->removeProperty(field);deny(sign(c,keys.priv),"missing signed claim accepted");
    }
    for(const auto* product:{"egoair","egogen","EGONERVE","egonerve ","../egonerve"}){auto c=claims();c.getDynamicObject()->setProperty("product",product);deny(sign(c,keys.priv),"wrong product accepted");}
    for(const auto* edition:{"trial","lite","FULL","full ",""}){auto c=claims();c.getDynamicObject()->setProperty("edition",edition);deny(sign(c,keys.priv),"wrong edition accepted");}
    for(const auto* hw:{"","00112233445566778899aabbccddeeff","FFEEDDCCBBAA99887766554433221100","ANY"}){auto c=claims();c.getDynamicObject()->setProperty("hwid",hw);deny(sign(c,keys.priv),"wrong signed device accepted");}
    require(!verify(good,now,""),"empty current device accepted");++rejected;
    require(!verify(good,now,"FFEEDDCCBBAA99887766554433221100"),"other current device accepted");++rejected;
    for(const char* field:{"iat","exp"})for(const auto& value:std::array<juce::var,5>{juce::var("1800000000"),juce::var(1800000000.0),juce::var(true),juce::var(),juce::var(juce::Array<juce::var>{})}){auto c=claims();c.getDynamicObject()->setProperty(field,value);deny(sign(c,keys.priv),"noninteger time accepted");}
    for(juce::int64 issued:{juce::int64(-1),juce::int64(0),now+301}){auto c=claims();c.getDynamicObject()->setProperty("iat",issued);deny(sign(c,keys.priv),"invalid issue time accepted");}
    for(juce::int64 exp:{now-1,now,now-60,juce::int64(9223372036854775807LL)}){auto c=claims();c.getDynamicObject()->setProperty("exp",exp);deny(sign(c,keys.priv),"invalid expiry accepted");}
    require(verify(good,now+3599)&&!verify(good,now+3600),"expiry boundary incorrect");accepted++;rejected++;
    require(verify(good,now-360)&&!verify(good,now-361),"future issue tolerance boundary incorrect");accepted++;rejected++;
    auto c=claims();c.getDynamicObject()->setProperty("iat",now);c.getDynamicObject()->setProperty("exp",now+30*86400);allow(sign(c,keys.priv),"exact30day duration refused");
    c.getDynamicObject()->setProperty("exp",now+30*86400+1);deny(sign(c,keys.priv),"over30day duration accepted");
    Keys wrong(97);require(!egonerve::License::verifyFor(good,device,now,expiry,"egonerve",wrong.pub.toString()),"other signer key accepted");++rejected;
    require(!egonerve::License::verify(good,device,now,expiry),"test signer accepted by fixed production key");++rejected;
    // An explicit exponent1 key is a deliberately caller-provided test hook,
    // not the runtime key. Demonstrate this distinction without weakening the
    // production verifier or treating it as a production forgery.
    const auto forgedForOne=envelope(body,digestBlock(body));
    require(egonerve::License::verifyFor(forgedForOne,device,now,expiry,"egonerve","1,"+keys.modulus.toString(16)),"explicit custom exponent1 fixture unexpected");
    require(!egonerve::License::verify(forgedForOne,device,now,expiry),"custom exponent1 signature accepted by production key");++rejected;
    // The signature verifier is deliberately stateless: rolling a
    // supplied time back inside a still-signed interval accepts the old token.
    // Runtime 0.6.1 additionally enforces ClockPolicy and the checkpoint.
    const bool expired=!verify(good,now+4000),rollback=verify(good,now);
    require(expired&&rollback,"clock-policy probe changed unexpectedly");
    auto* report=new juce::DynamicObject();report->setProperty("checks",checks);report->setProperty("negative_rejections",rejected);report->setProperty("legitimate_boundary_acceptances",accepted);
    report->setProperty("signature_mutation_positions",256);report->setProperty("signature_truncation_lengths",256);report->setProperty("unsigned_body_mutation_positions",int(body.getSize()));
    report->setProperty("unexpected_acceptances",0);report->setProperty("fixed_production_key_rejects_test_and_exponent1_signatures",true);
    report->setProperty("static_verifier_clock_rollback_inside_signed_interval_reaccepts_token",rollback);report->setProperty("clock_probe_changes_system_clock",false);
    report->setProperty("limitations","Static verifier only; no live worker/server/revocation probe; uses own test-only keys, no credentials/cache/network read. Stateless wall-clock validity does not prevent replay after clock rollback within a signed interval.");
    const auto json=juce::JSON::toString(juce::var(report),true);
    if(argc==2)require(juce::File(juce::String::fromUTF8(argv[1])).replaceWithText(json),"report write failed");
    std::cout<<json<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
