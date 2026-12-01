/***********************************************************************/
/*                                                                     */
/*  FILE        :history.h  	                                         */
/*  DATE        :Thu, Jan 18, 2007                                     */
/*  DESCRIPTION :history Func Header                                   */
/*  CPU TYPE    :H8/3048BF                                             */
/*  Created			:Ch.K.                                                 */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2007 SCHRANER GmbH                                       */
/***********************************************************************/
#ifndef _HISTORY_H_
#define _HISTORY_H_

#include <stdint.h>
#include "meldungen.h"
#include "anzeige.h"


//-----------------------------------------------------------------------
extern unsigned char HISTORYGO;
//-----------------------------------------------------------------------
extern void OnCheckSecondHistory();
extern void InitHistory(void);
extern void Alarm2His(MELDUNG_T *NewMsg);
extern void AusgabeHistoryTest(void);
extern scroll_t History(scroll_t direction);
extern void StoppHistory(void);
//-----------------------------------------------------------------------



#endif
