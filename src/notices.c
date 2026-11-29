#include "notices.h"

int notice_count(const NoticeFeed *feed)
{
    return feed->local_count + (feed->windows ? feed->windows->count : 0);
}

static const Notice *item_at(const NoticeFeed *feed, int index)
{
    Notice *system = feed->windows ? feed->windows->items : NULL;
    int system_count = feed->windows ? feed->windows->count : 0, a = 0, b = 0;
    /* Each source is sorted newest first. */
    if (index < 0 || index >= notice_count(feed)) { return NULL; }
    for (;;) {
        int local = a < feed->local_count &&
                    (b >= system_count || feed->local[a].time >= system[b].time);
        if (!index--) { return local ? &feed->local[a] : &system[b]; }
        if (local) { a++; } else { b++; }
    }
}

const Notice *notice_at(const NoticeFeed *feed, int index)
{
    return item_at(feed, index);
}

static void recount(NoticeFeed *feed)
{
    int i, count = 0;
    for (i = 0; i < feed->local_count; i++) { count += !feed->local[i].seen; }
    if (feed->windows) {
        for (i = 0; i < feed->windows->count; i++) { count += !feed->windows->items[i].seen; }
    }
    feed->unread = count;
    feed->scroll = bounded(feed->scroll, 0, bounded(notice_count(feed) - NOTICE_ROWS, 0, notice_count(feed)));
}

int notice_merge(NoticeFeed *feed, NoticeBatch *batch)
{
    NoticeBatch *past = feed->windows;
    int i, j;
    if (batch && past) {
        for (i = 0; i < batch->count; i++) {
            Notice *notice = &batch->items[i];
            for (j = 0; j < past->count; j++) {
                const Notice *old = &past->items[j];
                if (old->id == notice->id && old->time == notice->time) {
                    notice->seen = old->seen;
                    break;
                }
            }
        }
        if (batch->count == past->count && !memcmp(batch->items, past->items, batch->count * sizeof(Notice))) {
            HeapFree(GetProcessHeap(), 0, batch);
            return 0;
        }
    }
    if (!batch && !past) { return 0; }
    feed->windows = batch;
    if (past) { HeapFree(GetProcessHeap(), 0, past); }
    recount(feed);
    return 1;
}

void notice_add_local(NoticeFeed *feed, int kind, unsigned long long time, const wchar_t *body)
{
    int i = 0, count = feed->local_count;
    if (count == feed->local_capacity) {
        int capacity = count ? count + 16 : 16;
        SIZE_T bytes = (SIZE_T)capacity * sizeof(Notice);
        HANDLE heap = GetProcessHeap();
        Notice *items = feed->local ? HeapReAlloc(heap, 0, feed->local, bytes) : HeapAlloc(heap, 0, bytes);
        if (!items) { return; }
        feed->local = items;
        feed->local_capacity = capacity;
    }
    while (i < count && feed->local[i].time > time) { i++; }
    if (i < count) { memmove(&feed->local[i + 1], &feed->local[i], (count - i) * sizeof(Notice)); }
    ZeroMemory(&feed->local[i], sizeof(Notice));
    feed->local[i].kind = kind;
    feed->local[i].time = time;
    copy_text(feed->local[i].body, COUNT(feed->local[i].body), body);
    feed->local_count++;
    recount(feed);
}

void notice_open(NoticeFeed *feed, int index)
{
    Notice *notice = (Notice *)item_at(feed, index);
    if (notice) {
        if (!notice->seen) { feed->unread--; }
        notice->seen = 1;
        feed->detail = *notice;
        feed->detail_scroll = feed->detail_limit = 0;
        feed->detail_open = 1;
    }
}

void notice_mark_all(NoticeFeed *feed)
{
    int i;
    for (i = 0; i < feed->local_count; i++) { feed->local[i].seen = 1; }
    if (feed->windows) {
        for (i = 0; i < feed->windows->count; i++) { feed->windows->items[i].seen = 1; }
    }
    feed->unread = 0;
}

void notice_release(NoticeFeed *feed)
{
    HANDLE heap = GetProcessHeap();
    if (feed->windows) { HeapFree(heap, 0, feed->windows); }
    if (feed->local) { HeapFree(heap, 0, feed->local); }
    ZeroMemory(feed, sizeof *feed);
}
