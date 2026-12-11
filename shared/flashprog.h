/*
 *  FILE        : flashprog.h
 *	DATE        : Wed, Seo 19, 2018
 *	DESCRIPTION : flash
 *  CPU TYPE    : RX63NBDDFC
 *	Version			: 1.0
 *	Author			: CK
 *
*/

#include <r_flash_rx_if.h>

#ifndef DEVICE_HW_FLASHPROG_H_
#define DEVICE_HW_FLASHPROG_H_

typedef enum						// FLASH ROM Block Address for Reading
{
FLASH_RCF_BLOCK_0       = 0xFFFFF000,    //		4KB
FLASH_RCF_BLOCK_1       = 0xFFFFE000,    //		4KB
FLASH_RCF_BLOCK_2       = 0xFFFFD000,    //		4KB
FLASH_RCF_BLOCK_3       = 0xFFFFC000,    //		4KB
FLASH_RCF_BLOCK_4       = 0xFFFFB000,    //		4KB
FLASH_RCF_BLOCK_5       = 0xFFFFA000,    //		4KB
FLASH_RCF_BLOCK_6       = 0xFFFF9000,    //		4KB
FLASH_RCF_BLOCK_7       = 0xFFFF8000,    //		4KB
FLASH_RCF_BLOCK_8       = 0xFFFF4000,    //		16KB
FLASH_RCF_BLOCK_9       = 0xFFFF0000,    //		16KB
FLASH_RCF_BLOCK_10      = 0xFFFEC000,    //		16KB
FLASH_RCF_BLOCK_11      = 0xFFFE8000,    //		16KB
FLASH_RCF_BLOCK_12      = 0xFFFE4000,    //		16KB
FLASH_RCF_BLOCK_13      = 0xFFFE0000,    //		16KB
FLASH_RCF_BLOCK_14      = 0xFFFDC000,    //		16KB
FLASH_RCF_BLOCK_15      = 0xFFFD8000,    //		16KB
FLASH_RCF_BLOCK_16      = 0xFFFD4000,    //		16KB
FLASH_RCF_BLOCK_17      = 0xFFFD0000,    //		16KB
FLASH_RCF_BLOCK_18      = 0xFFFCC000,    //		16KB
FLASH_RCF_BLOCK_19      = 0xFFFC8000,    //		16KB
FLASH_RCF_BLOCK_20      = 0xFFFC4000,    //		16KB
FLASH_RCF_BLOCK_21      = 0xFFFC0000,    //		16KB
FLASH_RCF_BLOCK_22      = 0xFFFBC000,    //		16KB
FLASH_RCF_BLOCK_23      = 0xFFFB8000,    //		16KB
FLASH_RCF_BLOCK_24      = 0xFFFB4000,    //		16KB
FLASH_RCF_BLOCK_25      = 0xFFFB0000,    //		16KB
FLASH_RCF_BLOCK_26      = 0xFFFAC000,    //		16KB
FLASH_RCF_BLOCK_27      = 0xFFFA8000,    //		16KB
FLASH_RCF_BLOCK_28      = 0xFFFA4000,    //		16KB
FLASH_RCF_BLOCK_29      = 0xFFFA0000,    //		16KB
FLASH_RCF_BLOCK_30      = 0xFFF9C000,    //		16KB
FLASH_RCF_BLOCK_31      = 0xFFF98000,    //		16KB
FLASH_RCF_BLOCK_32      = 0xFFF94000,    //		16KB
FLASH_RCF_BLOCK_33      = 0xFFF90000,    //		16KB
FLASH_RCF_BLOCK_34      = 0xFFF8C000,    //		16KB
FLASH_RCF_BLOCK_35      = 0xFFF88000,    //		16KB
FLASH_RCF_BLOCK_36      = 0xFFF84000,    //		16KB
FLASH_RCF_BLOCK_37      = 0xFFF80000,    //		16KB
FLASH_RCF_BLOCK_38      = 0xFFF78000,    //		32KB
FLASH_RCF_BLOCK_39      = 0xFFF70000,    //		32KB
FLASH_RCF_BLOCK_40      = 0xFFF68000,    //		32KB
FLASH_RCF_BLOCK_41      = 0xFFF60000,    //		32KB
FLASH_RCF_BLOCK_42      = 0xFFF58000,    //		32KB
FLASH_RCF_BLOCK_43      = 0xFFF50000,    //		32KB
FLASH_RCF_BLOCK_44      = 0xFFF48000,    //		32KB
FLASH_RCF_BLOCK_45      = 0xFFF40000,    //		32KB
FLASH_RCF_BLOCK_46      = 0xFFF38000,    //		32KB
FLASH_RCF_BLOCK_47      = 0xFFF30000,    //		32KB
FLASH_RCF_BLOCK_48      = 0xFFF28000,    //		32KB
FLASH_RCF_BLOCK_49      = 0xFFF20000,    //		32KB
FLASH_RCF_BLOCK_50      = 0xFFF18000,    //		32KB
FLASH_RCF_BLOCK_51      = 0xFFF10000,    //		32KB
FLASH_RCF_BLOCK_52      = 0xFFF08000,    //		32KB
FLASH_RCF_BLOCK_53      = 0xFFF00000,    //		32KB	1 MB µC	jezt FAT
FLASH_RCF_BLOCK_54      = 0xFFEF0000,    //		64KB
FLASH_RCF_BLOCK_55      = 0xFFEE0000,    //		64KB
FLASH_RCF_BLOCK_56      = 0xFFED0000,    //		64KB
FLASH_RCF_BLOCK_57      = 0xFFEC0000,    //		64KB
FLASH_RCF_BLOCK_58      = 0xFFEB0000,    //		64KB
FLASH_RCF_BLOCK_59      = 0xFFEA0000,    //		64KB
FLASH_RCF_BLOCK_60      = 0xFFE90000,    //		64KB
FLASH_RCF_BLOCK_61 			= 0xFFE80000,    //		64kB	1.5 MB µC
FLASH_RCF_BLOCK_62      = 0xFFE70000,    //		64KB
FLASH_RCF_BLOCK_63      = 0xFFE60000,    //		64KB
FLASH_RCF_BLOCK_64      = 0xFFE50000,    //		64KB
FLASH_RCF_BLOCK_65      = 0xFFE40000,    //		64KB
FLASH_RCF_BLOCK_66      = 0xFFE30000,    //		64KB
FLASH_RCF_BLOCK_67      = 0xFFE20000,    //		64KB
FLASH_RCF_BLOCK_68      = 0xFFE10000,    //		64KB
FLASH_RCF_BLOCK_69      = 0xFFE00000		 //		64kB	2 MB µC
} flash_block_read_address_t;

