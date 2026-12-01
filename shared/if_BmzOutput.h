/***********************************************************************/
/*                                                                     */
/*  FILE        : if_BmzOutput.h                                       */
/*  DATE        : 19.3.2024                                            */
/*  DESCRIPTION : BMZ-Schnittstelle ausgabe an COM7(ESPA)              */
/*  CPU TYPE    :                                                      */
/*  Created		  : S.Henker        	                                       */
/*  Rev.        :1.0                                                   */
/*  Copyright 2024 SCHRANER GmbH                                       */
/*                                                                     */
/* 		          	                                                     */
/*	                                                                   */
/***********************************************************************/

#ifndef IF_BMZOUTPUT_H_
#define IF_BMZOUTPUT_H_


#include <stdbool.h>
#include <stdlib.h>
#include "init.h"
#ifndef deviceFAT6
#include "measurements/output_current.h"
// Ist Ausgang eingeschaltet?  fuer Protec/C-Tec verfuegbar output_current.c/h
//extern bool is_output1_on;
//extern bool is_output2_on;

// Ausgang 1/2 an/aus  output_current.c/h
//extern void setOutput1(bool is_on);
//extern void setOutput2(bool is_on);

//Tasten vs. Menu BMZ -> Bits in MenuVsButtonFbf SH250325
#define ButtonFBF_AK 	0x01 //-> if_BmzOutput.c
#define MenuBMZ_AK 		0x02 //-> BMZ_... .c
#define ButtonFBF_UE 	0x04 //-> if_BmzOutput.c
#define MenuBMZ_UE 		0x08 //-> BMZ_... .c
#define ButtonFBF_BFS	0x10 //-> if_BmzOutput.c
#define MenuBMZ_BFS		0x20 //-> BMZ_... .c
extern uint8_t MenuVsButton;	//Verriegelung bzw. FBF-Tasten vs. Menu BMZ


//Prototypen
extern void ProcessBmzAnUa(void);// BMZ-Protokoll ausgabe an COM7(ESPA)
extern void InitBmzAnUa(void); // BMZ-Protokoll ausgabe an COM7(ESPA)
extern void SendBmzAnUa(uint8_t *BufferBMZ, uint8_t BufferCnt);//aufgerufen wenn vollstaendiges Datagramm empfangen

#endif


#endif
