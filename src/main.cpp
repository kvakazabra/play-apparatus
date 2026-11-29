#include <windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "include/base/cef_logging.h"
#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_command_line.h"
#include "include/cef_request_context.h"
#include "include/cef_request_context_handler.h"
#include "include/cef_sandbox_win.h"
#include "include/cef_values.h"

namespace {

namespace fs = std::filesystem;

constexpr wchar_t kAppName[] = L"Play Apparatus";
constexpr wchar_t kWindowClass[] = L"PlayApparatus.ProfileWindow";
constexpr wchar_t kGameRoomUrl[] = L"https://gameroom.games.mail.ru/";
constexpr std::string_view kProfilePrefix = "profile-";
constexpr int kToolbarHeight = 42;
constexpr int kProfilePicker = 101;
constexpr int kNewProfile = 102;
constexpr int kGameRoom = 103;

void ShowError(const wchar_t* message, HWND owner = nullptr) {
    MessageBoxW(owner, message, kAppName, MB_OK | MB_ICONERROR);
}

std::wstring ProfileName(int id) {
    return L"Profile " + std::to_wstring(id);
}

class ProfileStore {
public:
    explicit ProfileStore(fs::path directory) : directory_(std::move(directory)) {}

    bool Load() {
        std::error_code error;
        for (fs::directory_iterator entry(directory_, error), end; !error && entry != end;
             entry.increment(error)) {
            if (!entry->is_directory(error)) {
                continue;
            }

            const std::string name = entry->path().filename().u8string();
            if (name.compare(0, kProfilePrefix.size(), kProfilePrefix) != 0) {
                continue;
            }

            int id = 0;
            const auto parsed = std::from_chars(name.data() + kProfilePrefix.size(),
                                                name.data() + name.size(), id);
            if (parsed.ec == std::errc{} && parsed.ptr == name.data() + name.size() &&
                id > 0 && name == ProfilePath(id).filename().u8string()) {
                ids_.push_back(id);
            }
        }
        if (error) {
            return false;
        }

        std::sort(ids_.begin(), ids_.end());
        return !ids_.empty() || Create() != 0;
    }

    int Create() {
        if (!ids_.empty() && ids_.back() == std::numeric_limits<int>::max()) {
            return 0;
        }
        const int id = ids_.empty() ? 1 : ids_.back() + 1;
        std::error_code error;
        if (!fs::create_directory(ProfilePath(id), error)) {
            return 0;
        }
        ids_.push_back(id);
        return id;
    }

    int LastOpened() const {
        int selected = 0;
        std::ifstream last_profile(directory_ / L"last-profile.txt");
        if (last_profile >> selected && std::binary_search(ids_.begin(), ids_.end(), selected)) {
            return selected;
        }
        return ids_.front();
    }

    void Remember(int id) const {
        std::ofstream last_profile(directory_ / L"last-profile.txt");
        last_profile << id << '\n';
    }

    fs::path ProfilePath(int id) const {
        return directory_ / (std::string(kProfilePrefix) + std::to_string(id));
    }

    const std::vector<int>& Ids() const { return ids_; }

private:
    fs::path directory_;
    std::vector<int> ids_;
};

class FlashRequestContext final : public CefRequestContextHandler {
public:
    void OnRequestContextInitialized(CefRefPtr<CefRequestContext> context) override {
        constexpr int kAllow = 1;
        auto setting = CefValue::Create();
        setting->SetInt(kAllow);
        CefString error;
        if (!context->SetPreference("profile.default_content_setting_values.plugins", setting, error)) {
            LOG(WARNING) << "Could not allow Pepper Flash: " << error.ToString();
        }
    }

private:
    IMPLEMENT_REFCOUNTING(FlashRequestContext);
};

class Launcher;

class ProfileWindow final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefLoadHandler {
public:
    ProfileWindow(Launcher& launcher, int id) : launcher_(launcher), id_(id) {}

    bool Open(HINSTANCE instance, const CefString& url);
    void Activate();
    void RefreshProfiles(const std::vector<int>& profiles);
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }

    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;
    void OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString& title) override;
    void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                     ErrorCode error, const CefString& error_text, const CefString&) override;

private:
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);
    void HandleCommand(WPARAM wparam, HWND sender);
    void ResizeBrowser();

    Launcher& launcher_;
    int id_;
    HWND window_ = nullptr;
    HWND game_room_ = nullptr;
    HWND profile_picker_ = nullptr;
    HWND new_profile_ = nullptr;
    CefRefPtr<CefBrowser> browser_;

    IMPLEMENT_REFCOUNTING(ProfileWindow);
};

