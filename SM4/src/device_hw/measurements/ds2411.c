/*
 *  FILE        : ds2411.c
 *  DATE        : 14.02.2021
 *  DESCRIPTION : Hardware
 *  CPU TYPE    : RX63NBDDFC
 *  Version	: 1.0
 *  Author	: Herlitz
 *
*/


/* includes -----------------------------------------------------------------*/
#include "sm4_pin_config.h"
#include "onewire.h"
#include "ds2411.h"

#include <stdbool.h>

// TODO:
// checking the CRC for the ID-bytes

// command for the serial number chip DS2411
#define DS2411_CMD_READ_ROM                   0x33
#define DS2411_CMD_SEARCH_ROM                 0xF0  // not implemented yet
#define DS2411_CMD_SKIP_ROM                   0x3C  // not implemented yet


uint8_t crc_table[] =
	{
		0, 94, 188, 226, 97, 63, 221, 131, 194, 156, 126, 32, 163, 253, 31, 65,
		157, 195, 33, 127, 252, 162, 64, 30, 95, 1, 227, 189, 62, 96, 130, 220,
		35, 125, 159, 193, 66, 28, 254, 160, 225, 191, 93, 3, 128, 222, 60, 98,
		190, 224, 2, 92, 223, 129, 99, 61, 124, 34, 192, 158, 29, 67, 161, 255,
		70, 24, 250, 164, 39, 121, 155, 197, 132, 218, 56, 102, 229, 187, 89, 7,
		219, 133, 103, 57, 186, 228, 6, 88, 25, 71, 165, 251, 120, 38, 196, 154,
		101, 59, 217, 135, 4, 90, 184, 230, 167, 249, 27, 69, 198, 152, 122, 36,
		248, 166, 68, 26, 153, 199, 37, 123, 58, 100, 134, 216, 91, 5, 231, 185,
		140, 210, 48, 110, 237, 179, 81, 15, 78, 16, 242, 172, 47, 113, 147, 205,
		17, 79, 173, 243, 112, 46, 204, 146, 211, 141, 111, 49, 178, 236, 14, 80,
		175, 241, 19, 77, 206, 144, 114, 44, 109, 51, 209, 143, 12, 82, 176, 238,
		50, 108, 142, 208, 83, 13, 239, 177, 240, 174, 76, 18, 145, 207, 45, 115,
		202, 148, 118, 40, 171, 245, 23, 73, 8, 86, 180, 234, 105, 55, 213, 139,
		87, 9, 235, 181, 54, 104, 138, 212, 149, 203, 41, 119, 244, 170, 72, 22,
		233, 183, 85, 11, 136, 214, 52, 106, 43, 117, 151, 201, 74, 20, 246, 168,
		116, 42, 200, 150, 21, 75, 169, 247, 182, 232, 10, 84, 215, 137, 107, 53
	};


bool GetId(uint8_t *id) {
	if (DS2411Init() != DS2411_OK)
		return false;
	if (DS2411ReadId(id) != DS2411_OK)
		return false;

	return true;

}


//****************************************************************************
/* @brief :
 * @param : none
 * @retval: NO error
******************************************************************************/
ds2411_err_t DS2411Init(void)
{
  OneWireInit();

  return (DS2411_OK);
}


//****************************************************************************
/* @brief : reads the DS2411 ID-chip
 * @param : *Id = pointer where the ID is stored
 * @retval: NO error or onewire error
 * DM230821 6 Byte data   Byte 7 is CRC
******************************************************************************/
ds2411_err_t DS2411ReadId(uint8_t *id_without_crc)
{
	uint8_t Id[8];
  ds2411_err_t Ret;
  onewire_err_t Error;
  uint8_t Buf[1];

  // start with reset pulse
  Error = OneWireResetPulse();

  if (Error == ONEWIRE_OK)
  {
  	// send command for read ROM
    Buf[0] = DS2411_CMD_READ_ROM;
    Error = OneWireSendBuf(Buf, 1);
    if (Error == ONEWIRE_OK)
    {
    	// receive 8 bytes ID
      Error = OneWireReceiveBuf(Id, 8);
    }
  }
  if (Error == ONEWIRE_OK) {
    if (getCRC(Id, 7) == Id[7]) {
    	Ret = DS2411_OK;
    	for (uint8_t i = 0; i < 7; i++) {
    		id_without_crc[i] = Id[i];
    	}
    } else
    	Ret = DS2411_CRC_ERROR;
  } else
    Ret = DS2411_ONEWIRE_ERROR;

  return (Ret);
}

uint8_t getCRC(uint8_t *msg, uint8_t num_chars) {
	uint8_t crc = 0;
	for (uint8_t i = 0; i < num_chars; i++) {
		crc = crc_table[crc ^ msg[i]];
	}
	return crc;
}










