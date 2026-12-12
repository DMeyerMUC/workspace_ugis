/*
 *  FILE        : rtc.c
 *	DATE        : Fri, Apr 20, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *
 *SH211220 Anzeige Uhr FBF_C, SetCursorAvailable() und SetTimeAvailable() getrennt
*/

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "init.h"
#include "long_reset.h"
//device_hw
#include "display.h"
#include "seriell.h"

#include "anzeige.h"		// fuer LASTLINE des Displays

// shared
#include "rtc.h"
#include "utils.h"
#include "UGISbus.h"
#include "timeUTC.h"
#include "if_mobileF.h"

#ifndef deviceFAT6
	#include "frontend.h"
#else
	#include "dummy_ft.h"
#endif

rtc_err_t err_rtc;
rtc_init_t rtc_i;
static bool leap_year_test(int curr_year);
const uint8_t   g_rtc_days_in_month[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};//Number of days in month.
tm_t current_time, alarm_time;									// global FAT Time
char szRtcTime[21];//SH240506 [21] statt[20] sonst in ReadTimeRTC() überschrieben! "10.09.2018 13:35:00" =19Zeichen
//static bool was_summertime;
//static bool is_intialized = false;


tm_t init_time =				// 01.01.2000 00:00:00
{
0, 		// int tm_sec;  	Seconds (0-59)
0, 		// int tm_min;  	Minute (0-59)
0, 		// int tm_hour; 	Hour (0-23)
1, 		// int tm_mday; 	Day of the month (1-31)
0, 		// int tm_mon;  	Month (0-11, 0=January)
100, 	// int tm_year; 	Year since 1900
0, 		// int tm_wday; 	Day of the week (0-6, 0=Sunday)
0, 		// int tm_yday;  	Day of the year (0-365); unused here
0, 		// int tm_isdst;	Daylight savings time
};

// Wochentag nach Zeller (0 = Sonntag, 1 = Montag, ..., 6 = Samstag)
int weekday(int y, int m, int d) {
    if (m < 3) {
        m += 12;
        y -= 1;
    }
    int K = y % 100;
    int J = y / 100;
    int w = (d + 13*(m+1)/5 + K + K/4 + J/4 + 5*J) % 7;
    return ((w + 6) % 7); // umwandeln zu 0=Sonntag
}

// Hilfsfunktion, um den letzten Sonntag des Monats zu berechnen
int last_sunday(int year, int month) {
		// month: 0-11 wie in struct tm
    static const int mdays[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int d = mdays[month];

    // Schaltjahr für Februar
    if (month == 1) {
        if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))
            d = 29;
    }

    // letzter Tag ist d
    int w = weekday(year, month+1, d); // month+1 -> 1-12

    return d - w;  // letzter Sonntag
}

// Gibt true zurueck nicht ab 2 bzw. 3 Uhr nachts, sondern ab dem Tageswechsel
bool is_summertime(tm_t *t) {
    // Mï¿½rz bis Oktober, basierend auf tm_mon, der von 0 bis 11 geht
    if (t->tm_mon < 2 || t->tm_mon > 9) {
        return false; // Vor Mï¿½rz oder nach Oktober
    } else if (t->tm_mon > 2 && t->tm_mon < 9) {
        return true; // April bis September ganz sicher Sommerzeit
    } else if (t->tm_mon == 2) { // Mï¿½rz
        int last_sunday_march = last_sunday(t->tm_year + 1900, 2);
        return t->tm_mday >= last_sunday_march;
    } else if (t->tm_mon == 9) { // Oktober
        int last_sunday_october = last_sunday(t->tm_year + 1900, 9);
        return t->tm_mday < last_sunday_october;
    }
    return false;
}

bool leap_year_test (int curr_year)
{
    /* Leap year or not? */
    bool is_leap = false;

    /* Leap year is a year divisible by 4 and not divisible by 100 (unless also divisible by 400).
     * So the year 2000 and 2400 are leap years, but 2100, 2200, and 2300 are not.
     * Years 2001, 2002, and 2003 are not leap years, but 2004 is.
     */
    if (0 == (curr_year % 400))
    {
        is_leap = true;
    }
    else if ((0 != (curr_year % 100)) && (0 == (curr_year % 4)))
    {
        is_leap = true;
    }
    else
    {
        /* Nothing to do */
    }

    return is_leap;
}

