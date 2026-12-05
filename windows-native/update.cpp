#include "core.h"
#include "../app_config.h"
#include <bcrypt.h>
#include <shlobj.h>
#include <regex>

namespace aust {
namespace {
bool verify(const std::string& payload, const std::string& signature) {
    auto modulus = unbase64(APP_UPDATE_SIGNATURE_MODULUS), exponent = unbase64(APP_UPDATE_SIGNATURE_EXPONENT);
    BCRYPT_RSAKEY_BLOB header{BCRYPT_RSAPUBLIC_MAGIC, static_cast<ULONG>(modulus.size()*8), static_cast<ULONG>(exponent.size()), static_cast<ULONG>(modulus.size()), 0, 0};
    std::string blob(reinterpret_cast<char*>(&header),sizeof(header)); blob += exponent + modulus;
    BCRYPT_ALG_HANDLE algorithm = nullptr; BCRYPT_KEY_HANDLE key = nullptr;
    auto status = BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_RSA_ALGORITHM,nullptr,0);
    if (status >= 0) status = BCryptImportKeyPair(algorithm,nullptr,BCRYPT_RSAPUBLIC_BLOB,&key,reinterpret_cast<PUCHAR>(blob.data()),static_cast<ULONG>(blob.size()),0);
    auto digestHex = hash(payload); std::string digest;
    for (size_t i=0;i<digestHex.size();i+=2) digest.push_back(static_cast<char>(std::stoi(digestHex.substr(i,2),nullptr,16)));
    BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
    if (status >= 0) status = BCryptVerifySignature(key,&padding,reinterpret_cast<PUCHAR>(digest.data()),static_cast<ULONG>(digest.size()),reinterpret_cast<PUCHAR>(const_cast<char*>(signature.data())),static_cast<ULONG>(signature.size()),BCRYPT_PAD_PKCS1);
    if (key) BCryptDestroyKey(key); if (algorithm) BCryptCloseAlgorithmProvider(algorithm,0);
    return status >= 0;
}
}
int compareVersions(const std::string& left, const std::string& right) {
    std::regex pattern(R"(^v?(\d+)\.(\d+)\.(\d+)(?:-([A-Za-z0-9.-]+))?$)");
    std::smatch a,b;
    if (!std::regex_match(left,a,pattern) || !std::regex_match(right,b,pattern)) throw std::runtime_error("Invalid version");
    for (int i=1;i<=3;++i) { auto x=std::stoul(a[i]), y=std::stoul(b[i]); if(x!=y) return x>y ? 1:-1; }
    if (a[4].matched != b[4].matched) return a[4].matched ? -1:1;
    std::string x=a[4],y=b[4];
    while(!x.empty() || !y.empty()) {
        auto px=x.find('.'),py=y.find('.');
        auto ix=x.substr(0,px),iy=y.substr(0,py);
        if(ix!=iy) {
            bool nx=!ix.empty() && ix.find_first_not_of("0123456789")==std::string::npos;
            bool ny=!iy.empty() && iy.find_first_not_of("0123456789")==std::string::npos;
            if(nx && ny) { if(ix.size()!=iy.size()) return ix.size()>iy.size() ? 1:-1; return ix>iy ? 1:-1; }
            if(nx!=ny) return nx ? -1:1;
            return ix>iy ? 1:-1;
        }
        if(px==std::string::npos || py==std::string::npos) return px==py ? 0 : px==std::string::npos ? -1:1;
        x=x.substr(px+1);y=y.substr(py+1);
    }
    return 0;
}
UpdateInfo parseManifest(const std::string& body) {
    try {
    auto envelope=Json::parse(body);
    auto payload=unbase64(envelope.at("payload").get<std::string>()), signature=unbase64(envelope.at("signature").get<std::string>());
    if (!verify(payload,signature)) throw std::runtime_error("Update manifest signature rejected");
    auto object=Json::parse(payload);
    UpdateInfo out{object.value("latest",object.value("version",std::string())),object.at("url"),object.at("sha256"),object.value("notes",std::string()),object.at("size"),object.value("force",false)};
    compareVersions(out.version,out.version);
    if (!std::regex_match(out.url,std::regex(R"(https://(?:www\.)?meng-xun\.top/aust-wifi/releases/[A-Za-z0-9._-]+\.exe)")) || !std::regex_match(out.sha256,std::regex("[a-f0-9]{64}")) || out.size==0 || out.size>256*1024*1024)
        throw std::runtime_error("Invalid signed installer metadata");
    return out;
    } catch(...) {throw UpdateError(UpdateFailure::Manifest);}
}
UpdateInfo checkUpdate(Http& http) {
    Response response;
    try {response=http.get(ManifestUrl);}
    catch(...) {throw UpdateError(UpdateFailure::Network);}
    if(response.status!=200) throw UpdateError(UpdateFailure::Network);
    return parseManifest(response.body);
}
std::filesystem::path downloadUpdate(Http& http,const UpdateInfo& info,const std::function<void(uint64_t,uint64_t)>& progress) {
    PWSTR local=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_CREATE,nullptr,&local))) throw UpdateError(UpdateFailure::Storage);
    auto dir=std::filesystem::path(local)/L"AUST_WIFI"/L"Updates"; CoTaskMemFree(local);
    std::error_code error;
    std::filesystem::create_directories(dir,error); if(error) throw UpdateError(UpdateFailure::Storage);
    // Include the signed hash, not an untrusted URL filename.
    auto path=dir/(L"AUST-WIFI-"+wide(info.sha256)+L".exe"), partial=path; partial += L".part";
    try {
        http.download(wide(info.url),partial,info.size,progress);
        if(hashFile(partial)!=info.sha256) throw UpdateError(UpdateFailure::Integrity);
        std::filesystem::remove(path); std::filesystem::rename(partial,path); return path;
    } catch(const UpdateError&) { std::filesystem::remove(partial,error); throw; }
    catch(...) {std::filesystem::remove(partial,error); throw UpdateError(UpdateFailure::Storage);}
}
}
