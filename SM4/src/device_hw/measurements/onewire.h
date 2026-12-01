/*
 *  FILE        : ms8607.h
 *	DATE        : 14.02.2021
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: Herlitz
 *
*/

#ifndef ONEWIRE_H_
#define ONEWIRE_H_


/*+++++++++++++++++++++++++ module configuration ++++++++++++++++++++++++++++*/

#define ONE_WIRE_UART                         COM6

/*+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++*/


/* public typedefs ----------------------------------------------------------*/
typedef enum
{
  ONEWIRE_OK        = 0x00,
  ONEWIRE_NO_ACK    = 0x01,
  ONEWIRE_BIT_ERROR = 0x02,
} onewire_err_t;


/* prototypes for public functions ------------------------------------------*/
onewire_err_t OneWireInit(void);
onewire_err_t OneWireResetPulse(void);
onewire_err_t OneWireSendBuf(uint8_t *TxBuf, uint8_t TxLen);
onewire_err_t OneWireReceiveBuf(uint8_t *RxBuf, uint8_t RxLen);


#endif /* ONEWIRE_H_ */
