/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_D100.h                                            */
/*  DATE        :11.02.2008                                            */
/*  DESCRIPTION :Auswertung Siemens Schnittstelle SCI                  */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:Ch.K.                                                 */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/
//-----------------------------------------------------------------------
extern void InitBMZ(void);				// Programmstart Initialisieren
extern void InitBMZInfo(void);		// Laden der BMZ Informationen nur fuer Anzeige
extern void ProcessBMZ(void);			// BMZ Daten auswerten
//-----------------------------------------------------------------------
