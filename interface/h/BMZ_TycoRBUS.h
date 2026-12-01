/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_TycoRBUS.h                                        */
/*  DATE        :23.01.2009                                            */
/*  DESCRIPTION :Auswertung Tyco Protokoll auf RBUS                    */
/*  CPU TYPE    :H8/3052BF u. 2368                                     */
/*  Created     :chr                                                   */
/*  Rev.        :1.0                                                   */
/*  Copyright 2008,2009 SCHRANER GmbH                                  */
/*                                                                     */
/***********************************************************************/


extern void InitBMZ();				// Programmstart Initialisieren
extern void InitBMZInfo();		// Laden der BMZ Informationen nur fuer Anzeige
extern void ProcessBMZ();			// BMZ Daten auswerten

#ifndef _BMZ_TYCORBUS_H_
#define _BMZ_TYCORBUS_H_

#define RTSONSEND   0x10                                                //10 = Sender RS485 anschalten, 00 = RTS aktiv bei RS232
/*#define COM0PARITY  1                                                   //Flag für Überwachung COM0 auf bit-Fehler und Timing*/
#define MaxTastenBuffer 10																							//Speichergroesse Tasten zwischenspeichern wenn Tyco.TBF==1

//------------------------- Protokoll-Konstanten Tyco
                                                                        //Kontrollbyte (OR Sequence#)
#define BOM         0x10                                                //Begin Of Multicast
        //Kontrollbytes (OR Node-Adr)
#define ERR         0x20                                                //Error
#define FLG         0x40                                                //M>S Flags enquiry
#define POL         0x70                                                //M>S Poll
#define F00         0x80                                                //S>M Flag TBF=0, RBF=0 (nothing to transmit ready to receive)
#define F01         0x90                                                //S>M T=0, R=1          (nothing to transmit cannot receive)
#define F10         0xa0                                                //S>M T=1, R=0          (packet  to transmit ready to receive)
#define F11         0xb0                                                //S>M T=1, R=1          (packet  to transmit cannot receive)
#define POK         0xd0                                                //Packet ok
#define BOP         0xe0                                                //M>S Begin Of Packet

//Antworten an BMZ
//AKUSTIK, BMZRESET, SIRENE... siehe auch utils.h
#define INPUTCONF00	0x80
#define INPUTCONF01	0x81
#define VERSIONREPLY 0x82


//------------------------- Struktur Definitionen
struct TFlags
{
	unsigned int TES:1;                                             //Trailing Edge Sirene
  unsigned int TEA:1;                                             //Trailing Edge Akustik
  unsigned int TEB:1;                                             //Trailing Edge BMZ Reset
  unsigned int ECH:1;                                             //Echo-Unterdrückung
  unsigned int TBF:1;                                             //Transmit Buffer Full = packet ready to transmit
  unsigned int RBF:1;                                             //Receive Buffer Full  = cannot receive
  unsigned int TBF2:1;                                            //gesicherte Tasten zu senden wenn TBF wieder frei
  unsigned int TXE:1;                                             //Transmit Error
  unsigned int ADM:1;                                             //ADdress Match
  unsigned int SQL:1;                                             //SeQuence Lost
  unsigned int SQC:4;                                             //SeQuence Count
  unsigned int MCB:2;                                             //Multicast-Byte
};//2Byte

struct TCount
{
  unsigned int TO:4;
  unsigned int TL:6;
  unsigned int TH:6;
};//2Byte

//aus control.h
#include "control.h"
/*
struct statusFlag
{                                                  							    Bit  Access
   unsigned int Flash:1;                                          //  Flash-ROM kaputt
   unsigned int House:1;                                          //  "housekeeping"=ROM-Check etc
   unsigned int SCbusy:1;                                         //  Seriell Annahmestop (wg.RED busy)
   unsigned int SCBMZ:1;                                          //  Seriell Check BMZ (vor SComm!)
   unsigned int SComm:1;                                          //  Übertragungsfehler FBF<=>BMZ
   unsigned int SCfks:1;                                          //  Übertragungsfehler FBF<=>FKS
   unsigned int new:1;                                            // -neuer Alarm => 0= Zwangslösung gehaltene Tasten
   unsigned int SVout:1;                                           // Überwachung SVout aktiv
   unsigned int Loesch:1;                                          // Löschanlage ausgelöst
   unsigned int Sirene:1;                                          // Sirenen abgeschaltet
   unsigned int Kdelay:1;                                          // Tastenverzögerung/Displayfallback
   unsigned int K_BFS:1;                                           // BFS-Key zuvor gedrückt
   unsigned int SDiag:1;                                           // Diagnose Betriebsart
   unsigned int SSync:1;                                            //Resync erforderlich
   unsigned int VCount:2;                                         //  versatile Counter, z.B.@Init      /
};

struct BMZF 																										//  Bit Access BMZ-Flags
{
//unsigned char TO1:1;                                          //  Time-Out COM, wenn sekund.Ansch.
//unsigned char TRY:1;                                          //  Versuch 2.Kanal ausstehend
	unsigned char daten:1;                                        //  eingehende Daten
  unsigned char RBF:1;                                          //  ReceiveBufferFull=Daten auswerten
  unsigned char SRQ:1;                                          //  SendReQuest (1=allow text request)
  unsigned char SBF:1;                                          //  SendBufferFull (Kommando->BMZ)
  unsigned char TBF:1;                                          //  TextBufferFull (TextUpdate anf.)
};
*/
//#define SYSTEMSTOERUNG      	0x05  // E
//#define SYSTEMABSCHALTUNG   	0x06	// F

//------------------------- globale Variablen
extern struct BMZF BmzF;
extern com_t COM_E;																											//SH220110



//------------------------- Funktion Prototypen 
void InitBMZ(void);
void ProcessBMZ(void);
void BMZ_Komm(unsigned char cZeichen);//wenn  Empfang direkt in Interrupt


#endif
