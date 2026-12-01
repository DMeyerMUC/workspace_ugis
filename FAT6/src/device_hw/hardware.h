/*
 *  FILE        : hardware.h
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#ifndef DEVICE_HW_HARDWARE_H_
#define DEVICE_HW_HARDWARE_H_

#include <stdint.h>
#include <r_gpio_rx_if.h>

typedef enum
{
	T_EBENE             =	(uint16_t) 	0x8000,
	T_SUMMER_AB         =	(uint16_t) 	0x4000,
	T_BLAETTERN_RUECK   =	(uint16_t) 	0x2000,
	T_BLAETTERN_VOR     =	(uint16_t) 	0x1000,
	T_FBF_BRANDFALL     =	(uint16_t)	0x0800,
	T_FBF_BMZRUECK      =	(uint16_t)	0x0400,
	T_FBF_UUEPRUEFEN	=	(uint16_t) 	0x0200,
	T_FBF_AKUSTIKAB     =	(uint16_t) 	0x0100,
	T_FBF_UUEAB			=	(uint16_t) 	0x0080,
	INPUT2				=	(uint16_t)	0x0040,
	INPUT1				=	(uint16_t)	0x0020,
	SVER				=	(uint16_t)	0x0010,
	INPUT4				= 	(uint16_t)	0x0008,
	INPUT3				= 	(uint16_t)	0x0004,
	FBF_PRESENT			=	(uint16_t)  0x0002,
	ERR_Com7  			=	(uint16_t)  0x0001,
	T_FBF_EMPTY			= 	(uint16_t)	0x0000,
	T_SFT_AKUSTIKAB		=	(uint16_t) 	0x0099,
} inp_t;

typedef enum
{
	JP11				=	(uint8_t)  0x01,   	// 	BMZ-Model
	JP12				=	(uint8_t)  0x02,		//	Sub-D  Programieren oder ESPA
	JP13				=	(uint8_t)  0x04,		//	Plug&Play  oder TextModus
	JP14				=	(uint8_t)  0x08,		//  BMZ oder Red-Bus
	JP15				=	(uint8_t)  0x10,
	JP16				=	(uint8_t)  0x20,
	JP17				=	(uint8_t)  0x40,
	JP18				=	(uint8_t)  0x80,
} jump_t;


typedef enum
{
	tSuOFF  			=	(uint8_t)	0x00,		 //DM220530 Summer ist invertiert
	tSuON  				=	(uint8_t)	0x01,    //DM220530 Summer ist invertiert
	tLED_OFF 			=	(uint8_t)	0x00,		// Off
	tLED_ON 			=	(uint8_t)	0x01,		// On
	tLED_1HZ 			=	(uint8_t)	0x02,		// blink on 1Hz bzw 600 ms
	tLED_2HZ 			=	(uint8_t)	0x03,		// blink on 2Hz bzw 200 ms
	tLED_RESET_NO_TIMER = (uint8_t) 0x08,		// SH231222: fuer BMZ ruecksetzen LED: JETZT aus, nix Timer
	tBLINK				=	(uint8_t)	0x44,		//blink 1Hz
	tSEND				  =	(uint8_t) 0x88,
	tRECEIVE			=	(uint8_t) 0x99,
} zus_t;

/*
// LED's fuer das FAT
#define   LED_FAT_KeyUp     	0x01	// LED FAT Taste Key Up
#define   LED_FAT_KeyDown   	0x02	// LED FAT Taste Key Down
#define   LED_FAT_KeyLevel    0x03	// LED FAT Taste Key Ebene
#define   LED_FAT_KeyAkustik  0x04	// LED FAT Taste Summer AB
#define   LED_FAT_Betrieb   	0x05	// LED Betrieb
#define   LED_FAT_Alarm     	0x06	// LED Alarm
#define   LED_FAT_Stoer     	0x07	// LED Stoerung
#define   LED_FAT_Ab	      	0x08	// LED Abschaltungen
#define   LED_FAT_xxx2		    0x09	// LED ???

#define   LED_FBF_KeyAkustik  0x01	// LED Akustik ab
#define   LED_FBF_KeyUEab    	0x02	// LED UE ab
#define   LED_FBF_KeyBFSab   	0x03	// LED Brandfallsteuerung ab
#define   LED_FBF_Betrieb   	0x04  // LED Betrieb
#define   LED_FBF_LAausg     	0x05  // LED Loeschanlage ausgeloest
#define   LED_FBF_AkustikAb 	0x06  // LED Akustik ab
#define   LED_FBF_UEAb 				0x07  // LED UE abgeschalten
#define   LED_FBF_UEausg			0x08  // LED UE ausgeloest
#define   LED_FBF_BFSab  			0x09  // LED Brandfall Steuerung abgeschalten
#define   LED_FBF_BMZrueck		0x0A  // LED BMZ Rueckstellen
*/

