#pragma once
#if defined(_WIN32) && !defined(ST_PRIVATE_WEATHER_TESTING)
#include <wincred.h>
#include <sodium.h>
#include <ctime>

namespace stDiscordSession {
// A short-lived Discord grant for this Windows user and this game sign-in.
// Credential Manager encrypts the value. No token goes into the game profile.
static constexpr wchar_t key[]=L"SaberTrials/DiscordGameSession";
static std::string accountKey(const std::string &session) {
    unsigned char sum[crypto_hash_sha256_BYTES];
    char hex[crypto_hash_sha256_BYTES*2+1];
    crypto_hash_sha256(sum,reinterpret_cast<const unsigned char *>(session.data()),session.size());
    sodium_bin2hex(hex,sizeof(hex),sum,sizeof(sum));
    return hex;
}
static std::string read(const std::string &session,bool remove=false) {
    PCREDENTIALW credential=nullptr;
    if (session.empty() || !CredReadW(key,CRED_TYPE_GENERIC,0,&credential)) return {};
    std::string token;
    bool erase=false;
    if (credential->CredentialBlobSize>0 && credential->CredentialBlobSize<=CRED_MAX_CREDENTIAL_BLOB_SIZE) {
        auto data=nlohmann::json::parse(credential->CredentialBlob,credential->CredentialBlob+credential->CredentialBlobSize,nullptr,false);
        if (data.is_array() && data.size()==3 && data[0]==accountKey(session) && data[1].is_number_integer() && data[2].is_string()) {
            erase=remove || data[1].get<long long>()<=std::time(nullptr);
            if (!erase) token=data[2].get<std::string>();
        }
        SecureZeroMemory(credential->CredentialBlob,credential->CredentialBlobSize);
    }
    CredFree(credential);
    if (erase) CredDeleteW(key,CRED_TYPE_GENERIC,0);
    return token;
}
static void save(const std::string &session,const std::string &token) {
    if (session.empty() || token.empty() || token.size()>2048) return;
    auto data=nlohmann::json::array({accountKey(session),std::time(nullptr)+6*60*60,token}).dump();
    if (data.size()>CRED_MAX_CREDENTIAL_BLOB_SIZE) return;
    CREDENTIALW c{}; c.Type=CRED_TYPE_GENERIC; c.Persist=CRED_PERSIST_LOCAL_MACHINE;
    c.TargetName=const_cast<wchar_t *>(key); c.CredentialBlob=reinterpret_cast<BYTE *>(&data[0]);
    c.CredentialBlobSize=static_cast<DWORD>(data.size()); CredWriteW(&c,0); SecureZeroMemory(&data[0],data.size());
}
}
#endif
