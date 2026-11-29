#include "../../src/winrt.h"
#include "../../src/startup.h"

typedef HRESULT (WINAPI *StartupGet)(WinrtObject *, void *task_id, WinrtObject **);
typedef struct { HWND window; int toggle; } StartupRequest;
enum { STARTUP_DISABLED = 0, STARTUP_ENABLED = 2, STARTUP_POLICY_ENABLED = 4 };

static DWORD WINAPI startup_worker(void *arg)
{
    static const GUID statics = {0xee5b60bd, 0xa148, 0x41a7, {0xb2, 0x6e, 0xe8, 0xb8, 0x8a, 0x1e, 0x62, 0xf8}};
    static const wchar_t task_id[] = L"EdgeIslandStartup";
    StartupRequest request = *(StartupRequest *)arg;
    WinrtObject *factory = NULL, *op = NULL, *task = NULL;
    void *id = NULL;
    int state = -1, sent = 0, success = 0;
    HRESULT apartment;
    HeapFree(GetProcessHeap(), 0, arg);
    apartment = RoInitialize(1);
    if (SUCCEEDED(apartment)) {
        factory = winrt_factory(L"Windows.ApplicationModel.StartupTask", &statics);
        if (factory && SUCCEEDED(WindowsCreateString(task_id, COUNT(task_id) - 1, &id)) &&
            SUCCEEDED(((StartupGet)factory->vt[7])(factory, id, &op)) && winrt_wait(op, 5000, NULL, &task) &&
            task && SUCCEEDED(WINRT_GET(task, 8, &state))) {
            if (!request.toggle) {
                success = 1;
            } else if (state == STARTUP_ENABLED && SUCCEEDED(((WinrtCall)task->vt[7])(task)) &&
                       SUCCEEDED(WINRT_GET(task, 8, &state))) {
                success = state != STARTUP_ENABLED && state != STARTUP_POLICY_ENABLED;
            } else if (state == STARTUP_DISABLED && SUCCEEDED(WINRT_GET(task, 6, &op)) &&
                       winrt_wait(op, 5000, NULL, &state)) {
                success = state == STARTUP_ENABLED || state == STARTUP_POLICY_ENABLED;
            }
            sent = state == STARTUP_ENABLED || state == STARTUP_POLICY_ENABLED ? 2 : 1;
        }
        winrt_drop(task);
        winrt_drop(factory);
        if (id) { WindowsDeleteString(id); }
        RoUninitialize();
    }
    PostMessageW(request.window, EDGE_STORE_STARTUP_RESULT, sent, success);
    return 0;
}

int startup_store_begin(HWND window, int toggle)
{
    StartupRequest *request = HeapAlloc(GetProcessHeap(), 0, sizeof *request);
    HANDLE thread;
    if (!request) { return 0; }
    request->window = window;
    request->toggle = toggle;
    thread = CreateThread(NULL, 0, startup_worker, request, 0, NULL);
    if (!thread) {
        HeapFree(GetProcessHeap(), 0, request);
        return 0;
    }
    CloseHandle(thread);
    return 1;
}
