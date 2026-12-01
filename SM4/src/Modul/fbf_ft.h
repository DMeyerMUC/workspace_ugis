/*
 * FAT_FT.h
 *
 *  Created on: 09.05.2022
 *      Author: samuel.henker
 */

#ifndef MODUL_FBF_FT_H_
#define MODUL_FBF_FT_H_


#include "seriell.h"
#include "display.h"
#include "watchdog.h"
#include "r_gpio_rx_if.h"


// Tasten FBF (kommen so von Schnittstelle)
#define FT_TasteAkustikAb 1
#define FT_TasteUEEAb			2
#define FT_TasteBFSAb			3
#define FT_TasteBMZRueck	4
#define FT_TasteUEEPruef	5


void CheckFBFLangerTastendruck();

//Prototypen
void Keyboard_FBF_FT(uint8_t cTaste, uint8_t cState);
//Testen MZ220113
//extern void FBF_FT_Output_Test(void);
//extern void FBF_FT_Polling_Test(void);
//extern void FBF_FT_Test_System(void);
//extern void onTimerBF_LedAkustikAb(void);//SH231212 SH251103 verschoben frontend.h
/* MS221205 -> SH230125 in fbf.c
extern uint8_t m_TimerFBF15Min;
extern bool isBMZAlreadyReset;
extern void onTimerFBF15Min();
*/
#endif /* MODUL_FBF_FT_H_ */
