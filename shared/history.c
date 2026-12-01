/***********************************************************************/
/*                                                                     */
/*  FILE        :history.c  	                                         */
/*  DATE        :Thu, Jan 18, 2007                                     */
/*  DESCRIPTION :history Func                                          */
/*  CPU TYPE    :H8/3048BF                                             */
/*  Created			:Ch.K.                                                 */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2007 SCHRANER GmbH                                       */
/* 																																		*/
/* 	SH191104 Timer History wieder rein für VdS												*/
/* 	SH211008 Ueberschrift Historie nun rechtsbündig										*/
/* 																																		*/
/* 																																		*/
/***********************************************************************/
#include <string.h>
#include <stdbool.h>
#include <stdio.h>

#include "history.h"

#include "strings.h"

#include "init.h"
#include "seriell.h"
#include "timer.h"
#include "utils.h"
#include "display.h"
#include "timeUTC.h"
#include "moduldata.h"
#ifndef deviceFAT6
	#include "frontend.h"
#endif
#include "anzeige.h"
#include "hardware.h"
#include "rtc.h"//SH240214
//-----------------------------------------------------------------------


const uint32_t ACTIVE_HISTORY_SECONDS = 90 * 60;		// Jedes Feuer x Sekunden in History anzeigen. 0: unbegrenzt

uint8_t show_index = 0;

struct HISTORY {
	char szHis1[LINE_LEN + 1];
	char szHis2[LINE_LEN + 1];
	char szHis3[LINE_LEN + 1];
	char szTime[LINE_LEN + 1];
	uint32_t seconds_active;			// 0: unbesetzt. > 0: Anzahl der Sekunden, dis sich die Meldung schon in der History befindet
} HistoryAlarm[20];

unsigned char HISTORYGO = 0;


static inline bool is_show_history(int history_index) {
	return HistoryAlarm[history_index].seconds_active && (HistoryAlarm[history_index].seconds_active < ACTIVE_HISTORY_SECONDS || ACTIVE_HISTORY_SECONDS == 0);
}


void InitHistory(void)
{
	if (is_device(devFBF_C))
		return;

	HISTORYGO = 0;//SH230222
	memset(HistoryAlarm, 0x00, sizeof(HistoryAlarm));
}
//-----------------------------------------------------------------------

void OnCheckSecondHistory() { //jede sekunde aus OnTimer10ms()
	// FBF-C: nix History
	if (is_device(devFBF_C))
		return;

	// keine anzuzeigende History -> muss auch nix zaehlen
	if (!is_show_history(0))
		return;

	for (int i = 0; i < sizeof(HistoryAlarm) / sizeof(HistoryAlarm[0]); i++) {
		if (is_show_history(i))
			HistoryAlarm[i].seconds_active++;
	}
}

void Alarm2His(MELDUNG_T *NewMsg)
{
	if (is_device(devFBF_C))
		return;

	// Alles eins hinterschieben
	for (int i = 18; i >= 0; i--)
		memcpy(&HistoryAlarm[i + 1], &HistoryAlarm[i], sizeof(HistoryAlarm[i]));

	strncpy(HistoryAlarm[0].szHis1,NewMsg->szText1, LINE_LEN);	//Text1 in History Zeile1
	strncpy(HistoryAlarm[0].szHis2,NewMsg->szText2, LINE_LEN);	//Text1 in History Zeile1
	if (strlen(NewMsg->szText3))
		strncpy(HistoryAlarm[0].szHis3, NewMsg->szText3, LINE_LEN);	//Text1 in History Zeile1
	else
		memset(HistoryAlarm[0].szHis3, ' ', LINE_LEN);

	HistoryAlarm[0].seconds_active = 1;

	char s_time[21] = { 0 };		/// {"xx.xx.20xx xx:xx"};

	if(NewMsg->TimeStamp)
		GetStrFromUxTime(&(tmUnix_t)NewMsg->TimeStamp, s_time);
	else
		strncpy(s_time, szRtcTime, 20);

	strncpy(HistoryAlarm[0].szTime, s_time, 20);

	HistoryAlarm[0].szHis1[LINE_LEN] = '\0';
	HistoryAlarm[0].szHis2[LINE_LEN] = '\0';
	HistoryAlarm[0].szHis3[LINE_LEN] = '\0';
	HistoryAlarm[0].szTime[LINE_LEN] = '\0';
}
//-----------------------------------------------------------------------
void StoppHistory(void)
{
	printDbgLevel(DebugAnzeigeInfo, "History ", "Stopp");

	if(is_device(devFBF_C))
		return;
	show_index = 0;
}

