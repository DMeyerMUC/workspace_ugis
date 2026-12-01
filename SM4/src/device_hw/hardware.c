/*
 *  FILE        : hardware.c
 *	DATE        : Wed, Apr 18, 2018
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *
 * SH210617 ueber define SM4-HW-Rev. 1a oder 1b/1c unterschieden: #ifdef deviceSM4_1a
 * SH211220 output_ports_configure_SM4hw() PortE=0 sinst kein SPI
*/

#include <stdint.h>
#include <string.h>

//device_hw
#include "init.h"
#include "hardware.h"
#include "bluetooth.h"
#include "display.h"
#include "seriell.h"
#include "moduldata.h"//LED_Zusatz1

//Shared
#include "timer.h"
#include "utils.h"
#include "rtc.h"
#include "flashprog.h"
#include "watchdog.h"
#include "tastenfunktionen.h"
#include "anzeige.h"
#include "UGISbus.h"
//#include "fbf.h"//test Tasten
//#include "frontend.h"//TEST Tasten
#include "control.h"//ALARM, STOERUNG...

#include "measurements/adc.h"
#include "measurements/input_voltage.h"
#include "measurements/output_current.h"
#include "measurements/ms8607.h"
#include "measurements/climate.h"
#include "measurements/ds2411.h"
#include "measurements/sm4_pin_config.h"
#include "if_BmzOutput.h"

uint16_t cLBetrieb_ge, cLBetrieb_gn, cLSummer, cLRel;
//uint16_t cLAlarm, cLStoerung, cLAbschaltung;
//uint16_t cLVor, cLRueck, cLEbene;
//uint16_t cLSab, cLRel, cLFLoeausg, cLFAkustik, cLFUueabge;
//uint16_t cLFUueausg,cLFBrandfa, cLFBmzruec, cLFBetrieb;
uint16_t cLDiag_Can_ge, cLDiag_Can_gn, cLDiag_Espa_ge, cLDiag_Espa_gn, cLDiag_Red1, cLDiag_Red2;
//uint16_t cLFTastaka, cLFTastuea, cLFTastbfa;

uint8_t 	COM0HD = false;
volatile uint8_t	m_Timer_Autoreset = 0;

enum HARDWARE_REVISION HardwareRevision = REV_UNKNOWN;

const char * const s_FT_LED_STATES[] = {
	[tLED_OFF] = "OFF",
	[tLED_ON] = "ON",
	[tLED_1HZ] = "1HZ",
	[tLED_2HZ] = "2HZ",
};

//--------------- Debug VAR
uint8_t 	Dbg1;
uint16_t 	Dbg2;
uint32_t	Dbg3;
//---------------

// wird das LTE-Modul ueber den Prozessor oder ueber USB programmiert?
void umschalten_LTE_USBOrMCU(bool is_mcu) {
	if (MCU_SRC) {
		R_GPIO_PinWrite(LAN_DSR, GPIO_LEVEL_LOW);
	} else {
		R_GPIO_PinWrite(LAN_DSR, GPIO_LEVEL_HIGH);
	}
}


void HwLedSet(gpio_port_pin_t cPin, unsigned char cValue)
{
	switch(cValue)
	{
		case tLED_OFF :
			R_GPIO_PinWrite(cPin, GPIO_LEVEL_LOW);			// Bit wird auf 0 gesetzt
		break;
		case tLED_ON :
			R_GPIO_PinWrite(cPin, GPIO_LEVEL_HIGH);			// Bit wird auf 1 gesetzt
		break;
		case tLED_1HZ	:
		case tBLINK :
			if(cLBSlow==0x01)								// Blinken slow
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_HIGH);
			else
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_LOW);
		break;
		case tLED_2HZ	:											// Blinken fast
			if(cLBFast==0x01)
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_HIGH);
			else
				R_GPIO_PinWrite(cPin, GPIO_LEVEL_LOW);
		break;
	}
}

void SetLed(led_t cLed, zus_t cZustand) {//SM4
	bool isLizenzFehler = GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ;	//wenn Lizenzfehler: alle LEDs blinken
	switch(cLed) {

		case SUMMER 								:		cLSummer = cZustand;		break;//Summer
		case REL_STOER							:		//cLBetrieb_ge=cZustand;//SaS-Relais und gelbe Betriebs-LED=LED_BETRIEB_GE//SH240118
																		//if(cZustand<=tLED_ON)cLRel=cZustand^0x01;	//Relais invers SH240129
																		//CommTxString(COM1, "\nStoerrelais=");CommTxChar(COM1, cZustand);//
																		if(isLizenzFehler) cZustand=tLED_ON;//SH260204 wenn Lizenzfehler: alle LEDs blinken, Relais(falls als Stoerung) =ON
																		SetOutRelais(STOERUNG, cZustand);//SH251020 nur wenn Relais auch bei Störung schalten soll
																		break;
		case LED_DIAG_CAN_GE				:		cLDiag_Can_ge = isLizenzFehler ? tBLINK : cZustand;	break;
		case LED_DIAG_CAN_GN				:		cLDiag_Can_gn = isLizenzFehler ? tBLINK : cZustand;	break;
		case LED_DIAG_ESPA_GE				:		cLDiag_Espa_ge = isLizenzFehler ? tBLINK : cZustand;break;
		case LED_DIAG_ESPA_GN				:		cLDiag_Espa_gn = isLizenzFehler ? tBLINK : cZustand;break;
		//case LED_BETRIEB_GE					:		cLBetrieb_ge = isLizenzFehler ? tBLINK : cZustand;	break; SH260204 raus: Statusanzeige vom Relais
		case LED_BETRIEB_GN					:		cLBetrieb_gn = isLizenzFehler ? tBLINK : cZustand;	break;
		case LED_DIAG_UGIS1					:		cLDiag_Red1 = isLizenzFehler ? tBLINK : cZustand;		break;
		case LED_DIAG_UGIS2					:		if (isLizenzFehler)
																		{
																			cLDiag_Red2 = tBLINK;
																			break;
																		}
																		if (cSingleUGISBusA == true) {		//DM250605 Bei Einkanal spielt UGISBUS B keine Rolle
																			cLDiag_Red2 = tLED_OFF;
																		} else {
																			cLDiag_Red2 = cZustand;
																		}
																		break;

		default											:														break;
	}
}


