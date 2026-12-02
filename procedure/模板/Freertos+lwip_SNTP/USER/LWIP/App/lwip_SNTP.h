#ifndef __LWIP_SNTP_H
#define __LWIP_SNTP_H

#include "main.h"

typedef struct NX_SNTP_DATE_TIME_STRUCT
{
		uint32_t     year;
		uint32_t     month;
		uint32_t     day;
		uint32_t     hour;
		uint32_t     minute;
		uint32_t     second;
		uint32_t     millisecond;                                               /* This is the fraction part of the NTP time data. */
		uint32_t     time_zone;                                                 /* NTP time is represented in Coordinated Universal Time (UTC). */
		uint32_t     leap_year;                                                 /* Indicates if current time is in a leap year. */

} SNTP_DATE_TIME;

void lwip_SNTP_func(void);

#endif
