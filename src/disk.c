#include "disk.h"

#ifdef __TINYC__
typedef HANDLE PDH_HQUERY;
typedef HANDLE PDH_HCOUNTER;
typedef struct {
    DWORD CStatus;
    double doubleValue;
} PDH_FMT_COUNTERVALUE;
#define PDH_FMT_DOUBLE 0x200
extern LONG WINAPI PdhOpenQueryW(LPCWSTR, DWORD_PTR, PDH_HQUERY *);
extern LONG WINAPI PdhAddEnglishCounterW(PDH_HQUERY, LPCWSTR, DWORD_PTR, PDH_HCOUNTER *);
extern LONG WINAPI PdhCollectQueryData(PDH_HQUERY);
extern LONG WINAPI PdhGetFormattedCounterValue(PDH_HCOUNTER, DWORD, DWORD *, PDH_FMT_COUNTERVALUE *);
extern LONG WINAPI PdhCloseQuery(PDH_HQUERY);
#else
#include <pdh.h>
#endif

static HANDLE worker, wake;
static volatile LONG stopping;

static DWORD WINAPI disk_loop(void *window)
{
    PDH_HQUERY query = NULL;
    PDH_HCOUNTER counter = NULL;
    unsigned long long retry = 0;
    int primed = 0, failures = 0, previous = -1;
    while (WaitForSingleObject(wake, INFINITE) == WAIT_OBJECT_0 && !stopping) {
        unsigned long long now = GetTickCount64();
        int active = -1;
        PDH_FMT_COUNTERVALUE value;
        if (now < retry) { continue; }
        if (!query && (PdhOpenQueryW(NULL, 0, &query) ||
                PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\% Idle Time", 0, &counter))) {
            failures = 3;
        } else if (!PdhCollectQueryData(query)) {
            if (primed && !PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, NULL, &value) &&
                    value.CStatus <= 1 && value.doubleValue >= 0.0 && value.doubleValue <= 100.0) {
                active = bounded((int)(100.5 - value.doubleValue), 0, 100);
                failures = 0;
            } else if (primed) {
                ++failures;
            }
            primed = 1;
        } else {
            ++failures;
        }
        if (failures >= 3) {
            if (query) { PdhCloseQuery(query); }
            query = NULL;
            primed = failures = 0;
            retry = now + 30000;
        }
        if (active != previous && !stopping) {
            PostMessageW((HWND)window, MSG_DISK, (WPARAM)(active + 1), 0);
            previous = active;
        }
    }
    if (query) { PdhCloseQuery(query); }
    return 0;
}

void disk_request(HWND window)
{
    if (!worker) {
        wake = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (wake) {
            worker = CreateThread(NULL, 0, disk_loop, window, 0, NULL);
            if (!worker) {
                CloseHandle(wake);
                wake = NULL;
            }
        }
    }
    if (worker) { SetEvent(wake); }
}

void disk_stop(void)
{
    if (worker) {
        InterlockedExchange(&stopping, 1);
        SetEvent(wake);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
        CloseHandle(wake);
    }
}
