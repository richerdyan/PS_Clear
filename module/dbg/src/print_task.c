/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include   <stdio.h>
#include   <stdbool.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "simu_common.h"
#include   "pl_log.h"
#include   "trace.h"
#include   <assert.h>
#include   "print_task.h"
#include "ring_queue.h"


#ifndef WIN32
#include "sd_log_manager.h"
#include "app_net_control.h"
#include    "data_type_def.h"
#include "ux_device_cdc_acm.h"
#endif
#define VALID_MODULE_MASK       (0x0F)

#ifdef WIN32
#define SIMU_LOG_FILE_ENABLE
#endif

TX_EVENT_FLAGS_GROUP    prinToUsbBuffFree_eventFlag;

OSAL_QUEUE              printToUsbMsgQ;
OSAL_BLOCK_POOL         printToUsbBlockPool = {0};
s8 staticPrintToUsbMsgQBuff[TOTAL_PRINT_TO_USB_MSGQ_BUFF_SIZE] = { 0 };
s8 staticPrintToUsbBlockBuff[TOTAL_PRINT_TO_USB_BLOCK_BUFF_SIZE] = { 0 };        ///< byte pool 5  for sdu

OSAL_QUEUE              logMsgQ;
s8 staticLogMsgQBuff[LOG_MSGQ_BUFF_SIZE] = { 0 };

ring_queue_t gstDspTraceRQ;

extern volatile u32 gulLogFileCtrlFlag;
extern FILE *gpSimuTraceFile;
extern u32 gulPsPrintClearPendingFlag;
extern u8 trace_port;
/***************************************************************************************
* Function:     printTaskEntry
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void    printTaskEntry(ul32 taskInPara)
{
    u32 status;
    //u32 printCnt = 0;
    msg_head_struct_t msg = { 0 };
#ifndef TARGET_LOG
#ifdef SIMU_LOG_FILE_ENABLE
    u32 msgTime = 0;
#endif
#endif
    u32 lvl = 0;
    //u32 lvlMask = 0;
    u8  logSrc;
    char *moduleName = NULL;


    /* print task */
    while (1)
    {
        /* Print results.  */
        //printf("Print task : %d \n", printCnt++);

        status = osalQueuePend(&printQ, &msg);  //&eventInFact);      //PRINT("Task %d: eveFlag status = %d \n", taskInPara, status);
        if (1 == gulPsPrintClearPendingFlag)
        {
            if (status == TX_SUCCESS) 
            {
                osalBlockPutApi((void *)msg.msgBody, __func__, __LINE__);
            }

            while (1)
            {
                status = osalQueueAccept(&printQ, &msg);
                if (status == TX_SUCCESS) 
                {
                    osalBlockPutApi((void *)msg.msgBody, __func__, __LINE__);
                }
                else
                    break;
            }
            gulPsPrintClearPendingFlag = 0;
            continue;
        }
        if (status == TX_SUCCESS)
        {
#ifdef TARGET_LOG
            if ((msg.msgId >= 0xff00) && (msg.msgId <= 0xff06))
            {
                uartSend("[%d][%s][%s] %s\n", GetTickCount(), GetModuleName(msg.src.pid), loglevel[msg.msgId - 0xff00], msg.content);
            }
#else       //PC test
            /*! log msg isn't empty. */
            if ( (msg.msgBody != TX_NULL) && (msg.length != 0) )    
            {
                
                //msgTime = msg.dstId + (msg.msgId << 16);
                lvl = (msg.srcId >> 8);
                //lvlMask = (BIT_MASK_GEN(lvl) & LOG_LEVEL_MASK);
                logSrc = msg.srcId & 0x00ff;

                if (moduleId[logSrc - 1])
                {
                    moduleName = (char*)moduleId[logSrc - 1]; //to do 0711
                }
                else
                {
                    moduleName = "NeedDef";//to do 0711
                }

                if ((logSrc < MODULE_MAX) && (BIT_MASK_GEN(lvl) & LOG_LEVEL_MASK))
                {
                    printf("[%lu]%s: %s: %s \r\n", msg.timestamp, moduleName, logLevel[lvl - 1], (char*)(msg.msgBody));
            #ifdef SIMU_LOG_FILE_ENABLE

                if (1 == gulLogFileCtrlFlag)
                {
                    //call file oper
                    simu_logFileCtrl(1);
                    
                    //clear flag
                    gulLogFileCtrlFlag = 0;
                }
                
                if (gpSimuTraceFile)
                {   
                    fprintf(gpSimuTraceFile, "[%lu] %s: %s: %s \r\n", msgTime, moduleName, logLevel[lvl - 1], (char*)(msg.msgBody));
                    //
                    //need delete
                    //fflush(gpSimuTraceFile);
                    //
                    //
                }

                if (2 == gulLogFileCtrlFlag)
                {
                    simu_logFileCtrl(0);
                    //clear flag
                    gulLogFileCtrlFlag = 0;
                }
                    
            #endif
                }

                osalBlockPutApi(msg.msgBody,__func__,__LINE__);   ///< free the log msg
            }
            //osalTaskSleep(1);
#endif
        }
        else
        {
            printf("%s,get msg is error\r\n",__func__);
            if(msg.msgBody != TX_NULL)
            {
                printf("%s,should free msgbody?????\r\n",__func__);
                //osalBlockPut(msg.msgBody); 
            }
        }

    }

}

