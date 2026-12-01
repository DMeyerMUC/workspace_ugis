/*
 * sit_ft.h
 *
 *  Created on: 09.05.2022
 *      Author: samuel.henker
 */

#ifndef MODUL_SIT_FT_H_
#define MODUL_SIT_FT_H_


#include "seriell.h"
#include "display.h"
#include "watchdog.h"
#include "r_gpio_rx_if.h"

extern char cFbfcMeldungsnummer;//SH240515 fbf_c.c vor Meldungen laufende Nummer


void CheckSITLangerTastendruck();

//Prototypen
extern void StartSITWartungsmodus(void);
extern void Keyboard_SIT_FT(uint8_t cTaste, uint8_t cState);
extern void OnTimerTaste5s_SIT(void);
extern void OnTimerSITResetWartungsmodus(void);
extern void SIT_Input1(uint8_t OnOff);
extern void SIT_Input2(uint8_t OnOff);
void OnTasteLangerDruck_SIT(uint8_t Sekunden);//Taste nach sec losgelassen in jedem FT
//extern char *MeldungSpecialAnzeigeAustria(struct MELDUNG *Liste );//A/STG/... vor Text1 früher MeldungCreate() //SH240515 fbf_c.c

//Testen MZ220113
//extern void FAT_FT_Output_Test(void);
//extern void FAT_FT_Polling_Test(void);
//extern void FAT_FT_Test_System(void);


#endif /* MODUL_FAT_FT_H_ */