/*
Section DeviceConfig ==> eigenes Gerät  2048 Bytes
		FLASH_DF_BLOCK_0  - FLASH_DF_BLOCK_3 	==> 0x00100000 - 0x0010007F ==> 4 * 32 byte ==> 128 byte ==> Config Data
		FLASH_DF_BLOCK_4  - FLASH_DF_BLOCK_7 	==> 0x00100080 - 0x001000FF ==> 4 * 32 byte ==> 128 byte ==> Kundentext
		FLASH_DF_BLOCK_8  - FLASH_DF_BLOCK_15	==> 0x00100100 - 0x001001FF ==> 8 * 32 byte ==> 256 byte ==> LZ Kodierung

		FLASH_DF_BLOCK_44 - FLASH_DF_BLOCK_63	==> 0x00100580 - 0x001007FF ==> 20 * 32 byte ==> 640 byte ==> Bereichsdefinition

		Espa 00103000
    FLASH_DF_BLOCK_384 -  FLASH_DF_BLOCK_639 ==> 0x00103000 - 0x00104FFF  ==>  128 * 32 byte ==> 4096 Byte ==>  Espa Definition

		mobileF 00105000
    FLASH_DF_BLOCK_640 -  FLASH_DF_BLOCK_703 ==> 0x00105000 - 0x001057EF  ==>  64 * 32 byte ==> 2048 Byte ==>  mobileF Definition

		Datei FAT6_ROM.docx
*/
																							 	// 2048 Bytes
#define START_selfConfig 		FLASH_DF_BLOCK_0   	// 0x00100000 Konfigurations Daten
#define START_selfRText  		FLASH_DF_BLOCK_4   	// 0x00100080 Ruheanzeige
#define START_selfPrjInfo		FLASH_DF_BLOCK_8   	// 0x00100100 Projekt_Name Dateiname unter dem das Projekt gespeichert ist
#define START_LIVESTATE			FLASH_DF_BLOCK_12		// 0x00100180 gesicherte Variablen, LED-Zustaende, Contrast... DM240228 START_LIVESTATE
#define START_selfLZ	   		FLASH_DF_BLOCK_16  	// 0x00100200 LZ Kodierung für Bosch Anpassungen
#define OUTPUT_START_MARKER_ADDRESS FLASH_DF_BLOCK_24 // 0x00100300 - 0x0010031F, 32 Bytes, eigener Loeschblock fuer Ausgangsmarker
#define START_selfProgData	FLASH_DF_BLOCK_40  	// 0x00100500 Programm Daten siehe progData_t Definition
#define START_selfBereiche	FLASH_DF_BLOCK_44  	// 0x00100580 Definition Anzeigebereiche
#define START_selfLicence		FLASH_DF_BLOCK_64		// 0x00100800 Lizenz Schluessel
#define START_selfBlueData	FLASH_DF_BLOCK_72		// 0x00100900 Bluetooth User
#define START_selfMobilef   FLASH_DF_BLOCK_128  // 0x00101000 mobileF  Definitionen
#define START_selfEspa		  FLASH_DF_BLOCK_384  // 0x00103000 Espa  Definitionen
#define START_selfSysEvents FLASH_DF_BLOCK_960  // 0x00107800 - 0x00107FFF    System Events  sysMsgInfoRec_t  DM250825