void ProcessOutRelais(void)//SH251020 SaS-Relais auch Sammelalarm, Sammelabsch...
{
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

	static unsigned int OldAnz=0xFFFF;

	switch(deviceConfig->cDeviceOut1)//Relais soll bei dieser Aktion schalten: siehe SysconPro bzw. system.xml
	{
		//case 0: =default = Stoerung
		case 1: if(MsgAnz_AL != OldAnz)SetOutRelais(ALARM, 				MsgAnz_AL? tLED_ON : tLED_OFF); OldAnz=MsgAnz_AL; break; //Sammelalarm
		case 2: if(MsgAnz_VA != OldAnz)SetOutRelais(VORALARM, 		MsgAnz_VA? tLED_ON : tLED_OFF); OldAnz=MsgAnz_VA; break; //Sammelalarm
		case 3: if(MsgAnz_REV!= OldAnz)SetOutRelais(REVISION, 		MsgAnz_REV?tLED_ON : tLED_OFF); OldAnz=MsgAnz_REV; break; //Sammelalarm
		case 4: if(MsgAnz_AB != OldAnz)SetOutRelais(ABSCHALTUNG, 	MsgAnz_AB? tLED_ON : tLED_OFF); OldAnz=MsgAnz_AB; break; //Sammelalarm
		case 5: if(MsgAnz_BF != OldAnz)SetOutRelais(BFSTEUERUNG, 	MsgAnz_BF? tLED_ON : tLED_OFF); OldAnz=MsgAnz_BF; break; //Sammelalarm
		/*
		case 1://Relais=Sammelalarm
						if(OldStat != (StatMsg&0x01) ) //anders: gibt nun AL bzw. keine mehr
							SetOutRelais(ALARM, (StatMsg&0x01)? tLED_ON : tLED_OFF);
						break;
		case 2: if(OldStat != (StatMsg&0x02) ) SetOutRelais(VORALARM, 	(StatMsg&0x01)? tLED_ON : tLED_OFF);	break; //Sammelvoralarm
		case 3: if(OldStat != (StatMsg&0x04) ) SetOutRelais(REVISION, 	(StatMsg&0x01)? tLED_ON : tLED_OFF);	break; //Sammelrevision
		case 4: if(OldStat != (StatMsg&0x08) ) SetOutRelais(ABSCHALTUNG,(StatMsg&0x01)? tLED_ON : tLED_OFF);	break; //Sammelabschaltung
		case 5: if(OldStat != (StatMsg&0x10) ) SetOutRelais(BFSTEUERUNG,(StatMsg&0x01)? tLED_ON : tLED_OFF);	break; //Sammelbrandfallst
		*/
		default: break;//Relais als LED_Zusatz oder anderes
	}
	//OldStat=StatMsg;

	/*gibt keine
	 * echte "Sammelstoerung": als IFStatus wie gehabt nur FAT-Stoerungen(keine Melderstoerung, Akkustoerung...)
	 * TAL: werden nicht separat gezaehlt: wenn in AL-Ebene = als AL gezaehlt bzw. wenn in ST-Ebene: als ST gezaehlt
	 */
}

void SetOutRelais(uint8_t SchaltGrund, zus_t cZustand)//SH251020 SaS-Relais kann auch bei anderen Aktionen schalten: SysconPro konfigurierbar
{
	//Achtung: Relais schaltet invers! -> bei stromlos/RESET = geschaltet
	//cZustand = nur tLED_ON, tLED_OFF, (
	//SchaltGrund: soll schalten bei z.B. Stoerung -> hier pruefen ob so konfiguriert
	//UBout1/2 auch so gestalten? z.Zt in if_BmzOutput.c setOutput1() als ÜE test; 	setOutput2() als Relais ÜE ab
	/*konfigurierbar z.B.
	 * default: Stoerung: wie bisher Sammelstoerung
	 * Alarm = Sammmelfeuer
	 * LED_Zusatz1-4(FAT-FFT) -> wenn auf diesem FT nicht verfuegbar
	 * Wartungsmodus: separate Anzeige etc.
	 *
	 */
	uint8_t SwitchOk=false;//zustand soll uebernommen werden
	char szFlashMsg[30], szOpt[3];//max 27Byte

	//CommTxString(COM1, "\rOutRelais schalten(devCon,Grund,Zust):");CommTxChar(COM1, deviceConfig->cDeviceOut1);CommTxChar(COM1, SchaltGrund);CommTxChar(COM1, cZustand);//

	switch(deviceConfig->cDeviceOut1)//Relais soll bei dieser Aktion schalten: siehe SysconPro bzw. system.xml
	{
		//case 0: =default = Stoerung
		case 1: if(SchaltGrund == ALARM) SwitchOk=true; break;			//Sammelfeuer
		case 2: if(SchaltGrund == VORALARM) SwitchOk=true; break;		//Sammel-Voralarm
		case 3: if(SchaltGrund == REVISION) SwitchOk=true; break;		//Sammel-Revisionsalarm
		case 4: if(SchaltGrund == ABSCHALTUNG) SwitchOk=true; break;//Sammel-Abschaltung
		case 5: if(SchaltGrund == BFSTEUERUNG) SwitchOk=true; break;//Sammel-BFSTEUERUNG
		//case : if(SchaltGrund == TECHALARM) SwitchOk=true; break;	//Sammel-TAL geht nicht weil als AL/ST gezaehlt
		case 6: if(SchaltGrund == LED_Zusatz1) SwitchOk=true; break;//Zusatz-LED eigentlich auf FAT-FT
		case 7: if(SchaltGrund == LED_Zusatz2) SwitchOk=true; break;//Zusatz-LED eigentlich auf FAT-FT
		case 8: if(SchaltGrund == LED_Zusatz3) SwitchOk=true; break;//Zusatz-LED eigentlich auf FAT-FT
		case 9: if(SchaltGrund == LED_Zusatz4) SwitchOk=true; break;//Zusatz-LED eigentlich auf FAT-FT
		case 0:
		default:if(SchaltGrund == STOERUNG) SwitchOk=true; break;//wie bisher: Sammelstoerung
	}

	if(SwitchOk)//Zustand ueberbnehmen
	{
		memset(szFlashMsg, 0, sizeof(szFlashMsg));
		memset(szOpt, 0, sizeof(szOpt));
		itoa(deviceConfig->cDeviceOut1, szOpt,16);

		if(cZustand)//alle Zustaende Blink etc. -> ON
		{
			cZustand=tLED_ON;//kein blink etc
			strcpy(szFlashMsg, "Relais=ON");
		}
		else
			strcpy(szFlashMsg, " Relais=OFF");//11Byte
		cLBetrieb_ge=cZustand;//gelbe Betriebs-LED als Zustandsanzeige des Relais: LED_BETRIEB_GE
		if(cZustand<=tLED_ON)cLRel=cZustand^0x01;	//Relais invers

		//Msg -> Systemereignisse + Debug
		strcat(szFlashMsg, " cause option:");strcat(szFlashMsg, szOpt);//14+2Byte
		SysEvent2Flash(szFlashMsg);//max. 27Zeichen
		printDbgLevel(DebugInternalDebug, "DBG4819 Switch", szFlashMsg);
	}

}

