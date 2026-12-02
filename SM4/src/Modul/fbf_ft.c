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
	uint8_t key;
	if (get_keyboard() != devFBF_FT)
		return;

	switch (cTaste) {
	case FT_TasteBMZRueck: key = Taste_BMZ_Rueck; break;
	case FT_TasteUEEPruef: key = Taste_UE_Pruefen; break;
	case FT_TasteAkustikAb: key = Taste_Akustik; break;
	case FT_TasteUEEAb: key = Taste_UE_Ab; break;
	case FT_TasteBFSAb: key = Taste_Brandfall; break;
	default:
		printDbgLevelInt(DebugFrontendWarning, "FBF: Unbekannte Taste ", cTaste, 3);
		return;
	}

	if ((ft.tasten[devFBF_FT][cTaste] != NOT_PRESSED) == (cState != 0))
		return;
	NO_INTERRUPTS {
		ft.tasten[devFBF_FT][cTaste] = cState ? PRESSED : NOT_PRESSED;
	}
	FbfButtonEvent(key, cState);
}