#ifdef ProgSize256
	#define START_FATTEXT 			FLASH_RCF_BLOCK_45	// 0xFFF40000, DM240216 256 KByte Programmspeicher 16 Byte Definition
	#define START_FlashText			FLASH_CF_BLOCK_45  	// 0x00F40000, 256 KByte Programmspeicher
	#define END_FlashText				FLASH_CF_BLOCK_23  	// 0x00FB8000, 480 KByte für Texte
	#define START_FirmwareCpy		FLASH_RCF_BLOCK_23	// 0xFFFB8000, Lesen Start des Temporaeren Firmware Speichers
	#define WRITE_FirmwareCpy		FLASH_CF_BLOCK_23   // 0x00FB8000, Schreiben Start des Temporaeren Firmware Speichers
#else
	#define START_FATTEXT 			FLASH_RCF_BLOCK_47	// 0xFFF30000, 192 KByte Programmspeicher
	#define START_FlashText			FLASH_CF_BLOCK_47 	// 0x00F30000, 192 KByte
	#define END_FlashText				FLASH_CF_BLOCK_19  	// 0x00FC8000, 608 KByte für Texte
	#define START_FirmwareCpy		FLASH_RCF_BLOCK_19	// 0xFFFC8000, Lesen Start des Temporaeren Firmware Speichers
	#define WRITE_FirmwareCpy		FLASH_CF_BLOCK_19   // 0x00FC8000, Schreiben Start des Temporaeren Firmware Speichers
#endif

#define START_TEXT	  			START_FATTEXT + 0x10 	// 0xFFF30010, Ab hier die Texte
/*
// Dummy B
#define START_BselfConfig   FLASH_DF_BLOCK_64   // Konfigurations Daten
#define START_BselfRText    FLASH_DF_BLOCK_68   // Ruheanzeige
#define START_BselfLZ	      FLASH_DF_BLOCK_72   // LZ Kodierung für Bosch Anpassungen
#define START_BselfBereiche	FLASH_DF_BLOCK_108  // Definition Anzeigebereiche
#define START_BselfMobilef  FLASH_DF_BLOCK_704   //mobileF  Definitionen

// Dummy C
#define START_CselfConfig 	FLASH_DF_BLOCK_128   // Konfigurations Daten
#define START_CselfRText  	FLASH_DF_BLOCK_132   // Ruheanzeige
#define START_CselfLZ	    	FLASH_DF_BLOCK_136   // LZ Kodierung für Bosch Anpassungen
#define START_CselfBereiche	FLASH_DF_BLOCK_172   // Definition Anzeigebereiche
#define START_CselfMobilef  FLASH_DF_BLOCK_768   //mobileF  Definitionen
*/
#define START_ESPA    START_selfEspa
#define START_ESPAIDX START_ESPA + 0xDE


typedef enum						// FLASH ROM Block Address for Reading
{
	HeaderA_Master				= FLASH_DF_BLOCK_0,
	HeaderA_Kopie					= FLASH_DF_BLOCK_192,
	Header_Size						= 2048,
	COPY_SUCCESS					= 0,
	COPY_ERROR						= 1
} fat_header_t;

typedef enum						// FLASH Result
{
	myFLASH_SUCCESS,
	myFLASH_ERROR
} myFlash_res_t;

//extern void FlashDataExample(void);  DM230117 obsolete
// extern void FlashRomExample(void);  DM230117 obsolete
void R_FlashFirmwareCopy(void);
void R_Firmware_Open(void);
void R_FirmwareInit(void);
//void ReadBlock3031(void);   DM230117 obsolete
//extern void Read_DF(void);	DM230117 obsolete
extern void Init_DataFlash_Read(void);
extern bool ReadOutputStartMarkers(uint8_t *markers);
extern bool WriteOutputStartMarkers(uint8_t markers);
//extern void flashRText(uint32_t flashAdr, uint8_t dataKTxt[]);
//extern void flashLZ(uint32_t flashAdr, uint8_t dataLZ[]);
//extern void flashBereiche(uint32_t flashAdr, uint8_t dataBereich[]);
//extern void flashMobilef(uint8_t devNumber, uint16_t offset, uint8_t dataBereich[]);
//extern void flashEspa(uint8_t devNumber, uint16_t offset, uint8_t dataBereich[]);
extern myFlash_res_t flash128Byte(uint32_t Ziel, uint8_t flashData[]);
extern void InitMemLiveState(void);//bei boot pruefen ob Werte gueltig -> Werte aus Speicher ruecksichern oder Standard herstellen
extern void InitFbfFlashState(void);
extern void ProcessMemLiveState(void);//Zyklisch prüfen ob reale Werte anders als in Speicher SH230405

//void OpenDF(void);	DM230117 obsolete
// fat_header_t CopyHeader(fat_header_t Ziel, fat_header_t Quelle);  DM230117 obsolete
#endif /* DEVICE_HW_FLASHPROG_H_ */
