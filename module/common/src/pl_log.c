
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
//#include <assert.h>

#include "pl_log.h"
#include "data_type_def.h"
#include "os_porting.h"
#include "ps_sw_config.h"
#include "msg.h"

#include   "pl_log.h"
#include "trace.h"
#include "tx_api.h"
u32 logPoolFailCnt = 0;
u32 logPostMsgFailCnt = 0;
u32 usbSendFailCnt = 0;
u32 netSendFailCnt = 0;

#define   DYNA_LOG_SIZE_ALLO           0

unsigned char logModuleCfg[MODULE_MAX] = {0};
unsigned char dspLogModuleCfg[DSP_MODULE_LAST] = {0};

//note?êo5 characters align for log output
const char* logLevel[] =
{
    "FATAL",
    "ERR  ",
    "WARN ",
    "INF  ",
    "DBG  ",
    "TRC  "
};

//Note:5 characters align for module name
const char* moduleId[MODULE_MAX] =
{
    "TxMac",
    "L1c  ",
    "L1cRx",
    "RxMac",
    "Nw   ",
    "Route",
    "Topo ",
    "MCtrl",
    "App  ",
    "Print",
    ///////////////////////// PHY Layer ///////////////////////////
    "DspHL",
    "DspUL",
    "DspDL",
    "DspCS",
    "DspMEA",
    "L1cWsTrace",
    "MailBox",
    "Timer",
    "Codec",
    "Mem  ",
    "Simu ",
    "Trace",
    "DBG  ",
    "AT   "
};

const char* dspModuleId[DSP_MODULE_LAST] =
{
    "GLMOD",
    "DLMOD",
    "HLMOD",
    "ULMOD",
    "CSMOD",
    "MEAMOD",
    "RFMOD",
    "TESTMOD"
};

void pl_logLevelInit()
{
    //set initial log level
    memset(logModuleCfg,INF,MODULE_MAX);
    memset(dspLogModuleCfg,DSP_INF,DSP_MODULE_LAST);
}

#define PL_LOG_BUFFER_RSV_CNT   (200)
static inline int printPoolBufferIsNotEmpty()
{
    if (logBuffPool_384.tx_block_pool_available < PL_LOG_BUFFER_RSV_CNT)
    {
        return 0;
    }

    return 1;
}


  _NO_INSTRUMENT_   
static int pl_vsnprintf(char *str, int size, const char *format, va_list ap)
{
    s32 ret;

    #ifdef WIN32
    ret = _vsnprintf_s(str, size, size, format, ap);  //ret = _vsnprintf_s(str,size,size2,format,ap);
    #else
    ret = vsnprintf(str, size, format, ap);
    #endif
    
    if(ret > size)
        return size;
    return ret;
}

  _NO_INSTRUMENT_   
static void postMessage(unsigned char src, unsigned char level, void* data, int len,int frontFlag)
{
    //unsigned int curTime;
    int status = 0;
    msg_head_struct_t msg = { 0 };

    if (data == TX_NULL)
    {
        return;
    }

    if(len <= 1)
    {
        osalBlockPutApi(data,__func__,__LINE__);
        return;
    }

    //curTime = 0; //(unsigned int)osalTimeGet();    ///< get the current time.

    msg.srcId = (src | (level << 8));         ///< src of log and log level
    msg.dstId = 0; //(curTime & 0xffff);           ///< low 16bit of time
    msg.msgId = 0; //((curTime >> 16) & 0xffff);   ///< high 16bit of time;
    msg.msgBody = (u32*)data;        ///< content of log
    msg.length = len;                         ///< len of log
    msg.timestamp = getLogRefTimestamp();//osalTimeGet();

    if (frontFlag)
    {
        status = osalQueueFrontSend(&printQ, (void*)&msg,MAX_FRONT_WAIT_TIME_MS/10);
    }
    else
    {
        if (1)//if (printPoolBufferIsNotEmpty())
        {
            status = osalQueuePost(&printQ, (void*)&msg);
        }
        else
        {
            status = TX_POOL_ERROR;
        }
    }

    if (status != TX_SUCCESS)
    {
        //printf("%s send printQ fail, status:%d ..... \n", __func__, status);
        logPostMsgFailCnt++;
        status = osalBlockPutApi((void*)data,__func__,__LINE__);
        if(TX_SUCCESS == status)
        {
            //printf("Free msgBody\r\n");
            msg.msgBody = TX_NULL;
        }
        else
        {
            //printf("put msgBody status:%u", status); //to do 0711
        }
    }
    return;
}

#ifdef PRINT_Q_SHORT_MSG_EN
static void postShortMessage(void* data, int len,int frontFlag)
{
  //unsigned int curTime;
  int status = 0;

  if (frontFlag)
  {
      status = osalQueueFrontSend(&printQ, (void*)&data,MAX_FRONT_WAIT_TIME_MS/10);
  }
  else
  {
      
        if (1)//if (printPoolBufferIsNotEmpty())
        {
            status = osalQueuePost(&printQ, (void*)&data);
        }
        else
        {
            status = TX_POOL_ERROR;
        }
  }
  
  if (status != TX_SUCCESS)
  {
      //printf("%s send printQ fail..... \n", __func__);
      logPostMsgFailCnt++;
	  osalBlockPutApi((void*)data,__func__,__LINE__);
  }
  
}
#endif

  //to format the print header
  u8 buf_head[10] = {0};
  _NO_INSTRUMENT_   
