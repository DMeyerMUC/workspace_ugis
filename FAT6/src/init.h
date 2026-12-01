/*
 *  FILE        : init.h
 *	DATE        : Wed, Sept 12, 2018
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *  DM210413 Testaenderung   
*/

#ifndef SHARED_INIT_H_
#define SHARED_INIT_H_

#define ProgSize256 // ACHTUNG  Section CDeviceInfo_1 muss richtig gesetzt werden 0xFF2FF00 ==> 192 KByte, 0xFF3FF00 ==> 256 KByte


/*Device*/
#define deviceFAT6			// Was bin ich
//#define deviceFBF

/*Anpassung*/
//#define BMZ_BOSCH 		//eigentlich nicht noetig
#define BMZ_Daitem			//BMZ-Adr anders, CAN


/*Optionen/Test*/
//#define RTraceSM4Activ	 	// REDBUS Trace auf COM7 		Nur zu Test Zwecken
//#define RTraceSM3Activ	 	// BMZ Protokoll REDBUS Trace auf COM7 Nur zu Test Zwecken
//#define UNIT_mobileF		// mobileF Modul ist aktiv auf COM7
//#define NoDebugStart				//SH240104 beim Booten kein/wenig debugausgaben auf COM1


// #define DEBUG_DISPLAY


//Brandwarnanlagen
#if defined(BMZ_Daitem) || defined(BMZ_Teletek_Expera)
	#define deviceBWA //vorerst nur Taste AkustikAb nur Akustik stumm: leuchtet nur 2sec... -> nur BF-Funktionen(keine UeE, BFS, ...schalten) TODO
#endif


//defines eigentlich in frontends
#define LED_FBF_Anz 17//in FAT6 nicht implementiert dass LEDs weider hergestellt werden!
#define LED_FAT_Anz 17
#define CONTRASTDEFAULT 0//FAT6 sinnlos da ueber Poti geregelt

//Prototypen fat6.c:
extern void OnTimerTaste5s(void);//fat6.c
extern void StopAllgLampentest(void);//fat6.c

#endif /* SHARED_INIT_H_ */
