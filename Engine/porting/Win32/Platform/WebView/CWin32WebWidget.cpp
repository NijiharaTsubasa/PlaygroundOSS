// Win32 WebView2. All calls and callbacks run on the game's STA.
#include <windows.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <algorithm>
#include <ctime>
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include "CWin32Widget.h"
#include "CWin32Platform.h"
#include "CKLBNetAPIKeyChain.h"
#undef min
#undef max

#pragma comment(lib, "version.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using std::string;
using std::wstring;

namespace {
// CKLBUIWebArea's Lua codes, not the Android Java enum.
enum Event { LocalLink, Start, End, Failed };
struct Text {
    LPWSTR ptr = nullptr;
    ~Text() { CoTaskMemFree(ptr); }
    LPWSTR* out() { return &ptr; }
    LPCWSTR get() const { return ptr ? ptr : L""; }
};

wstring wide(const char* s) {
    int n = s ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, nullptr, 0) : 0;
    if (n <= 1) return {};
    wstring result(n, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, &result[0], n);
    result.pop_back();
    return result;
}
string utf8(LPCWSTR s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    string result(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s, -1, &result[0], n, nullptr, nullptr);
    result.pop_back();
    return result;
}

// PFInterface.callInit uses MODEL BRAND BOARD RELEASE. No Android Build on Win32:
// report the actual port, platform vendor, target architecture and host release.
string deviceVersion(const string& platform) {
    size_t begin = platform.find(' ');
    if (begin == string::npos) return platform;
    ++begin;
    return "Win32 Microsoft x86 " + platform.substr(begin, platform.find_first_of("/;", begin)-begin);
}

#define WV_CHECK(expr) do { HRESULT result_ = (expr); if (FAILED(result_)) return result_; } while (0)
}

struct CWin32WebWidget::State : std::enable_shared_from_this<State> {
    HWND host = nullptr;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2_18> web;
    std::deque<std::pair<int,string>> events;
    string currentEvent, requested;
    std::vector<wstring> allow;
    std::vector<std::pair<wstring,wstring>> headers;
    wstring target, blocked, pendingPopup, pendingScript, authPrefix, authorization;
    UINT64 loading = 0;
    bool ready = false, broken = false, direct = false;
    bool zoomEnabled = true;
    unsigned measure = 0;
    COREWEBVIEW2_COLOR background = {0,255,255,255};

