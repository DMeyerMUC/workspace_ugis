/*
 *  FILE        : hardware.h
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Main Program
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: CH.K.
 *
*/

#ifndef SM4HW_HARDWARE_H_
#define SM4HW_HARDWARE_H_

#include <stdint.h>
#include <r_gpio_rx_if.h>

typedef enum//SM4
{

	T_EBENE             =	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront
	T_SUMMER_AB         =	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront
	T_BLAETTERN_RUECK   =	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront
	T_BLAETTERN_VOR     =	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront
	T_FBF_BRANDFALL     =	(uint16_t)	0x00, //wie FAT6 reserviert für Bedienfront
	T_FBF_BMZRUECK      =	(uint16_t)	0x00, //wie FAT6 reserviert für Bedienfront
	T_FBF_UUEPRUEFEN		=	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront
	T_FBF_AKUSTIKAB     =	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront
	T_FBF_UUEAB					=	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront
	INPUT4							= (uint16_t)	0x00, //wie FAT6 reserviert für Bedienfront
	INPUT3							= (uint16_t)	0x00, //wie FAT6 reserviert für Bedienfront
	FBF_PRESENT					=	(uint16_t)  0x00, //wie FAT6 reserviert für Bedienfront
	T_FBF_EMPTY					= (uint16_t)	0x00, //wie FAT6 reserviert für Bedienfront
	T_SFT_AKUSTIKAB			=	(uint16_t) 	0x00, //wie FAT6 reserviert für Bedienfront

	INPUT2							=	(uint16_t)	0x0040, //SM4 unterer
	INPUT1							=	(uint16_t)	0x0020, //SM4 oberer
	FK1SV								= (uint16_t)	0x0010, //SM4 Ausgangsspannung2 (wo ist der dreher?? Kanal1=oberer!)
	FK2SV								= (uint16_t)	0x0008, //SM4 Ausgangsspannung1
	SVER								=	(uint16_t)	0x0004, //SM4
	ERR_COM7						=	(uint16_t)  0x0002, //SM4
	//frei							= (uint16_t)	0x0001, //SM4
	//T_SFT_AKUSTIKAB			=	(uint16_t) 	0x0099,
} inp_t;
/* SH220831 raus - gibt keine Jumper
typedef enum //keine Jumper/DIP???? ueber Syscon -> warum JP??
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
*/
typedef enum
{
	tSuOFF  			=	(uint8_t)	0x01,		 //DM220530 Summer ist invertiert
	tSuON  				=	(uint8_t)	0x00,    //DM220530 Summer ist invertiert
	tLED_OFF 			=	(uint8_t)	0x00,		// Off
	tLED_ON 			=	(uint8_t)	0x01,		// On
	tLED_1HZ 			=	(uint8_t)	0x02,		// blink on 1Hz bzw 600 ms
	tLED_2HZ 			=	(uint8_t)	0x03,		// blink on 2Hz bzw 200 ms
	FT_LED_STATES_MAX = 0x03,
	tLED_RESET_NO_TIMER = (uint8_t) 0x08,		// MS231114: fuer BMZ ruecksetzen LED: JETZT aus, nix Timer
	tBLINK				=	(uint8_t)	0x44,
	tSEND				  =	(uint8_t) 0x88,
	tRECEIVE			=	(uint8_t) 0x99,
	tDUMMY        = (uint8_t) 0xFF,			// MS240124: Um das SM4 zu zwingen, LEDs zu senden, auch wenn das SM4 meint, dass die LED schon diesen Zustand hat
} zus_t;

extern const char * const s_FT_LED_STATES[];

