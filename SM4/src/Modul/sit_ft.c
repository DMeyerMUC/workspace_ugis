/*
 * sit_ft.c
 *
 *  Created on: 09.05.2022
 *      Author: samuel.henker
 *
 *  SH250917 Wartungsmodus als LED im UGIS verteilen hinzu
 *  SH250912 isEineTasteLangerDruck() hinzu
 */

#include "sit_ft.h"
#include "stdint.h"
#include "hardware.h"
#include "anzeige.h"
#include "timer.h"
#include "frontend.h"
#include "tastenfunktionen.h"
#include "history.h"
#include "display.h"
#include "rtc.h"
#include "fbf.h"//isTasterAkustikAbPressed

//Variablen
uint8_t SummerCheck=false;//SH241118 Taste Summer ab laenger gedrueckt?

//Prototypen
void SpecialOptionAkustik(void);//SH251031 Taste Summer ab schaltet Akustik ab: ausgelagert

/*
 * \brief Fuehrt die ggf. noetigen Schritte aus, im Falle eines langen Tastendrucks aus.
 *
 * \details Sobald eine Taste mind. 2 Sekunden gedrueckt ist, wird in \ref OnTimerTasteSec()
 * ein Flag gesetzt und anschliessend in \ref ProcessFT() diese Funktion gerufen.
 * Falls eine Aktion ausgefuehrt wird, wird die jeweilige Taste(n) wieder zurueckgesetzt.
 *
 */
void CheckSITLangerTastendruck()//zyklisch waehrend Taste(n) gedrueckt
{
	//if (ft.tasten[devSIT_FT][KEY_SIT_Akustik] )
		//CommTxString(COM1, "\tAkustik:");CommTxShort(COM1, ft.tasten[devSIT_FT][KEY_SIT_Akustik]);CommTxChar(COM1, SummerCheck);//

	///Ebene + Up
	// beide Tasten gedrueckt, eine davon >= 5s und Differenz <= 1 -> Wartungsmodus an oder aus
	if (isZweiTastenLangerDruck(5, 1000, devSIT_FT, KEY_SIT_Level, KEY_SIT_Up))
	{
		//CommTxString(COM1, "\t Taste Ebene+Up 5s");//
		if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus)
		{
			//CommTxString(COM1, "\tSIT Wartungsmodus Taste stopp");//
			FBFLed2Arr(State_Wartungsmodus, tLED_OFF);//SH250917 Wartungsmodus verteilen, auch selber abholen
		}
		else
		{
			//CommTxString(COM1, "\tSIT Wartungsmodus Taste lange start");//
			FBFLed2Arr(State_Wartungsmodus, tLED_ON); //SH250917 Wartungsmodus verteilen, auch selber abholen
		}

		NO_INTERRUPTS {
			ft.tasten[devSIT_FT][KEY_SIT_Level] = NOT_PRESSED;
			ft.tasten[devSIT_FT][KEY_SIT_Up] = NOT_PRESSED;
		}
	}

	if(!isEineTasteLangerDruck())//SIT/FAT: nur eine Taste lange gedrueckt)
	{
		//CommTxString(COM1, "\tnur 1 Taste");//
		return;//sind 2Tasten gedrueckt: abbrechen(Auswertung oben)
	}

///Ebene
	//Ebene 5s Tastendruck -> History
	if(ft.tasten[devSIT_FT][KEY_SIT_Level] >= 50)
	{
		//CommTxString(COM1, "\t Taste Ebene 5s");//
		NO_INTERRUPTS	{
			ft.tasten[devSIT_FT][KEY_SIT_Level] = NOT_PRESSED;
		}
		special_state(special_history);
	}
	else if (ft.tasten[devSIT_FT][KEY_SIT_Akustik] >= 50)
	{
		//CommTxString(COM1, "...losgelassen 5sec = Lampentest");//
		NO_INTERRUPTS {
			ft.tasten[devSIT_FT][KEY_SIT_Akustik] = NOT_PRESSED;
		}
		special_state(special_lampentest);
	}

///Down
	// 5s Tastendruck runter -> Kontrasteinstellung
	else if (ft.tasten[devSIT_FT][KEY_SIT_Down] >= 50)
	{
		//CommTxString(COM1, "\t Taste Down 5s");//
		NO_INTERRUPTS {
			ft.tasten[devSIT_FT][KEY_SIT_Down] = NOT_PRESSED;
		}
		special_state(special_contrast);
	}

