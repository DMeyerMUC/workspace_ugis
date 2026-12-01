/*
 * fba_ft.c
 *
 *  Created on: 04.09.2024
 *      Author: M.S.
 */
#include "fba_ft.h"
#include "utils.h"
#include "frontend.h"
#include "moduldata.h"
#include "tastenfunktionen.h"
#include "anzeige.h"



void Keyboard_FBA_FT(uint8_t cTaste, uint8_t cState)//Taste wurde gedrückt/losgelassen
{

	// Nur ignorieren, wenn kein FBA
	if (myDevice != devFBA_FT)
		return;				// kein FBA konfiguriert -> ignorieren

	if (is_taste(myDevice, cTaste)) {
		if (cState)
			NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = PRESSED; }
		else
			NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = NOT_PRESSED; }
	} else {
		printDbgLevelFormat(DebugError, "FBA: Ungültige Taste 0x%02X, Zustand 0x%02X\n", cTaste, cState);
		return;
	}

	if (cTaste == KEY_FBA_BMZRueckst) {
		if (cState) {
			FBFTaste2Arr(Taste_BMZ_Rueck, T_DOWN);
			NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = PRESSED; }
			FT_Set_LED(myDevice, LED_Relais_FBA_BMZ_Rueck, tLED_ON);	    // TODO +++
		} else {
			// FBFTaste2Arr(Taste_BMZ_Rueck, T_UP);		// MS250416: Auskommentiert, da nur noch T_DOWN fuer BMZ Rueckstellen gespeichert wird
			NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = NOT_PRESSED; }
			FT_Set_LED(myDevice, LED_Relais_FBA_BMZ_Rueck, tLED_OFF);			// TODO +++
		}
	} else if (cTaste == KEY_FBA_Akustik) {
		if (cState) {
			FBFTaste2Arr(Taste_Akustik, T_DOWN);
			summer_pressed();
			NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = PRESSED; }
			FT_Set_LED(myDevice, LED_Relais_FBA_Akustik, tLED_ON);			// TODO +++
		} else {
			FBFTaste2Arr(Taste_Akustik, T_UP);
			NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = NOT_PRESSED; }
			FT_Set_LED(myDevice, LED_Relais_FBA_Akustik, tLED_OFF);			// TODO +++
		}

	} else {
		if (cTaste == INPUT_FBA_Brandalarm) {
			if (cState) {
				NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = PRESSED; }
				FT_Set_LED(myDevice, LED_FBA_Brandalarm, tLED_ON);            // TODO +++
			} else {
				NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = NOT_PRESSED; }
				FT_Set_LED(myDevice, LED_FBA_Brandalarm, tLED_OFF);			// TODO +++
			}
		} else if (cTaste == INPUT_FBA_Stoerung) {
			if (cState) {
				NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = PRESSED; }
				FT_Set_LED(myDevice, LED_FBA_Stoerung, tLED_ON);				// TODO +++
			} else {
				NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = NOT_PRESSED; }
				FT_Set_LED(myDevice, LED_FBA_Stoerung, tLED_OFF);			// TODO +++
			}
		} else if (cTaste == INPUT_FBA_Fernalarm) {
			if (cState) {
				NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = PRESSED; }
				FT_Set_LED(myDevice, LED_FBA_Fernalarm, tLED_ON);			// TODO +++
			} else {
				NO_INTERRUPTS { ft.tasten[myDevice][cTaste] = NOT_PRESSED; }
				FT_Set_LED(myDevice, LED_FBA_Fernalarm, tLED_OFF);			// TODO +++
			}
		}
		printDbgLevelFormat(DebugError, "FBA: Eingang %s, Zustand %s. Wird ignoriert, da mit SM4 nicht in Benutzung.\n", s_FBA_KEYs[cTaste], cState ? "gedrückt" : "losgelassen");
	}
	return;
}
