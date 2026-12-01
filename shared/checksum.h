/*
 * crc.h
 *
 *  Created on: 17.05.2024
 *      Author: max.schleifer
 */

#ifndef SHARED_CHECKSUM_H_
#define SHARED_CRC_H_

#include <stdint.h>


// z.B. fuer mobileF-Konfig-Checksumme
extern uint16_t GetIBM_CRC16(uint8_t my_Buffer[], uint32_t bufStart,  uint32_t bufEnd);

// z.B. fuer Notifier TPP Halb-Duplex-Modus
extern int get_CRC16_MODEM(uint8_t *data, int num);


// z.B. fuer Detectomat 3500
extern uint16_t get_CRC16_CCIT(unsigned char *data, uint16_t len, uint16_t start_value);

// z.B. fuer ESPA und encryptVigiere. VerXORt alle Daten bis \0
extern uint8_t get_XOR_Checksum(unsigned char *data);

#endif /* SHARED_CHECKSUM_H_ */
