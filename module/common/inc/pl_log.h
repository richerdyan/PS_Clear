#ifndef _PL_LOG_H_
#define _PL_LOG_H_

#include "os_porting.h"
#include "ps_sw_config.h"
#include "auto_generated_log_formats.h"
#include "msg.h"

#ifndef TRACE_TO_ETH_NEW
#define TRACE_TO_ETH_NEW
#endif



//#define PS_HASH_PRINT_TO_UART
#ifndef PS_HASH_PRINT_TO_UART
//#define PS_HASH_PRINT_TO_ETH
#endif


#define NEW_HASH_FORMAT


#ifdef PS_HASH_PRINT_TO_ETH
//when PS_HASH_PRINT_TO_ETH is defined,and  this marco must be defined
#define PRINT_Q_SHORT_MSG_EN
#else
//#define PRINT_Q_SHORT_MSG_EN
#endif

#define INDEPENDENT_LOG_SEND_THREAD

enum
{
    LOGOFF           = 0,      //no log
    FATAL         = 1,      //fetal err log
    ERR           = 2,      //err log
    WARN          = 3,      //warning log
    INF           = 4,      //normal infomation log
    DBG           = 5,      //dbg infomation log
    TRC           = 6,      //use to trace data and other log
};



typedef enum {
    //////////////////////////// MAC Layer ////////////////////////////////////////
    MODULE_TXMAC = 1,       //
    MODULE_L1C = 2,       //
    MODULE_L1CRX = 3,       //
    MODULE_RXMAC = 4,       //
    ///////////////////////////// NW Layer /////////////////////////////////////////
    MODULE_NW = 5,      //2
    MODULE_ROUTE = 6,      //
    MODULE_TOPO = 7,       //4
    MODULE_MC = 8,      //1
    MODULE_APP = 9,
    MODULE_PRINT = 10,

    /////////////////////////// PHY Layer ////////////////////////////////////////
    MODULE_DSP_HL       = 11,  
    MODULE_DSP_UL       = 12 ,  
    MODULE_DSP_DL       = 13,  
    MODULE_DSP_CS       = 14,  
    MODULE_DSP_MEA      = 15, 
    MODULE_L1C_WSTRACE  = 16,

    MODULE_MAILBOX      = 17,  
    MODULE_TIMER        = 18,

    MODULE_CODEC    = 19,
    MODULE_MEMORY   = 20,
    MODULE_SIMU     = 21,
    MODULE_TRACE    = 22,
	MODULE_DBG      = 23,
	
    MODULE_AT       = 24,

    MODULE_MAX
}SON_MODULE_E;


//dsp log level definition,must be same with definition in dsp code
typedef enum
{
    DSP_OFF          = 0,
    DSP_FATAL        = 1,
    DSP_ERR          = 2,
    DSP_WARN         = 3,
    DSP_INF          = 4,
    DSP_DEBUG        = 5,
    DSP_TRACE        = 6,
    DSP_NOT_USE      = 7,
    DSP_LogLevelLast = 8
}DSP_LOG_LEVEL_ENUM;

//dsp module definition,must be same with definition in dsp code
typedef enum 
{
    DSP_MODULE_GLMOD  = 0,
    DSP_MODULE_DLMOD  = 1,
    DSP_MODULE_HLMOD  = 2,
    DSP_MODULE_ULMOD  = 3,
    DSP_MODULE_CSMOD  = 4,
    DSP_MODULE_MEAMOD = 5,
    DSP_MODULE_RFMOD  = 6,
    DSP_MODULE_TESTMOD= 7,
    DSP_MODULE_LAST   = 8
}DSP_LOG_MOD_ENUM;

extern const char* logLevel[];
extern const char* moduleId[MODULE_MAX];
extern unsigned char logModuleCfg[MODULE_MAX];
extern unsigned char dspLogModuleCfg[DSP_MODULE_LAST];
extern const char* dspModuleId[DSP_MODULE_LAST];

enum log_src
{
    ARM_LOG = 1,
    DSP_LOG,
    TRACE_LOG,
    AT_LOG
};

#define RECEIVED_AT_CMD_EVENT_FLAG                   0x01

typedef struct
{
    u32 moduleBitMap;   //moduleBitMap: bit0:ps print bit1:ps layer msg bit2:dsp log
    u32 cmdBitMap;      //cmdBitMap: bit0:clear,bit1:start logging,bit2:query logging,bit3:stop logging,bit4:periodic reporting start,bit5:periodic reporting stop
}atTraceCmd_t ;
typedef struct
{
    u32 log_stop_flag;
    u32 periodic_reportFlag;
}moduleLogStatus_t;