typedef enum
{
	//FAT LED + TastenLED
	LED_FAT_KeyLevel		=	(int32_t)	0x80000000,				// LED_EBENE 						LED FAT Taste Key Ebene
	LED_FAT_KeyAkustik	=	(int32_t)	0x40000000,				// LED_SAB							LED FAT Taste Summer AB
	LED_FAT_KeyUp				=	(int32_t)	0x10000000,				// LED_BLAETTERN_RUECK	LED FAT Taste Key Up
	LED_FAT_KeyDown			=	(int32_t)	0x20000000,				// LED_BLAETTERN_VOR		LED FAT Taste Key Down
	LED_FAT_Ab			 		=	(int32_t)	0x08000000,				// LED_ABSCHALTUNG			LED Abschaltung
	LED_FAT_Stoer				=	(int32_t)	0x04000000,				// LED_STOERUNG 				LED Stoerung
	LED_FAT_Alarm  			=	(int32_t)	0x02000000,				// LED_ALARM						LED Alarm
	LED_FAT_Betrieb     =	(int32_t)	0x01000000,				// LED_BETRIEB_GN				LED Betrieb
	LED_BETRIEB_GN      =	(int32_t)	0x01000000,				// LED_BETRIEB_GN				LED Betrieb

	REL_STOER						=	(int32_t)	0x00800000,				// Relais fuer Stoerung Rueckmeldung
	SUMMER							=	(int32_t)	0x00400000,

	//FBF LED
	LED_FBF_LAausg			=	(int32_t)	0x00200000,				// LED_FBF_LOEAUSG_HW LED Loeschanlage ausgeloest
	LED_FBF_AkustikAb		=	(int32_t)	0x00100000,				// LED_FBF_AKUSTIK_HW	LED Akustik ab
	LED_FBF_UEAb				=	(int32_t)	0x00080000,				// LED_FBF_UUEABGE_HW LED UE abgeschalten
	LED_FBF_UEausg			=	(int32_t)	0x00040000,				// LED_FBF_UUEAUSG_HW	LED UE ausgeloest
	LED_FBF_KeyBFSab		=	(int32_t)	0x00020000,				// LED_FBF_BRANDFA_HW LED Brandfallsteuerung ab
	LED_FBF_BMZrueck		=	(int32_t)	0x00010000,				// LED_FBF_BMZRUEC_HW LED BMZ Rueckstellen
	LED_FBF_Betrieb			=	(int32_t)	0x00008000,				// LED_FBF_BETRIEB_HW LED Betrieb
	//FBF TastenLED
	LED_FBF_KeyAkustik	= (int32_t)	0x00000100,			// LED_FBF_TASTAKA	LED Taste Akustik ab
	LED_FBF_KeyUEab			= (int32_t)	0x00000080,			// LED_FBF_TASTUEA	LED Taste UE ab
	LED_FBF_BFSab				=	(int32_t)	0x00000040,				// LED_FBF_TASTBFA  LED Taste Brandfall Steuerung abgeschalten

	LED_DIAG1			=	(int32_t)	0x00004000,
	LED_DIAG2			=	(int32_t)	0x00002000,
	LED_DIAG3			=	(int32_t)	0x00001000,
	LED_DIAG4			=	(int32_t)	0x00000800,
	LED_DIAG5			=	(int32_t)	0x00000400,
	LED_DIAG6			=	(int32_t)	0x00000200,

	// Dummy Eintraege LEDs fuer SIT
	LED_SIT_KeyUp					=	(int32_t)	0x00000000,
	LED_SIT_KeyDown			=	(int32_t)	0x00000000,
	LED_SIT_KeyLevel		=	(int32_t)	0x00000000,
	LED_SIT_KeyAkustik	=	(int32_t)	0x00000000,
	LED_SIT_Betrieb			=	(int32_t)	0x00000000,
	LED_SIT_Alarm				=	(int32_t)	0x00000000,
	LED_SIT_Stoer				=	(int32_t)	0x00000000,
	LED_SIT_Ab					=	(int32_t)	0x00000000,
	LED_SIT_Voralarm		=	(int32_t)	0x00000000,
	LED_SIT_RevAlarm		=	(int32_t)	0x00000000,
	LED_SIT_Revision		=	(int32_t)	0x00000000,
	LED_SIT_Gateway			=	(int32_t)	0x00000000,

	// Dummy Eintraege LED's fuer das FBF_C
	LED_FBFC_Alarmier   =	(int32_t)	0x00000000,
	LED_FBFC_xxx1 		  =	(int32_t)	0x00000000,
	LED_FBFC_BFaktiv 		=	(int32_t)	0x00000000,
	LED_FBFC_Betrieb    =	(int32_t)	0x00000000,
	LED_FBFC_LAausg     =	(int32_t)	0x00000000,
	LED_FBFC_Alarm	    =	(int32_t)	0x00000000,
	LED_FBFC_Stoer	    =	(int32_t)	0x00000000,
	LED_FBFC_Ab 			  =	(int32_t)	0x00000000,
	LED_FBFC_xxx2		    =	(int32_t)	0x00000000,

} led_t;