    ~State() { if (controller) controller->Close(); }
    void emit(Event type, const string& value = {}) {
        // Never use IWidget::setTmpString (fixed buffer) for untrusted text.
        events.emplace_back(type, value);
    }
    void failure(HRESULT error) {
        if (broken) return;
        broken = true;
        loading = 0;
        pendingPopup.clear();
        char message[128];
        sprintf_s(message, "Playground: WebView2 unavailable (0x%08lX)\n", error);
        OutputDebugStringA(message);
        fprintf(stderr, "%s", message);
        if (controller) controller->put_IsVisible(FALSE);
        SetWindowTextA(host, "WebView2 unavailable. Check Microsoft Edge WebView2 Runtime.");
        emit(Failed);
    }
    void add(LPCWSTR name, const char* value) {
        if (value && !strpbrk(value, "\r\n")) headers.emplace_back(name, wide(value));
    }
    void initHeaders(const char* bundle, const char* token, const char* region, const char* client,
                     const char* key, const char* app, const char* user, const char* lang) {
        add(L"API-Model", "straightforward"); add(L"Bundle-Version", bundle);
        add(L"Client-Version", client);
        add(L"OS", "Android"); add(L"Application-ID", app);
        add(L"Time-Zone", "JST"); add(L"Region", region); add(L"LANG", lang);
        add(L"User-ID", user);
        // Java StringBuilder.append(String) renders a null reference as "null".
        string auth = string("consumerKey=") + (key ? key : "null") + "&token=" + (token ? token : "null");
        if (!strpbrk(auth.c_str(), "\r\n")) authPrefix = wide((auth + "&version=1.1&timeStamp=").c_str());
    }
    bool permitted(const wstring& url) const {
        for (const auto& item : allow) if (url.find(item) != wstring::npos) return true;
        return allow.empty();
    }
    // Like WebViewItem$4, check Lua's list before looking for the first native://.
    bool intercept(const wstring& url) {
        if (!permitted(url)) {
            emit(Failed, "InvalidUrl:" + utf8(url.c_str()));
            return true;
        }
        size_t marker = url.find(L"native://");
        if (marker == wstring::npos) return false;
        emit(LocalLink, utf8(url.c_str()+marker+9));
        return true;
    }
    void message(ICoreWebView2WebMessageReceivedEventArgs* a) {
        Text value;
        if (broken || FAILED(a->TryGetWebMessageAsString(value.out()))) return;
        // Only the APK's two string callbacks, never a Win32 host object.
        if (!wcsncmp(value.get(), L"eng.cmd:", 8)) emit(LocalLink, utf8(value.get()+8));
        else if (!wcsncmp(value.get(), L"eng.url:", 8) && wcsstr(value.get()+8, L"native://")) intercept(value.get()+8);
    }
    bool evaluate() {
        // PFInterface$2.run: only an application SETURL can populate this slot.
        if (pendingScript.empty() || !ready || direct || loading) return !broken;
        wstring script;
        script.swap(pendingScript);
        return !broken && SUCCEEDED(web->ExecuteScript(script.c_str(), nullptr));
    }
    bool navigate() {
        if (broken) { emit(Failed); return false; }
        if (!ready) return true;
        pendingPopup.clear();
        // Android calls authHeader on create/reload, not in shouldOverrideUrlLoading.
        if (!authPrefix.empty()) authorization = authPrefix + std::to_wstring(time(nullptr)) + L"&nonce=WV0";
        direct = true;
        wstring url = wide(requested.c_str());
        if (FAILED(web->Navigate(requested.empty() ? L"about:blank" : url.c_str()))) {
            direct = false;
            emit(Failed);
            return false;
        }
        return true;
    }
    void starting(ICoreWebView2NavigationStartingEventArgs* a) {
        Text uri;
        a->get_Uri(uri.out());
        wstring url(uri.get());
        BOOL redirect = FALSE;
        a->get_IsRedirected(&redirect);
        const bool program = direct && !redirect;
        if (!redirect) direct = false;
        blocked.clear();
        if (!program && intercept(url)) {
            a->put_Cancel(TRUE);
            blocked = url.substr(0, url.find(L'#'));
            loading = 0;
            return;
        }
        UINT64 id = 0;
        a->get_NavigationId(&id);
        ++measure;
        target = url.substr(0, url.find(L'#'));
        if (loading != id) emit(Start);
        loading = id;
    }
    HRESULT resource(ICoreWebView2WebResourceRequestedEventArgs* a) {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        ComPtr<ICoreWebView2HttpRequestHeaders> h;
        Text uri, dest;
        WV_CHECK(a->get_Request(&request));
        WV_CHECK(request->get_Uri(uri.out()));
        wstring url(uri.get());
        if (url.find(L"http://") != 0 && url.find(L"https://") != 0) return S_OK;
        url = url.substr(0, url.find(L'#'));
        WV_CHECK(request->get_Headers(&h));
        // DOCUMENT also includes frames. Fetch metadata is absent on some HTTP sites.
        h->GetHeader(L"Sec-Fetch-Dest", dest.out());
        if (*dest.get() && wcscmp(dest.get(), L"document")) return S_OK;
        // Chromium can dispatch a request even after NavigationStarting was cancelled.
        if (url == blocked) {
            ComPtr<ICoreWebView2Environment> env;
            ComPtr<ICoreWebView2WebResourceResponse> response;
            WV_CHECK(web->get_Environment(&env));
            WV_CHECK(env->CreateWebResourceResponse(nullptr, 403, L"Forbidden", L"Cache-Control: no-store", &response));
            return a->put_Response(response.Get());
        }
        if (!loading || url != target) return S_OK;
        // Consume exactly once, even if a subframe loads the very same URL.
        target.clear();
        // As in WebViewItem$4, reuse the whole set regardless of origin or gesture.
        for (const auto& header : headers)
            WV_CHECK(h->SetHeader(header.first.c_str(), header.second.c_str()));
        if (!authorization.empty()) WV_CHECK(h->SetHeader(L"Authorize", authorization.c_str()));
        return S_OK;
    }
    void completed(ICoreWebView2NavigationCompletedEventArgs* a) {
        UINT64 id = 0;
        a->get_NavigationId(&id);
        if (!loading || id != loading) return;
        loading = 0;
        BOOL success = FALSE;
        a->get_IsSuccess(&success);
        if (!success) { pendingScript.clear(); emit(Failed); return; }
        Text uri;
        web->get_Source(uri.out());
        emit(End, utf8(uri.get()));
        evaluate();
        zoom();
    }
    void zoom() {
        if (!ready || broken) return;
        const unsigned generation = ++measure;
        // Measure at the initial scale, not at the preceding page's fit factor.
        controller->put_ZoomFactor(1.0);
        // Only measure; no host object, credentials or Lua functions in page script.
        std::weak_ptr<State> weak = shared_from_this();
        web->ExecuteScript(L"document.documentElement.scrollWidth > document.documentElement.clientWidth ? document.documentElement.scrollWidth : 0", Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [weak, generation](HRESULT hr, LPCWSTR json) -> HRESULT {
                auto s = weak.lock();
                if (s && s->measure == generation && SUCCEEDED(hr) && json) {
                    RECT r = {};
                    GetClientRect(s->host, &r);
                    double width = wcstod(json, nullptr);
                    if (r.right > 0 && width > 0) s->controller->put_ZoomFactor(std::min(1.0, r.right/width));
                }
                return S_OK;
            }).Get());
    }
    void color() {
        ComPtr<ICoreWebView2Controller2> c;
        if (controller && SUCCEEDED(controller.As(&c))) c->put_DefaultBackgroundColor(background);
    }
    void zoomControls() {
        if (!web) return;
        ComPtr<ICoreWebView2Settings> settings;
        if (FAILED(web->get_Settings(&settings))) return;
        settings->put_IsZoomControlEnabled(zoomEnabled);
        ComPtr<ICoreWebView2Settings5> pinch;
        if (SUCCEEDED(settings.As(&pinch))) pinch->put_IsPinchZoomEnabled(zoomEnabled);
    }
    void layout() {
        if (!controller || broken) return;
        RECT r = {};
        GetClientRect(host, &r);
        controller->put_Bounds(r);
        controller->NotifyParentWindowPositionChanged();
        controller->put_IsVisible((GetWindowLong(host, GWL_STYLE) & WS_VISIBLE) && r.right && r.bottom);
    }
    HRESULT attach(ICoreWebView2Controller* c);
    HRESULT start();

    // Every controller uses the same Playground profile. Keep only weak
    // references: closing a widget must still release its browser immediately.
    static std::vector<std::weak_ptr<State>> views;
    static bool clearPending;
    static void prune() {
        views.erase(std::remove_if(views.begin(), views.end(),
            [](const std::weak_ptr<State>& view) { return view.expired(); }), views.end());
    }
    HRESULT deleteCookies() {
        ComPtr<ICoreWebView2CookieManager> cookies;
        WV_CHECK(web->get_CookieManager(&cookies));
        return cookies ? cookies->DeleteAllCookies() : E_POINTER;
    }
};

