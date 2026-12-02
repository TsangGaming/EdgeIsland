#ifndef EDGE_MODEL_H
#define EDGE_MODEL_H
#include <stddef.h>

enum Edge { TOP, RIGHT_EDGE, BOTTOM, LEFT_EDGE };
enum TimerState { READY, RUNNING, PAUSED, FINISHED };
#define TIMER_MAX_SECONDS (3 * 60 * 60)
typedef struct {
    int x, y, w, h;
} Box;
typedef struct {
    int edge, fraction;
} Anchor; /* position along edge, 0..10000 */
enum Gesture { G_PENDING, G_PULL, G_MOVE, G_IGNORE };
#define PULL_OPEN_DIP 42
#define PULL_TRAVEL_DIP 156
typedef struct {
    int state, minutes, remaining, duration;
    unsigned long long deadline;
} Timer;
typedef struct {
    unsigned long long elapsed, started;
    int running;
} Stopwatch;
enum ClockTool { TOOL_TIMER, TOOL_ALARM, TOOL_STOPWATCH, TOOL_FOCUS };
typedef struct {
    int active, field, replace, invalid;
    int part[2], digits[2];
} ClockEntry;
enum CompactMetric { METRIC_OFF, METRIC_CPU, METRIC_RAM, METRIC_DISK };
enum CapsuleActivity { CAPSULE_CLOCK, CAPSULE_MEDIA, CAPSULE_TIMER, CAPSULE_POWER, CAPSULE_VOLUME, CAPSULE_FOCUS };
#define CAPSULE_H_HEIGHT 36
#define CAPSULE_V_WIDTH 48
#define CAPSULE_BUBBLE 32
#define CAPSULE_GAP 6
typedef struct {
    Box body, badge, bell, tools[3], cover;
    int w, h;
} CompactLayout;
#define PANEL_W 396
#define PANEL_H 334
int bounded(int x, int lo, int hi);
Box anchored(Box work, int w, int h, int margin, int locked, Anchor where);
int fullscreen_covers_monitor(Box client, Box monitor, int windowed);
int fullscreen_app_exempt(const wchar_t *executable);
Anchor nearest_edge(Box work, int x, int y, int w, int h, int margin);
int inward_distance(int edge, int dx, int dy);
int drag_gesture(int edge, int dx, int dy, int locked, int can_pull, int force_move);
Box interpolate_box(Box from, Box to, int amount); /* 0..1000 */
int smoothstep(int amount); /* 0..1000 */
int panel_motion_progress(int amount, int opening);
int wave_height(unsigned long long ms, int bar);
void timer_select(Timer *timer, int minutes);
void timer_set_duration(Timer *timer, int seconds);
void timer_edit_duration(Timer *timer, int seconds, unsigned long long now);
int timer_left(const Timer *timer, unsigned long long now);
void timer_toggle(Timer *timer, unsigned long long now);
int timer_tick(Timer *timer, unsigned long long now);
int timer_active(const Timer *timer);
int timer_extend(Timer *timer, int seconds, unsigned long long now);
void clock_entry_select(ClockEntry *entry, int field, int value);
int clock_entry_digit(ClockEntry *entry, int digit, int alarm);
void clock_entry_erase(ClockEntry *entry, int all);
int clock_entry_value(const ClockEntry *entry, int alarm);
unsigned long long stopwatch_elapsed(const Stopwatch *watch, unsigned long long now);
void stopwatch_toggle(Stopwatch *watch, unsigned long long now);
int side_edge(int edge);
CompactLayout compact_layout(int length, int vertical, int bell, unsigned tools, int badge, int cover, int available);
int rounded_coverage(int w, int h, int radius, int x, int y);
int slider_percent(int position, int start, int length);
int cpu_load(unsigned long long idle, unsigned long long kernel, unsigned long long user,
             unsigned long long old_idle, unsigned long long old_kernel, unsigned long long old_user);
#endif
