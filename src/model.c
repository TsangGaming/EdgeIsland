#include "model.h"

int fullscreen_covers_monitor(Box client, Box monitor, int windowed)
{
    return !windowed && monitor.w > 0 && monitor.h > 0 && client.x <= monitor.x && client.y <= monitor.y &&
           (long long)client.x + client.w >= (long long)monitor.x + monitor.w &&
           (long long)client.y + client.h >= (long long)monitor.y + monitor.h;
}
static wchar_t fold_ascii(wchar_t c)
{
    return c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c;
}
static int same_executable(const wchar_t *a, const wchar_t *b)
{
    if (!a || !b) { return 0; }
    while (*a && *b && fold_ascii(*a) == fold_ascii(*b)) { ++a; ++b; }
    return !*a && !*b;
}
int fullscreen_app_exempt(const wchar_t *executable)
{
    static const wchar_t *const exempt[] = {
        /* Browsers: F11 and browser-hosted video must not trigger game hiding. */
        L"chrome.exe", L"msedge.exe", L"firefox.exe", L"brave.exe", L"opera.exe",
        L"vivaldi.exe", L"chromium.exe", L"waterfox.exe", L"floorp.exe", L"librewolf.exe",
        L"zen.exe", L"arc.exe", L"iexplore.exe",
        /* Common video and media players. */
        L"vlc.exe", L"mpv.exe", L"mpvnet.exe", L"potplayer.exe", L"potplayermini64.exe",
        L"mpc-hc.exe", L"mpc-hc64.exe", L"mpc-be.exe", L"mpc-be64.exe", L"wmplayer.exe",
        L"video.ui.exe", L"microsoft.media.player.exe", L"kodi.exe", L"plex.exe",
        L"jellyfinmediaplayer.exe",
        /* Presentation and meeting apps commonly use full-screen layouts. */
        L"powerpnt.exe", L"teams.exe", L"ms-teams.exe", L"zoom.exe", L"obs64.exe"
    };
    unsigned i;
    for (i = 0; i < sizeof exempt / sizeof exempt[0]; ++i) {
        if (same_executable(executable, exempt[i])) { return 1; }
    }
    return 0;
}

