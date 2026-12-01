/*
 *  FILE        : init.h
 *	DATE        : Wed, Sept 12, 2018
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CH.K.
 *
 *SH240229 BMZ_Polon, BMZ_Teletek, BMZ_Kentec vereint zu BMZ_Schraner. Laut PSt sollen alle gleichen Namen bekommen
*/

#ifndef SHARED_INIT_H_
#define SHARED_INIT_H_

#define ProgSize256 // ACHTUNG  Section CDeviceInfo_1 muss richtig gesetzt werden 0xFF2FF00 ==> 192 KByte, 0xFF3FF00 ==> 256 KByte

/*BMZ*/
//#define BMZ_TEST
//#define BMZ_Advanced			// =Hertek Penta mit RedBus-Protokoll(nicht mehr IFAM-IHD) SH251222 nun beide Protokolle(IHD=alternativ)
//#define BMZ_BC600					// LST/MEP BC600
#define BMZ_BOSCH					// Bosch EAPS = FPA/Avenar/UGM
//#define BMZ_CTec					// CTec Cast: BMZ_CTec.c nicht CZ: normalses UGIS-RM
//#define BMZ_CTec_CZ				// CTec Cast: BMZ_CTec.c aber UGIS-RM = SMSR
//#define BMZ_Daitem				// Daitem SNxxx Funk-Brandwarnanlage
//#define BMZ_DC3500				// Detektomat DC3500 + DC3500SE
//#define BMZ_ESPA
//#define BMZ_ESSER         // Esser IQ8/8000
//#define BMZ_FC20					// Siemens FC20xx
//#define BMZ_Flex					// ab Jun25 Flex und Compact
//#define BMZ_Inspire				// BMZ_Inspire.c -> NF300/400/Inspire
//#define BMZ_Integral			// Hekatron Integral neu 240729
//#define BMZ_Kentec				// Kentek taktis mit SchranerInterface
//#define BMZ_NF30xx				// BMZ_Inspire.c -> Notifier NF300/3000
//#define BMZ_NF40xx				// BMZ_Inspire.c -> NF400 vorbereitet - nicht getestet und noch keine Option in SysconPro zum ausw�hlen)
//#define BMZ_NSC 					// NSC Solution F1 / F2
//#define BMZ_Polon					// Polon Alfa 6000 mit SchranerInterface - bisher nur FBF-C fuer SECURITTECH aber nie fertig umgesetzt
//#define BMZ_ProfiSYS			// Schraner ProfiSYS = NSC Slution F1
//#define BMZ_Protec				// Protec Algo-Tec 6500	SH240228
//#define BMZ_AlterRedBus				// Schraner RedBus-Anpassung: BMZ_TycoRedbus.c
//#define BMZ_Schraner      // BMZ_SchranerInterface.c  Anpassung(Polon, Teletek, Kentec, C-TEC, Lites...) - auch moeglich mit BMZ_TycoRedBus = im alten RedBus(BMZ-Adr = RedBus-Adr) Standard: RS485HD
//#define BWZ_Schraner			// Schraner Interface als BWA = nur BF statt FBF Standard: RS232
//#define BMZ_Sigmasys			// D100-Protokoll Siemens Sigmasys
//#define BMZ_Telenot				// Telenot Hifire4000 (Panasonic EBL512)
//#define BMZ_Teletek				// Teletek iRIS4(BWA!) mit SchranerInterface
//#define BMZ_Teletek_Expera =Teletek Simpo mit uralter FW:  nur 95% BMZ_Redbus mit einigen Fehler: bei uns unschaedlich gemacht
//#define BMZ_TycoExpert		 TycoExpert: mit in BMZ_TycoProfile
//#define BMZ_TycoProfile		// Expert/Profile: BMZ_TycoExpert.c und BMZ_TycoRedbus.c und if_BMZ_SchranerInterface.c -> Fremdgeraeteprotokoll und an FBI800 moeglich
//#define BMZ_TycoRBUS			// Tyco RBus nur Austria: FBF-C und SIT
//#define BMZ_UGIS          // neutrale BMZ-Anpassung (ohne Funktion) (BMZ_Schraner.c inkludieren)
//#define BMZ_UTC_2X				// UTC 2X: auch IFAM-IHDlle Msg von Adr1 loeschen,


#define BS_Version 6 //6=mit BT und Lizenzen

