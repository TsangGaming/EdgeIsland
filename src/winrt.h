#ifndef EDGE_WINRT_H
#define EDGE_WINRT_H
#include "platform.h"

/* The Windows SDK ABI for IInspectable-based interfaces and IAsyncOperation. */
typedef struct WinrtObject { void **vt; } WinrtObject;
typedef HRESULT (WINAPI *WinrtGet)(WinrtObject *, void *);
typedef HRESULT (WINAPI *WinrtCall)(WinrtObject *);
typedef ULONG (WINAPI *WinrtRelease)(WinrtObject *);
typedef HRESULT (WINAPI *WinrtQuery)(WinrtObject *, const GUID *, void **);
#define WINRT_GET(o, slot, out) (((WinrtGet)(o)->vt[slot])((o), (void *)(out)))
#define WINRT_QI(o, iid, out) (((WinrtQuery)(o)->vt[0])((o), (iid), (void **)(out)))

extern HRESULT WINAPI RoInitialize(int);
extern void WINAPI RoUninitialize(void);
extern HRESULT WINAPI WindowsCreateString(const wchar_t *, UINT, void **);
extern HRESULT WINAPI WindowsDeleteString(void *);
extern const wchar_t *WINAPI WindowsGetStringRawBuffer(void *, UINT *);
extern HRESULT WINAPI RoGetActivationFactory(void *, const GUID *, void **);

static inline void winrt_drop(WinrtObject *object)
{
    if (object) { ((WinrtRelease)object->vt[2])(object); }
}

static inline WinrtObject *winrt_factory(const wchar_t *name, const GUID *id)
{
    WinrtObject *factory = NULL;
    void *class_name = NULL;
    if (SUCCEEDED(WindowsCreateString(name, lstrlenW(name), &class_name))) {
        RoGetActivationFactory(class_name, id, (void **)&factory);
        WindowsDeleteString(class_name);
    }
    return factory;
}

static inline WinrtObject *winrt_async_info(WinrtObject *op)
{
    static const GUID id = {0x00000036, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
    WinrtObject *info = NULL;
    if (op) { WINRT_QI(op, &id, &info); }
    return info;
}

static inline int winrt_wait(WinrtObject *op, unsigned milliseconds, HANDLE stop, void *out)
{
    WinrtObject *info = winrt_async_info(op);
    unsigned long long deadline = GetTickCount64() + milliseconds;
    int status = 0, ok = 0;
    if (info) {
        while (SUCCEEDED(WINRT_GET(info, 7, &status)) && status == 0 && GetTickCount64() < deadline) {
            if (stop) {
                if (WaitForSingleObject(stop, 25) != WAIT_TIMEOUT) { break; }
            } else { Sleep(25); }
        }
        if (status == 1) { ok = SUCCEEDED(WINRT_GET(op, 8, out)); }
        else if (status == 0) { ((WinrtCall)info->vt[9])(info); }
    }
    winrt_drop(info);
    winrt_drop(op);
    return ok;
}
#endif