std::vector<std::weak_ptr<CWin32WebWidget::State>> CWin32WebWidget::State::views;
bool CWin32WebWidget::State::clearPending = false;

void CWin32WebWidget::clearCookies() {
    State::clearPending = true;
    State::prune();
    for (const auto& view : State::views) {
        auto s = view.lock();
        if (s && !s->broken && SUCCEEDED(s->deleteCookies())) {
            State::clearPending = false;
            return; // One request covers all views in the profile.
        }
    }
    if (!State::views.empty()) OutputDebugStringA("Playground: WebView2 cookie removal deferred.\n");
}

// No callback owns State or the widget. Close releases the controller's handlers.
HRESULT CWin32WebWidget::State::attach(ICoreWebView2Controller* c) {
    controller = c;
    ComPtr<ICoreWebView2> core;
    WV_CHECK(c->get_CoreWebView2(&core));
    WV_CHECK(core.As(&web));
    // A Lua command can arrive before WebView2 finishes async creation.
    // Submit it before the first navigation, never against a system browser.
    if (clearPending) {
        WV_CHECK(deleteCookies());
        clearPending = false;
    }
    prune();
    views.emplace_back(shared_from_this());
    ComPtr<ICoreWebView2Settings> settings;
    WV_CHECK(web->get_Settings(&settings));
    WV_CHECK(settings->put_AreHostObjectsAllowed(FALSE));
    WV_CHECK(settings->put_AreDevToolsEnabled(FALSE));
    WV_CHECK(settings->put_AreDefaultContextMenusEnabled(FALSE));
    zoomControls();
    WV_CHECK(web->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT));
    std::weak_ptr<State> weak = shared_from_this();
    EventRegistrationToken token = {};
    WV_CHECK(web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
            if (auto s = weak.lock()) s->starting(a);
            return S_OK;
        }).Get(), &token));
    WV_CHECK(web->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* a) -> HRESULT {
            if (auto s = weak.lock()) return s->resource(a);
            return S_OK;
        }).Get(), &token));
    WV_CHECK(web->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* a) -> HRESULT {
            if (auto s = weak.lock()) s->completed(a);
            return S_OK;
        }).Get(), &token));
    WV_CHECK(web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT {
            a->put_Handled(TRUE);
            Text uri;
            auto s = weak.lock();
            if (s && SUCCEEDED(a->get_Uri(uri.out())) && !s->intercept(uri.get())) {
                // Reentrant Navigate here can bypass WebResourceRequested entirely.
                s->pendingPopup = uri.get();
            }
            return S_OK;
        }).Get(), &token));
    WV_CHECK(web->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* a) -> HRESULT {
            return a->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
        }).Get(), &token));
    WV_CHECK(web->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
        [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* a) -> HRESULT {
            return a->put_Cancel(TRUE);
        }).Get(), &token));
    WV_CHECK(web->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* a) -> HRESULT {
            COREWEBVIEW2_PROCESS_FAILED_KIND kind;
            if (SUCCEEDED(a->get_ProcessFailedKind(&kind)) &&
                (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
                 kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)) {
                if (auto s = weak.lock()) s->failure(E_FAIL);
            }
            return S_OK;
        }).Get(), &token));
    WV_CHECK(web->add_LaunchingExternalUriScheme(Callback<ICoreWebView2LaunchingExternalUriSchemeEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2LaunchingExternalUriSchemeEventArgs* a) -> HRESULT {
            a->put_Cancel(TRUE);
            Text uri;
            auto s = weak.lock();
            if (s && SUCCEEDED(a->get_Uri(uri.out()))) s->intercept(uri.get());
            return S_OK;
        }).Get(), &token));
    WV_CHECK(web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
            if (auto s = weak.lock()) s->message(a);
            return S_OK;
        }).Get(), &token));
    // Android addJavascriptInterface exposes eng in frames too. WebView2 uses
    // a separate frame event; its lifetime is bound to that frame.
    WV_CHECK(web->add_FrameCreated(Callback<ICoreWebView2FrameCreatedEventHandler>(
        [weak](ICoreWebView2*, ICoreWebView2FrameCreatedEventArgs* a) -> HRESULT {
            ComPtr<ICoreWebView2Frame> frame;
            ComPtr<ICoreWebView2Frame2> frame2;
            WV_CHECK(a->get_Frame(&frame));
            WV_CHECK(frame.As(&frame2));
            EventRegistrationToken registration = {};
            return frame2->add_WebMessageReceived(Callback<ICoreWebView2FrameWebMessageReceivedEventHandler>(
                [weak](ICoreWebView2Frame*, ICoreWebView2WebMessageReceivedEventArgs* event) -> HRESULT {
                    if (auto s = weak.lock()) s->message(event);
                    return S_OK;
                }).Get(), &registration);
        }).Get(), &token));
    color();
    layout();
    return web->AddScriptToExecuteOnDocumentCreated(
        // Unregistered protocols may never produce LaunchingExternalUriScheme.
        LR"JS({
            window.eng = {cmd(v) { chrome.webview.postMessage('eng.cmd:' + String(v)); }};
            // Also handle location.assign/replace without launching an OS protocol.
            if (window.navigation) navigation.addEventListener('navigate', e => {
                if (e.cancelable && !e.defaultPrevented && e.destination.url.includes('native://')) {
                    e.preventDefault();
                    chrome.webview.postMessage('eng.url:' + e.destination.url);
                }
            });
            document.addEventListener('click', e => {
                const link = e.target.closest && e.target.closest('a[href]');
                if (!e.defaultPrevented && link && typeof link.href === 'string' && link.href.includes('native://')) {
                    e.preventDefault();
                    chrome.webview.postMessage('eng.url:' + link.href);
                }
            });
        })JS",
        Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
            [weak](HRESULT hr, LPCWSTR) -> HRESULT {
                if (auto s = weak.lock()) {
                    if (FAILED(hr)) s->failure(hr);
                    else { s->ready = true; s->navigate(); }
                }
                return S_OK;
            }).Get());
}

