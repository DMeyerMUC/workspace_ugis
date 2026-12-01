/*
 *  FILE        : hardware.c
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *
 * SH221219 ReadInputKey() überarbeitet da FBF-Erkennung teilweise nicht ging.
 * DM230906 Das darf hier nicht sein, sonst werden fallende Flanken nicht ausgewertet
*/

#include <stdint.h>
#include <string.h>

//Hardware
#include "bluetooth.h"
#include "display.h"
#include "hardware.h"
#include "fbf.h"

//Shared
#include "timer.h"
#include "rtc.h"
#include "flashprog.h"
//#include "4DSystems.h"
#include "watchdog.h"
#include "tastenfunktionen.h"
#include "anzeige.h"

uint16_t cLBetrieb, cLAlarm, cLStoerung, cLAbschaltung;
uint16_t cLVor, cLRueck, cLSummer, cLEbene;
uint16_t cLSab, cLRel, cLFLoeausg, cLFAkustik, cLFUueabge;
uint16_t cLFUueausg,cLFBrandfa, cLFBmzruec, cLFBetrieb;
uint16_t cLDiag1, cLDiag2, cLDiag3, cLDiag4, cLDiag5, cLDiag6;
uint16_t cLFTastaka, cLFTastuea, cLFTastbfa;

uint8_t COM0HD = false;
uint8_t m_Timer_Autoreset;

//---- Variablen fuer Taster Schalter
uint16_t sNewKey,sKeyOld,sActKey,sKey2Process;
uint8_t PrellCount, NewKey;
uint8_t T_EBENE_DOWN = false, T_SUMMER_AB_DOWN=false, T_BLAETTERN_RUECK_DOWN = false, T_BLAETTERN_VOR_DOWN = false;
uint8_t T_EBENE_STATE = false, T_SUMMER_AB_STATE=false, T_BLAETTERN_RUECK_STATE = false, T_BLAETTERN_VOR_STATE = false;
uint8_t T_FBF_BMZRUECK_DOWN = false, T_FBF_UUEPRUEFEN_DOWN = false;
//uint8_t T_FBF_BRANDFALL_DOWN = false, T_FBF_AKUSTIKAB_DOWN = false, T_FBF_UUEAB_DOWN = false;//rastende Tasten
//uint8_t isTasterBFSAbPressed, isTasterAkustikAbPressed, isTasterUEEAbPressed;//SH231223 rastende Tasten wie fromtends siehe fbf.c

uint16_t sNewKeyS,sKeyOldS,sActKeyS,sKey2ProcessS,sSchalter;
uint8_t PrellCountS, NewKeyS;

uint16_t sKeyDebug;

uint16_t KeyCodeOld  = 0;    // Nur fuer DEBUG Zwecke
uint16_t KeyboardOld = 0;


void HwLedSet(gpio_port_pin_t cPin, unsigned char cValue)
{
	switch(cValue)
	{
		case tLED_OFF :
			R_GPIO_PinWrite(cPin, GPIO_LEVEL_LOW);			// Bit wird auf 0 gesetzt
		break;
		case tLED_ON :
			R_GPIO_PinWrite(cPin, GPIO_LEVEL_HIGH);			// Bit wird auf 1 gesetzt
		break;
		case tLED_1HZ	:
		case tBLINK :
			if(cLBSlow==0x01)								// Blinken slow
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_HIGH);
			else
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_LOW);
		break;
		case tLED_2HZ	:											// Blinken fast
			if(cLBFast==0x01)
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_HIGH);
			else
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_LOW);
		break;
	}
}

