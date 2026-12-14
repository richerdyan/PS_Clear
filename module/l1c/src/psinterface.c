/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include "psinterface.h"
#include "l1c_common.h"
#include "sysmem.h"
#include "tx_api.h"
#include "msg.h"
#include "simu_common.h"
#include "Trace_Msg.h"
#include "trace.h"
#include "Trace_Msg.h"

#undef    THIS_MODULE
#define THIS_MODULE           MODULE_MC



 /***************************************************************************************
 * Function:     ps_SendMsg
 *
 * Parameters:  
 *               
 *               
 *
 * Returns:      
 *
 * Description:  
 ***************************************************************************************/
/*! Allocate the sdu buff and fill in fields of msg. */
int ps_SendMsg( u16 src, u16 msgID, u16 dst, u32* msgBodyPtr, u16 len)
{
    u32    status = 0;
    msg_head_struct_t msg = {0};
    OSAL_QUEUE* taskQ;
    int sendTaskQFlag = 0;

    #ifndef TRACE_TO_ETH_NEW
//#ifdef PS_TEST
    Trace_out( src, msgID, dst,  msgBodyPtr);
//#endif
    #endif
    //to make clear of the sending and receiving taskID
    //plLog(INF, "%s srcId:%d,dstId:%d,msgid:%d,length:%d\n",__func__, src, dst,msgID,len);
    
    //support null body msg
    //if (msgBodyPtr != OSAL_NULL)
    if (1)
    {
        /*! Fill parameters in msg*/
        msg.dstId = dst;
        msg.srcId = src;
        msg.msgId = msgID;
        msg.length = len;
        msg.timestamp = getLogRefTimestamp();//osalTimeGet();

    #ifdef MSG_HEADER_ADD_FRAMEINFO 
        msg.stFrameHeader.frame = get_l1c_sfn();
        msg.stFrameHeader.subframe = get_l1c_sf();
        msg.stFrameHeader.superframe =  get_l1c_superframe();
    #endif        
        msg.msgBody = (u32*)msgBodyPtr;
#ifdef SON_SIMU_TEST_ENABLE
        simu_sendMsgToSimuTask(&msg);
        if (FALSE == simu_checkMsgSendEnable(msg.srcId))
        {
            plLog(WARN, "task:%d send msg:%d disable\n", msg.srcId,msgID);
            status = TX_DELETED;
            goto simuSkip;
        }
        if (FALSE == simu_checkMsgReceiveEnable(msg.dstId))
        {
            plLog(WARN, "task:%d receive msg:%d disable\n", msg.dstId,msgID);
            status = TX_DELETED;
            goto simuSkip;
        }
#endif // SON_SIMU_TEST_ENABLE

        switch(dst)
        {
        case APP_TASK_ID:
            taskQ = &appQ;
            break;
        case NW_TASK_ID:
            taskQ = &nwQ;
            break;
        case MAC_RX_TASK_ID:
            taskQ = &rxMacQ;
            break;
        case MAC_TX_TASK_ID:
            taskQ = &txMacQ;
            break;
        case MAC_TX_DATA_TASK_ID:
            taskQ = &txMacDataQ;
            break;
        case L1C_TASK_ID:
            taskQ = &l1cQ;
            break;
        case AT_CMD_TASK_ID:
            taskQ = &atCmdMsgQ;
            break;
#ifdef SON_SIMU_TEST_ENABLE     
        case SIMU_TEST_ID:
            taskQ = &simuMsgQ;
            break; 
#endif //SON_SIMU_TEST_ENABLE
#ifdef PS_TEST
        //this task only for gtest framwork.
        case NW_TEST_TASK_ID:
            taskQ = &NWtestQ;
        break;
#endif //PS_TEST
#ifndef WIN32
        case NVM_TASK_ID:
            taskQ = &nvmMsgQ;
            break;
#endif
        default:
            plLog(ERR, "%s send msg error. dst % u\n", __func__,dst);
            status = TX_DELETED;
            goto simuSkip;
        }
        plLog(TRC, "%u Send msg to other task ! msgId:%u dst %u len:%u\n", src, msgID, dst, len);

        sendTaskQFlag = 1;
        /*!Send msg to other task. */
        //start to write this binary message to memory.
        #ifdef TRACE_TO_ETH_NEW        
            #ifdef BLOCK_POOL_HEADER_ENABLE
            if (layerMsgFilterByPass(msgID) == FALSE)
            {   
                extern OSAL_QUEUE              logMsgQ;
                if (msgBodyPtr) osalBlockAddRef(msgBodyPtr);
                status = osalQueuePost(&logMsgQ, (void*)&msg);
                if (status)
                {
                    //printf("%s error ,send layer msg to logMsgQ fail status:%lu\r\n",__func__,status);
                    if (msgBodyPtr) osalBlockPutApi(msgBodyPtr,__func__,__LINE__);
                }
            }
            else
            {
                //new-----------------------------------
                Trace_out( src, msgID, dst,  msgBodyPtr);
            }
            #else
            Trace_out( src, msgID, dst,  msgBodyPtr);
            #endif
        #else
            binary_trace_write(sizeof(msg_head_struct_t)-4,(u8*)&msg,len,(u8*)msgBodyPtr);
        #endif
        status = osalQueuePost(taskQ, (void*)&msg);

    simuSkip:
        /*! Check status.  */
        if (status != TX_SUCCESS)
        {
#ifndef SON_SIMU_TEST_ENABLE
            plLog(ERR, "%s send msg error. msgID % u,status %u\n",__func__, msgID,status);

#endif //SON_SIMU_TEST_ENABLE
		    if (msg.msgBody)
		    {
		        #ifdef MEMORY_POOL_USED
		                SYS_MEM_DEALLOC((void *)msg.msgBody);
		        #else
			            status = osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
		                    if(TX_SUCCESS == status)
		                    {
		                        plLog(TRC, "Free msgBody status");
		                        msg.msgBody = TX_NULL;
		                    }
		                    else
		                    {
		                        plLog(ERR, "Free msgBody status:%u", status);
		                    }
		        #endif // MEMORY_POOL_USED
		    }



            sendTaskQFlag = 0;
        }
        else
        {
            plLog(TRC, "%s send msg Ok msgId:%u! \n", __func__,msgID);
        }
    }
    else
    {
        plLog(ERR, "msgBodyPtr Null,msgID %u\n", msgID);
    }
    
    return (1 == sendTaskQFlag)?(0):(-1);
}

