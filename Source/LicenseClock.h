#pragma once
#include <juce_cryptography/juce_cryptography.h>
#include <atomic>
#include <limits>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <dpapi.h>
 #include "ProtectedApi.h"
#endif

namespace egonerve {
// Worker owns authorize/revoke. Audio callers may use allowed/trustedNow;
// those perform only bounded lock-free atomic operations and clock arithmetic.
class ClockPolicy final {
public:
    bool authorize(const juce::String& fingerprint,juce::int64 issued,juce::int64 expires,
                   juce::int64 wallSeconds,juce::int64 steadyMillis,juce::int64 checkpointFloor){
        if(fingerprint.isEmpty()||!saneUtc(issued)||!saneUtc(expires)||!saneUtc(wallSeconds)
            ||!saneUtc(checkpointFloor)||steadyMillis<0||expires<=issued||expires-issued>30*86400
            ||issued>wallSeconds+300||wallSeconds<checkpointFloor-300){revoke();return false;}
        const auto previous=snapshot();
        const bool clockKnown=previous.utc>0;
        if(clockKnown&&steadyMillis<previous.steady){revoke();return false;}
        juce::int64 effective=std::max({wallSeconds*1000,checkpointFloor*1000,issued*1000});
        if(clockKnown)effective=std::max(effective,effectiveMillis(previous,wallSeconds,steadyMillis));
        if(effective>=expires*1000){revoke();return false;}
        auto limit=addSaturated(steadyMillis,expires*1000-effective);
        if(clockKnown&&lastFingerprint==fingerprint)limit=std::min(limit,previous.deadline);
        if(limit<=steadyMillis){revoke();return false;}
        sequence.fetch_add(1,std::memory_order_acq_rel);
        baseUtcMillis.store(effective,std::memory_order_relaxed);baseSteady.store(steadyMillis,std::memory_order_relaxed);
        expiry.store(expires,std::memory_order_relaxed);deadline.store(limit,std::memory_order_relaxed);
        // A fresh online checkpoint may explicitly reset a poisoned future
        // floor after revoke; ordinary authorization never lowers it.
        const auto floor=clockKnown?std::max(previous.floor,effective):effective;
        highWaterMillis.store(floor,std::memory_order_relaxed);
        lastFingerprint=fingerprint;active.store(true,std::memory_order_release);
        sequence.fetch_add(1,std::memory_order_release);return true;
    }
    bool allowed(juce::int64 wallSeconds,juce::int64 steadyMillis) const {
        // Normal worker refreshes keep the preceding signed grant live until
        // all new bounds are published. Audio never waits for a writer or
        // temporarily loses access merely because a sequence is being updated.
        if(!active.load(std::memory_order_acquire)||!saneUtc(wallSeconds)||steadyMillis<0)return false;
        const auto end=deadline.load(std::memory_order_relaxed),exp=expiry.load(std::memory_order_relaxed);
        const auto floor=highWaterMillis.load(std::memory_order_relaxed);
        return wallSeconds*1000>=floor-300000&&wallSeconds<exp&&steadyMillis<end;
    }
    juce::int64 trustedNow(juce::int64 wallSeconds,juce::int64 steadyMillis) const {
        const auto state=snapshot();
        if(state.utc<=0||!saneUtc(wallSeconds)||steadyMillis<state.steady)return 0;
        const auto effective=effectiveMillis(state,wallSeconds,steadyMillis);
        if(sequence.load(std::memory_order_acquire)!=state.epoch)return 0;
        return effective/1000;
    }
    void revoke(){
        sequence.fetch_add(1,std::memory_order_acq_rel);active.store(false,std::memory_order_relaxed);
        sequence.fetch_add(1,std::memory_order_release);
    }
    // A fresh authenticated server time may recover an incorrectly advanced
    // local wall clock/checkpoint. Never call this while merely loading cache.
    bool resetFromOnline(juce::int64 signedIat,juce::int64 steadyMillis){
        if(!saneUtc(signedIat)||steadyMillis<0)return false;
        sequence.fetch_add(1,std::memory_order_acq_rel);active.store(false,std::memory_order_relaxed);
        baseUtcMillis.store(signedIat*1000,std::memory_order_relaxed);baseSteady.store(steadyMillis,std::memory_order_relaxed);
        highWaterMillis.store(signedIat*1000,std::memory_order_relaxed);expiry.store(0,std::memory_order_relaxed);
        deadline.store(0,std::memory_order_relaxed);lastFingerprint.clear();sequence.fetch_add(1,std::memory_order_release);return true;
    }
private:
    struct State {bool active=false;juce::int64 utc=0,steady=0,expiry=0,deadline=0,floor=0;std::uint64_t epoch=0;};
    static bool saneUtc(juce::int64 value){return value>0&&value<253402300800LL;}
    static juce::int64 addSaturated(juce::int64 a,juce::int64 b){return b>std::numeric_limits<juce::int64>::max()-a?std::numeric_limits<juce::int64>::max():a+b;}
    State snapshot() const {
        State s;s.epoch=sequence.load(std::memory_order_acquire);if(s.epoch&1)return s;
        s.active=active.load(std::memory_order_relaxed);s.utc=baseUtcMillis.load(std::memory_order_relaxed);
        s.steady=baseSteady.load(std::memory_order_relaxed);s.expiry=expiry.load(std::memory_order_relaxed);
        s.deadline=deadline.load(std::memory_order_relaxed);s.floor=highWaterMillis.load(std::memory_order_relaxed);
        if(sequence.load(std::memory_order_acquire)!=s.epoch)s.active=false;return s;
    }
    static juce::int64 effectiveMillis(const State& s,juce::int64 wall,juce::int64 steady){return std::max({wall*1000,s.floor,addSaturated(s.utc,steady-s.steady)});}
    std::atomic<std::uint64_t> sequence{0};std::atomic<bool> active{false};
    std::atomic<juce::int64> baseUtcMillis{0},baseSteady{0},expiry{0};
    std::atomic<juce::int64> deadline{0},highWaterMillis{0};
    juce::String lastFingerprint;
};

class ClockCheckpoint final {
public:
    enum class Result {ok,missing,invalid,ioFailure,unsupported};
    ClockCheckpoint(juce::File target,juce::String machine):file(std::move(target)),device(std::move(machine)){}
    Result load(juce::int64& floor) const {
        floor=0;
       #if JUCE_WINDOWS
        Guard guard(file);if(!guard)return Result::ioFailure;return loadUnlocked(floor);
       #else
        return Result::unsupported;
       #endif
    }
    Result mergeAndSave(juce::int64 candidate,juce::int64& floor) const {
        floor=0;
       #if JUCE_WINDOWS
        Guard guard(file);if(!guard)return Result::ioFailure;
        auto result=loadUnlocked(floor);if(result!=Result::ok)return result;
        if(!sane(candidate))return Result::invalid;floor=std::max(floor,candidate);return saveUnlocked(floor);
       #else
        juce::ignoreUnused(candidate);return Result::unsupported;
       #endif
    }
    // Call only after a newly authenticated HTTPS200 response has passed the
    // product/device/signature checks. It deliberately recovers missing,
    // damaged or future-poisoned checkpoints using the signed server iat.
    Result setFromOnline(juce::int64 signedIat,juce::int64& floor) const {
        floor=0;if(!sane(signedIat))return Result::invalid;
       #if JUCE_WINDOWS
        Guard guard(file);if(!guard)return Result::ioFailure;
        const auto result=saveUnlocked(signedIat);if(result==Result::ok)floor=signedIat;return result;
       #else
        return Result::unsupported;
       #endif
    }
private:
    static bool sane(juce::int64 value){return value>0&&value<253402300800LL;}
    const juce::File file;const juce::String device;
   #if JUCE_WINDOWS
    struct Guard {
        HANDLE handle=nullptr;bool held=false;
        explicit Guard(const juce::File& file){
            const auto path=file.getFullPathName().toLowerCase();
            const auto name=juce::String(EGO_OBF("Local\\EgoNerveClock_"))+juce::SHA256(path.toRawUTF8(),std::size_t(path.getNumBytesAsUTF8())).toHexString();
            handle=CreateMutexW(nullptr,FALSE,name.toWideCharPointer());
            if(handle){const auto result=WaitForSingleObject(handle,5000);held=result==WAIT_OBJECT_0||result==WAIT_ABANDONED;}
        }
        ~Guard(){if(held)ReleaseMutex(handle);if(handle)CloseHandle(handle);}
        explicit operator bool() const {return held;}
    };
    juce::MemoryBlock entropy() const {const auto text=juce::String(EGO_OBF("EgoNerve-clock-v1|"))+device;return juce::SHA256(text.toRawUTF8(),std::size_t(text.getNumBytesAsUTF8())).getRawData();}
    Result loadUnlocked(juce::int64& floor) const {
        floor=0;if(!file.exists())return Result::missing;
        if(!file.existsAsFile()||file.getSize()<=0||file.getSize()>4096||device.isEmpty())return Result::invalid;
        juce::MemoryBlock sealed;if(!file.loadFileAsData(sealed)||sealed.getSize()>4096)return Result::ioFailure;
        const auto ent=entropy();DATA_BLOB input{DWORD(sealed.getSize()),static_cast<BYTE*>(sealed.getData())};
        DATA_BLOB additional{DWORD(ent.getSize()),const_cast<BYTE*>(static_cast<const BYTE*>(ent.getData()))},plain{};
        using UnprotectFn=BOOL(WINAPI*)(DATA_BLOB*,LPWSTR*,DATA_BLOB*,PVOID,CRYPTPROTECT_PROMPTSTRUCT*,DWORD,DATA_BLOB*);
        const auto unprotect=(UnprotectFn)prot::resolve(EGO_OBF("crypt32.dll"),EGO_OBF("CryptUnprotectData"));
        if(!unprotect||!unprotect(&input,nullptr,&additional,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain))return Result::invalid;
        const auto data=juce::String::fromUTF8(reinterpret_cast<const char*>(plain.pbData),int(plain.cbData));
        SecureZeroMemory(plain.pbData,plain.cbData);LocalFree(plain.pbData);
        const auto parsed=juce::JSON::parse(data);
        if(!parsed.isObject()||!parsed[EGO_ID("product")].isString()||parsed[EGO_ID("product")].toString()!=EGO_OBF("egonerve")
            ||!parsed[EGO_ID("device")].isString()||parsed[EGO_ID("device")].toString()!=device
            ||!(parsed[EGO_ID("version")].isInt()||parsed[EGO_ID("version")].isInt64())||int(parsed[EGO_ID("version")])!=1
            ||!(parsed[EGO_ID("utc")].isInt64()||parsed[EGO_ID("utc")].isInt()))return Result::invalid;
        const auto value=juce::int64(parsed[EGO_ID("utc")]);if(!sane(value))return Result::invalid;floor=value;return Result::ok;
    }
    Result saveUnlocked(juce::int64 floor) const {
        if(!sane(floor)||device.isEmpty())return Result::invalid;
        auto* object=new juce::DynamicObject();object->setProperty(EGO_OBF("product"),EGO_OBF("egonerve"));object->setProperty(EGO_OBF("device"),device);
        object->setProperty(EGO_OBF("version"),1);object->setProperty(EGO_OBF("utc"),floor);
        const auto text=juce::JSON::toString(juce::var(object),true);const auto ent=entropy();
        DATA_BLOB input{DWORD(text.getNumBytesAsUTF8()),reinterpret_cast<BYTE*>(const_cast<char*>(text.toRawUTF8()))};
        DATA_BLOB additional{DWORD(ent.getSize()),const_cast<BYTE*>(static_cast<const BYTE*>(ent.getData()))},sealed{};
        using ProtectFn=BOOL(WINAPI*)(DATA_BLOB*,LPCWSTR,DATA_BLOB*,PVOID,CRYPTPROTECT_PROMPTSTRUCT*,DWORD,DATA_BLOB*);
        const auto protect=(ProtectFn)prot::resolve(EGO_OBF("crypt32.dll"),EGO_OBF("CryptProtectData"));
        if(!protect||!protect(&input,L"EgoNerve clock checkpoint",&additional,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&sealed))return Result::ioFailure;
        const bool saved=file.getParentDirectory().createDirectory()&&file.replaceWithData(sealed.pbData,sealed.cbData);
        LocalFree(sealed.pbData);return saved?Result::ok:Result::ioFailure;
    }
   #endif
};
}