bool check_valid_rtc_time (tm_t * p_time)
{
    /* Used for computing max day of the month. */
    uint32_t    max_days;

    /* Check seconds. */
    if ((p_time->tm_sec < 0) || (p_time->tm_sec > 59))
    {
    	printDbgLevelInt(DebugError, "DBG8402 check_valid_rtc_time wrong Second ", p_time->tm_sec, 2);
    	return false;
    }

    /* Check minutes. */
    if ((p_time->tm_min < 0) || (p_time->tm_min > 59))
    {
    	printDbgLevelInt(DebugError, "DBG8402 check_valid_rtc_time wrong Minute ", p_time->tm_min, 2);
      return false;
    }

    /* Check hours. */
    if ((p_time->tm_hour < 0) || (p_time->tm_hour > 23))
    {
    	printDbgLevelInt(DebugError, "DBG8402 check_valid_rtc_time wrong hour ", p_time->tm_hour, 2);
      return false;
    }

    /* Check day of the week. */
    if ((p_time->tm_wday < 0) || (p_time->tm_wday > 6))
    {
    	printDbgLevelInt(DebugError, "DBG8402 check_valid_rtc_time wrong weekday ", p_time->tm_wday, 2);
      return false;
    }

    /* Check month. */
    if ((p_time->tm_mon < 0) || (p_time->tm_mon > 11))
    {
    	printDbgLevelInt(DebugError, "DBG8402 check_valid_rtc_time wrong month ", p_time->tm_mon, 2);
      return false;
    }

    /* Check day of the month. */
    /* First compute max days in a month. */
    max_days = g_rtc_days_in_month[p_time->tm_mon];

    /* If month is February and this is leap year then add 1 more day. */
    if (1 == p_time->tm_mon)
    {
        /* Check if leap year. */
        if (leap_year_test(p_time->tm_year+1900))
        {
            /* Add 1 day for leap year. */
            max_days += 1;
        }
    }

    if ((p_time->tm_mday <= 0) || (p_time->tm_mday > max_days))
    {
    	printDbgLevelInt(DebugError, "DBG8402 check_valid_rtc_time wrong day ", p_time->tm_mday, 2);
      return false;
    }

    /* Check year */
    /* MCUs supports years 2000-2099; adjust for years since 1900 */
//    if ((p_time->tm_year < 100) || (p_time->tm_year >= 200))
    if ((p_time->tm_year < 120) || (p_time->tm_year >= 200))     //DM231011 Alles kleiner 2020 ist ungueltig
    {
    	printDbgLevelInt(DebugError, "DBG8402 check_valid_rtc_time wrong year ", p_time->tm_year, 2);
      return false;
    }
//  	printDbgInt("DBG8404 check_valid_rtc_time  year ", p_time->tm_year, 2);
    return true;
}

/* Alle Uhrzeitkorrekturen entwerten den bisherigen Langreset-Zeitstempel.
 * Der sekundenweise Leser darf weder eine laufende RTC-Lesung noch das Stellen
 * der RTC unterbrechen: beide verwenden das RTC-Uebertragsflag.
 */
static rtc_err_t SetCurrentRtcTime(tm_t *time)
{
	rtc_err_t result;
	uint8_t periodic_enabled = IEN(RTC, PRD);
	IEN(RTC, PRD) = 0;
	InvalidateLongResetTimestamp();
	result = R_RTC_Control(RTC_CMD_SET_CURRENT_TIME, time);
	IEN(RTC, PRD) = periodic_enabled;
	return result;
}

void rtc_callback(void *p_args)
{
	rtc_cb_evt_t event;

	event = *(rtc_cb_evt_t *)p_args;

	if(event == RTC_EVT_PERIODIC)				// Time lesen / ausgeben
	{
#ifndef deviceFAT6
		SaveLongResetTimestamp();
		for (int i = 0; i < sizeof(ft.devices_seconds_up) / sizeof(ft.devices_seconds_up[i]); i++) {
			ft.devices_seconds_up[i]++;
		}
		ft.led_state_reset_ctr++;
#endif
	}
}

void CheckRtcTime(void) {
	bool b;
	ReadTimeRTC();
	b = check_valid_rtc_time(&current_time);
	if (b == false) {
  	printDbgLevel(DebugError, "DBG8405 CheckRtcTime Set RTC time ", "01.01.2020 00:00:00");
		TimeStr2Dt(&init_time, "01.01.2020 00:00:00");									// gueltige Uhr setzen
		err_rtc = SetCurrentRtcTime(&init_time);
	}
}