HRESULT CWin32WebWidget::State::start() {
    Text dir;
    WV_CHECK(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, dir.out()));
    wstring profile = wstring(dir.get()) + L"\\Playground\\WebView2";
    std::weak_ptr<State> weak = shared_from_this();
    return CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [weak](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
                auto s = weak.lock();
                if (!s) return S_OK;
                if (SUCCEEDED(hr) && env) {
                    hr = env->CreateCoreWebView2Controller(s->host,
                        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                            [weak](HRESULT result, ICoreWebView2Controller* c) -> HRESULT {
                                auto state = weak.lock();
                                if (!state) { if (c) c->Close(); return S_OK; }
                                if (SUCCEEDED(result)) result = c ? state->attach(c) : E_POINTER;
                                if (FAILED(result)) state->failure(result);
                                return S_OK;
                            }).Get());
                } else if (!env && SUCCEEDED(hr)) hr = E_POINTER;
                if (FAILED(hr)) s->failure(hr);
                return S_OK;
            }).Get());
}

struct CWin32WebWidget::Owner { std::shared_ptr<State> state = std::make_shared<State>(); };
CWin32WebWidget::CWin32WebWidget(CWin32Platform* parent) : CWin32Widget(parent), m_browser(new Owner) {}
CWin32WebWidget::~CWin32WebWidget() {
    if (m_hWnd && IsChild(m_hWnd, GetFocus())) SetFocus(GetParent(m_hWnd));
    delete m_browser;
}