typedef enum//SM4
{
	/*
	LED_EBENE						=	(int32_t)	0x80000000, //wie FAT6 reserviert für Bedienfront
	LED_SAB							=	(int32_t)	0x40000000, //wie FAT6 reserviert für Bedienfront
	LED_BLAETTERN_RUECK	=	(int32_t)	0x20000000, //wie FAT6 reserviert für Bedienfront
	LED_BLAETTERN_VOR		= (int32_t)	0x10000000, //wie FAT6 reserviert für Bedienfront
	LED_ABSCHALTUNG 		= (int32_t)	0x08000000, //wie FAT6 reserviert für Bedienfront
	LED_STOERUNG				= (int32_t)	0x04000000, //wie FAT6 reserviert für Bedienfront
	LED_ALARM  					= (int32_t)	0x02000000, //wie FAT6 reserviert für Bedienfront
	*/
	//LED_BETRIEB_GE      =	(int32_t)	0x02000000,SH260204 raus: Statusanzeige vom Relais
	LED_BETRIEB_GN      =	(int32_t)	0x01000000,
	REL_STOER						=	(int32_t)	0x00800000,
	SUMMER							=	(int32_t) 0x00400000,
	/*
	LED_FBF_LOEAUSG			=	(int32_t)	0x00200000, //wie FAT6 reserviert für Bedienfront
	LED_FBF_AKUSTIK			=	(int32_t)	0x00100000, //wie FAT6 reserviert für Bedienfront
	LED_FBF_UUEABGE			=	(int32_t)	0x00080000, //wie FAT6 reserviert für Bedienfront
	LED_FBF_UUEAUSG			=	(int32_t)	0x00040000, //wie FAT6 reserviert für Bedienfront
	LED_FBF_BRANDFA			=	(int32_t)	0x00020000, //wie FAT6 reserviert für Bedienfront
	LED_FBF_BMZRUEC			=	(int32_t)	0x00010000, //wie FAT6 reserviert für Bedienfront
	LED_FBF_BETRIEB			=	(int32_t)	0x00008000, //wie FAT6 reserviert für Bedienfront
	*/
	LED_DIAG_CAN_GE			=	(int32_t)	0x00004000,
	LED_DIAG_CAN_GN			=	(int32_t)	0x00002000,
	LED_DIAG_ESPA_GE		=	(int32_t)	0x00001000,//LED65
	LED_DIAG_ESPA_GN		=	(int32_t)	0x00000800,//LED65
	LED_DIAG_UGIS1				=	(int32_t)	0x00000400,				//D165
	LED_DIAG_UGIS2				=	(int32_t)	0x00000200,				//D164
	/*
	LED_FBF_TASTAKA			= (int32_t)	0x00000100, //wie FAT6 reserviert für Bedienfront
	LED_FBF_TASTUEA			= (int32_t)	0x00000080, //wie FAT6 reserviert für Bedienfront
	LED_FBF_TASTBFA			=	(int32_t)	0x00000040, //wie FAT6 reserviert für Bedienfront

	LED_PDIAG1					=	LED_DIAG1,
	LED_PDIAG2					=	LED_DIAG2,
	LED_RDIAG1					=	LED_DIAG3,
	LED_RDIAG2					=	LED_DIAG4,
	LED_PDIAG3					=	LED_DIAG5,
	LED_PDIAG4					=	LED_DIAG6,
	*/
} led_t;


/* hardware revisions -------------------------------------------------------*/
enum HARDWARE_REVISION {
	REV_UNKNOWN,
	V1C,
	V2A
};
extern enum HARDWARE_REVISION HardwareRevision;

/* public routines -------------------------------------------------------*/
enum HARDWARE_REVISION GetRevision();

extern uint16_t cLBetrieb_gn, cLBetrieb_ge, cLSummer, cLRel; //cLAlarm, cLStoerung, cLAbschaltung, cLVor,  cLEbene, cLRueck;
//extern uint16_t cLSab, cLRel,cLFLoeausg, cLFAkustik, cLFUueabge, cLFUueausg,cLFBrandfa, cLFBmzruec, cLFBetrieb;
extern uint16_t cLDiag_Can_ge, cLDiag_Can_gn, cLDiag_Espa_ge, cLDiag_Espa_gn, cLDiag_Red1, cLDiag_Red2;
//extern uint16_t cLFTastaka, cLFTastuea, cLFTastbfa;

extern volatile uint8_t	m_Timer_Autoreset;
extern volatile unsigned char	m_Timer_Cursor_Blink;
extern volatile unsigned char	m_Timer_Lp, m_Timer_Lp ;
extern volatile unsigned char	m_Timer_Beep;

extern uint8_t 	COM0HD;

#define MCU_SRC true
#define USB_SRC false
void umschalten_LTE_USBOrMCU(bool is_mcu);
//volatile void TimerHistory(); -> history.h

extern void Timer_Tasten_Input(void);     	// 10 ms Timer
extern void ReadTaster(void);
extern void ProcessKeyboard(void);
extern void onTimerKeyboard(void);
extern void SetLed(led_t cLed, zus_t cZustand);
extern void SetOutRelais(uint8_t SchaltGrund, zus_t cZustand);//SH251020 SaS-Relais kann auch bei anderen Aktionen schalten: SysconPro konfigurierbar
extern void ProcessOutRelais(void);//SH251020 SaS-Relais auch Sammelalarm, Sammelabsch...

/**
 * \brief Wie LedStateRuecksichern, aber fuer SM4-LEDs.
 * @param is_restore wenn true, dann werden die gespeicherten Werte wieder hergestellt. Wenn false,
 * dann werden die aktuellen Werte gespeichert.
 */
extern void RestoreLeds(bool is_restore);
extern void LedTask(void);
extern void Timer_Beep(void);

unsigned char IsJumper(unsigned char Jump);
unsigned char GetJumper(void);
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
extern void InitHardware();												//DM240906 Version, GeraeteID, ...
extern void ProcessMeasuring(uint32_t k);        	//DM240907 Messungen durchführen
extern void ProcessSundries(uint32_t k);        	//DM240907 Sonstiges
extern void ProcessCurrentMonitoring(uint32_t k);	//Leitungsueberwachung



void Jump2FlashPrg(void);

extern void LpTimer(void);
extern void HtTimer(void);
extern void LPTest(void);

extern void EN_0_DR(zus_t cZustand);
extern void EN_2_DR(zus_t cZustand);
extern void EN_3_DR(zus_t cZustand);
extern void EN_4_DR(zus_t cZustand);
extern void EN_5_DR(zus_t cZustand);
extern void EN_9_DR(zus_t cZustand);//SM4 /EN9RE
extern void EN_DIAG_LED(zus_t cZustand);

void output_ports_configure_SM4hw(void);

#endif /* SM4HW_HARDWARE_H_ */