void pl_Log(const char *funcN, unsigned int line, unsigned char level, unsigned char logSrc, const char* fmt, ...)
{
    FUNCTION_TRACE;    
    //u8 off = 0;
    int status = 0;	
	int realLen = 0;
    char* buf = TX_NULL;
    int frontFlag = (MODULE_DBG == logSrc && FATAL == level)?(1):(0);
#ifdef TRACE_TO_ETH_NEW
    static u16 usMsgCount = 0;
#endif
#if defined(PS_HASH_PRINT_TO_UART) || defined(PS_HASH_PRINT_TO_ETH)
    //printf("error,%s should not call this function,fmt:%s\r\n",funcN,fmt);
    return;
#endif
	
    if (trace_getModuleLogStopFlag(MODULE_PS_PRINT_BIT) == 1)
    {
        return;
    }

    if(level > logModuleCfg[logSrc]){
        return;
    }

    if(!(BIT_MASK_GEN(level) & LOG_LEVEL_MASK)) 
        return;
    
    /*! When logBuffPool isn't created or task isn't created, use printf or uartSend to print directly logs.*/
    if(!logBuffPool_384.tx_block_pool_name)
    {
        char *moduleName = NULL;
		char tmp[MAX_LOG_SIZE] = { 0 };
        
        va_list args;
        va_start(args, fmt);

        realLen = pl_vsnprintf(tmp, MAX_LOG_SIZE-1, fmt, args);
        tmp[realLen] = 0;//this is not a must when realLen is less than 4094

        va_end(args);

        if (moduleId[logSrc - 1])
        {
            moduleName = (char*)moduleId[logSrc - 1];
        }
        else
        {
            moduleName = "NeedDef";
        }
        printf("%s: %s: %s \n",moduleName, logLevel[level - 1], tmp);

        return;
    }


    /*! log level is error!
    if((level < FATAL) || (level > TRC))
    {
        printf("Assert: error log level failed at: %s, %d. level:%u\n", __FILE__, __LINE__,level);
        return;    //need to add assert infos log.
    } */


	extern u8 trace_port;
    //u8 frame_len = 0;
#ifndef TRACE_TO_ETH_NEW	
    if(trace_port== IP_PORT)
    {
		extern u8 get_l1c_sfn();
		extern u8 get_l1c_sf(void);
		sprintf((char*)buf_head,"[%02d-%02d]",get_l1c_sfn(),get_l1c_sf());
	}
#endif

#if DYNA_LOG_SIZE_ALLO   //dynamic log buff allocation
    va_list args;
    va_start( args, fmt ); 
	realLen = vsnprintf(NULL, 0, fmt, args);	
	va_end(args);

	
	if(trace_port == IP_PORT)
		off = PS_LOG_OFFSET;
	if((realLen <= 0) || (realLen >(MAX_LOG_SIZE-off-5)))
    {
        printf("ERR, log size has exceeded MAX_LOG_SIZE-off! \n");
		return;
    }
    
    status = osalBlockGetApi((void **)&buf, LOG_BLOCK, realLen + off+ 5, 0, funcN, line);
	if(status != TX_SUCCESS)
    {
        //printf("%s get trace buffer fail..... \n", __func__);
        logPoolFailCnt++;
	    return;
    }

	/************************************************************************/
	/*	trace_head || len || SYSTEM_TICK || couter text || fram, subfram info || TRACE source,level ||trace*/

    if(trace_port == IP_PORT)
    {
		add_trace_head((u8*)buf,ARM_LOG,ASCII_STREAM);
		memcpy(buf+FRAME_FIELD_OFFSET,buf_head,FRAM_SUBFRAM_LEN);
		*(u16*)(buf+BLOCK_HEAD_LEN) = realLen + LEN_WITHOUT_HEADER;
        va_start( args, fmt );
		vsnprintf(buf+off, MAX_LOG_SIZE-PS_LOG_OFFSET-5, fmt, args);
		va_end(args);
		//write to buffer 4 bytes align.
		u8 pad = (4 - ((realLen + LEN_WITHOUT_HEADER ) & 0x03)) & 0X03;
		realLen += (PS_LOG_OFFSET+ pad);

	}
	else
	{
        va_start( args, fmt );
		realLen = vsnprintf(buf, MAX_LOG_SIZE-1, fmt, args);
		va_end(args);
	}

#else   //fixed buff size buffer

    if (frontFlag)
    {
        status = osalBlockGetApi((void **)&buf, LOG_BLOCK, MAX_LOG_SIZE-2, 0, funcN, line);
    }
    else
    {
        if (printPoolBufferIsNotEmpty())
        {
            status = osalBlockGetApi((void **)&buf, LOG_BLOCK, MAX_LOG_SIZE-2, 0, funcN, line);
        }
        else
        {
            status = TX_NO_MEMORY;
        }  
    }

	if(status != TX_SUCCESS)
    {
        //printf("%s get trace buffer fail..... \n", __func__);
        logPoolFailCnt++;
        return;
    }

	va_list args;
    if(trace_port == IP_PORT)
    {
        #ifdef TRACE_TO_ETH_NEW
        ps_print_head_t *pPrintHeader = (ps_print_head_t *)buf;
        pPrintHeader->stFrameHdr.frame = get_l1c_sfn();
        pPrintHeader->stFrameHdr.subframe = get_l1c_sf();
        pPrintHeader->stFrameHdr.superframe = get_l1c_superframe();
        pPrintHeader->level = level;
        pPrintHeader->moduleId = logSrc;
        pPrintHeader->timestamp = getLogRefTimestamp();//osalTimeGet();
        pPrintHeader->usMsgCount = ++usMsgCount;
        
        va_start( args, fmt ); 
		realLen = vsnprintf(buf + sizeof(ps_print_head_t), MAX_LOG_SIZE - sizeof(ps_print_head_t), fmt, args);
		va_end(args);

        realLen += sizeof(ps_print_head_t);
        #else
        va_start( args, fmt ); 
		realLen = vsnprintf(buf+PS_LOG_OFFSET, MAX_LOG_SIZE-PS_LOG_OFFSET-5, fmt, args);
		va_end(args);
		if((realLen > MAX_LOG_SIZE-PS_LOG_OFFSET-5) || ((realLen <= 0)))
		{
            osalBlockPutApi(buf,__func__,__LINE__);
		    printf("ERR, log size has exceeded MAX_LOG_SIZE-off! \n"); 
			return;
		}
		add_trace_head((u8*)buf,ARM_LOG,ASCII_STREAM);
		memcpy(buf+FRAME_FIELD_OFFSET,buf_head,FRAM_SUBFRAM_LEN);
		*(u16*)(buf+BLOCK_HEAD_LEN) = realLen + LEN_WITHOUT_HEADER;
		//write to buffer 4 bytes align.
		u8 pad = (4 - ((realLen + LEN_WITHOUT_HEADER) & 0x03)) & 0X03;
		realLen += (PS_LOG_OFFSET + pad);
        #endif
	}
	else
	{
        va_start( args, fmt );
		realLen = vsnprintf(buf, MAX_LOG_SIZE-1, fmt, args);
		va_end(args);
	}

	if((realLen <= 0) || (realLen >(MAX_LOG_SIZE-1)))
    {
        osalBlockPutApi(buf,__func__,__LINE__);
        printf("ERR, log size has exceeded MAX_LOG_SIZE-off! realLen:%d\n",realLen);
		return;
    }

#endif
    
    buf[realLen] = '\0';//this is not a must when realLen is less than 4094

    postMessage(logSrc, level, buf, realLen,frontFlag);    

    return;
}