void InitRtc(void)														// Init & Start RTC
{
	RTC.RCR3.BIT.RTCEN = 0; 										//disable sub-clock
	rtc_i.output_freq = RTC_OUTPUT_OFF; 				// generate 1 Hz output clock / OFF
	//rtc_i.periodic_freq = RTC_PERIODIC_OFF; 	// gen periodic int OFF
	rtc_i.periodic_freq = RTC_PERIODIC_1_HZ;		// generate 1 Hz periodic int
	rtc_i.periodic_priority = 1;								// 1 lowest
	rtc_i.set_time = false;											// nicht nach Start
	//rtc_i.p_callback = FIT_NO_FUNC;						// keine callback function
	rtc_i.p_callback = rtc_callback;						// rtc_callback function

	memcpy(&current_time, &init_time, sizeof(tm_t));	// Test
	err_rtc = R_RTC_Open(&rtc_i, &init_time); 	// Initialize the RTC

	CheckRtcTime();
}

void ReadTimeRTC(void)								// Read Current Time -> szRtcTime[]
{
#ifndef deviceFAT6
	uint8_t periodic_enabled = IEN(RTC, PRD);
	IEN(RTC, PRD) = 0;
#endif
	err_rtc = R_RTC_Read(&current_time, NULL);
#ifndef deviceFAT6
	IEN(RTC, PRD) = periodic_enabled;
#endif

	static bool CorrectTime = false;

	static bool is_intialized = false;
	static bool was_summertime = true;

	if (!is_intialized) {
		was_summertime = is_summertime(&current_time);
		is_intialized = true;
	}

	// Sommer-/Winterzeit-Umstellung checken. Immer nur um 2 Uhr (is_summertime wechselt Sommer-/Winterzeit ab Mitternacht)
	// da die Umstellung sonst wieder von Winter- auf Sommerzeit umstellen wuerde.
	if (current_time.tm_hour == 2) {
		// Jetzt Winterzeit -> eine Stunde abziehen und wieder schreiben, aber eine Stunde nicht pruefen
		if (was_summertime && !is_summertime(&current_time)) {
				was_summertime = false;
			tmUnix_t unix_time = GetUxTimeFromDt(&current_time);
			unix_time -= (60 * 60); // Eine Stunde abziehen
			GetDtFromUxTime(&unix_time, &current_time);
			SetCurrentRtcTime(&current_time);

		// Jetzt Sommerzeit -> eine Stunde addieren und wieder schreiben
		} else if (!was_summertime && is_summertime(&current_time)) {
				was_summertime = true;
			tmUnix_t unix_time = GetUxTimeFromDt(&current_time);
			unix_time += (60 * 60); // Eine Stunde addieren
			GetDtFromUxTime(&unix_time, &current_time);
			SetCurrentRtcTime(&current_time);
		}
	}

	TimeDt2Str(&current_time, szRtcTime);//SH240214 aktuell immer zumindest in szRtcTime

	//SH240111 Uhrzeitkorrektur
	if( (current_time.tm_hour==23)&&(current_time.tm_min==59)&&(current_time.tm_sec>=30))//23:59:30 taeglich
	{
		if(current_time.tm_mday%2==0)//gerade tage
		{
			if(CorrectTime)//nur einmalig
			{
				current_time.tm_sec -=5; //-5sec alle 2Tage SH240206 -6sec
				err_rtc = SetCurrentRtcTime(&current_time);
				if( (true == optUGISBusActive) && (cMyAdr==1) )//wenn ich Master
					Time2UGISBus(&current_time);										//akt. Uhrzeit ueber UGISBUS verteilen SH260723
				CorrectTime=false; //nur einmalig
			}
		}
		else CorrectTime=true;//bereit fuer korrektur morgen -> 30sec lang =true :-(
	}

#ifdef AUSKOMMENTIERT
	/* Einstellung ueber RTC.RADJ funktioniert nicht SH240111
		// TEST RTC einstellen:
			CommTxString(COM1, "\tRTC Config:");
			RTC.RCR2.BIT.START=0;///Stop RTC
			RTC.RCR2.BIT.RESET=1;//reset RTC-Register(alle=standard)
			while(RTC.RCR2.BIT.RESET==1)nop();//warten bis RESET fertig
			RTC.RADJ.BYTE=0xBF;//max- 0xBF | max+ 0x3F
			RTC.RCR2.BIT.START=1;///Start RTC
			//RTC.RCR2.BIT.RESET=1;//reset RTC
			//while(RTC.RCR2.BIT.RESET==1)nop();//warten bis RESET fertig

			CommTxString(COM1, "\tRTC.RCR1=");CommTxChar(COM1,(unsigned char)(RTC.RCR1.BYTE>>8) );CommTxChar(COM1,(unsigned char)RTC.RCR1.BYTE );
			CommTxString(COM1, "\tRTC.RCR2=");CommTxChar(COM1,(unsigned char)(RTC.RCR2.BYTE>>8) );CommTxChar(COM1,(unsigned char)RTC.RCR2.BYTE );
			CommTxString(COM1, "\tRTC.RCR3=");CommTxChar(COM1,(unsigned char)(RTC.RCR3.BYTE>>8) );CommTxChar(COM1,(unsigned char)RTC.RCR3.BYTE );
			CommTxString(COM1, "\tRTC.RCR4=");CommTxChar(COM1,(unsigned char)(RTC.RCR4.BYTE>>8) );CommTxChar(COM1,(unsigned char)RTC.RCR4.BYTE );
			CommTxString(COM1, "\tRTC.RFRH/L=");CommTxChar(COM1,(unsigned char)(RTC.RFRH.WORD>>8) );CommTxChar(COM1,(unsigned char)RTC.RFRH.WORD );CommTxChar(COM1,(unsigned char)(RTC.RFRL.WORD>>8) );CommTxChar(COM1,(unsigned char)RTC.RFRL.WORD );
			CommTxString(COM1, "\tRTC.RADJ=");CommTxChar(COM1,RTC.RADJ.BYTE );//
			//test=0x01234567;
			//CommTxString(COM1, "\tTest=");CommTxChar(COM1,(unsigned char)(test>>24) );CommTxChar(COM1,(unsigned char)(test>>16) );CommTxChar(COM1,(unsigned char)(test>>8) );CommTxChar(COM1,(unsigned char)test );

	*/
#endif

}


