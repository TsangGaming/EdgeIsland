#include "../../src/notices.h"
#include "../../src/winrt.h"
#include <stdlib.h>
#ifdef __TINYC__
extern LONG WINAPI GetCurrentApplicationUserModelId(UINT *, LPWSTR);
#else
#include <appmodel.h>
#endif

typedef HRESULT (WINAPI *VectorAt)(WinrtObject *, UINT, WinrtObject **);
typedef HRESULT (WINAPI *WithString)(WinrtObject *, void *, WinrtObject **);
typedef HRESULT (WINAPI *WithKind)(WinrtObject *, int, WinrtObject **);
typedef HRESULT (WINAPI *NoticeSubscribe)(WinrtObject *, void *, long long *);
typedef HRESULT (WINAPI *NoticeUnsubscribe)(WinrtObject *, long long);

static const GUID statics = {0xff6123cf, 0x4386, 0x4aa3, {0xb7, 0x3d, 0xb8, 0x04, 0xe5, 0xb6, 0x3b, 0x23}};
static const GUID binding_statics = {0x79427bae, 0xa8b7, 0x4d58, {0x89, 0xea, 0x76, 0xa7, 0xb7, 0xbc, 0xcd, 0xed}};
static HANDLE stop_event, refresh_event, worker;
static WinrtObject *consent_op, *consent_info;
static HWND owner;
static int consent_initialized;

typedef struct NoticeListener NoticeListener;
typedef struct {
    HRESULT (WINAPI *query)(NoticeListener *, const GUID *, void **);
    ULONG (WINAPI *retain)(NoticeListener *);
    ULONG (WINAPI *release)(NoticeListener *);
    HRESULT (WINAPI *invoke)(NoticeListener *, WinrtObject *, WinrtObject *);
} NoticeListenerMethods;
struct NoticeListener {
    const NoticeListenerMethods *methods;
    LONG refs;
    HWND window;
};

static ULONG WINAPI retain_notice_listener(NoticeListener *sink)
{
    return InterlockedIncrement(&sink->refs);
}
static ULONG WINAPI release_notice_listener(NoticeListener *sink)
{
    ULONG count = InterlockedDecrement(&sink->refs);
    if (!count) { HeapFree(GetProcessHeap(), 0, sink); }
    return count;
}
static HRESULT WINAPI query_notice_listener(NoticeListener *sink, const GUID *id, void **out)
{
    static const GUID unknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
    static const GUID agile = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
    /* TypedEventHandler<UserNotificationListener, UserNotificationChangedEventArgs>. */
    static const GUID changed = {0x131cebd4, 0x37f8, 0x5675, {0xbe, 0x90, 0x74, 0x3b, 0xed, 0x0c, 0x56, 0x0c}};
    if (!out) { return E_POINTER; }
    *out = NULL;
    if (memcmp(id, &unknown, sizeof *id) && memcmp(id, &agile, sizeof *id) &&
            memcmp(id, &changed, sizeof *id)) { return E_NOINTERFACE; }
    retain_notice_listener(sink);
    *out = sink;
    return S_OK;
}
static HRESULT WINAPI on_notice_changed(NoticeListener *sink, WinrtObject *sender, WinrtObject *args)
{
    (void)sender;
    (void)args;
    PostMessageW(sink->window, MSG_NOTICE_CHANGED, 0, 0);
    return S_OK;
}
static int watch_notices(WinrtObject *listener, long long *token)
{
    static const NoticeListenerMethods methods = {query_notice_listener, retain_notice_listener,
                                                  release_notice_listener, on_notice_changed};
    NoticeListener *sink = HeapAlloc(GetProcessHeap(), 0, sizeof *sink);
    HRESULT hr;
    if (!sink) { return 0; }
    *sink = (NoticeListener){&methods, 1, owner};
    hr = ((NoticeSubscribe)listener->vt[8])(listener, sink, token);
    release_notice_listener(sink);
    return SUCCEEDED(hr);
}

static WinrtObject *notification_listener(void)
{
    WinrtObject *factory = winrt_factory(L"Windows.UI.Notifications.Management.UserNotificationListener", &statics);
    WinrtObject *listener = NULL;
    if (factory) { WINRT_GET(factory, 6, &listener); }
    winrt_drop(factory);
    return listener;
}

static void read_text(WinrtObject *source, int slot, wchar_t *out, int capacity)
{
    void *value = NULL;
    if (source && SUCCEEDED(WINRT_GET(source, slot, &value)) && value) {
        copy_text(out, capacity, WindowsGetStringRawBuffer(value, NULL));
        WindowsDeleteString(value);
    }
}

