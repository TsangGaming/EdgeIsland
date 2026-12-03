#include "island.h"
#include "audio.h"
#include "disk.h"
#include "startup.h"
#include "clock.h"
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef PROCESS_QUERY_LIMITED_INFORMATION
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000
#endif
extern BOOL WINAPI QueryFullProcessImageNameW(HANDLE, DWORD, LPWSTR, PDWORD);
extern HRESULT WINAPI GetDpiForMonitor(HMONITOR, int, UINT *, UINT *);
typedef struct {
    UINT version;
    void *callback;
    BOOL suppress_thread, suppress_codecs;
} GdiStart;
extern int WINAPI GdiplusStartup(ULONG_PTR *, const GdiStart *, void *);
extern void WINAPI GdiplusShutdown(ULONG_PTR);
#define TIMER_MAIN 10
#define TIMER_FULLSCREEN 17
#define FULLSCREEN_CONFIRM_MS 350
#define TIMER_MOTION 11
#define TIMER_WAVE 12
#define TIMER_DRAG 13
#define TIMER_NOTICE_ACCESS 14
#define TIMER_VOLUME 15
#define TIMER_COMPACT_FADE 16
#define HIDDEN_CHECK_MS 1000
#define COMPACT_FADE_MS 180
#define MOTION_MIN_MS 100
#define PANEL_OPEN_MS 340
#define PANEL_CLOSE_MS 320
#define VOLUME_DISPLAY_MS 2400
#define TRAY_MSG (WM_APP+1)
#define SHOW_MSG (WM_APP+3)
#define FOREGROUND_MSG (WM_APP+4)
#define RENDER_MSG (WM_APP+9)
#define REPAIR_WINDOW_MSG (WM_APP+23)
#define SETTINGS_VERSION 2
#define TR(en, zh) ui_text(island.language, en, zh)
Island island;
typedef struct {
    DWORD version, locked, eco, hide_full, sound, edge, fraction, minutes, state, seconds;
    unsigned long long deadline;
    wchar_t device[32];
    DWORD duration, alarm_minute, alarm_daily;
    unsigned long long alarm_due;
} Preferences;
typedef struct {
    DWORD duration, state, remaining;
    unsigned long long deadline;
} FocusPreferences;
#define LEGACY_SETTINGS_SIZE offsetof(Preferences, duration)
typedef struct {
    MONITORINFO base;
    wchar_t szDevice[32];
} DisplayInfo;
typedef char MonitorLayoutCheck[sizeof(DisplayInfo) == sizeof(MONITORINFOEXW) ? 1 : -1];
typedef struct {
    HMONITOR handle;
    DisplayInfo info;
} Screen;
static Screen displays[32];
static int display_count, screen_id, area_ready, tracking, gesture, down_id, moving, prevent_hide, menu_active;
static int shaped_compact;
static CompactLayout shaped_layout;
static int layered = 1, render_queued, render_full, resync_after_render;
static int pointer_inside, pointer_on_widget, pointer_tracked, hover_opening, hover_closing;
static int drag_edge, drag_alt, pull_distance, wheel_delta, wave_period, motion_duration;
static Box pending_frame;
static unsigned long long last_drag_paint;
static int drag_frame_pending;
static unsigned long long motion_start, last_media, last_stats, last_power;
static unsigned long long fade_start, last_slider_write, volume_deadline;
static unsigned long long last_clock_minute;
static int last_period, tray_ready, media_started;
static Hit slider_hit;
static int slider_uses_mixer, slider_sent, mixer_visible, mixer_pending;
static unsigned slider_session, mixer_serial;
static DWORD last_fg_pid;
static HWND fullscreen_candidate;
static unsigned long long fullscreen_candidate_since;
static Box motion_from, motion_to, down_frame;
static POINT down_cursor;
static NOTIFYICONDATAW tray;
static HWINEVENTHOOK fg_hook;
static UINT taskbar_created;
static unsigned long long old_i, old_k, old_u;
static int have_times;
static ULONG_PTR gdip;

static void read_choice(HKEY key, const wchar_t *name, DWORD maximum, int *setting)
{
    DWORD value, type, bytes = sizeof value;
    if (RegQueryValueExW(key, name, NULL, &type, (BYTE *)&value, &bytes) == ERROR_SUCCESS &&
        type == REG_DWORD && bytes == sizeof value && value <= maximum) {
        *setting = (int)value;
    }
}
static void read_switch(HKEY key, const wchar_t *name, int *setting)
{
    read_choice(key, name, 1, setting);
}
static void load_settings(void)
{
    HKEY key;
    Preferences p;
    FocusPreferences focus;
    DWORD bytes = sizeof p, type = 0;
    island.locked = island.eco = island.hide_full = island.sound = island.first = 1;
    island.music_clock = island.hover_expand = 1;
#ifdef EDGE_STORE_MSIX
    island.startup = 0; /* Refresh asynchronously after creating the window. */
#else
    island.startup = startup_registered();
#endif
    island.anchor.edge = TOP;
    island.anchor.fraction = 5000;
    island.alarm_minute = 7 * 60;
    timer_select(&island.timer, 25);
    timer_select(&island.focus_timer, 25);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, APP_KEY, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return;
    }
    if (RegQueryValueExW(key, L"Settings", NULL, &type, (BYTE *)&p, &bytes) == ERROR_SUCCESS && type == REG_BINARY &&
        ((bytes == LEGACY_SETTINGS_SIZE && p.version == 1) || (bytes == sizeof p && p.version == SETTINGS_VERSION))) {
        int duration = p.version == 1 ? bounded(p.minutes, 1, 180) * 60 : bounded(p.duration, 1, TIMER_MAX_SECONDS);
        island.first = 0;
        island.locked = !!p.locked;
        island.eco = !!p.eco;
        island.hide_full = !!p.hide_full;
        island.sound = !!p.sound;
        island.anchor.edge = bounded(p.edge, TOP, LEFT_EDGE);
        island.anchor.fraction = bounded(p.fraction, 0, 10000);
        p.device[31] = 0;
        copy_text(island.device, COUNT(island.device), p.device);
        timer_set_duration(&island.timer, duration);
        island.timer.state = bounded(p.state, READY, FINISHED);
        island.timer.remaining = bounded(p.seconds, 0, duration);
        island.timer.deadline = p.deadline;
        if (p.version == SETTINGS_VERSION) {
            island.alarm_minute = bounded(p.alarm_minute, 0, 1439);
            island.alarm_daily = !!p.alarm_daily;
            island.alarm_due = p.alarm_due;
        }
    }
    bytes = sizeof focus;
    if (RegQueryValueExW(key, L"FocusSession", NULL, &type, (BYTE *)&focus, &bytes) == ERROR_SUCCESS &&
            type == REG_BINARY && bytes == sizeof focus && focus.duration >= 1 && focus.duration <= TIMER_MAX_SECONDS &&
            focus.state <= FINISHED && focus.remaining <= focus.duration &&
            (focus.state != RUNNING || focus.deadline)) {
        timer_set_duration(&island.focus_timer, (int)focus.duration);
        island.focus_timer.state = (int)focus.state;
        island.focus_timer.remaining = (int)focus.remaining;
        island.focus_timer.deadline = focus.deadline;
        if (timer_active(&island.focus_timer)) { island.clock_tool = TOOL_FOCUS; }
    }
    read_choice(key, L"CompactMetric", METRIC_DISK, &island.metric);
    read_switch(key, L"MediaClock", &island.music_clock);
    read_switch(key, L"HoverExpand", &island.hover_expand);
#ifdef EDGE_STORE_MSIX
    read_switch(key, L"WindowsNotices", &island.notices.enabled);