/*
//************* Dummy Definitionen Variablen werden nur fuer SM4 benoetigt
// LED's fuer das FBF_C
#define   LED_FBFC_Alarmier   0x01	// LED Alarmierung aktiv/inaktiv
#define   LED_FBFC_xxx1 		  0x02	// LED gibts nicht
#define   LED_FBFC_BFaktiv 		0x03	// LED Brandfallsteuerung aktiv
#define   LED_FBFC_Betrieb    0x04	// LED Betrieb
#define   LED_FBFC_LAausg     0x05	// LED Loeschanlage ausgeloest
#define   LED_FBFC_Alarm	    0x06	// LED Alarm
#define   LED_FBFC_Stoer	    0x07	// LED Stoerung
#define   LED_FBFC_Ab 			  0x08	// LED Abschaltungen
#define   LED_FBFC_xxx2		    0x09	// LED gibts nicht
//#define   LED_FBFC_DispReset  0x0A	// LED Display Reset
//#define   LED_FBFC_HGB		    0x0B	// LED HGB
*/
/*
//LEDs fuer SIT
#define		LED_SIT_KeyUp				0x01
#define		LED_SIT_KeyDown			0x02
#define		LED_SIT_KeyLevel		0x03
#define		LED_SIT_KeyAkustik	0x04
#define		LED_SIT_Betrieb			0x05
#define		LED_SIT_Alarm				0x06
#define		LED_SIT_Stoer				0x07
#define		LED_SIT_Ab					0x08
#define		LED_SIT_Voralarm		0x09
#define		LED_SIT_RevAlarm		0x0A
#define		LED_SIT_Revision		0x0B
#define		LED_SIT_Gateway			0x0C
*/


//Variablen
//extern uint16_t sNewKey, sNewKeyS, sKey2Process;//,sSchalter;
extern uint8_t T_EBENE_DOWN, T_SUMMER_AB_DOWN;//SH230222

extern uint16_t cLBetrieb, cLAlarm, cLStoerung, cLAbschaltung, cLVor, cLSummer, cLEbene, cLRueck;
extern uint16_t cLSab, cLRel,cLFLoeausg, cLFAkustik, cLFUueabge, cLFUueausg,cLFBrandfa, cLFBmzruec, cLFBetrieb;
extern uint16_t cLDiag1, cLDiag2, cLDiag3, cLDiag4, cLDiag5, cLDiag6;
extern uint16_t cLFTastaka, cLFTastuea, cLFTastbfa;
extern uint8_t	m_Timer_Autoreset;
//extern volatile uint8_t	m_bTimerHistoryDelete;
extern volatile uint8_t	m_Timer_Cursor_Blink;
extern volatile uint8_t	m_Timer_Lp, m_Timer_Lp ;
extern volatile uint8_t m_Timer_Beep;
extern uint8_t 	COM0HD;



//Prototypen
extern void TimerHistory(void);
extern void ReadTaster(void);
extern void ProcessKeyboard(void);
extern void onTimerKeyboard(void);				 //  10 ms Timer
extern void SetLed(led_t cLed, zus_t cZustand);
extern void LedTask(void);
extern void Timer_Beep(void);
//extern void FT_Set_LED(uint8_t Target, int32_t LedId, uint8_t LedState);//allgem. Fkt zum schalten einer LED
extern void FT_Set_LED(uint8_t Target, led_t LedId, zus_t LedState);//allgem. Fkt zum schalten einer LED
char GetDeviceAdr(void);
void int_off(void);						//	alle Timer, Schnittstellen, interrupts etc. aus
void int_on(void);						//	alle Timer, Schnittstellen, interrupts etc. wieder an
extern void TestAllLeds(void);
extern void EnableLed(void);
extern unsigned short GetTaster(void);
extern void SetCom0_RS232(void);
extern void SetCom0_RS485VD(void);
extern void SetCom0_RS485HD(void);
extern unsigned short ReadInputKey(void);
extern void InitPeripherie();
extern void writeDataFlash2(void);
void Jump2FlashPrg(void);
extern void LpTimer(void);
extern void HtTimer(void);
extern void LPTest(void);
extern void EN_0_DR(zus_t cZustand);
extern void EN_2_DR(zus_t cZustand);
extern void EN_3_DR(zus_t cZustand);
extern void EN_4_DR(zus_t cZustand);
extern void EN_5_DR(zus_t cZustand);
extern void EN_9_DR(zus_t cZustand);//bei FAT6 nur nop()
extern void EN_DIAG_LED(zus_t cZustand);
void output_ports_configure_fat6hw(void);




#endif /* DEVICE_HW_HARDWARE_H_ */
