/*  FILE        :if_BMZ_IHD_ICX.h                                      */
/*  DATE        :10.12.2025                                            */
/*  DESCRIPTION :Auswertung IFAM IHD und ICX (ehem. DC3500.c)          */
/*  CPU TYPE    :RX63N                                                 */
/*  Created			:S.Henker                                              */
/*  Rev.        :1.0                                             			 */
/*  Copyright 2025 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/

#ifndef _IF_BMZ_IHD_ICX_H_
#define _IF_BMZ_IHD_ICX_H_

#include "seriell.h"
/*
typedef enum {
	PROT_UNKNOWN = 1 << 0,//0x01 noch unsicher ob IHD oder ICX
	ICX          = 1 << 1,//0x02 sicher ICX
	IHD          = 1 << 2,//0x04 sicher IHD
	FIRSTSTART   = 1 << 3,//0x08 erstes datagramm: VERSIONSANTWORT
	NEXTFBFBMZ   = 1 << 4 //0x10 gesetzt bei CMD=13FF = folgende FBF-Fkt. von Menu ausgefuehrt
}det_flags_t;
*/
typedef enum {
	PROT_UNKNOWN = 0x01,//1 << 0,//0x01 noch unsicher ob IHD oder ICX
	ICX          = 0x02,//0x02 sicher ICX
	IHD          = 0x04,//0x04 sicher IHD
	FIRSTSTART   = 0x08,//0x08 erstes datagramm: VERSIONSANTWORT
	NEXTFBFBMZ   = 0x10, //0x10 gesetzt bei CMD=13FF = folgende FBF-Fkt. von Menu ausgefuehrt
}det_flags_t;

extern det_flags_t DetFlag;//IHD/ICX Status
extern com_t COM_BMZ;


extern void InitBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c
extern void ProcessBMZ_IHD_ICX(void);//BMZ_Detect_dc3500.c







#endif
