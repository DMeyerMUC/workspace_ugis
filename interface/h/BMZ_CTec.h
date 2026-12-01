/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_CTec.h                 	                         */
/*  DATE        :22.03.2024                                            */
/*  DESCRIPTION :Auswertung C-TEC ZFP 			  	                       */
/*  CPU TYPE    :RX63			                                             */
/*  Created			:A.Nassar                                              */
/*  Rev.        :1.0                                             			 */
/*  Copyright 2024 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/
#include<stdint.h>
#include<control.h>
#ifndef _BMZ_CTEC_H_
#define _BMZ_CTEC_H_

//CT und GP von Tasten
#define CTec_AkAb 422
#define CTec_AkAn 432
#define CTec_BfsAb 423
#define CTec_BfsAn 433
#define CTec_BMZr 102



//extern unsigned char ACK21;

extern void InitBMZ();				// Programmstart Initialisieren
extern void InitBMZInfo();		// Laden der BMZ Informationen nur fuer Anzeige
extern void ProcessBMZ();			// BMZ Daten auswerten
extern void CTec_SendFBF(uint16_t CT2CTec);//in if_BmzOutput benoetigt



#endif