void RestoreLeds(bool is_restore) {

	static uint16_t sum = tSuOFF;
	//static uint16_t rel = tLED_OFF;
	static uint16_t diag_can_ge = tLED_OFF;
	static uint16_t diag_can_gn = tLED_OFF;
	static uint16_t diag_espa_ge = tLED_OFF;
	static uint16_t diag_espa_gn = tLED_OFF;
	static uint16_t betrieb_ge = tLED_OFF;
	static uint16_t betrieb_gn = tLED_OFF;
	//static uint16_t diag_red1 = tLED_OFF;
	//static uint16_t diag_red2 = tLED_OFF;

	if (!is_restore) {
		sum = cLSummer;
		if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
			return;
		//rel = cLRel; SH251031 raus da auch andere Funktiuonen moeglich
		diag_can_ge = cLDiag_Can_ge;
		diag_can_gn = cLDiag_Can_gn;
		diag_espa_ge = cLDiag_Espa_ge;
		diag_espa_gn = cLDiag_Espa_gn;
		betrieb_ge = cLBetrieb_ge;
		betrieb_gn = cLBetrieb_gn;
		//diag_red1 = cLDiag_Red1;
		//diag_red2 = cLDiag_Red2;
	} else {
		cLSummer = sum;
		if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
			return;
		//cLRel = rel; SH251031 raus da auch andere Funktiuonen moeglich
		cLDiag_Can_ge = diag_can_ge;
		cLDiag_Can_gn = diag_can_gn;
		cLDiag_Espa_ge = diag_espa_ge;
		cLDiag_Espa_gn = diag_espa_gn;
		cLBetrieb_ge = betrieb_ge;
		cLBetrieb_gn = betrieb_gn;
		//cLDiag_Red1 = diag_red1;
		//cLDiag_Red2 = diag_red2;
	}

}

void LedTask(void)//SM4
{
	HwLedSet(GPIO_PORT_A_PIN_6, cLBetrieb_ge);	//DL5
	HwLedSet(GPIO_PORT_A_PIN_7, cLBetrieb_gn);	//DL6
	HwLedSet(GPIO_PORT_2_PIN_4, cLSummer); 		// Aber nicht fuers Blinken
	HwLedSet(GPIO_PORT_4_PIN_5, cLRel);					//SaS
	HwLedSet(GPIO_PORT_A_PIN_0, cLDiag_Can_ge);	//DL1
	HwLedSet(GPIO_PORT_A_PIN_1, cLDiag_Can_gn);	//DL2
	HwLedSet(GPIO_PORT_A_PIN_3, cLDiag_Espa_ge);//DL3
	HwLedSet(GPIO_PORT_A_PIN_5, cLDiag_Espa_gn);//DL4
	HwLedSet(GPIO_PORT_7_PIN_2, cLDiag_Red2);//Red2
	HwLedSet(GPIO_PORT_B_PIN_3, cLDiag_Red1);//Red1

}

uint16_t ReadInputKey(void) //SM4
{
	uint8_t ch;
	uint16_t sh, input;
	/* intut Bits:
	 * 15-7 reserviert für FAT/FBF wie FAT6
	 * 6 IN1
	 * 5 IN2
	 * 4 FK1
	 * 3 FK2
	 * 2 SVER
	 * 1 ERR7
	 * 0 frei
	 */

	ch = R_GPIO_PortRead(GPIO_PORT_4);	// IN1+2
	ch &= 0xc0; 	//1100 0000
	ch ^= 0xc0;		//invertieren(H-Bits)
	sh = ch;
	sh = sh >>1;
	input = input + sh;
	sh=0;

	ch = R_GPIO_PortRead(GPIO_PORT_D);	// FK1SV(PortD0) = Output Kanal2!!
	ch &= 0x01;		//0000 0001
	ch ^= 0x01;		//invertieren
	sh = ch;
	sh = sh << 4;	//0001 0000
	input = input + sh;
	sh=0;

	//SH240205 Port96 war auf returnBit0 raus da nicht genutzt?!
	ch = R_GPIO_PortRead(GPIO_PORT_9);	// FK2SV(Port94) SVER(Port93) ???(Port96)
	ch &= 0x18;	//1a//0001 1010
	ch ^= 0x18; //1a//invertieren
	sh = ch;
	sh = sh >> 1;//0000 1100
	input = input + sh;
	sh=0;
	//SVER=Port93 -> Port9&0x08 -> sh&0x04

	ch = R_GPIO_PortRead(GPIO_PORT_9);	//  ERR7
	ch &= 0x02;	//0000 0010
	ch ^= 0x02;
	sh = ch;		//0000 0010
	input = input + sh;
	sh=0;

	//input = input + 0x0001;							// Bit nicht benutzt
	return(input);
}

//---- Variablen fuer Taster Schalter

uint16_t sNewKey,sKeyOld,sActKey,sKey2Process;
uint8_t PrellCount, NewKey;
uint8_t T_EBENE_DOWN = false, T_SUMMER_AB_DOWN=false, T_BLAETTERN_RUECK_DOWN = false, T_BLAETTERN_VOR_DOWN = false;
uint8_t T_FBF_BMZRUECK_DOWN = false, T_FBF_UUEPRUEFEN_DOWN = false;
uint8_t T_FBF_BRANDFALL_DOWN = false, T_FBF_AKUSTIKAB_DOWN = false, T_FBF_UUEAB_DOWN = false;