// 从格式说明符推断参数类型
static ArgType infer_type(char specifier) {
    switch (specifier) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o':
            return TYPE_INT;
        case 's':
            return TYPE_STRING;
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G':
            return TYPE_DOUBLE;            
        case 'c':
            return TYPE_CHAR;
        case 'p':
            return TYPE_POINTER;
        default:
            return TYPE_INT;  // 默认处理
    }
}
extern const unsigned int log_format_code;


#ifndef NEW_HASH_FORMAT
void log_hash_proc(u8 level,u8 logSrc, u32 hashId,u8 paraCount,/*u8 formatParaCnt,*/const char* format,...)
{
    int realLen;
    char *pbuffer;
    u8 hdrLen,frontFlag;
    const char *p = format;
    char *pValueOffset;
    UINT status;
    PrintInfo *pstPrintInfo; //need define msgQSize
    int arg_count = paraCount;//(paraCount > formatParaCnt)?(formatParaCnt):(paraCount);

    /*
    if (paraCount != formatParaCnt)
    {
        printf("+++++fmt,para cnt is error,paraCount:%d != formatParaCnt:%d \r\n",paraCount,formatParaCnt);
    }
    */    
    if (trace_getModuleLogStopFlag(MODULE_PS_PRINT_BIT) == 1)
    {
        return;
    }

    if(level > logModuleCfg[logSrc]){
        return;
    }

    if(!(BIT_MASK_GEN(level) & LOG_LEVEL_MASK)) 
        return;

    frontFlag = (FATAL == level  && MODULE_DBG == logSrc)?(1):(0);

    //由于pstPrintInfo大小是动态可变的，后续申请 memory可以考虑按照最大申请，但使用是按照实际长度
    if (frontFlag)
    {
        status = osalBlockGetApi((void **)&pbuffer, LOG_BLOCK, MAX_LOG_SIZE, 0, __func__, __LINE__);
    }
    else
    {
        if (printPoolBufferIsNotEmpty())
        {
            status = osalBlockGetApi((void **)&pbuffer, LOG_BLOCK, MAX_LOG_SIZE, 0, __func__, __LINE__);
        }
        else
        {
            status = TX_NO_MEMORY;
        }  
    }
    

    if(status != TX_SUCCESS)
    {
        //printf("%s get trace buffer fail..... \n", __func__);
        logPoolFailCnt++;
        return;
    }


    #ifdef PRINT_Q_SHORT_MSG_EN
    hdrLen = sizeof(print_msg_head_struct_t);
    #else
    hdrLen = 0;
    #endif

    pstPrintInfo = (PrintInfo *)(pbuffer + hdrLen);

    pstPrintInfo->hashId = hashId;
    //pstPrintInfo->hashVerCode = log_format_code;
    
    pValueOffset = (char*)pstPrintInfo + sizeof(PrintInfo) + sizeof(ArgInfo)*arg_count;
    //由于需要预先分配保存参数的位置，所以必须先设定最大参数个数，如果解析出的个数与入参不同，那么应该是解析参数有问题
    pstPrintInfo->arg_count = arg_count;
    
    va_list args;
    va_start(args, format);
    
    // 解析格式字符串并获取参数
    p = format;
    int arg_index = 0;
    int type_max_size = 0;
    
    int ll_flag = 0;
    while (*p && arg_index < arg_count) {
        if (*p == '%') {
            p++;  // 跳过 %

            // 处理 "%%" 转义
            if (*p == '%')
            {
                p++;
                continue;
            }
            
            // 跳过标志、宽度、精度等修饰符
            while (*p == '#' || *p == '0' || *p == '-' || *p == ' ' || *p == '+') p++;
            if (*p == '*') p++; else while (*p >= '0' && *p <= '9') p++;
            if (*p == '.') {
                p++;
                if (*p == '*') p++; else while (*p >= '0' && *p <= '9') p++;
            }

            ll_flag = 0;
            // 处理长度修饰符 (h, l, ll, j, z, t, L)
            if (*p == 'h' || *p == 'l' || *p == 'j' || *p == 'z' || *p == 't' || *p == 'L') {
                p++;
                if (*p == 'l')   // 处理 ll
                {
                    p++;
                    ll_flag = 1;
                }
            }

            
            // 推断类型并获取参数
            ArgType type = infer_type(*p);
            if (ll_flag)
            {
                type = TYPE_LONGLONG;
            }
                
            pstPrintInfo->pArgInfo[arg_index].type = type;

            type_max_size = (TYPE_STRING == type)?(STR_MAX_SIZE):(8);

            if(pValueOffset - (char*)pstPrintInfo > MAX_LOG_SIZE - type_max_size - hdrLen)
            {
                printf("%s warn: buffer is less than requested\r\n",__func__);
                break;
            }
            
            switch (type) {
                case TYPE_INT:
                    *((int*)pValueOffset) = va_arg(args, int);
                    pstPrintInfo->pArgInfo[arg_index].valueOffset = pValueOffset - (char *)pstPrintInfo;
                    pValueOffset += 4;//sizeof(int);//just set length 4
                    break;
                
                case TYPE_STRING:
                {                    
                    char *arg_str = va_arg(args, char*);
                    int src_len,cpy_len;

                    src_len = strlen(arg_str);
                    cpy_len = (src_len <= STR_MAX_SIZE -1)?(src_len):(STR_MAX_SIZE -1);

                    memcpy(pValueOffset,arg_str,cpy_len);
                    
                    //由于解析时会直接按照字符串类型处理，所以此处需要增加结束符
                    pValueOffset[cpy_len++] = '\0';

                    if (cpy_len&0x3)
                    {
                        cpy_len = (cpy_len + 4)&(0xFFFFFFFC);
                    }
                            
                    pstPrintInfo->pArgInfo[arg_index].valueOffset = pValueOffset - (char *)pstPrintInfo;    
                    pValueOffset += cpy_len;
                }break;    
                    
                case TYPE_LONGLONG:
                    *((long long*)pValueOffset) = va_arg(args, long long);
                    pstPrintInfo->pArgInfo[arg_index].valueOffset = pValueOffset - (char *)pstPrintInfo;
                    pValueOffset += 8;//sizeof(long long);//just set length 8
                    break;
                case TYPE_DOUBLE:
                    *((double*)pValueOffset) = va_arg(args, double);
                    pstPrintInfo->pArgInfo[arg_index].valueOffset = pValueOffset - (char *)pstPrintInfo;
                    pValueOffset += 8;//sizeof(double);//just set length 8
                    break;                    
                case TYPE_CHAR:
                    // 注意：字符参数会被提升为int
                    *((int*)pValueOffset) = va_arg(args, int);
                    pstPrintInfo->pArgInfo[arg_index].valueOffset = pValueOffset - (char *)pstPrintInfo;
                    pValueOffset += 4;//sizeof(int);//just set length 4
                    break;
                case TYPE_POINTER:
                    *((u32*)pValueOffset) = (u32)va_arg(args, void*);
                    pstPrintInfo->pArgInfo[arg_index].valueOffset = pValueOffset - (char *)pstPrintInfo;
                    pValueOffset += 4;//sizeof(void*);//just set length 4
                  
                    break;

            }
            
            arg_index++;
        }
        p++;
    }
    
    va_end(args);

    pstPrintInfo->actual_count = arg_index;
    
    realLen = pValueOffset - (char *)pstPrintInfo + hdrLen;

    #ifdef PRINT_Q_SHORT_MSG_EN
    print_msg_head_struct_t *pstMsg = NULL;
    pstMsg = (print_msg_head_struct_t *)pbuffer;
    /* body指针用不到了*/

    pstMsg->moduleId = logSrc;
    pstMsg->level = level;
    pstMsg->timestamp = getLogRefTimestamp();//osalTimeGet();
    pstMsg->stFrameHdr.frame = get_l1c_sfn();
    pstMsg->stFrameHdr.subframe = get_l1c_sf();
    pstMsg->stFrameHdr.superframe = get_l1c_superframe();
    
    pstMsg->length = realLen - sizeof(print_msg_head_struct_t);
    
    postShortMessage(pbuffer, realLen,frontFlag);
    #else
    postMessage(logSrc, level, pstPrintInfo, realLen,frontFlag);
    #endif
   

}
#else
void log_hash_proc(u8 level,u8 logSrc, u32 hashId,u8 paraCount,/*u8 formatParaCnt,*/const char* format,...)
{
    int realLen;
    char *pBuffer;
    const char *p = format;
    char *pValueOffset;
    PrintInfoNew *pstPrintInfo; //need define msgQSize
    int arg_count = paraCount;//(paraCount > formatParaCnt)?(formatParaCnt):(paraCount);
    int paraStrCnt = 0;
    u8  aucParaStrLen[16];
    u8 hdrLen,frontFlag;
    UINT status;

    #define MAX_BUFFER_LEN MAX_LOG_SIZE

    /*
    if (paraCount != formatParaCnt)
    {
        printf("+++++fmt,para cnt is error,paraCount:%d != formatParaCnt:%d \r\n",paraCount,formatParaCnt);
    }
    */    
    if (trace_getModuleLogStopFlag(MODULE_PS_PRINT_BIT) == 1)
    {
        return;
    }

    if(level > logModuleCfg[logSrc]){
        return;
    }

    if(!(BIT_MASK_GEN(level) & LOG_LEVEL_MASK)) 
        return;

    frontFlag = (FATAL == level  && MODULE_DBG == logSrc)?(1):(0);

    //由于pstPrintInfo大小是动态可变的，后续申请 memory可以考虑按照最大申请，但使用是按照实际长度
    if (frontFlag)
    {
        status = osalBlockGetApi((void **)&pBuffer, LOG_BLOCK, MAX_LOG_SIZE, 0, __func__, __LINE__);
    }
    else
    {
        if (printPoolBufferIsNotEmpty())
        {
            status = osalBlockGetApi((void **)&pBuffer, LOG_BLOCK, MAX_LOG_SIZE, 0, __func__, __LINE__);
        }
        else
        {
            status = TX_NO_MEMORY;
        }  
    }
    

    if(status != TX_SUCCESS)
    {
        //printf("%s get trace buffer fail..... \n", __func__);
        logPoolFailCnt++;
        return;
    }


    #ifdef PRINT_Q_SHORT_MSG_EN
    hdrLen = sizeof(print_msg_head_struct_t);
    #else
    hdrLen = 0;
    #endif

    pstPrintInfo = (PrintInfoNew *)(pBuffer + hdrLen);
    pValueOffset = pBuffer + hdrLen + sizeof(PrintInfoNew);

    //printf("fmt:%s\r\n",format);
    
    va_list args;
    va_start(args, format);
    
    // 解析格式字符串并获取参数
    p = format;
    int arg_index = 0;    
    int ll_flag = 0;
    
    while (*p && arg_index < arg_count) {
        if (*p == '%') {
            p++;  // 跳过 %

            // 处理 "%%" 转义
            if (*p == '%')
            {
                p++;
                continue;
            }
            
            // 跳过标志、宽度、精度等修饰符
            while (*p == '#' || *p == '0' || *p == '-' || *p == ' ' || *p == '+') p++;
            if (*p == '*') p++; else while (*p >= '0' && *p <= '9') p++;
            if (*p == '.') {
                p++;
                if (*p == '*') p++; else while (*p >= '0' && *p <= '9') p++;
            }

            ll_flag = 0;
            // 处理长度修饰符 (h, l, ll, j, z, t, L)
            if (*p == 'h' || *p == 'l' || *p == 'j' || *p == 'z' || *p == 't' || *p == 'L') {
                p++;
                if (*p == 'l')   // 处理 ll
                {
                    p++;
                    ll_flag = 1;
                }
            }

            
            // 推断类型并获取参数
            ArgType type = infer_type(*p);
            if (ll_flag)
            {
                type = TYPE_LONGLONG;
            }
               
            int lenUsed = pValueOffset - pBuffer + paraStrCnt*sizeof(u8);
            int breakFlag = 0;
            
            switch (type) {
                case TYPE_INT:
                    if (lenUsed + 4 <= MAX_BUFFER_LEN)
                    {
                        *((int*)pValueOffset) = va_arg(args, int);                    
                        pValueOffset += 4;//sizeof(int);//just set length 4
                    }
                    else
                    {
                        breakFlag = 1;
                    }
                   
                    break;
                
                case TYPE_STRING:
                {                    
                    char *arg_str = va_arg(args, char*);
                    int src_len,cpy_len;
                    
                    if (NULL == arg_str)
                    {
                        arg_str = "<null>";
                    }
                    src_len = strlen(arg_str);
                    if (0 == src_len)
                    {
                        arg_str = "<len is 0>";
                        src_len = strlen(arg_str);
                    }
                    
                    //printf("h:0x%X,str:%s\r\n",hashId,arg_str);

                    //预留4个字节用于后续的 结束符和4字节对齐使用
                    #define RSV_FOR_ALIGNED4 (4)
                    if (lenUsed + src_len + 1/*this len size*/ <= (MAX_BUFFER_LEN - RSV_FOR_ALIGNED4))
                    {
                        cpy_len = src_len;
                    }
                    else 
                    {
                        if (lenUsed + 1 + 1/*this len size*/ <= (MAX_BUFFER_LEN - RSV_FOR_ALIGNED4))
                        {
                            //至少拷贝1个字节
                            cpy_len = (MAX_BUFFER_LEN - RSV_FOR_ALIGNED4) - lenUsed - 1;
                            //printf("WARN,real string len:%d,copyLen:%d\r\n",src_len,cpy_len);
                        }
                        else
                        {
                            breakFlag = 1;
                            cpy_len = 0;
                        }
                    }
                    
                    if (cpy_len)
                    {
                        //由于一个字节的最大能表示的长度是255，所以此处需定义最大长度
                        #define MAX_STR_PARA_LEN (251)

                        if(cpy_len > MAX_STR_PARA_LEN)
                        {
                            cpy_len = MAX_STR_PARA_LEN;
                        }
                        
                        //printf("cpy_len:%d,src_len:%d,lenUsed:%d\r\n",cpy_len,src_len,lenUsed);
                        memcpy(pValueOffset,arg_str,cpy_len);
                    
                        //由于解析时会直接按照字符串类型处理，所以此处需要增加结束符
                        pValueOffset[cpy_len++] = '\0';

                        if (cpy_len&0x3)
                        {
                            cpy_len = (cpy_len + 4)&(0xFFFFFFFC);
                        }

                        aucParaStrLen[paraStrCnt] = cpy_len;
                        paraStrCnt++;
                        
                        pValueOffset += cpy_len;
                    }

                    
                }break;    
                    
                case TYPE_LONGLONG:
                    if (lenUsed + 8 <= MAX_BUFFER_LEN)
                    {
                        *((long long*)pValueOffset) = va_arg(args, long long);
                        //printf("long long value:%llu\r\n",*((long long*)pValueOffset));
                        pValueOffset += 8;//sizeof(long long);//just set length 8
                    }
                    else
                    {
                        breakFlag = 1;
                    }
                    
                    break;
                case TYPE_DOUBLE:
                    if (lenUsed + 8 <= MAX_BUFFER_LEN)
                    {
                        *((double*)pValueOffset) = va_arg(args, double);                   
                        pValueOffset += 8;//sizeof(double);//just set length 8
                    }
                    else
                    {
                        breakFlag = 1;
                    }
                    break;                    
                case TYPE_CHAR:
                    if (lenUsed + 4 <= MAX_BUFFER_LEN)
                    {
                        // 注意：字符参数会被提升为int
                        *((int*)pValueOffset) = va_arg(args, int);                    
                        pValueOffset += 4;//sizeof(int);//just set length 4
                    }
                    else
                    {
                        breakFlag = 1;
                    }
                    break;
                case TYPE_POINTER:
                    if (lenUsed + 4 <= MAX_BUFFER_LEN)
                    {
                        *((u32*)pValueOffset) = (u32)va_arg(args, void*);                    
                        pValueOffset += 4;//sizeof(void*);//just set length 4
                    }
                    else
                    {
                        breakFlag = 1;
                    }
                  
                    break;
                default:
                    breakFlag = 1;

            }

            if (breakFlag)
            {
                //printf("WARN: buffer is less than requested,hashId:%08lX,curLen:%d,arg_index:%d\r\n",hashId,lenUsed,arg_index);
                break;
            }
                
            
            arg_index++;
            //printf("arg_index:%d,type:%d,len:%d\r\n",arg_index,type,pValueOffset - pBuffer);
        }
        p++;
    }
    
    va_end(args);

    pstPrintInfo->hashId = hashId;
    
    pstPrintInfo->str_count = paraStrCnt;
    //memcpy(&pstPrintInfo->auc_strLen[0],aucParaStrLen,paraStrCnt);
    for(int i = 0; i < paraStrCnt; i++)
    {
        *(pValueOffset + i) = aucParaStrLen[i];
    }
   
    pstPrintInfo->actual_count = arg_index;
    pstPrintInfo->arg_count = paraCount;
    
    realLen = pValueOffset - pBuffer + paraStrCnt*sizeof(u8);


    #ifdef PRINT_Q_SHORT_MSG_EN
    print_msg_head_struct_t *pstMsg = NULL;
    pstMsg = (print_msg_head_struct_t *)pBuffer;
    /* body指针用不到了*/

    pstMsg->moduleId = logSrc;
    pstMsg->level = level;
    pstMsg->timestamp = getLogRefTimestamp();//osalTimeGet();
    pstMsg->stFrameHdr.frame = get_l1c_sfn();
    pstMsg->stFrameHdr.subframe = get_l1c_sf();
    pstMsg->stFrameHdr.superframe = get_l1c_superframe();
    
    pstMsg->length = realLen - sizeof(print_msg_head_struct_t);
    
    postShortMessage(pBuffer, realLen,frontFlag);
    #else
    postMessage(logSrc, level, pstPrintInfo, realLen,frontFlag);
    #endif

}

