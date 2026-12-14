#ifndef UTILITIESDEF_H
#define UTILITIESDEF_H
#include "sys_common.h"
#include "nw_config.h"
#ifndef WIN32
#include "global_types.h"
#endif

#ifdef WIN32
#ifndef PC_TEST
#define PC_TEST
#endif
#endif

#define  MAX_SLICE_NUM_PER_HARQ     10

// #define MAX_HARQ_PROC_NUM 32
#define MAX_HARQ_PROC_NUM 64

#define INVALID_HARQ_ID        (MAX_HARQ_PROC_NUM-1)
#define HARQ_TIMEOUT_SUBFRAME (80) //TODO
#define MAX_HARQ_RETX_NUM (4)
#define HARQ_TIMEOUT_MAX (MAX_HARQ_RETX_NUM * HARQ_TIMEOUT_SUBFRAME)

#define INVALID_NODE_ID 0 
#define MIN_NODE_ID 1 
#define MAX_NODE_ID  (CONFIG_MAX_NODE_NUM)  //32
#define BROADCAST_NODE_ID 0X3F

#define L1_INVALID_U64  0xFFFFFFFFFFFFFFFF
#define L1_INVALID_S64  0x7FFFFFFFFFFFFFFF
#define L1_HARQ_CQI_MSK 0x8000000000000000

#define TLV_INVALID_U8 0xFF
#define TLV_INVALID_S8 0x7F
#define TLV_INVALID_U16 0xFFFF
#define TLV_INVALID_S16 0x7FFF
#define TLV_INVALID_U32 0xFFFFFFFF
#define TLV_INVALID_S32 0x7FFFFFFF
#define TLV_INVALID_3   0x0000
#define TLV_CFG_MAX_NUM 100

#define L1_INVALID_U8 TLV_INVALID_U8
#define L1_INVALID_S8 TLV_INVALID_S8  
#define L1_INVALID_U16 TLV_INVALID_U16  
#define L1_INVALID_S16 TLV_INVALID_S16  
#define L1_INVALID_U32 TLV_INVALID_U32  
#define L1_INVALID_S32 TLV_INVALID_S32  


#define MAX_RX_POWER 140
#define MAX_MCS_INDEX   31
#define NODE_SEARCH_SUCCESS 0
#define NODE_SEARCH_FAILURE 1
#define DSP_STOP_SUCCESS 0
#define DSP_STOP_FAILURE 1
#define PHY_ERR_AFC_ABNORMAL_STATE 1
#define PHY_ERR_CONFIG_ERROR 2
//#define CRC_SUCCESS 0


#define MAX_TX_DATA_SIZE 9000

#ifndef PC_TEST
#define TBYTE_END_TRANS(X) ((((X)<<8)&0xFF00) | (((X)>>8)&0xFF))
#else
#define TBYTE_END_TRANS(X) (X)
#endif
#define FBYTE_END_TRANS(X) ((((X)<<24)&0xFF000000) | (((X)<<8)&0xFF0000) | (((X)>>8)&0xFF00) | (((X)>>24)&0xFF))
#define MAX_SUBFRAME_NUM 10
#define MAX_FRAME_NUM 32
#define INVALID_VALUE_U8 0xFF


#define pl_memcpy memcpy
#define pl_memset memset

// ====================== helper ======================
#define _CONCAT(a, b) a##b
#define CONCAT(a, b) _CONCAT(a, b)
#define _ARG_U32(x) ((u32)(x))

typedef struct ValueChangeTracker {
    u32 param_count;
    u32* previous_values;
    BOOL (*pTracker)(struct ValueChangeTracker*, ...);
} ValueChangeTracker;

/**************************
  Usage:
  ValueChangeTracker* tracker;
  PREP_TRACKER_U32(3, tracker)
  BOOL display = tracker->pTracker(tracker, _ARG_U32(a), _ARG_U32(b),  _ARG_U32(c));
**************************/

