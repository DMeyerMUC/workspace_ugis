/***********************************************************************/
/*                                                                     */
/*  FILE        : memory.h           	                               	 */
/*  DATE        : 22.08.2008                                           */
/*  DESCRIPTION : Pruefen des Flash Speichers auf konsistenz           */
/*  CPU TYPE    : H8/3048BF, H8/5250BF, H8S/2368                       */
/*  Created			: D.Meyer                                              */
/*  Rev.        : 1.0                                            	     */		 
/*  Copyright 2008 SCHRANER GmbH                                       */
/*                                                                     */
/*                                                                     */
/*                                                                     */
/***********************************************************************/ 

extern unsigned char checksumvgl;										// Vergleichs Checksumme

extern void InitMemCheck();			// Vergleichs Checksumme bilden
extern void ProcessMemCheck();	// Speicher pruefen
