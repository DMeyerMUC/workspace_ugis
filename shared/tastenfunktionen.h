/*
 *  FILE        : tastenfunktionen.h
 *	DATE        : Mon, Okt 15, 2018
 *	DESCRIPTION : tastenfunktionen
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CK
 *
*/

#ifndef BOARD_SHARED_TASTENFUNKTIONEN_H_
#define BOARD_SHARED_TASTENFUNKTIONEN_H_

#include "init.h"

void sver_on(void);
void sver_off(void);
//void input1_on(void);
//void input1_off(void);
//void input2_on(void);
//void input2_off(void);
//void input3_on(void);
//void input3_off(void);
//void input4_on(void);
//void input4_off(void);
void InputAction(uint8_t cInput, bool cOnOff);//Aktion nach SysconPro auswaehlen wenn Eingang aktiviert/deaktiviert
void FK1SV_on(void);//SH250728
void FK1SV_off(void);//SH250728
void FK2SV_on(void);//SH250728
void FK2SV_off(void);//SH250728
void fbf_gefunden(bool b);

#endif /* BOARD_SHARED_TASTENFUNKTIONEN_H_ */
