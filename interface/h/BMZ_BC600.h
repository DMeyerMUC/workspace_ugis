/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_Daitem.h                                          */
/*  DATE        :04.08.2009                                            */
/*  DESCRIPTION :Auswertung Mep Drucler Protokoll                      */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:Ch.K.                                                 */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2009 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/ 
#ifndef BMZ_BC600_H_
#define BMZ_BC600_H_

//#include "meldungen.h"
#include "syscon.h" //MZ210526


#define MAX_LINE 100
#define MAX_BUF	1024

extern void InitBMZ(void);				// Programmstart Initialisieren
extern void InitBMZInfo(void);		// Laden der BMZ Informationen nur fuer Anzeige
extern void ProcessBMZ(void);			// BMZ Daten auswerten
//extern void InitBMZ_Mep(void);
//extern void ProcessBMZ_Mep(void);
/*
void FillText1(void);
void ProcessMeldung(void);
void ProcessFeueralarm(void);
void ProcessRevisionalarm(void);
void ProcessRevisionalarm_Reset(void);	
void FillText1(void);
void ProcessResetBmz(void);
void ProcessStoerungLoop(void);
void ProcessStoerungLoopReset(void);
void ProcessEnergiestoerung_Bat_Set(void);
void ProcessEnergiestoerung_Bat_Reset(void);
void ProcessEnergiestoerung_Net_Set(void);
void ProcessEnergiestoerung_Net_Reset(void);
void ProcessEnergiestoerung_Erde_Set(void);
void ProcessEnergiestoerung_Erde_Reset(void);
void ProcessStoerungUE(void);
void ProcessStoerung(void);
void ProcessStoerungReset(void);
void ProcessAbschaltung_AB(void);
void ProcessAbschaltung_ZU(void);
void ProcessUEE_AB(void);
void ProcessUEE_ZU(void);
void ProcessAkustik_AB(void);
void ProcessAkustik_ZU(void);
void ProcessBrandfall_AB(void);
void ProcessBrandfall_ZU(void);
void ClearAlarmStoerung(void);
void ReadUhrZeit(void);		
void GetTextBC600(void);
*/


#endif