int bounded(int x, int lo, int hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}
int rounded_coverage(int w, int h, int radius, int x, int y)
{
    int dx, dy, i, j, covered = 0, radius_sq = 64 * radius * radius;
    if (x < 0 || y < 0 || x >= w || y >= h) { return 0; }
    if (x >= w - radius) { x = w - 1 - x; }
    if (y >= h - radius) { y = h - 1 - y; }
    if (x >= radius || y >= radius) { return 255; }
    dx = 8 * (radius - x);
    dy = 8 * (radius - y);
    if ((dx - 1) * (dx - 1) + (dy - 1) * (dy - 1) <= radius_sq) { return 255; }
    if ((dx - 7) * (dx - 7) + (dy - 7) * (dy - 7) > radius_sq) { return 0; }
    /* Four evenly spaced samples in each direction give transparent edge pixels. */
    for (j = dy - 7; j < dy; j += 2) {
        for (i = dx - 7; i < dx; i += 2) { covered += i * i + j * j <= radius_sq; }
    }
    return (covered * 255 + 8) / 16;
}
static int distance(int a, int b)
{
    return a < b ? b - a : a - b;
}
Box anchored(Box work, int w, int h, int m, int locked, Anchor a)
{
    Box b;
    int along = bounded(a.fraction, 0, 10000);
    int sw = bounded(work.w - w - 2 * m, 0, 1000000), sh = bounded(work.h - h - 2 * m, 0, 1000000);
    b.w = w;
    b.h = h;
    if (locked) {
        a.edge = TOP;
        along = 5000;
    }
    b.x = work.x + m;
    b.y = work.y + m;
    if (a.edge == TOP || a.edge == BOTTOM) {
        b.x += (int)((long long)sw *along / 10000);
        if (a.edge == BOTTOM) {
            b.y += sh;
        }
    } else {
        b.y += (int)((long long)sh *along / 10000);
        if (a.edge == RIGHT_EDGE) {
            b.x += sw;
        }
    }
    return b;
}
Anchor nearest_edge(Box r, int x, int y, int w, int h, int m)
{
    int dx = bounded(r.w - w - 2 * m, 0, 1000000), dy = bounded(r.h - h - 2 * m, 0, 1000000);
    int sx = r.x + m, sy = r.y + m;
    int d[4] = {distance(y, sy), distance(x, sx + dx), distance(y, sy + dy), distance(x, sx)};
    Anchor a = {TOP, 5000};
    int i, span, pos;
    for (i = 1; i < 4; i++) if (d[i] < d[a.edge]) {
            a.edge = i;
        }
    span = (a.edge == TOP || a.edge == BOTTOM) ? dx : dy;
    pos = (a.edge == TOP || a.edge == BOTTOM) ? x - sx : y - sy;
    if (span) {
        a.fraction = (int)((long long)bounded(pos, 0, span) * 10000 / span);
    }
    return a;
}
int inward_distance(int edge, int dx, int dy)
{
    switch (edge) {
    case BOTTOM: return -dy;
    case LEFT_EDGE: return dx;
    case RIGHT_EDGE: return -dx;
    default: return dy;
    }
}
int drag_gesture(int edge, int dx, int dy, int locked, int can_pull, int force_move)
{
    int inward = inward_distance(edge, dx, dy);
    int along = edge == TOP || edge == BOTTOM ? dx : dy;
    if (distance(dx, 0) < 6 && distance(dy, 0) < 6) {
        return G_PENDING;
    }
    if (can_pull && (!force_move || locked) && inward >= 6 && inward >= distance(along, 0)) {
        return G_PULL;
    }
    return locked ? G_IGNORE : G_MOVE;
}
static int mix(int a, int b, int t)
{
    return a + (int)(((long long)b - a) * t / 1000);
}
Box interpolate_box(Box from, Box to, int amount)
{
    int t = bounded(amount, 0, 1000);
    Box b = {mix(from.x, to.x, t), mix(from.y, to.y, t),
             mix(from.w, to.w, t), mix(from.h, to.h, t)};
    return b;
}
int smoothstep(int amount)
{
    int t = bounded(amount, 0, 1000);
    return t * t * (3000 - 2 * t) / 1000000;
}
int panel_motion_progress(int amount, int opening)
{
    int t = bounded(amount, 0, 1000), left = 1000 - t;
    int ease_out = 1000 - left * left * left / 1000000;
    int eased = smoothstep(t);
    /* Closing eases in and out. Opening adds a little velocity at the start. */
    return opening ? (ease_out + 3 * eased) / 4 : eased;
}
int wave_height(unsigned long long ms, int bar)
{
    static const unsigned periods[] = {630, 835, 990, 715, 905};
    static const unsigned phases[] = {48, 271, 712, 440, 134};
    static const int peaks[] = {13, 19, 22, 16, 18};
    int i = bounded(bar, 0, 4);
    unsigned half = periods[i] / 2;
    unsigned pos = (unsigned)((ms % periods[i] + phases[i]) % periods[i]);
    int level = (int)((pos < half ? pos : periods[i] - pos) * 256 / half);
    level = level * level * (768 - 2 * level) / 65536;
    return 3 + (peaks[i] - 3) * level / 256;
}
void timer_select(Timer *t, int minutes)
{
    timer_set_duration(t, bounded(minutes, 1, 180) * 60);
}
void timer_set_duration(Timer *t, int seconds)
{
    t->state = READY;
    t->duration = bounded(seconds, 1, TIMER_MAX_SECONDS);
    t->minutes = (t->duration + 59) / 60;
    t->remaining = t->duration;
    t->deadline = 0;
}
void timer_edit_duration(Timer *t, int seconds, unsigned long long now)
{
    int state = t->state;
    timer_set_duration(t, seconds);
    if (state == RUNNING) {
        timer_toggle(t, now);
    } else if (state == PAUSED) {
        t->state = PAUSED;
    }
}
void clock_entry_select(ClockEntry *entry, int field, int value)
{
    if (!entry->active) {
        entry->part[0] = value / 60;
        entry->part[1] = value % 60;
        entry->digits[0] = entry->part[0] >= 100 ? 3 : 2;
        entry->digits[1] = 2;
        entry->invalid = 0;
    }
    entry->active = 1;
    entry->field = field;
    entry->replace = 1;
}
int clock_entry_digit(ClockEntry *entry, int digit, int alarm)
{
    int field = entry->field, limit = alarm || field == 1 ? 2 : 3;
    if (entry->replace) { clock_entry_erase(entry, 1); }
    if (entry->digits[field] == limit) { return 0; }
    entry->part[field] = entry->part[field] * 10 + digit;
    ++entry->digits[field];
    entry->invalid = 0;
    return 1;
}
void clock_entry_erase(ClockEntry *entry, int all)
{
    int field = entry->field;
    if (all || entry->replace) {
        entry->part[field] = entry->digits[field] = 0;
    } else if (entry->digits[field]) {
        entry->part[field] /= 10;
        --entry->digits[field];
    }
    entry->replace = entry->invalid = 0;
}
int clock_entry_value(const ClockEntry *entry, int alarm)
{
    int total = entry->part[0] * 60 + entry->part[1];
    if (!entry->digits[0] || !entry->digits[1] || entry->part[1] > 59 ||
        (alarm ? entry->part[0] > 23 : total < 1 || total > TIMER_MAX_SECONDS)) {
        return -1;
    }
    return total;
}
int timer_left(const Timer *t, unsigned long long now)
{
    unsigned long long ms;
    if (t->state != RUNNING) {
        return t->remaining;
    }
    if (t->deadline <= now) {
        return 0;
    }
    ms = t->deadline - now;
    return ms > TIMER_MAX_SECONDS * 1000ULL ? TIMER_MAX_SECONDS : (int)((ms + 999) / 1000);
}
void timer_toggle(Timer *t, unsigned long long now)
{
    if (t->state == RUNNING) {
        t->remaining = timer_left(t, now);
        t->state = t->remaining ? PAUSED : FINISHED;
        t->deadline = 0;
    } else {
        if (t->state != PAUSED) {
            t->remaining = t->duration;
        }
        t->deadline = now + (unsigned long long)t->remaining * 1000;
        t->state = RUNNING;
    }
}
int timer_tick(Timer *t, unsigned long long now)
{
    if (t->state == RUNNING && !timer_left(t, now)) {
        t->state = FINISHED;
        t->remaining = 0;
        t->deadline = 0;
        return 1;
    }
    return 0;
}
int timer_active(const Timer *t)
{
    return t->state == RUNNING || t->state == PAUSED;
}
int timer_extend(Timer *t, int seconds, unsigned long long now)
{
    if (!timer_active(t) || !timer_left(t, now)) { return 0; }
    seconds = bounded(seconds, 0, TIMER_MAX_SECONDS - t->duration);
    t->duration += seconds;
    t->minutes = (t->duration + 59) / 60;
    if (t->state == RUNNING) {
        t->deadline += seconds * 1000ULL;
    } else {
        t->remaining += seconds;
    }
    return seconds;
}
unsigned long long stopwatch_elapsed(const Stopwatch *watch, unsigned long long now)
{
    return watch->elapsed + (watch->running && now >= watch->started ? now - watch->started : 0);
}
void stopwatch_toggle(Stopwatch *watch, unsigned long long now)
{
    if (watch->running) {
        watch->elapsed = stopwatch_elapsed(watch, now);
    } else {
        watch->started = now;
    }
    watch->running = !watch->running;
}
int side_edge(int edge)
{
    return edge == LEFT_EDGE || edge == RIGHT_EDGE;
}
static Box along_edge(int pos, int len, int across, int vertical)
{
    int cross = ((vertical ? CAPSULE_V_WIDTH : CAPSULE_H_HEIGHT) - across) / 2;
    Box box = {pos, cross, len, across};
    if (vertical) { box = (Box){cross, pos, across, len}; }
    return box;
}
CompactLayout compact_layout(int length, int vertical, int bell, unsigned tools, int badge, int cover, int available)
{
    CompactLayout layout = {0};
    const int step = CAPSULE_BUBBLE + CAPSULE_GAP;
    int slots = !!badge + !!bell + !!cover + !!(tools & 1u) + !!(tools & 2u) + !!(tools & 4u);
    int pos = 0, i, max_length = vertical ? PANEL_H : PANEL_W;
    int body = available > 0 ? available - slots * step : bounded(length, 1, max_length - slots * step);
    body = bounded(body, 1, max_length - slots * step);
    if (badge) {
        layout.badge = along_edge(pos, CAPSULE_BUBBLE, CAPSULE_BUBBLE, vertical);
        pos += step;
    }
    if (bell) {
        layout.bell = along_edge(pos, CAPSULE_BUBBLE, CAPSULE_BUBBLE, vertical);
        pos += step;
    }
    layout.body = along_edge(pos, body, vertical ? CAPSULE_V_WIDTH : CAPSULE_H_HEIGHT, vertical);
    pos += body;
    for (i = 0; i < 3; ++i) {
        if (tools & (1u << i)) {
            pos += CAPSULE_GAP;
            layout.tools[i] = along_edge(pos, CAPSULE_BUBBLE, CAPSULE_BUBBLE, vertical);
            pos += CAPSULE_BUBBLE;
        }
    }
    if (cover) {
        pos += CAPSULE_GAP;
        layout.cover = along_edge(pos, CAPSULE_BUBBLE, CAPSULE_BUBBLE, vertical);
        pos += CAPSULE_BUBBLE;
    }
    layout.w = vertical ? CAPSULE_V_WIDTH : pos;
    layout.h = vertical ? pos : CAPSULE_H_HEIGHT;
    return layout;
}
int slider_percent(int position, int start, int length)
{
    if (length <= 0) { return 0; }
    return (bounded(position - start, 0, length) * 100 + length / 2) / length;
}
int cpu_load(unsigned long long i, unsigned long long k, unsigned long long u,
             unsigned long long oi, unsigned long long ok, unsigned long long ou)
{
    unsigned long long total, idle;
    if (k < ok || u < ou || i < oi) {
        return -1;
    }
    total = (k - ok) + (u - ou);
    idle = i - oi;
    if (!total || idle > total) {
        return -1;
    }
    return (int)(((total - idle) * 100 + total / 2) / total);
}
