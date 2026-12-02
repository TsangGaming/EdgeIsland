#include "../src/model.h"
#include <assert.h>
#include <stdio.h>

static void timers(void)
{
    Timer t;
    timer_select(&t, 25);
    assert(t.remaining == 1500 && t.state == READY);
    timer_toggle(&t, 10000);
    assert(t.deadline == 1510000 && timer_left(&t, 10001) == 1500);
    assert(timer_left(&t, 11250) == 1499);
    timer_toggle(&t, 12200);
    assert(t.state == PAUSED&&t.remaining == 1498);
    assert(timer_left(&t, 9000000) == 1498);
    timer_toggle(&t, 9100000);
    assert(t.state == RUNNING);
    assert(!timer_tick(&t, t.deadline - 1) && timer_left(&t, t.deadline - 1) == 1);
    assert(timer_tick(&t, t.deadline) && t.state == FINISHED&&t.remaining == 0);
    assert(!timer_tick(&t, 99999999));
    timer_toggle(&t, 0);
    assert(t.deadline == 1500000);
    timer_select(&t, 0);
    assert(t.remaining == 60);
    timer_select(&t, 999);
    assert(t.minutes == 180);
    timer_set_duration(&t, 75);
    timer_toggle(&t, 10000);
    assert(t.duration == 75 && t.deadline == 85000 && timer_left(&t, 10000) == 75);
    timer_toggle(&t, 25000);
    assert(t.remaining == 60 && t.state == PAUSED);
    timer_toggle(&t, 30000);
    assert(t.deadline == 90000 && timer_tick(&t, 90000));
    timer_toggle(&t, 100000);
    assert(t.deadline == 175000);
    assert(timer_extend(&t, 300, 101250) == 300 && t.deadline == 475000 && t.duration == 375);
    timer_toggle(&t, 101250);
    assert(timer_active(&t) && t.state == PAUSED && t.remaining == 374);
    assert(timer_extend(&t, 300, 900000) == 300 && t.remaining == 674 && t.duration == 675);
    assert(timer_extend(&t, TIMER_MAX_SECONDS, 900000) == TIMER_MAX_SECONDS - 675);
    assert(!timer_extend(&t, 300, 900000));
    timer_toggle(&t, 900000);
    assert(!timer_extend(&t, 300, t.deadline) && timer_tick(&t, t.deadline) && !timer_active(&t));
    timer_edit_duration(&t, 12, 1000);
    assert(t.state == READY && t.remaining == 12);
    timer_toggle(&t, 1000);
    timer_edit_duration(&t, 180, 2000);
    assert(t.state == RUNNING && t.duration == 180 && t.deadline == 182000);
    timer_toggle(&t, 7000);
    timer_edit_duration(&t, 29, 7000);
    assert(t.state == PAUSED && !t.deadline && timer_left(&t, 20000) == 29);
}
static void clock_tools(void)
{
    ClockEntry entry = {0};
    Stopwatch watch = {0};
    clock_entry_select(&entry, 0, 25 * 60);
    assert(clock_entry_digit(&entry, 1, 0) && clock_entry_digit(&entry, 8, 0) && clock_entry_digit(&entry, 0, 0));
    assert(!clock_entry_digit(&entry, 0, 0) && clock_entry_value(&entry, 0) == TIMER_MAX_SECONDS);
    clock_entry_select(&entry, 1, 0);
    assert(clock_entry_digit(&entry, 1, 0) && clock_entry_value(&entry, 0) == -1);
    clock_entry_erase(&entry, 1);
    assert(clock_entry_value(&entry, 0) == -1);
    assert(clock_entry_digit(&entry, 0, 0) && clock_entry_value(&entry, 0) == TIMER_MAX_SECONDS);
    entry.active = 0;
    clock_entry_select(&entry, 0, 7 * 60);
    assert(clock_entry_digit(&entry, 2, 1) && clock_entry_digit(&entry, 4, 1) && clock_entry_value(&entry, 1) == -1);
    clock_entry_erase(&entry, 0);
    assert(clock_entry_digit(&entry, 3, 1) && clock_entry_value(&entry, 1) == 23 * 60);
    clock_entry_select(&entry, 1, 0);
    assert(clock_entry_digit(&entry, 6, 1) && clock_entry_digit(&entry, 0, 1) && clock_entry_value(&entry, 1) == -1);
    stopwatch_toggle(&watch, 1000);
    assert(stopwatch_elapsed(&watch, 2234) == 1234);
    stopwatch_toggle(&watch, 2500);
    assert(stopwatch_elapsed(&watch, 9000) == 1500);
    stopwatch_toggle(&watch, 9100);
    assert(stopwatch_elapsed(&watch, 10002) == 2402);
    assert(slider_percent(-15, 10, 75) == 0);
    assert(slider_percent(10, 10, 75) == 0);
    assert(slider_percent(47, 10, 75) == 49);
    assert(slider_percent(85, 10, 75) == 100);
    assert(slider_percent(180, 10, 75) == 100);
    assert(slider_percent(47, 10, 0) == 0);
}
static void smooth_corners(void)
{
    int radius, x, y;
    for (radius = 8; radius <= 96; radius *= 2) {
        int w = radius * 4, h = radius * 2, partial = 0;
        assert(rounded_coverage(w, h, radius, 0, 0) == 0);
        assert(rounded_coverage(w, h, radius, w / 2, 0) == 255);
        assert(rounded_coverage(w, h, radius, w, 0) == 0);
        for (y = 0; y < radius; ++y) {
            for (x = 0; x < radius; ++x) {
                int a = rounded_coverage(w, h, radius, x, y);
                assert(a == rounded_coverage(w, h, radius, w - 1 - x, h - 1 - y));
                partial += a > 0 && a < 255;
            }
        }
        assert(partial >= radius);
    }
}
static void dock_geometry(void)
{
    int vertical, mask, i;
    for (vertical = 0; vertical <= 1; ++vertical) {
        for (mask = 0; mask < 64; ++mask) {
            int requested = vertical ? 106 : 316;
            CompactLayout layout = compact_layout(requested, vertical, mask & 2, (unsigned)mask >> 2 & 7,
                                                 mask & 1, mask & 32, 0);
            Box parts[] = {layout.badge, layout.bell, layout.body, layout.tools[0],
                           layout.tools[1], layout.tools[2], layout.cover};
            int last = -CAPSULE_GAP, count = 0;
            assert(layout.w <= PANEL_W && layout.h <= PANEL_H);
            assert(vertical ? layout.w == CAPSULE_V_WIDTH : layout.h == CAPSULE_H_HEIGHT);
            assert((layout.badge.w != 0) == !!(mask & 1));
            assert((layout.bell.w != 0) == !!(mask & 2));
            assert((layout.cover.w != 0) == !!(mask & 32));
            for (i = 0; i < 7; ++i) {
                Box b = parts[i];
                if (i >= 3 && i <= 5) { assert((b.w != 0) == !!(mask & (1 << (i - 1)))); }
                if (b.w) {
                    assert((vertical ? b.y : b.x) == last + CAPSULE_GAP);
                    last += CAPSULE_GAP + (vertical ? b.h : b.w);
                    ++count;
                }
            }
            assert(last == (vertical ? layout.h : layout.w) && count >= 1);
            if (vertical) {
                assert(layout.body.h == requested);
                assert(layout.body.w == CAPSULE_V_WIDTH);
            }
        }
    }
    assert(side_edge(LEFT_EDGE) && side_edge(RIGHT_EDGE) && !side_edge(TOP) && !side_edge(BOTTOM));
}
static void geometry(void)
{
    Box monitors[] = {{0, 0, 1920, 1040}, {-2560, -90, 2560, 1390}, {0, -1080, 1366, 1040}, {37, 57, 760, 520}};
    int i, e, f, size;
    for (i = 0; i < 4; i++)for (e = 0; e < 4; e++)for (f = 0; f <= 10000; f += 125)for (size = 0; size < 2; size++) {
                    Anchor a = {e, f}, actual;
                    Box r = monitors[i], b, c, locked;
                    int w = size ? 396 : 150, h = size ? 334 : 36;
                    b = anchored(r, w, h, 6, 0, a);
                    assert(b.x >= r.x + 6 && b.x + b.w <= r.x + r.w - 6);
                    assert(b.y >= r.y + 6 && b.y + b.h <= r.y + r.h - 6);
                    actual = nearest_edge(r, b.x, b.y, w, h, 6);
                    c = anchored(r, w, h, 6, 0, actual);
                    assert(c.x - b.x >= -1 && c.x - b.x <= 1 && c.y - b.y >= -1 && c.y - b.y <= 1);
                    locked = anchored(r, w, h, 6, 1, a);
                    assert(locked.x == r.x + (r.w - w) / 2 && locked.y == r.y + 6);
                }
}
static void fullscreen_visibility(void)
{
    Box display = {-1920, 0, 1920, 1080};
    assert(fullscreen_covers_monitor(display, display, 0));
    assert(!fullscreen_covers_monitor(display, display, 1));
    assert(!fullscreen_covers_monitor((Box){-1920, 0, 1920, 1040}, display, 0));
    assert(!fullscreen_covers_monitor((Box){-1919, 0, 1920, 1080}, display, 0));
    assert(!fullscreen_covers_monitor((Box){0, 0, 1920, 1080}, display, 0));
    assert(fullscreen_covers_monitor((Box){-1921, -1, 1922, 1082}, display, 0));
    assert(!fullscreen_covers_monitor(display, (Box){0, 0, 0, 0}, 0));
    /* Browser and media full-screen windows remain visible; other full-screen apps can hide. */
    assert(fullscreen_app_exempt(L"chrome.exe"));
    assert(fullscreen_app_exempt(L"MSEDGE.EXE"));
    assert(fullscreen_app_exempt(L"firefox.exe"));
    assert(fullscreen_app_exempt(L"vlc.exe"));
    assert(fullscreen_app_exempt(L"PotPlayerMini64.exe"));
    assert(fullscreen_app_exempt(L"POWERPNT.EXE"));
    assert(!fullscreen_app_exempt(L"game.exe"));
    assert(!fullscreen_app_exempt(L"unknown-player.exe"));
}
static void gestures_and_motion(void)
{
    int edge, p, i, k, varied = 0;
    Box closed = {-830, 7, 150, 36}, open = {-953, 7, PANEL_W, PANEL_H}, frame;
    for (edge = TOP; edge <= LEFT_EDGE; edge++) {
        int dx = edge == LEFT_EDGE ? 64 : edge == RIGHT_EDGE ? -64 : 0;
        int dy = edge == TOP ? 64 : edge == BOTTOM ? -64 : 0;
        assert(inward_distance(edge, dx, dy) >= PULL_OPEN_DIP);
        assert(drag_gesture(edge, dx, dy, 0, 1, 0) == G_PULL);
        assert(drag_gesture(edge, dx, dy, 0, 1, 1) == G_MOVE);
        assert(drag_gesture(edge, dx, dy, 0, 0, 0) == G_MOVE);
        assert(drag_gesture(edge, -dx, -dy, 1, 1, 0) == G_IGNORE);
        assert(drag_gesture(edge, 3, 5, 0, 1, 0) == G_PENDING);
    }
    assert(drag_gesture(TOP, 3, 20, 1, 1, 0) == G_PULL && inward_distance(TOP, 3, 20) < PULL_OPEN_DIP);
    assert(drag_gesture(TOP, 65, 5, 0, 1, 0) == G_MOVE);
    assert(drag_gesture(TOP, 65, 5, 1, 1, 0) == G_IGNORE);
    for (p = 0; p <= 1000; p++) {
        frame = interpolate_box(closed, open, p);
        assert(frame.w >= closed.w && frame.w <= open.w && frame.h >= closed.h && frame.h <= open.h);
        assert(frame.x <= closed.x && frame.x >= open.x && frame.y == open.y);
    }
    assert(interpolate_box(closed, open, -100).x == closed.x);
    assert(interpolate_box(closed, open, 1200).h == open.h);
    assert(panel_motion_progress(-1, 1) == 0 && panel_motion_progress(1001, 1) == 1000);
    assert(panel_motion_progress(45, 1) > 20 && panel_motion_progress(45, 1) < 50);
    assert(panel_motion_progress(-1, 0) == 0 && panel_motion_progress(1001, 0) == 1000);
    assert(panel_motion_progress(45, 0) > 0 && panel_motion_progress(45, 0) < 10);
    assert(panel_motion_progress(500, 0) == 500 && panel_motion_progress(950, 0) > 990);
    assert(panel_motion_progress(999, 0) < 1000);
    assert(panel_motion_progress(900, 1) > 970 && panel_motion_progress(999, 1) < 1000);
    assert(smoothstep(-20) == 0 && smoothstep(500) == 500 && smoothstep(1020) == 1000);
    for (p = 1; p <= 1000; ++p) {
        assert(panel_motion_progress(p, 1) >= panel_motion_progress(p - 1, 1));
        assert(panel_motion_progress(p, 0) >= panel_motion_progress(p - 1, 0));
    }
    for (i = 0; i < 5; i++) {
        unsigned levels = 0;
        for (k = 0; k < 5000; k += 33) {
            int height = wave_height(k, i);
            assert(height >= 3 && height <= 22);
            levels |= 1u << height;
            if (i != 0 && height != wave_height(k, 0)) { varied = 1; }
        }
        assert(levels & (levels - 1)); /* Every bar actually changes during playback. */
    }
    assert(varied);
}
int main(void)
{
    timers();
    clock_tools();
    smooth_corners();
    dock_geometry();
    geometry();
    fullscreen_visibility();
    gestures_and_motion();
    assert(cpu_load(150, 160, 140, 100, 100, 100) == 50);
    assert(cpu_load(2, 2, 0, 0, 0, 0) == 0);
    assert(cpu_load(0, 2, 1, 0, 0, 0) == 100);
    assert(cpu_load(1, 1, 1, 1, 1, 1) == -1);
    assert(cpu_load(10, 2, 1, 0, 0, 0) == -1);
    puts("Passed clock input, timer transitions, smooth corners, panel easing, dock layout and animated bars.");
    return 0;
}