void SetLed(led_t cLed, zus_t cZustand)
{
	switch(cLed)
	{
		//FAT
		case LED_FAT_Betrieb 		:	cLBetrieb=cZustand;		break;
	 	case LED_FAT_Alarm  		:	cLAlarm=cZustand;		break;
	 	case LED_FAT_Stoer 			:	cLStoerung=cZustand;	break;
	 	case LED_FAT_Ab	  			:	cLAbschaltung=cZustand;	break;
	 	case LED_FAT_KeyDown		:	cLRueck=cZustand;			break;     //DM221125 cLRueck und cLVor vertauscht
	 	case LED_FAT_KeyUp 			:	cLVor=cZustand;		break;
	 	case SUMMER 						:	cLSummer=cZustand;		break;
		case LED_FAT_KeyLevel		:	cLEbene=cZustand;		break;
		case LED_FAT_KeyAkustik	:	cLSab=cZustand;			break;
		case REL_STOER					:	cLRel=cZustand;			break;
		//FBF LED
		case LED_FBF_LAausg			:	cLFLoeausg=cZustand;	break;
		case LED_FBF_AkustikAb	:	cLFAkustik=cZustand;	break;
		case LED_FBF_UEAb				:	cLFUueabge=cZustand;	break;
		case LED_FBF_UEausg			:	cLFUueausg=cZustand;	break;
		case LED_FBF_KeyBFSab		:	cLFBrandfa=cZustand;	break;
		case LED_FBF_BMZrueck		:	cLFBmzruec=cZustand;	break;
		case LED_FBF_Betrieb		:	cLFBetrieb=cZustand;	break;
		//FBF bel.Tasten
		case LED_FBF_KeyAkustik	:	cLFTastaka=cZustand;	break;
		case LED_FBF_KeyUEab		:	cLFTastuea=cZustand;	break;
		case LED_FBF_BFSab			:	cLFTastbfa=cZustand;	break;
		//DiagLED
		case LED_DIAG1				:	cLDiag1=cZustand;		break;
		case LED_DIAG2				:	cLDiag2=cZustand;		break;
		case LED_DIAG3				:	cLDiag3=cZustand;		break;
		case LED_DIAG4				:	cLDiag4=cZustand;		break;
		case LED_DIAG5				:	cLDiag5=cZustand;		break;
		case LED_DIAG6				:	cLDiag6=cZustand;		break;
		default						:							break;
	}
}

//void FT_Set_LED(uint8_t Target, int32_t LedId, uint8_t LedState)//allgem. Fkt zum schalten einer LED
void FT_Set_LED(uint8_t Target, led_t LedId, zus_t LedState)//allgem. Fkt zum schalten einer LED
{
//	if (Target == devNo) { 			// Geraet ist nicht aktiv
//		return;

	SetLed(LedId, LedState);
}



void LedTask(void)
{
	HwLedSet(GPIO_PORT_8_PIN_0, cLBetrieb);
	HwLedSet(GPIO_PORT_8_PIN_1, cLAlarm);
	HwLedSet(GPIO_PORT_8_PIN_2, cLStoerung);
	HwLedSet(GPIO_PORT_8_PIN_3, cLAbschaltung);

	HwLedSet(GPIO_PORT_7_PIN_0, cLVor);
	HwLedSet(GPIO_PORT_7_PIN_1, cLRueck);
	HwLedSet(GPIO_PORT_7_PIN_2, cLSab);
	HwLedSet(GPIO_PORT_7_PIN_3, cLEbene);

	HwLedSet(GPIO_PORT_6_PIN_0, cLFLoeausg);
	HwLedSet(GPIO_PORT_6_PIN_1, cLFAkustik);
	HwLedSet(GPIO_PORT_6_PIN_2, cLFUueabge);
	HwLedSet(GPIO_PORT_6_PIN_3, cLFUueausg);
	HwLedSet(GPIO_PORT_6_PIN_4, cLFBrandfa);
	HwLedSet(GPIO_PORT_6_PIN_5, cLFBmzruec);
	HwLedSet(GPIO_PORT_B_PIN_2, cLFBetrieb);
	HwLedSet(GPIO_PORT_B_PIN_3, cLFTastaka);
	HwLedSet(GPIO_PORT_C_PIN_5, cLFTastuea);
	HwLedSet(GPIO_PORT_C_PIN_6, cLFTastbfa);
																						// dann if BuzzerAktiv
	HwLedSet(GPIO_PORT_2_PIN_4, cLSummer); 		// JP16 Jumper Summer

	HwLedSet(GPIO_PORT_2_PIN_5, cLRel);
	HwLedSet(GPIO_PORT_A_PIN_0, cLDiag1);
	HwLedSet(GPIO_PORT_A_PIN_1, cLDiag2);
	HwLedSet(GPIO_PORT_A_PIN_3, cLDiag3);
	HwLedSet(GPIO_PORT_A_PIN_5, cLDiag4);
	HwLedSet(GPIO_PORT_A_PIN_6, cLDiag5);
	HwLedSet(GPIO_PORT_A_PIN_7, cLDiag6);
}