// Key: catch line first and then use the fixed line to implement the function.
#define PREP_TRACKER_U32(num, pOut) \
    do { \
        static u32 CONCAT(prev_values_, __LINE__)[num] = {0}; \
        static ValueChangeTracker CONCAT(tempVct_, __LINE__) = { \
            .param_count = num, \
            .previous_values = CONCAT(prev_values_, __LINE__), \
            .pTracker = generic_u32_tracker \
        }; \
        (pOut) = &CONCAT(tempVct_, __LINE__); \
    } while(0)


typedef enum
{
    BEACON_SUBFRAME = 0x00,
    CONTROL_SUBFRAME,
    DATA_SUBFRAME,
    SUBFRAME_WITHOUT_DATA
}subframe_data_type;

typedef enum {
    ACK = 0,
    NACK_SOFTBIT_SAVE, 
    NACK_NO_SOFTBIT_SAVE,
    DTX
}Harq_Feedback_Status;

typedef enum {
    PDU_EMPTY,
    PDU_BEACON,//ONE TB
    PDU_CONTROL,//ONE TB
    PDU_DATA_ONLY//ONE OR TWO TB
}Pdu_Buffer_Type;


typedef enum {
    PDU_CLEAR,//INIT STATUS/L1C HAS SENT THE PDUBUFFER
    PDU_SETED,//TX HAS FILLED THE PDU BUFFER, WAIT L1C SEND
    PDU_DELAY//L1C HAS NOT SENT THE PDUBUFFER,IT'S TIME FOR TX FILL,NOT FILL NEW PDU,WAIT LAST BUFFER SEND
}Pdu_Buffer_Status;


typedef enum {//todo
    HARQ_FREE = 0,//harq proc is not used, can 
    HARQ_WAIT_FEEDBACK,
    HARQ_WAIT_RETX
}Harq_Process_Status;


typedef enum {
    TA_BY_RA,
    TA_BY_NW_SYNC
}ta_type;

typedef enum
{
    ERR_TATYPE= 0,
    TYPE0 = 0x1,//TA TYPE 0 rbg bit map
    TYPE2 = 0x2,//TA TYPE 2, use RIV to indicate rbstart and rb number
    TYPE0AND2 =0x3 //both type are supported
}TX_ALLOC_TYPE_CONFIG;

typedef enum {
    BEGIN_ERRCODE = 0,
    DSP_START_FAIL, 
    NO_NEIGHBORNODE_FOUND,
    RA_TIME_OUT,
    MSG4_TIMEOUT,
    INVALID_ERROR_CODE = 255
}dsp_error_code;



typedef enum
{
    DCI_TYPE_R1 = 0x00,
    DCI_TYPE_R2,
    DCI_TYPE_S
}DCI_type;

typedef enum
{
    RX_STABLE_MODE =0,
    RX_RA_MODE
}rx_mode;


typedef enum {
    NODE_SEARCH_STOP = 0,
    NODE_SEARCH_START = 1    
}node_search_flag;

typedef enum {
    NS_INIT_SEARCH = 0,
    NS_SPECIFIED_DETECTION,
    NS_SPECIFIED_SEARCH,
    NS_DETECTION
}node_search_type;

typedef enum {
    NORMAL_RESET = 0,//include init node search
    ALL_NODES_LOST = 1    
}reset_cause;

//todo
typedef struct {
    unsigned int feedbackbitmap;
    unsigned int harqfeedback[31*2];
}special_psch_payload;//node_rx.ind from fpga

typedef union {    
    unsigned char measBitmap;   
struct    
    {       
    /*1st byte*/        
    unsigned char cqi_ri : 1;        
    unsigned char snr : 1;        
    unsigned char rssi : 1;        
    unsigned char rsrp : 1;        
    unsigned char rxWinAdj : 1;        
    unsigned char mcs : 1;
    unsigned char reserved : 2;    
    };
}measure_bitmap_t;
#endif

