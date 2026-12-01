  /*
 * control.h
 *
 *  Created on: 03.01.2020
 *      Author: DMeyer
 */

#ifndef SHARED_CONTROL_H_
#define SHARED_CONTROL_H_
/*
//------------------------- Struktur Definitionen
#define SIRENE              0x10                                        // Kommando Tasten
#define AKUSTIK             0x20
#define BMZRESET            0x30
#define BMZ_SYNC            0x40                                        // Kommando Softwarezustände
#define BMZCLEAR            0x50
*/
#define ADD                   0x40
#define DEL                   0x60
#define VORALARM							0x00	//SH220819 hinzu: SET_VORALARM=0x40 | RESET_VORALARM=0x60
#define ALARM        		 			0x01	// A
#define STOERUNG      				0x02	// B
#define BFSTEUERUNG						0x03	// C
#define ABSCHALTUNG   				0x04  // D
#define SYSTEMSTOERUNG      	0x05  // E
#define SYSTEMABSCHALTUNG   	0x06	// F
#define FATSTOERUNG      			0x07	// G
#define REVISION							0x09	// I
#define TECHALARM							0x0a	//SH220323 hinzu
//------------------------- Strukturen aus COmmonSOFT.h
struct statusFlag {                                                    /*  Bit  Access                       */
         unsigned int Flash:1;                                          /*  Flash-ROM kaputt                  */
         unsigned int House:1;                                          /*  "housekeeping"=ROM-Check etc      */
         unsigned int SCbusy:1;                                         /*  Seriell Annahmestop (wg.RED busy) */
         unsigned int SCBMZ:1;                                          /*  Seriell Check BMZ (vor SComm!)    */
         unsigned int SComm:1;                                          /*  Übertragungsfehler FBF<=>BMZ      */
         unsigned int SCfks:1;                                          /*  Übertragungsfehler FBF<=>FKS      */
         unsigned int new:1;                                            // -neuer Alarm => 0= Zwangslösung gehaltene Tasten
         unsigned int SVout:1;                                          /*  Überwachung SVout aktiv           */
         unsigned int Loesch:1;                                         /*  Löschanlage ausgelöst             */
         unsigned int Sirene:1;                                         /*  Sirenen abgeschaltet              */
         unsigned int Kdelay:1;                                         /*  Tastenverzögerung/Displayfallback */
         unsigned int K_BFS:1;                                          /*  BFS-Key zuvor gedrückt            */
         unsigned int SDiag:1;                                          /*  Diagnose Betriebsart              */
         unsigned int SSync:1;                                          /*  Resync erforderlich               */
         unsigned int VCount:2;                                         /*  versatile Counter, z.B.@Init      */
              };                                                        /*                                    */

struct BMZF {                                                    /*  Bit Access BMZ-Flags              */
//          unsigned char TO1:1;                                        /*  Time-Out COM, wenn sekund.Ansch. */
//          unsigned char TRY:1;                                        /*  Versuch 2.Kanal ausstehend        */
          unsigned char daten:1;                                        /*  eingehende Daten                  */
          unsigned char RBF:1;                                          /*  ReceiveBufferFull=Daten auswerten */
          unsigned char SRQ:1;                                          /*  SendReQuest (1=allow text request)*/
          unsigned char SBF:1;                                          /*  SendBufferFull (Kommando->BMZ)    */
          unsigned char TBF:1;                                          /*  TextBufferFull (TextUpdate anf.)  */
              };                                                        /*                                    */

//------------------------- globale Variablen
extern struct BMZF BmzF;



#endif /* SHARED_CONTROL_H_ */
