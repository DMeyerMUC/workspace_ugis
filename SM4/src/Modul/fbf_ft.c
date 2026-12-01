/*
 * FBF_FT.c
 *
 *  Created on: 09.05.2022
 *      Author: samuel.henker
 */
#include "fbf_ft.h"
#include "stdint.h"
#include "hardware.h"
#include "anzeige.h"
#include "timer.h"
#include "frontend.h"
//#include "fbf.c"    //DM220519 Warum include auf c Datei
#include "fbf.h"


//siehe fbf.c
//extern uint8_t isTasterAkustikAbPressed = false;//SH231212 fuer Brandwarn global weil auch in onTimerBF
//extern uint8_t isTasterUEEAbPressed = false;//SH231220 auch wenn anderes Geraet setzt
//extern uint8_t isTasterBFSAbPressed = false;


/**
 * \brief Fuehrt die ggf. noetigen Schritte aus, im Falle eines langen Tastendrucks aus.
 *
 * \details Sobald eine Taste mind. 2 Sekunden gedrueckt ist, wird in \ref OnTimerTasteSec()
 * ein Flag gesetzt und anschliessend in \ref ProcessFT() diese Funktion gerufen.
 * Falls eine Aktion ausgefuehrt wird, wird die jeweilige Taste(n) wieder zurueckgesetzt.
 *
 */
void CheckFBFLangerTastendruck() {
	// keine speziellen Funktionen fuer langen Tastendruck -> nix tun
}



void Keyboard_FBF_FT(uint8_t cTaste, uint8_t cState)
{

	// Nur ignorieren, wenn kein FBF
	if (get_keyboard() != devFBF_FT)
		return;				// kein FBF konfiguriert -> ignorieren

	// Taste gedrueckt, direkt bearbeiten
	if (cState) {
		// Bei FBF: Wenn nicht-rastende Taste gedrueckt, direkt lossenden

		// Taste BMZ rueck: Wird direkt gesendet
		if (cTaste == FT_TasteBMZRueck) {
			FBFLed2Arr(LED_BMZ_Rueck, tLED_RESET_NO_TIMER);
			FBFTaste2Arr(Taste_BMZ_Rueck, T_DOWN);
			NO_INTERRUPTS {
				ft.tasten[devFBF_FT][cTaste] = PRESSED;
			}
		// Taste UE pruefen: Wird direkt gesendet
		}
		else if( (cTaste == FT_TasteUEEPruef) && !isTasterUEEAbPressed && !(StateUE&0x03) )//SH241030 SH260707 nur wenn nicht abgeschaltet
		{
			FBFTaste2Arr(Taste_UE_Pruefen, T_DOWN);
			NO_INTERRUPTS
			{
				ft.tasten[devFBF_FT][cTaste] = PRESSED;
			}
		// Alle anderen Tasten: Jetzt bearbeiten
		} else {
			NO_INTERRUPTS {
				ft.tasten[devFBF_FT][cTaste] = UNACKED_PRESSED;
			}
		}
	// Taste losgelassen, nix tun, ausser UE pruefen und BMZ rueck. Hier wegen nicht-rastender Taste direkt in Array
	} else {
		NO_INTERRUPTS {
			ft.tasten[devFBF_FT][cTaste] = NOT_PRESSED;
		}
		if (cTaste == FT_TasteBMZRueck)
		{
			// FBFTaste2Arr(Taste_BMZ_Rueck, T_UP);		// MS250416: Auskommentiert, da nur noch T_DOWN fuer BMZ Rueckstellen gespeichert wird
		}
		else if( (cTaste == FT_TasteUEEPruef) && !isTasterUEEAbPressed && !(StateUE&0x03))//SH241030 SH260707 nur wenn nicht abgeschaltet: Verriegelt
		{
			FBFTaste2Arr(Taste_UE_Pruefen, T_UP);
		}
	}

	// Taste wurde kurz gedrueckt und noch nicht bearbeitet
	if (ft.tasten[devFBF_FT][cTaste] == UNACKED_PRESSED) {
		switch (cTaste) {
			case FT_TasteAkustikAb:
				// war bereits gerastet, jetzt nicht mehr
				if (isTasterAkustikAbPressed) {
					FBFLed2Arr(LED_Key_AK, tLED_OFF);
					FBFTaste2Arr(Taste_Akustik, T_UP);

				// ist jetzt gerastet
				} else {
					FBFLed2Arr(LED_Key_AK, tLED_ON);
					FBFTaste2Arr(Taste_Akustik, T_DOWN);
				}
				isTasterAkustikAbPressed = !isTasterAkustikAbPressed;
				break;
			case FT_TasteUEEAb:
				if (isTasterUEEAbPressed)
				{
					FBFLed2Arr(LED_Key_UE_Ab, tLED_OFF);
					FBFTaste2Arr(Taste_UE_Ab, T_UP);
				} else {
					FBFLed2Arr(LED_Key_UE_Ab, tLED_ON);
					FBFTaste2Arr(Taste_UE_Ab, T_DOWN);
				}
				isTasterUEEAbPressed = !isTasterUEEAbPressed;
				break;
			case FT_TasteBFSAb:
				if (isTasterBFSAbPressed) {
					FBFLed2Arr(LED_Key_BF, tLED_OFF);
					FBFTaste2Arr(Taste_Brandfall, T_UP);
				} else {
					FBFLed2Arr(LED_Key_BF, tLED_ON);
					FBFTaste2Arr(Taste_Brandfall, T_DOWN);
				}
				isTasterBFSAbPressed = !isTasterBFSAbPressed;
				break;
			case FT_TasteBMZRueck:
			case FT_TasteUEEPruef:
				// Wird oben ausgefuehrt
				break;
			default:
				printDbgLevelInt(DebugFrontendWarning, "FBF: Unbekannte Taste gedrückt ", cTaste, 3);
				break;
		}
		NO_INTERRUPTS {
			ft.tasten[devFBF_FT][cTaste] = NOT_PRESSED;		// bearbeitet -> tastendruck ruecksetzen
		}
	}

	return;
}



