/*
 * dummy_ft.c
 *
 *  Created on: 31.05.2023
 *      Author: Dieter Meyer
 *	Funktionen die nur in der SM4 Hardware benutzt werden
 *   
 */

#include <ctype.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "dummy_ft.h"


void SIT_Input1(uint8_t OnOff) {
}

void SIT_Input2(uint8_t OnOff) {
}

struct ft_states ft = {
	.ContrastValue = 0,
	.is_contrast = false,
	.shall_lampentest_stop = false,							// Soll der Lampentest beendet werden?
	.is_lampentest = false,
	.is_dispfatinformation = false,
//	.leds = {0},													//DM240611 Einfache Loesung von Max wegen
																					//W0520188: Enumerated type mixed with another type	dummy_ft.c	/FAT6/src/device_hw	line 30
};