typedef enum 
{
    MODULE_PS_PRINT_BIT        = 0,
    MODULE_PS_LAYER_MSG_BIT    = 1,
    MODULE_DSP_LOG_BIT         = 2,
    MODULE_BIT_INVALID
}TRACE_MODULE_BIT_MAP;

typedef enum 
{
    CMD_CLEAR_BIT               = 0,
    CMD_START_BIT               = 1,
    CMD_QUERY_BIT               = 2,
    CMD_STOP_BIT                = 3,
    CMD_PERIODIC_REPORT_BIT     = 4,
    CMD_PERIODIC_STOP_BIT       = 5,
    CMD_BIT_INVALID
}TRACE_CMD_BIT_MAP;



#if 0     ///< only use in low speed trace port, such as printf or uart printf.
#define is_target_side() true
#define COPYSEND(...)
#define isUnderTest(x) false
#else    ///< for high speed output port, need to redefine.
#endif


//#define FUNCTION_TRACE CTrace trace(__PRETTY_FUNCTION__,__FILE__,__LINE__)
#define FUNCTION_TRACE 

#ifndef THIS_MODULE
#define THIS_MODULE MODULE_DBG
#endif

#ifndef THIS_LOG_MODULE 
#define THIS_LOG_MODULE THIS_MODULE
#endif

#define PRINT(...)          //printf    //uartSend //to do 0711

void log_hash_proc(u8 level,u8 logSrc, u32 hashId,u8 paraCount,/*u8 formatParaCnt,*/const char* format,...);

#define plLog(level, format, ...)    pl_Log(__func__, __LINE__, level, THIS_LOG_MODULE, format, ## __VA_ARGS__)

#ifdef PS_HASH_PRINT_TO_UART
#define log_hash(level,hashId,paraCount,formatParaCnt,hashCode,format, ...) do { \
    log_hash_proc(level, THIS_LOG_MODULE,hashId,paraCount,format,## __VA_ARGS__);\
}while(0)
#else
#define log_hash(level,hashId,paraCount,formatParaCnt,hashCode,format, ...) do { \
    log_hash_proc(level, THIS_LOG_MODULE,hashCode,paraCount,format,## __VA_ARGS__);\
}while(0)

#endif

#define MAX_FRONT_WAIT_TIME_MS     (10000)
#define IDLE_TASK_WAIT_CLEAR_MS    (MAX_FRONT_WAIT_TIME_MS + 2000)
//PS cannot access low addresses, this can trigger an exception
#define ASSERT_ABORT(X) \
{\
    if(!(X)) *((volatile u32 *)(0x2000000)) = 0x55aa55aa; \
}

void pl_logLevelInit();


void pl_Log(const char* funcN, unsigned int line, unsigned char level, unsigned char logSrc, const char* fmt, ...);

u32 log_getPendingPrintMsgCnt();
void trace_control_init();
void trace_cmdPorc(u32 moduleBitMap,u32 cmdBitMap);
extern void AT_send_text(char * pu8text, u32 u8len);
int trace_getModuleLogStopFlag(TRACE_MODULE_BIT_MAP module);

#define STR_MAX_SIZE    (128)
#define MAX_PARA_COUNT  (8)
typedef enum {
    TYPE_INT,
    TYPE_DOUBLE,
    TYPE_STRING,
    TYPE_CHAR,
    TYPE_POINTER,
    TYPE_LONGLONG
} ArgType;

typedef union {
    int i;
    double d;
    char *s;
    char c;
    void *p;
} ArgValue;

typedef struct {
    u8 type;
    u8 rsv;
    u16 valueOffset;
}ArgInfo;

#pragma warning(push)
#pragma warning(disable:4200)

typedef struct {
    u32 hashId;
    //u32 hashVerCode;
    u16 arg_count;
    u16 actual_count;
    ArgInfo pArgInfo[0];
} PrintInfo;

typedef struct {
    u32 hashId;
    u8 str_count;
    u8 actual_count;
    u8 arg_count;
    u8 rsv;
    //u8 auc_strLen[0];//为了节省空间字符串参数长度信息放到数据的末尾部分
} PrintInfoNew;

#pragma warning(pop)

typedef struct print_msg
{
    u8    moduleId;
    u8    level;
    u16   length;
    u32   timestamp;
    frame_head_t stFrameHdr;
}print_msg_head_struct_t;


#endif

