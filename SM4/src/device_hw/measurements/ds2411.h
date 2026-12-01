/*
 *  FILE        : ms8607.h
 *	DATE        : 14.02.2021
 *	DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *	Version		: 1.0
 *	Author		: Herlitz
 *
*/

#ifndef DS2411_H_
#define DS2411_H_


/*+++++++++++++++++++++++++ module configuration ++++++++++++++++++++++++++++*/


/*+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++*/

/* public typedefs ----------------------------------------------------------*/
typedef enum
{
  DS2411_OK = 0,
  DS2411_READ_ERROR,
  DS2411_CRC_ERROR,
  DS2411_TIMEOUT_ERROR,
  DS2411_ONEWIRE_ERROR,
} ds2411_err_t;


/* prototypes for public functions ------------------------------------------*/
bool GetId(uint8_t *id);
ds2411_err_t DS2411Init(void);
ds2411_err_t DS2411ReadId(uint8_t *Id);

uint8_t getCRC(uint8_t *msg, uint8_t num_chars);


#endif /* DS2411_H_ */
