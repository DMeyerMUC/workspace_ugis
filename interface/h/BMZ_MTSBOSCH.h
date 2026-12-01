/***********************************************************************/
/*                                                                     */
/*  FILE        :bmz.h                                                 */
/*  DATE        :Tue, Mar 21, 2006                                     */
/*  DESCRIPTION :BMZ-Anpassung f. FBF-Österreich                       */
/*  CPU TYPE    :H8S/2368F                                             */
/*  Created     :chr                                                   */
/*  Rev.        :1.0                                                   */
/*  Copyright 2002, 2006 SCHRANER GmbH                                 */
/*                                                                     */
/***********************************************************************/

#ifndef _BMZ_MTBOSCH_H_
#define _BMZ_MTBOSCH_H_

// #include "seriell.h"

#define FEUER_LZ 0x01  //Feuer
#define RUHE_LZ  0x02  //RESET_AL/ST/AB/BFS
#define ABSCH_LZ 0x03	//Abschaltung
#define STOER_LZ 0x04 //Stoerung
#define SSPER_LZ 0x05 //Systemstoerung
#define SAPER_LZ 0x06	//Systemabschaltung
#define SRUHE_LZ 0x07	//RESET_ST/AB/BFS
#define BFS_LZ   0x08	//FBS
#define REVISION_LZ 0x09	//REVISION
#define REVIRUHE_LZ 0x0a	//RESET_REVISION
// MS220817: Voralarm eingefuegt
#define VORALARM_LZ 0x0b			

extern int AnzByteTel; 
extern char DATEN[];
extern char dummy[]; 
extern unsigned char Schnittstelle;   																	// uez_s1,uez_s2=0,Schnittstelle1=0,up1,frei,up2=0,frei_r=0
extern unsigned char ii,StartCsTel,CsTel,CsAus,dd;    
extern unsigned char mkey01[];                                    // Länge 01: Akustik
                                                                        // Länge 08: Sirenen , Wert
extern unsigned char mkey02[];                                    // 01=ein silence
extern unsigned char mkey03[];                                    // 02=aus zuschalt
extern unsigned char mkey04[];                                    // 03=Toggle
extern unsigned char mkey05[];                                    // Länge 10: BMZ-Rückstellen "FPA-Vers."
extern unsigned char mkey06[];                                    // Länge 10: BMZ-Rückstellen "UGM-Vers." Teil1
extern unsigned char mkey07[];                                    // Länge 01: BMZ-Rückstellen "UGM-Vers." Teil2, eigent ÜE rück


//ext. Prototypen
void InitBMZ(void);//
void ProcessBMZ(void);







#endif
  