class Launcher {
public:
    Launcher(HINSTANCE instance, fs::path root, CefString start_url)
        : instance_(instance), profiles_(std::move(root)), start_url_(std::move(start_url)) {}

    void Start() {
        WNDCLASSW window_class{};
        window_class.lpfnWndProc = ProfileWindow::WindowProc;
        window_class.hInstance = instance_;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        window_class.lpszClassName = kWindowClass;

        if (!RegisterClassW(&window_class) || !profiles_.Load()) {
            ShowError(L"Could not initialize the launcher or load its profiles.");
            exit_code_ = 1;
        } else if (!OpenProfile(profiles_.LastOpened())) {
            exit_code_ = 1;
        }
        QuitWhenIdle();
    }

    bool OpenProfile(int id) {
        const auto existing = windows_.find(id);
        if (existing != windows_.end()) {
            existing->second->Activate();
            profiles_.Remember(id);
            return true;
        }

        CefRefPtr<ProfileWindow> window = new ProfileWindow(*this, id);
        windows_.emplace(id, window);
        if (!window->Open(instance_, start_url_)) {
            windows_.erase(id);
            ShowError(L"Could not open the browser for this profile.");
            return false;
        }
        profiles_.Remember(id);
        return true;
    }

    void CreateProfile(HWND owner) {
        const int id = profiles_.Create();
        if (id == 0) {
            ShowError(L"Could not create a profile directory.", owner);
            return;
        }
        for (const auto& entry : windows_) {
            entry.second->RefreshProfiles(profiles_.Ids());
        }
        OpenProfile(id);
    }

    void WindowClosed(int id) {
        windows_.erase(id);
        QuitWhenIdle();
    }

    void BrowserOpened() { ++browser_count_; }

    void BrowserClosed() {
        --browser_count_;
        QuitWhenIdle();
    }

    const ProfileStore& Profiles() const { return profiles_; }
    int ExitCode() const { return exit_code_; }

private:
    void QuitWhenIdle() const {
        if (browser_count_ == 0 && windows_.empty()) {
            CefQuitMessageLoop();
        }
    }

    HINSTANCE instance_;
    ProfileStore profiles_;
    CefString start_url_;
    std::map<int, CefRefPtr<ProfileWindow>> windows_;
    int browser_count_ = 0;
    int exit_code_ = 0;
};

bool ProfileWindow::Open(HINSTANCE instance, const CefString& url) {
    const auto title = ProfileName(id_) + L" - " + kAppName;
    const HWND window = CreateWindowExW(0, kWindowClass, title.c_str(),
                                        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                        CW_USEDEFAULT, CW_USEDEFAULT, 1120, 800,
                                        nullptr, nullptr, instance, this);
    if (!window) {
        return false;
    }

    const auto font = GetStockObject(DEFAULT_GUI_FONT);
    const auto add_control = [&](const wchar_t* type, const wchar_t* label, DWORD style,
                                 int id, int left, int width, int height) {
        HWND control = CreateWindowExW(0, type, label, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,
                                       left, 8, width, height, window,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        if (control) {
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        }
        return control;
    };
    game_room_ = add_control(L"BUTTON", L"Game Room", BS_PUSHBUTTON, kGameRoom, 10, 108, 26);
    profile_picker_ = add_control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL,
                                  kProfilePicker, 128, 160, 220);
    new_profile_ = add_control(L"BUTTON", L"New Profile", BS_PUSHBUTTON, kNewProfile, 298, 108, 26);
    if (!game_room_ || !profile_picker_ || !new_profile_) {
        DestroyWindow(window);
        return false;
    }
    RefreshProfiles(launcher_.Profiles().Ids());

    CefRequestContextSettings profile;
    CefString(&profile.cache_path) = launcher_.Profiles().ProfilePath(id_).wstring();
    profile.persist_session_cookies = true;
    auto request_context = CefRequestContext::CreateContext(profile, new FlashRequestContext);

    RECT bounds{};
    GetClientRect(window, &bounds);
    bounds.top = kToolbarHeight;
    bounds.bottom = std::max(bounds.bottom, bounds.top);
    CefWindowInfo browser_window;
    browser_window.SetAsChild(window, bounds);
    CefBrowserSettings browser_settings;
    browser_settings.plugins = STATE_ENABLED;
    if (!CefBrowserHost::CreateBrowserSync(browser_window, this, url, browser_settings,
                                           nullptr, request_context)) {
        DestroyWindow(window);
        return false;
    }

    ShowWindow(window, SW_SHOWNORMAL);
    return true;
}