#endif
    RegCloseKey(key);
}
static int write_choice(const wchar_t *name, int selected, int *setting)
{
    HKEY key;
    DWORD value = (DWORD)selected;
    LONG err;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, APP_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS) {
        return 0;
    }
    err = RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE *)&value, sizeof value);
    RegCloseKey(key);
    if (err == ERROR_SUCCESS) { *setting = (int)value; }
    return err == ERROR_SUCCESS;
}
static int write_switch(const wchar_t *name, int enabled, int *setting)
{
    return write_choice(name, !!enabled, setting);
}
static void save_settings(void)
{
    HKEY key;
    Preferences p;
    FocusPreferences focus;
    ZeroMemory(&p, sizeof p);
    p.version = SETTINGS_VERSION;
    p.locked = island.locked;
    p.eco = island.eco;
    p.hide_full = island.hide_full;
    p.sound = island.sound;
    p.edge = island.anchor.edge;
    p.fraction = island.anchor.fraction;
    p.minutes = island.timer.minutes;
    p.state = island.timer.state;
    p.seconds = island.timer.remaining;
    p.deadline = island.timer.deadline;
    p.duration = island.timer.duration;
    p.alarm_minute = island.alarm_minute;
    p.alarm_daily = island.alarm_daily;
    p.alarm_due = island.alarm_due;
    copy_text(p.device, COUNT(p.device), island.device);
    ZeroMemory(&focus, sizeof focus);
    focus.duration = island.focus_timer.duration;
    focus.state = island.focus_timer.state;
    focus.remaining = island.focus_timer.remaining;
    focus.deadline = island.focus_timer.deadline;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, APP_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(key, L"Settings", 0, REG_BINARY, (BYTE *)&p, sizeof p);
        RegSetValueExW(key, L"FocusSession", 0, REG_BINARY, (BYTE *)&focus, sizeof focus);
        RegCloseKey(key);
    }
}
static BOOL CALLBACK enumerate(HMONITOR m, HDC dc, LPRECT r, LPARAM unused)
{
    Screen *s;
    (void)dc;
    (void)r;
    (void)unused;
    if (display_count >= COUNT(displays)) {
        return FALSE;
    }
    s = &displays[display_count];
    s->handle = m;
    s->info.base.cbSize = sizeof(s->info);
    if (GetMonitorInfoW(m, (MONITORINFO *)&s->info)) {
        display_count++;
    }
    return TRUE;
}
static void monitors(void)
{
    int i, primary = 0, found = -1;
    display_count = 0;
    EnumDisplayMonitors(NULL, NULL, enumerate, 0);
    if (!display_count) {
        Screen *s = &displays[0];
        ZeroMemory(s, sizeof *s);
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &s->info.base.rcWork, 0);
        s->info.base.rcMonitor = s->info.base.rcWork;
        display_count = 1;
    }
    for (i = 0; i < display_count; i++) {
        if (displays[i].info.base.dwFlags & MONITORINFOF_PRIMARY) {
            primary = i;
        }
        if (*island.device && !lstrcmpW(displays[i].info.szDevice, island.device)) {
            found = i;
        }
    }
    screen_id = found < 0 ? primary : found;
}
static Box box_from_rect(RECT r)
{
    Box b = {r.left, r.top, r.right - r.left, r.bottom - r.top};
    return b;
}
static Box work(void)
{
    return box_from_rect(displays[screen_id].info.base.rcWork);
}
static int unit(int x)
{
    return MulDiv(x, island.dpi, 96);
}
static void scale(void)
{
    UINT x = 96, y = 96;
    Box w = work();
    int next;
    if (displays[screen_id].handle) {
        GetDpiForMonitor(displays[screen_id].handle, 0, &x, &y);
    }
    next = bounded(x, 72, 480);
    if (w.w > 20 && (PANEL_W + 16) * next > w.w * 96) {
        next = w.w * 96 / (PANEL_W + 16);
    }
    if (w.h > 20 && (PANEL_H + 16) * next > w.h * 96) {
        next = w.h * 96 / (PANEL_H + 16);
    }
    next = bounded(next, 36, 480);
    if (next != island.dpi) {
        island.dpi = next;
        area_ready = 0;
        forget_fonts();
    }
}
static Box target(int expanded)
{
    CompactLayout compact = compact_geometry(0);
    return anchored(work(), unit(expanded ? PANEL_W : compact.w), unit(expanded ? PANEL_H : compact.h),
                    unit(6), island.locked, island.anchor);
}
static void sync_pointer(void);
static void expand(int yes, int page, int activate);
static void schedule_frame(int full)
{
    if (island.hidden) { return; }
    if (layered) {
        render_full |= full;
        if (!render_queued) { render_queued = !!PostMessageW(island.hwnd, RENDER_MSG, 0, 0); }
    } else {
        RECT wave;
        InvalidateRect(island.hwnd, !full && wave_area(&wave) ? &wave : NULL, FALSE);
    }
}
static void redraw(void)
{
    invalidate_compact();
    schedule_frame(1);
}
static void place_region(Box b)
{
    int resized = b.w != island.frame.w || b.h != island.frame.h;
    int collapsed, reshape;
    CompactLayout compact = {0};
    if (b.w < 1 || b.h < 1) {
        return;
    }
    collapsed = compact_frame(b.w, b.h);
    if (collapsed) {
        compact = compact_geometry(MulDiv(compact_vertical() ? b.h : b.w, 96, island.dpi));
    }
    reshape = resized || !area_ready || collapsed != shaped_compact ||
        (collapsed && memcmp(&shaped_layout, &compact, sizeof compact));
    if (b.x != island.frame.x || b.y != island.frame.y || resized || !area_ready) {
        island.frame = b;
        SetWindowPos(island.hwnd, HWND_TOPMOST, b.x, b.y, b.w, b.h,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER | (reshape ? SWP_NOCOPYBITS : 0));
    }
    if (reshape) {
        int radius = bounded(unit(48), 1, b.w < b.h ? b.w : b.h);
        HRGN region = collapsed ? compact_region(&compact) :
                      CreateRoundRectRgn(0, 0, b.w, b.h, radius, radius);
        area_ready = region && SetWindowRgn(island.hwnd, region, TRUE);
        if (area_ready) {
            shaped_layout = compact;
            shaped_compact = collapsed;
        } else if (region) {
            DeleteObject(region);
        }
        if (!island.hidden) { InvalidateRect(island.hwnd, NULL, FALSE); }
    }
}
static void place(Box b)
{
    Box old = island.frame;
    if (!layered) { place_region(b); return; }
    island.frame = b;
    if (!area_ready || b.w != old.w || b.h != old.h) {
        schedule_frame(1);
    } else if (!render_queued && (b.x != old.x || b.y != old.y)) {
        SetWindowPos(island.hwnd, NULL, b.x, b.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}
static void sync_rendered_pointer(void)
{
    if (resync_after_render) {
        resync_after_render = 0;
        sync_pointer();
    }
}
static void render_layer(void)
{
    RECT wave;
    int full = render_full;
    if (!layered || !render_queued) { return; }
    render_queued = render_full = 0;
    if (island.hidden) { return; }
    if (present_island(!full && wave_area(&wave) ? &wave : NULL)) {
        area_ready = 1;
        sync_rendered_pointer();
    } else {
        LONG_PTR style = GetWindowLongPtrW(island.hwnd, GWL_EXSTYLE);
        SetWindowLongPtrW(island.hwnd, GWL_EXSTYLE, style & ~WS_EX_LAYERED);
        layered = area_ready = 0;
        place_region(island.frame);
    }
}
static void read_effects(void)
{
    BOOL value = TRUE;
    SystemParametersInfoW(0x103e, 0, &value, 0); /* SPI_GETCLIENTAREAANIMATION */
    island.effects = !!value;
}
static void sync_wave_timer(void)
{
    RECT rect;
    int period = 0;
    if (!island.hidden && !moving && !tracking && !island.compact_fading && island.effects && wave_area(&rect)) {
        period = !island.eco ? 16 : island.ac == 1 ? 33 : 50;
    }
    if (period != wave_period) {
        if (period) {
            wave_period = SetTimer(island.hwnd, TIMER_WAVE, period, NULL) ? period : 0;
        } else {
            KillTimer(island.hwnd, TIMER_WAVE);
            wave_period = 0;
        }
    }
}
static unsigned long long animation_ms(void)
{
    static LARGE_INTEGER freq;
    LARGE_INTEGER n;
    if ((!freq.QuadPart && !QueryPerformanceFrequency(&freq)) || !QueryPerformanceCounter(&n)) {
        return GetTickCount64();
    }
    return n.QuadPart / freq.QuadPart * 1000 + (n.QuadPart % freq.QuadPart) * 1000 / freq.QuadPart;
}
static int same_box(Box a, Box b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}
static void layout(int animate)
{
    Box b;
    if (!display_count || !island.hwnd || tracking) {
        return;
    }
    b = target(island.expanded);
    if (animate && moving && same_box(motion_to, b)) {
        return;
    }
    if (!island.expanded && compact_frame(island.frame.w, island.frame.h)) {
        int available = MulDiv(compact_vertical() ? island.frame.h : island.frame.w, 96, island.dpi);
        Box body = compact_geometry(available).body;
        int minimum = compact_vertical() ?
            (compact_activity() == CAPSULE_MEDIA || compact_activity() == CAPSULE_VOLUME ? 85 : 48) :
            (compact_activity() == CAPSULE_VOLUME || compact_activity() == CAPSULE_MEDIA ? 136 : 86);
        if ((compact_vertical() ? body.h : body.w) < minimum) { animate = 0; }
    }
    if (animate && area_ready && island.effects && !island.hidden && !same_box(island.frame, b)) {
        int side = compact_vertical();
        int travel = side ? b.w - island.frame.w : b.h - island.frame.h;
        int span = unit(side ? PANEL_W - CAPSULE_V_WIDTH : PANEL_H - CAPSULE_H_HEIGHT);
        int extra = (island.expanded ? PANEL_OPEN_MS : PANEL_CLOSE_MS) - MOTION_MIN_MS;
        if (travel < 0) { travel = -travel; }
        motion_from = island.frame;
        motion_to = b;
        motion_start = animation_ms();
        motion_duration = island.compact_fading && !travel ? COMPACT_FADE_MS :
                          MOTION_MIN_MS + bounded(MulDiv(travel, extra, span), 0, extra);
        if (SetTimer(island.hwnd, TIMER_MOTION, 15, NULL)) {
            moving = 1;
            sync_wave_timer();
            return;
        }
    }
    if (moving) { KillTimer(island.hwnd, TIMER_MOTION); }
    moving = hover_opening = hover_closing = 0;
    place(b);
    sync_wave_timer();
}
static void close_on_pointer_exit(void)
{
    pointer_inside = pointer_on_widget = prevent_hide = 0;
    expand(0, island.page, 0);
    hover_closing = moving;
}
static int hover_left_panel(void)
{
    POINT p;
    if (!hover_opening || pointer_tracked || menu_active || !GetCursorPos(&p)) { return 0; }
    return p.x < motion_to.x || p.x >= motion_to.x + motion_to.w ||
           p.y < motion_to.y || p.y >= motion_to.y + motion_to.h;
}
static void animate_frame(void)
{
    unsigned long long dt;
    int progress;
    if (!moving) { return; }
    /* A leave inside the final panel can happen as its outline changes. */
    if (hover_left_panel()) {
        close_on_pointer_exit();
        return;
    }
    dt = animation_ms() - motion_start;
    if (dt >= (unsigned)motion_duration) {
        moving = 0;
        KillTimer(island.hwnd, TIMER_MOTION);
        place(motion_to);
        if (!same_box(motion_to, target(island.expanded))) { layout(1); }
        if (!moving) {
            hover_opening = hover_closing = 0;
            sync_wave_timer();
            resync_after_render = 1;
        }
        redraw();
        return;
    }
    progress = panel_motion_progress((int)dt * 1000 / motion_duration, island.expanded);
    place(interpolate_box(motion_from, motion_to, progress));
}
static void stop_compact_fade(void)
{
    if (island.compact_fading) {
        KillTimer(island.hwnd, TIMER_COMPACT_FADE);
        island.compact_fading = 0;
        redraw();
    }
}
static void animate_compact_fade(void)
{
    unsigned long long elapsed = animation_ms() - fade_start;
    if (elapsed >= COMPACT_FADE_MS) {
        stop_compact_fade();
        sync_wave_timer();
    } else {
        int t = (int)elapsed * 255 / COMPACT_FADE_MS;
        island.compact_alpha = t * t * (765 - 2 * t) / 65025;
        InvalidateRect(island.hwnd, NULL, FALSE);
    }
}
static void show_volume_popup(int visible)
{
    if (visible) {
        volume_deadline = GetTickCount64() + VOLUME_DISPLAY_MS;
        SetTimer(island.hwnd, TIMER_VOLUME, VOLUME_DISPLAY_MS, NULL);
    } else {
        KillTimer(island.hwnd, TIMER_VOLUME);
    }
    if (visible != island.volume_popup) {
        if (!island.expanded && !island.hidden && island.effects && !tracking && capture_compact() &&
                SetTimer(island.hwnd, TIMER_COMPACT_FADE, 15, NULL)) {
            fade_start = animation_ms();
            island.compact_fading = 1;
            island.compact_alpha = 0;
        }
        island.volume_popup = visible;
        discard_transition();
        layout(1);
    }
    if (!island.expanded || island.page == MUSIC) { redraw(); }
}
static int stats_page(void)
{
    return island.expanded && (island.page == HOME || island.page == PERFORMANCE);
}
static int stats_visible(void)
{
    return !island.hidden && (stats_page() || (!island.expanded && island.metric != METRIC_OFF));
}
static int stats_period(void)
{
    return island.eco ? (island.ac == 1 ? 2000 : 4000) : 1000;
}
static void cadence(void)
{
    int show_mixer = !island.hidden && island.expanded && island.page == MUSIC;
    int period = (island.hidden ? HIDDEN_CHECK_MS : island.expanded || island.timer.state == RUNNING ||
                  island.focus_timer.state == RUNNING || island.power_notice ? 1000 :
                  island.eco ? (island.ac == 1 ? 5000 : 10000) : 2500);
    if (mixer_visible != show_mixer) {
        mixer_visible = show_mixer;
        media_mixer_visible(show_mixer);
        if (show_mixer) {
            media_request(MEDIA_REFRESH, 0);
        } else {
            mixer_pending = 0;
            ++mixer_serial;
            island.media.mixer.available = 0;
        }
    }
    if (stats_visible() && period > stats_period()) { period = stats_period(); }
    if (!island.hidden && island.media.needs_retry && period > 2500) { period = 2500; }
    if (!island.hidden && island.expanded && island.page == FOCUS && island.clock_tool == TOOL_STOPWATCH &&
        island.stopwatch.running) {
        period = 100;
    }
    if (island.timer.state == RUNNING && island.timer.deadline > island.now && island.timer.deadline - island.now < (unsigned)period) {
        period = bounded((int)(island.timer.deadline - island.now), 10, period);
    }
    if (island.focus_timer.state == RUNNING && island.focus_timer.deadline > island.now &&
            island.focus_timer.deadline - island.now < (unsigned)period) {
        period = bounded((int)(island.focus_timer.deadline - island.now), 10, period);
    }
    if (island.alarm_due > island.now && island.alarm_due - island.now < (unsigned)period) {
        period = bounded((int)(island.alarm_due - island.now), 10, period);
    }
    if (!island.hidden && (compact_activity() == CAPSULE_CLOCK || island.music_clock)) {
        int until_minute = (int)(60000 - island.now % 60000);
        if (until_minute < period) { period = bounded(until_minute, 10, period); }
    }
    if (period != last_period) {
        SetTimer(island.hwnd, TIMER_MAIN, period, NULL);
        last_period = period;
    }
    sync_wave_timer();
}
static void tray_icon(void)
{
    ZeroMemory(&tray, sizeof tray);
    tray.cbSize = sizeof tray;
    tray.hWnd = island.hwnd;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray.uCallbackMessage = TRAY_MSG;
    tray.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1));
    if (!tray.hIcon) {
        tray.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    }
    copy_text(tray.szTip, COUNT(tray.szTip), PRODUCT);
    tray_ready = Shell_NotifyIconW(NIM_ADD, &tray);
}
static void clock_notice(int kind, int sound)
{
    wchar_t time[12];
    const wchar_t *title, *body;
    int countdown = kind == NOTICE_TIMER || kind == NOTICE_FOCUS;
    number2(time, COUNT(time), island.alarm_minute / 60, island.alarm_minute % 60);
    title = kind == NOTICE_TIMER ? TR(L"Timer complete", L"倒计时结束") :
            kind == NOTICE_FOCUS ? TR(L"Focus complete", L"专注完成") :
            kind == NOTICE_MISSED_ALARM ? TR(L"Missed alarm", L"错过的闹钟") : TR(L"Alarm", L"闹钟");
    body = kind == NOTICE_TIMER ? TR(L"Your countdown has ended.", L"倒计时已结束。") :
           kind == NOTICE_FOCUS ? TR(L"Your focus session has ended.", L"本次专注已结束。") : time;
    notice_add_local(&island.notices, kind, island.now * 10000, countdown ? NULL : time);
    discard_transition();
    if (sound) { MessageBeep(countdown ? MB_ICONINFORMATION : MB_ICONEXCLAMATION); }
    if (tray_ready) {
        NOTIFYICONDATAW n = tray;
        n.uFlags = NIF_INFO;
        n.dwInfoFlags = NIIF_INFO | 0x10; /* NIIF_NOSOUND */
        copy_text(n.szInfoTitle, COUNT(n.szInfoTitle), title);
        copy_text(n.szInfo, COUNT(n.szInfo), body);
        Shell_NotifyIconW(NIM_MODIFY, &n);
    }
}
static void sample_power(int notice)
{
    SYSTEM_POWER_STATUS p;
    int previous = island.ac, bat = island.battery;
    if (!GetSystemPowerStatus(&p)) {
        return;
    }
    island.ac = p.ACLineStatus == 255 ? -1 : p.ACLineStatus;
    island.battery = (p.BatteryFlag == 128 || p.BatteryLifePercent > 100) ? -1 : p.BatteryLifePercent;
    if (notice && (previous >= 0 && previous != island.ac || bat > 20 && island.battery >= 0 && island.battery <= 20 &&
                   island.ac == 0)) {
        island.power_notice = (previous != island.ac) ? 1 : 3;
        island.power_until = island.now + 6500;
    }
}
static void sample_stats(void)
{
    FILETIME i, k, u;
    MEMORYSTATUSEX mem;
    unsigned long long ii, kk, uu;
    if (GetSystemTimes(&i, &k, &u)) {
        ii = ft64(i);
        kk = ft64(k);
        uu = ft64(u);
        if (have_times) {
            island.cpu = cpu_load(ii, kk, uu, old_i, old_k, old_u);
            if (island.cpu >= 0) {
                if (island.graph_count == 48) {
                    memmove(island.graph, island.graph + 1, 47 * sizeof(int));
                    island.graph_count--;
                }
                island.graph[island.graph_count++] = island.cpu;
            }
        }
        old_i = ii;
        old_k = kk;
        old_u = uu;
        have_times = 1;
    }
    mem.dwLength = sizeof mem;
    if (GlobalMemoryStatusEx(&mem)) {
        island.ram = mem.dwMemoryLoad;
        island.ram_total = mem.ullTotalPhys;
        island.ram_used = mem.ullTotalPhys - mem.ullAvailPhys;
    }
}
static int refresh_stats(unsigned long long mono, int immediate)
{
    int interval = immediate ? 750 : stats_period();
    if (!stats_visible() || (last_stats && mono - last_stats < (unsigned)interval)) { return 0; }
    sample_stats();
    if (stats_page() || island.metric == METRIC_DISK) { disk_request(island.hwnd); }
    last_stats = mono;
    return 1;
}
static void foreground(void)
{
    HWND f = GetForegroundWindow();
    DWORD pid = 0;
    HANDLE process;
    wchar_t file[1024], *base, *ext;
    DWORD len = COUNT(file);
    if (!f || f == island.hwnd) {
        return;
    }
    GetWindowThreadProcessId(f, &pid);
    if (!pid || pid == last_fg_pid) {
        return;
    }
    last_fg_pid = pid;
    island.fg_start = island.now;
    island.foreground[0] = 0;
    island.foreground_explorer = 0;
    process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return;
    }
    if (QueryFullProcessImageNameW(process, 0, file, &len)) {
        base = wcsrchr(file, L'\\');
        base = base ? base + 1 : file;
        ext = wcsrchr(base, L'.');
        if (ext) {
            *ext = 0;
        }
        if (!lstrcmpiW(base, L"chrome")) {
            base = L"Google Chrome";
        } else if (!lstrcmpiW(base, L"msedge")) {
            base = L"Microsoft Edge";
        } else if (!lstrcmpiW(base, L"explorer")) {
            island.foreground_explorer = 1;
        } else if (!lstrcmpiW(base, L"firefox")) {
            base = L"Firefox";
        }
        copy_text(island.foreground, COUNT(island.foreground), base);
    }
    CloseHandle(process);
}
static int fullscreen_on_display(HWND hwnd)
{
    const Screen *display = &displays[screen_id];
    RECT client;
    POINT start = {0, 0}, end;
    wchar_t klass[64];
    LONG_PTR style;
    int windowed;
    if (!hwnd || hwnd == island.hwnd || !display->handle || !IsWindowVisible(hwnd) || IsIconic(hwnd) ||
            MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) != display->handle || !GetClientRect(hwnd, &client)) {
        return 0;
    }
    style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    windowed = (style & WS_CAPTION) == WS_CAPTION || ((style & WS_MAXIMIZE) && !(style & WS_POPUP));
    end = (POINT){client.right, client.bottom};
    if (!ClientToScreen(hwnd, &start) || !ClientToScreen(hwnd, &end) ||
        !fullscreen_covers_monitor((Box){start.x, start.y, end.x - start.x, end.y - start.y},
                                   box_from_rect(display->info.base.rcMonitor), windowed)) {
        return 0;
    }
    return GetClassNameW(hwnd, klass, COUNT(klass)) && lstrcmpW(klass, L"Progman") &&
           lstrcmpW(klass, L"WorkerW") && lstrcmpW(klass, L"Shell_TrayWnd") && lstrcmpW(klass, L"Shell_SecondaryTrayWnd");
}
static void show_overlay(void)
{
    area_ready = 0;
    layout(0);
    redraw();
    render_layer();
    ShowWindow(island.hwnd, SW_SHOWNOACTIVATE);
    SetWindowPos(island.hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    UpdateWindow(island.hwnd);
}
static void check_full(void)
{
    HWND foreground = GetForegroundWindow();
    int hide;
    unsigned long long now = GetTickCount64();

    /*
     * Recovery guard: if the fullscreen window that originally hid the
     * overlay has been destroyed or lost foreground ownership, reveal the
     * overlay first. The confirmation timer below can then evaluate the
     * replacement foreground window independently.
     */
    if (island.hidden && (!fullscreen_candidate ||
                          !IsWindow(fullscreen_candidate) ||
                          foreground != fullscreen_candidate)) {
        island.hidden = 0;
        media_suspend(0);
        show_overlay();
        media_request(MEDIA_REFRESH, 0);
        fullscreen_candidate = NULL;
        fullscreen_candidate_since = 0;
    }

    hide = !prevent_hide && !menu_active &&
           island.hide_full && fullscreen_on_display(foreground);

    if (hide && !island.hidden) {
        if (fullscreen_candidate != foreground) {
            fullscreen_candidate = foreground;
            fullscreen_candidate_since = now;
            SetTimer(island.hwnd, TIMER_FULLSCREEN, FULLSCREEN_CONFIRM_MS, NULL);
            cadence();
            return;
        }
        if (now - fullscreen_candidate_since < FULLSCREEN_CONFIRM_MS) {
            SetTimer(island.hwnd, TIMER_FULLSCREEN, FULLSCREEN_CONFIRM_MS, NULL);
            return;
        }
    } else {
        KillTimer(island.hwnd, TIMER_FULLSCREEN);
        fullscreen_candidate = NULL;
        fullscreen_candidate_since = 0;
    }

    if (hide != island.hidden) {
        island.hidden = hide;
        media_suspend(hide);
        if (hide) {
            fullscreen_candidate = foreground;
            stop_compact_fade();
            if (tracking) { ReleaseCapture(); }
            if (island.hover_expand && pointer_inside) { island.expanded = 0; }
            island.clock_entry.active = 0;
            pointer_inside = pointer_on_widget = pointer_tracked = resync_after_render = 0;
            layout(0);
            ShowWindow(island.hwnd, SW_HIDE);
        } else {
            show_overlay();
            media_request(MEDIA_REFRESH, 0);
        }
        cadence();
    }
}
static void refresh_display(void)
{
    int was_hidden = island.hidden;
    read_effects();
    stop_compact_fade();
    if (tracking) { ReleaseCapture(); }
    monitors();
    scale();
    check_full();
    if (island.hidden) { layout(0); }
    else if (!was_hidden) { show_overlay(); }
}
static int overlay_covered_by_higher_window(void)
{
    RECT overlay, other, overlap;
    HWND above;
    DWORD own_pid = GetCurrentProcessId();
    int scanned = 0;
    if (!GetWindowRect(island.hwnd, &overlay)) { return 1; }
    /* WS_EX_TOPMOST keeps the window in the topmost band, but another
       topmost app window can still be ordered ahead of it. Check every
       window above us and repair only when one actually overlaps the island. */
    for (above = GetWindow(island.hwnd, GW_HWNDPREV); above && scanned++ < 512;
            above = GetWindow(above, GW_HWNDPREV)) {
        DWORD pid = 0;
        if (!IsWindowVisible(above) || IsIconic(above)) { continue; }
        GetWindowThreadProcessId(above, &pid);
        if (!pid || pid == own_pid) { continue; }
        if (GetWindowRect(above, &other) && IntersectRect(&overlap, &overlay, &other)) { return 1; }
    }
    return 0;
}
static int overlay_needs_repair(void)
{
    RECT rect;
    HWND hwnd = island.hwnd;
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) { return 1; }
    if (moving || render_queued) { return 0; }
    if (!(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ||
            !MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL) || !GetWindowRect(hwnd, &rect) ||
            !same_box(box_from_rect(rect), island.frame)) {
        return 1;
    }
    return overlay_covered_by_higher_window();
}
static void repair_overlay(void)
{
    /* Do not raise the island during the short fullscreen confirmation
       interval; check_full() will hide it if the candidate remains fullscreen. */
    if (!island.hidden && !tracking && !menu_active && !fullscreen_candidate && overlay_needs_repair()) {
        refresh_display();
    }
}
static void tick(int force)
{
    unsigned long long mono = GetTickCount64(), prev_minute = last_clock_minute;
    int media_ms, finished, focus_finished, alarm_fired, sampled;
    int prev_bat = island.battery, prev_mode = compact_activity();
    island.now = wall_ms();
    last_clock_minute = island.now / 60000;
    finished = timer_tick(&island.timer, island.now);
    if (finished) { clock_notice(NOTICE_TIMER, island.sound); }
    focus_finished = timer_tick(&island.focus_timer, island.now);
    if (focus_finished) { clock_notice(NOTICE_FOCUS, island.sound); }
    alarm_fired = island.alarm_due && island.now >= island.alarm_due;
    if (alarm_fired) {
        int recent = island.now - island.alarm_due < 60000;
        island.alarm_due = island.alarm_daily ? next_alarm(island.alarm_minute, island.now) : 0;
        clock_notice(recent ? NOTICE_ALARM : NOTICE_MISSED_ALARM, recent && island.sound);
    }
    if (finished || focus_finished || alarm_fired) { save_settings(); }
    if (force || mono - last_power >= 30000) {
        sample_power(!force);
        last_power = mono;
    }
    if (island.power_notice && island.now >= island.power_until) {
        island.power_notice = 0;
    }
    check_full();
    sampled = refresh_stats(mono, force);
    media_ms = island.expanded&&(island.page == HOME ||
                                 island.page == MUSIC) ? (island.eco ? 8000 : 3000) : (island.media.events_ok ? (island.ac == 1 ? 45000 : 60000) :
                                     (island.eco ? (island.ac == 1 ? 10000 : 20000) : 6000));
    if (island.media.needs_retry) { media_ms = 2500; }
    if (!island.hidden && (force || mono - last_media >= (unsigned)media_ms)) {
        media_request(MEDIA_REFRESH, 0);
        last_media = mono;
    }
    if (!moving && !tracking && !island.hidden) {
        layout(prev_mode != compact_activity());
    }
    cadence();
    if (!island.hidden && (force || finished || focus_finished || alarm_fired || sampled ||
            prev_bat != island.battery || prev_mode != compact_activity() ||
            (island.expanded && (island.page == HOME || (island.page == MUSIC && island.media.playing))) ||
            (island.timer.state == RUNNING && (island.expanded ? island.page == FOCUS && island.clock_tool == TOOL_TIMER :
             compact_activity() == CAPSULE_TIMER)) ||
            (island.focus_timer.state == RUNNING && (island.expanded ? island.page == FOCUS && island.clock_tool == TOOL_FOCUS :
             compact_activity() == CAPSULE_FOCUS)) ||
            (island.expanded && island.page == FOCUS && island.clock_tool == TOOL_STOPWATCH && island.stopwatch.running) ||
            (prev_minute != island.now / 60000 && (island.expanded ? island.page == MUSIC && island.music_clock :
             compact_activity() == CAPSULE_CLOCK || (compact_activity() == CAPSULE_MEDIA && island.music_clock))))) {
        redraw();
    }
}
static void expand(int yes, int page, int activate)
{
    if (yes) { stop_compact_fade(); }
    if (island.page != page) { discard_transition(); }
    island.clock_entry.active = 0;
    island.expanded = yes;
    hover_opening = yes && !activate;
    hover_closing = 0;
    island.page = page;
    island.keyboard = A_NONE;
    island.hover = A_NONE;
    island.now = wall_ms();
    if (yes) {
        if (activate) {
            foreground();
            SetForegroundWindow(island.hwnd);
            refresh_stats(GetTickCount64(), 1);
        }
        if (!island.media.available || page == HOME || page == MUSIC) {
            media_request(MEDIA_REFRESH, 0);
            last_media = GetTickCount64();
        }
    }
    layout(1);
    cadence();
    redraw();
}
static int activity_page(void)
{
    int activity = compact_activity();
    if (activity == CAPSULE_FOCUS || (activity == CAPSULE_VOLUME && timer_active(&island.focus_timer))) {
        island.clock_tool = TOOL_FOCUS;
        return FOCUS;
    }
    if (activity == CAPSULE_TIMER) {
        island.clock_tool = TOOL_TIMER;
        return FOCUS;
    }
    return activity == CAPSULE_MEDIA ? MUSIC : HOME;
}
static void pointer_presence(int inside, int hit)
{
    TRACKMOUSEEVENT event = {sizeof event, TME_LEAVE, island.hwnd, 0};
    int widget = !island.expanded && (island.volume_popup || island.compact_fading || hit == A_NOTICES ||
        hit == A_METRIC_OPEN || hit == A_FOCUS_COVER || (hit >= A_TOOL_TIMER && hit <= A_TOOL_STOPWATCH));
    int entered = inside && (!pointer_inside || (pointer_on_widget && !widget));
    int left = !inside && pointer_inside;
    if (tracking || (moving && !hover_closing) || menu_active || island.hidden) { return; }
    if (left && island.hover_expand && island.expanded && island.clock_entry.active) { return; }
    if (inside && !pointer_tracked) { pointer_tracked = !!TrackMouseEvent(&event); }
    pointer_inside = inside;
    pointer_on_widget = inside && widget;
    if (!island.hover_expand) { return; }
    if (entered && !widget && !island.expanded) {
        expand(1, hover_closing ? island.page : activity_page(), 0);
    }
    if (left && island.expanded) {
        close_on_pointer_exit();
    }
}
static void sync_pointer(void)
{
    POINT p;
    if (GetCursorPos(&p)) {
        int inside = WindowFromPoint(p) == island.hwnd;
        int hit = inside ? hit_test(MulDiv(p.x - island.frame.x, 96, island.dpi),
                                    MulDiv(p.y - island.frame.y, 96, island.dpi)) : A_NONE;
        pointer_presence(inside && (island.expanded || hit != A_NONE), hit);
    }
}
static void reveal(void)
{
    int needs_repair = island.hidden || overlay_needs_repair();
    prevent_hide = 1;
    island.hidden = 0;
    media_suspend(0);
    if (needs_repair) { refresh_display(); }
    expand(1, HOME, 1);
}
#ifdef EDGE_STORE_MSIX
/* UI thread owns the request state; the worker never waits on this thread. */
static int store_startup_pending, store_startup_toggle_queued;
static void store_startup_request(int toggle)
{
    if (store_startup_pending) {
        if (toggle && store_startup_pending == 1) { store_startup_toggle_queued = 1; }
        return;
    }
    if (startup_store_begin(island.hwnd, toggle)) {
        store_startup_pending = toggle ? 2 : 1;
    } else if (toggle) {
        MessageBoxW(island.hwnd, TR(L"Could not start the Windows startup request.",
                                   L"无法开始 Windows 登录启动请求。"), PRODUCT, MB_ICONINFORMATION);
    }
}
#endif
static void scroll_notices(int direction)
{
    NoticeFeed *feed = &island.notices;
    if (feed->detail_open) {
        feed->detail_scroll = bounded(feed->detail_scroll + direction * 35, 0, feed->detail_limit);
    } else {
        int count = notice_count(feed), end = count > NOTICE_ROWS ? count - NOTICE_ROWS : 0;
        feed->scroll = bounded(feed->scroll + direction, 0, end);
    }
    redraw();
}

