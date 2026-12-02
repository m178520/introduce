#ifndef __PRINT_H
#define __PRINT_H

#include "main.h"

#define LOG_USE_RTC 0

void  RTC_LOG_Printf(const char *fmt, ...);
void DispTaskInfo(void);

#endif