void ProfileWindow::Activate() {
    if (IsIconic(window_)) {
        ShowWindow(window_, SW_RESTORE);
    }
    SetForegroundWindow(window_);
}

void ProfileWindow::RefreshProfiles(const std::vector<int>& profiles) {
    SendMessageW(profile_picker_, CB_RESETCONTENT, 0, 0);
    for (const int id : profiles) {
        const std::wstring name = ProfileName(id);
        const LRESULT item = SendMessageW(profile_picker_, CB_ADDSTRING, 0,
                                          reinterpret_cast<LPARAM>(name.c_str()));
        if (item >= 0) {
            SendMessageW(profile_picker_, CB_SETITEMDATA, item, id);
            if (id == id_) {
                SendMessageW(profile_picker_, CB_SETCURSEL, item, 0);
            }
        }
    }
}

LRESULT CALLBACK ProfileWindow::WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        auto* self = static_cast<ProfileWindow*>(creation->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<ProfileWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (self) {
        CefRefPtr<ProfileWindow> keep_alive(self);
        return self->HandleMessage(message, wparam, lparam);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT ProfileWindow::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_SIZE:
        ResizeBrowser();
        return 0;
    case WM_COMMAND:
        HandleCommand(wparam, reinterpret_cast<HWND>(lparam));
        return 0;
    case WM_CLOSE:
        if (!browser_ || browser_->GetHost()->TryCloseBrowser()) {
            DestroyWindow(window_);
        }
        return 0;
    case WM_NCDESTROY: {
        const HWND window = window_;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        window_ = nullptr;
        launcher_.WindowClosed(id_);
        return DefWindowProcW(window, message, wparam, lparam);
    }
    default:
        return DefWindowProcW(window_, message, wparam, lparam);
    }
}

void ProfileWindow::HandleCommand(WPARAM wparam, HWND sender) {
    if (!sender) {
        return;
    }
    switch (LOWORD(wparam)) {
    case kGameRoom:
        if (sender == game_room_ && HIWORD(wparam) == BN_CLICKED && browser_) {
            browser_->GetMainFrame()->LoadURL(kGameRoomUrl);
        }
        break;
    case kNewProfile:
        if (sender == new_profile_ && HIWORD(wparam) == BN_CLICKED) {
            launcher_.CreateProfile(window_);
        }
        break;
    case kProfilePicker:
        if (sender == profile_picker_ && HIWORD(wparam) == CBN_SELENDOK) {
            const LRESULT item = SendMessageW(profile_picker_, CB_GETCURSEL, 0, 0);
            const LRESULT id = SendMessageW(profile_picker_, CB_GETITEMDATA, item, 0);
            if (id > 0 && id != id_) {
                RefreshProfiles(launcher_.Profiles().Ids());
                launcher_.OpenProfile(static_cast<int>(id));
            }
        }
        break;
    }
}

void ProfileWindow::ResizeBrowser() {
    if (browser_) {
        RECT bounds{};
        GetClientRect(window_, &bounds);
        SetWindowPos(browser_->GetHost()->GetWindowHandle(), nullptr, 0, kToolbarHeight,
                     bounds.right, std::max(0L, bounds.bottom - kToolbarHeight),
                     SWP_NOACTIVATE | SWP_NOZORDER);
    }
}

void ProfileWindow::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
    launcher_.BrowserOpened();
    if (!browser->IsPopup()) {
        browser_ = browser;
        ResizeBrowser();
    }
}

void ProfileWindow::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
    if (browser_ && browser_->IsSame(browser)) {
        browser_ = nullptr;
    }
    launcher_.BrowserClosed();
}

void ProfileWindow::OnTitleChange(CefRefPtr<CefBrowser> browser, const CefString& title) {
    if (browser->IsPopup()) {
        SetWindowTextW(browser->GetHost()->GetWindowHandle(), title.ToWString().c_str());
    } else if (window_) {
        std::wstring caption = ProfileName(id_) + L" - " + kAppName;
        if (!title.empty()) {
            caption = title.ToWString() + L" - " + caption;
        }
        SetWindowTextW(window_, caption.c_str());
    }
}