/*
		bit0  ==> Err COM7												==> GPIO_PORT_9 PIN 0x01
		bit1  ==> FBF Detection 								  ==> GPIO_PORT_B PIN 0x10
		bit2  ==> Input IN3												==> GPIO_PORT_G PIN 0x02
		bit3  ==> Input IN4												==> GPIO_PORT_G PIN 0x03

		bit4  ==> RED Spannung										==> GPIO_PORT_9 PIN 0x08
		bit5  ==> Input IN1												==> GPIO_PORT_4 PIN 0x06
		bit6  ==> Input IN2												==> GPIO_PORT_4 PIN 0x07
		bit7  ==> FBF UE Ab												==> GPIO_PORT_C PIN 0x00

		bit8  ==> FBF Akustik Ab									==> GPIO_PORT_C PIN 0x01
		bit9  ==> FBF UE pruefen									==> GPIO_PORT_C PIN 0x02
		bit10 ==> FBF BMZ Rueckstellen						==> GPIO_PORT_C PIN 0x03
		bit11 ==> FBF Brandfall Steuerung					==> GPIO_PORT_C PIN 0x04

		bit12 ==> T_Vor														==> GPIO_PORT_4 PIN 0x02
		bit13 ==> T_Ruek													==> GPIO_PORT_4	PIN 0x03
		bit14 ==> T_Summer												==> GPIO_PORT_4 PIN 0x04
		bit15 ==> T_Ebene													==> GPIO_PORT_4 PIN 0x05
 */

uint16_t ReadInputKey(void)//SH221219 ueberarbeitet weil FBF-Erkennung unzuverlaessig
{
	uint8_t ch=0;
	uint16_t sh=0, input=0;
	//input= TTTT FFFF FIIR IIEC
	//T=Tasten FAT
	//F=Tasten FBF
	//I=In1-4
	//R=RedSpg
	//C=Err COM7
	//E=Erkennung FBF angeschlossen

	//FAT Tasten
	ch = R_GPIO_PortRead(GPIO_PORT_4);	// FAT Tasten
	ch &= 0x3c;													// 0x3C =>   0011 1100
	ch = ch << 2;												//->1111 0000
	ch ^= 0xf0;													//drehen
	sh = ch;
	sh = sh << 8;												//Bit12-15
	//input = input + sh;
	input |= sh;//SH221219
	sh=0;

	//Tasten FBF
	ch = R_GPIO_PortRead(GPIO_PORT_C);	// FBF Tasten
	ch &= 0x1f;													// 0x1F =>   0001 1111
	ch = ch << 3;												//->1111 1000
	ch ^= 0xf8;													//drehen
	sh = ch;
	sh = sh << 4;
	//input = input + sh;
	input |= sh;//SH221219
	sh=0;

	//In1-2
	ch = R_GPIO_PortRead(GPIO_PORT_4);	// Input IN1, IN2
	ch &= 0xc0;													// 0xC0 =>     1100 0000
	ch ^= 0xc0;													//drehen
	sh = ch;
	sh = sh >> 1;												//-> 0000 0000 0110 0000
	//input = input + sh;
	input |= sh;//SH221219
	sh=0;

	//In3-4
	ch = R_GPIO_PortRead(GPIO_PORT_G);	// Input IN3, IN4
	ch &= 0x0c;													// 0x0C =>   0000 1100
	ch ^= 0x0c;													//drehen
	sh = ch;
	//input = input + sh;
	input |= sh;//SH221219
	sh=0;

	//RedSpg
	ch = R_GPIO_PortRead(GPIO_PORT_9);	// RED Spg
	ch &= 0x08;													// 0x08 =>   0000 1000
	ch ^= 0x08;												  // drehen
	sh = ch;
	sh = sh << 1;												//->         0001 0000
	//input = input + sh;
	input |= sh;//SH221219
	sh=0;

	//ERR Com7
	ch = R_GPIO_PortRead(GPIO_PORT_9);	// Err COM7
	ch &= 0x01;													// 0x01 =>   0000 0001
	ch ^= 0x01;													//drehen
	//input = input + ch;
	input |= ch;//SH221219
	sh=0;

	//FBF-Erkennung //SH221219 nur Pin ausgewertet
	ch=R_GPIO_PinRead (GPIO_PORT_B_PIN_4);//B4 = FBF-Erkennung: H=kein FBF
	//CommTxString(COM1, "\tReadInputKey B4:" );CommTxChar(COM1, ch );//
	ch=ch<<1;					//-> 0000 0010
	ch ^= 0x02;				//Bit drehen: H=mit FBF
							
	//input = input + ch;
	input |= ch;//SH221219
	sh=0;

	//input = input + 0x0001;							// letztes Bit nicht benutzt //SH221219 raus ist doch ERR-COM7?!
	//CommTxChar(COM1, (unsigned char)input );// vorleztes Bit?
	return(input);
}


