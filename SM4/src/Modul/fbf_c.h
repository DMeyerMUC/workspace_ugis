/*
 * fbf_c.h
 *
 *  Created on: 30.09.2021
 *      Author: minyi.zhang
 */

#ifndef MODUL_FBF_C_H_
#define MODUL_FBF_C_H_


#include "seriell.h"
#include "display.h"
#include "watchdog.h"
#include "r_gpio_rx_if.h"
/*
//Tasten FBF-C (kommen so von Schnittstelle)
	#define FT_TasteAlarmierungAbAn		0x01	//Sirenen an/ab
	#define FT_TasteAkustikAus				0x02	//Summer ab
	#define FT_TasteLampentest				0x03
	#define FT_TasteRueckstellen			0x04
	#define FT_TasteAlScroll					0x05
	#define FT_TasteAbScroll					0x06
	#define FT_TasteStoeScroll				0x07
	#define FT_TasteBfScroll					0x08
*/
extern char cFbfcMeldungsnummer;//SH220325 FBF-C vor Meldungen laufende Nummer


void CheckFBFCLangerTastendruck();

//Prototypen
extern void Keyboard_FBF_C(uint8_t cTaste, uint8_t cState);//SH211222 Tasten FBF-C
//extern char *MeldungSpecialAnzeigeAustria(struct MELDUNG *Liste );//A/STG/... vor Text1 früher MeldungCreate()
//extern void OnTimerTaste5s_FBFC(void);
void OnTasteLangerDruck_FBFC(uint8_t Sekunden);//Taste nach sec losgelassen in jedem FT
/*
#define FBF_C_DISPLAY_OFF 0
#define FBF_C_DISPLAY_ON  1

extern uint8_t ReceiveFromFBF_C_index;
extern uint8_t ReceiveFromFBF_C_Data[16];
//extern unsigned char COM_BMZ;//in jew. BMZ-Anpassung SH220124


extern void FBF_C_Polling(void);
extern void Betrieb_LED_state(uint8_t state);//extern void Activ_LED_state(uint8_t);
extern void LED_Alarm_LED_state(uint8_t);
extern void STOERUNG_LED_state(uint8_t);
extern void Abschaltung_LED_state(uint8_t);
extern void BrandFallSteuerung_State(uint8_t);
// Display
//extern void Display_Reset_State(uint8_t state); SH220503 raus da in frontend.c

extern void InitFBF_C(void);
extern void ProcessFBF_C_LED(void);
extern void ProcessFBF_C_Key(void);

extern void ProcessFBF_C(void);

extern void FBF_C_Test_System();
*/



#endif // MODUL_FBF_C_H_