//-----------------------------------------------------------------------
void AusgabeHistoryTest(void)
{
	if (is_device(devFBF_C))
		return;
	int i;
	for(i=0;i<10;i++)
		{
			CommTxString(COM1,HistoryAlarm[i].szHis1);
			CommTxChar(COM1,0x0d);
			CommTxChar(COM1,0x0a);	
			CommTxString(COM1,HistoryAlarm[i].szHis2);
			CommTxChar(COM1,0x0d);
			CommTxChar(COM1,0x0a);					
			CommTxString(COM1,HistoryAlarm[i].szHis3);
			CommTxChar(COM1,0x0d);
			CommTxChar(COM1,0x0a);					
			CommTxString(COM1,HistoryAlarm[i].szTime);
			CommTxChar(COM1,0x0d);
			CommTxChar(COM1,0x0a);					
		}	
	CommTxChar(COM1,0x0d);
	CommTxChar(COM1,0x0a);
}

// Obwohl zu Beginn zwei Alarme anstehen, wird die scroll-LED nicht angemacht (die obere). Das betrifft nur den ersten Eintritt in die History

/**
 * \brief History starten / weiterblaettern / zurueckblaettern, falls moeglich.
 *
 * \param direction scroll_none: Start, scroll_up: weiterblaettern, scroll_down: zurueckblaettern.
 *
 * \return scroll_none: keine Scroll-LEDs an, scroll_up: Scroll-LED hoch an, scroll_down: Scroll-LED runter an, scroll_both: beide Scroll-LEDs an
 *
 * \details
 * Diese Funktion zeigt die History an. Falls es eine Meldung zum Anzeigen gibt, wird diese angezeigt.
 * Zurueckgegeben wird der zu setzende Status der Scroll-LEDs.
 */
scroll_t History(scroll_t direction) {
	printDbgLevel(DebugAnzeigeInfo, "History: ", (char *)s_scroll[direction]);

	char s_history[25];

	// Start
	if (direction == scroll_none) {
			show_index = 0;
	// weiterblaettern
	} else if (direction == scroll_up) {
		// naechste Meldung anzeigen
		if (show_index < 19 && is_show_history(show_index + 1))
			show_index++;
		// nix zu scrollen, aber Meldungen zuvor
		else if (show_index > 0)
			return scroll_down;
		// nix zu scrollen und keine Meldungen zuvor
		else
			return scroll_none;
	// zurueckblaettern
	} else if (direction == scroll_down) {
		// vorherige Meldung anzeigen
		if (show_index > 0 && is_show_history(show_index - 1))
			show_index--;
		// nix zu scrollen, aber Meldungen danach
		else if (show_index == 0 && is_show_history(show_index + 1))
			return scroll_up;
		// nix zu scrollen und keine Meldungen danach
		else
			return scroll_none;
	// falscher Parameter
	} else {
		printDbgLevel(DebugError, "History: falscher Parameter ", (char *)s_scroll[direction]);
		return scroll_none;
	}

	DispClrScr();

	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "History(%s): show_index: %d, seconds_active: %d", s_scroll[direction], show_index, HistoryAlarm[show_index].seconds_active);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");

	snprintf(s_history, sizeof(s_history), "%*s", sizeof(s_history) - 1, show_index > 0 || is_show_history(show_index) ? get_s_history(show_index + 1) : get_s_history(-1));

	if (direction == scroll_none && !is_show_history(show_index)) {
		DispString(0, 0, s_history);
		DispString(1, 0, (char *)s_keine_meldungen[currentLanguage]);
		DispDividingLine(3, DIVIDING_LINE_CONSTANT);
	}

	if (!is_show_history(show_index)) {
		if (show_index > 0 && is_show_history(show_index - 1))
			return scroll_down;
		else
			return scroll_none;
	}

	DispClrScr();

	DispString(0, 0, s_history);

	DispDividingLine(3, DIVIDING_LINE_CONSTANT);

	DispString(lastline() - 3, 0, HistoryAlarm[show_index].szHis1);	//"107/3   FEUER"
	DispString(lastline() - 2, 0, HistoryAlarm[show_index].szHis2);	//"Drahteingang Zentrale"
	DispString(lastline() - 1, 0, HistoryAlarm[show_index].szHis3);	//"    "
	DispString(lastline(),     0, HistoryAlarm[show_index].szTime);			//"Keine Zeit vorhanden

	// beide Scroll-LEDs an
	if (show_index > 0 && show_index < 19 && is_show_history(show_index - 1) && is_show_history(show_index + 1))
		return scroll_both;
	// Nur Scroll-LED runter an
	else if (show_index > 0 && is_show_history(show_index - 1))
		return scroll_down;
	// Nur Scroll-LED hoch an
	else if (show_index < 19 && is_show_history(show_index + 1))
		return scroll_up;
	// Keine Scroll-LED an
	else
		return scroll_none;
}
