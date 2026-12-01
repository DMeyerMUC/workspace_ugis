/*
 * license.c
 *
 *  Created on: 22.12.2025
 *      Author: max.schleifer
 */

#include "license.h"
#include "syscon.h"
#include "utils.h"
#include "strings.h"
#include "anzeige.h"
#include "display.h"

 uint64_t getBitmask(uint8_t bitIndex);


 uint64_t getBitmask(uint8_t bitIndex) {
	return UINT64_C(1) << bitIndex;
}

bool isBitSet(uint64_t bits, permission_bit_t bit) {
	return (bits & getBitmask(bit)) != 0;
}

bool checkLicence(void) {
	char s_lizenzbuffer[200];
	memset(s_lizenzbuffer, 0, sizeof(s_lizenzbuffer));
	if (devRelease < 6)
		return true;

	bool isOK = true;

	uint64_t licenceBits = getLicenceBits();
	if (myDevice == devNo) {
// UGIS-ESPA
#ifdef deviceESPA
		if (!isBitSet(licenceBits, PERM_DEVICE_UGIS_ESPA)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "UGIS-ESPA");

			isOK = false;
		}
#elif defined(UBoutAsOutput)
		if (!isBitSet(licenceBits, PERM_DEVICE_BMZ_INTERFACE)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "BMZ-IF");
		}
#elif defined(deviceNETA)
		if (!isBitSet(licenceBits, PERM_DEVICE_NETACCESSOR)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "NETA");
		}
// UGIS-RM
#else
		if (!isBitSet(licenceBits, PERM_DEVICE_UGIS_RM)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "UGIS-RM");

			isOK = false;
		}
#endif
	}
	// FAT
	if (is_device(devFAT_FT)) {
		// reines FAT
		if (!isBitSet(licenceBits, PERM_DEVICE_FAT)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "FAT");

			isOK = false;
		}
	}
	// FBF
	if (is_device(devFBF_FT)) {
		if (!isBitSet(licenceBits, PERM_DEVICE_FBF)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "FBF");

			isOK = false;
		}
	}
	// FBT
	if (is_device(devFBT_FT)) {
#ifdef deviceFBT_FT
		if (!isBitSet(licenceBits, PERM_DEVICE_FBT)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "FBT-BMZ");

			isOK = false;
		}
#elif defined(deviceBWBT_FT)
		if (!isBitSet(licenceBits, PERM_DEVICE_BFBT)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "FBT-BWA");

			isOK = false;
		}
#endif
	}

	if (is_device(devFBF_C)) {
		if (!isBitSet(licenceBits, PERM_DEVICE_FBF_C)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "FBF-C");

			isOK = false;
		}
	}

	if (is_device(devSIT_FT)) {
		if (!isBitSet(licenceBits, PERM_DEVICE_SIT)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "SIT");

			isOK = false;
		}
	}

	if (is_device(devWA_FT)) {
		if (!isBitSet(licenceBits, PERM_DEVICE_WEBACCESSOR)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "WebAccessor");

			isOK = false;
			}
	}

	permission_bit_t licenceBit = (permission_bit_t)getLicenceBmzBit();
	if (sysconpro_config.BMZSchnittstelleAktiv() && !isBitSet(licenceBits, licenceBit)) {
		if (strlen(s_lizenzbuffer) > 0)
			strcat(s_lizenzbuffer, ", ");
		strcat(s_lizenzbuffer, "BMZ-Anpassung ");
		strncat(s_lizenzbuffer, szAnpassung, 9);

		isOK = false;
	}

	if (sysconpro_config.BluetoothAktiv() && !isBitSet(licenceBits, PERM_DATA_BLUETOOTH)) {
		if (strlen(s_lizenzbuffer) > 0)
			strcat(s_lizenzbuffer, ", ");
		strcat(s_lizenzbuffer, "Bluetooth");

		isOK = false;
	}

