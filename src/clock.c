#include "clock.h"

unsigned long long next_alarm(int minute, unsigned long long now)
{
    SYSTEMTIME local, utc;
    FILETIME file;
    unsigned long long date;
    int i;
    GetLocalTime(&local);
    local.wHour = (WORD)(minute / 60);
    local.wMinute = (WORD)(minute % 60);
    local.wSecond = local.wMilliseconds = 0;
    if (!SystemTimeToFileTime(&local, &file)) { return 0; }
    date = ft64(file);
    /* Advance in local calendar days. Each day is converted to UTC independently for DST. */
    for (i = 0; i < 3; i++, date += 864000000000ULL) {
        unsigned long long due;
        file.dwLowDateTime = (DWORD)date;
        file.dwHighDateTime = (DWORD)(date >> 32);
        if (FileTimeToSystemTime(&file, &local) && TzSpecificLocalTimeToSystemTime(NULL, &local, &utc) &&
            SystemTimeToFileTime(&utc, &file)) {
            due = ft64(file) / 10000;
            if (due > now) { return due; }
        }
    }
    return 0;
}
