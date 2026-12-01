/***********************************************************************/
/*                                                                     */
/*  FILE        : BU_mobileF.h     		                	               */
/*  DATE        : 20.06.2011                                           */
/*  DESCRIPTION : SM3 mobileF Koppelung ueber COM0      				       */
/*                a) Koppelung ueber WUT COM server 58631              */
/*                b) Koppelung ueber GSM modul CT63 Terminal           */
/*  CPU TYPE    : H8S/2378F                                            */
/*  Created		 	: D.Meyer                                              */
/*  Rev.        : 3.0                                            			 */		 
/*                                                                     */
/*  Copyright 2011 SCHRANER GmbH                                       */
/*                                                                     */
/* DM220321 Eigenes Geraet mobileF																		 */
/*                                                                     */
/***********************************************************************/ 

extern void InitBMZ();				// Programmstart Initialisieren
extern void InitBMZInfo();		// Laden der Informationen nur fuer Anzeige
extern void ProcessBMZ();			// Drucker bedienen