// Bei RedBus-Anpassung ist Adresse 1 in UGIS-Bus-Konfiguration auch okay (denn RedBus ist Adresse 0 Master).
// Bei RedBus-Anpassung also einfach jede UGIS-Bus-Konfiguration erlauben
#ifndef BMZ_AlterRedBus
	if (sysconpro_config.UGISBusAktiv()) {
		if (deviceConfig->cUGISAdr == 1 && !isBitSet(licenceBits, PERM_DATA_UGIS_MASTER)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "UGIS-Master");

			isOK = false;
		} else if (deviceConfig->cUGISAdr > 1 && !isBitSet(licenceBits, PERM_DATA_UGIS_TEILNEHMER)) {
			if (strlen(s_lizenzbuffer) > 0)
				strcat(s_lizenzbuffer, ", ");
			strcat(s_lizenzbuffer, "UGIS-Teilnehmer");

			isOK = false;
		}
	}
#endif

	if (sysconpro_config.ExternesProtokollForwardBMZ() && !isBitSet(licenceBits, PERM_DATA_FORWARD_BMZ)) {
		if (strlen(s_lizenzbuffer) > 0)
			strcat(s_lizenzbuffer, ", ");
		strcat(s_lizenzbuffer, "Forward BMZ-Protokoll");

		isOK = false;
	}

	if (sysconpro_config.ExternesProtokollWebAccessor() && !isBitSet(licenceBits, PERM_DATA_MOBILEF)) {
		if (strlen(s_lizenzbuffer) > 0)
			strcat(s_lizenzbuffer, ", ");
		strcat(s_lizenzbuffer, "mobileF");

		isOK = false;
	}

	if (sysconpro_config.ExternesProtokollESPA() && !isBitSet(licenceBits, PERM_DATA_ESPA)) {
		if (strlen(s_lizenzbuffer) > 0)
			strcat(s_lizenzbuffer, ", ");
		strcat(s_lizenzbuffer, "ESPA");

		isOK = false;
	}

	if ((deviceConfig->cDeviceIn1 != 0 || deviceConfig->cDeviceIn2 != 0) && !isBitSet(licenceBits, PERM_CONFIG_IN_1_2)) {
		if (strlen(s_lizenzbuffer) > 0)
			strcat(s_lizenzbuffer, ", ");
		strcat(s_lizenzbuffer, "Nutzung IN1/2");

		isOK = false;
	}

	if (!isOK) {

		int split_index;
		const char *s_lizenz_nicht_ok = get_s_lizenz_nicht_ok(&split_index);
		printDbgLevelFormat(DebugError, "ERR033: %s %s\n", s_lizenz_nicht_ok, s_lizenzbuffer);
		SysEvent2FlashFormat("ERR033: %s %s\n", s_lizenz_nicht_ok, s_lizenzbuffer);

		uint64_t len = strlen(s_lizenz_nicht_ok) + strlen(s_lizenzbuffer) + 1 + 1; 	// + 1 Leerzeichen + 1 Nullterminierung
		if (len > sizeof(s_lizenzbuffer)) {
			GetSetResetIFStatus(SET_STATUS, ERR_LIZENZ);
			return isOK;
		}

		if (myDevice != devNo) {
			special_state(special_generic);
			memmove(s_lizenzbuffer + strlen(s_lizenz_nicht_ok), s_lizenzbuffer, strlen(s_lizenzbuffer));
			memcpy(s_lizenzbuffer, s_lizenz_nicht_ok, strlen(s_lizenz_nicht_ok));
			int line_ctr = 0;
			int i = 0;
			if (split_index < 26) {
				s_lizenzbuffer[split_index - 1] = '\0';
				DispString(line_ctr, (26 - split_index) / 2, s_lizenzbuffer);
				line_ctr++;
				i = split_index;
				s_lizenzbuffer[split_index - 1] = ' ';
			}
			while (i < strlen(s_lizenzbuffer)) {
				DispString(line_ctr, 0, &s_lizenzbuffer[i]);
				i += 26;
				line_ctr++;
			}
		}
		GetSetResetIFStatus(SET_STATUS, ERR_LIZENZ);
	} else {
		printDbgLevel(DebugInternalInfo, "INF033 ", "Lizenz okay");
	}

	return isOK;
}