void ReadTaster(void)//10ms in onTimerKeyboard()
{
	uint16_t sKey, sKeyS;

	sKey 	= ReadInputKey();//aktuell nicht entprellt
	sKeyS = ReadInputKey();//nochmal??

	sNewKey=0; sNewKeyS=0;

//---- Tasten die gedrueckt sind rausfiltern fuers Erste dann Sonderfunktionen

	if(!(T_EBENE & sKey))
	{
		T_EBENE_DOWN = false;
//		CommTxString(COM1, "\t T_EBENE los");//
//		printDbgLevel(DebugAlways, "DBG6002 onTimerKeyboard T_EBENE_DOWN ","FALSE");

	}
	if(!(T_SUMMER_AB & sKey)) 			T_SUMMER_AB_DOWN = false;
	if(!(T_BLAETTERN_RUECK & sKey)) T_BLAETTERN_RUECK_DOWN = false;
	if(!(T_BLAETTERN_VOR & sKey))		T_BLAETTERN_VOR_DOWN = false;

	if(!(T_FBF_BMZRUECK & sKey))		T_FBF_BMZRUECK_DOWN = false;
	if(!(T_FBF_BRANDFALL & sKeyS))	isTasterBFSAbPressed=false;//T_FBF_BRANDFALL_DOWN = false; SH231223
	if(!(T_FBF_AKUSTIKAB & sKeyS))	isTasterAkustikAbPressed=false;//T_FBF_AKUSTIKAB_DOWN = false;SH231223
	if(!(T_FBF_UUEAB & sKeyS))			isTasterUEEAbPressed=false;//T_FBF_UUEAB_DOWN = false;SH231223

	if(sKeyOld != sKey)
	{
		PrellCount = 0;
		NewKey = 1;
		sKeyOld = sKey;
	}
	if((PrellCount == 6) && (sKey > 0))
	{
		NewKey=0;
		sActKey = sKey;
		//---- doppelklick untersuchen spaeter
		sNewKey = sActKey;
	}
	if(PrellCount < 20)
		PrellCount++;

		//---- Schalter
	if(sKeyOldS != sKeyS)
	{
		PrellCountS = 0;
		NewKeyS = 1;
		sKeyOldS = sKeyS;
	}

	if((PrellCountS == 6) && (sKeyS > 0))
	{
		NewKeyS=0;
		sActKeyS = sKeyS;
		sNewKeyS = sActKeyS;
	}
	if(PrellCountS < 20)
			PrellCountS++;
}

void onTimerKeyboard(void)//10ms
{
	uint16_t sKey, sKeyS;

	ReadTaster();
	sKey=sNewKey;
	sKeyS=sNewKeyS;

//	if(!sKey && !sKeyS)
//		return;
/*
	if (sKey != KeyCodeOld) {
		printDbgHex("DBG2701 Tastencode ",sKey);
		KeyCodeOld = sKey;
	}
*/
//---- Tasten die gedrueckt sind rausfiltern fuers Erste dann Sonderfunktionen

	if(T_EBENE_DOWN) sKey &= ~T_EBENE;
	if(T_EBENE & sKey)
	{
		T_EBENE_DOWN = true;
//		printDbgLevel(DebugAlways, "DBG6001 onTimerKeyboard T_EBENE_DOWN ","TRUE");
//		ReStartTimer(m_Timer_Taste5s);
//		CommTxString(COM1, "\t T_EBENE gedrückt");//
	}

	if(T_SUMMER_AB_DOWN) sKey &= ~T_SUMMER_AB;
	if(T_SUMMER_AB & sKey) T_SUMMER_AB_DOWN = true;

	if(T_BLAETTERN_RUECK_DOWN) sKey &= ~T_BLAETTERN_RUECK;
	if(T_BLAETTERN_RUECK & sKey) T_BLAETTERN_RUECK_DOWN = true;

	if(T_BLAETTERN_VOR_DOWN)	sKey &= ~T_BLAETTERN_VOR;
	if(T_BLAETTERN_VOR & sKey) T_BLAETTERN_VOR_DOWN = true;

	if(T_FBF_BMZRUECK_DOWN)	sKey &= ~T_FBF_BMZRUECK;
	if(T_FBF_BMZRUECK & sKey)	T_FBF_BMZRUECK_DOWN = true;

	if(isTasterBFSAbPressed)	sKeyS &= ~T_FBF_BRANDFALL;//SH231223 T_FBF_BRANDFALL_DOWN
	if(T_FBF_BRANDFALL & sKeyS)	isTasterBFSAbPressed = true;

	if(isTasterAkustikAbPressed)	sKeyS &= ~T_FBF_AKUSTIKAB;//SH231223 T_FBF_AKUSTIKAB_DOWN
	if(T_FBF_AKUSTIKAB & sKeyS)	isTasterAkustikAbPressed = true;

	if(isTasterUEEAbPressed)	sKeyS &= ~T_FBF_UUEAB;//SH231223 T_FBF_UUEAB_DOWN
	if(T_FBF_UUEAB & sKeyS)	isTasterUEEAbPressed = true;

//	if(sKey)
		sKey2Process = sKey;

//	if(sKeyS)
		sKey2ProcessS = sKeyS;
}

