#ifndef EDGE_MEDIA_H
#define EDGE_MEDIA_H
#include "audio.h"
enum MediaCommand { MEDIA_REFRESH, MEDIA_TOGGLE, MEDIA_PREV, MEDIA_NEXT, MEDIA_SEEK,
                    MEDIA_MIX_LEVEL, MEDIA_MIX_MUTE };
typedef struct {
    int available, playing, paused, can_play, can_pause, can_toggle, can_prev, can_next, can_seek;
    int service_ok, cover_changed, events_ok, session_changed, needs_retry;
    unsigned session_id;
    AudioLevel mixer;
    long long begin, end, position, min_seek, max_seek;
    unsigned long long observed;
    double rate;
    wchar_t title[256], artist[180];
    HBITMAP cover; /* Ownership transfers to the window via PostMessage. */
} Media;
int media_start(HWND hwnd);
void media_request(int command, int fraction);
int media_mixer_request(int command, int value, unsigned session_id, unsigned serial);
void media_mixer_visible(int yes);
void media_suspend(int yes);
void media_stop(void);
#endif