///Up
	// 2s Tastendruck hoch -> BMZ rueckstellung
	else if(ft.tasten[devSIT_FT][KEY_SIT_Up] >= 20)
	{
		//CommTxString(COM1, "\tTaste up 2sec");//CommTxChar(COM1, deviceConfig->cSpecialOption);//
		NO_INTERRUPTS
		{
			ft.tasten[devSIT_FT][KEY_SIT_Up] = NOT_PRESSED;
		}
		if(sysconpro_config.SITWABMZRueckstellen())
		{
			if (special_state(special_generic)) {
				DispString(1,0, "BMZ rückstellen...      ");
				stopp_special_generic(2000);
			}
			//CommTxString(COM1, "\tTaste>2s UP = BMZr.");//
			SysEvent2Flash("INF022 SIT Taste->BMZrueck");//max. 27Zeichen Ereignisspeicher
			FBFTaste2Arr(Taste_BMZ_Rueck, T_DOWN);
		}
	}

}

void Keyboard_SIT_FT(uint8_t cTaste, uint8_t cState)
{
	//wenn Taste gedrueckt 1x hier -> dann immer zyklisch CheckLangerTastendruck() -> wieder hier wenn losgelassen

	// Nur DIP -> speichern und weg
	if (cTaste >= KEY_SIT_DIP1) {
		NO_INTERRUPTS {
			ft.tasten[devSIT_FT][cTaste] = cState;
		}
		char debug_text[30] = {0};
		strcat(debug_text, s_SIT_KEYs[cTaste]);
		strcat(debug_text, " ");
		strcat(debug_text, s_FT_LED_STATES[cState]);
		printDbgLevel(DebugFrontendInfo, "SIT: DIP empfangen ", debug_text);
		return;
	}

	// Taste war nicht gedrueckt und ist jetzt gedrueckt
	if (cState && ft.tasten[devSIT_FT][cTaste] == NOT_PRESSED)
	{
		NO_INTERRUPTS
		{
			ft.tasten[devSIT_FT][cTaste] = PRESSED;
		}
		// Ist Timer intialisiert, aber laeuft grad nicht? Dann starten
		if (INIT_TIMER != m_Timer_Taste_100msec && TIMER_STOPPED == GetTimerState(m_Timer_Taste_100msec))
			ReStartTimer(m_Timer_Taste_100msec);
	}




	// SIT: Summer ab 2s Summer ab ->Alarmierung ab an die Zentrale gesendet wird (>5sec Lampentest siehe oben)
	else if (!cState && cTaste == KEY_SIT_Akustik && ft.tasten[devSIT_FT][KEY_SIT_Akustik] >= LONG_SHORT_BORDER * 10
			&& ft.tasten[devSIT_FT][KEY_SIT_Akustik] < 50)
	{
		NO_INTERRUPTS
		{
			ft.tasten[devSIT_FT][cTaste] = NOT_PRESSED;
		}

#ifndef BMZ_Daitem	//bei Daitem sofort(siehe unten) - andere erst nach 2sec(hier)
		//CommTxString(COM1, "\tTasten SuAb = Sirenen werden stumm...");//
		SpecialOptionAkustik();
#endif


	}






	// Taste ist nicht mehr gedrueckt, wurde aber <2s gedrueckt
	else if (!cState && ft.tasten[devSIT_FT][cTaste] >= PRESSED && ft.tasten[devSIT_FT][cTaste] <= LONG_SHORT_BORDER * 10) {
		NO_INTERRUPTS {
			ft.tasten[devSIT_FT][cTaste] = UNACKED_PRESSED;
		}
	}

	// Taste ist nicht mehr gedrueckt
	else if (!cState) {
		NO_INTERRUPTS {
			ft.tasten[devSIT_FT][cTaste] = NOT_PRESSED;
		}
		if (cTaste == KEY_SIT_Akustik && get_current_ebene() == lvl_lampentest)
			StoppSummerLEDsLampentest(false);		// LEDs und Summer aus, wenn nicht mehr gedrueckt bei Lampentest
	}

	// Taste wurde kurz gedruecked und noch nicht bearbeitet
	if (ft.tasten[devSIT_FT][cTaste] == UNACKED_PRESSED) {
		switch (cTaste) {
			case KEY_SIT_Down:
				scroll(scroll_down);//Displaycontrast=dunkler
				break;
			case KEY_SIT_Up:
				scroll(scroll_up);//Displaycontrast=heller
				break;
			case KEY_SIT_Akustik:
#ifdef BMZ_Daitem//bei Daitem sofort(hier) - andere erst nach 2sec(siehe oben)
				SpecialOptionAkustik();// Daitem: Akustik sofort stumm schalten	wenn aktiviert
#endif
				// Taste Summer bei losgelassen als gedrueckt ins Array legen
				// Bei manchen Zentralen und Haken gesetzt wird Summer an die BMZ gesendet
				// Um zu verhindern, dass die Taste auch bei langem Druck ins Array gelegt wird,
				// wird die Taste erst bei losgelassen als gedrueckt ins Array gelegt.
				FBFTaste2Arr(Taste_Summer_Ab, T_DOWN);
				summer_pressed();
				break;
			case KEY_SIT_Level:
				switch_ebene(lvl_auto);
				break;
			default:
				printDbgLevelInt(DebugFrontendWarning, "SIT: Unbekannte Taste gedrückt ", cTaste, 3);
				break;
		}
		NO_INTERRUPTS {
			ft.tasten[devSIT_FT][cTaste] = NOT_PRESSED;		// bearbeitet -> tastendruck ruecksetzen
		}
	}

	SummerCheck=false;//SH241118 egal welche Taste gedrueckt/losgelassen

	return;
}