#ifdef PS_HASH_PRINT_TO_UART
#include "auto_generated_log_formats.h"
// 修正后的 print_from_info 函数
extern const hash_log_format_strings_t ast_hash_log_format[];

extern const int log_format_count;

// 判断是否为格式说明符的类型字符
static int is_format_specifier(char c) {
    return strchr("diouxXfFeEgGaAcspn%", c) != NULL;
}

#define NEW_LINE_R_N

// 修正后的 print_from_info 函数：严格按照 format 中的格式说明符输出
int print_from_info(PrintInfo *info,char* buffer,u32 buf_size) {
    if (!info) return 0;

    const char *fmt = ast_hash_log_format[info->hashId].log_format_strings;
    char *pValueOffset = NULL;
    int pos = 0;                  // 当前缓冲区写入位置
    int arg_index = 0;            // 当前参数索引

    if (info->hashId >= log_format_count)
    {
        //printf("error hashId:%d\r\n",info->hashId);
        return snprintf(buffer,buf_size,"error,hashCode:0x%08lx\r\n",info->hashId);
    }

#ifdef NEW_LINE_R_N   
    if (info->actual_count == 0)
    {
        int len = strlen(fmt);
        int str_len = snprintf(buffer, buf_size, "%s", fmt);

        if (str_len > 0
            && ((str_len + 2) <= buf_size)
            && (len >= 2 && (fmt[len - 1] != '\n' || fmt[len - 2] != '\r')))
        {
            if (fmt[len - 1] == '\n' || fmt[len - 1] == '\r')
            {
                str_len--;
            }
            buffer[str_len++] = '\r';
            buffer[str_len++] = '\n';
        }
        
        return str_len;
    }
#else
    if (info->actual_count == 0)
    {
        int len = strlen(fmt);
        int str_len = snprintf(buffer, buf_size, "%s", fmt);

        if ((str_len < buf_size)
            && (len > 0 && fmt[len - 1] != '\n'))
        {
            buffer[str_len++] = '\n';
        }
        
        return str_len;
    }
#endif

    //printf("fmt:%s\r\n",fmt);

    while (*fmt != '\0') {
        if (*fmt == '%') {
            fmt++;  // 跳过 '%'

            // 处理 "%%" 转义
            if (*fmt == '%') {
                if (pos + 1 < buf_size) {
                    buffer[pos++] = '%';
                }
                fmt++;
                continue;
            }

            // 提取完整的格式说明符（包括修饰符和类型字符）
            const char *spec_start = fmt;
            const char *spec_end = fmt;

            // 找到格式说明符的结束位置（类型字符）
            while (*spec_end != '\0' && !is_format_specifier(*spec_end)) {
                spec_end++;
            }
            
            // 如果找到类型字符，包含它
            if (is_format_specifier(*spec_end)) {
                spec_end++;  // 包含类型字符
            }
            
            size_t spec_len = spec_end - spec_start;  // 计算完整长度

            // 检查是否还有参数
            if (arg_index < info->actual_count/*arg_count*/) {

                // 构造完整的格式字符串
                char spec[64];
                snprintf(spec, sizeof(spec), "%%%.*s", (int)spec_len, spec_start);


                pValueOffset = (char*)info + info->pArgInfo[arg_index].valueOffset;
                //printf("format:%s,value:%d \r\n",spec,*((int*)pValueOffset));
            

                // 根据参数类型，用原始格式说明符格式化值
                // 这里的类型判断仅用于正确提取 union 中的值，格式由 spec 决定
                switch (info->pArgInfo[arg_index].type) {
                    case TYPE_INT:
                        pos += snprintf(buffer + pos, buf_size - pos,
                                       spec, *((int*)pValueOffset));
                        break;
                    case TYPE_STRING:
                        pos += snprintf(buffer + pos, buf_size - pos,
                                       spec, pValueOffset);
                        break;                        
                    case TYPE_LONGLONG:
                        pos += snprintf(buffer + pos, buf_size - pos,
                                       spec, *((long long*)pValueOffset));    
                        break;                        
                    case TYPE_DOUBLE:
                        pos += snprintf(buffer + pos, buf_size - pos,
                                       spec, *((double*)pValueOffset));
                        break;

                    case TYPE_CHAR:
                        // 注意：char在可变参数中会被提升为int，这里转回来
                        pos += snprintf(buffer + pos, buf_size - pos,
                                       spec, *((char*)pValueOffset));
                        break;
                    case TYPE_POINTER:
                        pos += snprintf(buffer + pos, buf_size - pos,
                                       spec, *((u32*)pValueOffset));
                    
                }


                arg_index++;
            }
            

            // 移动fmt指针到格式说明符之后（关键修复）
            fmt = spec_end;
   
        } else {
            // 复制普通字符
            if (pos + 1 < buf_size) {
                buffer[pos++] = *fmt;
            }
            fmt++;
        }
    }

#ifdef NEW_LINE_R_N
    if (pos > 0 
        && buf_size >= pos+3
        && (buffer[pos-1] !='\n' || buffer[pos-2] !='\r'))
    {
        if (buffer[pos - 1] == '\n' || buffer[pos - 1] == '\r')
        {
            pos--;
        }
        buffer[pos++] = '\r';
        buffer[pos++] = '\n';
    }
#else
    if (pos > 0 
        && buf_size >= pos+2
        && buffer[pos-1] !='\n')
    {
        buffer[pos++] = '\n';
    }
#endif
    // 确保字符串以NULL结尾
    buffer[pos < buf_size ? pos : buf_size - 1] = '\0';

    // 输出最终格式化的字符串
    //printf(">>>> %s", buffer);

    return pos;
}
#endif
/***************************************************************************************
* Function:     log_getPrintTrace
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
#ifdef PS_PRINT_COUNT_EN
#ifndef PS_HASH_PRINT_TO_ETH
static u32 psPrintCount = 0;
#endif
#endif
#ifndef TRACE_TO_ETH_NEW
static u32 block_record = 0;
#endif
#ifndef WIN32
extern BOOL ps_msg_has_exist;
#else
BOOL ps_msg_has_exist = false;
#endif
u32 log_getPrintTrace(u8 *pLogBuffer,u32 bufferLen,u8 *pLevel)
{
    u32 status;
    msg_head_struct_t msg = { 0 };
    #ifdef PRINT_Q_SHORT_MSG_EN
    print_msg_head_struct_t *pstMsg = NULL;
    #else
    msg_head_struct_t *pstMsg = NULL;
    #endif
    u32 lvl = 0;
    u8  logSrc;
    char *moduleName = NULL;
    u32 printLen = 0;
    static u32 otherCount = 0;
#ifndef TRACE_TO_ETH_NEW
    u8* w_pos = pLogBuffer;
#endif
    s32 space = bufferLen;


	if(!ps_msg_has_exist)
	{
		status = osalQueuePend(&printQ, &msg);
	}
	else
	{
		status = osalQueueReceive(&printQ, &msg,TIMER_WAITING_TICK_IN_MS/10);
	}
#ifndef WIN32
#ifndef TRACE_TO_ETH_NEW
		extern bool work_st;
		if(work_st==false)
		{
			cal_log_count();
		}
#endif			
#endif
    if (1 == gulPsPrintClearPendingFlag)
    {
        if (status == TX_SUCCESS) 
        {
			#ifdef PRINT_Q_SHORT_MSG_EN
			osalBlockPutApi((void *)(*(u32*)(&msg)),__func__,__LINE__);
            #else
			osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
            #endif
            
        }

        while (1)
        {
            status = osalQueueAccept(&printQ, &msg);
            if (status == TX_SUCCESS) 
            {
        	#ifdef PRINT_Q_SHORT_MSG_EN
			osalBlockPutApi((void *)(*(u32*)(&msg)),__func__,__LINE__);
            #else
			osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
            #endif
            }
            else
                break;
        }
        gulPsPrintClearPendingFlag = 0;
        return 0;
    }
    
    if (status == TX_SUCCESS)
    {
        char *msgBody = NULL;
        
        #ifdef PRINT_Q_SHORT_MSG_EN
        pstMsg = (print_msg_head_struct_t*)(*(u32*)(&msg));
        msgBody = (char *)pstMsg + sizeof(print_msg_head_struct_t);
        
        lvl = pstMsg->level;
        *pLevel = lvl;
        logSrc = pstMsg->moduleId;
        if (pstMsg->length > 0)
        #else
        pstMsg = &msg;
        msgBody = (char *)(pstMsg->msgBody);
        lvl = (pstMsg->srcId >> 8);
        *pLevel = lvl;
        logSrc = pstMsg->srcId & 0x00ff;
        if ( (pstMsg->msgBody != NULL) && (pstMsg->length != 0) )
        #endif
        {
            
            assert(space>pstMsg->length);
            if (moduleId[logSrc - 1])
            {
                moduleName = (char*)moduleId[logSrc - 1]; //to do 0711
            }
            else
            {
                moduleName = "NoDef";//to do 0711
            }
            extern u8 trace_port;
            if(trace_port==1)
            {
            #ifdef PS_HASH_PRINT_TO_ETH
                if (bufferLen >= pstMsg->length + sizeof(print_msg_head_struct_t))
                {
                    memcpy(pLogBuffer,pstMsg,pstMsg->length + sizeof(print_msg_head_struct_t));
                    printLen = pstMsg->length + sizeof(print_msg_head_struct_t);
                }
                else
                {
                    printf("%s buffer:%lu:%d is insufficient\r\n",__func__,bufferLen,pstMsg->length + sizeof(print_msg_head_struct_t));
                    printLen = 0;
                }
                
            #else
                #ifdef TRACE_TO_ETH_NEW
                if (bufferLen >= msg.length)
                {
                    #ifdef PS_PRINT_COUNT_EN
                    char countBuffer[32] = {0};
                    snprintf(countBuffer,32,"<C:%lu>",psPrintCount++);
                    memcpy(pLogBuffer,msgBody,msg.length);
                    
                    memcpy(pLogBuffer+msg.length,countBuffer,strlen(countBuffer));
                    printLen = msg.length + strlen(countBuffer);
                    #else
                    memcpy(pLogBuffer,msgBody,msg.length);
                    printLen = msg.length;
                    #endif
                }
                else
                {
                    printLen = 0;
                    printf("%s buffer size is less than needed,%lu,%d\r\n",__func__,bufferLen,msg.length);
                }
                #else
                if ((logSrc < MODULE_MAX) && (BIT_MASK_GEN(lvl) & LOG_LEVEL_MASK))
                {
                    char* ptr = msgBody;
                    char  text[COUNTER_FIELD_SIZE]={'x'};
                    ((trace_head_t*)ptr)->counter = block_record++;
                    hex2Text(((trace_head_t*)ptr)->counter,(u8*)&text[1]);
					*(u32*)(ptr+SYSTEMTICK_FIELD_OFFSET) = pstMsg->timestamp;
                    memcpy(ptr+BLOCK_COUNT_FIELD_OFFSET,text,COUNTER_FIELD_SIZE);
                    memcpy(ptr+TRACE_MODULE_NAME_OFFSET,moduleName,5);
                    ptr[TRACE_MODULE_NAME_OFFSET+5]=':';
                    memcpy(ptr+TRACE_MODULE_NAME_OFFSET+6,logLevel[lvl - 1],5);
                    ptr[TRACE_MODULE_NAME_OFFSET+11]=':';

                    #ifdef PS_PRINT_COUNT_EN
                    int cpyLen = 0;
                    char countBuffer[32] = {0};
                    snprintf(countBuffer,32,"<C:%lu> ",psPrintCount++);
                    cpyLen = (space>msg.length)?msg.length:space;
                    memcpy(w_pos,ptr,cpyLen);
                    printLen = cpyLen;
                    int countStrLen = strlen(countBuffer);
                    if (countStrLen&0x3)
                    {
                        countStrLen += (4 - (countStrLen&0x3));
                    }
                    if (space - cpyLen >= strlen(countBuffer))
                    {
                        memcpy(w_pos + cpyLen,countBuffer,strlen(countBuffer));
                        *((char*)(w_pos + cpyLen + strlen(countBuffer) - 1)) = '\0';
                        printLen += countStrLen;//strlen(countBuffer);

                        
                        u16 oldMsgLen = *(u16*)(w_pos+BLOCK_HEAD_LEN);
                        //printf("msg.len:%d,oldMsgLen:%d\r\n",msg.length,oldMsgLen);
                        *(u16*)(w_pos+BLOCK_HEAD_LEN) = oldMsgLen + countStrLen;//strlen(countBuffer);
                    }
                    #else
                    int cpyLen = (space>msg.length)?msg.length:space;
                    memcpy(w_pos,ptr,cpyLen);
                    printLen = cpyLen;
                    #endif
#ifndef PS_PRINT_COUNT_EN
				   if(*(u16*)(w_pos+BLOCK_HEAD_LEN)!= *(u16*)(ptr+BLOCK_HEAD_LEN)
					  || *(u32*)(w_pos)!=0x64636261)
				   {
#ifndef WIN32
					   xil_printf("data changed\n");
#endif
					   memcpy(w_pos,ptr,(space>msg.length)?msg.length:space);
				   }
#endif                      
                }
                else
                {
                    printLen = 0;
                }
                #endif
            #endif    
            }
            else  //NO IP ADDR
            {
                if ((logSrc < MODULE_MAX) && (BIT_MASK_GEN(lvl) & LOG_LEVEL_MASK))
                {
                    #ifndef PS_HASH_PRINT_TO_UART
                    printLen = snprintf((char*)pLogBuffer,bufferLen - 1,"[%lu]%s: %s: %s \r\n", pstMsg->timestamp,moduleName, logLevel[lvl - 1], msgBody);
                    #else
                    int hdrLen = snprintf((char*)pLogBuffer,bufferLen,"[%lu]%s: %s: ",pstMsg->timestamp,moduleName, logLevel[lvl - 1]);
                    if (hdrLen < bufferLen)
                    {
                        printLen = print_from_info((PrintInfo *)msgBody,(char*)(pLogBuffer + hdrLen),bufferLen - hdrLen);
                        printLen += hdrLen;
                    }
                    #endif
                }
                else
                {
                    printLen = 0;
                }

            }
            #ifdef PRINT_Q_SHORT_MSG_EN

			osalBlockPutApi(pstMsg,__func__,__LINE__);
            #else

			osalBlockPutApi(msgBody,__func__,__LINE__);
            #endif
        }
        else
        {
            otherCount++;
        }

    }
    else 
    {
        if (status != TX_QUEUE_EMPTY)
            printf("%s,get msg is error or timer out,status:%lu\r\n",__func__,status);
    }

    return printLen;

}



#define DSP_LOG_REAL_LEN_EN
u32 log_getDspTrace(u8 *pLogBuffer,u32 bufferLen)
{
#ifndef WIN32
#ifndef TRACE_TO_ETH_NEW
    u32 printLen = 0;
    u8* w_pos = pLogBuffer;
    s32 space = bufferLen;
    u32 size = 0;
#else
    //static u32 all_element_count = 0;
#endif
    //to check DSP and PS queue seqeuently.
    extern u8 trace_port;
    if(trace_port==1)
    {
        #ifdef TRACE_TO_ETH_NEW
            size_t elements_read = 0;
        #ifdef DSP_LOG_REAL_LEN_EN
            rq_bulk_dequeue_ext(&gstDspTraceRQ,pLogBuffer,bufferLen,&elements_read);
            if (trace_getModuleLogStopFlag(MODULE_DSP_LOG_BIT) == 1)
            {
                return 0;
            }
            else
            {
                return (elements_read);
            }            
        #else
            rq_bulk_dequeue(&gstDspTraceRQ,pLogBuffer,bufferLen,&elements_read);
            //all_element_count += elements_read;
            //printf("%s elements_read:%d,all_element_count:%d\r\n",__func__,elements_read,all_element_count);

            return (elements_read * DSP_TRACE_ELEMENT_SIZE);
        #endif
        #else
		size = move_mem_log(pLogBuffer,bufferLen);//bufferLen);
		assert(size<=bufferLen);
		w_pos += size;
		space -=size;
		printLen = size;
        if (trace_getModuleLogStopFlag(MODULE_DSP_LOG_BIT) == 1)
        {
            printLen = 0;
        }
		return printLen;

        #endif
    }
#endif
    return 0;
}

void dspLogRingQueueInit()
{
#ifndef WIN32

#ifdef TRACE_TO_ETH_NEW

    int ret = 0;
    
    //create ring queue
    ret = rq_create(&gstDspTraceRQ,DSP_TRACE_ELEMENT_SIZE,(void*)DSP_TRACE_ADDR_START,DSP_TRACE_DATA_MEM_SIZE);
    if (ret) printf("%s rq create error,ret:%d\r\n",__func__,ret);
#endif
#endif
}

/***************************************************************************************
* Function:     log_getPrintTraceNoPending
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
u32 log_getPrintTraceNoPending(u8 *pLogBuffer,u32 bufferLen,u32 *pendingCount)
{
    u32 status;
    msg_head_struct_t msg = { 0 };

    if (printQ.tx_queue_enqueued <= 0)
    {
        status = osalQueueAccept(&printQ, &msg);
        printf("%s status:%lu\r\n",__func__,status);
        *pendingCount = 0;
        return 0;
    }   

    *pendingCount = printQ.tx_queue_enqueued;
    
    printf("%s tx_queue_enqueued:%u\r\n",__func__,printQ.tx_queue_enqueued);
    
    status = osalQueueAccept(&printQ, &msg);
    if (status == TX_SUCCESS)
    {
        print_msg_head_struct_t *pstMsg = NULL;
        pstMsg = (print_msg_head_struct_t*)(*(u32*)(&msg));
        memcpy(pLogBuffer,pstMsg,pstMsg->length);
        return pstMsg->length;
    }
    
    printf("%s,get msg is error\r\n",__func__);   
    return 0;

}
/***************************************************************************************
* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
u32 log_getPendingPrintMsgCnt()
{
    return printQ.tx_queue_enqueued;
}


/***************************************************************************************
* Function:     printLogToUsbTaskEntry
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
#ifndef WIN32
#ifndef ZYNQ7035
extern UX_SLAVE_CLASS_CDC_ACM *logToUsbCdcAck_ptr;
void    printLogToUsbTaskEntry(ul32 taskInPara)
{
    UINT status = 0;
    u8 *pdataBuffer = NULL;
    UINT logLength;
    void *lastSendBuffer = NULL;
    //int tick_before_send;
    
    while(1)
    {
        status = osalQueuePend(&printToUsbMsgQ, &pdataBuffer);

        if (status) printf("%s get msg error\r\n",__func__);

        //tick_before_send = osalTimeGet();

        logLength = *((UINT*)pdataBuffer);
        usbx_sendLogTohost(logToUsbCdcAck_ptr,pdataBuffer + PRINT_LOG_HDR_SIZE,logLength);

        if (lastSendBuffer != NULL)
        {
            printBufferFree(lastSendBuffer);
            tx_event_flags_set(&prinToUsbBuffFree_eventFlag, LOG_TO_USB_BUFF_FREE_EVENT, TX_OR);
        }

        //if (osalTimeGet() - tick_before_send > 1)  printf("tick cost:%lu\r\n",osalTimeGet() - tick_before_send);

        lastSendBuffer = pdataBuffer;
    }
}
#endif
#endif
void *printBufferMalloc(UINT size)
{
    UINT status;
    void *blkPtr;
    if (size > PRINT_TO_USB_BUFF_SIZE)
        return NULL;
    
    status = osalBlockAllocate(&printToUsbBlockPool, &blkPtr, 0);

    if (status) return NULL;

    return (u8*)blkPtr + PRINT_LOG_HDR_SIZE;
    
}

void printBufferFree(void *blkPtr)
{
    UINT ret;
#ifndef WIN32
    ret = osalBlockRelease(blkPtr, __func__, __LINE__);
#else
    ret = osalBlockRelease(blkPtr);
#endif
    if (ret)
    {
        printf("%s error ret:%d\r\n",__func__,ret);
    }    
}

void printLogToUsbInit()
{
    int status;
    
    status = osalQueueCreate(&printToUsbMsgQ, "printToUsbMsgQ", (PRINT_TO_USB_MSG_HEADER_SIZE >> 2), staticPrintToUsbMsgQBuff, TOTAL_PRINT_TO_USB_MSGQ_BUFF_SIZE);
    if (status)
    printf("osalQueueCreate printToUsbMsgQ status  = %d \n", status);

    status = osalBlockPoolCreate(&printToUsbBlockPool, "printToUsbBlockPool", PRINT_TO_USB_BLOCK_SIZE, staticPrintToUsbBlockBuff, TOTAL_PRINT_TO_USB_BLOCK_BUFF_SIZE);
    if (status)
        printf("osalBlockPoolCreate printToUsbBlockPool status  = %d \n", status);

    status = tx_event_flags_create(&prinToUsbBuffFree_eventFlag, "prinToUsbBuffFree Flag");
    if (status)
        printf("tx_event_flags_create prinToUsbBuffFree_eventFlag status  = %d \n", status);


}

#ifndef WIN32


#define LOG_MSG_HEADER_LEN   MSG_HEADER_SIZE// (MSG_HEADER_SIZE - 4)MsgBody is redefined as a count value for use
extern u32 sendEthframeSeqNum;
extern NX_PACKET_POOL      gst_nx_layer_log_packet_pool;
void    logMsgTaskEntry(ul32 taskInPara)
{
    msg_head_struct_t msg = { 0 };
    UINT status;
    netx_packet_buffer_t stNetxPktBuffer = {0};
    #define SEND_MAX_PENDING_TICKS  (30) //30
    u32 firstTick = 0;
    int bufferIsFull = 0;
    status = osalQueueCreate(&logMsgQ, "logMsgQ", (MSG_HEADER_SIZE >> 2), staticLogMsgQBuff, LOG_MSGQ_BUFF_SIZE);
    static u32 layMsgSendCnt = 0;
    while(1)
    {
        if(trace_port !=1)
        {
            osalTaskSleep(1000);
            continue;
        }
        
        if (net_hostIsReady() == FALSE && nv_getSdLogCtrlBitMap() == 0)
        {
            osalTaskSleep(10);
            //printf("layer msg print host is not ready,continue\r\n");
            continue;
        }

        status = osalQueueReceive(&logMsgQ, &msg,100/* 1000ms */);

    //for test
    //goto free_continue;

        if (status) 
        {
            if (stNetxPktBuffer.data_len > sizeof(trace_frame_head_t))
            {
                trace_frame_head_t *pFrameHeader = (trace_frame_head_t *)stNetxPktBuffer.buffer_ptr;
                pFrameHeader->magicNum = 0x5a5a5a5a;
                pFrameHeader->length = stNetxPktBuffer.data_len;
                pFrameHeader->frameSeqNum = sendEthframeSeqNum++;

                #if defined(ZYNQ7S) || defined(ZYNQ7035)
                if (nv_getSdLogCtrlBitMap() & (1<<SD_LOG_CTRL_BIT_PS_LAYER))
                {
                    sdcard_log_proc(LOG_TYPE_PS_LAYER,stNetxPktBuffer.buffer_ptr,stNetxPktBuffer.data_len);
                } 
                #endif
                if(exportSdLogisNotOnGoing())
                {
                    net_sendPrintLogDataToAp(&stNetxPktBuffer);
                }
                else
                {
                    nx_packet_release(stNetxPktBuffer.nx_packet_ref);
                }
                stNetxPktBuffer.buffer_ptr = NULL;
    		    stNetxPktBuffer.data_len = 0;
            }
            
            continue;
        }

        lastMsgHandler_label:
        if (stNetxPktBuffer.buffer_ptr == NULL)
		{
			status = net_getNetxPktBuffer(&gst_nx_layer_log_packet_pool, &stNetxPktBuffer);
			if (status)
			{
			    printf("%s buffer is empty,msg:%d discard\r\n",__func__,msg.msgId);
                goto free_continue;
            }
            else
            {
                stNetxPktBuffer.data_len = sizeof(trace_frame_head_t);
            }
            firstTick = osalTimeGet();
        }

        bufferIsFull = 1;
        if(stNetxPktBuffer.buffer_len >= stNetxPktBuffer.data_len + LOG_MSG_HEADER_LEN + sizeof(trace_tlv_t) + msg.length)
        {
            trace_tlv_t *pTlv = (trace_tlv_t*)(stNetxPktBuffer.buffer_ptr + stNetxPktBuffer.data_len);
            pTlv->tag = TRACE_TYPE_PS_LAYER;
            pTlv->length = LOG_MSG_HEADER_LEN + msg.length;

            stNetxPktBuffer.data_len += sizeof(trace_tlv_t);
            
            memcpy(stNetxPktBuffer.buffer_ptr + stNetxPktBuffer.data_len,&msg,LOG_MSG_HEADER_LEN);
            stNetxPktBuffer.data_len += LOG_MSG_HEADER_LEN;
            
            //MsgBody is redefined as a count value for use
            u32 *pLayMsgCnt = (u32 *)(stNetxPktBuffer.buffer_ptr + stNetxPktBuffer.data_len - 4);
            *pLayMsgCnt = ++layMsgSendCnt;
            
            memcpy(stNetxPktBuffer.buffer_ptr + stNetxPktBuffer.data_len,msg.msgBody,msg.length);
            stNetxPktBuffer.data_len += msg.length;
            bufferIsFull = 0;
        }

        if (osalTimeGet() - firstTick > SEND_MAX_PENDING_TICKS || 1 == bufferIsFull)
        {
            trace_frame_head_t *pFrameHeader = (trace_frame_head_t *)stNetxPktBuffer.buffer_ptr;
            pFrameHeader->magicNum = 0x5a5a5a5a;
            pFrameHeader->length = stNetxPktBuffer.data_len;
            pFrameHeader->frameSeqNum = sendEthframeSeqNum++;

            #if defined(ZYNQ7S) || defined(ZYNQ7035)
            if (nv_getSdLogCtrlBitMap() & (1<<SD_LOG_CTRL_BIT_PS_LAYER))
            {
                sdcard_log_proc(LOG_TYPE_PS_LAYER,stNetxPktBuffer.buffer_ptr,stNetxPktBuffer.data_len);
            }    
            #endif
            //printf("send layer msg to host,len:%d,bufferIsFull:%d\r\n",pFrameHeader->length,bufferIsFull);
            if(exportSdLogisNotOnGoing())
            {
                net_sendPrintLogDataToAp(&stNetxPktBuffer);
            }
            else
            {
                nx_packet_release(stNetxPktBuffer.nx_packet_ref);
            }
            stNetxPktBuffer.buffer_ptr = NULL;
		    stNetxPktBuffer.data_len = 0;
        }

        if (1 == bufferIsFull)
        {
            //printf("layer msg bufferIsFull goto label\r\n");
            goto lastMsgHandler_label;
        }

        //printf("log msg rcv msg:0x%x\r\n",msg.msgId);

    free_continue:        
         /*Receiver needs to free the msgBody block into block pool.  */
        if (msg.msgBody)
        {
#ifdef MEMORY_POOL_USED
            SYS_MEM_DEALLOC((void *)msg.msgBody);
#else
            status = osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
            if(TX_SUCCESS == status)
            {
                //plLog(TRC, "Free msgBody status");
                msg.msgBody = TX_NULL;
            }
            else
            {
                plLog(ERR, "%s Free msgBody status:%u\r\n",__func__,status);
            }
#endif        
        }

    }
}
#endif
