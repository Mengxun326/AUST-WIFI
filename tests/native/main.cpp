#include "../../windows-native/core.h"
#include "../../windows-native/engine.h"
#include "../../windows-native/presentation.h"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace aust;
namespace {
unsigned count=0;
void test(bool result,const char* name) { if(!result) throw std::runtime_error(name); std::cout << "PASS " << name << '\n'; ++count; }
struct MockHttp : Http {
    std::vector<std::wstring> requests;
    Json config=Json::object();
    std::string page="<!--Dr.COM--><script src='a41.js'></script>var v46ip='10.1.2.3';var vlanid='1';";
    std::string script="var epHTTPPort='801';", result="dr1003({\"result\":1})";
    Response get(const std::wstring& url,size_t=0) override {
        requests.push_back(url);
        if(url.ends_with(L"a79.htm")) return {200,page};
        if(url.ends_with(L"a41.js")) return {200,script};
        if(url.ends_with(L"a40.js")) return {200,"var jsVersion='4.9';"};
        if(url.find(L"page/loadConfig?")!=std::wstring::npos) {
            Json object=Json::object(); object["data"]=config;
            if(portalObject("dr1003("+object.dump()+")").value("data",Json::object())!=config) throw std::runtime_error("Mock JSONP integrity");
            return {200,"dr1003("+object.dump()+")"};
        }
        return {200,result};
    }
};
struct TestRegistry {
    std::wstring path=L"Software\\AUST_WIFI\\NativeTests-"+std::to_wstring(GetCurrentProcessId());
    ~TestRegistry(){RegDeleteTreeW(HKEY_CURRENT_USER,path.c_str());}
};
struct BlockingHttp : MockHttp {
    Response get(const std::wstring& url,size_t max=0) override {
        if(url.find(L"msftconnecttest")!=std::wstring::npos) return {200,"offline"};
        if(url.find(L"/login?")!=std::wstring::npos) {
            while(!cancelled()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            throw std::runtime_error("Synthetic cancellation");
        }
        return MockHttp::get(url,max);
    }
};
}
int main(int argc,char** argv) {
    try {
        if(argc==3 && std::string(argv[1])=="--remote-check") {
            auto directory=std::filesystem::absolute(std::filesystem::path(argv[2]));
            std::filesystem::create_directories(directory);
            Http http;
            auto info=checkUpdate(http);
            auto path=directory/"verified-stable-installer.exe";
            http.download(wide(info.url),path,info.size,[](uint64_t,uint64_t){});
            test(std::filesystem::file_size(path)==info.size,"Native HTTPS download size");
            test(hashFile(path)==info.sha256,"Native HTTPS download SHA256");
            std::cout << "Verified signed online version: " << info.version << '\n';
            std::cout << "No installation performed.\n";
            return 0;
        }
        test(utf8(wide("campus \xe6\xa0\xa1\xe5\x9b\xad"))=="campus \xe6\xa0\xa1\xe5\x9b\xad","Unicode round trip");
        test(unbase64(base64("a+b&=secret"))=="a+b&=secret","Base64 round trip");
        test(base64("").empty() && base64("a")=="YQ==","Base64 empty IPv6 and no trailing NUL");
        test(hash("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA256");
        test(hash("abc",true)=="900150983cd24fb0d6963f7d28e17f72","MD5 portal compatibility");
        test(portalSuccess("dr1003({\"result\":1})"),"JSONP success");
        test(portalSuccess("{\"result\":\"ok\"}"),"String result");
        test(!portalSuccess("<html>HTTP 200</html>"),"HTTP 200 is not login success");
        test(!portalSuccess("{\"result\":0,\"msg\":\"denied\"}"),"Rejected authentication");
        test(portalVariable("var v46ip='10.0.0.1';","v46ip")=="10.0.0.1","Portal variable");
        test(portalQuery({{"user_password","a+b&="},{"callback","dr1003"}})==L"callback=dr1003&user_password=a%2Bb%26%3D","Callback order and escaping");
        test(compareVersions("5.0.0","5.0.0-preview.1")>0 && compareVersions("5.0.0-preview.1","4.2.2")>0,"Preview version ordering");
        test(compareVersions("5.0.0-preview.10","5.0.0-preview.2")>0,"Numeric prerelease ordering");
        test(compareVersions("5.0.0-rc.2","5.0.0-rc.1")>0,"Release candidate ordering");
        Settings settings; settings.student={L"example",L"sample",L"aust"}; settings.teacher={L"staff",L"sample",L"jzg"};
        test(settings.effective().server==L"jzg","Teacher priority independent of SSID");
        settings.teacher.password.clear(); test(settings.effective().server==L"aust","Incomplete teacher falls back");
        Snapshot status; status.state=State::NetworkAvailable;
        auto available=statusText(status,settings);
        test(available.title==L"网络可用" && available.detail.find(available.title)==std::wstring::npos && available.detail.find(L"无需重复登录")!=std::wstring::npos,"Available-network message is concise and non-redundant");
        test(statusText(status,Settings{}).title==L"尚未配置账号","Empty-account guidance overrides network state");
        status.state=State::Authenticated;
        test(statusText(status,settings).detail.find(L"学生账号")!=std::wstring::npos,"Authentication status names the student account type");
        settings.teacher.password=L"sample";
        test(statusText(status,settings).detail.find(L"教师账号")!=std::wstring::npos,"Authentication status respects teacher priority");
        settings.teacher.password.clear(); settings.credentialError=true;
        test(statusText(status,settings).title==L"需要更新账号信息","Credential recovery takes precedence over success status");
        settings.credentialError=false;
        auto protectedValue=ConfigStore::protect(L"synthetic-test-only",L"student");
        test(ConfigStore::unprotect(protectedValue,L"student")==L"synthetic-test-only","DPAPI legacy-compatible round trip");
        bool failed=false; try {ConfigStore::unprotect(protectedValue,L"teacher");}catch(...){failed=true;} test(failed,"DPAPI scope isolation");
        TestRegistry registry; ConfigStore store(registry.path);
        store.write(L"user",L"synthetic"); store.write(L"password",L"test-only"); store.write(L"server",L"aust");
        auto migrated=store.load(); test(migrated.student.valid(),"Legacy single-account import");
        store.save(migrated); test(store.read(L"password").empty() && store.read(L"student\\password").empty(),"Legacy plaintext removed after migration");
        test(store.load().student.password==L"test-only","Registry encrypted round trip");
        store.save(Settings{}); test(!store.load().configured(),"Cleared accounts never resurrect legacy account");
        store.write(L"teacher\\user",L"synthetic"); store.write(L"teacher\\password_dpapi",protectedValue);
        test(store.load().credentialError && store.read(L"teacher\\password_dpapi")==protectedValue,"Decryption failure preserves ciphertext");
        MockHttp zero;
        test(login(zero,settings.student).success,"Empty configuration legacy login");
        // Empty configuration keeps the ordinary callback unchanged unless page encryption is enabled.
        test(zero.requests.back().find(L"/drcom/login?callback=dr1003&")!=std::wstring::npos,"Legacy endpoint and callback first");
        MockHttp portal; portal.config={{"login_method",1},{"account_prefix",1}};
        auto portalResult=login(portal,settings.student);
        if(!portalResult.success || portal.requests.back().find(L":801/eportal/portal/login?callback=dr1003&")==std::wstring::npos) {
            for(auto& url:portal.requests) std::cerr << "Portal method diagnostic: " << utf8(url.substr(0,url.find('?'))) << '\n';
        }
        test(portalResult.success && portal.requests.back().find(L":801/eportal/portal/login?callback=dr1003&")!=std::wstring::npos,"New portal method 1");
        test(portal.requests.back().find(L"user_account=%2C0%2Cexample%40aust")!=std::wstring::npos,"Desktop terminal and carrier suffix");
        MockHttp b64; b64.config={{"login_method",9},{"no_filter_accandpwd",1}};
        test(login(b64,settings.student).success && b64.requests.back().find(L"is_base64encode=1")!=std::wstring::npos,"Method 9 base64 fields");
        MockHttp captcha; captcha.config={{"captcha_enable",1}};
        test(!login(captcha,settings.student).success && captcha.requests.size()==4,"Captcha stops credential submission");
        MockHttp unsupported; unsupported.config={{"login_method",7}};
        test(!login(unsupported,settings.student).retryable && unsupported.requests.size()==4,"Unsupported method stops submission");
        MockHttp html; html.result="<html>Login</html>";
        test(!login(html,settings.student).success && login(html,settings.student).retryable,"HTTP 200 HTML requires retry, not false success");
        MockHttp denial; denial.result="{\"result\":0,\"msg\":\"secret-test-value\"}";
        auto rejected=login(denial,settings.student);
        test(!rejected.success && !rejected.retryable && rejected.message.find(L"secret-test-value")==std::wstring::npos,"Credential rejection stays private and non-retryable");
        MockHttp invalid; test(!login(invalid,Account{}).success && invalid.requests.empty(),"Incomplete account never submitted");
        MockHttp campus; test(detectCampus(campus),"Campus detection independent of SSID");
        MockHttp staff; test(login(staff,Account{L"synthetic",L"sample",L"jzg"}).success && staff.requests.back().find(L"DDDDD=synthetic%40jzg")!=std::wstring::npos,"Teacher endpoint suffix");
        MockHttp md5missing; md5missing.config={{"en_md5",1}};
        test(!login(md5missing,settings.student).success && md5missing.requests.size()==4,"Missing MD5 parameters block credentials");
        MockHttp md5; md5.config={{"en_md5",1}}; md5.page+="var PID='pid';var CALG='calg';";
        test(login(md5,settings.student).success && md5.requests.back().find(L"upass="+wide(hash("pid"+utf8(settings.student.password)+"calg",true))+L"calgpid")!=std::wstring::npos,"Portal MD5 transformation");
        MockHttp cut; cut.config={{"password_cut",1}};
        test(login(cut,Account{L"synthetic",L"abcdefghijklmnopq",L"aust"}).success && cut.requests.back().find(L"upass=abcdefgh&")!=std::wstring::npos,"Legacy password cut compatibility");
        MockHttp missingKey; missingKey.config={{"login_method",1}}; missingKey.script+="var page_data_encrypt='1';var encryption_type='1';";
        test(!login(missingKey,settings.student).success && missingKey.requests.size()==4,"Missing page encryption key blocks submission");
        MockHttp encrypted; encrypted.config={{"login_method",1}}; encrypted.script+="var page_data_encrypt='1';var encryption_type='0';";
        test(login(encrypted,settings.student).success && encrypted.requests.back().find(L"encrypt=1&")!=std::wstring::npos && encrypted.requests.back().find(L"user_password=sample")==std::wstring::npos,"Page XOR encryption");
        MockHttp badPort; badPort.script="var epHTTPPort='65536';";
        failed=false; try{login(badPort,settings.student);}catch(...){failed=true;} test(failed && badPort.requests.size()==2,"Untrusted portal port rejected");
        failed=false; try {parseManifest("{\"payload\":\"e30=\",\"signature\":\"AA==\"}");}catch(const UpdateError& error){failed=error.kind==UpdateFailure::Manifest;} test(failed,"Invalid update signature has a distinct error category");
        MockHttp unavailable; unavailable.result="invalid";
        failed=false; try {checkUpdate(unavailable);}catch(const UpdateError& error){failed=error.kind==UpdateFailure::Manifest;} test(failed,"Invalid manifest is not reported as a network failure");
        {
            std::mutex mutex; std::condition_variable changed; Snapshot latest;
            Engine engine([&](Snapshot value) {std::lock_guard lock(mutex); latest=std::move(value); changed.notify_all();},[] {return std::make_shared<BlockingHttp>();},[] {return NetworkInfo{};});
            auto wait=[&](State state) {std::unique_lock lock(mutex); return changed.wait_for(lock,std::chrono::seconds(5),[&]{return latest.state==state;});};
            engine.configure(settings);
            test(wait(State::LoggingIn),"Engine starts synthetic automatic authentication");
            engine.cancelLogin(); test(wait(State::Paused),"Cancel finishes only the current authentication");
            engine.refresh(); test(wait(State::LoggingIn),"Cancel preserves automatic login preference");
            engine.pause(true); test(wait(State::Configuring),"Editing pauses active authentication");
            engine.pause(false); test(wait(State::LoggingIn),"Discard or save resumes background authentication");
            engine.stop();
        }
        if(argc>1) {
            std::ifstream input(argv[1]); if(!input) throw std::runtime_error("Cannot open signed manifest fixture");
            std::string bytes((std::istreambuf_iterator<char>(input)),{});
            test(!parseManifest(bytes).version.empty(),"Existing release signature compatibility");
            auto envelope=Json::parse(bytes); auto payload=unbase64(envelope["payload"].get<std::string>()); payload.push_back(' '); envelope["payload"]=base64(payload);
            failed=false; try {parseManifest(envelope.dump());}catch(...){failed=true;} test(failed,"Tampered signed payload rejected");
        }
        std::cout << count << " tests passed\n"; return 0;
    } catch(const std::exception& error) {std::cerr << "FAIL " << error.what() << '\n'; return 1;}
}