void SpecialOptionAkustik(void)//SH251031 ausgelagert da bei Daitem gleiche Funktion nur sofort und nicht erst nach 2sec lang druecken
{
	if(sysconpro_config.SITWAAkustikStumm())
	{
		//CommTxString(COM1, "\tTasten SuAb = Sirenen werden stumm...");//
		if (special_state(special_generic)) {
			DispString(1,0, "Akustik stummschalten...");
			stopp_special_generic(2000);
		}

		if(isTasterAkustikAbPressed==T_DOWN)//SH251031 umschalten - sonst kann nie wieder auschalten
		{
			//CommTxString(COM1, "\tTasten Ak=an ");//
			FBFTaste2Arr(Taste_Akustik, T_UP);
			SysEvent2Flash("INF022 SIT Taste->Akust_UP");//max. 27Zeichen Ereignisspeicher
			//FBFLed2Arr(LED_Key_AK, tLED_ON);//FBF-LED nicht!! Hat nicht FW gemacht!!
			//falls BWA: wenn an BMZ gesendet: ReStartTimer(m_TimerBF_LedAkustikAb) -> in Anpassung falls nur stumm schalten
		}
		else//taste war nicht gedrueckt
		{
			//CommTxString(COM1, "\tTasten Ak=ab ");//
			FBFTaste2Arr(Taste_Akustik, T_DOWN);
			SysEvent2Flash("INF022 SIT Taste->Akust_DWN");//max. 27Zeichen Ereignisspeicher
			//FBFLed2Arr(LED_Key_AK, tLED_ON);//FBF-LED nicht!! Hat nicht FW gemacht!!
		}
	}
}