static WinrtObject *notice_binding(WinrtObject *visual, void *generic)
{
    WinrtObject *binding = NULL, *list = NULL;
    if (generic) { ((WithString)visual->vt[9])(visual, generic, &binding); }
    if (!binding && SUCCEEDED(WINRT_GET(visual, 8, &list)) && list) {
        ((VectorAt)list->vt[6])(list, 0, &binding);
    }
    winrt_drop(list);
    return binding;
}

static void read_notice(WinrtObject *source, void *generic, const wchar_t *own_aumid, Notice *out)
{
    WinrtObject *app = NULL, *display = NULL, *notice = NULL, *visual = NULL, *binding = NULL, *texts = NULL;
    UINT count = 0, i;
    wchar_t app_id[192] = {0};
    WINRT_GET(source, 8, &out->id);
    WINRT_GET(source, 9, &out->time);
    if (SUCCEEDED(WINRT_GET(source, 7, &app)) && app) {
        read_text(app, 7, app_id, COUNT(app_id));
        if (*own_aumid && !lstrcmpiW(app_id, own_aumid)) { out->kind = -1; goto done; }
        if (SUCCEEDED(WINRT_GET(app, 8, &display))) { read_text(display, 6, out->app, COUNT(out->app)); }
        if (!out->app[0]) { copy_text(out->app, COUNT(out->app), app_id); }
    }
    if (SUCCEEDED(WINRT_GET(source, 6, &notice)) && notice &&
        SUCCEEDED(WINRT_GET(notice, 8, &visual)) && visual && (binding = notice_binding(visual, generic)) &&
        SUCCEEDED(WINRT_GET(binding, 11, &texts)) && texts) {
        WINRT_GET(texts, 7, &count);
        for (i = 0; i < count; i++) {
            WinrtObject *item = NULL;
            int used = lstrlenW(out->body), has_title = out->title[0] != 0;
            if (has_title && used >= COUNT(out->body) - 3) { break; }
            if (SUCCEEDED(((VectorAt)texts->vt[6])(texts, i, &item)) && item) {
                if (!has_title) { read_text(item, 6, out->title, COUNT(out->title)); }
                else {
                    if (used) { out->body[used++] = L'\n'; }
                    read_text(item, 6, out->body + used, COUNT(out->body) - used);
                    if (!out->body[used] && used) { out->body[used - 1] = 0; }
                }
            }
            winrt_drop(item);
        }
    }
done:
    winrt_drop(texts);
    winrt_drop(binding);
    winrt_drop(visual);
    winrt_drop(notice);
    winrt_drop(display);
    winrt_drop(app);
}

static int by_time(const void *va, const void *vb)
{
    const Notice *a = va, *b = vb;
    if (a->time != b->time) { return a->time > b->time ? -1 : 1; }
    return a->id == b->id ? 0 : a->id > b->id ? -1 : 1;
}

static void refresh_notices(WinrtObject *listener, void *generic, const wchar_t *aumid)
{
    WinrtObject *op = NULL, *list = NULL;
    NoticeBatch *batch;
    UINT size = 0, i;
    int access = 0, status = NOTICES_UNAVAILABLE;
    if (listener && SUCCEEDED(WINRT_GET(listener, 7, &access))) {
        if (access == 1 && SUCCEEDED(((WithKind)listener->vt[10])(listener, 1 /* Toast */, &op)) &&
            winrt_wait(op, 3500, stop_event, &list) && list && SUCCEEDED(WINRT_GET(list, 7, &size))) {
            status = NOTICES_ALLOWED;
        } else if (access == 2) { status = NOTICES_DENIED; }
        else if (access == 0) { status = NOTICES_OFF; }
    }
    if (size > 0x7fffffffu) { status = NOTICES_UNAVAILABLE; size = 0; }
    batch = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                      sizeof *batch + (size > 1 ? (size - 1) * sizeof(Notice) : 0));
    if (batch) {
        batch->status = status;
        for (i = 0; i < size && WaitForSingleObject(stop_event, 0) == WAIT_TIMEOUT; i++) {
            WinrtObject *item = NULL;
            if (SUCCEEDED(((VectorAt)list->vt[6])(list, i, &item)) && item) {
                Notice *out = &batch->items[batch->count];
                read_notice(item, generic, aumid, out);
                if (out->kind == NOTICE_WINDOWS) { batch->count++; }
                else { ZeroMemory(out, sizeof *out); }
            }
            winrt_drop(item);
        }
        if (batch->count > 1) { qsort(batch->items, batch->count, sizeof(Notice), by_time); }
        if (WaitForSingleObject(stop_event, 0) != WAIT_TIMEOUT ||
            !PostMessageW(owner, MSG_NOTICES, 0, (LPARAM)batch)) {
            HeapFree(GetProcessHeap(), 0, batch);
        }
    }
    winrt_drop(list);
}