void ProcessKeyboard(void)						// in main()
{
	uint16_t TASTE;
//	static uint16_t TasteOld;//SH230222 als Taste gedrueckt-diese nun losgelassen

	if (T_EBENE_STATE != T_EBENE_DOWN) {   //DM230906 Neue Logik
		T_EBENE_STATE = T_EBENE_DOWN;
//		printDbgHex("DBG5400 ProcessKeyboard T_EBENE_STATE ",T_EBENE_DOWN);
		if (T_EBENE_DOWN == true) {
			ReStartTimer(m_Timer_Taste5s);
		} else {
			t_ebene();
			StoppTimer(m_Timer_Taste5s);
		}
	}
	if (T_SUMMER_AB_STATE != T_SUMMER_AB_DOWN) {
		T_SUMMER_AB_STATE = T_SUMMER_AB_DOWN;
//		printDbgHex("DBG5400 ProcessKeyboard T_SUMMER_AB_STATE ",T_SUMMER_AB_DOWN);
		if (T_SUMMER_AB_DOWN == true) {
			ReStartTimer(m_Timer_Taste5s);
		} else {
			t_summer_ab();//Fallende Flanke sonst kein langer Tasten
			StoppTimer(m_Timer_Taste5s);
		}
	}
	if (T_BLAETTERN_RUECK_STATE != T_BLAETTERN_RUECK_DOWN) {
		T_BLAETTERN_RUECK_STATE = T_BLAETTERN_RUECK_DOWN;
//		printDbgHex("DBG5400 ProcessKeyboard T_BLAETTERN_RUECK_STATE ",T_BLAETTERN_RUECK_DOWN);
		if (T_BLAETTERN_RUECK_DOWN == true) {
			t_blaettern_rueck();
		} else {
		}
	}
	if (T_BLAETTERN_VOR_STATE != T_BLAETTERN_VOR_DOWN) {
		T_BLAETTERN_VOR_STATE = T_BLAETTERN_VOR_DOWN;
//		printDbgHex("DBG5400 ProcessKeyboard T_BLAETTERN_VOR_STATE ",T_BLAETTERN_VOR_DOWN);
		if (T_BLAETTERN_VOR_DOWN == true) {
			t_blaettern_vor();
		} else {
		}
	}

//	return;
//---- Taster

		if(sKey2Process)
		{
			TASTE = sKey2Process;
			sKey2Process=0;
			if(m_Timer_Autoreset)
				KillTimer(&m_Timer_Autoreset);
			m_Timer_Autoreset = SetTimer(30000, (void *)StandardAlarmAnzeige); // 30000

/*  DM230906 Die Logik funktioniert nicht
			if(TASTE & T_EBENE)
			{
				TasteOld |= T_EBENE;
				//CommTxString(COM1, "\t\t Taste EBENE gedrueckt");
				ReStartTimer(m_Timer_Taste5s);
				//langer Druck: History
			}
			else if(TasteOld & T_EBENE)//war vorher gedrueckt SH230222
			{
				TasteOld &= ~T_EBENE;
				//CommTxString(COM1, "\t\t Taste EBENE losgelassen");//
				t_ebene();//SH230222 auswerten fallende Flanke sonst langer Tastendruck nicht auswertbar
				StoppTimer(m_Timer_Taste5s);

			}

			if(TASTE & T_SUMMER_AB)
			{
				TasteOld |= T_SUMMER_AB;
				//CommTxString(COM1, "\t\t Taste SUMMER gedrueckt");//
				ReStartTimer(m_Timer_Taste5s);
			}
			else if(TasteOld & T_SUMMER_AB)//war vorher gedrueckt SH230222
			{
				TasteOld &= ~T_SUMMER_AB;
				//CommTxString(COM1, "\t\t Taste SuAb losgelassen");//
				t_summer_ab();//Fallende Flanke sonst kein langer Tasten
				StoppTimer(m_Timer_Taste5s);
			}
			//langer druck: Lampentest

			if(TASTE & T_BLAETTERN_VOR)
				t_blaettern_vor();

			if(TASTE & T_BLAETTERN_RUECK)
				t_blaettern_rueck();
*/
			if(TASTE & T_FBF_BMZRUECK)
				t_fbf_bmzrueck();
		}

//---- FBF Taster, Schalter

	if(sKey2ProcessS)
	{
		TASTE = sKey2ProcessS;
		sKey2ProcessS=0;

		if(TASTE & T_FBF_BRANDFALL)
			t_fbf_brandfall();

		if(TASTE & T_FBF_AKUSTIKAB)
			t_fbf_akustikab();

		if(TASTE & T_FBF_UUEAB)
			t_fbf_uueab();

		if(TASTE & T_FBF_UUEPRUEFEN) if(!(sSchalter & T_FBF_UUEPRUEFEN))	// ON
			t_fbf_uuepruefen_on();

		if(!(TASTE & T_FBF_UUEPRUEFEN)) if(sSchalter & T_FBF_UUEPRUEFEN)	// OFF
			t_fbf_uuepruefen_off();

//---- other INPUTS

		if(TASTE & SVER) if(!(sSchalter & SVER))								// ON Red Spg. Eingang
			sver_on();

		if(!(TASTE & SVER)) if(sSchalter & SVER)								// OFF
			sver_off();

		if(TASTE & INPUT2) if(!(sSchalter & INPUT2))						// ON INPUT2
			input2_on();

		if(!(TASTE & INPUT2)) if(sSchalter & INPUT2)						// OFF
			input2_off();

		if(TASTE & INPUT1) if(!(sSchalter & INPUT1))						// ON INPUT1
			input1_on();

		if(!(TASTE & INPUT1)) if(sSchalter & INPUT1)						// OFF
			input1_off();
/*
		if(TASTE & INPUT4) if(!(sSchalter & INPUT4))						// ON INPUT4
			input4_on();

		if(!(TASTE & INPUT4)) if(sSchalter & INPUT4)						// OFF
			input4_off();

		if(TASTE & INPUT3) if(!(sSchalter & INPUT3))						// ON INPUT3
			input3_on();

		if(!(TASTE & INPUT3)) if(sSchalter & INPUT3)						// OFF
			input3_off();
*/
		if(TASTE & FBF_PRESENT) if(!(sSchalter & FBF_PRESENT))	// FBF Erkennung
			fbf_gefunden(true);

		if(!(TASTE & FBF_PRESENT)) if(sSchalter & FBF_PRESENT)	// OFF
			fbf_gefunden(false);

		sSchalter	= TASTE;
	}
}