uint16_t sNewKeyS,sKeyOldS,sActKeyS,sKey2ProcessS,sSchalter;
uint8_t PrellCountS, NewKeyS;

uint16_t sKeyDebug;

void onTimerKeyboard(void)		//Modulstart und alle 10ms
{
	uint16_t sKey, sKeyS;

	ReadTaster();//FAT/FBF-Taster
	sKey=sNewKey;
	sKeyS=sNewKeyS;

	if(!sKey && !sKeyS)
		return;

//---- Tasten die gedr?ckt sind rausfiltern fuers Erste dann Sonderfunktionen
/*
	if(T_EBENE_DOWN) sKey &= ~T_EBENE;
	if(T_EBENE & sKey) T_EBENE_DOWN = true;

	if(T_SUMMER_AB_DOWN) sKey &= ~T_SUMMER_AB;
	if(T_SUMMER_AB & sKey) T_SUMMER_AB_DOWN = true;

	if(T_BLAETTERN_RUECK_DOWN) sKey &= ~T_BLAETTERN_RUECK;
	if(T_BLAETTERN_RUECK & sKey) T_BLAETTERN_RUECK_DOWN = true;

	if(T_BLAETTERN_VOR_DOWN)	sKey &= ~T_BLAETTERN_VOR;
	if(T_BLAETTERN_VOR & sKey) T_BLAETTERN_VOR_DOWN = true;

	if(T_FBF_BMZRUECK_DOWN)	sKey &= ~T_FBF_BMZRUECK;
	if(T_FBF_BMZRUECK & sKey)	T_FBF_BMZRUECK_DOWN = true;

	if(T_FBF_BRANDFALL_DOWN)	sKeyS &= ~T_FBF_BRANDFALL;
	if(T_FBF_BRANDFALL & sKeyS)	T_FBF_BRANDFALL_DOWN = true;

	if(T_FBF_AKUSTIKAB_DOWN)	sKeyS &= ~T_FBF_AKUSTIKAB;
	if(T_FBF_AKUSTIKAB & sKeyS)	T_FBF_AKUSTIKAB_DOWN = true;

	if(T_FBF_UUEAB_DOWN)	sKeyS &= ~T_FBF_UUEAB;
	if(T_FBF_UUEAB & sKeyS)	T_FBF_UUEAB_DOWN = true;
*/
	if(sKey)
		sKey2Process = sKey;

	if(sKeyS)
		sKey2ProcessS = sKeyS;
}

void ReadTaster(void)//in InitTaster bei Modulstart+ alle 10ms
{
	uint16_t sKey, sKeyS;

	sKey = ReadInputKey();
	sKeyS = ReadInputKey();
	sNewKey=0; sNewKeyS=0;
	//if(tempA!=sKey)		{CommTxChar(COM1, sKey);CommTxChar(COM1, (sKey>>4));tempA=sKey;}//

//---- Tasten die gedr?ckt sind rausfiltern f?rs Erste dann Sonderfunktionen
/*
	if(!(T_EBENE & sKey))	T_EBENE_DOWN = false;
	if(!(T_SUMMER_AB & sKey)) T_SUMMER_AB_DOWN = false;
	if(!(T_BLAETTERN_RUECK & sKey)) T_BLAETTERN_RUECK_DOWN = false;
	if(!(T_BLAETTERN_VOR & sKey))	T_BLAETTERN_VOR_DOWN = false;
	if(!(T_FBF_BMZRUECK & sKey))	T_FBF_BMZRUECK_DOWN = false;

	if(!(T_FBF_BRANDFALL & sKeyS))	T_FBF_BRANDFALL_DOWN = false;
	if(!(T_FBF_AKUSTIKAB & sKeyS))	T_FBF_AKUSTIKAB_DOWN = false;
	if(!(T_FBF_UUEAB & sKeyS))	T_FBF_UUEAB_DOWN = false;
*/
	if(sKeyOld != sKey)
	{
		PrellCount = 0;
		NewKey = 1;
		sKeyOld = sKey;
	}
	if((PrellCount == 6) && (sKey > 0))
	{
		NewKey=0;
		sActKey = sKey;
		//---- doppelklick untersuchen spaeter
		sNewKey = sActKey;
	}
	if(PrellCount < 20)
		PrellCount++;

		//---- Schalter
	if(sKeyOldS != sKeyS)
	{
		PrellCountS = 0;
		NewKeyS = 1;
		sKeyOldS = sKeyS;
	}

	if((PrellCountS == 6) && (sKeyS > 0))
	{
		NewKeyS=0;
		sActKeyS = sKeyS;
		sNewKeyS = sActKeyS;
	}
	if(PrellCountS < 20)
			PrellCountS++;
}