bool CWin32WebWidget::create(IWidget::CONTROL type, int id, const char* caption, int x, int y, int width, int height,
    const char* token, const char* region, const char* client, const char* key, const char* app, const char* user) {
    if (type != WEBVIEW && type != WEBNOJUMP) return false;
    State& s = *m_browser->state;
    s.host = CreateWindowA("STATIC", "", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | SS_CENTER | SS_CENTERIMAGE,
                           x, y, width, height, getPlatform().get_hWnd(), nullptr, GetModuleHandle(nullptr), nullptr);
    if (!s.host) return false;
    init(s.host, id, x, y, width, height);
    m_chgVisible = true;
    s.requested = caption ? caption : "";
    s.add(L"OS-Version", deviceVersion(getPlatform().getPlatform()).c_str());
    s.initHeaders(getPlatform().getBundleVersion(), token, region, client, key, app, user,
                  CKLBNetAPIKeyChain::getInstance().getLanguage());
    HRESULT hr = s.start();
    if (FAILED(hr)) s.failure(hr);
    return true; // The real child owns the failure UI and delivers FAILEDLOAD asynchronously.
}

int CWin32WebWidget::getTextLength() { return int(m_browser->state->requested.size()); }
bool CWin32WebWidget::getText(char* buffer, int capacity) {
    if (!buffer || capacity <= getTextLength()) return false;
    memcpy(buffer, m_browser->state->requested.c_str(), getTextLength()+1);
    return true;
}
bool CWin32WebWidget::setText(const char* url) {
    State& s = *m_browser->state;
    if (url && !strncmp(url, "javascript:", 11)) {
        s.pendingScript = wide(url+11);
        return s.evaluate();
    }
    if (!s.ready && s.requested == (url ? url : "")) return !s.broken;
    s.requested = url ? url : "";
    return s.navigate();
}
void CWin32WebWidget::addWhiteURL(const char* url) {
    if (url) m_browser->state->allow.push_back(wide(url));
}
bool CWin32WebWidget::pollEvent(int& type, const char*& value) {
    State& s = *m_browser->state;
    if (s.events.empty()) return false;
    type = s.events.front().first;
    s.currentEvent.swap(s.events.front().second);
    value = s.currentEvent.c_str();
    s.events.pop_front();
    return true;
}
void CWin32WebWidget::cmd(int command, ...) {
    State& s = *m_browser->state;
    va_list args;
    va_start(args, command);
    if (command == WEB_SET_SCALESPAGETOFIT) {
        s.zoomEnabled = va_arg(args, int) != 0;
        s.zoomControls();
    } else if (command == WEB_BGCOLOR_NORMAL) {
        unsigned alpha = va_arg(args, unsigned), rgb = va_arg(args, unsigned);
        // WebView2 supports fully transparent or opaque, not partial opacity.
        s.background = {BYTE(alpha ? 255 : 0), BYTE(rgb >> 16), BYTE(rgb >> 8), BYTE(rgb)};
        s.color();
    }
    va_end(args);
}
void CWin32WebWidget::redraw() {
    State& s = *m_browser->state;
    if (!s.pendingPopup.empty()) {
        wstring url;
        url.swap(s.pendingPopup);
        if (FAILED(s.web->Navigate(url.c_str()))) s.emit(Failed);
    }
    if (!m_bMove && !m_chgVisible && !m_chgEnable) return;
    RECT before = {};
    GetClientRect(m_hWnd, &before);
    bool resize = m_bMove && (before.right != m_width || before.bottom != m_height);
    if ((!m_bVisible || !m_bEnable || !m_width || !m_height) && IsChild(m_hWnd, GetFocus()))
        SetFocus(GetParent(m_hWnd));
    CWin32Widget::redraw();
    s.layout();
    if (resize) s.zoom();
}
