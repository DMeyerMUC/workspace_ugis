/*
 *  FILE        : BMZ_test.h
 *	DATE        : Thu, Apr 04, 2019
 *	DESCRIPTION : BMZ
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: V1.02	FAT Projekt
 *	Author			: CK
 *
*/

#ifndef IF_BMZ_TEST_H
#define IF_BMZ_TEST_H

#include "stdint.h"

//Variablen
extern uint8_t cAktMsg;//Testmeldung aktiv

//Prototypen
void SetTestMeldung(unsigned char cTestmodus);
void ClearTestMeldung(unsigned char cTestmodus);


















#endif
