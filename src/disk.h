#ifndef EDGE_DISK_H
#define EDGE_DISK_H
#include "platform.h"

#define MSG_DISK (WM_APP + 8)
void disk_request(HWND window);
void disk_stop(void);
#endif