void SetCom0_RS232(void)
{
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_HIGH);		// COM 232
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_0, GPIO_LEVEL_LOW);			// RTS 9V Output
}

void SetCom0_RS485VD(void)
{
	COM0HD = false;
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_LOW);			// COM 485
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_1, GPIO_LEVEL_LOW);			// receive enable
	R_GPIO_PinWrite(GPIO_PORT_1_PIN_5, GPIO_LEVEL_HIGH);		// driver enable
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_LOW);			// VD
}

void SetCom0_RS485HD(void)
{
	COM0HD = true;
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_LOW);			// COM 485
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_HIGH);		// HD
	EN_0_DR(tRECEIVE);																			// receive enable
}

void EN_0_DR(zus_t cZustand)
{
	if(COM0HD)
	{
		if(cZustand == tSEND)
			{
				R_GPIO_PinWrite(GPIO_PORT_3_PIN_1, GPIO_LEVEL_HIGH);	// COM0 Driver Enable
				R_GPIO_PinWrite(GPIO_PORT_1_PIN_5, GPIO_LEVEL_HIGH);
			}
		if(cZustand == tRECEIVE)
			{
				R_GPIO_PinWrite(GPIO_PORT_1_PIN_5, GPIO_LEVEL_LOW);		// COM0 Receiver Enable
				R_GPIO_PinWrite(GPIO_PORT_3_PIN_1, GPIO_LEVEL_LOW);
			}
	}
}

