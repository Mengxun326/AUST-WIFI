#include "engine.h"
#include "presentation.h"
#include <shellapi.h>
#include <tlhelp32.h>
#include <commctrl.h>
#include <dwmapi.h>
#undef GetCurrentTime
#include <microsoft.ui.xaml.window.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Automation.Peers.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.h>
#include <winrt/Microsoft.UI.Composition.SystemBackdrops.h>
#include <fstream>
#include <sstream>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace aust;
namespace {
constexpr UINT TrayMessage=WM_APP+1, ShowMessage=WM_APP+2;
constexpr wchar_t ControllerClass[]=L"AustWiFi.Native.Controller";
bool smokeTest() {
#ifdef AUST_ENABLE_SMOKE_TESTS
    return std::wstring(GetCommandLineW()).find(L"--smoke-test")!=std::wstring::npos;
#else
    return false;
#endif
}
const wchar_t* profileKey() {
#ifdef AUST_ENABLE_SMOKE_TESTS
    if(smokeTest()) return L"Software\\AUST_WIFI\\NativeSmokeTest";
#endif
    return L"Software\\AUST_WIFI\\Config";
}
const wchar_t* controllerTitle() {
#ifdef AUST_ENABLE_SMOKE_TESTS
    if(smokeTest()) return L"smoke-test";
#endif
    return L"";
}
const wchar_t* mutexName() {
#ifdef AUST_ENABLE_SMOKE_TESTS
    if(smokeTest()) return L"Local\\AUST_WIFI.Native.v5.SmokeTest";
#endif
    return L"Local\\AUST_WIFI.Native.v5";
}
#ifdef AUST_ENABLE_SMOKE_TESTS
class SmokeHttp final : public Http {
public:
    Response get(const std::wstring&,size_t=0) override {return {404,{}};}
};
class SmokeUpdateHttp final : public Http {
public:
    Response get(const std::wstring&,size_t=0) override {
        for(int i=0;i<100 && !cancelled();++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if(cancelled()) throw UpdateError(UpdateFailure::Network);
        return {503,{}};
    }
};
#endif

class Shell {
public:
    Shell() : store_(profileKey()) {
        settings_=store_.load();
        if(smokeTest()) settings_.minimizeToTray=false;
        if(settings_.configured() && !settings_.credentialError) store_.save(settings_);
        window_=Window(); window_.Title(L"AUST WiFi");
        auto native=window_.as<IWindowNative>(); check_hresult(native->get_WindowHandle(&hwnd_));
        std::ifstream source(std::filesystem::path(executable()).parent_path()/L"MainWindow.xaml",std::ios::binary);
        std::string markup((std::istreambuf_iterator<char>(source)),{});
        if(markup.empty()) throw std::runtime_error("MainWindow.xaml is missing");
        root_=Markup::XamlReader::Load(to_hstring(markup)).as<NavigationView>();
        window_.Content(root_);
        root_.ActualThemeChanged([this](auto&&,auto&&){titleTheme(); auto life=alive_; if(queue_) queue_.TryEnqueue([this,life]{if(*life) refreshMaterials();});});
        queue_=window_.DispatcherQueue();
        auto appWindow=window_.AppWindow();
        appWindow.SetIcon((std::filesystem::path(executable()).parent_path()/L"app.ico").wstring());
        auto dpi=GetDpiForWindow(hwnd_);
        appWindow.Resize({MulDiv(960,dpi,96),MulDiv(680,dpi,96)});
        if(Microsoft::UI::Composition::SystemBackdrops::MicaController::IsSupported()) window_.SystemBackdrop(Media::MicaBackdrop());
        applyTheme();
        SetWindowSubclass(hwnd_,subclass,1,reinterpret_cast<DWORD_PTR>(this));
        WNDCLASSW cls{}; cls.lpfnWndProc=controllerProc; cls.hInstance=GetModuleHandleW(nullptr); cls.lpszClassName=ControllerClass;
        RegisterClassW(&cls);
        controller_=CreateWindowExW(0,ControllerClass,controllerTitle(),0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,this);
        if(!controller_) throw std::runtime_error("Unable to initialize tray controller");
        taskbarCreated_=RegisterWindowMessageW(L"TaskbarCreated");
        trayAvailable_=addTray();
        loadControls();
        if(settings_.autoStart && !smokeTest()) {
            try {ConfigStore::autoStart(true);} catch(...) {notice(L"开机启动路径未能更新，请在设置中重新开启。",InfoBarSeverity::Warning);}
        }
        wire();
        auto life=alive_;
        auto publish=[this,life](Snapshot snapshot) {
            if(*life) queue_.TryEnqueue([this,life,snapshot] { if(*life) render(snapshot); });
        };
#ifdef AUST_ENABLE_SMOKE_TESTS
        if(smokeTest())
            engine_=std::make_unique<Engine>(publish,[] {return std::make_shared<SmokeHttp>();},[] {return NetworkInfo{};});
        else
#endif
            engine_=std::make_unique<Engine>(publish);
        engine_->configure(settings_);
        if(settings_.credentialError) notice(L"旧密码无法解密，请在账号页重新填写。原有密文未被修改。",InfoBarSeverity::Warning);
        bool show=!settings_.configured() || settings_.credentialError || !trayAvailable_ || std::wstring(GetCommandLineW()).find(L"--show")!=std::wstring::npos;
        if(!settings_.configured() || settings_.credentialError) selectPage(L"accounts");
        if(show) window_.Activate();
        else { window_.Activate(); ShowWindow(hwnd_,SW_HIDE); }
        timer_=DispatcherTimer(); timer_.Interval(std::chrono::seconds(5));
        timer_.Tick([this](auto&&,auto&&) { timer_.Stop(); startUpdate(false); }); timer_.Start();
    }
    ~Shell() {
        *alive_=false;
        if(engine_) engine_->stop();
        if(updateHttp_) updateHttp_->cancel();
        if(updateThread_.joinable()) updateThread_.join();
        NOTIFYICONDATAW icon{sizeof(icon)}; icon.hWnd=hwnd_; icon.uID=1; Shell_NotifyIconW(NIM_DELETE,&icon);
        if(icon_) DestroyIcon(icon_);
        if(controller_) DestroyWindow(controller_);
        if(hwnd_) RemoveWindowSubclass(hwnd_,subclass,1);
    }
private:
    template<class T> T control(const wchar_t* name) { return root_.FindName(name).as<T>(); }
    template<class F> void button(const wchar_t* name,F handler) { control<Button>(name).Click([handler](auto&&,auto&&){handler();}); }
    void notice(const std::wstring& message,InfoBarSeverity severity=InfoBarSeverity::Informational) {
        auto bar=control<InfoBar>(L"Notice"); bar.Message(message); bar.Severity(severity); bar.IsOpen(true);
        announce(bar);
    }
    void announce(FrameworkElement const& element) {
        auto peer=Automation::Peers::FrameworkElementAutomationPeer::FromElement(element);
        if(!peer) peer=Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(element);
        if(peer) peer.RaiseAutomationEvent(Automation::Peers::AutomationEvents::LiveRegionChanged);
    }
    void show() { window_.Activate(); ShowWindow(hwnd_,SW_RESTORE); SetForegroundWindow(hwnd_); }
    void exitNow() {
        if(exiting_) return; exiting_=true; *alive_=false; timer_.Stop();
        if(engine_) engine_->stop();
        if(updateHttp_) updateHttp_->cancel();
        if(updateThread_.joinable()) updateThread_.join();
        Application::Current().Exit();
    }
    fire_and_forget quit() {
        if(dialogOpen_ || exiting_) co_return;
        if(co_await resolveDraft()) exitNow();
    }
    fire_and_forget closeWindow() {
        if(dialogOpen_ || exiting_) co_return;
        if(!(co_await resolveDraft())) co_return;
        if(settings_.minimizeToTray && trayAvailable_) ShowWindow(hwnd_,SW_HIDE); else exitNow();
    }
    bool addTray() {
        if(!icon_) icon_=static_cast<HICON>(LoadImageW(nullptr,(std::filesystem::path(executable()).parent_path()/L"app.ico").c_str(),IMAGE_ICON,0,0,LR_LOADFROMFILE|LR_DEFAULTSIZE));
        NOTIFYICONDATAW data{sizeof(data)}; data.hWnd=hwnd_; data.uID=1; data.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
        data.uCallbackMessage=TrayMessage; data.hIcon=icon_ ? icon_ : LoadIconW(nullptr,IDI_APPLICATION);
        wcscpy_s(data.szTip,L"AUST WiFi");
        bool success=Shell_NotifyIconW(NIM_ADD,&data)!=FALSE;
        data.uVersion=NOTIFYICON_VERSION_4; Shell_NotifyIconW(NIM_SETVERSION,&data); return success;
    }
    void trayMenu() {
        HMENU menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,1,L"打开 AUST WiFi");
        AppendMenuW(menu,MF_STRING,2,settings_.autoLogin ? L"暂停自动登录" : L"开启自动登录");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr); AppendMenuW(menu,MF_STRING,3,L"退出");
        POINT point; GetCursorPos(&point); SetForegroundWindow(hwnd_);
        UINT command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,hwnd_,nullptr); DestroyMenu(menu);
        if(command==1) show(); else if(command==2) control<ToggleSwitch>(L"AutoLoginToggle").IsOn(!settings_.autoLogin); else if(command==3) quit();
        PostMessageW(hwnd_,WM_NULL,0,0);
    }
    static LRESULT CALLBACK controllerProc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
        auto self=reinterpret_cast<Shell*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(message==WM_NCCREATE) { self=static_cast<Shell*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams); SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self)); }
        if(self && message==ShowMessage) { self->show(); return 0; }
        return DefWindowProcW(hwnd,message,wp,lp);
    }
    static LRESULT CALLBACK subclass(HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR ref) {
        auto self=reinterpret_cast<Shell*>(ref);
        if(message==WM_CLOSE && !self->exiting_) {
            self->closeWindow();
            return 0;
        }
        if(message==WM_GETMINMAXINFO) {
            auto info=reinterpret_cast<MINMAXINFO*>(lp); auto dpi=GetDpiForWindow(hwnd);
            info->ptMinTrackSize={MulDiv(720,dpi,96),MulDiv(520,dpi,96)}; return 0;
        }
        if(message==TrayMessage) {
            auto event=LOWORD(lp);
            if(event==NIN_SELECT || event==NIN_KEYSELECT || event==WM_LBUTTONDBLCLK) self->show();
            else if(event==WM_CONTEXTMENU || event==WM_RBUTTONUP) self->trayMenu();
            return 0;
        }
        if(message==self->taskbarCreated_) self->trayAvailable_=self->addTray();
        if(message==WM_POWERBROADCAST && wp==PBT_APMRESUMEAUTOMATIC && self->engine_) self->engine_->refresh();
        return DefSubclassProc(hwnd,message,wp,lp);
    }
    void applyTheme() {
        root_.RequestedTheme(settings_.theme==L"light" ? ElementTheme::Light : settings_.theme==L"dark" ? ElementTheme::Dark : ElementTheme::Default);
        titleTheme();
        refreshMaterials();
    }
    void refreshMaterials() {
        if(Microsoft::UI::Composition::SystemBackdrops::MicaController::IsSupported()) root_.Background(Media::SolidColorBrush(Windows::UI::Color{0,0,0,0}));
        else root_.Background(control<Grid>(L"ContentSurface").Background());
    }
    void titleTheme() {
        BOOL dark=root_.ActualTheme()==ElementTheme::Dark;
        DwmSetWindowAttribute(hwnd_,20,&dark,sizeof(dark));
    }
    void loadControls() {
        loading_=true;
        control<TextBox>(L"StudentUser").Text(settings_.student.user);
        control<PasswordBox>(L"StudentPassword").Password(settings_.student.password);
        control<TextBox>(L"TeacherUser").Text(settings_.teacher.user);
        control<PasswordBox>(L"TeacherPassword").Password(settings_.teacher.password);
        control<ComboBox>(L"Carrier").SelectedIndex(settings_.student.server==L"unicom" ? 1 : settings_.student.server==L"cmcc" ? 2 : 0);
        control<ToggleSwitch>(L"AutoLoginToggle").IsOn(settings_.autoLogin);
        control<ToggleSwitch>(L"AutoStartToggle").IsOn(settings_.autoStart);
        control<ToggleSwitch>(L"TrayToggle").IsOn(settings_.minimizeToTray);
        control<ComboBox>(L"ThemePicker").SelectedIndex(settings_.theme==L"light" ? 1 : settings_.theme==L"dark" ? 2 : 0);
        control<Expander>(L"TeacherSection").IsExpanded(!settings_.teacher.user.empty());
        control<TextBlock>(L"AccountText").Text(settings_.teacher.valid() ? L"当前使用教师账号" : settings_.student.valid() ? L"当前使用学生账号" : L"未配置完整账号");
        bool ready=settings_.configured() && !settings_.credentialError;
        control<Button>(L"ConfigureButton").Visibility(ready ? Visibility::Collapsed : Visibility::Visible);
        control<Button>(L"LoginButton").Visibility(ready ? Visibility::Visible : Visibility::Collapsed);
        clearErrors();
        loading_=false;
        markDirty();
    }
    void selectPage(const std::wstring& tag) {
        bool changed=currentPage_!=tag;
        static const std::vector<std::pair<std::wstring,std::wstring>> pages{{L"home",L"HomePage"},{L"accounts",L"AccountsPage"},{L"settings",L"SettingsPage"},{L"about",L"AboutPage"}};
        for(auto& [id,name]:pages) control<StackPanel>(name.c_str()).Visibility(tag==id ? Visibility::Visible : Visibility::Collapsed);
        selecting_=true;
        for(auto items:{root_.MenuItems(),root_.FooterMenuItems()}) for(auto item:items) {
            auto nav=item.as<NavigationViewItem>();
            if(unbox_value<hstring>(nav.Tag())==tag) { root_.SelectedItem(nav); control<TextBlock>(L"PageTitle").Text(unbox_value<hstring>(nav.Content())); }
        }
        selecting_=false;
        currentPage_=tag;
        control<Border>(L"AccountSaveBar").Visibility(tag==L"accounts" ? Visibility::Visible : Visibility::Collapsed);
        control<TextBlock>(L"PageDescription").Text(tag==L"accounts" ? L"管理学生和教师登录凭据" : tag==L"settings" ? L"更改后立即生效" : tag==L"about" ? L"版本、更新与隐私" : L"校园网连接与自动登录");
        if(changed) control<ScrollViewer>(L"PageScroll").ChangeView(nullptr,0.0,nullptr,true);
        closeTransientPane();
    }
    void clearErrors() {
        for(auto name:{L"StudentError",L"TeacherError"}) {auto text=control<TextBlock>(name); text.Text(L""); text.Visibility(Visibility::Collapsed);}
        for(auto name:{L"StudentUser",L"StudentPassword",L"TeacherUser",L"TeacherPassword"}) Automation::AutomationProperties::SetHelpText(root_.FindName(name).as<DependencyObject>(),L"");
    }
    Settings draft() {
        auto out=settings_;
        auto trim=[](std::wstring value){auto first=value.find_first_not_of(L" \t\r\n"); if(first==std::wstring::npos) return std::wstring(); return value.substr(first,value.find_last_not_of(L" \t\r\n")-first+1);};
        out.student={trim(std::wstring(control<TextBox>(L"StudentUser").Text())),std::wstring(control<PasswordBox>(L"StudentPassword").Password()),std::wstring(unbox_value<hstring>(control<ComboBox>(L"Carrier").SelectedItem().as<ComboBoxItem>().Tag()))};
        out.teacher={trim(std::wstring(control<TextBox>(L"TeacherUser").Text())),std::wstring(control<PasswordBox>(L"TeacherPassword").Password()),L"jzg"};
        return out;
    }
    void markDirty() {
        if(loading_) return;
        auto value=draft();
        bool dirty=value.student.user!=settings_.student.user || value.student.password!=settings_.student.password || value.student.server!=settings_.student.server || value.teacher.user!=settings_.teacher.user || value.teacher.password!=settings_.teacher.password;
        // Treat whitespace-only edits as an edit too, so the visible draft is never silently discarded.
        dirty=dirty || std::wstring(control<TextBox>(L"StudentUser").Text())!=settings_.student.user || std::wstring(control<TextBox>(L"TeacherUser").Text())!=settings_.teacher.user;
        bool changed=dirty!=dirty_; dirty_=dirty;
        control<Button>(L"SaveAccountsButton").IsEnabled(dirty_);
        control<Button>(L"RevertAccountsButton").IsEnabled(dirty_);
        auto status=control<TextBlock>(L"DraftStatus"); status.Text(dirty_ ? L"修改尚未保存，后台登录已暂停" : L"账号已保存");
        if(changed) {if(engine_) engine_->pause(dirty_); announce(status);}
    }
    Windows::Foundation::IAsyncOperation<bool> resolveDraft() {
        if(!dirty_) co_return true;
        dialogOpen_=true;
        auto dialog=ContentDialog(); dialog.XamlRoot(root_.XamlRoot()); dialog.RequestedTheme(root_.ActualTheme());
        dialog.Background(control<Grid>(L"ContentSurface").Background());
        dialog.Title(box_value(L"保存账号修改？")); dialog.Content(box_value(L"离开前可以保存修改，或放弃本次修改。已保存的账号不会受影响。"));
        dialog.PrimaryButtonText(L"保存"); dialog.SecondaryButtonText(L"放弃修改"); dialog.CloseButtonText(L"继续编辑"); dialog.DefaultButton(ContentDialogButton::Close);
        auto life=alive_;
        ContentDialogResult result;
        try {result=co_await dialog.ShowAsync();}
        catch(...) {if(*life) {dialogOpen_=false; notice(L"无法打开确认窗口，请先保存或撤销账号修改。",InfoBarSeverity::Error);} co_return false;}
        if(!*life) co_return false;
        dialogOpen_=false;
        if(result==ContentDialogResult::Primary) co_return saveAccounts();
        if(result==ContentDialogResult::Secondary) {loadControls(); co_return true;}
        co_return false;
    }
    fire_and_forget requestPage(std::wstring tag) {
        if(dialogOpen_ || currentPage_==tag) co_return;
        auto previous=currentPage_;
        if(dirty_) {
            selectPage(previous);
            if(!(co_await resolveDraft())) {selectPage(previous); co_return;}
        }
        selectPage(tag);
    }
    void closeTransientPane() {
        if(root_.DisplayMode()!=NavigationViewDisplayMode::Expanded) root_.IsPaneOpen(false);
    }
    void wire() {
        root_.SelectionChanged([this](auto&&,NavigationViewSelectionChangedEventArgs const& args) {
            if(!selecting_) if(auto item=args.SelectedItem().try_as<NavigationViewItem>()) requestPage(std::wstring(unbox_value<hstring>(item.Tag())));
        });
        root_.ItemInvoked([this](auto&&,NavigationViewItemInvokedEventArgs const& args) {if(auto item=args.InvokedItemContainer()) requestPage(std::wstring(unbox_value<hstring>(item.Tag()))); closeTransientPane();});
        root_.DisplayModeChanged([this](auto&&,auto&&) {closeTransientPane();});
        button(L"LoginButton",[this]{engine_->connect();});
        button(L"ConfigureButton",[this]{requestPage(L"accounts");});
        button(L"RefreshButton",[this]{engine_->refresh();});
        button(L"CancelLoginButton",[this]{engine_->cancelLogin();});
        button(L"RevertAccountsButton",[this]{loadControls();});
        button(L"SaveAccountsButton",[this]{saveAccounts();});
        auto edited=[this](auto&&,auto&&){if(!loading_) {clearErrors(); markDirty();}};
        control<TextBox>(L"StudentUser").TextChanged(edited); control<TextBox>(L"TeacherUser").TextChanged(edited);
        control<PasswordBox>(L"StudentPassword").PasswordChanged(edited); control<PasswordBox>(L"TeacherPassword").PasswordChanged(edited);
        control<ComboBox>(L"Carrier").SelectionChanged(edited);
        auto preference=[this](auto&&,auto&&){if(!loading_) savePreferences();};
        control<ToggleSwitch>(L"AutoLoginToggle").Toggled(preference);
        control<ToggleSwitch>(L"AutoStartToggle").Toggled(preference);
        control<ToggleSwitch>(L"TrayToggle").Toggled(preference);
        control<ComboBox>(L"ThemePicker").SelectionChanged(preference);
        button(L"CheckUpdateButton",[this]{startUpdate(false);});
        button(L"DownloadButton",[this]{startUpdate(true);});
        button(L"CancelUpdateButton",[this]{if(updateCancel_) *updateCancel_=true; if(updateHttp_) updateHttp_->cancel();});
        button(L"InstallButton",[this]{install();});
        auto shortcut=[this](Windows::System::VirtualKey key,Windows::System::VirtualKeyModifiers modifiers,std::function<bool()> action){
            Input::KeyboardAccelerator accelerator; accelerator.Key(key); accelerator.Modifiers(modifiers);
            accelerator.Invoked([action](auto&&,Input::KeyboardAcceleratorInvokedEventArgs const& args){args.Handled(action());});
            root_.KeyboardAccelerators().Append(accelerator);
        };
        shortcut(Windows::System::VirtualKey::S,Windows::System::VirtualKeyModifiers::Control,[this]{if(currentPage_!=L"accounts" || !dirty_ || dialogOpen_) return false; saveAccounts(); return true;});
        shortcut(Windows::System::VirtualKey::F5,Windows::System::VirtualKeyModifiers::None,[this]{if(currentPage_!=L"home" || dialogOpen_) return false; engine_->refresh(); return true;});
        shortcut(Windows::System::VirtualKey::Escape,Windows::System::VirtualKeyModifiers::None,[this]{if(currentPage_!=L"home" || dialogOpen_ || lastState_!=State::LoggingIn) return false; engine_->cancelLogin(); return true;});
    }
    bool saveAccounts() {
        auto candidate=draft(); clearErrors();
        for(bool teacher:{false,true}) {
            const auto& account=teacher ? candidate.teacher : candidate.student;
            if(account.user.empty()!=account.password.empty()) {
                if(teacher) control<Expander>(L"TeacherSection").IsExpanded(true);
                auto text=control<TextBlock>(teacher ? L"TeacherError" : L"StudentError");
                text.Text(account.user.empty() ? L"请填写账号，或同时清空账号和密码。" : L"请填写密码，或同时清空账号和密码。"); text.Visibility(Visibility::Visible); announce(text);
                auto name=teacher ? (account.user.empty() ? L"TeacherUser" : L"TeacherPassword") : (account.user.empty() ? L"StudentUser" : L"StudentPassword");
                auto field=root_.FindName(name).as<Control>(); Automation::AutomationProperties::SetHelpText(field,text.Text()); field.Focus(FocusState::Programmatic);
                return false;
            }
        }
        try {
            candidate.credentialError=false; store_.save(candidate); settings_=candidate; engine_->configure(settings_);
            loadControls();
            if(std::wstring(control<InfoBar>(L"Notice").Message()).starts_with(L"账号保存失败")) control<InfoBar>(L"Notice").IsOpen(false);
            return true;
        } catch(...) {notice(L"账号保存失败。请重试；重新输入的密码仍保留在表单中。",InfoBarSeverity::Error); return false;}
    }
    void savePreferences() {
        auto previous=settings_;
        try {
            settings_.autoLogin=control<ToggleSwitch>(L"AutoLoginToggle").IsOn();
            settings_.autoStart=control<ToggleSwitch>(L"AutoStartToggle").IsOn();
            settings_.minimizeToTray=control<ToggleSwitch>(L"TrayToggle").IsOn();
            settings_.theme=unbox_value<hstring>(control<ComboBox>(L"ThemePicker").SelectedItem().as<ComboBoxItem>().Tag());
            if(previous.autoStart!=settings_.autoStart && !smokeTest()) ConfigStore::autoStart(settings_.autoStart);
            store_.write(L"autoLogin",settings_.autoLogin ? L"true" : L"false");
            store_.write(L"autoStart",settings_.autoStart ? L"true" : L"false");
            store_.write(L"minimizeToTray",settings_.minimizeToTray ? L"true" : L"false"); store_.write(L"theme",settings_.theme);
            applyTheme(); if(engine_ && previous.autoLogin!=settings_.autoLogin) engine_->configure(settings_);
        } catch(...) {
            settings_=previous; loading_=true;
            control<ToggleSwitch>(L"AutoLoginToggle").IsOn(settings_.autoLogin); control<ToggleSwitch>(L"AutoStartToggle").IsOn(settings_.autoStart); control<ToggleSwitch>(L"TrayToggle").IsOn(settings_.minimizeToTray);
            control<ComboBox>(L"ThemePicker").SelectedIndex(settings_.theme==L"light" ? 1 : settings_.theme==L"dark" ? 2 : 0);
            loading_=false; notice(L"设置保存失败，请重试。账号草稿未受影响。",InfoBarSeverity::Error);
        }
    }
    void render(const Snapshot& snapshot) {
        auto status=control<InfoBar>(L"NetworkStatus");
        auto text=statusText(snapshot,settings_); status.Title(text.title); status.Message(text.detail);
        status.Severity(settings_.credentialError ? InfoBarSeverity::Warning : !settings_.configured() ? InfoBarSeverity::Informational : snapshot.state==State::Authenticated ? InfoBarSeverity::Success : snapshot.state==State::Disconnected || snapshot.state==State::CoolingDown ? InfoBarSeverity::Warning : InfoBarSeverity::Informational);
        if(snapshot.state!=lastState_ && snapshot.state!=State::Checking && currentPage_==L"home") announce(status);
        lastState_=snapshot.state;
        auto network=snapshot.campus ? L"已识别校园网认证环境" : snapshot.wifi ? L"WiFi 已连接" : L"未检测到 WiFi；仍会检查校园网网关";
        control<TextBlock>(L"NetworkText").Text(std::wstring(network)+(snapshot.ssid.empty() ? L"" : L" · "+snapshot.ssid));
        if(!snapshot.lastLogin.empty()) control<TextBlock>(L"LastLoginText").Text(L"最近认证成功："+snapshot.lastLogin);
        bool busy=snapshot.state==State::LoggingIn || snapshot.state==State::Checking;
        control<ProgressBar>(L"Activity").Visibility(busy ? Visibility::Visible : Visibility::Collapsed);
        control<Button>(L"LoginButton").IsEnabled(!busy && settings_.configured());
        control<Button>(L"RefreshButton").IsEnabled(!busy);
        control<Button>(L"CancelLoginButton").Visibility(snapshot.state==State::LoggingIn ? Visibility::Visible : Visibility::Collapsed);
    }
    void updateBusy(bool value,bool download) {
        updateBusy_=value;
        control<Button>(L"CheckUpdateButton").IsEnabled(!value);
        control<Button>(L"DownloadButton").IsEnabled(!value && !update_.version.empty());
        control<Button>(L"DownloadButton").Visibility(!update_.version.empty() && installer_.empty() ? Visibility::Visible : Visibility::Collapsed);
        control<Button>(L"CancelUpdateButton").Visibility(value ? Visibility::Visible : Visibility::Collapsed);
        control<ProgressBar>(L"UpdateProgress").Visibility(value && download ? Visibility::Visible : Visibility::Collapsed);
    }
    void startUpdate(bool download) {
        if(updateBusy_) return;
        if(updateThread_.joinable()) updateThread_.join();
        installer_.clear(); control<Button>(L"InstallButton").Visibility(Visibility::Collapsed);
#ifdef AUST_ENABLE_SMOKE_TESTS
        if(smokeTest()) updateHttp_=std::make_shared<SmokeUpdateHttp>(); else
#endif
            updateHttp_=std::make_shared<Http>();
        auto http=updateHttp_; auto info=update_; auto life=alive_;
        if(!download) update_={};
        updateCancel_=std::make_shared<std::atomic_bool>(false); auto cancelled=updateCancel_;
        updateBusy(true,download);
        control<TextBlock>(L"UpdateText").Text(download ? L"正在下载并校验安装包" : L"正在检查更新");
        updateThread_=std::jthread([this,http,info,download,life,cancelled] {
            auto failure=[this,life,cancelled,download](UpdateFailure kind) {
                if(*life) queue_.TryEnqueue([this,life,cancelled,download,kind] {
                    if(!*life) return; updateBusy(false,false);
                    std::wstring message;
                    if(*cancelled) message=download ? L"已取消下载，可重新下载。" : L"已取消检查更新。";
                    else if(kind==UpdateFailure::Manifest) message=L"更新清单无效或签名校验失败，已阻止更新。请稍后重试或访问官方下载站。";
                    else if(kind==UpdateFailure::Integrity) message=L"安装包校验失败，未安装。请重新下载。";
                    else if(kind==UpdateFailure::Storage) message=L"无法保存安装包。请检查可用磁盘空间和目录权限后重试。";
                    else message=L"无法连接更新服务器，请检查网络后重试。";
                    auto text=control<TextBlock>(L"UpdateText"); text.Text(message); announce(text);
                });
            };
            try {
                if(download) {
                    auto path=downloadUpdate(*http,info,[this,life](uint64_t current,uint64_t total) {
                        if(*life) queue_.TryEnqueue([this,life,current,total] { if(*life) control<ProgressBar>(L"UpdateProgress").Value(100.0*current/total); });
                    });
                    if(*life) queue_.TryEnqueue([this,life,path,cancelled] { if(!*life) return; if(*cancelled) {updateBusy(false,false); control<TextBlock>(L"UpdateText").Text(L"已取消下载，可重新下载。"); return;} installer_=path; updateBusy(false,false); control<TextBlock>(L"UpdateText").Text(L"安装包校验通过，可以安装"); control<Button>(L"InstallButton").Visibility(Visibility::Visible); });
                } else {
                    auto latest=checkUpdate(*http);
                    bool available=compareVersions(latest.version,utf8(Version))>0;
                    if(*life) queue_.TryEnqueue([this,life,latest,available] {
                        if(!*life) return;
                        update_=available ? latest : UpdateInfo{}; updateBusy(false,false);
                        control<TextBlock>(L"UpdateText").Text(available ? L"发现新版本 "+wide(latest.version) : L"当前没有更高版本的正式更新");
                        control<TextBlock>(L"UpdateNotes").Text(available ? wide(latest.notes) : L"");
                        control<TextBlock>(L"UpdateNotes").Visibility(available ? Visibility::Visible : Visibility::Collapsed);
                        if(available) notice(L"发现新版本，可在关于与更新中下载安装。",InfoBarSeverity::Informational);
                    });
                }
            } catch(const UpdateError& error) {failure(error.kind);}
            catch(...) {failure(UpdateFailure::Network);}
        });
    }
    void install() {
        if(installer_.empty() || updateBusy_) return;
        if(updateThread_.joinable()) updateThread_.join();
        auto path=installer_; auto info=update_; auto life=alive_;
        control<Button>(L"InstallButton").IsEnabled(false);
        updateBusy(true,false); control<TextBlock>(L"UpdateText").Text(L"正在复核安装包");
        control<Button>(L"CancelUpdateButton").Visibility(Visibility::Collapsed);
        updateThread_=std::jthread([this,path,info,life] {
            bool valid=false;
            try {valid=std::filesystem::file_size(path)==info.size && hashFile(path)==info.sha256;} catch(...) {}
            if(*life) queue_.TryEnqueue([this,path,valid,life] {
                if(!*life) return;
                updateBusy(false,false); control<Button>(L"InstallButton").IsEnabled(true);
                if(!valid) {installer_.clear(); control<Button>(L"InstallButton").Visibility(Visibility::Collapsed); updateBusy(false,false); notice(L"安装包已变化或无法读取，请重新下载。",InfoBarSeverity::Error); return;}
                launchInstaller(path);
            });
        });
    }
    void launchInstaller(const std::filesystem::path& path) {
        try {
            SHELLEXECUTEINFOW launch{sizeof(launch)}; launch.fMask=SEE_MASK_NOCLOSEPROCESS; launch.hwnd=hwnd_; launch.lpVerb=L"open";
            launch.lpFile=path.c_str(); launch.lpParameters=L"/SILENT"; launch.nShow=SW_SHOWNORMAL;
            if(!ShellExecuteExW(&launch)) throw std::runtime_error("Installer launch failed");
            if(launch.hProcess) CloseHandle(launch.hProcess); exitNow();
        } catch(...) { notice(L"无法启动安装，请重新下载或确认安装权限。",InfoBarSeverity::Error); }
    }
    ConfigStore store_;
    Settings settings_;
    Window window_{nullptr}; NavigationView root_{nullptr};
    Microsoft::UI::Dispatching::DispatcherQueue queue_{nullptr}; DispatcherTimer timer_{nullptr};
    HWND hwnd_=nullptr,controller_=nullptr; HICON icon_=nullptr; UINT taskbarCreated_=0;
    bool loading_=false,exiting_=false,trayAvailable_=false,updateBusy_=false;
    bool dirty_=false,selecting_=false,dialogOpen_=false;
    std::wstring currentPage_=L"home";
    State lastState_=State::Idle;
    std::shared_ptr<std::atomic_bool> alive_=std::make_shared<std::atomic_bool>(true);
    std::unique_ptr<Engine> engine_;
    std::shared_ptr<Http> updateHttp_;
    std::shared_ptr<std::atomic_bool> updateCancel_;
    std::jthread updateThread_;
    UpdateInfo update_;
    std::filesystem::path installer_;
};

