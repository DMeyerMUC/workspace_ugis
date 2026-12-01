/*
 * fbf_c.c
 *
 *  Created on: 30.09.2021
 *      Author: minyi.zhang
 */
#include <stdint.h>
#include <r_cmt_rx_if.h>
#include "fbf_c.h"
#include "frontend.h"//SH220503
#include "seriell.h"
#include "timer.h"
//device_hw
#include "hardware.h"
#include "display.h"

//interface
#include "BMZ_Interface.h"
#ifdef BMZ_TycoRBUS
	#include"BMZ_TycoRBUS.h" //COM_E SH220110
#endif

// shared
#include "timer.h"
#include "anzeige.h"
#include "frontend.h"

//Variablen
char cFbfcMeldungsnummer=0;//SH220325 FBF-C vor Meldungen laufende Nummer


/**
 * \brief Fuehrt die ggf. noetigen Schritte aus, im Falle eines langen Tastendrucks aus.
 *
 * \details Sobald eine Taste mind. 2 Sekunden gedrueckt ist, wird in \ref OnTimerTasteSec()
 * ein Flag gesetzt und anschliessend in \ref ProcessFT() diese Funktion gerufen.
 * Falls eine Aktion ausgefuehrt wird, wird die jeweilige Taste(n) wieder zurueckgesetzt.
 *
 */
void CheckFBFCLangerTastendruck() {
	if (ft.tasten[devFBF_C][KEY_FBFC_Lampentest] >= 50) {
		NO_INTERRUPTS {
			ft.tasten[devFBF_C][KEY_FBFC_Lampentest] = NOT_PRESSED;
		}
		special_state(special_contrast);
	}
}

//speziell FBF-C:
void Keyboard_FBF_C(uint8_t cTaste, uint8_t cState)//SH211222 hinzu Angesprungen wenn Taste gedrückt
{
	summer_pressed();		// Summer aus, falls an

	// Taste war nicht gedrueckt und ist jetzt gedrueckt
	if (cState && ft.tasten[devFBF_C][cTaste] == NOT_PRESSED) {
		// Lampentest hat langen Tastendruck (Kontrast) -> als gedrueckt markieren, damit Zeit gezaehlt werden kann
		if (cTaste == KEY_FBFC_Lampentest) {
			NO_INTERRUPTS {
				ft.tasten[devFBF_C][cTaste] = PRESSED;
			}
		// alles andere gleich bearbeiten
		} else {
			NO_INTERRUPTS {
				ft.tasten[devFBF_C][cTaste] = UNACKED_PRESSED;
			}
		}
		// Ist Timer intialisiert, aber laeuft grad nicht? Dann starten
		if (INIT_TIMER != m_Timer_Taste_100msec && TIMER_STOPPED == GetTimerState(m_Timer_Taste_100msec))
			ReStartTimer(m_Timer_Taste_100msec);
	}

	else if (!cState) {
		// Lampentest wurde losgelassen vor Ablauf der 5s -> Lampentest, kein Kontrast
		if (cTaste == KEY_FBFC_Lampentest && ft.tasten[devFBF_C][cTaste] >= PRESSED && ft.tasten[devFBF_C][cTaste] <= 50) {
			ft.tasten[devFBF_C][cTaste] = UNACKED_PRESSED;
		} else {
			ft.tasten[devFBF_C][cTaste] = NOT_PRESSED;
		}
	}

	// Taste wurde kurz gedrueckt und noch nicht bearbeitet
	if (ft.tasten[devFBF_C][cTaste] == UNACKED_PRESSED) {
		switch (cTaste) {
			case KEY_FBFC_Alarmier:
				FBFTaste2Arr(Taste_Alarmierung_Ab, T_DOWN);
				break;
			case KEY_FBFC_AkustikAb:
				FBFTaste2Arr(Taste_Akustik, T_DOWN);
				break;
			case KEY_FBFC_Lampentest:
				special_state(special_lampentest);
				break;
			case KEY_FBFC_BMZRueckst:
				FBFTaste2Arr(Taste_BMZ_Rueck, T_DOWN);
				break;
			case KEY_FBFC_AlScroll:
				switch_ebene(lvl_alarm);
				break;
			case KEY_FBFC_AbScroll:
				switch_ebene(lvl_abschaltung);
				break;
			case KEY_FBFC_StScroll:
				switch_ebene(lvl_stoerung);
				break;
			case KEY_FBFC_BfScroll:
				switch_ebene(lvl_brandfallsteuerung);
				break;
			default:
				printDbgLevelInt(DebugFrontendWarning, "FBF-C: Unbekannte Taste gedrückt ", cTaste, 3);
				break;
		}
		NO_INTERRUPTS {
			ft.tasten[devFBF_C][cTaste] = NOT_PRESSED;		// bearbeitet -> tastendruck ruecksetzen
		}
	}

	return;

}
