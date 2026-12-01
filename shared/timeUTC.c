/***********************************************************************/
/*                                                                     */
/*  FILE        : timeUTC.c   	                                       */
/*  DATE        : 23.07.2008				                                   */
/*  DESCRIPTION : Datums Routinen                                      */
/*  CPU TYPE    : H8/3052BF                                            */
/*  Created			: D.Meyer                                              */
/*  Rev.        : 1.0                                            			 */
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/


#include <string.h>

//device_hw

//shared
#include "utils.h"
#include "seriell.h"
#include "rtc.h"
#include <timeUTC.h>

#define LEAPYEAR(year)          (!((year) % 4) && (((year) % 100) || !((year) % 400)))
#define YEARSIZE(year)          (LEAPYEAR(year) ? 366 : 365)
#define YEAR0                   1900
#define EPOCH_YR                1970
#define SECS_DAY                (24L * 60L * 60L)

#define TIME_MAX                2147483647L

int _daylight = 0;                  // Non-zero if daylight savings time is used
long _dstbias = 0;                  // Offset for Daylight Saving Time
long _timezone = 0;                 // Difference in seconds between GMT and local time

const int _ytab[2][12] = 
{
  {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31},
  {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}
};

void UTC2local(tm_t *date) {
	uint8_t hours_to_add = 0;

	if (is_summertime(date))
		hours_to_add = 2;
	else
		hours_to_add = 1;

	tmUnix_t tmUnix_t_time = GetUxTimeFromDt(date);

	tmUnix_t_time += 60 * 60 * hours_to_add;
	date = GetDtFromUxTime(&tmUnix_t_time, date);
}

tm_t *GetDtFromUxTime(const tmUnix_t *ux_timeStamp, tm_t *tmbuf)
{
	tmUnix_t time = *ux_timeStamp;
  unsigned long dayclock, dayno;
  int year = EPOCH_YR;

  dayclock = (unsigned long) time % SECS_DAY;
  dayno = (unsigned long) time / SECS_DAY;

  tmbuf->tm_sec = dayclock % 60;
  tmbuf->tm_min = (dayclock % 3600) / 60;
  tmbuf->tm_hour = dayclock / 3600;
  tmbuf->tm_wday = (dayno + 4) % 7; // Day 0 was a thursday
  while (dayno >= (unsigned long) YEARSIZE(year))
  {
    dayno -= YEARSIZE(year);
    year++;
  }
  tmbuf->tm_year = year - YEAR0;
  tmbuf->tm_yday = dayno;
  tmbuf->tm_mon = 0;
  while (dayno >= (unsigned long) _ytab[LEAPYEAR(year)][tmbuf->tm_mon])
  {
    dayno -= _ytab[LEAPYEAR(year)][tmbuf->tm_mon];
    tmbuf->tm_mon++;
  }
  tmbuf->tm_mday = dayno + 1;
  tmbuf->tm_isdst = 0;

/*
  printDbgInt("tmbuf->tm_year ",tmbuf->tm_year,4);
  printDbgInt("tmbuf->tm_mon  ",tmbuf->tm_mon,2);
  printDbgInt("tmbuf->tm_mday ",tmbuf->tm_mday,2);
  printDbgInt("tmbuf->tm_hour ",tmbuf->tm_hour,2);
  printDbgInt("tmbuf->tm_min  ",tmbuf->tm_min,2);
  printDbgInt("tmbuf->tm_sec  ",tmbuf->tm_sec,2);
*/
  return tmbuf;
}