#if 0
int prepare_ps_msgbody(void **ppmsgbody, unsigned int msgsize)
{
    int status = TX_FALSE;
    
#ifdef MEMORY_POOL_USED
    SYS_HIP_GEN_MEM_ALLOC(*ppmsgbody,msgsize);
    status = (*ppmsgbody != NULL)?(TX_TRUE):(TX_FALSE); 
#else
    status = osalByteGet(&msgBuffPool, ppmsgbody, msgsize,__func__,__LINE__);
    if ((TX_SUCCESS == status) && (TX_NULL != *ppmsgbody))
    {
        plLog(TRC, "osalByteGet msgBuffPool msgsize:%u,*ppmsgbody:%x", msgsize,(u32)*ppmsgbody);
        status = TX_TRUE;
    }
    else
    {
        plLog(FATAL, "osalByteGet msgBuffPool status:%u", status);
        status = TX_FALSE;
    }
#endif // MEMORY_POOL_USED
    return status;
}

int dealloc_ps_msgbody(void **ppmsgbody)
{
#ifdef MEMORY_POOL_USED
    SYS_MEM_DEALLOC(*ppmsgbody);
    return TX_TRUE;
#else
    int status = TX_FALSE;
    status = osalBytePut(*ppmsgbody,__func__,__LINE__);
    if(TX_SUCCESS == status)
    {
        plLog(TRC, "Free msgBody status");
        *ppmsgbody = TX_NULL;
    }
    else
    {
        plLog(ERR, "Free msgBody status:%u", status);
    }
    return status;
#endif // MEMORY_POOL_USED
}
#endif
BOOL generic_u32_tracker(ValueChangeTracker* vct, ...) {
    if (!vct) return FALSE;
    
    va_list args;
    va_start(args, vct);
    BOOL changed = FALSE;
    
    // read out the values from structure.
    u32* previous_values = vct->previous_values;
    int num = vct->param_count;
    
    for (int i = 0; i < num; i++) {
        u32 current = va_arg(args, u32);
        if (previous_values[i] != current) {
            changed = TRUE;
            previous_values[i] = current;
        }
    }
    
    va_end(args);
    return changed;
}
#undef    THIS_MODULE


