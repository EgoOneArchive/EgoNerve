#pragma once
// EGO-ONE protection layer (AGENT.md):
// 1) skCrypter compile-time string encryption (EGO_OBF) - sensitive strings are
//    never stored as readable ASCII/UTF-16 in the binary;
// 2) dynamic loading of every sensitive API through LoadLibrary/GetProcAddress
//    with obfuscated DLL and function names, so the import table does not
//    reveal wininet/crypt32 usage;
// 3) HTTPS-only transport (WinINet, system TLS = encrypted sockets), response
//    signature is verified in License (RSA PKCS#1 v1.5 / SHA-256).
#include <juce_core/juce_core.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wininet.h>
#include <atomic>
#include <array>
#include <map>
#include <mutex>
#include <string>

#include "skCrypter.h"
#ifdef EGO_VMP_MARKERS
#include "VMProtectSDK.h"
#endif

// Genuine skCrypter: compile-time encrypted storage with per-build keys.
// Convert only for the duration of the full expression; do not cache plaintext.
#ifndef EGO_OBF
#define EGO_OBF(lit) (juce::String::fromUTF8(skCrypt(lit).decrypt()))
#endif
#ifndef EGO_ID
#define EGO_ID(lit) (juce::Identifier(EGO_OBF(lit)))
#endif

namespace egonerve { namespace prot {

// Dynamic resolution through LoadLibraryA/GetProcAddress (kernel32, safe to
// import statically) - keeps wininet and other sensitive DLLs out of the
// import table. DLL and function names arrive obfuscated.
inline FARPROC resolve(const juce::String& dll, const juce::String& fn) {
    static std::map<std::string, HMODULE> mods;
    static std::mutex mu;
    std::lock_guard<std::mutex> g(mu);
    const auto dkey = dll.toStdString();
    HMODULE h = mods[dkey];
    if (h == nullptr) {
        h = LoadLibraryA(dkey.c_str());
        if (h == nullptr) return nullptr;
        mods[dkey] = h;
    }
    const auto fkey = fn.toStdString();
    return GetProcAddress(h, fkey.c_str());
}

struct HttpResult {
    int status = 0;
    juce::MemoryBlock body;
    bool connected = false;
};

// HTTPS POST via dynamically loaded WinINet (TLS handled by the OS = the
// encrypted-socket channel). cancel is polled between reads so the licence
// thread can be torn down exactly like the old WebInputStream flow.
inline HttpResult httpsPostJson(const juce::String& host, const juce::String& path,
                                const juce::String& jsonBody, int timeoutMs,
                                const std::atomic<bool>* cancel) {
#ifdef EGO_VMP_MARKERS
    VMProtectBeginVirtualization("EGO HTTPS licence transport");
#endif
    HttpResult result;
    using OpenW   = HINTERNET (WINAPI*)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
    using ConnW   = HINTERNET (WINAPI*)(HINTERNET, LPCWSTR, INTERNET_PORT, LPCWSTR, LPCWSTR, DWORD, DWORD, DWORD_PTR);
    using ReqW    = HINTERNET (WINAPI*)(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD, DWORD_PTR);
    using SendW   = BOOL      (WINAPI*)(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD);
    using QueryW  = BOOL      (WINAPI*)(HINTERNET, DWORD, LPVOID, LPDWORD, LPDWORD);
    using ReadF   = BOOL      (WINAPI*)(HINTERNET, LPVOID, DWORD, LPDWORD);
    using CloseH  = BOOL      (WINAPI*)(HINTERNET);
    using SetOptW = BOOL      (WINAPI*)(HINTERNET, DWORD, LPVOID, DWORD);

    const auto dll = EGO_OBF("wininet.dll");
    auto pOpen   = (OpenW)   resolve(dll, EGO_OBF("InternetOpenW"));
    auto pConn   = (ConnW)   resolve(dll, EGO_OBF("InternetConnectW"));
    auto pReq    = (ReqW)    resolve(dll, EGO_OBF("HttpOpenRequestW"));
    auto pSend   = (SendW)   resolve(dll, EGO_OBF("HttpSendRequestW"));
    auto pQuery  = (QueryW)  resolve(dll, EGO_OBF("HttpQueryInfoW"));
    auto pRead   = (ReadF)   resolve(dll, EGO_OBF("InternetReadFile"));
    auto pClose  = (CloseH)  resolve(dll, EGO_OBF("InternetCloseHandle"));
    auto pSetOpt = (SetOptW) resolve(dll, EGO_OBF("InternetSetOptionW"));
    if (!pOpen || !pConn || !pReq || !pSend || !pQuery || !pRead || !pClose)
        return result;

    const auto agent = EGO_OBF("EgoNerve/0.7");
    HINTERNET hOpen = pOpen(agent.toWideCharPointer(), 0 /*INTERNET_OPEN_TYPE_PRECONFIG*/,
                            nullptr, nullptr, 0);
    if (hOpen == nullptr) return result;
    if (pSetOpt) {
        DWORD t = (DWORD) timeoutMs;
        pSetOpt(hOpen, 2 /*INTERNET_OPTION_CONNECT_TIMEOUT*/, &t, sizeof(t));
        pSetOpt(hOpen, 5 /*INTERNET_OPTION_SEND_TIMEOUT*/, &t, sizeof(t));
        pSetOpt(hOpen, 6 /*INTERNET_OPTION_RECEIVE_TIMEOUT*/, &t, sizeof(t));
    }
    HINTERNET hConn = pConn(hOpen, host.toWideCharPointer(), 443 /*INTERNET_DEFAULT_HTTPS_PORT*/,
                            L"", L"", 1 /*INTERNET_SERVICE_HTTP*/, 0, 0);
    if (hConn == nullptr) { pClose(hOpen); return result; }

    static const wchar_t* acceptTypes[] = { L"*/*", nullptr };
    const auto verb = EGO_OBF("POST");
    HINTERNET hReq = pReq(hConn, verb.toWideCharPointer(), path.toWideCharPointer(), nullptr,
                          nullptr, acceptTypes,
                          0x00800000 /*INTERNET_FLAG_SECURE*/ | 0x00000800 /*INTERNET_FLAG_RELOAD*/
                          | 0x04000000 /*INTERNET_FLAG_NO_CACHE_WRITE*/ | 0x00020000 /*INTERNET_FLAG_NO_AUTH*/,
                          0);
    if (hReq == nullptr) { pClose(hConn); pClose(hOpen); return result; }

    const auto headers = EGO_OBF("Content-Type: application/json\r\n");
    const auto utf8 = jsonBody.toUTF8();
    if (pSend(hReq, headers.toWideCharPointer(), (DWORD)-1,
              (LPVOID) utf8.getAddress(), (DWORD) utf8.length())) {
        DWORD status = 0, len = sizeof(status), idx = 0;
        if (pQuery(hReq, 19 /*HTTP_QUERY_STATUS_CODE*/ | 0x20000000 /*HTTP_QUERY_FLAG_NUMBER*/,
                   &status, &len, &idx))
            result.status = (int) status;
        result.connected = true;
        char buffer[1024];
        while (!cancel || !cancel->load()) {
            if (result.body.getSize() >= 8192) break;
            DWORD read = 0;
            if (!pRead(hReq, buffer, (DWORD) std::min<size_t>(1024, 8192 - result.body.getSize()), &read))
                break;
            if (read == 0) break;
            result.body.append(buffer, read);
        }
    }
    pClose(hReq); pClose(hConn); pClose(hOpen);
#ifdef EGO_VMP_MARKERS
    VMProtectEnd();
#endif
    return result;
}

} } // namespace egonerve::prot