void EN_2_DR(zus_t cZustand)
{
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_4,GPIO_LEVEL_HIGH);		// COM2 Driver Enable
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_4,GPIO_LEVEL_LOW);		// COM2 Receiver Enable
}

void EN_3_DR(zus_t cZustand)//nicht genutzt
{
/*
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_3_PIN_0,GPIO_LEVEL_HIGH);		// COM2 Driver Enable
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_3_PIN_0,GPIO_LEVEL_LOW);		// COM2 Receiver Enable
*/
}

void EN_4_DR(zus_t cZustand)
{
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_3_PIN_4,GPIO_LEVEL_HIGH);		// COM4 Driver Enable
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_3_PIN_4,GPIO_LEVEL_LOW);		// COM4 Receiver Enable
}

void EN_5_DR(zus_t cZustand)
{
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_J_PIN_3,GPIO_LEVEL_HIGH);		// COM5 Driver Enable
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_J_PIN_3,GPIO_LEVEL_LOW);		// COM5 Receiver Enable
}

void EN_9_DR(zus_t cZustand)//SM4
{
	nop();//bei FAT6 nicht vorhanden - sonst fehler in seriell.c
}


void EN_DIAG_LED(zus_t cZustand)
{
	if(cZustand == tLED_ON)
	{
		R_GPIO_PinWrite(GPIO_PORT_G_PIN_0, GPIO_LEVEL_LOW);		//
		R_GPIO_PinWrite(GPIO_PORT_G_PIN_1, GPIO_LEVEL_LOW);		//
		R_GPIO_PinWrite(GPIO_PORT_7_PIN_4, GPIO_LEVEL_LOW);		//
		R_GPIO_PinWrite(GPIO_PORT_F_PIN_5, GPIO_LEVEL_LOW);		//
	}
	if(cZustand == tLED_OFF)
	{
		R_GPIO_PinWrite(GPIO_PORT_G_PIN_0, GPIO_LEVEL_HIGH);
		R_GPIO_PinWrite(GPIO_PORT_G_PIN_1, GPIO_LEVEL_HIGH);
		R_GPIO_PinWrite(GPIO_PORT_7_PIN_4, GPIO_LEVEL_HIGH);
		R_GPIO_PinWrite(GPIO_PORT_F_PIN_5, GPIO_LEVEL_HIGH);
	}
}

