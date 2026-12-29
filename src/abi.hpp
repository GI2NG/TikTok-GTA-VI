// Fait par tools/abi.py à partir des définitions officielles de Microsoft (crates windows et webview2-com-sys). Ne pas modifier à la main.
#pragma once
#include <inspectable.h>
#include <unknwn.h>
#include <windows.h>

namespace abi {

struct Color { BYTE a, r, g, b; };
struct Vector2 { float x, y; };
struct SizeInt32 { INT32 width, height; };

struct ICoreWebView2Environment : IUnknown {
    static constexpr GUID iid = {0xb96d755e, 0x0319, 0x4e92, {0xa2, 0x96, 0x23, 0x43, 0x6f, 0x46, 0xa1, 0xfc}};
    virtual HRESULT STDMETHODCALLTYPE CreateCoreWebView2Controller(HWND parent, IUnknown* handler) = 0;
    virtual void STDMETHODCALLTYPE unused_CreateWebResourceResponse() = 0;
    virtual HRESULT STDMETHODCALLTYPE BrowserVersionString(LPWSTR* version) = 0;
    virtual void STDMETHODCALLTYPE unused_add_NewBrowserVersionAvailable() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_NewBrowserVersionAvailable() = 0;
};

struct ICoreWebView2Environment2 : ICoreWebView2Environment {
    static constexpr GUID iid = {0x41f3632b, 0x5ef4, 0x404f, {0xad, 0x82, 0x2d, 0x60, 0x6c, 0x5a, 0x9a, 0x21}};
    virtual void STDMETHODCALLTYPE unused_CreateWebResourceRequest() = 0;
};

struct ICoreWebView2Environment3 : ICoreWebView2Environment2 {
    static constexpr GUID iid = {0x80a22ae3, 0xbe7c, 0x4ce2, {0xaf, 0xe1, 0x5a, 0x50, 0x05, 0x6c, 0xde, 0xeb}};
    virtual HRESULT STDMETHODCALLTYPE CreateCoreWebView2CompositionController(HWND parent, IUnknown* handler) = 0;
    virtual void STDMETHODCALLTYPE unused_CreateCoreWebView2PointerInfo() = 0;
};

struct ICoreWebView2CompositionController : IUnknown {
    static constexpr GUID iid = {0x3df9b733, 0xb9ae, 0x4a15, {0x86, 0xb4, 0xeb, 0x9e, 0xe9, 0x82, 0x64, 0x69}};
    virtual void STDMETHODCALLTYPE unused_RootVisualTarget() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetRootVisualTarget(IUnknown* visual) = 0;
    virtual void STDMETHODCALLTYPE unused_SendMouseInput() = 0;
    virtual void STDMETHODCALLTYPE unused_SendPointerInput() = 0;
    virtual void STDMETHODCALLTYPE unused_Cursor() = 0;
    virtual void STDMETHODCALLTYPE unused_SystemCursorId() = 0;
    virtual void STDMETHODCALLTYPE unused_add_CursorChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_CursorChanged() = 0;
};

struct ICoreWebView2Controller : IUnknown {
    static constexpr GUID iid = {0x4d00c0d1, 0x9434, 0x4eb6, {0x80, 0x78, 0x86, 0x97, 0xa5, 0x60, 0x33, 0x4f}};
    virtual void STDMETHODCALLTYPE unused_IsVisible() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIsVisible(BOOL visible) = 0;
    virtual void STDMETHODCALLTYPE unused_Bounds() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBounds(RECT bounds) = 0;
    virtual void STDMETHODCALLTYPE unused_ZoomFactor() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetZoomFactor(double zoom) = 0;
    virtual void STDMETHODCALLTYPE unused_add_ZoomFactorChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_ZoomFactorChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_SetBoundsAndZoomFactor() = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveFocus(int reason) = 0;
    virtual void STDMETHODCALLTYPE unused_add_MoveFocusRequested() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_MoveFocusRequested() = 0;
    virtual void STDMETHODCALLTYPE unused_add_GotFocus() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_GotFocus() = 0;
    virtual void STDMETHODCALLTYPE unused_add_LostFocus() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_LostFocus() = 0;
    virtual void STDMETHODCALLTYPE unused_add_AcceleratorKeyPressed() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_AcceleratorKeyPressed() = 0;
    virtual void STDMETHODCALLTYPE unused_ParentWindow() = 0;
    virtual void STDMETHODCALLTYPE unused_SetParentWindow() = 0;
    virtual HRESULT STDMETHODCALLTYPE NotifyParentWindowPositionChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
    virtual HRESULT STDMETHODCALLTYPE CoreWebView2(IUnknown** web) = 0;
};

struct ICoreWebView2Controller2 : ICoreWebView2Controller {
    static constexpr GUID iid = {0xc979903e, 0xd4ca, 0x4228, {0x92, 0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab}};
    virtual void STDMETHODCALLTYPE unused_DefaultBackgroundColor() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultBackgroundColor(Color colour) = 0;
};

struct ICoreWebView2Controller3 : ICoreWebView2Controller2 {
    static constexpr GUID iid = {0xf9614724, 0x5d2b, 0x41dc, {0xae, 0xf7, 0x73, 0xd6, 0x2b, 0x51, 0x54, 0x3b}};
    virtual void STDMETHODCALLTYPE unused_RasterizationScale() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetRasterizationScale(double scale) = 0;
    virtual void STDMETHODCALLTYPE unused_ShouldDetectMonitorScaleChanges() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShouldDetectMonitorScaleChanges(BOOL detect) = 0;
    virtual void STDMETHODCALLTYPE unused_add_RasterizationScaleChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_RasterizationScaleChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_BoundsMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBoundsMode(int mode) = 0;
};

struct ICoreWebView2 : IUnknown {
    static constexpr GUID iid = {0x76eceacb, 0x0462, 0x4d94, {0xac, 0x83, 0x42, 0x3a, 0x67, 0x93, 0x77, 0x5e}};
    virtual HRESULT STDMETHODCALLTYPE Settings(IUnknown** settings) = 0;
    virtual HRESULT STDMETHODCALLTYPE Source(LPWSTR* uri) = 0;
    virtual HRESULT STDMETHODCALLTYPE Navigate(LPCWSTR uri) = 0;
    virtual void STDMETHODCALLTYPE unused_NavigateToString() = 0;
    virtual void STDMETHODCALLTYPE unused_add_NavigationStarting() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_NavigationStarting() = 0;
    virtual void STDMETHODCALLTYPE unused_add_ContentLoading() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_ContentLoading() = 0;
    virtual void STDMETHODCALLTYPE unused_add_SourceChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_SourceChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_add_HistoryChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_HistoryChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NavigationCompleted(IUnknown* handler, INT64* token) = 0;
    virtual void STDMETHODCALLTYPE unused_remove_NavigationCompleted() = 0;
    virtual void STDMETHODCALLTYPE unused_add_FrameNavigationStarting() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_FrameNavigationStarting() = 0;
    virtual void STDMETHODCALLTYPE unused_add_FrameNavigationCompleted() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_FrameNavigationCompleted() = 0;
    virtual void STDMETHODCALLTYPE unused_add_ScriptDialogOpening() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_ScriptDialogOpening() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PermissionRequested(IUnknown* handler, INT64* token) = 0;
    virtual void STDMETHODCALLTYPE unused_remove_PermissionRequested() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ProcessFailed(IUnknown* handler, INT64* token) = 0;
    virtual void STDMETHODCALLTYPE unused_remove_ProcessFailed() = 0;
    virtual HRESULT STDMETHODCALLTYPE AddScriptToExecuteOnDocumentCreated(LPCWSTR script, IUnknown* handler) = 0;
    virtual void STDMETHODCALLTYPE unused_RemoveScriptToExecuteOnDocumentCreated() = 0;
    virtual HRESULT STDMETHODCALLTYPE ExecuteScript(LPCWSTR script, IUnknown* handler) = 0;
    virtual void STDMETHODCALLTYPE unused_CapturePreview() = 0;
    virtual HRESULT STDMETHODCALLTYPE Reload() = 0;
    virtual void STDMETHODCALLTYPE unused_PostWebMessageAsJson() = 0;
    virtual void STDMETHODCALLTYPE unused_PostWebMessageAsString() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_WebMessageReceived(IUnknown* handler, INT64* token) = 0;
    virtual void STDMETHODCALLTYPE unused_remove_WebMessageReceived() = 0;
    virtual HRESULT STDMETHODCALLTYPE CallDevToolsProtocolMethod(LPCWSTR method, LPCWSTR parameters, IUnknown* handler) = 0;
    virtual void STDMETHODCALLTYPE unused_BrowserProcessId() = 0;
    virtual void STDMETHODCALLTYPE unused_CanGoBack() = 0;
    virtual void STDMETHODCALLTYPE unused_CanGoForward() = 0;
    virtual void STDMETHODCALLTYPE unused_GoBack() = 0;
    virtual void STDMETHODCALLTYPE unused_GoForward() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDevToolsProtocolEventReceiver(LPCWSTR event, IUnknown** receiver) = 0;
    virtual void STDMETHODCALLTYPE unused_Stop() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NewWindowRequested(IUnknown* handler, INT64* token) = 0;
    virtual void STDMETHODCALLTYPE unused_remove_NewWindowRequested() = 0;
    virtual void STDMETHODCALLTYPE unused_add_DocumentTitleChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_DocumentTitleChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_DocumentTitle() = 0;
    virtual void STDMETHODCALLTYPE unused_AddHostObjectToScript() = 0;
    virtual void STDMETHODCALLTYPE unused_RemoveHostObjectFromScript() = 0;
    virtual void STDMETHODCALLTYPE unused_OpenDevToolsWindow() = 0;
    virtual void STDMETHODCALLTYPE unused_add_ContainsFullScreenElementChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_ContainsFullScreenElementChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_ContainsFullScreenElement() = 0;
    virtual void STDMETHODCALLTYPE unused_add_WebResourceRequested() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_WebResourceRequested() = 0;
    virtual void STDMETHODCALLTYPE unused_AddWebResourceRequestedFilter() = 0;
    virtual void STDMETHODCALLTYPE unused_RemoveWebResourceRequestedFilter() = 0;
    virtual void STDMETHODCALLTYPE unused_add_WindowCloseRequested() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_WindowCloseRequested() = 0;
};

struct ICoreWebView2_2 : ICoreWebView2 {
    static constexpr GUID iid = {0x9e8f0cf8, 0xe670, 0x4b5e, {0xb2, 0xbc, 0x73, 0xe0, 0x61, 0xe3, 0x18, 0x4c}};
    virtual void STDMETHODCALLTYPE unused_add_WebResourceResponseReceived() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_WebResourceResponseReceived() = 0;
    virtual void STDMETHODCALLTYPE unused_NavigateWithWebResourceRequest() = 0;
    virtual void STDMETHODCALLTYPE unused_add_DOMContentLoaded() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_DOMContentLoaded() = 0;
    virtual void STDMETHODCALLTYPE unused_CookieManager() = 0;
    virtual void STDMETHODCALLTYPE unused_Environment() = 0;
};

struct ICoreWebView2_3 : ICoreWebView2_2 {
    static constexpr GUID iid = {0xa0d6df20, 0x3b92, 0x416d, {0xaa, 0x0c, 0x43, 0x7a, 0x9c, 0x72, 0x78, 0x57}};
    virtual void STDMETHODCALLTYPE unused_TrySuspend() = 0;
    virtual void STDMETHODCALLTYPE unused_Resume() = 0;
    virtual void STDMETHODCALLTYPE unused_IsSuspended() = 0;
    virtual void STDMETHODCALLTYPE unused_SetVirtualHostNameToFolderMapping() = 0;
    virtual void STDMETHODCALLTYPE unused_ClearVirtualHostNameToFolderMapping() = 0;
};

struct ICoreWebView2_4 : ICoreWebView2_3 {
    static constexpr GUID iid = {0x20d02d59, 0x6df2, 0x42dc, {0xbd, 0x06, 0xf9, 0x8a, 0x69, 0x4b, 0x13, 0x02}};
    virtual void STDMETHODCALLTYPE unused_add_FrameCreated() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_FrameCreated() = 0;
    virtual void STDMETHODCALLTYPE unused_add_DownloadStarting() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_DownloadStarting() = 0;
};

struct ICoreWebView2_5 : ICoreWebView2_4 {
    static constexpr GUID iid = {0xbedb11b8, 0xd63c, 0x11eb, {0xb8, 0xbc, 0x02, 0x42, 0xac, 0x13, 0x00, 0x03}};
    virtual void STDMETHODCALLTYPE unused_add_ClientCertificateRequested() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_ClientCertificateRequested() = 0;
};

struct ICoreWebView2_6 : ICoreWebView2_5 {
    static constexpr GUID iid = {0x499aadac, 0xd92c, 0x4589, {0x8a, 0x75, 0x11, 0x1b, 0xfc, 0x16, 0x77, 0x95}};
    virtual void STDMETHODCALLTYPE unused_OpenTaskManagerWindow() = 0;
};

struct ICoreWebView2_7 : ICoreWebView2_6 {
    static constexpr GUID iid = {0x79c24d83, 0x09a3, 0x45ae, {0x94, 0x18, 0x48, 0x7f, 0x32, 0xa5, 0x87, 0x40}};
    virtual void STDMETHODCALLTYPE unused_PrintToPdf() = 0;
};

struct ICoreWebView2_8 : ICoreWebView2_7 {
    static constexpr GUID iid = {0xe9632730, 0x6e1e, 0x43ab, {0xb7, 0xb8, 0x7b, 0x2c, 0x9e, 0x62, 0xe0, 0x94}};
    virtual void STDMETHODCALLTYPE unused_add_IsMutedChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_IsMutedChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_IsMuted() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIsMuted(BOOL muted) = 0;
    virtual void STDMETHODCALLTYPE unused_add_IsDocumentPlayingAudioChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_remove_IsDocumentPlayingAudioChanged() = 0;
    virtual void STDMETHODCALLTYPE unused_IsDocumentPlayingAudio() = 0;
};

struct ICoreWebView2Settings : IUnknown {
    static constexpr GUID iid = {0xe562e4f0, 0xd7fa, 0x43ac, {0x8d, 0x71, 0xc0, 0x51, 0x50, 0x49, 0x9f, 0x00}};
    virtual void STDMETHODCALLTYPE unused_IsScriptEnabled() = 0;
    virtual void STDMETHODCALLTYPE unused_SetIsScriptEnabled() = 0;
    virtual void STDMETHODCALLTYPE unused_IsWebMessageEnabled() = 0;
    virtual void STDMETHODCALLTYPE unused_SetIsWebMessageEnabled() = 0;
    virtual void STDMETHODCALLTYPE unused_AreDefaultScriptDialogsEnabled() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAreDefaultScriptDialogsEnabled(BOOL on) = 0;
    virtual void STDMETHODCALLTYPE unused_IsStatusBarEnabled() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIsStatusBarEnabled(BOOL on) = 0;
    virtual void STDMETHODCALLTYPE unused_AreDevToolsEnabled() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAreDevToolsEnabled(BOOL on) = 0;
    virtual void STDMETHODCALLTYPE unused_AreDefaultContextMenusEnabled() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAreDefaultContextMenusEnabled(BOOL on) = 0;
    virtual void STDMETHODCALLTYPE unused_AreHostObjectsAllowed() = 0;
    virtual void STDMETHODCALLTYPE unused_SetAreHostObjectsAllowed() = 0;
    virtual void STDMETHODCALLTYPE unused_IsZoomControlEnabled() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIsZoomControlEnabled(BOOL on) = 0;
    virtual void STDMETHODCALLTYPE unused_IsBuiltInErrorPageEnabled() = 0;
    virtual void STDMETHODCALLTYPE unused_SetIsBuiltInErrorPageEnabled() = 0;
};

struct ICoreWebView2DevToolsProtocolEventReceiver : IUnknown {
    static constexpr GUID iid = {0xb32ca51a, 0x8371, 0x45e9, {0x93, 0x17, 0xaf, 0x02, 0x1d, 0x08, 0x03, 0x67}};
    virtual HRESULT STDMETHODCALLTYPE add_DevToolsProtocolEventReceived(IUnknown* handler, INT64* token) = 0;
    virtual void STDMETHODCALLTYPE unused_remove_DevToolsProtocolEventReceived() = 0;
};

struct ICoreWebView2DevToolsProtocolEventReceivedEventArgs : IUnknown {
    static constexpr GUID iid = {0x653c2959, 0xbb3a, 0x4377, {0x86, 0x32, 0xb5, 0x8a, 0xda, 0x4e, 0x66, 0xc4}};
    virtual HRESULT STDMETHODCALLTYPE ParameterObjectAsJson(LPWSTR* json) = 0;
};

struct ICoreWebView2WebMessageReceivedEventArgs : IUnknown {
    static constexpr GUID iid = {0x0f99a40c, 0xe962, 0x4207, {0x9e, 0x92, 0xe3, 0xd5, 0x42, 0xef, 0xf8, 0x49}};
    virtual void STDMETHODCALLTYPE unused_Source() = 0;
    virtual void STDMETHODCALLTYPE unused_WebMessageAsJson() = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetWebMessageAsString(LPWSTR* text) = 0;
};

struct ICoreWebView2NavigationCompletedEventArgs : IUnknown {
    static constexpr GUID iid = {0x30d68b7d, 0x20d9, 0x4752, {0xa9, 0xca, 0xec, 0x84, 0x48, 0xfb, 0xb5, 0xc1}};
    virtual HRESULT STDMETHODCALLTYPE IsSuccess(BOOL* success) = 0;
    virtual HRESULT STDMETHODCALLTYPE WebErrorStatus(int* status) = 0;
    virtual void STDMETHODCALLTYPE unused_NavigationId() = 0;
};

struct ICoreWebView2ProcessFailedEventArgs : IUnknown {
    static constexpr GUID iid = {0x8155a9a4, 0x1474, 0x4a86, {0x8c, 0xae, 0x15, 0x1b, 0x0f, 0xa6, 0xb8, 0xca}};
    virtual HRESULT STDMETHODCALLTYPE ProcessFailedKind(int* kind) = 0;
};

struct ICoreWebView2NewWindowRequestedEventArgs : IUnknown {
    static constexpr GUID iid = {0x34acb11c, 0xfc37, 0x4418, {0x91, 0x32, 0xf9, 0xc2, 0x1d, 0x1e, 0xaf, 0xb9}};
    virtual void STDMETHODCALLTYPE unused_Uri() = 0;
    virtual void STDMETHODCALLTYPE unused_SetNewWindow() = 0;
    virtual void STDMETHODCALLTYPE unused_NewWindow() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetHandled(BOOL handled) = 0;
    virtual void STDMETHODCALLTYPE unused_Handled() = 0;
    virtual void STDMETHODCALLTYPE unused_IsUserInitiated() = 0;
    virtual void STDMETHODCALLTYPE unused_GetDeferral() = 0;
    virtual void STDMETHODCALLTYPE unused_WindowFeatures() = 0;
};

struct ICoreWebView2PermissionRequestedEventArgs : IUnknown {
    static constexpr GUID iid = {0x973ae2ef, 0xff18, 0x4894, {0x8f, 0xb2, 0x3c, 0x75, 0x8f, 0x04, 0x68, 0x10}};
    virtual void STDMETHODCALLTYPE unused_Uri() = 0;
    virtual void STDMETHODCALLTYPE unused_PermissionKind() = 0;
    virtual void STDMETHODCALLTYPE unused_IsUserInitiated() = 0;
    virtual void STDMETHODCALLTYPE unused_State() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetState(int state) = 0;
    virtual void STDMETHODCALLTYPE unused_GetDeferral() = 0;
};

struct ICoreWebView2EnvironmentOptions : IUnknown {
    static constexpr GUID iid = {0x2fde08a8, 0x1e9a, 0x4766, {0x8c, 0x05, 0x95, 0xa9, 0xce, 0xb9, 0xd1, 0xc5}};
    virtual HRESULT STDMETHODCALLTYPE AdditionalBrowserArguments(LPWSTR* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAdditionalBrowserArguments(LPCWSTR value) = 0;
    virtual HRESULT STDMETHODCALLTYPE Language(LPWSTR* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetLanguage(LPCWSTR value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TargetCompatibleBrowserVersion(LPWSTR* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetTargetCompatibleBrowserVersion(LPCWSTR value) = 0;
    virtual HRESULT STDMETHODCALLTYPE AllowSingleSignOnUsingOSPrimaryAccount(BOOL* allow) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAllowSingleSignOnUsingOSPrimaryAccount(BOOL allow) = 0;
};

struct ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler : IUnknown {
    static constexpr GUID iid = {0x4e8a3389, 0xc9d8, 0x4bd2, {0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT error, IUnknown* environment) = 0;
};

struct ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler : IUnknown {
    static constexpr GUID iid = {0x02fab84b, 0x1428, 0x4fb7, {0xad, 0x45, 0x1b, 0x2e, 0x64, 0x73, 0x61, 0x84}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT error, IUnknown* controller) = 0;
};

struct ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler : IUnknown {
    static constexpr GUID iid = {0xb99369f3, 0x9b11, 0x47b5, {0xbc, 0x6f, 0x8e, 0x78, 0x95, 0xfc, 0xea, 0x17}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT error, LPCWSTR id) = 0;
};

struct ICoreWebView2CreateCoreWebView2ControllerCompletedHandler : IUnknown {
    static constexpr GUID iid = {0x6c4819f3, 0xc9b7, 0x4260, {0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT error, IUnknown* controller) = 0;
};

struct ICoreWebView2NavigationCompletedEventHandler : IUnknown {
    static constexpr GUID iid = {0xd33a35bf, 0x1c49, 0x4f98, {0x93, 0xab, 0x00, 0x6e, 0x05, 0x33, 0xfe, 0x1c}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(IUnknown* sender, IUnknown* args) = 0;
};

struct ICoreWebView2ProcessFailedEventHandler : IUnknown {
    static constexpr GUID iid = {0x79e0aea4, 0x990b, 0x42d9, {0xaa, 0x1d, 0x0f, 0xcc, 0x2e, 0x5b, 0xc7, 0xf1}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(IUnknown* sender, IUnknown* args) = 0;
};

struct ICoreWebView2WebMessageReceivedEventHandler : IUnknown {
    static constexpr GUID iid = {0x57213f19, 0x00e6, 0x49fa, {0x8e, 0x07, 0x89, 0x8e, 0xa0, 0x1e, 0xcb, 0xd2}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(IUnknown* sender, IUnknown* args) = 0;
};

struct ICoreWebView2NewWindowRequestedEventHandler : IUnknown {
    static constexpr GUID iid = {0xd4c185fe, 0xc81c, 0x4989, {0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(IUnknown* sender, IUnknown* args) = 0;
};

struct ICoreWebView2PermissionRequestedEventHandler : IUnknown {
    static constexpr GUID iid = {0x15e1c6a3, 0xc72a, 0x4df3, {0x91, 0xd7, 0xd0, 0x97, 0xfb, 0xec, 0x6b, 0xfd}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(IUnknown* sender, IUnknown* args) = 0;
};

struct ICoreWebView2DevToolsProtocolEventReceivedEventHandler : IUnknown {
    static constexpr GUID iid = {0xe2fda4be, 0x5456, 0x406c, {0xa2, 0x61, 0x3d, 0x45, 0x21, 0x38, 0x36, 0x2c}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(IUnknown* sender, IUnknown* args) = 0;
};

struct ICoreWebView2CallDevToolsProtocolMethodCompletedHandler : IUnknown {
    static constexpr GUID iid = {0x5c4889f0, 0x5ef6, 0x4c5a, {0x95, 0x2c, 0xd8, 0xf1, 0xb9, 0x2d, 0x05, 0x74}};
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT error, LPCWSTR json) = 0;
};

struct ICompositor : IInspectable {
    static constexpr GUID iid = {0xb403ca50, 0x7f8c, 0x4e83, {0x98, 0x5f, 0xcc, 0x45, 0x06, 0x00, 0x36, 0xd8}};
    virtual void STDMETHODCALLTYPE unused_CreateColorKeyFrameAnimation() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateColorBrush() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateColorBrushWithColor() = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateContainerVisual(IInspectable** visual) = 0;
    virtual void STDMETHODCALLTYPE unused_CreateCubicBezierEasingFunction() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateEffectFactory() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateEffectFactoryWithProperties() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateExpressionAnimation() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateExpressionAnimationWithExpression() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateInsetClip() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateInsetClipWithInsets() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateLinearEasingFunction() = 0;
    virtual void STDMETHODCALLTYPE unused_CreatePropertySet() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateQuaternionKeyFrameAnimation() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateScalarKeyFrameAnimation() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateScopedBatch() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateSpriteVisual() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateSurfaceBrush() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateSurfaceBrushWithSurface() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateTargetForCurrentView() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateVector2KeyFrameAnimation() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateVector3KeyFrameAnimation() = 0;
    virtual void STDMETHODCALLTYPE unused_CreateVector4KeyFrameAnimation() = 0;
    virtual void STDMETHODCALLTYPE unused_GetCommitBatch() = 0;
};

struct IVisual : IInspectable {
    static constexpr GUID iid = {0x117e202d, 0xa859, 0x4c89, {0x87, 0x3b, 0xc2, 0xaa, 0x56, 0x67, 0x88, 0xe3}};
    virtual void STDMETHODCALLTYPE unused_AnchorPoint() = 0;
    virtual void STDMETHODCALLTYPE unused_SetAnchorPoint() = 0;
    virtual void STDMETHODCALLTYPE unused_BackfaceVisibility() = 0;
    virtual void STDMETHODCALLTYPE unused_SetBackfaceVisibility() = 0;
    virtual void STDMETHODCALLTYPE unused_BorderMode() = 0;
    virtual void STDMETHODCALLTYPE unused_SetBorderMode() = 0;
    virtual void STDMETHODCALLTYPE unused_CenterPoint() = 0;
    virtual void STDMETHODCALLTYPE unused_SetCenterPoint() = 0;
    virtual void STDMETHODCALLTYPE unused_Clip() = 0;
    virtual void STDMETHODCALLTYPE unused_SetClip() = 0;
    virtual void STDMETHODCALLTYPE unused_CompositeMode() = 0;
    virtual void STDMETHODCALLTYPE unused_SetCompositeMode() = 0;
    virtual void STDMETHODCALLTYPE unused_IsVisible() = 0;
    virtual void STDMETHODCALLTYPE unused_SetIsVisible() = 0;
    virtual void STDMETHODCALLTYPE unused_Offset() = 0;
    virtual void STDMETHODCALLTYPE unused_SetOffset() = 0;
    virtual void STDMETHODCALLTYPE unused_Opacity() = 0;
    virtual void STDMETHODCALLTYPE unused_SetOpacity() = 0;
    virtual void STDMETHODCALLTYPE unused_Orientation() = 0;
    virtual void STDMETHODCALLTYPE unused_SetOrientation() = 0;
    virtual void STDMETHODCALLTYPE unused_Parent() = 0;
    virtual void STDMETHODCALLTYPE unused_RotationAngle() = 0;
    virtual void STDMETHODCALLTYPE unused_SetRotationAngle() = 0;
    virtual void STDMETHODCALLTYPE unused_RotationAngleInDegrees() = 0;
    virtual void STDMETHODCALLTYPE unused_SetRotationAngleInDegrees() = 0;
    virtual void STDMETHODCALLTYPE unused_RotationAxis() = 0;
    virtual void STDMETHODCALLTYPE unused_SetRotationAxis() = 0;
    virtual void STDMETHODCALLTYPE unused_Scale() = 0;
    virtual void STDMETHODCALLTYPE unused_SetScale() = 0;
    virtual void STDMETHODCALLTYPE unused_Size() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetSize(Vector2 size) = 0;
    virtual void STDMETHODCALLTYPE unused_TransformMatrix() = 0;
    virtual void STDMETHODCALLTYPE unused_SetTransformMatrix() = 0;
};

struct ICompositorDesktopInterop : IUnknown {
    static constexpr GUID iid = {0x29e691fa, 0x4567, 0x4dca, {0xb3, 0x19, 0xd0, 0xf2, 0x07, 0xeb, 0x68, 0x07}};
    virtual HRESULT STDMETHODCALLTYPE CreateDesktopWindowTarget(HWND window, BOOL topmost, IInspectable** target) = 0;
    virtual void STDMETHODCALLTYPE unused_EnsureOnThread() = 0;
};

struct ICompositionTarget : IInspectable {
    static constexpr GUID iid = {0xa1bea8ba, 0xd726, 0x4663, {0x81, 0x29, 0x6b, 0x5e, 0x79, 0x27, 0xff, 0xa6}};
    virtual void STDMETHODCALLTYPE unused_Root() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetRoot(IUnknown* visual) = 0;
};

struct IGraphicsCaptureItemStatics : IInspectable {
    static constexpr GUID iid = {0xa87ebea5, 0x457c, 0x5788, {0xab, 0x47, 0x0c, 0xf1, 0xd3, 0x63, 0x7e, 0x74}};
    virtual HRESULT STDMETHODCALLTYPE CreateFromVisual(IUnknown* visual, IInspectable** item) = 0;
};

struct IGraphicsCaptureItem : IInspectable {
    static constexpr GUID iid = {0x79c3f95b, 0x31f7, 0x4ec2, {0xa4, 0x64, 0x63, 0x2e, 0xf5, 0xd3, 0x07, 0x60}};
    virtual void STDMETHODCALLTYPE unused_DisplayName() = 0;
    virtual HRESULT STDMETHODCALLTYPE Size(SizeInt32* size) = 0;
    virtual void STDMETHODCALLTYPE unused_Closed() = 0;
    virtual void STDMETHODCALLTYPE unused_RemoveClosed() = 0;
};

struct IDirect3D11CaptureFramePoolStatics2 : IInspectable {
    static constexpr GUID iid = {0x589b103f, 0x6bbc, 0x5df5, {0xa9, 0x91, 0x02, 0xe2, 0x8b, 0x3b, 0x66, 0xd5}};
    virtual HRESULT STDMETHODCALLTYPE CreateFreeThreaded(IUnknown* device, int format, int buffers, SizeInt32 size, IInspectable** pool) = 0;
};

struct IDirect3D11CaptureFramePool : IInspectable {
    static constexpr GUID iid = {0x24eb6d22, 0x1975, 0x422e, {0x82, 0xe7, 0x78, 0x0d, 0xbd, 0x8d, 0xdf, 0x24}};
    virtual void STDMETHODCALLTYPE unused_Recreate() = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetNextFrame(IInspectable** frame) = 0;
    virtual void STDMETHODCALLTYPE unused_FrameArrived() = 0;
    virtual void STDMETHODCALLTYPE unused_RemoveFrameArrived() = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCaptureSession(IUnknown* item, IInspectable** session) = 0;
    virtual void STDMETHODCALLTYPE unused_DispatcherQueue() = 0;
};

struct IDirect3D11CaptureFrame : IInspectable {
    static constexpr GUID iid = {0xfa50c623, 0x38da, 0x4b32, {0xac, 0xf3, 0xfa, 0x97, 0x34, 0xad, 0x80, 0x0e}};
    virtual HRESULT STDMETHODCALLTYPE Surface(IInspectable** surface) = 0;
    virtual void STDMETHODCALLTYPE unused_SystemRelativeTime() = 0;
    virtual HRESULT STDMETHODCALLTYPE ContentSize(SizeInt32* size) = 0;
};

struct IGraphicsCaptureSession : IInspectable {
    static constexpr GUID iid = {0x814e42a9, 0xf70f, 0x4ad7, {0x93, 0x9b, 0xfd, 0xdc, 0xc6, 0xeb, 0x88, 0x0d}};
    virtual HRESULT STDMETHODCALLTYPE StartCapture() = 0;
};

struct IGraphicsCaptureSession2 : IInspectable {
    static constexpr GUID iid = {0x2c39ae40, 0x7d2e, 0x5044, {0x80, 0x4e, 0x8b, 0x67, 0x99, 0xd4, 0xcf, 0x9e}};
    virtual void STDMETHODCALLTYPE unused_IsCursorCaptureEnabled() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIsCursorCaptureEnabled(boolean on) = 0;
};

struct IGraphicsCaptureSession3 : IInspectable {
    static constexpr GUID iid = {0xf2cdd966, 0x22ae, 0x5ea1, {0x95, 0x96, 0x3a, 0x28, 0x93, 0x44, 0xc3, 0xbe}};
    virtual void STDMETHODCALLTYPE unused_IsBorderRequired() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIsBorderRequired(boolean on) = 0;
};

struct IGraphicsCaptureSession5 : IInspectable {
    static constexpr GUID iid = {0x67c0ea62, 0x1f85, 0x5061, {0x92, 0x5a, 0x23, 0x9b, 0xe0, 0xac, 0x09, 0xcb}};
    virtual void STDMETHODCALLTYPE unused_MinUpdateInterval() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMinUpdateInterval(INT64 ticks) = 0;
};

struct IDirect3DDxgiInterfaceAccess : IUnknown {
    static constexpr GUID iid = {0xa9b3d012, 0x3df2, 0x4ee3, {0xb8, 0xd1, 0x86, 0x95, 0xf4, 0x57, 0xd3, 0xc1}};
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID iid, void** out) = 0;
};

struct IDirect3DDevice : IInspectable {
    static constexpr GUID iid = {0xa37624ab, 0x8d5f, 0x4650, {0x9d, 0x3e, 0x9e, 0xae, 0x3d, 0x9b, 0xc6, 0x70}};
    virtual void STDMETHODCALLTYPE unused_Trim() = 0;
};

struct IClosable : IInspectable {
    static constexpr GUID iid = {0x30d5a829, 0x7fa4, 0x4026, {0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e}};
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};

}  // namespace abi