void ProcessKeyboard(void)						// Abfrage, Entprellung Eingaenge: zyklisch in main()
{
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

	uint16_t TASTE;

//---- Taster

	if(sKey2Process)
	{
		TASTE = sKey2Process;
		sKey2Process=0;
/*
		if(TASTE & T_EBENE)
			t_ebene();

		if(TASTE & T_SUMMER_AB)
			t_summer_ab();

		if(TASTE & T_BLAETTERN_VOR)
			t_blaettern_vor();

		if(TASTE & T_BLAETTERN_RUECK)
			t_blaettern_rueck();

		if(TASTE & T_FBF_BMZRUECK)
			t_fbf_bmzrueck();
*/
	}

//---- FBF Taster, Schalter

	if(sKey2ProcessS)
	{
		TASTE = sKey2ProcessS;
		sKey2ProcessS=0;
/*
		if(TASTE & T_FBF_BRANDFALL)
			t_fbf_brandfall();

		if(TASTE & T_FBF_AKUSTIKAB)
			t_fbf_akustikab();

		if(TASTE & T_FBF_UUEAB)
			t_fbf_uueab();

		if(TASTE & T_FBF_UUEPRUEFEN) if(!(sSchalter & T_FBF_UUEPRUEFEN))	// ON
			t_fbf_uuepruefen_on();

		if(!(TASTE & T_FBF_UUEPRUEFEN)) if(sSchalter & T_FBF_UUEPRUEFEN)	// OFF
			t_fbf_uuepruefen_off();
*/
//---- other INPUTS

		if(TASTE & SVER) if(!(sSchalter & SVER))								// ON Red Spg. Eingang
			sver_on();//siehe auch void checkSVER(void) in input_voltage.c

		if(!(TASTE & SVER)) if(sSchalter & SVER)								// OFF
			sver_off();

		if(TASTE & INPUT1) if(!(sSchalter & INPUT1))						// ON INPUT1
			InputAction(INPUT1, ON);//SH251016  //input1_on();

		if(!(TASTE & INPUT1)) if(sSchalter & INPUT1)						// OFF
			InputAction(INPUT1, OFF);//SH251016  input1_off();

		if(TASTE & INPUT2) if(!(sSchalter & INPUT2))						// ON INPUT2
			InputAction(INPUT2, ON);//SH251016  input2_on();

		if(!(TASTE & INPUT2)) if(sSchalter & INPUT2)						// OFF
			InputAction(INPUT2, OFF);//SH251016  input2_off();
		/*
		if(TASTE & INPUT4) if(!(sSchalter & INPUT4))						// ON INPUT4
			input4_on();

		if(!(TASTE & INPUT4)) if(sSchalter & INPUT4)						// OFF
			input4_off();

		if(TASTE & INPUT3) if(!(sSchalter & INPUT3))						// ON INPUT3
			input3_on();

		if(!(TASTE & INPUT3)) if(sSchalter & INPUT3)						// OFF
			input3_off();

		if(TASTE & FBF_PRESENT) if(!(sSchalter & FBF_PRESENT))	// FBF Erkennung
			fbf_present_on();

		if(!(TASTE & FBF_PRESENT)) if(sSchalter & FBF_PRESENT)	// OFF
			fbf_present_off();
		*/

		//FK1SV=0001 0000 = Output2
		if(TASTE & FK1SV) if(!(sSchalter & FK1SV))						// ON FK1SV=Ausgangsspannung2!!
			FK2SV_on();
		if(!(TASTE & FK1SV)) if(sSchalter & FK1SV)						// OFF
			FK2SV_off();
		//FK2SV=0000 1000	= Output1
		if(TASTE & FK2SV) if(!(sSchalter & FK2SV))						// ON FK2SV=Ausgangsspannung1!!
			FK1SV_on();
		if(!(TASTE & FK2SV)) if(sSchalter & FK2SV)						// OFF
			FK1SV_off();

		sSchalter	= TASTE;
	}
}

void SetCom0_RS232(void)//COM0 als RS232
{
	COM0HD = false;
	//R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_HIGH);	//COM0_H/F 			H=Hlaf duplex 485(232 no effect)
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_HIGH);//COM0_DxEN 		H=driver enabled(232&485)
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_LOW);	//COM0_/RxEN 		H=Receiver disabled(232&485)
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_3, GPIO_LEVEL_LOW);	//COM0_485 /232 H=485
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_LOW);	//COM0_TE485 		H=120Ohm Terination 485 ON (232 never ON)
	R_GPIO_PinWrite(GPIO_PORT_2_PIN_3, GPIO_LEVEL_HIGH);			// RTS 9V Output SH241203 war falscher Port und auskommentiert?!
}

void SetCom0_RS485VD(void)//COM0 als RS485VD
{
	COM0HD = false;
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_LOW);	//COM0_H/F 			H=Hlaf duplex 485(232 no effect)
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_HIGH);//COM0_DxEN 		H=driver enabled(232&485)
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_LOW);	//COM0_/RxEN 		H=Receiver disabled(232&485)
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_3, GPIO_LEVEL_HIGH);	//COM0_485 /232 H=485
	SetCom0_termination();//R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_HIGH);	//COM0_TE485 		H=120Ohm Terination 485 ON (232 never ON)
}

void SetCom0_RS485HD(void)//COM0 als RS485HD
{
	COM0HD = true;
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_HIGH);	//COM0_H/F 			H=Hlaf duplex 485(232 no effect)
	//R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_HIGH);//COM0_DxEN 		H=driver enabled(232&485)
	//R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_LOW);	//COM0_/RxEN 		H=Receiver disabled(232&485)
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_3, GPIO_LEVEL_HIGH);	//COM0_485 /232 H=485
	SetCom0_termination();//R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_HIGH);	//COM0_TE485 		H=120Ohm Terination 485 ON (232 never ON)
	EN_0_DR(tRECEIVE);																				// receive enable
}

void EN_0_DR(zus_t cZustand)//COM0 RX<->TX (BMZI)
{
	if(COM0HD == true)//RX/TX immer umschalten - sonst nicht
	{
		if(cZustand == tSEND)
		{
			R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_HIGH);//COM0_DxEN 		H=driver enabled(232&485)
			R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_HIGH);	//COM0_/RxEN 		H=Receiver disabled(232&485)
		}
		if(cZustand == tRECEIVE)
		{
			R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_LOW);//COM0_DxEN 		H=driver enabled(232&485)
			R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_LOW);	//COM0_/RxEN 		H=Receiver disabled(232&485)

		}
	}
}

void EN_2_DR(zus_t cZustand)//COM2 RX<->TX (BMZII)
{
#ifdef deviceSM4_1a	//1.Prototyp andere Pins
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_8_PIN_1, GPIO_LEVEL_HIGH);	// EN2RE = DE/RE Com2
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_8_PIN_1, GPIO_LEVEL_LOW);	// EN2RE = DE/RE Com2
#elif defined(deviceSM4) //2.Prototyp HW-Rev. 1b, 1c		
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_3, GPIO_LEVEL_HIGH);	// EN2RE = DE/RE Com2 	SH221201 Port 13 anstatt 53
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_1_PIN_3, GPIO_LEVEL_LOW);	// EN2RE = DE/RE Com2
#endif
}

void EN_3_DR(zus_t cZustand)//COM3 RX<->TX (BT)
{
/*wer/warum raus? COM2 != BT !!
 	 if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_3_PIN_0,GPIO_LEVEL_HIGH);		// COM2 Driver Enable
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_3_PIN_0,GPIO_LEVEL_LOW);		// COM2 Receiver Enable
*/
}

void EN_4_DR(zus_t cZustand)//COM4 RX<->TX (UGIS-Bus1)
{
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_B_PIN_2, GPIO_LEVEL_HIGH);		// COM4 Driver Enable
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_B_PIN_2, GPIO_LEVEL_LOW);		// COM4 Receiver Enable
}

