/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _PRINT_TASK_H_
#define _PRINT_TASK_H_

#include "data_type_def.h"

#define     PRINT_TO_USB_MSG_COUNT                          (128)
#define     PRINT_TO_USB_MSG_HEADER_SIZE                    (4)
#define     TOTAL_PRINT_TO_USB_MSGQ_BUFF_SIZE               (PRINT_TO_USB_MSG_HEADER_SIZE * PRINT_TO_USB_MSG_COUNT)
#define     LOG_MSGQ_BUFF_SIZE                              (64*1024)

#define     PRINT_TO_USB_BLOCK_SIZE                         (5120)//(10240)
#define     PRINT_LOG_HDR_SIZE                              (4)
#define     PRINT_TO_USB_BUFF_SIZE                         (PRINT_TO_USB_BLOCK_SIZE - PRINT_LOG_HDR_SIZE)

#define     TOTAL_PRINT_TO_USB_BLOCK_BUFF_SIZE              (PRINT_TO_USB_MSG_COUNT * PRINT_TO_USB_BLOCK_SIZE)

#define LOG_TO_USB_BUFF_FREE_EVENT                   (0x01)


extern TX_EVENT_FLAGS_GROUP    prinToUsbBuffFree_eventFlag;
extern  OSAL_QUEUE              printToUsbMsgQ;


void    printTaskEntry(ul32 taskInPara);

u32 log_getPrintTrace(u8 *pLogBuffer,u32 bufferLen,u8* pLevel);
u32 log_getPrintTraceNoPending(u8 *pLogBuffer,u32 bufferLen,u32 *pendingCount);

void *printBufferMalloc(UINT size);
void printBufferFree(void *blkPtr);

void    printLogToUsbTaskEntry(ul32 taskInPara);
void printLogToUsbInit();
void    logMsgTaskEntry(ul32 taskInPara);
u32 log_getDspTrace(u8 *pLogBuffer,u32 bufferLen);

void dspLogRingQueueInit();

#endif
