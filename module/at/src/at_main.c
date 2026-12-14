/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/* STANDARD INCLUDES ********************************************************/
#include <stdio.h>
#include <string.h>
#include "at_main.h"
#include "at_common.h"
#include "ps_sw_config.h"
#include "msg.h"
#include "psinterface.h"
/* MACROS *******************************************************************/

#undef  THIS_MODULE
#define THIS_MODULE           MODULE_AT

u32 gulAtEchoEnable = 1;

#define NUMBER_OF_SUPPORTED_AT_INTERFACES 1

static tAT_Interface atInterface[NUMBER_OF_SUPPORTED_AT_INTERFACES];

OSAL_TASK   atCmdListenerTask;
u8 gucAtCmdListenStack[NUMBER_OF_SUPPORTED_AT_INTERFACES][AT_CMD_LISTEN_STACK_SIZE];
PktQueue gstAtPktRecvQueue;
PktQueue gstAtPktSendQueue;

int glastAtCmdChannel = AT_CMD_SORCE_ETH;

/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    

*  Description:
*          
*****************************************************************************/

void at_PktQueueInit()
{
    u8 index = 0;
    void *ptrMem = NULL;
    
    osalMutexCreate(&gstAtPktRecvQueue.PktQmutex,"atCmdMutexRecv");
    osalSemCreate(&gstAtPktRecvQueue.PktQsem,"atCmdSemRecv",0);

    for (index = 0;index < AT_CMD_CYCLE_BUFFER_COUNT; index++)
    {
        ptrMem = malloc(AT_CMD_BUFFER_SIZE);

        if (NULL == ptrMem)
        {
	        plLog(DBG,"%s,line:%d error \r\n",__func__,__LINE__);
        }

        gstAtPktRecvQueue.pkt_data[index] = ptrMem;
    }

    osalMutexCreate(&gstAtPktSendQueue.PktQmutex,"atCmdMutexSend");
    osalSemCreate(&gstAtPktSendQueue.PktQsem,"atCmdSemSend",0);

    for (index = 0;index < AT_CMD_CYCLE_BUFFER_COUNT; index++)
    {
        ptrMem = malloc(AT_CMD_BUFFER_SIZE);

        if (NULL == ptrMem)
        {
	        plLog(DBG,"%s,line:%d error \r\n",__func__,__LINE__);
        }

        gstAtPktSendQueue.pkt_data[index] = ptrMem;
    }

}
/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    

*  Description:
*          
*****************************************************************************/
u32	at_recvPushPkt(u8 *a_pktsrc,u32 a_len,int cmdSource)
{
	PktQueue *a_queue = &gstAtPktRecvQueue;

    if (a_len > AT_CMD_BUFFER_SIZE)
    {
        //warn 
        a_len = AT_CMD_BUFFER_SIZE;
    }

    plLog(WARN,"recv at cmd: %s \r\n",(char*)a_pktsrc);

    glastAtCmdChannel = cmdSource;
    
	osalMutexPend(&gstAtPktRecvQueue.PktQmutex);
    
	memcpy(a_queue->pkt_data[a_queue->write_idx],a_pktsrc,a_len);
	a_queue->pkt_len[a_queue->write_idx] = a_len;
    
	if(a_queue->pkt_num >= AT_CMD_CYCLE_BUFFER_COUNT)
	{
	    //warn
	    printf("%s,line:%d queue is full\r\n",__func__,__LINE__);
		a_queue->read_idx++;
		a_queue->write_idx++;
		
		if(a_queue->read_idx >=AT_CMD_CYCLE_BUFFER_COUNT)
			a_queue->read_idx=0;	
	}
	else
	{
		a_queue->write_idx++;
		a_queue->pkt_num++;
		osalSemPost(&a_queue->PktQsem);
	}
    
	if(a_queue->write_idx >=AT_CMD_CYCLE_BUFFER_COUNT)
		a_queue->write_idx=0;		

	osalMutexPose(&a_queue->PktQmutex);

    //plLog(DBG,"%s,rec_pkt_num:%d \r\n",__func__,a_queue->pkt_num);

	return a_len;
}


/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    