void ProfileWindow::OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                ErrorCode error, const CefString& error_text, const CefString&) {
    if (frame->IsMain() && error != ERR_ABORTED) {
        OnTitleChange(browser, L"Page unavailable (" + error_text.ToWString() + L")");
    }
}

class BrowserApp final : public CefApp, public CefBrowserProcessHandler {
public:
    BrowserApp(Launcher& launcher, fs::path flash_dll)
        : launcher_(launcher), flash_dll_(std::move(flash_dll)) {}

    CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }

    void OnBeforeCommandLineProcessing(const CefString& process_type,
                                       CefRefPtr<CefCommandLine> command_line) override {
        if (process_type.empty()) {
            command_line->AppendSwitchWithValue("ppapi-flash-path", flash_dll_.wstring());
            command_line->AppendSwitchWithValue("ppapi-flash-version", "32.0.0.223");
            // Chromium 87 considers the pinned Pepper Flash version out of date.
            command_line->AppendSwitch("allow-outdated-plugins");
            command_line->AppendSwitchWithValue("override-plugin-power-saver-for-testing", "never");
        }
    }

    void OnContextInitialized() override { launcher_.Start(); }

private:
    Launcher& launcher_;
    fs::path flash_dll_;

    IMPLEMENT_REFCOUNTING(BrowserApp);
};

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    CefEnableHighDPISupport();

    void* sandbox_info = nullptr;
#if defined(CEF_USE_SANDBOX)
    CefScopedSandboxInfo sandbox;
    sandbox_info = sandbox.sandbox_info();
#endif

    const CefMainArgs arguments(instance);
    const int subprocess_result = CefExecuteProcess(arguments, nullptr, sandbox_info);
    if (subprocess_result >= 0) {
        return subprocess_result;
    }

    std::array<wchar_t, 32768> path{};
    const DWORD exe_size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (exe_size == 0 || exe_size >= path.size()) {
        ShowError(L"Could not locate the launcher executable.");
        return 1;
    }
    const fs::path exe_dir = fs::path(path.data()).parent_path();
    const fs::path flash_dll = exe_dir / L"Flash" / L"pepflashplayer.dll";
    std::error_code error;
    if (!fs::is_regular_file(flash_dll, error)) {
        ShowError(L"Pepper Flash is missing from the launcher directory.");
        return 1;
    }

    const DWORD appdata_size = GetEnvironmentVariableW(L"LOCALAPPDATA", path.data(),
                                                        static_cast<DWORD>(path.size()));
    if (appdata_size == 0 || appdata_size >= path.size()) {
        ShowError(L"Could not locate Local AppData.");
        return 1;
    }
    const fs::path app_data = fs::path(path.data()) / L"PlayApparatus";
    const fs::path profiles = app_data / L"Profiles";
    fs::create_directories(profiles, error);
    if (error) {
        ShowError(L"Could not create the launcher data directory.");
        return 1;
    }
    const HANDLE lock = CreateFileW((app_data / L"launcher.lock").c_str(), GENERIC_WRITE, 0,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lock == INVALID_HANDLE_VALUE) {
        ShowError(GetLastError() == ERROR_SHARING_VIOLATION
                      ? L"Play Apparatus is already running. Use the profile picker to open another window."
                      : L"Could not lock the launcher data directory.");
        return 1;
    }
    const std::unique_ptr<void, decltype(&CloseHandle)> data_lock(lock, &CloseHandle);

    auto command_line = CefCommandLine::CreateCommandLine();
    command_line->InitFromString(GetCommandLineW());
    CefString start_url = command_line->GetSwitchValue("url");
    if (start_url.empty()) {
        start_url = kGameRoomUrl;
    }
    Launcher launcher(instance, profiles, start_url);

    CefSettings settings;
    settings.no_sandbox = sandbox_info == nullptr;
    CefString(&settings.root_cache_path) = profiles.wstring();
    CefString(&settings.user_data_path) = (app_data / L"BrowserData").wstring();
    CefString(&settings.log_file) = (app_data / L"cef.log").wstring();
    if (!CefInitialize(arguments, settings, new BrowserApp(launcher, flash_dll), sandbox_info)) {
        ShowError(L"Could not initialize CEF 87.");
        return 1;
    }

    CefRunMessageLoop();
    CefShutdown();
    return launcher.ExitCode();
}