void EN_5_DR(zus_t cZustand)//COM5 RX<->TX (UGIS-Bus2)
{
	if(cZustand == tSEND)
		R_GPIO_PinWrite(GPIO_PORT_7_PIN_1, GPIO_LEVEL_HIGH);		// COM5 Driver Enable
	if(cZustand == tRECEIVE)
		R_GPIO_PinWrite(GPIO_PORT_7_PIN_1, GPIO_LEVEL_LOW);		// COM5 Receiver Enable
}

void EN_9_DR(zus_t cZustand)//COM9 RX<->TX
{
	if(cZustand == tSEND)
	{
		R_GPIO_PinWrite(GPIO_PORT_C_PIN_0, GPIO_LEVEL_HIGH);// /RE9
		R_GPIO_PinWrite(GPIO_PORT_C_PIN_1, GPIO_LEVEL_HIGH);// DE9
	}
	if(cZustand == tRECEIVE)
	{
		R_GPIO_PinWrite(GPIO_PORT_C_PIN_0, GPIO_LEVEL_LOW);// /RE9
		R_GPIO_PinWrite(GPIO_PORT_C_PIN_1, GPIO_LEVEL_LOW);// DE9
	}
}

void EN_DIAG_LED(zus_t cZustand)//SM4 RxTx-LEDs Com 0+2 + 4+5 enable		Name/ENDL1  PIN 43
{
	if(cZustand == tLED_ON)
	{
		R_GPIO_PinWrite(GPIO_PORT_2_PIN_2, GPIO_LEVEL_LOW);	// /ENDL1 DiagLEDs
	}
	if(cZustand == tLED_OFF)
	{
		R_GPIO_PinWrite(GPIO_PORT_2_PIN_2, GPIO_LEVEL_HIGH);	// /ENDL1 DiagLEDs
	}
}

void output_ports_configure_SM4hw(void)//SM4
{
#ifdef deviceSM4_1a	//1.Prototyp andere Pins
	//Port Mode Register - Peripherie=1
	PORT0.PMR.BYTE=0x00;
	PORT1.PMR.BYTE=0xec;
	PORT2.PMR.BYTE=0x23;
	PORT3.PMR.BYTE=0x00;
	PORT4.PMR.BYTE=0x01;
	PORT5.PMR.BYTE=0x05;
	PORT6.PMR.BYTE=0x00;
	PORT7.PMR.BYTE=0xc0;
	PORT8.PMR.BYTE=0x00;
	PORT9.PMR.BYTE=0x05;
	PORTA.PMR.BYTE=0x14;
	PORTB.PMR.BYTE=0xc3;
	PORTC.PMR.BYTE=0xe0;
	PORTD.PMR.BYTE=0x06;
	PORTE.PMR.BYTE=0x00;
	PORTF.PMR.BYTE=0x00;
	PORTG.PMR.BYTE=0x00;
	PORTJ.PMR.BYTE=0x00;
#elif defined(deviceSM4) //2.Prototyp HW-Rev. 1b, 1c	
PORT0.PMR.BYTE=0x03;//00
	PORT1.PMR.BYTE=0xC0;//EC
	PORT2.PMR.BYTE=0x03;//C3
	PORT3.PMR.BYTE=0x00;
	PORT4.PMR.BYTE=0x01;
	PORT5.PMR.BYTE=0x05;
	PORT6.PMR.BYTE=0x00;
	PORT7.PMR.BYTE=0xc0;
	PORT8.PMR.BYTE=0x07;//00
	PORT9.PMR.BYTE=0x05;
	PORTA.PMR.BYTE=0x14;
	PORTB.PMR.BYTE=0xc3;
	PORTC.PMR.BYTE=0xe0;
	PORTD.PMR.BYTE=0x06;
	PORTE.PMR.BYTE=0x00;//0F //SH211220 anstatt 0f(geht SPI nicht)
	PORTF.PMR.BYTE=0x03;//00
	PORTG.PMR.BYTE=0x00;
	PORTJ.PMR.BYTE=0x00;
#endif

	//SCI RX/TX in seriell.c bei InitCom() als I/O gesetzt
	//Input
	R_GPIO_PortDirectionSet(GPIO_PORT_4, GPIO_DIRECTION_INPUT, 0xc0);			// IN1+2
	R_GPIO_PortDirectionSet(GPIO_PORT_9, GPIO_DIRECTION_INPUT, 0x1a);			// ERR7, SVER, FK2SV
	R_GPIO_PortDirectionSet(GPIO_PORT_D, GPIO_DIRECTION_INPUT, 0x01);			// FK1SV

	//Output
#ifdef deviceSM4_1a	//1.Prototyp andere Pins	
	R_GPIO_PortDirectionSet(GPIO_PORT_1, GPIO_DIRECTION_OUTPUT, 0x13);		// DATD6+7, DLight
	R_GPIO_PortDirectionSet(GPIO_PORT_2, GPIO_DIRECTION_OUTPUT, 0x1c);		// ENDL1, RTS0, SUM
	R_GPIO_PortDirectionSet(GPIO_PORT_3, GPIO_DIRECTION_OUTPUT, 0x1f);		// Mode_B, /Reset_B, H/F, DxEN, RxEN
	R_GPIO_PortDirectionSet(GPIO_PORT_4, GPIO_DIRECTION_OUTPUT, 0x3e);		// IN1SV,IN2SV, DSEL, DEN, Rel1
	R_GPIO_PortWrite(GPIO_PORT_4, 0x3e);																	// IN1SV,IN2SV, DSEL, DEN, Rel1
	R_GPIO_PortDirectionSet(GPIO_PORT_5, GPIO_DIRECTION_OUTPUT, 0x8a);		// DATD0-5
	R_GPIO_PortDirectionSet(GPIO_PORT_7, GPIO_DIRECTION_OUTPUT, 0x16);		// /EN5RE, DIAG_RED2
	R_GPIO_PortDirectionSet(GPIO_PORT_8, GPIO_DIRECTION_OUTPUT, 0xdb);		// CSDS, EN2RE, 485/232, R/W, A0D, TE485,
	R_GPIO_PortDirectionSet(GPIO_PORT_A, GPIO_DIRECTION_OUTPUT, 0xeb);		// DL1-6
	R_GPIO_PortDirectionSet(GPIO_PORT_B, GPIO_DIRECTION_OUTPUT, 0x0c);		// Diag_RED1, EN4RE
	R_GPIO_PortDirectionSet(GPIO_PORT_C, GPIO_DIRECTION_OUTPUT, 0xAB);		// /RE9, /RESET_LAN, DTR_D11
	R_GPIO_PortDirectionSet(GPIO_PORT_F, GPIO_DIRECTION_OUTPUT, 0x20);		// Init_LAN
#elif defined(deviceSM4) //2.Prototyp HW-Rev. 1b, 1c	
	R_GPIO_PortDirectionSet(GPIO_PORT_1, GPIO_DIRECTION_OUTPUT, 0x9b);		// DATD6+7, DLight, EN2RE
	R_GPIO_PortDirectionSet(GPIO_PORT_2, GPIO_DIRECTION_OUTPUT, 0x1D);		// ENDL1, RTS0, SUM
	R_GPIO_PortDirectionSet(GPIO_PORT_3, GPIO_DIRECTION_OUTPUT, 0x1f);		// Mode_B, /Reset_B, H/F, DxEN, RxEN
	R_GPIO_PortDirectionSet(GPIO_PORT_4, GPIO_DIRECTION_OUTPUT, 0x3e);		// IN1SV,IN2SV, DSEL, DEN, Rel1
	R_GPIO_PortWrite(GPIO_PORT_4, 0x3e);																	// IN1SV,IN2SV, DSEL, DEN, Rel1
	R_GPIO_PortDirectionSet(GPIO_PORT_5, GPIO_DIRECTION_OUTPUT, 0xfa);		// DATD0-5 Bedienfront
	R_GPIO_PortDirectionSet(GPIO_PORT_7, GPIO_DIRECTION_OUTPUT, 0xB6);		// /EN5RE, DIAG_RED2, RTS11, DTR11
	R_GPIO_PortDirectionSet(GPIO_PORT_8, GPIO_DIRECTION_OUTPUT, 0xdd);		// CSDS, RS485/232, R/W, A0D, TE485,
	R_GPIO_PortDirectionSet(GPIO_PORT_A, GPIO_DIRECTION_OUTPUT, 0xeb);		// DL1-6
	R_GPIO_PortDirectionSet(GPIO_PORT_B, GPIO_DIRECTION_OUTPUT, 0x0c);		// Diag_RED1, EN4RE
	R_GPIO_PortDirectionSet(GPIO_PORT_C, GPIO_DIRECTION_OUTPUT, 0xAF);		// /RE9, DE9, CsF, /RESET_LAN,
	//R_GPIO_PortDirectionSet(GPIO_PORT_E, GPIO_DIRECTION_OUTPUT, 0x1E);		// Com12 SPI
	R_GPIO_PortDirectionSet(GPIO_PORT_F, GPIO_DIRECTION_OUTPUT, 0x20);		// Init_LAN
#endif
	//Open Drain
	//R_GPIO_PinControl(GPIO_PORT_1_PIN_1, GPIO_CMD_OUT_OPEN_DRAIN_N_CHAN); // Open Drain Reset_m

	//BT/LAN
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_0, GPIO_LEVEL_LOW);	//BT_Mode = 0
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_1, GPIO_LEVEL_HIGH);//BT_/Reset = 1
	R_GPIO_PinWrite(GPIO_PORT_C_PIN_3, GPIO_LEVEL_HIGH);// /Reset_LAN=1
	R_GPIO_PinWrite(GPIO_PORT_F_PIN_5, GPIO_LEVEL_HIGH);// Init LAN=1
	R_GPIO_PinWrite(GPIO_PORT_C_PIN_4, GPIO_LEVEL_HIGH);//DTR_D11(input)

	//Red UB bei nicht red-Modulen alsRelaisausgang genutzt
