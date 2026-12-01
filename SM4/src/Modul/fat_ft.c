/*
 * FAT_FT.c
 *
 *  Created on: 09.11.2021
 *      Author: minyi.zhang
 *
 *  SH250917 Wartungsmodus als LED im UGIS verteilen hinzu
 *  SH250912 isEineTasteLangerDruck() hinzu
 */
#include "fat_ft.h"

#include <stdio.h>

#include "stdint.h"
#include "hardware.h"
#include "anzeige.h"
#include "timer.h"
#include "frontend.h"
#include "tastenfunktionen.h"
#include "history.h"
#include "display.h"
#include "rtc.h"


/**
 * \brief Fuehrt die ggf. noetigen Schritte aus, im Falle eines langen Tastendrucks aus.
 *
 * \details Sobald eine Taste mind. 2 Sekunden gedrueckt ist, wird in \ref OnTimerTasteSec()
 * ein Flag gesetzt und anschliessend in \ref ProcessFT() diese Funktion gerufen.
 * Falls eine Aktion ausgefuehrt wird, wird die jeweilige Taste(n) wieder zurueckgesetzt.
 *
 */
void CheckFATLangerTastendruck() {
	// beide Tasten gedrueckt, eine davon >= 5s und Differenz <= 1 -> Wartungsmodus an oder aus
	if (isZweiTastenLangerDruck(5, 1000, devFAT_FT, KEY_FAT_Level, KEY_FAT_Up)) {
		if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)
		{
			//CommTxString(COM1, "\tFAT Wartungsmodus Taste stopp");//
			FBFLed2Arr(State_Wartungsmodus, tLED_OFF);//SH250917 Wartungsmodus verteilen, auch selber abholen
		}
		else
		{
			//StartWartungsmodus();
			FBFLed2Arr(State_Wartungsmodus, tLED_ON); //SH250917 Wartungsmodus verteilen, auch selber abholen
			//CommTxString(COM1, "\tFAT Wartungsmodus Taste start");//
		}

		NO_INTERRUPTS {
			ft.tasten[devFAT_FT][KEY_FAT_Level] = NOT_PRESSED;
			ft.tasten[devFAT_FT][KEY_FAT_Up] = NOT_PRESSED;
		}
	}

	if(!isEineTasteLangerDruck())//SIT/FAT: nur eine Taste lange gedrueckt)
		 return;//sind 2Tasten gedrueckt: abbrechen(Auswertung oben)

	// 5s Tastendruck -> History
	else if (ft.tasten[devFAT_FT][KEY_FAT_Level] >= 50) {
		NO_INTERRUPTS {
			ft.tasten[devFAT_FT][KEY_FAT_Level] = NOT_PRESSED;
		}
		special_state(special_history);

	// 5s Tastendruck -> Lampentest
	} else if (ft.tasten[devFAT_FT][KEY_FAT_Akustik] >= 50) {
		NO_INTERRUPTS {
			ft.tasten[devFAT_FT][KEY_FAT_Akustik] = NOT_PRESSED;
		}
		special_state(special_lampentest);

	// 5s Tastendruck -> Kontrasteinstellung
	} else if (ft.tasten[devFAT_FT][KEY_FAT_Down] >= 50) {
		NO_INTERRUPTS{
			ft.tasten[devFAT_FT][KEY_FAT_Down] = NOT_PRESSED;
		}
		special_state(special_contrast);
	}
}


void Keyboard_FAT_FT(uint8_t cTaste, uint8_t cState)//Taste wurde gedrückt/losgelassen
{
	memset(dbg_msg, 0, sizeof(dbg_msg));
	sprintf(dbg_msg, "%s(%s, %s)", __func__, s_FAT_KEYs[cTaste], s_FT_LED_STATES[cState]);
	printDbgLevel(DebugAnzeigeInfo, dbg_msg, "");

	// Nur DIP -> speichern und weg
	if (cTaste >= KEY_FAT_DIP1) {
		NO_INTERRUPTS {
			ft.tasten[devFAT_FT][cTaste] = cState;
		}
		char debug_text[30] = {0};
		strcat(debug_text, s_FAT_KEYs[cTaste]);
		strcat(debug_text, " ");
		strcat(debug_text, s_FT_LED_STATES[cState]);
		printDbgLevel(DebugFrontendInfo, "FAT: DIP empfangen ", debug_text);
		return;
	}

	// Taste war nicht gedrueckt und ist jetzt gedrueckt
	if (cState && ft.tasten[devFAT_FT][cTaste] == NOT_PRESSED) {
		NO_INTERRUPTS {
			ft.tasten[devFAT_FT][cTaste] = PRESSED;
		}
		// Ist Timer intialisiert, aber laeuft grad nicht? Dann starten
		if (INIT_TIMER != m_Timer_Taste_100msec && TIMER_STOPPED == GetTimerState(m_Timer_Taste_100msec))
			ReStartTimer(m_Timer_Taste_100msec);
	}

	// Taste ist nicht mehr gedrueckt, wurde aber max. 2s gedrueckt -> wird als normaler Tastendruck verarbeitet
	else if (!cState && ft.tasten[devFAT_FT][cTaste] >= PRESSED && ft.tasten[devFAT_FT][cTaste] <= LONG_SHORT_BORDER * 10) {
		NO_INTERRUPTS { ft.tasten[devFAT_FT][cTaste] = UNACKED_PRESSED; }
	}

	// Taste ist nicht mehr gedrueckt
	else if (!cState) {
		NO_INTERRUPTS { ft.tasten[devFAT_FT][cTaste] = NOT_PRESSED; }
		if (cTaste == KEY_FAT_Akustik && get_current_ebene() == lvl_lampentest)
			StoppSummerLEDsLampentest(false);		// LEDs und Summer aus, wenn nicht mehr gedrueckt bei Lampentest
	}

	// Taste wurde kurz gedrueckt und noch nicht bearbeitet
	if (ft.tasten[devFAT_FT][cTaste] == UNACKED_PRESSED) {
		switch (cTaste) {
			case KEY_FAT_Down://Displaycontrast=dunkler
				scroll(scroll_down);
				break;
			case KEY_FAT_Up:
				scroll(scroll_up);//(Displaycontrast=heller)
				break;
			case KEY_FAT_Akustik:
				// Taste Summer bei losgelassen als gedrueckt ins Array legen
				// Bei manchen Zentralen und Haken gesetzt wird Summer an die BMZ gesendet
				// Um zu verhindern, dass die Taste auch bei langem Druck ins Array gelegt wird,
				// wird die Taste erst bei losgelassen als gedrueckt ins Array gelegt.
				FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);
				summer_pressed();
				break;
			case KEY_FAT_Level:
				switch_ebene(lvl_auto);
				break;
			default:
				printDbgLevelInt(DebugFrontendWarning, "FAT: Unbekannte Taste gedrückt ", cTaste, 3);
				break;
		}
		NO_INTERRUPTS {
			ft.tasten[devFAT_FT][cTaste] = NOT_PRESSED;		// bearbeitet -> tastendruck ruecksetzen
		}
	}
	return;
}


