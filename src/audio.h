#ifndef EDGE_AUDIO_H
#define EDGE_AUDIO_H
#include "platform.h"
#define MSG_VOLUME (WM_APP+5)
#define MSG_REBIND_AUDIO (WM_APP+6)
#define MSG_MIX_VOLUME (WM_APP+7)
typedef struct { int percent, muted, available; } AudioLevel;
void audio_start(HWND window);
void audio_rebind(void);
void audio_stop(void);
void audio_read(AudioLevel *level);
void audio_set(int value, int mute_action, AudioLevel *level);
/* The media worker owns the mixer COM objects. */
void audio_mixer_read(const wchar_t *source, AudioLevel *level);
void audio_mixer_set(int value, int mute_action, AudioLevel *level);
void audio_mixer_close(void);
#endif
