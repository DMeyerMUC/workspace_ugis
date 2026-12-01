/*
 *  FILE        : fbf.h
 *	DATE        : Fri, Nov 09, 2018
 *	DESCRIPTION : FBF Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *
 */

#ifndef SHARED_FBF_H_
#define SHARED_FBF_H_


//in fbf_ft.c
extern uint8_t isTasterBFSAbPressed, isTasterAkustikAbPressed, isTasterUEEAbPressed, isTasterUepPressed;
extern uint8_t StateUE;//SH260707 Status UE: 0=ein; 1=aus von FBF; 2=aus von BMZ  //auch kein UEp wenn von BMZ abgeschaltet SH260707

	extern uint8_t m_TimerFBF15Min;//
	extern uint8_t FBF_15Min_aktiv;//SH230127
	extern uint8_t StateFbfLed[11]; //SH260717 alle aktuellen FBF-Leds:in Flash ablegen zur Wiederherstellung und als Update an neu gestartete Slaves(unabh. ob FT angeschlossen)
	extern uint16_t StateFbfLedBits; // Bit 0..10: LED OFF/ON, wird aus StateFbfLed[] abgeleitet
	extern void StateFbfLedSet(uint8_t led, uint8_t state);
#ifdef deviceFAT6
	extern uint8_t m_TimerBF_LedAkustikAb;
	extern void onTimerBF_LedAkustikAb(void);
#endif
	extern void onTimerFBF15Min(void);
	extern void InitFBF6(void);
	extern void ProcessFBF6(void);
	extern void RestorePressedButtons(void);// gedrueckte Tasten nochmal in Array(->Bus/BMZ senden)
	extern void FbfRasterWiederholen(void);//Raster lokal nochmal an BMZ (nach NeustartBMZ / Wiederanlauf Schnittstelle) SH241212
	extern void FbfRasterSichern(uint8_t OutElement, uint8_t OutState);//Raster auach lokal speichern falls NeustartBMZ repeat SH241212

#endif /* DEVICE_HW_FBF_H_ */