static DWORD WINAPI notice_worker(void *unused)
{
    static const wchar_t template[] = L"ToastGeneric";
    HANDLE events[2] = {stop_event, refresh_event};
    WinrtObject *listener = NULL;
    void *generic = NULL;
    wchar_t own_aumid[192] = {0};
    UINT size = COUNT(own_aumid);
    int watched = 0;
    long long token = 0;
    HRESULT apartment = RoInitialize(1);
    (void)unused;
    if (SUCCEEDED(apartment)) {
        WinrtObject *bindings = winrt_factory(L"Windows.UI.Notifications.KnownNotificationBindings", &binding_statics);
        if (bindings) { WINRT_GET(bindings, 6, &generic); }
        winrt_drop(bindings);
        if (!generic) { WindowsCreateString(template, COUNT(template) - 1, &generic); }
        if (GetCurrentApplicationUserModelId(&size, own_aumid) != ERROR_SUCCESS) { own_aumid[0] = 0; }
    }
    for (;;) {
        int access = 0;
        DWORD wait = WaitForMultipleObjects(2, events, FALSE, watched ? 8000 : 4000);
        if (wait != WAIT_TIMEOUT && wait != WAIT_OBJECT_0 + 1) { break; }
        if (!listener && SUCCEEDED(apartment)) { listener = notification_listener(); }
        if (listener && !watched && SUCCEEDED(WINRT_GET(listener, 7, &access)) && access == 1) {
            watched = watch_notices(listener, &token);
        }
        refresh_notices(listener, generic, own_aumid);
    }
    if (watched) { ((NoticeUnsubscribe)listener->vt[9])(listener, token); }
    winrt_drop(listener);
    if (generic) { WindowsDeleteString(generic); }
    if (SUCCEEDED(apartment)) { RoUninitialize(); }
    return 0;
}

static void clear_consent(void)
{
    winrt_drop(consent_info);
    winrt_drop(consent_op);
    consent_info = consent_op = NULL;
    if (consent_initialized) { RoUninitialize(); consent_initialized = 0; }
}

int windows_notices_ask(void)
{
    WinrtObject *listener;
    if (consent_op) { return 1; }
    if (FAILED(RoInitialize(0))) { return 0; }
    consent_initialized = 1;
    listener = notification_listener();
    if (listener && SUCCEEDED(WINRT_GET(listener, 6, &consent_op))) {
        consent_info = winrt_async_info(consent_op);
    }
    winrt_drop(listener);
    if (consent_info) { return 1; }
    clear_consent();
    return 0;
}

int windows_notices_consent(void)
{
    int status = 0, access = -1;
    if (!consent_info) { return NOTICES_UNAVAILABLE; }
    if (SUCCEEDED(WINRT_GET(consent_info, 7, &status))) {
        if (!status) { return NOTICES_PENDING; }
        if (status == 1) { WINRT_GET(consent_op, 8, &access); }
    }
    clear_consent();
    return access == 1 ? NOTICES_ALLOWED : access == 2 ? NOTICES_DENIED :
           access == 0 ? NOTICES_OFF : NOTICES_UNAVAILABLE;
}

int windows_notices_start(HWND window)
{
    if (worker) { return 1; }
    owner = window;
    stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    refresh_event = CreateEventW(NULL, FALSE, TRUE, NULL);
    if (stop_event && refresh_event) { worker = CreateThread(NULL, 0, notice_worker, NULL, 0, NULL); }
    if (worker) { return 1; }
    windows_notices_stop();
    return 0;
}

void windows_notices_refresh(void)
{
    if (refresh_event) { SetEvent(refresh_event); }
}

void windows_notices_stop(void)
{
    MSG message;
    if (consent_info) { ((WinrtCall)consent_info->vt[9])(consent_info); }
    clear_consent();
    if (worker) {
        SetEvent(stop_event);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
    }
    if (stop_event) { CloseHandle(stop_event); }
    if (refresh_event) { CloseHandle(refresh_event); }
    worker = stop_event = refresh_event = NULL;
    while (owner && PeekMessageW(&message, owner, MSG_NOTICES, MSG_NOTICES, PM_REMOVE)) {
        HeapFree(GetProcessHeap(), 0, (void *)message.lParam);
    }
    while (owner && PeekMessageW(&message, owner, MSG_NOTICE_CHANGED, MSG_NOTICE_CHANGED, PM_REMOVE)) {}
}