*  Description:
*          
*****************************************************************************/
u32	at_recvPopPkt(u8 *a_pktdest,u32 a_len)
{
    PktQueue *a_queue = &gstAtPktRecvQueue;
    u32 cpyLength = a_len;

	osalSemPend(&a_queue->PktQsem); 

	osalMutexPend(&gstAtPktRecvQueue.PktQmutex);

	if(a_queue->pkt_num == 0)
	{   
		osalMutexPose(&a_queue->PktQmutex);
		return 0;
	}

    if (a_len >= a_queue->pkt_len[a_queue->read_idx])
    {
        cpyLength = a_queue->pkt_len[a_queue->read_idx];
    }
    else
    {
        printf("%s,line:%d len%lu==%lu is warning\r\n",__func__,__LINE__,a_len,a_queue->pkt_len[a_queue->read_idx]);
        //warn
    }
            
    memcpy(a_pktdest,a_queue->pkt_data[a_queue->read_idx],cpyLength);
	
    a_queue->read_idx++;
    a_queue->pkt_num--;

    if(a_queue->read_idx >=AT_CMD_CYCLE_BUFFER_COUNT)
    {
        a_queue->read_idx=0;
    }
    
    osalMutexPose(&a_queue->PktQmutex);	

    //plLog(DBG,"%s,rec_pkt_num:%d \r\n",__func__,a_queue->pkt_num);
		
	return cpyLength;
}

/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    

*  Description:
*          
*****************************************************************************/
u32	at_sendPushPkt(u8 *a_pktsrc,u32 a_len)
{
	PktQueue *a_queue = &gstAtPktSendQueue;

    if (a_len > AT_CMD_BUFFER_SIZE)
    {
        //warn 
        a_len = AT_CMD_BUFFER_SIZE;
    }
        
	osalMutexPend(&gstAtPktSendQueue.PktQmutex);
    
	memcpy(a_queue->pkt_data[a_queue->write_idx],a_pktsrc,a_len);
	a_queue->pkt_len[a_queue->write_idx] = a_len;
    
	if(a_queue->pkt_num >= AT_CMD_CYCLE_BUFFER_COUNT)
	{
	    //warn
	    printf("%s,line:%d queue is full\r\n",__func__,__LINE__);
		a_queue->read_idx++;
		a_queue->write_idx++;
		
		if(a_queue->read_idx >=AT_CMD_CYCLE_BUFFER_COUNT)
			a_queue->read_idx=0;	
	}
	else
	{
		a_queue->write_idx++;
		a_queue->pkt_num++;
		osalSemPost(&a_queue->PktQsem);
	}
    
	if(a_queue->write_idx >=AT_CMD_CYCLE_BUFFER_COUNT)
		a_queue->write_idx=0;		

	osalMutexPose(&a_queue->PktQmutex);

    //plLog(DBG,"%s,rec_pkt_num:%d \r\n",__func__,a_queue->pkt_num);

	return a_len;
}

/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    

*  Description:
*          
*****************************************************************************/
u32	at_sendPopPkt(u8 *a_pktdest,u32 a_len)
{
    PktQueue *a_queue = &gstAtPktSendQueue;
    u32 cpyLength = a_len;

	osalSemPend(&a_queue->PktQsem); 

	osalMutexPend(&gstAtPktSendQueue.PktQmutex);

	if(a_queue->pkt_num == 0)
	{   
		osalMutexPose(&a_queue->PktQmutex);
		return 0;
	}

    if (a_len >= a_queue->pkt_len[a_queue->read_idx])
    {
        cpyLength = a_queue->pkt_len[a_queue->read_idx];
    }
    else
    {
        printf("%s,line:%d len%lu==%lu is warning\r\n",__func__,__LINE__,a_len,a_queue->pkt_len[a_queue->read_idx]);
        //warn
    }
            
    memcpy(a_pktdest,a_queue->pkt_data[a_queue->read_idx],cpyLength);
	
    a_queue->read_idx++;
    a_queue->pkt_num--;

    if(a_queue->read_idx >=AT_CMD_CYCLE_BUFFER_COUNT)
    {
        a_queue->read_idx=0;
    }
    
    osalMutexPose(&a_queue->PktQmutex);	

    //plLog(DBG,"%s,rec_pkt_num:%d \r\n",__func__,a_queue->pkt_num);
		
	return cpyLength;
}

/******************************************************************************
*  Function:   AT_open
*
*  Parameters: None
*
*  Returns:    Handle to use for subsequent channel access.
*              INVALID_HANDLE on failure.
*
*  Description:
*
*              Open an instance to AT command handler
*
*****************************************************************************/
osal_Handle AT_open(void)
{
	//osal_Handle handle = 0;

	return 11;
}

/*****************************************************************************
*  Function:   AT_close
*
*  Parameters: handle: Handle that refers to the instance
*
*  Returns:    TRUE on success
*              FALSE on failure
*
*  Description:
*
*              Close driver instance. Calls low-level drive to close the
*              instance and releases all resources allocated during open()
*
*****************************************************************************/
void AT_close(osal_Handle handle)
{
	
}

