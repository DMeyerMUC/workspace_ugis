/*
 *  FILE        : onewire.c
 *	DATE        : 14.02.2021
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: Herlitz
 *
*/


/* includes -----------------------------------------------------------------*/

#include "sm4_pin_config.h"
#include "onewire.h"

#include "seriell.h"

/*++++++++++++++ onewire communication informations ++++++++++++++++++++++++++
 *
  === driven by master
  --- open drain (driven by pull up)
  ... driven by slave

Write "1"
   ====         ------------------------------------
       \       /
        =======
       |<- A ->|<-               B            ->|


Write "0"
   ====                                   ---------
       \                                 /
        =================================
       |<-              C             ->|<- D ->|

Read
   ====         ------------------------------------
       \       /                        /
        ======= ........................
              |<- E ->|<-           F         ->|
                      ^sample

Reset+Presence Pulse
   ==========               ---       --------------
             \             /   \     /
              =============     .....
       |<-G->|<-   H   -> |<- I ->|<-    J    ->|
                                  ^sample

Param Standard[us]    Overdrive[us]
      min typ max     min  typ  max
-------------------------------------
  A     5   6  15     1    1.5  1.85
  B    59  64 N/A     7.5  7.5  N/A
  C    60  60 120     7    7.5  14
  D     8  10 N/A     2.5  2.5  N/A
  E     5   9  12     0.5  0.75 0.85
  F    50  55 N/A     6.75 7    N/A
  G     0   0   0     2.5  2.5  N/A
  H   480 480 640    68    70   80
  I    63  70  78     7.2  8.5  8.8
  J   410 410 N/A    39.5  40   N/A

-----------------------------------------------------------------------------*/


/* private defines ----------------------------------------------------------*/

#define ONEWIRE_RESET_PULSE                   0xF0  // 0x0F ??


/* private variables --------------------------------------------------------*/
volatile bool OneWireXferEnd;
volatile uint8_t OneWireRxValue;


/* private function prototypes ----------------------------------------------*/


/* callback functions -------------------------------------------------------*/

//****************************************************************************
/* @brief : this function is called from the SCI_callback routine
 * @param : byte: received value from the SCI channel
 * @retval: none
******************************************************************************/
void OneWireCallback(uint8_t Byte)
{
	OneWireXferEnd = true;
  OneWireRxValue = Byte;
}



/* private functions --------------------------------------------------------*/


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
onewire_err_t WaitForXferEnd(void)
{
  uint32_t WaitCnt;
  onewire_err_t Error;

  Error = ONEWIRE_NO_ACK;
  //WaitCnt = 100000;
  WaitCnt = 1000000;

  while ((--WaitCnt > 0) && (Error == ONEWIRE_NO_ACK))
  {
    if (OneWireXferEnd)
    {
      Error = ONEWIRE_OK;
    }
  }

  return (Error);
}




//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
onewire_err_t OneWireSendBit(uint8_t TxBit)
{
  uint8_t TxValue;

  if (TxBit == 1)
  {
    TxValue = 0xFF;
  }
  else
  {
    TxValue = 0;
  }

  OneWireXferEnd = false;
  R_SCI_Send(ONEWIRE_SCI_HANDLE, &TxValue, 1);

  return (WaitForXferEnd());
}


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
onewire_err_t OneWireReceiveBit(uint8_t *RxBit)
{
  onewire_err_t Error;
  uint8_t TxValue;

  OneWireRxValue = 0;
  OneWireXferEnd = false;
  TxValue = 0xFF;
  R_SCI_Send(ONEWIRE_SCI_HANDLE, &TxValue, 1);

  Error = WaitForXferEnd();
  *RxBit = OneWireRxValue;
  return (Error);
}


/* public functions ---------------------------------------------------------*/


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
onewire_err_t OneWireInit(void)
{
  // initialization for UART-Port
  InitCom(ONE_WIRE_UART,  br9600,   paNone, db8, sb1);     // UART:  Id-Chip
  return (ONEWIRE_OK);
}


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
onewire_err_t OneWireResetPulse(void)
{
  onewire_err_t Error;
  uint8_t TxValue;
  sci_baud_t baud;

  // set low baud rate for reset pulse
  baud.pclk = 24000000;      // 48 MHz
  baud.rate = 9600;
  R_SCI_Control(ONEWIRE_SCI_HANDLE,SCI_CMD_CHANGE_BAUD,(void *)&baud);

  TxValue = ONEWIRE_RESET_PULSE;
  OneWireXferEnd = false;
  R_SCI_Send(ONEWIRE_SCI_HANDLE, &TxValue, 1);

  Error = WaitForXferEnd();
  if (Error == ONEWIRE_OK)
  {
    R_SCI_Control(ONEWIRE_SCI_HANDLE,SCI_CMD_RX_Q_FLUSH,NULL);

    // set baud rate for read/write
    baud.pclk = 24000000;      // 48 MHz
    baud.rate = 115200;
    R_SCI_Control(ONEWIRE_SCI_HANDLE,SCI_CMD_CHANGE_BAUD,(void *)&baud);
  }
  return (Error);
}


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
onewire_err_t OneWireSendBuf(uint8_t *TxBuf, uint8_t TxLen)
{
  onewire_err_t Error;
  uint8_t i, Bit;

  Error = ONEWIRE_OK;
  i = 0;
  while ((i < TxLen) && (Error == ONEWIRE_OK))
  {
   for (Bit = 0; Bit < 8; Bit++)
    {
      Error |= OneWireSendBit(TxBuf[i] & 0x01);
      TxBuf[i] >>= 1;
    }
    i++;
  }
  return (Error);
}


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: none
******************************************************************************/
onewire_err_t OneWireReceiveBuf(uint8_t *RxBuf, uint8_t RxLen)
{
  onewire_err_t Error;
  uint8_t i, Len, Bit;

  Error = ONEWIRE_OK;
  Len = 0;
  while ((Len < RxLen) && (Error == ONEWIRE_OK))
  {
    RxBuf[Len] = 0;
    for (i = 0; i < 8; i++)
    {
      RxBuf[Len] >>= 1;
      Error = OneWireReceiveBit(&Bit);
      if (Bit == 0xFF)
      {
        RxBuf[Len] |= 0x80;
      }
      else
      {
    	if ((Bit & 0xDE) != 0xC0)
        {
          Error |= ONEWIRE_BIT_ERROR;
        }
      }
    }
    Len++;
  }
  return (Error);
}












