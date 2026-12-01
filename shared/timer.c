/*
 *  FILE        : timer.c
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
 *SH231127 OnTimerTasteSec() hinzu: 1sec-Timer wenn Taste laenger gedrueckt in Disp Sec anzeigen -> in xxx_ft.c auch langen tastendruck(2sec oder 5sec...) auswerten
 *         Nur FAT6 noch 5sec-Timer fuer langen Tastendruck(alle FT 1sec)
*/

#include <machine.h>
#include <stdbool.h>
#include <r_cmt_rx_if.h>
#include <stdio.h>

//shared
#include "timer.h"
#include "utils.h"

//device_hw
#include "hardware.h"
#include "seriell.h"
#include "display.h"

#include "anzeige.h"

#ifndef deviceFAT6
#include "frontend.h"
#endif

uint8_t cLBSlow=0, cLBFast=0;
uint8_t m_TimerBlinkSlow;
uint8_t m_TimerBlinkFast;
uint8_t m_TimerKeyboard;
uint8_t m_Timer_Taste5s;//nur FAT6
uint8_t m_Timer_Taste_100msec = INIT_TIMER;//SH231127
uint8_t CounterTasteSec=0;//SH231127


StructTimer m_Timer[TIMER_MAX];

uint64_t voltage_measure_ms_tick = 0;

//Prototypen:
void OnTimerTaste100msec(void);//SH231127 nur Sekunden hochzählen langer Tastendruck


void StartTimer(void)
{
	nop();
}

void InitTimer()
{
   uint16_t i;
   uint32_t ch;

   bool ret;
   ret = R_CMT_CreatePeriodic(1000, (void (*)(void*)) &TausendHz, &ch); 	// create Timer Tick 1000 Hz 1ms
   if(!ret)
   	{
   		// handle error
   	}
   for(i=0;i<1000;i++);

   for(i=1; i<TIMER_MAX; i++)
      m_Timer[i].bVerfuegbar = 1;
   //CommTxString(COM1, "\t\t InitTimer dev:");CommTxChar(COM1, myDevice);//wenn nur FAT: myKeyboard=0x99
   m_TimerBlinkFast = SetTimer(100, onTimerBlinkFast);
   m_TimerBlinkSlow = SetTimer(600, onTimerBlinkSlow);
   m_TimerKeyboard = SetTimer(10, onTimerKeyboard); // war 20
#ifndef deviceFAT6
   if (myDevice != devNo) {
   	 m_Timer_Taste_100msec=SetTimer(100, OnTimerTaste100msec);
   	 StoppTimer(m_Timer_Taste_100msec);		// Stoppen. Laeuft los sobald erste Taste gedrueckt wurde
   	}
#else
   m_Timer_Taste5s=SetTimer(5000, OnTimerTaste5s);//Sprungfunktion in fat6.c(nur 5sec ausgewertet)
#endif

   printDbgLevel(DebugInternalInfo, "§ DBG4701 tMyDisplay SetTimer ","OnTimerTaste5s");
   //StoppTimer(m_Timer_Taste5s);
   StoppTimer(m_Timer_Taste_100msec);//SH231127
   CounterTasteSec=0;//SH231127
}

void OnTimerTaste100msec(void)//SH231127
{
	ReStartTimer(m_Timer_Taste_100msec);
#ifndef deviceFAT6
	char s_ctr[3] = {0};
	bool has_ctr = false;
	static bool ctr_removed = true;

	// fuer jedes Geraet und jede Taste: Wenn Wert in Array groesser oder gleich 0: Langer Tastendruck
	// -> jede Sekunde inkrementieren und Geraet pruefen (ft_check_tastenstates flag)
	for (int device = 0; device < sizeof(ft.tasten) / sizeof(ft.tasten[0]); device++) {
		for (int key = 0; key < sizeof(ft.tasten[0]) / sizeof(ft.tasten[0][0]); key++) {
			if (!is_taste((Tdevice)device, key))
				continue;
			if (ft.tasten[device][key] >= 0) {
				ft.tasten[device][key] += 1;

				if (ft.tasten[device][key] >= 10)
					has_ctr = true;
				// Zaehler am Display anzeigen
				if (ft.tasten[device][key] >= 10 && (0 == (ft.tasten[device][key] % 10))) {
					snprintf(s_ctr, sizeof(s_ctr), "%02u", ft.tasten[device][key] / 10);

					if (!do_stop_second_counter) {
						ctr_removed = false;
						DispString(firstline(), 24, s_ctr);
					} else {
						DispString(firstline(), 24, "  ");
						ctr_removed = true;
						do_stop_second_counter = false;
					}
				}
				// Naechste Iteration ProcessFT langen Tastendruck pruefen
				if (ft.tasten[device][key] >= LONG_SHORT_BORDER * 10)
					ft.check_langer_tastendruck[device] = true;
			}
		}
	}
	// Zaehler wieder weg, wenn Taste nicht mehr gedrueckt oder Lampentest
	if ((!has_ctr && !ctr_removed) || (!ctr_removed && get_current_ebene() == lvl_lampentest)) {
		DispString(firstline(), 24, "  ");
		do_stop_second_counter = false;
		ctr_removed = true;
	}
#endif
	return;
}


