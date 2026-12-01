/***********************************************************************/
/*                                                                     */
/*  FILE        : BU_ESPA.h     	  	                	               */
/*  DATE        : 11.11.2009                                           */
/*  DESCRIPTION : SM3 Slave fuer ESPA auf COM0 oder COM1				       */
/*  CPU TYPE    : H8S/2378F                                            */
/*  Created		 	: D.Meyer                                              */
/*  Rev.        : 1.0                                            			 */		 
/*                                                                     */
/*  Copyright 2009 SCHRANER GmbH                                       */
/*                                                                     */
/*  //Dm100429 Umbenannt in BU_ESPA wegen section DeviceInfo           */
/*                                                                     */
/***********************************************************************/ 
											
extern void InitBMZ();				// Programmstart Initialisieren
extern void InitBMZInfo();		// Laden der Informationen nur fuer Anzeige
extern void ProcessBMZ();			// Drucker bedienen