/*****************************************************************************
*  Function:   AT_readCommand
*
*  Parameters: handle: Handle that refers to the instance
*              atCommand: Pointer to buffer containing incoming
*              AT command
*
*  Returns:    TRUE on success
*              FALSE on failure
*
*  Description:
*
*              Get AT command to process
*
*****************************************************************************/
u32 AT_readCommand(osal_Handle handle, char *atCommandBuff , u32 buffLen)
{
	u32  length = 0;

	if(handle != INVALID_HANDLE)
	{
		length = at_recvPopPkt((u8*)atCommandBuff,buffLen);
	}

	return length;

}

/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    

*  Description:
*          
*****************************************************************************/
  _NO_INSTRUMENT_  
static void AT_CommandListener(ul32 para)
{
    THREAD_STATS_INIT;
    u32 ReadByte;

    tAT_Interface *patInterface = (tAT_Interface *)para;
	while(1)
	{
        THREAD_STATS_ENTER(AT_CMD_LISTEN-1);
		ReadByte = AT_readCommand(patInterface->AT_Handle, patInterface->AT_CommandBuff,AT_CMD_BUFFER_SIZE - 1);

        if(ReadByte > 0)
		{
		    patInterface->AT_CommandBuff[ReadByte] = '\0';
			SendATCommand(patInterface->AT_CommandBuff);
		}
        THREAD_STATS_EXIT(AT_CMD_LISTEN-1);
	}


}
/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    
*  Description:
*            
*
*****************************************************************************/
void SendATCommand(char *atCmdStr)
{
    char *pAtCmdAlloc = NULL;
	u32 msgBodyLen = strlen(atCmdStr) + 1; //end char
    
	if(TX_SUCCESS != osalBlockGetApi((void**)&pAtCmdAlloc, MSG_BLOCK, msgBodyLen, 0, __func__, __LINE__))
    {
        return;
    }

	strcpy(pAtCmdAlloc, atCmdStr);

	ps_SendMsg(AT_CMD_RCV_TASK_ID, AT_CMD_RCV_MSG_IND, AT_CMD_TASK_ID, (u32*)pAtCmdAlloc, (u16)strlen(atCmdStr));
}
/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    
*              
*
*  Description:
*
*              
*****************************************************************************/
  _NO_INSTRUMENT_  
void AT_CmdCtrlTaskEntry(u32 para)
{
    THREAD_STATS_INIT;
    u32 status;
    msg_head_struct_t msg = { 0 };
    u32 nextState = 0;
	extern BOOL g_ATTaskOn;
	g_ATTaskOn = TRUE;
	while(1)
	{
        status = osalQueuePend(&atCmdMsgQ, &msg);
        if (status != TX_SUCCESS)
            continue;

		THREAD_STATS_ENTER(para-1);
		switch (msg.msgId)
        {
            case AT_CMD_RCV_MSG_IND:
            {
                if (msg.msgBody && (msg.length != 0))
                {
                    if (gulAtEchoEnable)
                    {
                        //echo enable
                        AT_send_text((char *)msg.msgBody,msg.length);
                    }
                    
                    AT_Command_Parse((char *)msg.msgBody,&nextState);
                }
            }break;
            
            default:
            {
                //add
                //
                break;
            }
               
        }

        /*needs decide to free the msgBody block in RX or  */
        if (msg.msgBody)
        {
        #ifdef MEMORY_POOL_USED
                SYS_MEM_DEALLOC((void *)msg.msgBody);
        #else
                status = osalBlockPutApi((void *)(msg.msgBody), __func__, __LINE__);
                if(TX_SUCCESS == status)
                {
                    //plLog(TRC, "rxMac Free msgBody");
                    msg.msgBody = TX_NULL;
                }
                else
                {
                    plLog(ERR, "rxMac Free msgBody status:%u", status);
                }
        #endif        

        }
		THREAD_STATS_EXIT(para-1);

	}

}
/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
void at_commandInit()
{	
	u8 index = 0;
    osal_Handle atHandle = 0;
    u32 status = 0;

    //at_PktQueueInit();
	
	while(index < NUMBER_OF_SUPPORTED_AT_INTERFACES)
	{	

		atInterface[index].lAT_CommandPort = 0 ;

		/* Open an instance to AT class driver and spawn AT command RX task */
		atHandle =  AT_open();
		atInterface[index].AT_Handle = atHandle;
		atInterface[index].AT_CommandBuff[0] = '\0';

		/* start the listener thread */
        status = osalTaskCreate(&atCmdListenerTask, 
                                "atCmdListen", 
                                AT_CommandListener,  
                                (u32)&atInterface[index], 
                                gucAtCmdListenStack[index], 
                                AT_CMD_LISTEN_STACK_SIZE, 
                                22);
        if (status)
        {
            printf("%s, atCmdListen create fail\r\n",__func__);
        }

		index++;

	}

    


}