void TimeDt2Str(tm_t *tb, char* s)   // Date Time Record to String
{
	// Jahr gegeben
  if (tb->tm_year != 70) {
      sprintf(s, "%02d.%02d.%04d  %02d:%02d:%02d",		// DM 2 Leerzeichen zwischen Datum und Zeit
          tb->tm_mday, tb->tm_mon + 1, 1900 + tb->tm_year,
          tb->tm_hour, tb->tm_min, tb->tm_sec);
  // Kein Jahr gegeben -> leerlassen
  } else {
      sprintf(s, "%02d.%02d.      %02d:%02d:%02d",
          tb->tm_mday, tb->tm_mon + 1,
          tb->tm_hour, tb->tm_min, tb->tm_sec);
  }

  return;
}


void TimeStr2Dt(tm_t *tb, char *s)  //  "10.09.2018 13:35:00"    String to record
{
  int year, month, day, hour, minute, second = 0;	// Sekunde mit 0 vorbelegen, da auch Zeitstrings ohne Sekunde kommen und dann Zufallszahl und ggf. Fehler
  memset(tb, 0, sizeof(*tb));

  // Read the date and time from the string
  if (strlen(s) < 19)
  	sscanf(s, "%02d.%02d.%04d %02d:%02d", &day, &month, &year, &hour, &minute);
  else
  	sscanf(s, "%02d.%02d.%04d %02d:%02d:%02d", &day, &month, &year, &hour, &minute, &second);

  // Adjust fields and store them in the tm_t structure
  tb->tm_mday = day;
  tb->tm_mon = month - 1; // Adjust month from 1-12 to 0-11
  tb->tm_year = year - 1900; // Adjust year to years since 1900
  tb->tm_hour = hour;
  tb->tm_min = minute;
  tb->tm_sec = second;
  tb->tm_isdst = 0;
	return;
}


void Time2UGISBus( tm_t *myTimeStamp) {
	uint8_t tmpBuf[6];
	ugisCmd_t MyRedCmd2Send;

//	printDbgInt("**** Year ",myTimeStamp->tm_year,3);
//	printDbgInt("**** Mon  ",myTimeStamp->tm_mon,3);
//	printDbgInt("**** Day  ",myTimeStamp->tm_mday,3);

	tmpBuf[0]= myTimeStamp->tm_year - 100;      // Year from 2000
	tmpBuf[1]= myTimeStamp->tm_mon + 1;					// Month Jan is 1
	tmpBuf[2]= myTimeStamp->tm_mday;
	tmpBuf[3]= myTimeStamp->tm_hour;
	tmpBuf[4]= myTimeStamp->tm_min;
	tmpBuf[5]= myTimeStamp->tm_sec;

	initUgisCmdAdr(&MyRedCmd2Send, TargetAddresses);				// DM230905  Verteilen an alle Bus Teilnehmer
	printDbgLevelHex(DebugUGISInfo, "DBG4404 Time2UGISBus TargetAddresses ", TargetAddresses);
	MyRedCmd2Send.szCmdDataLen = 6;
	memcpy(MyRedCmd2Send.szCmdData, &tmpBuf[0], MyRedCmd2Send.szCmdDataLen);
	MyRedCmd2Send.cmd2Execute = T_SETTIME;
 	add2UgisCmdArr(&MyRedCmd2Send);
}

