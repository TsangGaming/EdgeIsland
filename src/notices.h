#ifndef EDGE_NOTICES_H
#define EDGE_NOTICES_H
#include "platform.h"

#define MSG_NOTICES (WM_APP + 21)
#define MSG_NOTICE_CHANGED (WM_APP + 22)
#define NOTICE_ROWS 3
enum NoticeStatus { NOTICES_OFF, NOTICES_PENDING, NOTICES_ALLOWED, NOTICES_DENIED, NOTICES_UNAVAILABLE };
enum NoticeKind { NOTICE_WINDOWS, NOTICE_TIMER, NOTICE_ALARM, NOTICE_MISSED_ALARM, NOTICE_FOCUS };

typedef struct {
    UINT id;
    unsigned long long time;
    int kind, seen;
    wchar_t app[80], title[180], body[900];
} Notice;

typedef struct {
    int status, count;
    Notice items[1];
} NoticeBatch;

typedef struct {
    NoticeBatch *windows;
    Notice *local;
    int local_count, local_capacity, unread, scroll, detail_scroll, detail_limit, detail_open, status, enabled;
    Notice detail;
} NoticeFeed;

int notice_count(const NoticeFeed *feed);
const Notice *notice_at(const NoticeFeed *feed, int index);
int notice_merge(NoticeFeed *feed, NoticeBatch *batch);
void notice_add_local(NoticeFeed *feed, int kind, unsigned long long time, const wchar_t *body);
void notice_open(NoticeFeed *feed, int index);
void notice_mark_all(NoticeFeed *feed);
void notice_release(NoticeFeed *feed);

#ifdef EDGE_STORE_MSIX
int windows_notices_start(HWND window);
void windows_notices_refresh(void);
int windows_notices_ask(void);
int windows_notices_consent(void); /* Returns PENDING until Windows completes the prompt. */
void windows_notices_stop(void);
#endif
#endif