void output_ports_configure_fat6hw(void)
{
	R_GPIO_PortDirectionSet(GPIO_PORT_A, GPIO_DIRECTION_OUTPUT, 0xeb);		// Diagnose LEDs
	R_GPIO_PortDirectionSet(GPIO_PORT_7, GPIO_DIRECTION_OUTPUT, 0x30);		// FAT LED + Taster LED enable
	R_GPIO_PortDirectionSet(GPIO_PORT_7, GPIO_DIRECTION_OUTPUT, 0x0f);

	R_GPIO_PinDirectionSet(GPIO_PORT_F_PIN_5, GPIO_DIRECTION_OUTPUT );		// FN
	//R_GPIO_PinWrite(GPIO_PORT_F_PIN_5, GPIO_LEVEL_LOW);

	R_GPIO_PortDirectionSet(GPIO_PORT_8, GPIO_DIRECTION_OUTPUT, 0x0f);

	R_GPIO_PortDirectionSet(GPIO_PORT_3, GPIO_DIRECTION_OUTPUT, 0x0f);		// COM0 Steuerung
	R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_5, GPIO_DIRECTION_OUTPUT);			// ""
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_0, GPIO_LEVEL_HIGH);									// RTS 9V Output

	R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_4, GPIO_DIRECTION_OUTPUT);			// COM2 BMZ
	R_GPIO_PinWrite(GPIO_PORT_1_PIN_4, GPIO_LEVEL_LOW);										// receive enable

	R_GPIO_PinDirectionSet(GPIO_PORT_3_PIN_4, GPIO_DIRECTION_OUTPUT);			// COM4 RED-BUS
	R_GPIO_PinDirectionSet(GPIO_PORT_J_PIN_3, GPIO_DIRECTION_OUTPUT);			// COM5 BUS-BUS
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_LOW);										// COM4 RED-BUS
	R_GPIO_PinWrite(GPIO_PORT_J_PIN_3, GPIO_LEVEL_LOW);										// COM5 BUS-BUS

	R_GPIO_PortDirectionSet(GPIO_PORT_5, GPIO_DIRECTION_OUTPUT, 0xff);		// Display lcd 4x20
	R_GPIO_PortDirectionSet(GPIO_PORT_8, GPIO_DIRECTION_OUTPUT, 0xf0);
	R_GPIO_PortWrite(GPIO_PORT_5, 0x00);
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_4, GPIO_LEVEL_LOW);
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_5, GPIO_LEVEL_LOW);
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_6, GPIO_LEVEL_LOW);
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_LOW);

	R_GPIO_PortDirectionSet(GPIO_PORT_G, GPIO_DIRECTION_OUTPUT, 0x03);		// LED Treiber enable

	R_GPIO_PortDirectionSet( GPIO_PORT_G, GPIO_DIRECTION_INPUT, 0x0c);		// IN3, IN4

	R_GPIO_PinDirectionSet(GPIO_PORT_2_PIN_5, GPIO_DIRECTION_OUTPUT);			// REL_1
	R_GPIO_PinWrite(GPIO_PORT_2_PIN_5, GPIO_LEVEL_LOW);
	R_GPIO_PinDirectionSet(GPIO_PORT_G_PIN_4, GPIO_DIRECTION_OUTPUT);			// REL 2
	R_GPIO_PinWrite(GPIO_PORT_G_PIN_4, GPIO_LEVEL_LOW);

	R_GPIO_PinDirectionSet(GPIO_PORT_G_PIN_6, GPIO_DIRECTION_OUTPUT);			// Bluetooth /RESET_B
	// R_GPIO_PinWrite(GPIO_PORT_G_PIN_6, GPIO_LEVEL_HIGH);
	R_GPIO_PinDirectionSet(GPIO_PORT_G_PIN_5, GPIO_DIRECTION_OUTPUT);			// Bluetooth MODE_B
	// R_GPIO_PinWrite(GPIO_PORT_G_PIN_5, GPIO_LEVEL_HIGH);

	R_GPIO_PortDirectionSet(GPIO_PORT_4, GPIO_DIRECTION_INPUT, 0x3c);			// FAT Tasten input

	R_GPIO_PortDirectionSet(GPIO_PORT_C, GPIO_DIRECTION_INPUT, 0x1f);			// FBF Tasten input

	R_GPIO_PortDirectionSet(GPIO_PORT_6, GPIO_DIRECTION_OUTPUT, 0x3f);		// FBF LED

	R_GPIO_PortDirectionSet(GPIO_PORT_4, GPIO_DIRECTION_INPUT, 0xc0);			// Input IN1, IN2

	R_GPIO_PinDirectionSet(GPIO_PORT_9_PIN_3, GPIO_DIRECTION_INPUT);			// RED Spg.

	R_GPIO_PinDirectionSet(GPIO_PORT_9_PIN_0, GPIO_DIRECTION_INPUT);			// Err COM7

	R_GPIO_PinDirectionSet(GPIO_PORT_2_PIN_4, GPIO_DIRECTION_OUTPUT);			// Summer

	R_GPIO_PinDirectionSet(GPIO_PORT_0_PIN_2, GPIO_DIRECTION_OUTPUT);			// LAN RESET
	R_GPIO_PinWrite(GPIO_PORT_0_PIN_2, GPIO_LEVEL_HIGH );									// high

	R_GPIO_PinDirectionSet(GPIO_PORT_1_PIN_1, GPIO_DIRECTION_OUTPUT);			// uLCD35 RESET
	R_GPIO_PinControl(GPIO_PORT_1_PIN_1, GPIO_CMD_OUT_OPEN_DRAIN_N_CHAN); // Open Drain
	R_GPIO_PinWrite(GPIO_PORT_1_PIN_1,GPIO_LEVEL_HIGH);

	R_GPIO_PinDirectionSet(GPIO_PORT_C_PIN_6, GPIO_DIRECTION_OUTPUT);			// FBF Tasten LED BFA
	R_GPIO_PinDirectionSet(GPIO_PORT_C_PIN_5, GPIO_DIRECTION_OUTPUT);			// FBF Tasten LED UEA
	R_GPIO_PinDirectionSet(GPIO_PORT_B_PIN_3, GPIO_DIRECTION_OUTPUT);			// FBF Tasten LED AKA
	R_GPIO_PinDirectionSet(GPIO_PORT_B_PIN_2, GPIO_DIRECTION_OUTPUT);			// FBF LED Betrieb

	R_GPIO_PinDirectionSet(GPIO_PORT_B_PIN_4, GPIO_DIRECTION_INPUT);			// FBF Erkennung
}




