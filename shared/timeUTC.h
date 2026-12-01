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

#ifndef DEVICE_HW_TIMEUTC_H_
#define DEVICE_HW_TIMEUTC_H_

#include "r_rtc_rx_if.h"


typedef long tmUnix_t;



// #define difftime(time2, time1) ((double)((time2) - (time1)))

#ifdef  __cplusplus
extern "C" {
#endif

// Macht je nach Datum Sommer- oder Winterzeit aus UTC
void UTC2local(tm_t *date);

extern tm_t *GetDtFromUxTime(const tmUnix_t *ux_timeStamp, tm_t *tmbuf);  // DateTimeRecord from UnixTimeStamp
extern GetStrFromUxTime (const tmUnix_t *ux_timeStamp, char* s);					// String         from UnixTimeStamp
extern tmUnix_t GetUxTimeFromDt(tm_t *tmbuf);															// UnixTimeStamp  from DateTimeRecord
extern tmUnix_t GetUxTimeFromStr(char* s);																// UnixTimeStamp  from String
extern bool CheckTimestring(char* sTime);//check Format "01.02.2025 12:25:53"

#ifdef  __cplusplus
}
#endif

#endif
