/* Render through the shipping GDI renderer into a real 32-bit Windows DIB.
   The fake media session is confined to this test executable. */
#include "../src/island.h"
#include <stdlib.h>
Island island;
typedef struct { UINT version; void *hook; BOOL no_thread, no_codecs; } GdiStart;
extern int WINAPI GdiplusStartup(ULONG_PTR *, const GdiStart *, void *);
extern void WINAPI GdiplusShutdown(ULONG_PTR);

static void check(int ok, const char *message)
{
    if (!ok) { fprintf(stderr, "%s\n", message); exit(1); }
}
static unsigned digest(const DWORD *pixels, int stride, RECT r)
{
    unsigned out = 2166136261u;
    int x, y;
    for (y = r.top; y < r.bottom; y++) {
        for (x = r.left; x < r.right; x++) {
            out = (out ^ pixels[y * stride + x]) * 16777619u;
        }
    }
    return out;
}
static int dip(int n) { return MulDiv(n, island.dpi, 96); }
static RECT capsule_rect(void)
{
    CompactLayout layout = compact_geometry(0);
    return (RECT){0, 0, dip(layout.w), dip(layout.h)};
}
static int center_hit(Box b)
{
    return hit_test(b.x + b.w / 2, b.y + b.h / 2);
}
static NoticeBatch *test_notice(UINT id, unsigned long long time)
{
    NoticeBatch *batch = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *batch);
    check(batch != NULL, "Could not allocate test notification");
    batch->status = NOTICES_ALLOWED;
    batch->count = 1;
    batch->items[0].id = id;
    batch->items[0].time = time;
    return batch;
}
static void draw(HDC dc, int width, int height, const RECT *r)
{
    island.frame.w = width;
    island.frame.h = height;
    paint_island(dc, width, height, r);
    GdiFlush();
}
static void verify_dpi(int dpi)
{
    RECT pill, full, wave, outside, clock, intermediate, title, cover;
    BITMAPINFO info = {0};
    HDC dst = CreateCompatibleDC(NULL), screen = GetDC(NULL);
    HGDIOBJ original;
    HBITMAP dib;
    DWORD *pixels, *art_pixels;
    int w, h, i, changed = 0, hits;
    unsigned initial, other, paused, visible_clock, first_title, fallback, english_settings;
    CompactLayout geometry;
    HRGN region;
    island.dpi = dpi;
    island.expanded = 0;
    island.language = UI_ENGLISH;
    island.page = MUSIC;
    island.media.available = island.media.playing = island.music_clock = island.effects = 1;
    island.locked = 1;
    copy_text(island.media.title, COUNT(island.media.title), L"Local playback");
    w = dip(PANEL_W);
    h = dip(PANEL_H);
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    dib = CreateDIBSection(screen, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    check(dst && screen && dib && pixels, "GDI render target unavailable");
    original = SelectObject(dst, dib);
    full = (RECT){0, 0, w, h};
    island.timer.state = PAUSED;
    check(compact_activity() == 1, "An active song lost to a background timer");
    island.compact_choice = CHOICE_TIMER;
    check(compact_activity() == 1, "Playing music lost to a previously selected timer");
    island.media.playing = 0;
    check(compact_activity() == CAPSULE_MEDIA, "Pausing music exposed the background timer");
    island.media.available = 0;
    check(compact_activity() == CAPSULE_TIMER, "Closing the media session did not restore the timer");
    island.media.available = 1;
    island.media.playing = 1;
    island.compact_choice = CHOICE_AUTO;
    island.timer.state = READY;
    island.media.playing = 0;
    island.alarm_due = 1;
    island.power_notice = 1;
    island.power_until = 1000;
    check(compact_activity() == CAPSULE_MEDIA && compact_geometry(0).tools[1].w,
          "A background alarm or power event replaced paused music");
    timer_select(&island.focus_timer, 25);
    timer_toggle(&island.focus_timer, island.now);
    check(compact_activity() == CAPSULE_FOCUS && !compact_geometry(0).cover.w,
          "Focus did not take priority over paused music");
    timer_set_duration(&island.focus_timer, 1500);
    island.alarm_due = island.power_until = island.power_notice = 0;
    island.media.playing = 1;
    pill = capsule_rect();
    draw(dst, pill.right, pill.bottom, &pill);
    check(hit_test(10, 15) == A_OPEN && wave_area(&wave), "Missing compact media hitbox or bars");
    title = (RECT){dip(43), 0, dip(203), pill.bottom};
    cover = (RECT){dip(10), dip(6), dip(34), dip(30)};
    first_title = digest(pixels, w, title);
    fallback = digest(pixels, w, cover);
    copy_text(island.media.title, COUNT(island.media.title), L"Nevada");
    info.bmiHeader.biWidth = 128;
    info.bmiHeader.biHeight = -128;
    island.media.cover = CreateDIBSection(screen, &info, DIB_RGB_COLORS, (void **)&art_pixels, NULL, 0);
    check(island.media.cover && art_pixels, "Cannot create album art fixture");
    for (i = 0; i < 128*128; i++) { art_pixels[i] = 0x003a9c8b; }
    draw(dst, pill.right, pill.bottom, &pill);
    check(digest(pixels, w, title) != first_title, "Changing tracks did not change the compact song title");
    check(digest(pixels, w, cover) != fallback, "Compact capsule did not draw the supplied artwork");
    island.expanded = 1;
    draw(dst, pill.right, pill.bottom, &pill);
    check(hit_test(10, 15) == A_OPEN, "First expanding frame flashed the full header into a closed capsule");
    island.expanded = 0;
    outside = (RECT){0, 0, wave.left, pill.bottom};
    initial = digest(pixels, w, wave);
    other = digest(pixels, w, outside);
    for (i = 0; i < 10 && !changed; i++) {
        Sleep(45);
        draw(dst, pill.right, pill.bottom, &wave);
        changed = initial != digest(pixels, w, wave);
    }
    check(changed && other == digest(pixels, w, outside), "Playing indicator did not animate in isolation");
    island.media.playing = 0;
    draw(dst, pill.right, pill.bottom, &pill);
    paused = digest(pixels, w, wave);
    Sleep(60);
    draw(dst, pill.right, pill.bottom, &pill);
    check(!wave_area(&wave) && paused == digest(pixels, w, wave), "Paused indicator moved");
    island.media.playing = 1;
    island.effects = 0;
    draw(dst, pill.right, pill.bottom, &pill);
    paused = digest(pixels, w, wave);
    Sleep(70);
    draw(dst, pill.right, pill.bottom, &wave);
    check(paused == digest(pixels, w, wave), "Reduced motion should keep the indicator steady");
    island.effects = 1;
    island.timer.state = RUNNING;
    island.alarm_due = 1;
    island.stopwatch.running = 1;
    island.compact_choice = CHOICE_TIMER;
    pill = capsule_rect();
    draw(dst, pill.right, pill.bottom, &pill);
    geometry = compact_geometry(0);
    check(compact_activity() == CAPSULE_MEDIA && !geometry.bell.w && hit_test(60, 18) == A_OPEN,
          "Running clock tools showed a bell with no unread alerts");
    check(center_hit(geometry.tools[0]) == A_TOOL_TIMER && center_hit(geometry.tools[1]) == A_TOOL_ALARM &&
          center_hit(geometry.tools[2]) == A_TOOL_STOPWATCH && wave_area(&wave) && wave.right < dip(geometry.tools[0].x),
          "Clock controls overlap the playback animation or are not clickable");
    region = compact_region(&geometry);
    check(region && PtInRegion(region, dip(18), dip(18)) &&
          !PtInRegion(region, dip(geometry.body.w + 3), dip(18)) &&
          PtInRegion(region, dip(geometry.tools[0].x + 16), dip(18)), "The horizontal widgets lack click-through gaps");
    DeleteObject(region);
    island.locked = 0;
    island.anchor.edge = LEFT_EDGE;
    pill = capsule_rect();
    geometry = compact_geometry(0);
    draw(dst, pill.right, pill.bottom, &pill);
    check(pill.right == dip(CAPSULE_V_WIDTH) && pill.bottom > pill.right && wave_area(&wave) &&
          center_hit(geometry.tools[0]) == A_TOOL_TIMER && center_hit(geometry.tools[1]) == A_TOOL_ALARM &&
          center_hit(geometry.tools[2]) == A_TOOL_STOPWATCH, "Vertical artwork or attached tools disappeared");
    title = (RECT){0, dip(41), pill.right, dip(57)};
    first_title = digest(pixels, w, title);
    copy_text(island.media.title, COUNT(island.media.title), L"A completely different title");
    draw(dst, pill.right, pill.bottom, &pill);
    check(first_title == digest(pixels, w, title) &&
          (pixels[dip(22) * w + dip(CAPSULE_V_WIDTH / 2)] & 0xffffff) == 0x003a9c8b,
          "A vertical layout displayed the song title or lost its artwork");
    region = compact_region(&geometry);
    check(region && !PtInRegion(region, dip(28), dip(geometry.body.h + 3)) &&
          PtInRegion(region, dip(28), dip(geometry.tools[0].y + 16)), "The vertical widgets lack click-through gaps");
    DeleteObject(region);
    island.hwnd = CreateWindowExW(WS_EX_LAYERED, L"STATIC", NULL, WS_POPUP, 0, 0, 1, 1,
                                  NULL, NULL, GetModuleHandleW(NULL), NULL);
    check(island.hwnd && present_island(NULL), "Could not present the per-pixel alpha capsule");
    {
        RECT composited;
        check(GetClientRect(island.hwnd, &composited) && composited.right == pill.right &&
              composited.bottom == pill.bottom, "The composited capsule did not adopt its target dimensions");
    }
    DestroyWindow(island.hwnd);
    island.hwnd = NULL;
    island.anchor.edge = RIGHT_EDGE;
    intermediate = (RECT){0, 0, dip(120), pill.bottom};
    draw(dst, intermediate.right, intermediate.bottom, &intermediate);
    check(island.hit_count == 0, "Side opening rendered clickable controls during the transition");
    island.anchor.edge = TOP;
    island.locked = 1;
    island.timer.state = READY;
    island.alarm_due = 0;
    island.stopwatch.running = 0;
    island.compact_choice = CHOICE_AUTO;
    intermediate = (RECT){0, 0, dip(330), dip(110)};
    draw(dst, intermediate.right, intermediate.bottom, &intermediate);
    check(island.hit_count == 0, "Transition exposed inactive panel buttons");
    draw(dst, w, h, &full);
    check(hit_test(272, 28) == A_OPTIONS, "Fully pulled panel reverted to the capsule before release");
    island.expanded = 1;
    draw(dst, w, h, &full);
    check(hit_test(272, 28) == A_OPTIONS && wave_area(&wave), "Expanded media header or bars missing");
    clock = (RECT){dip(265), dip(61), dip(333), dip(87)};
    visible_clock = digest(pixels, w, clock);
    island.music_clock = 0;
    draw(dst, w, h, &full);
    check(visible_clock != digest(pixels, w, clock) && compact_geometry(0).w == 260,
          "Music clock switch did not affect layout");
    island.expanded = 0;
    pill = capsule_rect();
    draw(dst, pill.right, pill.bottom, &pill);
    check(wave_area(&wave) && digest(pixels, w, cover) != fallback, "Removing the clock also removed media");
    initial = digest(pixels, w, wave);
    changed = 0;
    for (i = 0; i < 10 && !changed; i++) {
        Sleep(45);
        draw(dst, pill.right, pill.bottom, &wave);
        changed = initial != digest(pixels, w, wave);
    }
    check(changed, "Compact animation failed after closing the panel with the clock disabled");
    island.metric = METRIC_DISK;
    island.disk = 64;
    timer_select(&island.focus_timer, 25);
    timer_toggle(&island.focus_timer, island.now);
    pill = capsule_rect();
    geometry = compact_geometry(0);
    draw(dst, pill.right, pill.bottom, &pill);
    check(compact_activity() == CAPSULE_FOCUS && !wave_area(&wave) &&
          center_hit(geometry.badge) == A_METRIC_OPEN && center_hit(geometry.cover) == A_FOCUS_COVER,
          "Focused playback did not leave one stats badge and one cover");
    GdiFlush();
    {
        Box art = geometry.cover;
        int cx = dip(art.x + 2), cy = dip(art.y + 2), cw = dip(art.x + art.w - 2) - cx;
        int ch = dip(art.y + art.h - 2) - cy, x, y, blended = 0;
        int radius = (cw < ch ? cw : ch) / 2;
        for (y = 0; y < radius; ++y) {
            for (x = 0; x < radius; ++x) {
                int a = rounded_coverage(cw, ch, radius, x, y);
                DWORD color = pixels[(cy + y) * w + cx + x] & 0xffffff;
                blended += a > 0 && a < 255 && color != 0x003a9c8b && color != 0x001e2534;
            }
        }
        check(blended >= radius, "The small cover has no fractionally blended edge");
    }
    check((pixels[dip(18) * w + dip(geometry.cover.x + 16)] & 0x00ffffff) == 0x003a9c8b &&
          (pixels[dip(5) * w + dip(geometry.cover.x + 3)] & 0x00ffffff) != 0x003a9c8b,
          "The Focus artwork was not clipped to a circle");
    check(capture_compact(), "Could not capture the outgoing capsule");
    island.volume = (AudioLevel){55, 0, 1};
    island.volume_popup = 1;
    island.compact_fading = 1;
    island.compact_alpha = 35;
    pill = capsule_rect();
    draw(dst, pill.right, pill.bottom, &pill);
    initial = digest(pixels, w, pill);
    island.compact_alpha = 220;
    draw(dst, pill.right, pill.bottom, &pill);
    check(initial != digest(pixels, w, pill) && island.hit_count == 0, "Volume fade did not blend two capsules");
    island.compact_fading = 0;
    draw(dst, pill.right, pill.bottom, &pill);
    check(hit_test(150, 18) == A_VOLUME_TRACK, "Volume rail did not take pointer input");
    island.locked = 0;
    island.anchor.edge = RIGHT_EDGE;
    pill = capsule_rect();
    geometry = compact_geometry(0);
    draw(dst, pill.right, pill.bottom, &pill);
    check(hit_test(28, geometry.body.y + 48) == A_VOLUME_TRACK, "The vertical volume rail is not draggable");
    island.locked = 1;
    island.anchor.edge = TOP;
    island.volume_popup = 0;
    timer_set_duration(&island.focus_timer, 1500);
    island.metric = METRIC_OFF;
    island.expanded = 1;
    island.page = MUSIC;
    island.media.can_prev = island.media.can_next = island.media.can_toggle = 1;
    draw(dst, w, h, &full);
    check(hit_test(126, 204) == A_PREVIOUS && hit_test(197, 203) == A_PLAY &&
          hit_test(270, 204) == A_NEXT && hit_test(249, 285) == A_MEDIA_VOLUME &&
          hit_test(154, 285) == A_MEDIA_MUTE && hit_test(58, 257) == A_NONE && hit_test(100, 313) == A_NONE,
          "Media controls or the cleared space have incorrect hit targets");
    island.page = FOCUS;
    for (i = TOOL_TIMER; i <= TOOL_FOCUS; ++i) {
        island.clock_tool = i;
        draw(dst, w, h, &full);
        check((hit_test(125, 128) == A_CLOCK_FIRST) == (i != TOOL_STOPWATCH) &&
              (hit_test(270, 128) == A_CLOCK_SECOND) == (i != TOOL_STOPWATCH),
              "An inline clock input has a missing or unexpected number hit target");
        if (i != TOOL_STOPWATCH) {
            clock_entry_select(&island.clock_entry, 0, 30);
            draw(dst, w, h, &full);
            check(hit_test(330, 175) == A_CLOCK_SAVE && hit_test(247, 175) == A_CLOCK_CANCEL,
                  "Inline clock editor did not expose its actions");
            island.clock_entry.active = 0;
        }
    }
    island.page = OPTIONS;
    draw(dst, w, h, &full);
    check(hit_test(345, 252) == A_MUSIC_CLOCK && hit_test(344, 276) == A_STARTUP && !wave_area(&wave),
          "Settings hitboxes or animation visibility incorrect");
    hits = island.hit_count;
    check(hits >= 12, "Missing settings controls");
    check(hit_test(165, 122) == A_HOVER_MODE && hit_test(300, 122) == A_MANUAL_MODE, "Missing expansion mode controls");
    check(hit_test(165, 152) == A_LANGUAGE_EN && hit_test(300, 152) == A_LANGUAGE_ZH, "Missing language controls");
    check(hit_test(333, 300) == A_METRIC_DISK && hit_test(155, 300) == A_METRIC_OFF,
          "Missing disk and Off controls for the stats badge");
    check(hit_test(322, 26) != A_NOTICES && hit_test(210, 323) == A_NOTICES,
          "Empty notification bell appeared or the history shortcut disappeared");
    clock = (RECT){dip(23), dip(139), dip(104), dip(164)};
    english_settings = digest(pixels, w, clock);
    island.language = UI_SIMPLIFIED_CHINESE;
    draw(dst, w, h, &full);
    check(digest(pixels, w, clock) != english_settings && hit_test(300, 152) == A_LANGUAGE_ZH,
          "Switching to Chinese did not update the Settings text in place");
    island.language = UI_ENGLISH;
    draw(dst, w, h, &full);
    check(digest(pixels, w, clock) == english_settings, "Switching back did not restore English");
    island.page = NOTIFICATIONS;
    notice_add_local(&island.notices, NOTICE_TIMER, 10000, NULL);
    notice_add_local(&island.notices, NOTICE_ALARM, 20000, L"07:00");
    notice_add_local(&island.notices, NOTICE_TIMER, 30000, NULL);
    notice_add_local(&island.notices, NOTICE_TIMER, 40000, NULL);
    draw(dst, w, h, &full);
    check(island.notices.unread == 4 && hit_test(325, 311) == A_NOTICE_DOWN &&
          hit_test(90, 180) == A_NOTICE_ROW1, "Unread list or scrolling controls are missing");
    island.notices.scroll = 1;
    notice_open(&island.notices, 2);
    draw(dst, w, h, &full);
    check(island.notices.unread == 3 && island.notices.detail.kind == NOTICE_ALARM &&
          hit_test(40, 65) == A_NOTICE_BACK, "Reading the alarm did not update the notification panel");
    notice_mark_all(&island.notices);
    check(island.notices.unread == 0 && notice_count(&island.notices) == 4, "Mark read dismissed a notification");
    draw(dst, w, h, &full);
    check(hit_test(321, 26) != A_NOTICES, "Reading the last notice did not hide the bell");
    notice_merge(&island.notices, test_notice(50, 45000));
    check(notice_at(&island.notices, 0)->kind == NOTICE_WINDOWS && island.notices.unread == 1,
          "Windows and local notifications did not appear in time order");
    notice_open(&island.notices, 0);
    check(!notice_merge(&island.notices, test_notice(50, 45000)) &&
          island.notices.unread == 0, "Refreshing a Windows notification lost its read state");
    notice_merge(&island.notices, test_notice(50, 50000));
    check(island.notices.unread == 1 && notice_count(&island.notices) == 5,
          "A reused Windows notification ID hid a newer message");
    notice_release(&island.notices);
    DeleteObject(island.media.cover);
    island.media.cover = NULL;
    SelectObject(dst, original);
    DeleteObject(dib);
    DeleteDC(dst);
    ReleaseDC(NULL, screen);
    draw_release();
}
int main(void)
{
    ULONG_PTR gdip;
    GdiStart init = {1, NULL, FALSE, FALSE};
    check(!GdiplusStartup(&gdip, &init, NULL), "Could not start GDI+");
    verify_dpi(96);
    verify_dpi(144);
    verify_dpi(192);
    GdiplusShutdown(gdip);
    puts("Playback, inline clock controls, desktop compositing and hitboxes rendered at 100%, 150% and 200% DPI.");
    return 0;
}