/* nun zentral in tastenfunkionen.c InputAction()

//aufgerufen in tastenfunktionen.c input1_on()
void SIT_Input1(uint8_t OnOff)//SIT: Wartungsmodus(kein ESPA) | Webacc: Wartungsmodus+LED+Msg an Server(mit Prio)
{
	struct MELDUNG ActMsg;
	static uint8_t oldWartungsmodus=0;
	if (OnOff == OFF)
		printDbgLevel(DebugFrontendInfo, "DBG4815 Input 1 ","OFF");
	else
		printDbgLevel(DebugFrontendInfo, "DBG4815 Input 1 ","ON");
	//CommTxString(COM1, "\t\tSIT Input 1Wartungsmod:");CommTxChar(COM1, OnOff+0x30);//
	//CommTxString(COM1, "\t  Wartungsmodus   :");CommTxChar(COM1, (IFStatus & FAT_FT_Wartungsmodus)+0x30); //
	//CommTxString(COM1, "\t  oldWartungsmodus:");CommTxChar(COM1, oldWartungsmodus+0x30); //
	//CommTxString(COM1, "\t  Webacc/SIT      :");CommTxChar(COM1, get_display()+0x30); //
	//CommTxString(COM1, "\t  Webacc          :");CommTxChar(COM1, mobileFInterface+0x30); //

	//Wartungsmodus während Revision an(danach: wie vorher)
	if(OnOff==ON) //soll an
	{
		if(!(GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus))
		{
			oldWartungsmodus=false;//war aus
			FBFLed2Arr(State_Wartungsmodus, tLED_ON); //SH250917 Wartungsmodus verteilen, auch selber abholen
		}
		else
			oldWartungsmodus=true;//war an
	}
	else if((OnOff==OFF) && (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & FT_Wartungsmodus) && (oldWartungsmodus==false))//soll aus, ist an, war aus
		FBFLed2Arr(State_Wartungsmodus, tLED_OFF);//SH250917 im UGIS verteilen auch selber abholen
	else
		oldWartungsmodus=false;

	//Meldung erstellen->dann versenden?!
	if(myDevice == devWA_FT)
	{
		//LED "Revision" an WA
		if(OnOff==ON) FT_Set_LED(devSIT_FT, LED_SIT_Revision, tLED_ON);
		else 					FT_Set_LED(devSIT_FT, LED_SIT_Revision, tLED_OFF);

		if (mobileFInterface != t_IfNo)
		{
			//CommTxString(COM1, "\tSET_MELDUNG_IN1:");CommTxChar(COM1, cTestmodus);//CommTxChar(COM1, cAktMsg);CommTxChar(COM1, 0x20);//
			InitMsg(&ActMsg);
			strcpy(ActMsg.szGruppe,"000000INPUT");
			strcpy(ActMsg.szMelder,"001");
			strcpy(ActMsg.szText1 ,"    Eingang1 aktiv ");
			strcpy(ActMsg.szText2 ,"  Revisionsmodus   ");
			strcpy(ActMsg.szText3 ,"                   ");
			if(OnOff==ON) {
				ActMsg.cModus = SET_SYSTEMABSCHALTUNG;
				MsgAdd(ActMsg, sSrcSelf);
			} else {
				ActMsg.cModus = RESET_SYSTEMABSCHALTUNG;
				MsgDelete(ActMsg, sSrcSelf);
			}
		}

	}
}


void SIT_Input2(uint8_t OnOff)
{
	struct MELDUNG ActMsg;
	if (OnOff == OFF)
		printDbgLevel(DebugFrontendInfo, "DBG4816 Input 2 ","OFF");
	else
		printDbgLevel(DebugFrontendInfo, "DBG4816 Input 2 ","ON");
	//CommTxString(COM1, "\tInput 2:");CommTxChar(COM1, OnOff+0x30); CommTxChar(COM1, mobileFInterface+0x30); //

	//LED "Revision" an WA
	//if(OnOff==ON)	FT_Set_LED(devSIT_FT, LED_SIT_Gateway, tLED_ON);//
	//else					FT_Set_LED(devSIT_FT, LED_SIT_Gateway, tLED_OFF);//

	if (mobileFInterface != t_IfNo)
	{
		//CommTxString(COM1, "\tSET_MELDUNG_IN1:");CommTxChar(COM1, cTestmodus);//CommTxChar(COM1, cAktMsg);CommTxChar(COM1, 0x20);//
		InitMsg(&ActMsg);
		strcpy(ActMsg.szGruppe,"000000INPUT");
		strcpy(ActMsg.szMelder,"002");
		strcpy(ActMsg.szText1 ,"    Eingang2 aktiv ");
		strcpy(ActMsg.szText2 ," neutral an Server ");
		strcpy(ActMsg.szText3 ,"                   ");
		if(OnOff==ON) {
			ActMsg.cModus = SET_SYSTEMABSCHALTUNG;
			MsgAdd(ActMsg, sSrcSelf);
		} else {
			ActMsg.cModus = RESET_SYSTEMABSCHALTUNG;
			MsgDelete(ActMsg, sSrcSelf);
		}
	}
}
*/