/*Optionen*/
//#define NoDebugStart								//SH240104 beim Booten kein/wenig debugausgaben auf COM1
#define NoSummerTest  							// DM211214 Beim Booten kein Summer Test
//#define DEBUG_ANZEIGE								// Ebenenwechsel etc. debuggen
//#define DEBUG_LEVEL_CHECK						// Gibt regelmaessig fuer jedes Debug-Level eine Ausgabe raus
//#define DEBUG_DISPLAY								// Flag zum Display-Ausgaben Debuggen (anmachen und SysonPro-Debug gucken)
//#define VERBOSE_DEBUG_ANZEIGE				// Ausfuehrlichere Debug-Ausgaben fuer Anzeige.
//#define VERBOSE_DEBUG_FT_SET_LED		// Ausgeben, woher FT_Set_LED aufgerufen wird
//#define SysconPro_485 								// DM260212 kann bei Bedarf aktiviert werden zus�tzliche SysconPro Schnittstelle

/*Modul-HW*/
//#define deviceSM4_1a 			//HW-Rev. 1a = 1.Prototyp ohne uUSB bei Modem
#define deviceSM4						//HW-Rev. 1b, 1c = 2.Prototyp, Vorserie mit uUSB bei Modem
//SMSR fuer Avalon - SH26siehe unten UBoutAsOutput


/*T - Folientatstatur*/
//#define deviceFBF_C  			//FBF_C FAT / FBF Oestereich
//#define deviceSIT_FT 			//SIT mit Folientastatur
//#define deviceSIT_WA			//SIT mit Webaccessor-Folie(2LEDs mahr als SIT)
#define deviceFAT_FT 			// reines FAT!
//#define deviceFBF_FT 			// reines FBF-D
//#define deviceFBT_FT      // FAT UND FBF!
//#define deviceBWBT_FT			// FAT UND BF an BWA SH2620609 eigenes Geraet
//#define deviceFBA_FT			// FBA-Frontend
//#define deviceFBF_FT 			// reines FBF-D
//#define deviceNETA			//Netaccessor: SM4 ohne FT aber mit mobileF
//#define deviceNETA				//Netaccessor: SM4 ohne FT aber mit mobileF
//#define deviceESPA				//ESPA-Modul als Geraet (nur als Slave im UGIS/RedBus -> BMZ-Klemme auch ESPA galv. getrennt)
//#define deviceBWA						//SM4-RM an BWA(falls diese Zentrale auch als BMA: NSC, DC3500, ...)

//Test
//#define RTraceSM4Activ	 	// UGISBus Trace auf COM7 		Nur zu Test Zwecken
//#define RTraceSM3Activ	 	// BMZ Protokoll REDBUS Trace auf COM7 Nur zu Test Zwecken


#if ((defined(deviceSIT_WA) || defined(deviceNETA) ) && !defined(BMZ_AlterRedBus) && !defined(BMZ_TycoProfile) ) || defined(SysconPro_485)//SH260421 nicht alter RedBus oder TyProfile (oder EFlex??) weil beide BMZ genutzt
	#define SysconPro485   //DM260212 Zusaetzliche SysconPro Schnittstelle auf der zweiten BMZ Schnittstelle COM2
#endif

//automatische Optionen
//GrafikDisplay SH230622
#if defined(deviceFBF_C) || defined(deviceSIT_FT) || defined(deviceSIT_WA) || defined(deviceFAT_FT) || defined(deviceFBT_FT) || defined(deviceBWBT_FT)
	#define DISPLAY //FT mit Display
	//FAT6 hat separates Display, nur SM4,FBF-D haben kein Display
#endif

//UBout als Relaisausgang, Sprache CZ SH240320 //SH240611 Nur wenn SM4 ohne FT(lat GL nur so verkaufen)
#if (defined(BMZ_Protec) || defined(BMZ_CTec_CZ))
	#if !defined(deviceFAT6) && !defined(deviceFBF_C) && !defined(deviceSIT_FT) && !defined(deviceSIT_WA) && !defined(deviceFBF_FT)&& !defined(deviceFBT_FT) && !defined(deviceFAT_FT)//SH261022 FBF und FBT haben (noch) keine Relais grun. -> wird nochmals separates Geraet
		#define UBoutAsOutput	//"SMSR" Fuer Protec/C-TEC in CZ UBout nicht als RedUB genutzt sondern mit Koppelrelais als Ausgang, ForwardBMZ-Daten
		//=> syscon.c Z170 Modulbezeichnung hinzu//koennte fuer GTW3-Ersatz in CZ oder Webacc-output sein
		//FAT,FBF,FBT,SIT,Webacc haben (noch) nicht diese Relais: wenn aktuell sind ds auch separate Geraete SH261022
	#endif