#endif


OSAL_TASK               trace_control_Task;

#define PS_PRINT_PENDING_LOG_MIN_COUNT    (100)

#define TRACE_CONTROL_STACK_SIZE    (4096)
u8 traceControlStackBuffer[TRACE_CONTROL_STACK_SIZE];
TX_EVENT_FLAGS_GROUP    traceControlEvent;
atTraceCmd_t gstAtTraceCmd;

moduleLogStatus_t gst_psPrintLogStatus;
moduleLogStatus_t gst_psLayerMsgLogStatus;
moduleLogStatus_t gst_dspMsgLogStatus;
u32 gulModuleClearLogBitMap = 0;
u32 gulModuleQueryBitMap = 0;

u32 gulModuleStopBitMap_useOnce = 0;


u32 gulPsPrintClearPendingFlag = 0;
u32 gulPsLayerMsgClearPendingFlag = 0;
u32 gulDspLogClearPendingFlag = 0;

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
void trace_clearModulePendingLog()
{
    char text[128] = {'\0'};

    if (0 == gulModuleClearLogBitMap)
        return;
    
    if (gulModuleClearLogBitMap & (1 << MODULE_PS_PRINT_BIT) && log_getPendingPrintMsgCnt() > PS_PRINT_PENDING_LOG_MIN_COUNT) 
    {
        //clear ps print pending logs
        gulPsPrintClearPendingFlag = 1;
        while(gulPsPrintClearPendingFlag)
        {
            osalTaskSleep(50);
            sprintf(text, "\r\n psPrintMsg:%lu \r\n",log_getPendingPrintMsgCnt());
            AT_send_text(text, strlen(text));
            printf("Waiting for ps print_log:%lu clearing to complete.........\r\n",log_getPendingPrintMsgCnt());
        }
        
        //sprintf(text, "\r\nOK\r\n");
        //AT_send_text(text, strlen(text));
    }
    
    if (gulModuleClearLogBitMap & (1 << MODULE_PS_LAYER_MSG_BIT)) 
    {
        //clear ps layer pending logs
        gulPsLayerMsgClearPendingFlag = 1;

         sprintf(text, "\r\n psLayerMsg:%d \r\n",0); // to do
         AT_send_text(text, strlen(text));
         gulPsLayerMsgClearPendingFlag = 0;
    }
    
    if (gulModuleClearLogBitMap & (1 << MODULE_DSP_LOG_BIT)) 
    {
        //clear dsp pending logs
        gulDspLogClearPendingFlag = 1;
        
        sprintf(text, "\r\n DspMsg:%d \r\n",0); // to do
        AT_send_text(text, strlen(text));
        gulDspLogClearPendingFlag = 0;
    }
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
void trace_queryModulePendingLog()
{
    char text[128] = {'\0'};

    if (0 == gulModuleQueryBitMap)
        return;

    sprintf(text, "\r\n");

    if (gulModuleQueryBitMap & (1 << MODULE_PS_PRINT_BIT)) 
    {
        sprintf(&text[strlen(text)],"psPrintMsg:%lu ",log_getPendingPrintMsgCnt());
    }

    if (gulModuleQueryBitMap & (1 << MODULE_PS_LAYER_MSG_BIT)) 
    {
        sprintf(&text[strlen(text)],"psLayerMsg:%d ",0);
    }
    
    if (gulModuleQueryBitMap & (1 << MODULE_DSP_LOG_BIT)) 
    {
        sprintf(&text[strlen(text)],"DspMsg:%d",0);
    }
    sprintf(&text[strlen(text)], "\r\n");

    AT_send_text(text, strlen(text));
    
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
int trace_getModuleLogStopFlag(TRACE_MODULE_BIT_MAP module)
{
    if ( MODULE_PS_PRINT_BIT == module)
    {
        return gst_psPrintLogStatus.log_stop_flag;
    }

    if ( MODULE_PS_LAYER_MSG_BIT == module)
    {
        return gst_psLayerMsgLogStatus.log_stop_flag;
    }

    if ( MODULE_DSP_LOG_BIT == module)
    {
        return gst_dspMsgLogStatus.log_stop_flag;
    }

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
int trace_getModuleReportFlag(TRACE_MODULE_BIT_MAP module)
{
    if ( MODULE_PS_PRINT_BIT == module)
    {
        return gst_psPrintLogStatus.periodic_reportFlag;
    }

    if ( MODULE_PS_LAYER_MSG_BIT == module)
    {
        return gst_psLayerMsgLogStatus.periodic_reportFlag;
    }

    if ( MODULE_DSP_LOG_BIT == module)
    {
        return gst_dspMsgLogStatus.periodic_reportFlag;
    }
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
void setModuleStatusFlag(u32 mouleBitOffset,moduleLogStatus_t *pModuleLogStatus,u32 cmdBitMap)
{
    if (cmdBitMap & (1 << CMD_CLEAR_BIT))
    {
        //clear ps print pengding log
        gulModuleClearLogBitMap |= (1 << mouleBitOffset);
    }
    
    if (cmdBitMap & (1 << CMD_START_BIT))
    {
        pModuleLogStatus->log_stop_flag = 0;
    }
    
    if (cmdBitMap & (1 << CMD_QUERY_BIT))
    {
        //query pengding logs count
        gulModuleQueryBitMap |= (1 << mouleBitOffset);
    }

    if (cmdBitMap & (1 << CMD_STOP_BIT))
    {
        pModuleLogStatus->log_stop_flag = 1;

        gulModuleStopBitMap_useOnce |= (1 << mouleBitOffset);
    }
    
    if (cmdBitMap & (1 << CMD_PERIODIC_REPORT_BIT))
    {
        pModuleLogStatus->periodic_reportFlag = 1;
    }
    
    if (cmdBitMap & (1 << CMD_PERIODIC_STOP_BIT))
    {
        pModuleLogStatus->periodic_reportFlag = 0;
    }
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
void   traceControlTaskEntry(ul32 taskInPara)
{
    UINT status;
    ULONG receivedataflag;
    

    while(1)
    {
        status = tx_event_flags_get(&traceControlEvent, RECEIVED_AT_CMD_EVENT_FLAG, TX_OR_CLEAR, &receivedataflag, 100/* 1s */);
        if (status == TX_SUCCESS)
        {
            //new command 
            printf("%s moduleBitMap:0x%lx,cmdBitMap:0x%lx\r\n",__func__,gstAtTraceCmd.moduleBitMap,gstAtTraceCmd.cmdBitMap);
            gulModuleClearLogBitMap = 0;
            gulModuleQueryBitMap = 0;
            
            if (gstAtTraceCmd.moduleBitMap & (1 << MODULE_PS_PRINT_BIT)) 
            {
                setModuleStatusFlag(MODULE_PS_PRINT_BIT,&gst_psPrintLogStatus,gstAtTraceCmd.cmdBitMap);
            }
            
            if (gstAtTraceCmd.moduleBitMap & (1 << MODULE_PS_LAYER_MSG_BIT)) 
            {
                setModuleStatusFlag(MODULE_PS_LAYER_MSG_BIT,&gst_psLayerMsgLogStatus,gstAtTraceCmd.cmdBitMap);
            }
            
            if (gstAtTraceCmd.moduleBitMap & (1 << MODULE_DSP_LOG_BIT)) 
            {
                setModuleStatusFlag(MODULE_DSP_LOG_BIT,&gst_dspMsgLogStatus,gstAtTraceCmd.cmdBitMap);
            }

            //clear pending log
            trace_clearModulePendingLog();

            //query 
            trace_queryModulePendingLog();
        
        }
        else
        {
            //timer out
            char text[128] = {'\0'};
            int sendFlag = 0;
            
            sprintf(text, "\r\n");
            
            if (trace_getModuleReportFlag(MODULE_PS_PRINT_BIT))
            {
                sprintf(&text[strlen(text)],"psPrintMsg:%lu ",log_getPendingPrintMsgCnt());
                sendFlag = 1;
            }

            if (trace_getModuleReportFlag(MODULE_PS_LAYER_MSG_BIT))
            {
                sprintf(&text[strlen(text)],"psLayerMsg:%d ",0);
                sendFlag = 1;
            }

            if (trace_getModuleReportFlag(MODULE_DSP_LOG_BIT))
            {
                sprintf(&text[strlen(text)],"DspMsg:%d",0);
                sendFlag = 1;
                
            }
            if (sendFlag)
            {
                sprintf(&text[strlen(text)], "\r\n");
                AT_send_text(text, strlen(text));
            }

            if (gulModuleStopBitMap_useOnce)
            {
                int sendBitFlag = 0;
                int clearBitFlag = 0;
                
                sprintf(text, "\r\n");
                if (gulModuleStopBitMap_useOnce & (1 << MODULE_PS_PRINT_BIT))
                {
                    
                    if (0 == log_getPendingPrintMsgCnt())
                    {
                        sprintf(&text[strlen(text)],"psPrintMsg:000 ");
                        clearBitFlag  |= 1 << MODULE_PS_PRINT_BIT;
                    }
                    else
                    {
                        sprintf(&text[strlen(text)],"psPrintMsg:%lu ",log_getPendingPrintMsgCnt());
                    }

                    sendBitFlag |= 1 << MODULE_PS_PRINT_BIT;
                    
                }
                if (gulModuleStopBitMap_useOnce & (1 << MODULE_PS_LAYER_MSG_BIT))
                {
                   
                    if (1)
                    {
                        sprintf(&text[strlen(text)],"psLayerMsg:000 ");
                        clearBitFlag  |= 1 << MODULE_PS_LAYER_MSG_BIT;
                    }
                    else
                    {
                        sprintf(&text[strlen(text)],"psLayerMsg:%d ",0);
                    }
                    sendBitFlag |= 1 << MODULE_PS_LAYER_MSG_BIT;
                    
                }
                if (gulModuleStopBitMap_useOnce & (1 << MODULE_DSP_LOG_BIT))
                {
                    
                    if (1)
                    {
                        sprintf(&text[strlen(text)],"DspMsg:000 ");
                        clearBitFlag  |= 1 << MODULE_DSP_LOG_BIT;
                    }
                    else
                    {
                        sprintf(&text[strlen(text)],"DspMsg:%d",0);
                    }
                    sendBitFlag |= 1 << MODULE_DSP_LOG_BIT;
                }

                if (sendBitFlag > 0)
                {
                    sprintf(&text[strlen(text)], "\r\n");
                    AT_send_text(text, strlen(text));
                    if (clearBitFlag == sendBitFlag)
                        gulModuleStopBitMap_useOnce = 0;
                }
                
            }
            
        }
            
    }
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
void trace_control_init()
{
    static int traceCtrlInitFlag = 0;

    if (1 == traceCtrlInitFlag) 
        return;

    if (tx_event_flags_create(&traceControlEvent, "traceControlEvent") != TX_SUCCESS)
    {
        printf("%s flag create error\r\n",__func__);
        return;
    }

    if (osalTaskCreate(&trace_control_Task, "trace_control_Task", traceControlTaskEntry, (u32)0, traceControlStackBuffer, TRACE_CONTROL_STACK_SIZE, 15) != TX_SUCCESS)
    {
        printf("%s task create error\r\n",__func__);
        return;
    }
    
    traceCtrlInitFlag = 1;
}

void trace_cmdPorc(u32 moduleBitMap,u32 cmdBitMap)
{
    gstAtTraceCmd.moduleBitMap = moduleBitMap;
    gstAtTraceCmd.cmdBitMap = cmdBitMap;
    
    tx_event_flags_set(&traceControlEvent, RECEIVED_AT_CMD_EVENT_FLAG, TX_OR);
}

