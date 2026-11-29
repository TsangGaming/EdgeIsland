#ifndef EDGE_ISLAND_H
#define EDGE_ISLAND_H
#include "media.h"
#include "language.h"
#include "notices.h"
enum Page { HOME, MUSIC, FOCUS, PERFORMANCE, OPTIONS, NOTIFICATIONS };
enum CompactChoice { CHOICE_AUTO, CHOICE_MEDIA, CHOICE_TIMER, CHOICE_CLOCK };
enum Action { A_NONE, A_HOME, A_MUSIC, A_FOCUS, A_PERF, A_OPTIONS, A_COLLAPSE, A_PREVIOUS, A_PLAY, A_NEXT,
              A_SEEK, A_5, A_15, A_25, A_50, A_TIMER, A_RESET, A_CENTER, A_EDGE, A_ECO, A_FULLSCREEN, A_SOUND,
              A_MUSIC_CLOCK, A_STARTUP, A_MONITOR, A_QUIT, A_OPEN, A_HOVER_MODE, A_MANUAL_MODE,
              A_LANGUAGE_EN, A_LANGUAGE_ZH, A_TOOL_TIMER, A_TOOL_ALARM, A_TOOL_STOPWATCH,
              A_CLOCK_FIRST, A_CLOCK_SECOND, A_CLOCK_SAVE, A_CLOCK_CANCEL, A_ALARM_DAILY,
              A_ALARM_TOGGLE, A_WATCH_TOGGLE, A_WATCH_RESET, A_NOTICES, A_NOTICE_ACCESS,
              A_NOTICE_BACK, A_NOTICE_MARK, A_NOTICE_UP, A_NOTICE_DOWN, A_NOTICE_ROW0, A_NOTICE_ROW1, A_NOTICE_ROW2,
              A_TOOL_FOCUS, A_FOCUS_ADD, A_FOCUS_COVER, A_METRIC_OPEN, A_METRIC_OFF, A_METRIC_CPU, A_METRIC_RAM, A_METRIC_DISK,
              A_VOLUME_TRACK, A_MEDIA_VOLUME, A_MEDIA_MUTE,
              A_NOTICE_REFRESH, A_NOTICE_SETTINGS, A_DOCK_LEFT, A_DOCK_RIGHT
            };
typedef struct {
    int id, x, y, w, h, vertical;
} Hit;
typedef struct {
    HWND hwnd;
    int dpi, expanded, page, locked, eco, hide_full, sound, hidden, compact_choice;
    int cpu, ram, disk, metric, battery, ac, power_notice, first, hover, keyboard;
    int music_clock, startup, effects, hover_expand, language, foreground_explorer;
    AudioLevel volume;
    int volume_popup, compact_fading, compact_alpha;
    int slider_action, slider_value;
    int graph[48], graph_count;
    unsigned long long ram_used, ram_total, fg_start, power_until, now;
    wchar_t foreground[128], device[32];
    Anchor anchor;
    Timer timer, focus_timer;
    Stopwatch stopwatch;
    ClockEntry clock_entry;
    int clock_tool, alarm_minute, alarm_daily;
    unsigned long long alarm_due;
    NoticeFeed notices;
    Media media;
    Hit hits[40];
    int hit_count;
    Box frame;
} Island;
extern Island island;
void paint_island(HDC target, int width, int height, const RECT *dirty);
int present_island(const RECT *dirty);
int wave_area(RECT *area);
int compact_vertical(void);
int compact_frame(int width, int height);
CompactLayout compact_geometry(int length);
HRGN compact_region(const CompactLayout *layout);
void discard_transition(void);
int capture_compact(void);
void invalidate_compact(void);
void forget_fonts(void);
int hit_test(int x, int y);
int compact_activity(void);
unsigned active_clock_tools(void);
void draw_release(void);
#endif