void SetTimeRtcTest(void)
{
	TimeStr2Dt(&init_time, "10.09.2018 13:35:00");	// Time in init_time
	err_rtc = SetCurrentRtcTime(&init_time);
}

void SetTimeFromSyscon(uint8_t time[6])        // 6 Bytes  Jahr, Monat, Tag, Std, Min, Sek   23 07 27 14 50 00   2023.07.27 14:50.00
{
	init_time.tm_year = time[0] + 100;			// Jahr seit 1900   time[0] = 23 ==> 123
	init_time.tm_mon	= time[1] - 1;				// Monat (0 .. 11)  7 ==>  7-1 = 6  ==>  July
	init_time.tm_mday = time[2];
	init_time.tm_hour = time[3];
	init_time.tm_min	= time[4];
	init_time.tm_sec	= time[5];
/*
	printDbgIntCom(COM7, "Year ",init_time.tm_year,3);
	printDbgIntCom(COM7, "Mon  ",init_time.tm_mon,3);
	printDbgIntCom(COM7, "Day  ",init_time.tm_mday,3);
	printDbgIntCom(COM7, "Hour ",init_time.tm_hour,3);
	printDbgIntCom(COM7, "Min  ",init_time.tm_min,3);
	printDbgIntCom(COM7, "Sec  ",init_time.tm_sec,3);
*/

	// Es ist moeglich, dass beim Setzen der Zeit durch Syscon von Winterzeit nach Sommerzeit oder andersrum gewechselt wird
	// (falls vorher keine vernuenftige Zeit eingestellt war). Um eine Korrektur in diesem Fall zu vermeiden
	// (Syscon-Zeit ist schon korrigiert), die Zeit zweimal setzen. Somit wird beim zweiten Mal sicher keine Korrektur vorgenommen.
	SetCurrentRtcTime(&init_time);
	ReadTimeRTC();
	SetCurrentRtcTime(&init_time);
	ReadTimeRTC();
	tmUnix_t unix_time = GetUxTimeFromDt(&current_time);
#ifndef deviceFAT6
	BuildDeviceNewTimeCmd(unix_time, "SysconPro");
#endif
}

// Das muss die lokale Uhrzeit sein! Also je nach Winter und Summer Winterzeit bzw. Sommerzeit
void SetTimeFromBMZ(tmUnix_t ux_timestamp) {
	tm_t dtTimestamp;
	static char s_time[21] = {0};
	if (sysconpro_config.BMZZeitUebernehmen()) {
#ifndef deviceFAT6
		BuildDeviceNewTimeCmd(ux_timestamp, "BMZ");
#endif
		if (isDebugLevel(DebugBmzIfInfo)) {
			GetStrFromUxTime(&ux_timestamp, s_time);
			printDbgLevelFormat(DebugBmzIfInfo, "DBG8009 Uhrzeit %s durch BMZ gesetzt.\n", s_time);
		}
		GetDtFromUxTime(&ux_timestamp, &dtTimestamp);								// UnixTimeStamp ==> dtTimestamp (tm_t RTC_Format)
		if(true == optUGISBusActive) //auch wenn ich nicht Master abr Zeit meiner BMZ wichtig
			Time2UGISBus(&dtTimestamp);																			//akt. Zeit dtTimestamp ueber UGISBUS verteilen
		// Es ist moeglich, dass beim Setzen der Zeit durch die BMZ von Winterzeit nach Sommerzeit oder andersrum gewechselt wird
		// (falls vorher keine vernuenftige Zeit eingestellt war). Um eine Korrektur in diesem Fall zu vermeiden
		// (BMZ-Zeit ist schon korrigiert), die Zeit zweimal setzen. Somit wird beim zweiten Mal sicher keine Korrektur vorgenommen.
		SetCurrentRtcTime(&dtTimestamp);	// rtc Uhr im Geraet setzen
		ReadTimeRTC();
		SetCurrentRtcTime(&dtTimestamp);
		ReadTimeRTC();
	} else {
		printDbgLevel(DebugBmzIfInfo, "DBG8010 Uhrzeit ", "durch BMZ nicht gesetzt, da nicht gewuenscht");
	}
}





