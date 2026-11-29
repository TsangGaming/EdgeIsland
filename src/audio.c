#include "audio.h"
/* Core Audio controls the output endpoint and identifies the selected player's audio session. */
typedef struct AudioObj {
    void **v;
} AudioObj;
typedef struct Callback {
    void **v;
    const GUID *iid;
    LONG refs;
} Callback;
typedef struct {
    GUID context;
    BOOL muted;
    float level;
    UINT channels;
    float channel[1];
} VolumeNotice;
typedef struct {
    GUID fmtid;
    DWORD pid;
} PropertyKey;
#ifdef __TINYC__
extern HRESULT WINAPI CoInitializeEx(void *, DWORD);
extern void WINAPI CoUninitialize(void);
extern HRESULT WINAPI CoCreateInstance(const GUID *, void *, DWORD, const GUID *, void **);
extern LONG WINAPI GetApplicationUserModelId(HANDLE, UINT *, wchar_t *);
extern BOOL WINAPI QueryFullProcessImageNameW(HANDLE, DWORD, LPWSTR, PDWORD);
#else
#include <objbase.h>
#include <appmodel.h>
#endif
static const GUID enumerator_class = {0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
static const GUID enumerator_iid = {0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
static const GUID endpoint_iid = {0x5cdf2c82, 0x841e, 0x4546, {0x97, 0x22, 0x0c, 0xf7, 0x40, 0x78, 0x22, 0x9a}};
static const GUID callback_iid = {0x657804fa, 0xd6ad, 0x4496, {0x8a, 0x60, 0x35, 0x27, 0x52, 0xaf, 0x4f, 0x89}};
static const GUID device_cb_iid = {0x7991eec9, 0x7e89, 0x4d85, {0x83, 0x90, 0x6c, 0x70, 0x3c, 0xec, 0x60, 0xc0}};
static const GUID unk_iid = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID edge_context = {0x904362dd, 0x2135, 0x4c20, {0x99, 0x27, 0x58, 0x84, 0x06, 0x1e, 0x8e, 0x73}};
static const GUID session_manager_iid = {0x77aa99a0, 0x1bd6, 0x484f, {0x8b, 0xc7, 0x2c, 0x65, 0x4c, 0x9a, 0x9b, 0x6f}};
static const GUID session_control_iid = {0xbfb7ff88, 0x7239, 0x4fc9, {0x8f, 0xa2, 0x07, 0xc9, 0x50, 0xbe, 0x9c, 0x6d}};
static const GUID simple_volume_iid = {0x87ce5498, 0x68d6, 0x44e5, {0x92, 0x15, 0x6d, 0xa4, 0x7e, 0xf8, 0x83, 0xd8}};
static AudioObj *devices, *volume;
static AudioObj *mixer_devices, *mixer_control, *mixer_volume;
static HWND window;
static int initialized, watch_device, watch_volume;
static HRESULT WINAPI query(Callback *cb, const GUID *id, void **out)
{
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (memcmp(id, &unk_iid, sizeof *id) && memcmp(id, cb->iid, sizeof *id)) {
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&cb->refs);
    *out = cb;
    return S_OK;
}
static ULONG WINAPI retain(Callback *cb)
{
    return InterlockedIncrement(&cb->refs);
}
static ULONG WINAPI release(Callback *cb)
{
    return InterlockedDecrement(&cb->refs);
}
static HRESULT WINAPI changed(Callback *cb, VolumeNotice *v)
{
    (void)cb;
    if (v && memcmp(&v->context, &edge_context, sizeof(GUID))) {
        PostMessageW(window, MSG_VOLUME, (WPARAM)bounded((int)(v->level * 100 + 0.5f), 0, 100), (LPARAM)!!v->muted);
    }
    return S_OK;
}
static HRESULT WINAPI state_changed(Callback *cb, const wchar_t *id, DWORD state)
{
    (void)cb;
    (void)id;
    (void)state;
    return S_OK;
}
static HRESULT WINAPI device_event(Callback *cb, const wchar_t *id)
{
    (void)cb;
    (void)id;
    return S_OK;
}
static HRESULT WINAPI default_changed(Callback *cb, int flow, int role, const wchar_t *id)
{
    (void)cb;
    (void)id;
    if (flow == 0 && role == 1) {
        PostMessageW(window, MSG_REBIND_AUDIO, 0, 0);
    }
    return S_OK;
}
static HRESULT WINAPI property_changed(Callback *cb, const wchar_t *id, PropertyKey key)
{
    (void)cb;
    (void)id;
    (void)key;
    return S_OK;
}
static void *volume_table[] = {(void *)query, (void *)retain, (void *)release, (void *)changed};
static void *device_table[] = {(void *)query, (void *)retain, (void *)release, (void *)state_changed, (void *)device_event, (void *)device_event, (void *)default_changed, (void *)property_changed};
static Callback volume_cb = {volume_table, &callback_iid, 1}, device_cb = {device_table, &device_cb_iid, 1};
typedef HRESULT(WINAPI *Watch)(AudioObj *, Callback *);
typedef HRESULT(WINAPI *DefaultEndpoint)(AudioObj *, int, int, AudioObj **);
typedef HRESULT(WINAPI *Activate)(AudioObj *, const GUID *, DWORD, void *, AudioObj **);
typedef ULONG(WINAPI *FreeObject)(AudioObj *);
typedef HRESULT(WINAPI *AudioGet)(AudioObj *, void *);
typedef HRESULT(WINAPI *AudioQuery)(AudioObj *, const GUID *, void **);
typedef HRESULT(WINAPI *SessionAt)(AudioObj *, int, AudioObj **);
typedef HRESULT(WINAPI *SetScalar)(AudioObj *, float, const GUID *);
typedef HRESULT(WINAPI *SetMute)(AudioObj *, BOOL, const GUID *);
#define AUDIO_GET(o, slot, value) (((AudioGet)(o)->v[slot])((o), (value)))
#define AUDIO_QUERY(o, iid, result) (((AudioQuery)(o)->v[0])((o), (iid), (void **)(result)))
static void drop_audio(AudioObj *o)
{
    if (o) {
        ((FreeObject)o->v[2])(o);
    }
}
static void unbind(void)
{
    if (watch_volume) {
        ((Watch)volume->v[4])(volume, &volume_cb);
    }
    watch_volume = 0;
    drop_audio(volume);
    volume = NULL;
}
void audio_rebind(void)
{
    AudioObj *device = NULL;
    unbind();
    if (!devices) {
        return;
    }
    if (SUCCEEDED(((DefaultEndpoint)devices->v[4])(devices, 0, 1, &device)) && device) {
        if (SUCCEEDED(((Activate)device->v[3])(device, &endpoint_iid, 23, NULL, &volume)) && volume) {
            watch_volume = SUCCEEDED(((Watch)volume->v[3])(volume, &volume_cb));
        }
        drop_audio(device);
    }
}
void audio_start(HWND w)
{
    window = w;
    initialized = SUCCEEDED(CoInitializeEx(NULL, 2));
    if (!initialized) {
        return;
    }
    if (SUCCEEDED(CoCreateInstance(&enumerator_class, NULL, 1, &enumerator_iid, (void * *)&devices)) && devices) {
        watch_device = SUCCEEDED(((Watch)devices->v[6])(devices, &device_cb));
        audio_rebind();
    }
}
void audio_stop(void)
{
    unbind();
    if (watch_device) {
        ((Watch)devices->v[7])(devices, &device_cb);
    }
    drop_audio(devices);
    devices = NULL;
    if (initialized) {
        CoUninitialize();
    }
}

static void read_level(AudioObj *object, int mixer, AudioLevel *level)
{
    float scalar = 0;
    BOOL muted = FALSE;
    ZeroMemory(level, sizeof *level);
    if (object && SUCCEEDED(AUDIO_GET(object, mixer ? 4 : 9, &scalar)) &&
            SUCCEEDED(AUDIO_GET(object, mixer ? 6 : 15, &muted))) {
        level->available = 1;
        level->percent = bounded((int)(scalar * 100 + 0.5f), 0, 100);
        level->muted = !!muted;
    }
}

static void write_level(AudioObj *object, int mixer, int value, int mute_action, AudioLevel *level)
{
    if (object) {
        SetMute set_mute = (SetMute)object->v[mixer ? 5 : 14];
        if (mute_action) {
            set_mute(object, !!value, &edge_context);
        } else {
            SetScalar set_scalar = (SetScalar)object->v[mixer ? 3 : 7];
            BOOL muted = FALSE;
            if (SUCCEEDED(set_scalar(object, bounded(value, 0, 100) / 100.0f, &edge_context)) &&
                    value > 0 && SUCCEEDED(AUDIO_GET(object, mixer ? 6 : 15, &muted)) && muted) {
                set_mute(object, FALSE, &edge_context);
            }
        }
    }
    read_level(object, mixer, level);
}

void audio_read(AudioLevel *level)
{
    read_level(volume, 0, level);
}

void audio_set(int value, int mute_action, AudioLevel *level)
{
    write_level(volume, 0, value, mute_action, level);
}

static int process_matches(DWORD pid, const wchar_t *source)
{
    wchar_t text[1024];
    UINT length = COUNT(text);
    HANDLE process = OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, FALSE, pid);
    int match = 0;
    if (!process) { return 0; }
    if (GetApplicationUserModelId(process, &length, text) == ERROR_SUCCESS) {
        match = !lstrcmpiW(text, source);
    } else {
        const wchar_t *executable = source;
        DWORD image_length = COUNT(text);
        if (!lstrcmpiW(source, L"Chrome")) { executable = L"chrome.exe"; }
        if (!lstrcmpiW(source, L"MSEdge")) { executable = L"msedge.exe"; }
        if (!lstrcmpiW(source, L"Mozilla.Firefox")) { executable = L"firefox.exe"; }
        if (QueryFullProcessImageNameW(process, 0, text, &image_length)) {
            const wchar_t *name = wcsrchr(text, L'\\');
            match = !lstrcmpiW(name ? name + 1 : text, executable);
        }
    }
    CloseHandle(process);
    return match;
}

static AudioObj *find_session(AudioObj *sessions, const wchar_t *source)
{
    AudioObj *best = NULL;
    int count = 0, i, best_state = -1, matches = 0;
    AUDIO_GET(sessions, 3, &count);
    for (i = 0; i < count; ++i) {
        AudioObj *control = NULL, *detail = NULL;
        DWORD pid = 0;
        int state = 2; /* AudioSessionStateExpired */
        if (SUCCEEDED(((SessionAt)sessions->v[4])(sessions, i, &control)) && control &&
                SUCCEEDED(AUDIO_GET(control, 3, &state)) && state <= 1 && state >= best_state &&
                SUCCEEDED(AUDIO_QUERY(control, &session_control_iid, &detail)) && detail &&
                AUDIO_GET(detail, 14, &pid) == S_OK && pid && process_matches(pid, source)) {
            if (state > best_state) {
                drop_audio(best);
                best = control;
                control = NULL;
                best_state = state;
                matches = 0;
            }
            ++matches;
        }
        drop_audio(detail);
        drop_audio(control);
    }
    if (matches == 1) { return best; }
    drop_audio(best);
    return NULL;
}

static void mixer_unbind(void)
{
    drop_audio(mixer_volume);
    drop_audio(mixer_control);
    mixer_volume = mixer_control = NULL;
}

void audio_mixer_read(const wchar_t *source, AudioLevel *level)
{
    AudioObj *device = NULL, *manager = NULL, *sessions = NULL;
    mixer_unbind();
    if (*source) {
        if (!mixer_devices) {
            CoCreateInstance(&enumerator_class, NULL, 1, &enumerator_iid, (void **)&mixer_devices);
        }
        if (mixer_devices && SUCCEEDED(((DefaultEndpoint)mixer_devices->v[4])(mixer_devices, 0, 1, &device)) &&
                device && SUCCEEDED(((Activate)device->v[3])(device, &session_manager_iid, 23, NULL, &manager)) &&
                manager && SUCCEEDED(AUDIO_GET(manager, 5, &sessions)) && sessions) {
            mixer_control = find_session(sessions, source);
            if (mixer_control) { AUDIO_QUERY(mixer_control, &simple_volume_iid, &mixer_volume); }
        }
    }
    drop_audio(sessions);
    drop_audio(manager);
    drop_audio(device);
    read_level(mixer_volume, 1, level);
}

void audio_mixer_set(int value, int mute_action, AudioLevel *level)
{
    int state = 2;
    if (mixer_control && (FAILED(AUDIO_GET(mixer_control, 3, &state)) || state == 2)) {
        mixer_unbind();
    }
    write_level(mixer_volume, 1, value, mute_action, level);
}

void audio_mixer_close(void)
{
    mixer_unbind();
    drop_audio(mixer_devices);
    mixer_devices = NULL;
}