//#if defined(UBoutAsOutput)|| defined(deviceSIT_WA)
	//SH240718 nun immer erst mal aus. aus - erst nach ersten Messung einschalten
	R_GPIO_PinWrite(GPIO_PORT_4_PIN_2, GPIO_LEVEL_LOW);// IN1SV Red UB 1 on als Koppelrelais
	R_GPIO_PinWrite(GPIO_PORT_4_PIN_1, GPIO_LEVEL_LOW);// IN2SV Red UB 2 on als Koppelrelais
/*
#else
	R_GPIO_PinWrite(GPIO_PORT_4_PIN_2, GPIO_LEVEL_HIGH);// IN1SV Red UB 1 on
	R_GPIO_PinWrite(GPIO_PORT_4_PIN_1, GPIO_LEVEL_HIGH);// IN2SV Red UB 2 on
#endif
*/
	R_GPIO_PinWrite(GPIO_PORT_4_PIN_4, GPIO_LEVEL_LOW);	// DEN Sens RedUB ON
	R_GPIO_PinWrite(GPIO_PORT_4_PIN_3, GPIO_LEVEL_HIGH);// DSEL Sens RedUB Chan
	//COM0
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_2, GPIO_LEVEL_LOW);	//COM0_H/F 			H=Hlaf duplex 485(232 no effect)
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_3, GPIO_LEVEL_HIGH);//COM0_DxEN 		H=driver enabled(232&485)
	R_GPIO_PinWrite(GPIO_PORT_3_PIN_4, GPIO_LEVEL_LOW);	//COM0_/RxEN 		H=Receiver disabled(232&485)
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_3, GPIO_LEVEL_LOW);	//COM0_485 /232 H=485
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_7, GPIO_LEVEL_LOW);	//COM0_TE485 		H=120Ohm Terination 485 ON (232 never ON)
	R_GPIO_PinWrite(GPIO_PORT_2_PIN_3, GPIO_LEVEL_HIGH);//RTS0 (232)

	//COM
	R_GPIO_PinWrite(GPIO_PORT_C_PIN_0, GPIO_LEVEL_HIGH);// /RE9
	R_GPIO_PinWrite(GPIO_PORT_C_PIN_1, GPIO_LEVEL_HIGH);// DE9
	R_GPIO_PinWrite(GPIO_PORT_B_PIN_2, GPIO_LEVEL_HIGH);// /EN4RE
	R_GPIO_PinWrite(GPIO_PORT_7_PIN_1, GPIO_LEVEL_HIGH);// /EN5RE
