/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_TycoExpert.h        		                           */
/*  DATE        :23.01.2008                                            */
/*  DESCRIPTION :Auswertung Esser Drucker Schnittstelle                */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:D.Meyer                                               */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/*  DM100309   OnTimerLeitungsstoerungBMZ entfernt da nicht benutzt    */
/*                                                                     */
/***********************************************************************/ 
extern void InitBMZ();				// Programmstart Initialisieren
extern void InitBMZInfo();		// Laden der BMZ Informationen nur fuer Anzeige
extern void ProcessBMZ();			// BMZ Daten auswerten

//--------------------- CAT Def
#define CAT0					0x00     
#define CAT0CLEARING	0x01
#define CAT0RESET			0x02
#define CAT0RESTART		0x03 
#define CAT1          0x04
#define CAT2					0x05
#define CAT3					0x06    
#define CAT3CLEARING	0x07
#define CAT4					0x08    
#define CAT5					0x09
#define CAT6					0x0a
#define CAT7					0x0b
#define CAT8					0x0c
//-----------------------------  
#define ONEBMZ 	0x01  
#define LOZONE  0x02  
#define FILENET 0x03

//--------------------- CAT Def
extern char BMZ_Sprache[];  //wg. Tschechisch - extern abfragbar; "DE" default
