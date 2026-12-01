/*
 *  FILE        : BMZ_Interface.h
 *	DATE        : Thu, Apr 04, 2019
 *	DESCRIPTION : BMZ
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: V1.02	FAT Projekt
 *	Author			: DM
 *
 *	ACHTUNG  ACHTUNG  ACHTUNG  ACHTUNG  ACHTUNG  ACHTUNG  ACHTUNG  ACHTUNG  ACHTUNG  ACHTUNG  
 *	ACHTUNG  Dies ist die Zentrale Interface Datei und gehoert in den Ordner interfrace 
 *
*/

// shared
#include "init.h"
#include "seriell.h" //DM220519 sonst com_t is undefined

extern com_t COM_BMZ;//in jew. BMZ-Anpassung SH220124

extern void InitBMZInfo();
extern void InitBMZ(void);                                                     //selbsterkärend
extern void ProcessBMZ(void);