#ifdef deviceSM4_1a	//1.Prototyp andere Pins	
	R_GPIO_PinWrite(GPIO_PORT_8_PIN_1, GPIO_LEVEL_LOW);	// EN2RE = DE/RE Com2
#elif defined(deviceSM4) //2.Prototyp HW-Rev. 1b, 1c
	R_GPIO_PinWrite(GPIO_PORT_5_PIN_3, GPIO_LEVEL_LOW);	// EN2RE = DE/RE Com2
#endif
	//IO
	R_GPIO_PinWrite(GPIO_PORT_4_PIN_5, GPIO_LEVEL_HIGH);// REL = SaS
	R_GPIO_PinWrite(GPIO_PORT_2_PIN_2, GPIO_LEVEL_LOW);	// /ENDL1 DiagLEDs Com0245 enable
	R_GPIO_PinWrite(GPIO_PORT_1_PIN_4, GPIO_LEVEL_HIGH);// DLIGHT
	R_GPIO_PinWrite(GPIO_PORT_7_PIN_2, GPIO_LEVEL_HIGH);// DIAG_Red2 H=LED=ON
	R_GPIO_PinWrite(GPIO_PORT_B_PIN_3, GPIO_LEVEL_HIGH);// Diag_RED1 H=LED=ON
}


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
void InitRevision(void)
{
  /* read pin for hardware revision detection */
  if (R_GPIO_PinRead(CSDS) == GPIO_LEVEL_LOW)
  {
    HardwareRevision = V1C;
  }
  else
  {
    HardwareRevision = V2A;
  }
}

void InitHardware() {					//DM240906 Version, GeraeteID, ...  szDeviceId
	EN_DIAG_LED(tLED_ON);				// LED's initialisieren
	InitRevision();
	// Zweimal probieren, dann aufgeben
	if (!GetId(DEVICE_ID)) {
		printDbgLevel(DebugAlways, "DBG2003 Problem ********************************************** ","GetId(DEVICE_ID)");
		GetId(DEVICE_ID);
	}
	deviceId2Str();
	printDbgLevel(DebugAlways, "DBG2004 device ID",szDeviceId);

	//SH240718 Init ADC, Current, Klima nun vor DispFatInformation(war nach InitMobileF) weil schon mal messen und Ausgang einschalten
	AdcInit();
 	MS8607Init();		// Temp, Feuchtigkeit, Druck
 	if (HardwareRevision > V1C)//
 		setupVoltageMeasuring();
#ifdef UBoutAsOutput//
		InitBmzAnUa();
#else
	#if !defined(deviceSIT_WA) && !defined(deviceSIT_FT)//Webacc Modem an Ausgang	auch als Slave SH251205 auch SIT: wenn vieele SITs gelegentlich neu einspeisen
		// MS240726 ACHTUNG: if (devOperatingMode == opMaster) funktioniert nicht. Keine Ahnung warum.
		//Hier scheint nicht der erwartete Wert aus der Variable gelesen zu werden
		//if(cMyAdr == 1 && (deviceConfig->cDevIf & 0x02)) //SH240718 nur als Master mit Slaves: InitUGISbus muss vorher!
		if(cMyAdr == 1 && sysconpro_config.UGISBusAktiv()) //SH260407 bereinigt
	#endif
			setupCurrentMeasuring();
	//#else: UBout bleiben aus
#endif
	setupClimateMeasuring();
}

void ProcessMeasuring(uint32_t k) {        //DM240907 Messungen durchführen
	value_t value_t_dummy;
	double double_dummy;
	if (k % 100000 == 0) {		//ca. 3 Sek
//		printDbg("§ DBG1042 MainLoop k ","100000");
		readTempPressure(&double_dummy, &double_dummy);
		readHumidity(&value_t_dummy);
	//double_t = getMeanTemp();
	//double_p = getMeanPressure();
	//value_t_h = getMeanHumidity();
	}
}

void ProcessSundries(uint32_t k) {        //DM240907 Sonstiges
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

	if (k % 33333 == 0)					//ca. 1 Sek
	{
//		printDbg("§ DBG1043 MainLoop k ","33333");
		if(get_display() == devNo)ReadTimeRTC();			//SH240415 wenn Kein Display Uhr lesen dass auch korrigiert(alle <30sec)
		ProcessMemLiveState();										//Speicherwerte geaendert(Contrast, LEDzustaende)
		if (HardwareRevision <= V1C) //bei HW 1a...1c nur messen ob vorhanden
			checkSVER();//
		//else CommTxString(COM1, "\tcheckInputVoltages...");//
	}
}

void ProcessCurrentMonitoring(uint32_t k) {       // Leitungsueberwachung
	if (GetSetResetIFStatus(GET_STATUS, IFSTAT_DUMMY) & ERR_LIZENZ)
		return;

#ifndef UBoutAsOutput//#if !defined(BMZ_Protec) && !defined(BMZ_CTec)	//SH240318 bei Protec/C-TEC UBout missbraucht
	if (k % 2 == 0)//jede 2.while(1)
#if !defined(deviceSIT_WA) && !defined(deviceSIT_FT)//Webacc Modem an Ausgang	auch als Slave SH251205 auch SIT: wenn vieele SITs gelegentlich neu einspeisen
		// MS240726 ACHTUNG: if (devOperatingMode == opMaster) funktioniert nicht. Keine Ahnung warum.
		//Hier scheint nicht der erwartete Wert aus der Variable gelesen zu werden
		//if(cMyAdr == 1 && (deviceConfig->cDevIf & 0x02))//nur wenn Master mit Slaves oder Webacc mit Schaltkontakten? TODO
		if(cMyAdr == 1 && sysconpro_config.UGISBusAktiv()) //SH260407 bereinigt
#endif																							//Master im UGIS Bus mit Slaves oder
																										//WEBAccessor Hier wird die Stromversorgung des Modems geprueft
			checkOutputCurrentsAndResetIfNecessary();
//#else: UBout bleiben aus - nicht messen
// UBout Spannung kann bei Version V1C nicht gemessen werden -> alle 2s checkSVER
	if (HardwareRevision > V1C)		checkInputVoltages();
	//else: checkSVER() siehe 5sec-Timer
#endif
}


enum HARDWARE_REVISION GetRevision() {
	return HardwareRevision;
}



