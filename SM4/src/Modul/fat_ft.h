/*
 * FAT_FT.h
 *
 *  Created on: 09.11.2021
 *      Author: minyi.zhang
 */

#ifndef MODUL_FAT_FT_H_
#define MODUL_FAT_FT_H_

#include "seriell.h"
#include "display.h"
#include "watchdog.h"
#include "r_gpio_rx_if.h"

void CheckFATLangerTastendruck();

extern void StartFATWartungsmodus(void);
extern void OnTimerFATResetWartungsmodus(void);

//Prototypen
void Keyboard_FAT_FT(uint8_t cTaste, uint8_t cState);
//Testen MZ220113
extern void FAT_FT_Output_Test(void);
extern void FAT_FT_Polling_Test(void);
extern void FAT_FT_Test_System(void);


#endif /* MODUL_FAT_FT_H_ */