tmUnix_t GetUxTimeFromDt(tm_t *tmbuf)					// UNIX GMT Time   27.07.2023 14:55 ==>  1690469700     ohne Beruecksichtigung der Zeitzone
{
  long day, year;
//  int tm_year;
//  int yday, month;
  long tm_year;
  long yday, month;
  /*unsigned*/ long seconds;
  int overflow;
  long dst;

  tmbuf->tm_min += tmbuf->tm_sec / 60;
  tmbuf->tm_sec %= 60;
  if (tmbuf->tm_sec < 0) 
  {
    tmbuf->tm_sec += 60;
    tmbuf->tm_min--;
  }
  tmbuf->tm_hour += tmbuf->tm_min / 60;
  tmbuf->tm_min = tmbuf->tm_min % 60;
  if (tmbuf->tm_min < 0) 
  {
    tmbuf->tm_min += 60;
    tmbuf->tm_hour--;
  }
  day = tmbuf->tm_hour / 24;
  tmbuf->tm_hour= tmbuf->tm_hour % 24;
  if (tmbuf->tm_hour < 0) 
  {
    tmbuf->tm_hour += 24;
    day--;
  }
  tmbuf->tm_year += tmbuf->tm_mon / 12;
  tmbuf->tm_mon %= 12;
  if (tmbuf->tm_mon < 0) 
  {
    tmbuf->tm_mon += 12;
    tmbuf->tm_year--;
  }
  day += (tmbuf->tm_mday - 1);
  while (day < 0) 
  {
    if(--tmbuf->tm_mon < 0) 
    {
      tmbuf->tm_year--;
      tmbuf->tm_mon = 11;
    }
    day += _ytab[LEAPYEAR(YEAR0 + tmbuf->tm_year)][tmbuf->tm_mon];
  }
  while (day >= _ytab[LEAPYEAR(YEAR0 + tmbuf->tm_year)][tmbuf->tm_mon]) 
  {
    day -= _ytab[LEAPYEAR(YEAR0 + tmbuf->tm_year)][tmbuf->tm_mon];
    if (++(tmbuf->tm_mon) == 12) 
    {
      tmbuf->tm_mon = 0;
      tmbuf->tm_year++;
    }
  }
  tmbuf->tm_mday = day + 1;
  year = EPOCH_YR;
  if (tmbuf->tm_year < year - YEAR0) return (tmUnix_t) -1;
  seconds = 0;
  day = 0;                      // Means days since day 0 now
  overflow = 0;

  // Assume that when day becomes negative, there will certainly
  // be overflow on seconds.
  // The check for overflow needs not to be done for leapyears
  // divisible by 400.
  // The code only works when year (1970) is not a leapyear.
  tm_year = tmbuf->tm_year + YEAR0;

  if (TIME_MAX / 365 < tm_year - year) overflow++;
  day = (tm_year - year) * 365;
  if (TIME_MAX - day < (tm_year - year) / 4 + 1) overflow++;
  day += (tm_year - year) / 4 + ((tm_year % 4) && tm_year % 4 < year % 4);
  day -= (tm_year - year) / 100 + ((tm_year % 100) && tm_year % 100 < year % 100);
  day += (tm_year - year) / 400 + ((tm_year % 400) && tm_year % 400 < year % 400);

  yday = month = 0;
  while (month < tmbuf->tm_mon)
  {
    yday += _ytab[LEAPYEAR(tm_year)][month];
    month++;
  }
  yday += (tmbuf->tm_mday - 1);
  if (day + yday < 0) overflow++;
  day += yday;

  tmbuf->tm_yday = yday;
  tmbuf->tm_wday = (day + 4) % 7;               // Day 0 was thursday (4)

  seconds = ((tmbuf->tm_hour * 60L) + tmbuf->tm_min) * 60L + tmbuf->tm_sec;

  if ((TIME_MAX - seconds) / SECS_DAY < day) overflow++;
  seconds += day * SECS_DAY;

  // Now adjust according to timezone and daylight saving time
  if (((_timezone > 0) && (TIME_MAX - _timezone < seconds))
      || ((_timezone < 0) && (seconds < -_timezone)))
          overflow++;
  seconds += _timezone;

  if (tmbuf->tm_isdst)
    dst = _dstbias;
  else 
    dst = 0;

  if (dst > seconds) overflow++;        // dst is always non-negative
  seconds -= dst;

  if (overflow) return (tmUnix_t) -1;

  if ((tmUnix_t) seconds != seconds) return (tmUnix_t) -1;
  return (tmUnix_t) seconds;
}


GetStrFromUxTime (const tmUnix_t *ux_timeStamp, char* s)
{
	tm_t tb1;
	tm_t* tb;

	tb = GetDtFromUxTime(ux_timeStamp, &tb1);
	TimeDt2Str(tb, s);   // Date Time Record to String
 }

tmUnix_t GetUxTimeFromStr(char* s)
{
	tm_t tb;
	TimeStr2Dt(&tb, s);    // "10.09.2018 13:35:00"  to Date Time Record
	return GetUxTimeFromDt(&tb);    // Return Unix Timestamp
}

bool CheckTimestring(char* sTime)//check Format "01.02.2025 12:25:53"
{//                  01234567890123456789
	//char sTime[] = {"01.01.2000 00:00:00"};
	char sCheck[]={0,0,0};
	uint8_t cCheck=0;
	//CommTxString(COM1, "\r CheckTime:");//
	if(strlen(sTime)<16) return 0;//auch ohne Sekunde???
	//CommTxChar(COM1, '0');//
	memcpy(sCheck, &sTime[0],2); cCheck=atoibf(sCheck, 10);if((cCheck>31)||(cCheck<1) ) return false;//Tag
	//CommTxChar(COM1, '1');//
	memcpy(sCheck, &sTime[3],2); cCheck=atoibf(sCheck, 10);if((cCheck>12)||(cCheck<1) ) return false;//Monat
	//CommTxChar(COM1, '2');//
	memcpy(sCheck, &sTime[8],2); cCheck=atoibf(sCheck, 10);if(cCheck>99) return false;//Jahr
	//CommTxChar(COM1, '3');//
	memcpy(sCheck, &sTime[11],2); cCheck=atoibf(sCheck, 10);if(cCheck>23) return false;//Stunde
	//CommTxChar(COM1, '4');//
	memcpy(sCheck, &sTime[14],2); cCheck=atoibf(sCheck, 10);if(cCheck>59) return false;//Minute
	//CommTxChar(COM1, '5');//
	memcpy(sCheck, &sTime[17],2); cCheck=atoibf(sCheck, 10);if(cCheck>59) return false;//Sekunde
	//CommTxChar(COM1, '6');//
	return true;
}
