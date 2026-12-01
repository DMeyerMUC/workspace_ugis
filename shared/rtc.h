/*
 *  FILE        : rtc.h
 *	DATE        : Fri, Apr 20, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#ifndef DEVICE_HW_RTC_H_
#define DEVICE_HW_RTC_H_

#include <r_rtc_rx_if.h>
#include "timeUTC.h"
#include "syscon.h"

extern rtc_err_t err_rtc;
extern rtc_init_t rtc_i;
extern tm_t init_time, alarm_time, current_time;
extern char szRtcTime[21];

extern void InitRtc(void);
extern void ReadTimeRTC(void);
extern void CheckRtcTime(void);

extern void SetTimeRtcTest(void);
extern void SetTimeFromBMZ(tmUnix_t timestamp);
extern void SetTimeFromSyscon(uint8_t time[6]);

extern void TimeDt2Str(tm_t *tb, char* s);	 // DateTimeRecord to String
extern void TimeStr2Dt(tm_t *tb, char *s);   // String to DateTimeRecord
extern void Time2UGISBus( tm_t *myTimeStamp);//aktuelle Zeit um UGIS verteilen
extern bool is_summertime(tm_t *t);

extern bool TimeUpdate;
#endif /* DEVICE_HW_RTC_H_ */
