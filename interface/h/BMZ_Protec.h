/***********************************************************************/
/*                                                                     */
/*  FILE        :BMZ_Protec.h                                          */
/*  DATE        :05.10.2017                                            */
/*  DESCRIPTION :Avalon / Protec                                       */
/*  CPU TYPE    :H8/3052BF                                             */
/*  Created			:Ch.K.                                                 */
/*  Rev.        :1.0                                             			 */		 
/*  Copyright 2017 SCHRANER GmbH                                       */
/*                                                                     */
/***********************************************************************/

#define MAXREPEAT 5	//max Anzahl Datagramm erfolglos senden
#define BUFFERSIZE 200	//Max 164Zeichen moeglich?

extern unsigned char ACK21;

struct AnalyseProtec     //603Byte
	{
		char set;				 		// set , reset
		char event[4];
		char panel[4];
		char loop[3]; 
		char adress[4];
		char zone[6];
		char tilde;
		unsigned char td_01[16];
		unsigned char td_02[16];
		unsigned char td_03[16];
		unsigned char td_04[16];
		unsigned char td_05[16];
		unsigned char td_06[16];
		unsigned char td_07[16];
		unsigned char td_08[16];
		unsigned char td_09[16];
		unsigned char td_10[16];
		char timeascii[9];
		
		char tchar[4];
		int Inttchar;
		unsigned char text[255];
		char textascii[128];		
		char csum[4];	 
		unsigned char csumchar;		
		//char time[17];
	}; 								

typedef enum
{
	SOFF = 0,
	SON  = 1,
	SAKT = 2//SH191024 hinzu
} ProtZus_t;
typedef enum//SH240301 Sendebuffer Sendetstus .used
{
	P_FREE	= 0,
	P_TOSEND= 1,
	P_ACTIV	= 2
}SendState_t;
typedef enum//SH240301 Platz im Sendebuffer SendBuffer[]
{
	P_SILENCE	= 0,
	P_RTOFF		= 1,
	P_RTTEST	= 2,
	P_SOUNDER	= 3,
	P_BFS			= 4
}Send_t;


typedef struct
{
	SendState_t used;	//bisher .pr
	unsigned char datagr[24];	//bisher .t1
	unsigned char RepeatCount; //hinzu
} tel_t;//->Sendbuffer


extern void InitBMZ(void);							// Programmstart Initialisieren
extern void InitBMZInfo(void);					// Laden der BMZ Informationen nur fuer Anzeige
extern void ProcessBMZ(void);						// BMZ Daten auswerten
extern void InitBMZ_Protec(void);
extern void SendSilence(void);
//void SendUeE(ProtZus_t z);	//SH230302 raus
extern void SendRTfire(ProtZus_t z);	//SH230302 nach mail vom 1.3. wieder aktuell
extern void SendSounder(ProtZus_t z);
extern void SendBrandfall(ProtZus_t z);




