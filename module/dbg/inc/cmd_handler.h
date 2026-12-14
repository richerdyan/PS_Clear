#ifndef CMD_HANDLER_H
#define CMD_HANDLER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "xil_types.h"
#define CMD_MAX_TRANSFER_SIZE   64

#define RXCMD					1
#define RXDATA					2
#define TXDATA					3
#define TXDATA_PRE              4

#define XEMACPS_FSBL_MAGIC_CODE 0x414D4558
#define XEMACPS_PC_MAGIC_CODE 0x58454D41

typedef struct
{
	unsigned int magic;
	unsigned char type;
	unsigned short op;
	unsigned short length;
	unsigned int crc;
} XEmac_PktHdr_t;


extern u8 CmdTxBuffer[CMD_MAX_TRANSFER_SIZE + 1];
//void CommandHandle(u8* Buffer, u32 BufferLen);
void DevStart(void);
void DevStop(void);
void CmdReplyTx(const char *reply);
int DataTx(u8 *BufferPtr, u32 BufferLen, u32 seq, u8 more);
void CmdRxComplete(u8* Buffer, u32 BufferLen);
void DataTxComplete(u32 BytesTxed);
unsigned int DataRxComplete(u8* Buffer, u32 BufferLen);

void XEmacPs_HandleRecdCmdPacket(u8* Data, u32 Length);

#ifdef __cplusplus
}
#endif

#endif // CMD_HANDLER_H
