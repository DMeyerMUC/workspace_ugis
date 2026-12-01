/*
 *  FILE        : timer.h
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#ifndef DEVICE_HW_TIMER_H_
#define DEVICE_HW_TIMER_H_

/*
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
*/
#include <stdbool.h>
#include <r_sci_rx_if.h>
#include "init.h"
#define TIMER_MAX  40

typedef uint8_t timer_t;
/**
 * \brief Timer, wenn sie angelegt werden hiermit initialisieren,
 * damit unterschieden werden kann ob laeuft/gestoppt bzw. noch
 * nicht gesetzt.
 */
#define INIT_TIMER 0

typedef struct
{
   unsigned long nTime;
   unsigned long nTimeEnde;
   volatile void (*TimerFunction) ();
   unsigned char bActiv;
   unsigned char bVerfuegbar;
}StructTimer;

extern StructTimer m_Timer[TIMER_MAX];
extern uint8_t cLBSlow, cLBFast;
extern uint8_t m_TimerBlinkSlow;
extern uint8_t m_TimerBlinkFast;
extern uint8_t m_TimerKeyboard;
extern uint8_t m_Timer_Taste5s;//SH230222 nur FAT6
extern uint8_t m_Timer_Taste_100msec;//SH231127
extern uint8_t CounterTasteSec;//SH231127

extern uint64_t voltage_measure_ms_tick;



extern void InitTimer();
extern void StartTimer(void);
extern void ProcessTimer(void);
extern uint8_t SetTimer(unsigned long nElapse, volatile void* Function);
extern void KillTimer(uint8_t *cTimerID);
extern void ResetTimer(unsigned char cTimerID);
extern void ResetTimerNewEndTime(unsigned char cTimerID, unsigned long nElapse);
extern void ReStartTimer(unsigned char cTimerID);
extern void StoppTimer(unsigned char cTimerID);

#define TIMER_RUNNING 0x01
#define TIMER_STOPPED 0x00
extern unsigned char GetTimerState(unsigned char cTimerID);//SH220316 hinzu(1=laeuft|0=gestoppt|FF=Timer gekillt)

extern void HeartbeatTimer(void);
extern void BlinkTimer(void);
extern void LeitungsbruchTimer(void);
extern void GoReset(void);
extern void TestTimer(void);
extern void SvTimer(void);
extern void onTimerBlinkSlow(void);
extern void onTimerBlinkFast(void);
extern void TausendHz(void);
//extern void onTimerKeyboard(void);     //  10 ms Timer
#ifndef deviceFAT6
extern void OnTimerTaste5s_SIT(void);//in jeweiligen ft.c
extern void OnTimerTaste5s_FAT(void);//in jeweiligen ft.c
extern void OnTimerTaste5s_FBFC(void);//in jeweiligen ft.c
#endif




#endif /* DEVICE_HW_TIMER_H_ */
