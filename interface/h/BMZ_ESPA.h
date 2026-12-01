/***********************************************************************/
/*                                                                     */
/*  FILE        : BU_ESPA.h     	  	                	               */
/*  DATE        : 18.04.2023                                           */
/*  DESCRIPTION : BMZ-Anpassung fuer Hekatron ESPA Protokoll  	       */
/*  CPU TYPE    : H8S/2378F                                            */
/*  Created		 	: D.Meyer                                              */
/*  Rev.        : 1.0                                            			 */		 
/*                                                                     */
/*  Copyright 2023 SCHRANER GmbH                                       */
/*                                                                     */
/*  //Dm100429 Umbenannt in BU_ESPA wegen section DeviceInfo           */
/*                                                                     */
/***********************************************************************/ 
											
extern void InitBMZ();				// Programmstart Initialisieren
extern void InitBMZInfo();		// Laden der Informationen nur fuer Anzeige
extern void ProcessBMZ();			// Drucker bedienen