struct App : ApplicationT<App, Markup::IXamlMetadataProvider> {
    App() {
        UnhandledException([](auto&&,UnhandledExceptionEventArgs const& args) {
            MessageBoxW(nullptr,L"界面发生异常，请重新启动程序。",L"AUST WiFi",MB_OK|MB_ICONERROR); args.Handled(true);
        });
    }
    void OnLaunched(LaunchActivatedEventArgs const&) {
        try { Resources().MergedDictionaries().Append(XamlControlsResources()); shell_=std::make_unique<Shell>(); }
        catch(const hresult_error& error) {
            MessageBoxW(nullptr,error.message().c_str(),L"AUST WiFi 启动失败",MB_OK|MB_ICONERROR);
            Exit();
        } catch(const std::exception& error) {
            (void)error;
            MessageBoxW(nullptr,L"初始化失败，请检查安装文件是否完整。",L"AUST WiFi",MB_OK|MB_ICONERROR);
            Exit();
        }
    }
    Markup::IXamlType GetXamlType(hstring const& name) { return provider_.GetXamlType(name); }
    Markup::IXamlType GetXamlType(Windows::UI::Xaml::Interop::TypeName const& type) { return provider_.GetXamlType(type); }
    com_array<Markup::XmlnsDefinition> GetXmlnsDefinitions() { return provider_.GetXmlnsDefinitions(); }
    XamlTypeInfo::XamlControlsXamlMetaDataProvider provider_;
    std::unique_ptr<Shell> shell_;
};

}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    const bool smoke=smokeTest();
    HANDLE mutex=CreateMutexW(nullptr,TRUE,mutexName());
    if(!mutex) return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS) {
        if(auto controller=FindWindowExW(HWND_MESSAGE,nullptr,ControllerClass,controllerTitle())) PostMessageW(controller,ShowMessage,0,0);
        CloseHandle(mutex); return 0;
    }
    if(!smoke) {
        HANDLE processes=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(processes!=INVALID_HANDLE_VALUE) {
            PROCESSENTRY32W entry{sizeof(entry)}; bool other=false;
            if(Process32FirstW(processes,&entry)) do {
                if(entry.th32ProcessID!=GetCurrentProcessId() && _wcsicmp(entry.szExeFile,L"AUST_WIFI.exe")==0) {other=true;break;}
            } while(Process32NextW(processes,&entry));
            CloseHandle(processes);
            if(other) {
                MessageBoxW(nullptr,L"检测到另一个版本正在运行。请先从系统托盘退出旧版，再启动新版。",L"AUST WiFi",MB_OK|MB_ICONINFORMATION);
                ReleaseMutex(mutex);CloseHandle(mutex);return 0;
            }
        }
    }
    int code=0;
    try { init_apartment(apartment_type::single_threaded); Application::Start([](auto&&) {make<App>();}); }
    catch(const hresult_error& error) {MessageBoxW(nullptr,error.message().c_str(),L"AUST WiFi 启动失败",MB_OK|MB_ICONERROR); code=1;}
    catch(...) {MessageBoxW(nullptr,L"无法启动，请检查安装是否完整。",L"AUST WiFi",MB_OK|MB_ICONERROR);code=1;}
    ReleaseMutex(mutex);CloseHandle(mutex);return code;
}