#ifdef EDGE_STORE_MSIX
static void change_notice_access(void)
{
    NoticeFeed *feed = &island.notices;
    if (feed->status == NOTICES_PENDING) { return; }
    if (feed->enabled) {
        if (write_switch(L"WindowsNotices", 0, &feed->enabled)) {
            windows_notices_stop();
            feed->status = NOTICES_OFF;
            if (feed->detail.kind == NOTICE_WINDOWS) {
                feed->detail_open = 0;
                ZeroMemory(&feed->detail, sizeof(Notice));
            }
            notice_merge(feed, NULL);
        } else {
            MessageBoxW(island.hwnd, TR(L"Could not save the Windows notifications setting.", L"无法保存 Windows 通知设置。"),
                        PRODUCT, MB_ICONINFORMATION);
        }
    } else {
        SetForegroundWindow(island.hwnd);
        if (windows_notices_ask() && SetTimer(island.hwnd, TIMER_NOTICE_ACCESS, 200, NULL)) {
            feed->status = NOTICES_PENDING;
        } else {
            windows_notices_stop();
            feed->status = NOTICES_UNAVAILABLE;
        }
    }
}
#endif

static void set_mixer(int value, int mute_action)
{
    unsigned serial = mixer_serial + 1;
    if (media_mixer_request(mute_action ? MEDIA_MIX_MUTE : MEDIA_MIX_LEVEL, value,
                            island.media.session_id, serial)) {
        mixer_serial = serial;
        mixer_pending = 1;
        if (mute_action) {
            island.media.mixer.muted = !!value;
        } else {
            island.media.mixer.percent = value;
            if (value) { island.media.mixer.muted = 0; }
        }
    }
}
static void set_volume(int value, int mute_action, int player)
{
    if (player) {
        set_mixer(value, mute_action);
    } else {
        audio_set(value, mute_action, &island.volume);
    }
}
static void drag_slider(int x, int y, int final)
{
    unsigned long long now = animation_ms();
    int value = slider_hit.vertical ? 100 - slider_percent(y, slider_hit.y, slider_hit.h - 1) :
                slider_percent(x, slider_hit.x, slider_hit.w - 1);
    if (island.slider_value != value) {
        island.slider_value = value;
        redraw();
    }
    if (slider_sent == value || (!final && now - last_slider_write < 25)) { return; }
    if (slider_uses_mixer && slider_session != island.media.session_id) { return; }
    set_volume(value, 0, slider_uses_mixer);
    slider_sent = value;
    last_slider_write = now;
}

