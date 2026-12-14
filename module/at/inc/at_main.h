/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#if !defined(AT_MAIN_H)
#define AT_MAIN_H

/* STANDARD INCLUDES ********************************************************/

/* PROJECT INCLUDES *********************************************************/
#include "at_common.h"

/* MACROS *******************************************************************/
typedef u32 osal_Handle;

#define AT_CMD_SORCE_USB 1
#define AT_CMD_SORCE_ETH 2


#define INVALID_HANDLE  (-1)
#define AT_CMD_BUFFER_SIZE		(2048)

/* TYPES DEFINITIONS ********************************************************/

typedef struct AT_Interface
{
	u16 lAT_CommandPort;
	char AT_CommandBuff[AT_CMD_BUFFER_SIZE];
	osal_Handle AT_Handle ;
}tAT_Interface;

#define AT_CMD_CYCLE_BUFFER_COUNT   (64)

typedef struct 
{
	TX_MUTEX PktQmutex;
	OSAL_SEMAPHORE 	PktQsem;
	void* pkt_data[AT_CMD_CYCLE_BUFFER_COUNT];
    u32 pkt_len[AT_CMD_CYCLE_BUFFER_COUNT];
	u8 	write_idx;
	u8 	read_idx;
	u8	pkt_num;
}PktQueue;


/* EXPORTED FUNCTIONS *******************************************************/
u32	at_recvPushPkt(u8 *a_pktsrc,u32 a_len,int cmdSource);
void at_commandInit();
void SendATCommand(char *atCmdStr);
void AT_CmdCtrlTaskEntry(u32 para);
u32	at_sendPushPkt(u8 *a_pktsrc,u32 a_len);
u32	at_sendPopPkt(u8 *a_pktdest,u32 a_len);
void at_PktQueueInit();



#endif /* AT_MAIN_H */