#endif

/*Fehler*/
#if defined(deviceBWA)
	#if defined(deviceESPA) || defined(deviceFBF_C) || defined(deviceFBA_FT) || defined(deviceFBT_FT)  || defined(device)//das gibts nicht als BWA
		ERFBF_FT)//das gibts nicht als BWA
		ERROR diese BWA-Module gibts nicht:
		*ESPA-Modul=nur als Slave ohne Anpasung:normales fuer BMA/BWA gleich,
		*FBF-C(Austria), FBA(Schweiz): wenn BWA brauchen kein FBF-C?! Wenn doch gibts abgespecktes??
		*FBT->BWBT,
		*FBF-CK:gibts nicht da zu teuer da nur zwei Tasten
		Module egal ob BMA oder BWA:
		*FAT=normalses FAT(aber nicht an BMZ wenn UGIS-System!),
		*SIT/Webacc
	#endif//else: BWBT, SIT und Webacc gleich BMA
#endif
#if defined(deviceESPA) && !defined(BMZ_AlterRedBus) && !defined(BMZ_UGIS)
		ERROR: geht nur als Slave-Modul im UGIS/RedBus
		      ESPA-Ausgabe auch COM0 - bei anderen Zentralen ist diese durch BMZ belegt(denkbar waere noch TycoProfile und Daitem)
#endif
#if defined(deviceESPA) &&( defined(deviceFBF_C) || defined(deviceSIT_FT) || defined(deviceSIT_WA) || defined(deviceFAT_FT)	|| defined(deviceFBT_FT) || defined(deviceBWBT_FT) || defined(deviceFBA_FT) || defined(deviceFBF_FT) )//SH261022
			ERROR: ESPA-Modul gibts nur als SM4 ohne FT! -> ESPA-light an jedem Modul immer moeglich mit Lizenz
			(ESPA ueber COM0 waere theoretisch moeglich wenn als Slave)
#endif
#if defined(deviceNETA) &&( defined(deviceFBF_C) || defined(deviceSIT_FT) || defined(deviceSIT_WA) || defined(deviceFAT_FT)	|| defined(deviceFBT_FT) || defined(deviceBWBT_FT) || defined(deviceFBA_FT) || defined(deviceFBF_FT) )//SH261022
			ERROR: Netaccessor gibts nur als SM4 ohne FT! (Netaccessor = Webacc ohne FT)
#endif

//Nur-Brandwarnanlagen
#if defined(BMZ_Daitem) || defined(BMZ_Teletek_Expera) || defined(BWZ_Schraner) || defined(BMZ_Teletek) || defined(deviceBWBT_FT)
	#define deviceBWA
/*Brandwarnanlagen implementiert:
 * BWZ_Schraner: SchranerInterface; unklar wie Akustik zu behandeln: stumm oder ab/an??
 * Daitem D24H: nur Brandwarn
 * NSC F1/F2: kann auch Brandwarn: Akustik ab nur Akustik stumm. Achtung: kein SM4-RM fuer Austria!! sonst Akustik stumm mit bei Summer ab weil BWA-Funktion
 * IFAM IHD/ICX: Akustik wird ab/tzugeschalten(nix gefunden wie stumm schalten) z.B.: DC3500, Telenot, (Hertek nur wenn "IFAM" konfiguriert - sonst SchranerInterface)
 * Hertek Expera: EOL, mit etlichen Protokoll-Fehlern...
 * Teletek iRIS: (noch) nur Brandwarn mit SchranerInterfaceProtokoll
 *
 * weitere/andere Ger�te: manuell #define deviceBWA
 */
#endif


/*Konfiguration:
 * SM4 redundanzmodul: BMZ, deviceSM4
 * FBF-C: BMZ, deviceSM4, DISPLAY, FBF_C
 * Webacc: BMZ, UNIT_Smartryx,deviceSM4, DIGI_MODEM??? deviceSIT_WA
 */


#endif /* SHARED_INIT_H_ */