static void act(int id, int click_x)
{
    int mins[] = {5, 15, 25, 50}, i;
    int focus_selected = island.page == FOCUS && island.clock_tool == TOOL_FOCUS;
    Timer *timer = focus_selected ? &island.focus_timer : &island.timer;
    ClockEntry *entry = &island.clock_entry;
    island.now = wall_ms();
    if (id != A_NONE && (id < A_CLOCK_FIRST || id > A_ALARM_DAILY)) { entry->active = 0; }
    if (id >= A_HOME && id <= A_OPTIONS) {
        island.page = id - A_HOME;
        if (island.page == OPTIONS) {
#ifdef EDGE_STORE_MSIX
            store_startup_request(0);
#else
            island.startup = startup_registered();
#endif
        }
        discard_transition();
        island.keyboard = A_NONE;
        tick(1);
        redraw();
        return;
    }
    if (id >= A_5 && id <= A_50) {
        if (timer_active(timer)) {
            return;
        }
        timer_select(timer, mins[id - A_5]);
        save_settings();
    }
    switch (id) {
    case A_OPEN:
        expand(1, activity_page(), 1);
        return;
    case A_COLLAPSE:
        prevent_hide = 0;
        expand(0, island.page, 0);
        return;
    case A_PLAY:
        media_request(MEDIA_TOGGLE, 0);
        break;
    case A_PREVIOUS:
        media_request(MEDIA_PREV, 0);
        break;
    case A_NEXT:
        media_request(MEDIA_NEXT, 0);
        break;
    case A_MEDIA_MUTE: {
        int player = island.media.mixer.available;
        set_volume(!(player ? island.media.mixer.muted : island.volume.muted), 1, player);
        break;
    }
    case A_SEEK:
        for (i = 0; i < island.hit_count; i++)if (island.hits[i].id == id) {
                Hit h = island.hits[i];
                if (click_x >= 0) {
                    media_request(MEDIA_SEEK, bounded((click_x - h.x) * 1000 / h.w, 0, 1000));
                }
            }
        break;
    case A_TIMER:
        timer_toggle(timer, island.now);
        save_settings();
        break;
    case A_RESET:
        timer_set_duration(timer, timer->duration);
        if (!focus_selected && island.compact_choice == CHOICE_TIMER) { island.compact_choice = CHOICE_AUTO; }
        save_settings();
        break;
    case A_FOCUS_ADD:
        if (timer_extend(&island.focus_timer, 300, island.now)) { save_settings(); }
        break;
    case A_FOCUS_COVER:
        expand(1, MUSIC, 1);
        return;
    case A_METRIC_OPEN:
        expand(1, PERFORMANCE, 1);
        return;
    case A_METRIC_OFF: case A_METRIC_CPU: case A_METRIC_RAM: case A_METRIC_DISK:
        if (!write_choice(L"CompactMetric", id - A_METRIC_OFF, &island.metric)) {
            MessageBoxW(island.hwnd, TR(L"Could not save the stats badge setting.", L"无法保存性能圆圈设置。"),
                        PRODUCT, MB_ICONINFORMATION);
        }
        discard_transition();
        break;
    case A_TOOL_TIMER:
    case A_TOOL_ALARM:
    case A_TOOL_STOPWATCH:
    case A_TOOL_FOCUS:
        island.clock_tool = id == A_TOOL_FOCUS ? TOOL_FOCUS : id - A_TOOL_TIMER;
        if (!island.expanded || island.page != FOCUS) { expand(1, FOCUS, 1); return; }
        island.keyboard = A_NONE;
        discard_transition();
        break;
    case A_CLOCK_FIRST:
    case A_CLOCK_SECOND:
        clock_entry_select(entry, id - A_CLOCK_FIRST, island.clock_tool == TOOL_ALARM ? island.alarm_minute :
            timer_left(timer, island.now));
        island.keyboard = A_NONE;
        SetForegroundWindow(island.hwnd);
        SetFocus(island.hwnd);
        break;
    case A_CLOCK_SAVE: {
        int alarm = island.clock_tool == TOOL_ALARM;
        int value;
        if (!entry->active) { return; }
        value = clock_entry_value(entry, alarm);
        if (value < 0) {
            entry->invalid = 1;
            break;
        }
        if (alarm) {
            unsigned long long due = next_alarm(value, island.now);
            if (!due) { entry->invalid = 1; break; }
            island.alarm_minute = value;
            island.alarm_due = due;
        } else {
            timer_edit_duration(timer, value, island.now);
        }
        entry->active = 0;
        save_settings();
        break;
    }
    case A_CLOCK_CANCEL:
        entry->active = 0;
        break;
    case A_ALARM_DAILY:
        island.alarm_daily = !island.alarm_daily;
        save_settings();
        break;
    case A_ALARM_TOGGLE:
        island.alarm_due = island.alarm_due ? 0 : next_alarm(island.alarm_minute, island.now);
        save_settings();
        break;
    case A_WATCH_TOGGLE:
        stopwatch_toggle(&island.stopwatch, GetTickCount64());
        break;
    case A_WATCH_RESET:
        ZeroMemory(&island.stopwatch, sizeof island.stopwatch);
        break;
    case A_NOTICES:
        if (island.page != NOTIFICATIONS || !island.expanded) {
            island.notices.scroll = island.notices.detail_open = 0;
        }
#ifdef EDGE_STORE_MSIX
        if (island.notices.enabled) { windows_notices_refresh(); }
#endif
        expand(1, NOTIFICATIONS, 1);
        return;
    case A_NOTICE_ROW0: case A_NOTICE_ROW1: case A_NOTICE_ROW2:
        notice_open(&island.notices, island.notices.scroll + id - A_NOTICE_ROW0);
        island.keyboard = A_NONE;
        break;
    case A_NOTICE_BACK:
        island.notices.detail_open = 0;
        ZeroMemory(&island.notices.detail, sizeof(Notice));
        island.keyboard = A_NONE;
        break;
    case A_NOTICE_MARK:
        notice_mark_all(&island.notices);
        discard_transition();
        layout(0);
        break;
    case A_NOTICE_UP: case A_NOTICE_DOWN:
        scroll_notices(id == A_NOTICE_UP ? -1 : 1);
        return;
#ifdef EDGE_STORE_MSIX
    case A_NOTICE_ACCESS:
        change_notice_access();
        break;
    case A_NOTICE_REFRESH:
        if (island.notices.enabled && !windows_notices_start(island.hwnd)) {
            island.notices.status = NOTICES_UNAVAILABLE;
        }
        windows_notices_refresh();
        break;
    case A_NOTICE_SETTINGS:
        ShellExecuteW(island.hwnd, L"open", L"ms-settings:privacy-notifications", NULL, NULL, SW_SHOWNORMAL);
        break;
#endif
    case A_CENTER: case A_EDGE: case A_DOCK_LEFT: case A_DOCK_RIGHT: {
        int was_vertical = compact_vertical();
        island.locked = id == A_CENTER;
        if (id == A_DOCK_LEFT || id == A_DOCK_RIGHT) {
            island.anchor.edge = id == A_DOCK_LEFT ? LEFT_EDGE : RIGHT_EDGE;
            island.anchor.fraction = 5000;
        }
        if (was_vertical != compact_vertical()) { stop_compact_fade(); }
        discard_transition();
        save_settings();
        layout(was_vertical == compact_vertical());
        break;
    }
    case A_ECO:
        island.eco = !island.eco;
        save_settings();
        break;
    case A_FULLSCREEN:
        island.hide_full = !island.hide_full;
        prevent_hide = 0;
        save_settings();
        break;
    case A_SOUND:
        island.sound = !island.sound;
        save_settings();
        break;
    case A_MUSIC_CLOCK:
        if (!write_switch(L"MediaClock", !island.music_clock, &island.music_clock)) {
            MessageBoxW(island.hwnd, TR(L"Could not save the clock preference.", L"无法保存时钟设置。"), PRODUCT, MB_ICONINFORMATION);
        }
        break;
    case A_HOVER_MODE:
    case A_MANUAL_MODE:
        if (!write_switch(L"HoverExpand", id == A_HOVER_MODE, &island.hover_expand)) {
            MessageBoxW(island.hwnd, TR(L"Could not save the expansion mode.", L"无法保存展开方式。"), PRODUCT, MB_ICONINFORMATION);
        }
        break;
    case A_LANGUAGE_EN:
    case A_LANGUAGE_ZH: {
        int language = id == A_LANGUAGE_ZH ? UI_SIMPLIFIED_CHINESE : UI_ENGLISH;
        if (language == island.language) { break; }
        if (save_ui_language(language)) {
            island.language = language;
            discard_transition();
        } else {
            MessageBoxW(island.hwnd, TR(L"Could not save the language setting.", L"无法保存语言设置。"), PRODUCT, MB_ICONINFORMATION);
        }
        break;
    }
    case A_STARTUP:
#ifdef EDGE_STORE_MSIX
        store_startup_request(1);
#else
        if (!startup_set(!startup_registered())) {
            MessageBoxW(island.hwnd, TR(L"Could not change the Windows sign-in setting. Check the app path and your permissions.",
                                       L"无法更改登录启动设置。请检查程序路径和当前用户的权限。"), PRODUCT, MB_ICONINFORMATION);
        }
        island.startup = startup_registered();
#endif
        break;
    case A_MONITOR:
        monitors();
        screen_id = (screen_id + 1) % display_count;
        copy_text(island.device, COUNT(island.device), displays[screen_id].info.szDevice);
        scale();
        save_settings();
        layout(0);
        break;
    case A_QUIT:
        PostMessageW(island.hwnd, WM_CLOSE, 0, 0);
        break;
    }
    cadence();
    redraw();
}
static void menu(void)
{
    POINT p;
    HMENU h = CreatePopupMenu();
    int sel;
    if (!h) {
        return;
    }
    AppendMenuW(h, MF_STRING, 1, TR(L"Open Edge Island", L"打开 Edge Island"));
    AppendMenuW(h, MF_STRING, 2, TR(L"Settings", L"设置"));
    AppendMenuW(h, MF_STRING, 7, TR(L"Notifications", L"通知"));
    AppendMenuW(h, MF_SEPARATOR, 0, NULL);
    AppendMenuW(h, MF_STRING | (island.locked ? MF_CHECKED : 0), 3, TR(L"Top center", L"固定上方正中"));
    AppendMenuW(h, MF_STRING | (!island.locked ? MF_CHECKED : 0), 4, TR(L"Dock to an edge", L"拖动到屏幕边缘"));
    AppendMenuW(h, MF_STRING, 8, TR(L"Dock left", L"停靠左边"));
    AppendMenuW(h, MF_STRING, 9, TR(L"Dock right", L"停靠右边"));
    AppendMenuW(h, MF_STRING, 5, TR(L"Switch display", L"切换显示器"));
    AppendMenuW(h, MF_SEPARATOR, 0, NULL);
    AppendMenuW(h, MF_STRING, 6, TR(L"Exit", L"退出"));
    GetCursorPos(&p);
    menu_active = 1;
    SetForegroundWindow(island.hwnd);
    sel = TrackPopupMenu(h, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, island.hwnd, NULL);
    DestroyMenu(h);
    menu_active = 0;
    PostMessageW(island.hwnd, WM_NULL, 0, 0);
    if (sel == 1 || sel == 2 || sel == 7) {
        pointer_inside = 0;
        reveal();
        if (sel == 2) {
            act(A_OPTIONS, -1);
        } else if (sel == 7) {
            act(A_NOTICES, -1);
        }
    } else if (sel == 3 || sel == 4) {
        act(sel == 3 ? A_CENTER : A_EDGE, -1);
    } else if (sel == 8 || sel == 9) {
        act(sel == 8 ? A_DOCK_LEFT : A_DOCK_RIGHT, -1);
    } else if (sel == 5) {
        act(A_MONITOR, -1);
    } else if (sel == 6) {
        act(A_QUIT, -1);
    }
    sync_pointer();
}
static void wheel(int direction)
{
    int choices[3], n = 0, i, current = compact_activity();
    if (timer_active(&island.focus_timer) || island.volume_popup ||
            (island.media.available && active_clock_tools())) { return; }
    choices[n++] = 0;
    if (island.media.available) {
        choices[n++] = 1;
    }
    if (island.timer.state != READY) {
        choices[n++] = 2;
    }
    for (i = 0; i < n; i++)if (choices[i] == current) {
            break;
        }
    current = choices[(i + n + (direction > 0 ? 1 : -1)) % n];
    island.compact_choice = current ? current : CHOICE_CLOCK;
    layout(0);
    redraw();
}
static void keyboard(WPARAM key)
{
    int i, n = island.hit_count, dir = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
    ClockEntry *entry = &island.clock_entry;
    if (entry->active) {
        switch (key) {
        case VK_RETURN: act(A_CLOCK_SAVE, -1); break;
        case VK_ESCAPE: act(A_CLOCK_CANCEL, -1); break;
        case VK_LEFT: case VK_RIGHT: case VK_TAB:
            clock_entry_select(entry, key == VK_TAB ? !entry->field : key == VK_RIGHT, 0);
            redraw();
            break;
        case VK_BACK: case VK_DELETE:
            clock_entry_erase(entry, key == VK_DELETE);
            redraw();
            break;
        }
        if (!entry->active) { sync_pointer(); }
        return;
    }
    if (key == VK_ESCAPE) {
        if (island.slider_action) { ReleaseCapture(); return; }
        act(island.page == NOTIFICATIONS && island.expanded && island.notices.detail_open ? A_NOTICE_BACK : A_COLLAPSE, -1);
        return;
    }
    if (island.expanded && island.page == NOTIFICATIONS &&
        (key == VK_UP || key == VK_DOWN || key == VK_PRIOR || key == VK_NEXT)) {
        int direction = key == VK_UP || key == VK_PRIOR ? -1 : 1;
        scroll_notices(direction * (key == VK_PRIOR || key == VK_NEXT ? NOTICE_ROWS : 1));
        return;
    }
    if (key == VK_TAB && n) {
        for (i = 0; i < n; i++)if (island.hits[i].id == island.keyboard) {
                break;
            }
        if (i == n) {
            i = dir > 0 ? -1 : 0;
        }
        island.keyboard = island.hits[(i + dir + n) % n].id;
        redraw();
        return;
    }
    if (key == VK_SPACE || key == VK_RETURN) {
        act(island.keyboard ? island.keyboard : island.expanded ? A_COLLAPSE : A_OPEN, -1);
        return;
    }
    if ((island.keyboard == A_VOLUME_TRACK || island.keyboard == A_MEDIA_VOLUME) &&
            (key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN || key == VK_HOME || key == VK_END)) {
        int player = island.keyboard == A_MEDIA_VOLUME && island.media.mixer.available;
        AudioLevel level = player ? island.media.mixer : island.volume;
        int value = level.muted ? 0 : level.percent;
        if (key == VK_HOME) { value = 0; }
        else if (key == VK_END) { value = 100; }
        else { value = bounded(value + (key == VK_RIGHT || key == VK_UP ? 5 : -5), 0, 100); }
        if (level.available) { set_volume(value, 0, player); }
        if (island.keyboard == A_VOLUME_TRACK) { show_volume_popup(1); }
        redraw();
        return;
    }
    if (key == VK_LEFT || key == VK_RIGHT) {
        if (!island.expanded) {
            wheel(key == VK_RIGHT ? 1 : -1);
        } else if (island.keyboard == A_SEEK && island.media.end > island.media.begin) {
            double frac = (double)(island.media.position - island.media.begin) / (island.media.end - island.media.begin);
            media_request(MEDIA_SEEK, bounded((int)(1000 * frac) + (key == VK_RIGHT ? 50 : -50), 0, 1000));
        } else {
            act(island.page == NOTIFICATIONS ? A_HOME : A_HOME + (island.page + (key == VK_RIGHT ? 1 : 4)) % 5, -1);
        }
    }
}
static void cancel_drag_frame(void)
{
    if (drag_frame_pending) {
        KillTimer(island.hwnd, TIMER_DRAG);
        drag_frame_pending = 0;
    }
}
static void preview_drag(Box frame, int flush)
{
    unsigned long long now = animation_ms(), elapsed = now - last_drag_paint;
    pending_frame = frame;
    if (!flush && elapsed < 15) {
        if (drag_frame_pending || SetTimer(island.hwnd, TIMER_DRAG, 15 - (UINT)elapsed, NULL)) {
            drag_frame_pending = 1;
            return;
        }
    }
    cancel_drag_frame();
    place(frame);
    if (!island.hidden) { UpdateWindow(island.hwnd); }
    last_drag_paint = now;
}
static void move_drag(POINT p, int flush)
{
    int dx = p.x - down_cursor.x, dy = p.y - down_cursor.y;
    int lx = MulDiv(dx, 96, island.dpi), ly = MulDiv(dy, 96, island.dpi);
    if (gesture == G_PENDING) {
        if (down_id != A_NONE && down_id != A_OPEN) { return; }
        gesture = drag_gesture(drag_edge, lx, ly, island.locked, !island.expanded, drag_alt);
        if (gesture == G_PULL) {
            island.page = activity_page();
            island.hover = island.keyboard = A_NONE;
            discard_transition();
        }
    }
    if (gesture == G_PULL) {
        pull_distance = inward_distance(drag_edge, lx, ly);
        if (island.effects) {
            Box preview = interpolate_box(down_frame, target(1), bounded(pull_distance, 0, PULL_TRAVEL_DIP) * 1000 / PULL_TRAVEL_DIP);
            preview_drag(preview, flush);
        }
    } else if (gesture == G_MOVE) {
        Box b = down_frame;
        b.x += dx;
        b.y += dy;
        preview_drag(b, flush);
    }
}
static POINT screen_point(HWND hwnd, LPARAM lp)
{
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    ClientToScreen(hwnd, &p);
    return p;
}
static void end_drag(POINT p)
{
    HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    int i, was_vertical = compact_vertical();
    Box b = island.frame;
    for (i = 0; i < display_count; i++)if (displays[i].handle == m) {
            screen_id = i;
            break;
        }
    copy_text(island.device, COUNT(island.device), displays[screen_id].info.szDevice);
    scale();
    island.anchor = nearest_edge(work(), b.x, b.y, b.w, b.h, unit(6));
    if (was_vertical != compact_vertical()) { stop_compact_fade(); }
    discard_transition();
    save_settings();
    layout(was_vertical == compact_vertical());
}
static void CALLBACK foreground_event(HWINEVENTHOOK hook, DWORD event, HWND hw, LONG obj, LONG child, DWORD thread,
                                      DWORD time)
{
    (void)hook;
    (void)event;
    (void)hw;
    (void)obj;
    (void)child;
    (void)thread;
    (void)time;
    PostMessageW(island.hwnd, FOREGROUND_MSG, 0, 0);
}
static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int x = MulDiv((short)LOWORD(lp), 96, island.dpi ? island.dpi : 96), y = MulDiv((short)HIWORD(lp), 96,
            island.dpi ? island.dpi : 96);
    POINT p;
    if (taskbar_created && msg == taskbar_created) {
        tray_icon();
        refresh_display();
        return 0;
    }
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case RENDER_MSG:
        render_layer();
        return 0;
    case REPAIR_WINDOW_MSG:
        repair_overlay();
        return 0;
    case WM_SHOWWINDOW:
        if (!wp && island.hwnd == hwnd && !island.hidden) {
            PostMessageW(hwnd, REPAIR_WINDOW_MSG, 0, 0);
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC h = BeginPaint(hwnd, &ps);
        if (!layered) {
            RECT r;
            GetClientRect(hwnd, &r);
            if (r.right > 0 && r.bottom > 0) { paint_island(h, r.right, r.bottom, &ps.rcPaint); }
        }
        EndPaint(hwnd, &ps);
        if (!layered) { sync_rendered_pointer(); }
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_MOTION) {
            animate_frame();
        } else if (wp == TIMER_COMPACT_FADE) {
            if (island.compact_fading) { animate_compact_fade(); }
        } else if (wp == TIMER_VOLUME && island.volume_popup && island.slider_action != A_VOLUME_TRACK) {
            unsigned long long now = GetTickCount64();
            if (now < volume_deadline) {
                SetTimer(hwnd, TIMER_VOLUME, (UINT)(volume_deadline - now), NULL);
            } else if (!island.expanded && pointer_inside && island.hover == A_VOLUME_TRACK) {
                SetTimer(hwnd, TIMER_VOLUME, 250, NULL);
            } else {
                show_volume_popup(0);
            }
        } else if (wp == TIMER_WAVE) {
            if (wave_period) { schedule_frame(0); }
        } else if (wp == TIMER_DRAG && tracking && drag_frame_pending) {
            preview_drag(pending_frame, 1);
        } else if (wp == TIMER_FULLSCREEN) {
            KillTimer(hwnd, TIMER_FULLSCREEN);
            check_full();
        } else if (wp == TIMER_MAIN) {
            tick(0);
            repair_overlay();
#ifdef EDGE_STORE_MSIX
        } else if (wp == TIMER_NOTICE_ACCESS) {
            NoticeFeed *feed = &island.notices;
            int status = windows_notices_consent();
            if (status != NOTICES_PENDING) {
                KillTimer(hwnd, TIMER_NOTICE_ACCESS);
                feed->status = status;
                if (status == NOTICES_ALLOWED &&
                    (!write_switch(L"WindowsNotices", 1, &feed->enabled) || !windows_notices_start(hwnd))) {
                    feed->status = NOTICES_UNAVAILABLE;
                }
                redraw();
            }
#endif
        }
        return 0;
    case WM_KEYDOWN:
        keyboard(wp);
        return 0;
    case WM_CHAR:
        if (island.clock_entry.active) {
            if (wp >= L'0' && wp <= L'9') {
                if (clock_entry_digit(&island.clock_entry, (int)(wp - L'0'), island.clock_tool == TOOL_ALARM)) {
                    redraw();
                }
            } else if (wp == L':') {
                clock_entry_select(&island.clock_entry, 1, 0);
                redraw();
            }
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (moving || island.compact_fading) {
            return 0;
        }
        SetFocus(hwnd);
        tracking = 1;
        gesture = G_PENDING;
        drag_edge = island.locked ? TOP : island.anchor.edge;
        drag_alt = GetKeyState(VK_MENU) < 0;
        pull_distance = 0;
        last_drag_paint = 0;
        down_id = hit_test(x, y);
        down_frame = island.frame;
        down_cursor = screen_point(hwnd, lp);
        SetCapture(hwnd);
        if (down_id == A_VOLUME_TRACK || down_id == A_MEDIA_VOLUME) {
            int i;
            for (i = 0; i < island.hit_count; ++i) {
                if (island.hits[i].id == down_id) {
                    slider_hit = island.hits[i];
                    break;
                }
            }
            island.slider_action = down_id;
            island.slider_value = -1;
            slider_uses_mixer = down_id == A_MEDIA_VOLUME && island.media.mixer.available;
            slider_session = island.media.session_id;
            slider_sent = -1;
            last_slider_write = 0;
            if (down_id == A_VOLUME_TRACK) { KillTimer(hwnd, TIMER_VOLUME); }
            drag_slider(x, y, 1);
        }
        sync_wave_timer();
        return 0;
    case WM_MOUSEMOVE:
        if (island.slider_action) {
            drag_slider(x, y, 0);
        } else if (tracking) {
            move_drag(screen_point(hwnd, lp), 0);
        } else if (!moving || hover_closing) {
            int h = hit_test(x, y);
            pointer_presence(1, h);
            if (!moving && h != island.hover) {
                island.hover = h;
                redraw();
            }
            SetCursor(LoadCursorW(NULL, h == A_CLOCK_FIRST || h == A_CLOCK_SECOND ? IDC_IBEAM : h ? IDC_HAND : IDC_ARROW));
        }
        return 0;
    case WM_MOUSELEAVE:
        pointer_tracked = 0;
        if (!moving) {
            sync_pointer();
            if (!pointer_inside && island.hover) {
                island.hover = A_NONE;
                redraw();
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (island.slider_action) {
            int slider = island.slider_action;
            drag_slider(x, y, 1);
            island.slider_action = A_NONE;
            tracking = 0;
            ReleaseCapture();
            if (slider == A_VOLUME_TRACK) { show_volume_popup(1); }
            else if (!slider_uses_mixer) { media_request(MEDIA_REFRESH, 0); }
            redraw();
            layout(1);
            sync_wave_timer();
            sync_pointer();
        } else if (tracking) {
            p = screen_point(hwnd, lp);
            move_drag(p, 1);
            cancel_drag_frame();
            tracking = 0;
            ReleaseCapture();
            if (gesture == G_PULL) {
                expand(pull_distance >= PULL_OPEN_DIP, island.page, 1);
            } else if (gesture == G_MOVE) {
                end_drag(p);
            } else if (gesture == G_PENDING && down_id == hit_test(x, y)) {
                act(down_id, x);
            }
            sync_wave_timer();
            sync_pointer();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (tracking) {
            int slider = island.slider_action;
            island.slider_action = A_NONE;
            tracking = 0;
            if (slider == A_VOLUME_TRACK) { show_volume_popup(1); }
            cancel_drag_frame();
            layout(1);
            sync_wave_timer();
            sync_pointer();
            redraw();
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (!tracking) {
            int delta = (short)HIWORD(wp);
            if ((wheel_delta < 0 && delta > 0) || (wheel_delta > 0 && delta < 0)) { wheel_delta = 0; }
            wheel_delta += delta;
            if (wheel_delta >= WHEEL_DELTA || wheel_delta <= -WHEEL_DELTA) {
                int steps = wheel_delta / WHEEL_DELTA;
                wheel_delta %= WHEEL_DELTA;
                if (island.expanded && island.page == NOTIFICATIONS) { scroll_notices(-steps); }
                else if (!island.expanded && (LOWORD(wp) & MK_SHIFT)) { wheel(delta); }
                else if (!island.expanded && delta < 0) { act(A_OPEN, -1); }
                else if (island.expanded && delta > 0 && !(LOWORD(wp) & MK_SHIFT)) { act(A_COLLAPSE, -1); }
            }
        }
        return 0;
    case WM_CONTEXTMENU:
        menu();
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        if (island.hwnd) { refresh_display(); }
        return 0;
    case WM_DPICHANGED:
        if (!tracking && !moving && area_ready) {
            PostMessageW(hwnd, WM_DISPLAYCHANGE, 0, 0);
        }
        return 0;
    case WM_POWERBROADCAST:
        if (island.hwnd && wp == PBT_APMRESUMEAUTOMATIC) { refresh_display(); }
        island.now = wall_ms();
        sample_power(1);
        tick(0);
        redraw();
        return TRUE;
    case WM_TIMECHANGE:
        if (island.alarm_due && island.alarm_daily && island.alarm_due > wall_ms()) {
            unsigned long long next = next_alarm(island.alarm_minute, wall_ms());
            if (next) {
                island.alarm_due = next;
                save_settings();
            }
        }
        tick(1);
        return 0;
    case FOREGROUND_MSG:
        island.now = wall_ms();
        if (GetForegroundWindow() != hwnd) {
            prevent_hide = 0;
        }
        foreground();
        check_full();
        repair_overlay();
        if (island.expanded && island.page == HOME) {
            redraw();
        }
        return 0;
    case MSG_VOLUME:
        island.volume.percent = (int)wp;
        island.volume.muted = (int)lp;
        island.volume.available = 1;
        if (island.slider_action != A_VOLUME_TRACK) { show_volume_popup(1); }
        return 0;
    case MSG_REBIND_AUDIO:
        if (island.slider_action) { ReleaseCapture(); }
        audio_rebind();
        audio_read(&island.volume);
        if (mixer_visible) {
            island.media.mixer.available = 0;
            mixer_pending = 0;
            ++mixer_serial;
            media_request(MEDIA_REFRESH, 0);
        }
        redraw();
        return 0;
    case MSG_MIX_VOLUME:
        if (mixer_visible && mixer_pending && (unsigned)wp == mixer_serial) {
            island.media.mixer.percent = LOWORD(lp);
            island.media.mixer.muted = HIWORD(lp) & 1;
            island.media.mixer.available = (HIWORD(lp) & 2) != 0;
            mixer_pending = 0;
            if (!island.media.mixer.available && island.slider_action == A_MEDIA_VOLUME) { ReleaseCapture(); }
            redraw();
        }
        return 0;
    case MSG_DISK:
        island.disk = (int)wp - 1;
        if (stats_page() || (!island.expanded && island.metric == METRIC_DISK)) { redraw(); }
        return 0;
#ifdef EDGE_STORE_MSIX
    case MSG_NOTICE_CHANGED:
        if (island.notices.enabled) { windows_notices_refresh(); }
        return 0;
    case MSG_NOTICES: {
        NoticeBatch *batch = (NoticeBatch *)lp;
        NoticeFeed *feed = &island.notices;
        int changed, before = feed->unread;
        if (!feed->enabled || feed->status == NOTICES_PENDING) {
            HeapFree(GetProcessHeap(), 0, batch);
            return 0;
        }
        changed = feed->status != batch->status;
        feed->status = batch->status;
        if (batch->status == NOTICES_UNAVAILABLE && feed->windows) {
            HeapFree(GetProcessHeap(), 0, batch);
        } else {
            if (batch->status != NOTICES_ALLOWED && feed->detail.kind == NOTICE_WINDOWS) {
                feed->detail_open = 0;
                ZeroMemory(&feed->detail, sizeof(Notice));
            }
            changed |= notice_merge(feed, batch);
        }
        if (changed || before != feed->unread) {
            discard_transition();
            if (!moving && !tracking) { layout(1); }
            redraw();
        }
        return 0;
    }
    case EDGE_STORE_STARTUP_RESULT: {
        int was_toggle = store_startup_pending == 2;
        store_startup_pending = 0;
        if (wp == 1 || wp == 2) { island.startup = wp == 2; }
        if (store_startup_toggle_queued) {
            store_startup_toggle_queued = 0;
            store_startup_request(1);
        }
        if (island.page == OPTIONS) { redraw(); }
        if (was_toggle && !lp) {
            MessageBoxW(hwnd, TR(L"Could not change startup. Check Settings > Apps > Startup in Windows, or try again.",
                                L"无法更改开机启动。请检查 Windows 设置 > 应用 > 启动，或重试。"), PRODUCT, MB_ICONINFORMATION);
        }
        return 0;
    }
#endif
    case SHOW_MSG:
        reveal();
        return 0;
    case TRAY_MSG:
        if (lp == WM_RBUTTONUP) {
            menu();
        } else if (lp == WM_LBUTTONUP) {
            if (island.expanded && !island.hidden) {
                act(A_COLLAPSE, -1);
            } else {
                reveal();
            }
        }
        return 0;
    case MSG_MEDIA: {
        Media *m = (Media *)lp;
        HBITMAP old = island.media.cover;
        int before = compact_activity(), playing = island.media.playing, cover_changed = m->cover_changed;
        if (m->session_changed) {
            mixer_pending = 0;
            ++mixer_serial;
            if (island.slider_action == A_MEDIA_VOLUME && slider_uses_mixer) { ReleaseCapture(); }
        } else if (mixer_pending || (island.slider_action == A_MEDIA_VOLUME && !slider_uses_mixer)) {
            m->mixer = island.media.mixer;
        }
        if (!mixer_visible) { m->mixer.available = 0; }
        if (m->playing && (!island.media.playing || m->session_changed || lstrcmpW(m->title, island.media.title))) {
            island.compact_choice = CHOICE_AUTO;
        }
        if (m->cover_changed) {
            if (old) {
                DeleteObject(old);
            }
        } else {
            m->cover = old;
        }
        island.media = *m;
        HeapFree(GetProcessHeap(), 0, m);
        if (cover_changed || before != compact_activity()) { discard_transition(); }
        if (!moving && !tracking) {
            layout(1);
        }
        sync_wave_timer();
        cadence();
        if (island.expanded ? (island.page == HOME || island.page == MUSIC) :
                (before != compact_activity() || compact_activity() == CAPSULE_MEDIA ||
                 (timer_active(&island.focus_timer) && (cover_changed || playing != island.media.playing)))) {
            redraw();
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_MAIN);
        KillTimer(hwnd, TIMER_FULLSCREEN);
        KillTimer(hwnd, TIMER_MOTION);
        KillTimer(hwnd, TIMER_WAVE);
        KillTimer(hwnd, TIMER_VOLUME);
        KillTimer(hwnd, TIMER_COMPACT_FADE);
        cancel_drag_frame();
#ifdef EDGE_STORE_MSIX
        KillTimer(hwnd, TIMER_NOTICE_ACCESS);
        windows_notices_stop();
#endif
        notice_release(&island.notices);
        if (tray_ready) {
            Shell_NotifyIconW(NIM_DELETE, &tray);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR args, int show)
{
    WNDCLASSW cl;
    MSG msg;
    HANDLE single;
    GdiStart start = {1, NULL, FALSE, FALSE};
    int status;
    (void)previous;
    (void)args;
    (void)show;
    single = CreateMutexW(NULL, FALSE, L"Local\\EdgeIsland.Overlay.1");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND h = FindWindowW(CLASS_NAME, NULL);
        if (h) {
            PostMessageW(h, SHOW_MSG, 0, 0);
        }
        CloseHandle(single);
        return 0;
    }
    island.language = ui_language();
    if (GdiplusStartup(&gdip, &start, NULL)) {
        MessageBoxW(NULL, TR(L"Could not start the Windows graphics service.", L"无法启动 Windows 图形服务。"), PRODUCT, MB_ICONERROR);
        return 1;
    }
    load_settings();
    read_effects();
    island.cpu = island.ram = island.disk = island.battery = island.ac = -1;
    island.dpi = 96;
    island.now = wall_ms();
    sample_power(0);
    monitors();
    scale();
    island.expanded = island.first && !island.hover_expand;
    island.page = HOME;
    ZeroMemory(&cl, sizeof cl);
    cl.lpfnWndProc = window_proc;
    cl.hInstance = instance;
    cl.lpszClassName = CLASS_NAME;
    cl.hCursor = LoadCursorW(NULL, IDC_ARROW);
    cl.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    RegisterClassW(&cl);
    island.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, CLASS_NAME, PRODUCT, WS_POPUP,
                                  0, 0, 1, 1, NULL, NULL, instance, NULL);
    if (!island.hwnd) {
        MessageBoxW(NULL, TR(L"Could not create the desktop overlay.", L"无法建立灵动岛窗口。"), PRODUCT, MB_ICONERROR);
        return 2;
    }
    taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
#ifdef EDGE_STORE_MSIX
    store_startup_request(0);
    if (island.notices.enabled && !windows_notices_start(island.hwnd)) {
        island.notices.status = NOTICES_UNAVAILABLE;
    }
#endif
    layout(0);
    tray_icon();
    audio_start(island.hwnd);
    audio_read(&island.volume);
    media_started = media_start(island.hwnd);
    fg_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, foreground_event, 0, 0,
                              WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    foreground();
    sample_stats();
    tick(1);
    if (!island.hidden) {
        show_overlay();
        sync_pointer();
    }
    if (island.first) {
        save_settings();
    }
    while ((status = GetMessageW(&msg, NULL, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (fg_hook) {
        UnhookWinEvent(fg_hook);
    }
    if (media_started) {
        media_stop();
    }
    disk_stop();
    if (island.media.cover) {
        DeleteObject(island.media.cover);
    }
    audio_stop();
    draw_release();
    GdiplusShutdown(gdip);
    if (single) {
        CloseHandle(single);
    }
    return status < 0 ? 1 : 0;
}
#ifdef EDGE_FREESTANDING
void edge_entry(void)
{
    ExitProcess((UINT)WinMain(GetModuleHandleW(NULL), NULL, NULL, SW_SHOW));
}
#endif
