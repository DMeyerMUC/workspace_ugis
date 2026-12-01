/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_Esser800x.h 	                                     */
/*  DATE        :23.01.2008                                            */
/*  DESCRIPTION :Auswertung Esser Schnittstelle Protokoll 2            */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:D.Meyer                                               */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/ 

#include <stdbool.h>

extern bool is_EED_protocol;	  // EED Protokoll active

extern void InitBMZ();			 		// Programmstart Initialisieren
extern void ProcessBMZ();			// BMZ Daten auswerten
extern void InitBMZInfo();