void ProcessTimer(void)
{
   uint8_t i;

   for(i=1; i<TIMER_MAX; i++)
   {
      if((m_Timer[i].bVerfuegbar == 0) && (m_Timer[i].bActiv == 1))  //DM220804 bActiv Invertiert (bActive = 1)
      {
         m_Timer[i].nTime++;
         if(m_Timer[i].nTime >= m_Timer[i].nTimeEnde)
         {
            m_Timer[i].nTime = 0;
            (*(m_Timer[i].TimerFunction)) ();
         }
      }
   }
}

/**
 * \brief Setzt einen Timer auf
 *
 * \param nElapse Anzahl Millisekunden, nach denen der Timer ausgeloest wird
 * \param Function Funktion, die beim Ausloesen aufgerufen wird
 *
 * \return Die ID des Timers
 *
 * Der Timer laeuft sofort los.
 *
 */
uint8_t SetTimer(unsigned long nElapse,  volatile void *Function)
{
   uint8_t cTimerID = 0xff;
   uint8_t i;

//   for(i=0; i<TIMER_MAX; i++)
   for(i=1; i<TIMER_MAX; i++) //DM220803 Timer 0 nicht benutzen, da ein KillTimer auf nicht initialisierte Variable m_Timer_xxxx den Timer 0 deaktiviert
   {
      if(m_Timer[i].bVerfuegbar == 1)
      {
        m_Timer[i].bVerfuegbar = 0;			//==0 Timer ist belegt
//        m_Timer[i].bActiv = 1;					// Hier nicht da erst aktiv sein darf, wenn alle Parameter gesetzt sind.
        m_Timer[i].nTime = 0;						//aktueller Timerstand
        m_Timer[i].nTimeEnde = nElapse;	//Ziel-Timerstand = Ende -> Sprungfunktion
        m_Timer[i].TimerFunction = (volatile void (*)()) Function;//Pointer Sprungfunktion
        cTimerID = i;
//        printDbgHex("DBG0200 SetTimer ",cTimerID);
//        printDbgInt("DBG0200 nElapse ",nElapse,5);
        m_Timer[i].bActiv = 1;					//==1 solange Timer laeuft | ==0 bei StoppTimer
        return cTimerID;
      }
   }
   return cTimerID;
}

unsigned char GetTimerState(unsigned char cTimerID)//SH220316 hinzu(1=laeuft|0=gestoppt)
{
//	if(1==m_Timer[cTimerID].bVerfuegbar)	return 0xFF;  //DM220822 Nicht gueltig, wenn gekillt, dann könnte dieser Timer von was anderem belegt sein.   //SH220603 hinzu
	if(!m_Timer[cTimerID].bActiv)	return TIMER_STOPPED;
	else return TIMER_RUNNING;
}

void KillTimer(uint8_t *cTimerID)		//DM220106 Wenn Timer freigegeben wird, m_Timer_xxx Variable wieder auf NULL setzen
{
  if(*cTimerID < TIMER_MAX)
	{
	   if(*cTimerID) {
	  	 m_Timer[*cTimerID].bVerfuegbar = 1;
	  	 *cTimerID = 0;
	   }
	}
}
/*
void KillTimer(unsigned char *cTimerID)
{
   if(*cTimerID < TIMER_MAX)
	{
	   if(*cTimerID) {
	  	 m_Timer[*cTimerID].bVerfuegbar = 1;
	  	 *cTimerID = 0;
	   }
	}
}
*/
void ResetTimer(unsigned char cTimerID)
{
   if(cTimerID < TIMER_MAX)
   {
      m_Timer[cTimerID].nTime = 0;
   }
}

void ReStartTimer(unsigned char cTimerID)
{
   if(cTimerID < TIMER_MAX)
   {
      m_Timer[cTimerID].bActiv = 1;	//DM220804 Invertiert
      m_Timer[cTimerID].nTime = 0;
   }
}

void StoppTimer(unsigned char cTimerID)
{
   if(cTimerID < TIMER_MAX)
   {
      m_Timer[cTimerID].bActiv = 0; //DM220804 Invertiert
   }
}

void ResetTimerNewEndTime(unsigned char cTimerID, unsigned long nElapse)
{
   if(cTimerID < TIMER_MAX)
   {
      m_Timer[cTimerID].nTime = 0;
      if(nElapse > 0)
         m_Timer[cTimerID].nTimeEnde = nElapse;
   }
}

void onTimerBlinkSlow(void)				// 600 ms
{
	cLBSlow ^= 0x01;
}

void onTimerBlinkFast(void)				// 100 ms
{
	cLBFast ^= 0x01;
}

void TausendHz(void)				// Hardware Timer Tick 1000Hz
{
	ProcessTimer();
	voltage_measure_ms_tick++;
}
/*
void onTimerKeyboard(void)     	//  10 ms Timer
{
	IntTaster();
}
*/



