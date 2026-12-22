/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _MAC_RLC_COMMON_H_
#define _MAC_RLC_COMMON_H_

#ifndef WIN32
#include "global_types.h"
#endif
#include "data_type_def.h"
#include "sys_common.h"
#include "mac_common.h"
#include "ps_sw_config.h"
#include "psinterface.h"
#include "node_infos_base.h"


#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>


#ifdef __cplusplus
extern "C" {
#endif

#define nodeIdToIndex(nodeId) ((nodeId)-1)
#define RXMAC_ASSERT  assert

// #define RLC_STD_MEM_ALLOCATION

#define STRINGIFY(x) #x
#define TO_STRING(x) STRINGIFY(x)
#define CHECK_SIZE(type, expected) \
    _Static_assert(sizeof(type) == (expected), \
    #type " size must be " #expected ", please check " TO_STRING(sizeof(type)));

typedef int STATUS;
typedef unsigned long DWORD;
typedef unsigned short WORD;
typedef char CHAR;

#ifdef WIN32
typedef int S32;
typedef char S8;
typedef short S16;
typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned long U32;
#endif
typedef float					F32;
typedef unsigned long long		U64;

#if 0
typedef void* PTIMER;


typedef struct timer
{
        PTIMER handle;
        unsigned char cyc;
        unsigned int index;
}timer;
#endif 

#define pl_l2_malloc_ul pl_malloc
#define pl_l2_free_ul(p) pl_l2_free_com(p)

#ifdef WIN32
#define pl_l2_malloc_dl pl_malloc
#define pl_l2_free_dl(p) pl_l2_free_com(p)
#else
#define pl_l2_malloc_dl rx_rlc_malloc
#define pl_l2_free_dl(p) rx_rlc_free(p)
#endif

#define pl_malloc			malloc
#define pl_free(x)			if(x){free((void*)x);}
#define pl_realloc			realloc


#define pl_l2_free_com(p)\
{\
    if(p)\
    {\
        pl_free(p);\
    }\
}\

#define pl_memcpy memcpy
#define pl_memset memset


#define pl_mlog(...)
#define pl_log plLog

#define RE_ORDER_TIM_INTV               10        //unit: ms, reorder timer interval
#define RLC_STATUS_PDU_MIN_LEN          2
#define RLC_PDU_MIN_LEN                 2 /*min length of status pdu and UM 5 bit pdu*/
#define RLC_PDU_FIXED_UM_HDR_LEN     7 
#define RLC_PDU_FIXED_AM_HDR_LEN     7  
#define RLC_PDU_FIXED_HDR_LEN_BIT 16
#define RLC_PDU_FIXED_ONE_MAC_LEN 6
#define RLC_PDU_FIXED_MAC_LEN            12
#define RLC_PDU_SEG_FIXED_HDR_LEN            4
#define RLC_PDU_SEG_FIXED_HDR_LEN_BIT        32
#define RLC_STATUS_PDU_FIXED_HDR_LEN_BIT     4

#define RLC_PDU_E_LI_FIELD_BIT_LEN          12
#define RLC_AM_RF_SEG           1  /*RF == 1*/
#define RLC_AM_RF_PDU           0  /*RF == 0*/

#define RLC_MAX_LI_VALUE                    2047
#define RLC_SO_MINIMUM     0x0000
#define RLC_SO_MAXIMUM     0x7FFF
#define RLC_PDCP_OFFSET     64 

#define TID_REORDER 0  //timer id for reordering
#define REORDERING_TIMER_DURATION    300    //5000ms for t-reordering
#define REORDERING_TIMER_DURATION_UM 500    //5000ms for t-reordering
#define TIMER_TRUE 1
#define TIMER_FALSE 0

#define AM_DUMMY_PROC_TRUE 1
#define AM_DUMMY_PROC_FALSE 0

#define TIMER_SUCCESS  0
typedef enum
{
    L2_FLAG_INVALID = 0,
    L2_FLAG_VALID
}L2_FLAG_VALUE_E;
typedef    enum
{
    RLC_UM_MODE = 0,
    RLC_AM_MODE = 1,
    RLC_BUTT_MODE
}RLC_MODE_E;

typedef enum
{
    DRLC_SUCC = 0,

    DRLC_ERR_MALLOC_FAIL = 3000,
    DRLC_ERR_INPUT_NULL_PTR,
    DRLC_ERR_RET_VALUE_MISMATCH,
    DRLC_ERR_NULL_PDU,
    DRLC_ERR_NULL_SEG,
    DRLC_ERR_PDU_LEN, //+5
    DRLC_ERR_SO_END,
    DRLC_ERR_ZERO_PDU_LEN,
    DRLC_ERR_LCID_EXCEED_MAX_VALUE,
    DRLC_ERR_TBL_INDEX_INVALID,
    DRLC_ERR_TBL_NOT_IN_USE,  //+10
    DRLC_ERR_INVALID_MODE,
    DRLC_ERR_WRONG_RB_TBL,
    DRLC_ERR_SEG_NUM_MISMATCH,
    DRLC_ERR_PDU_NUM_MISMATCH,
    DRLC_ERR_LI_NUM_HUGE,  //+15
    DRLC_ERR_RF_LSF_SOSTART_MISMATCH,
    DRLC_ERR_DISCARD_LEN,
    DRLC_ERR_NULL_PDU_LIST,
    DRLC_ERR_LIST_NODE_INFO,
    DRLC_ERR_PDU_NOT_IN_LIST, //+20
    DRLC_ERR_REASMB_PDU,
    DRLC_ERR_REASMB_LEN,
    DRLC_ERR_SEG_FI,
    DRLC_ERR_PDU_FI,
    DRLC_ERR_RB_SUSPEND, //+25
    DRLC_ERR_DUP_PDU,
    DRLC_ERR_DUP_SEG,
    DRLC_ERR_RB_INVALID,
    DRLC_ERR_MAX_NACK_NUM,
    DRLC_ERR_REESTABLISH_RANGE,//+30
    DRLC_ERR_RELEASE_RANGE,
    DRLC_ERR_SUSPEND_RANGE,
    DRLC_ERR_RESUME_RANGE,
    DRLC_ERR_ACTION_TYPE,
    DRLC_ERR_CFG_RB_NUM, //+35
    DRLC_ERR_CFG_DRB_ID,
    DRLC_ERR_CFG_SRB_ID,
    DRLC_ERR_CFG_LC_ID,
    DRLC_ERR_RECFG_LC_ID,
    DRLC_ERR_RECFG_LC_TYPE, //+40
    DRLC_ERR_CFG_LCG_ID,
    DRLC_ERR_RECFG_LCG_ID,
    DRLC_ERR_CFG_RLC_MODE_NOT_PRESENT,
    DRLC_ERR_RECFG_RLC_MODE,
    DRLC_ERR_RB_TBL_IDX,  //+45
    DRLC_ERR_DRB_ID,
    DRLC_ERR_SRB_ID,
    DRLC_ERR_RB_TYPE,
    DRLC_ERR_TRANSFER_MODE,
    DRLC_ERR_TIMER_ID,  //+50
    DRLC_ERR_NO_NEED_UPDATE_VRUR,
    DRLC_ERR_VRUX,
    DRLC_ERR_CFG_DRB_TBL_IDX_EXHAUST,
    DRLC_ERR_FREE_NULL_PDU,
    DRLC_ERR_ITERM_BIT_OFFSET,  //+55
    DRLC_ERR_ITERM_FIELD_BIT_LEN,
    DRLC_ERR_UPTO_MAX_NACK_NUM,
    DRLC_ERR_STATUS_PDU_LEN,
    DRLC_ERR_STATUS_NACK_SN_OVER_RANGE,
    DRLC_ERR_STATUS_PDU_SO,  //+60
    DRLC_ERR_RECFG_RLC_UM_SN,
    DRLC_ERR_STATUS_NACK_SN_OUT_ORDER,
    DRLC_ERR_STATUS_PDU_NACK_SN_DUP,
    DRLC_ERR_CFG_LCID_NOT_PRESENT,
    DRLC_ERR_CFG_RLC_MODE,  //+65
    DRLC_ERR_SDU_LEN_FAIL,
    DRLC_ERR_RSV1_VALUE,
    DRLC_ERR_CFG_DUP_LC_ID,
    DRLC_ERR_CFG_DUP_DRB_ID,
    DRLC_ERR_STATUS_CPT, //+70
    DRLC_ERR_RSV_SDU_NUM,
    DRLC_ERR_FIND_AB_PDU,
    DRLC_ERR_LACK_AB_REF_PDU,
    DRLC_ERR_AB_REF_PDU_NUM,
    DRLC_ERR_COLLECT_NULL_AB_REF_PDU, //+75
    DRLC_ERR_NOT_IN_DUP_WINDOW,
    DRLC_ERR_RLC_MODE_MISMATCH,
    DRLC_ERR_INVALID_NODE_ID,

    DRLC_ERR_CFG_RLC_UM_SN,
    DRLC_ERR_PDU_LIST_EXCEPTION,
    DRLC_ERR_MAXIMUM_VALUE /*add error code before this value*/
}DRLC_RETURN_VALUE_TYPE_ENUM;


#define   L2_MIN(X,Y)        (((X)<(Y))?(X): (Y))

#define   L2_DIFF_MOD(X,Y,Z)       (((X)<(Y))?(((X)-(Y))+(Z)): ((X)-(Y)))

#define   L2_CONVERT_BIT_TO_BYTE(BitLen) (((BitLen) + 7) >> 3)

#define RLC_MAX_RETX_PDU_NUM    10           /*经验值，可能需要调整*/
#define RLC_AM_MAX_NACK_NUM     512          /*经验值，可能需要调整*/
#define MAX_DL_RLC_SDU_NUM_IN_RLC_PDU_PROTOCOL 64    /*协议规定的下行PDU中SDU的最大个数*/
#define RLC_AM_RF_PDU           0  /*RF == 0*/
#define RLC_AM_COMPLETED_PDU    1  /*CF == 1*/
#define RLC_AM_INCOMPLETED_PDU  0  /*CF == 0*/
#ifdef PC_TEST
#define RLC_BIT_WINDOW_SIZE (128)  /*10bit sn, used in UM and AM*/
#else
#define RLC_BIT_WINDOW_SIZE (128)  /*10bit sn, used in UM and AM*/
#endif
#define RLC_REORDER_WINDOW_SIZE   512
#define RLC_BIT_SN_MODULUS   1024     /*10bit sn, used in UM and AM*/
#define RLC_MAX_MALLOC_SDU_LEN   MAX_SDU_SIZE
#define RLC_MAX_SDU_LEN         8190  /*旧版本采用经验值2048,*/
/*现调整为协议规定的值8188+2*/

#define RLC_REORDER_WINDOW_SIZE_UM   1024
#define RLC_BIT_SN_MODULUS_UM        (UM_SEND_SN_MSK + 1)     /*10bit sn, used in UM and AM*/


/*PDU Head mask defintion*/
#define RLC_AM_PDU_DC_MASK              0x80
#define RLC_AM_PDU_RF_MASK              0x40
#define RLC_AM_PDU_POLL_MASK            0x20
#define RLC_AM_PDU_FI_MASK              0xC0
#define RLC_UM_PDU_MAC_MASK               0x80 /* Extensin in fixed head*/
#define RLC_AM_PDU_MAC_MASK               0x08 /* Extensin in fixed head*/
#define RLC_AM_PDU_SN_HIGH_MASK         0x3F

#define RLC_PDU_SOURCE_NODEID_MASK         0xFC
#define RLC_PDU_DES_NODEID_HIGH_MASK         0x03
#define RLC_PDU_ORG_SN_HIGH_MASK         0x0F //0x08
#define RLC_PDU_TOTAL_JUMP_CNT_HIGH_MASK 0x03
#define RLC_PDU_REMAINED_JUMP_CNT_MASK   0x1F 
#define RLC_AM_PDU_SN_LOW_MASK          0xF0
#define RLC_PDU_DES_NODEID_LOW_MASK          0xF0
#define RLC_PDU_ORG_SN_LOW_MASK          0xFC
#define RLC_PDU_TOTAL_JUMP_CNT_LOW_MASK 0xE0
#define RLC_AM_PDU_LSF_MASK             0x80
#define RLC_AM_PDU_SO_START_HIGH_MASK   0x7F
#define RLC_AM_PDU_SO_START_LOW_MASK    0xFF

#define RLC_PDU_E_1_MASK             0x80  /* extension 1(odd E) in extension head*/
#define RLC_PDU_LI_ODD_HIGH_MASK     0x7F
#define RLC_PDU_LI_ODD_LOW_MASK      0xF0
#define RLC_PDU_E_2_MASK             0x08  /* extension 2(even E) in extension head*/
#define RLC_PDU_LI_EVEN_HIGH_MASK    0x07
#define RLC_PDU_LI_EVEN_LOW_MASK     0xFF

#define RLC_AM_PDU_ACK_SN_HIGH_MASK     0x0F
#define RLC_AM_PDU_ACK_SN_LOW_MASK      0xFC
/*PDU Head bit offset defintion*/
#define RLC_AM_PDU_DC_BIT_OFFSET            7
#define RLC_AM_PDU_RF_BIT_OFFSET            6
#define RLC_AM_PDU_POLL_BIT_OFFSET          5
#define RLC_AM_PDU_FI_BIT_OFFSET            6
#define RLC_UM_PDU_MAC_BIT_OFFSET             7 /* Extensin in fixed head*/
#define RLC_AM_PDU_MAC_BIT_OFFSET             3 /* Extensin in fixed head*/
#define RLC_AM_PDU_SN_LOW_BIT_LEN       4
#define RLC_PDU_DES_NODEID_LOW_BIT_LEN       4
#define RLC_PDU_ORG_SN_LOW_BIT_LEN       6
#define RLC_PDU_TOTAL_JUMP_CNT_LOW_BIT_LEN 3
#define RLC_AM_PDU_SN_LOW_BIT_OFFSET        4
#define RLC_PDU_SOURCE_NODEID_BIT_OFFSET        2
#define RLC_PDU_DES_NODEID_LOW_BIT_OFFSET        4
#define RLC_PDU_ORG_SN_LOW_BIT_OFFSET        2
#define RLC_PDU_TOTAL_JUMP_CNT_LOW_BIT_OFFSET 5
#define RLC_PDU_REMAINED_JUMP_CNT_BIT_OFFSET  0
#define RLC_AM_PDU_LSF_BIT_OFFSET           7
#define RLC_AM_PDU_SO_START_LOW_BIT_LEN 8
#define RLC_AM_PDU_SO_START_LOW_BIT_OFFSET  0

#define RLC_PDU_E_1_BIT_OFFSET           7 /* extension 1(odd E) in extension head*/
#define RLC_PDU_LI_ODD_LOW_BIT_LEN   4
#define RLC_PDU_LI_ODD_LOW_BIT_OFFSET    4
#define RLC_PDU_E_2_BIT_OFFSET           3 /* extension 2(even E) in extension head*/
#define RLC_PDU_LI_EVEN_LOW_BIT_LEN  8
#define RLC_PDU_LI_EVEN_LOW_BIT_OFFSET   0

#define RLC_AM_PDU_ACK_SN_LOW_BIT_LEN   6
#define RLC_AM_PDU_ACK_SN_LOW_BIT_OFFSET    2

/*src id 6 bit | dest id 6 bit | orig sn 10 bit | total jump 5 bit | remained jump 5 bit | sdu seg 2 bit | sdu tx sn 10 bit | mac addr 1 bit | reserved 3 bit | src mac 48 bit | dest mac 48 bit*/

/*PDU Head byte offset defintion*/
#define RLC_AM_PDU_DC_BYTE_OFFSET           0
#define RLC_AM_PDU_RF_BYTE_OFFSET           0
#define RLC_AM_PDU_POLL_BYTE_OFFSET         0
#define RLC_AM_PDU_FI_BYTE_OFFSET           4
#define RLC_UM_PDU_MAC_BYTE_OFFSET            4
#define RLC_AM_PDU_MAC_BYTE_OFFSET            5
#define RLC_AM_PDU_SN_HIGH_BYTE_OFFSET      4
#define RLC_PDU_SOUCE_NODEID_BYTE_OFFSET      0
#define RLC_PDU_DES_NODEID_HIGH_BYTE_OFFSET      0
#define RLC_PDU_ORG_SN_HIGH_BYTE_OFFSET      1
#define RLC_PDU_TOTAL_JUMP_CNT_OFFSET    2
#define RLC_PDU_REMAINED_JUMP_CNT_OFFSET    3
//#define RLC_AM_PDU_SN_LOW_BYTE_OFFSET       1
#define RLC_AM_PDU_LSF_BYTE_OFFSET          2
#define RLC_AM_PDU_SO_START_HIGH_BYTE_OFFSET 2
#define RLC_AM_PDU_SO_START_LOW_BYTE_OFFSET  3

#define RLC_FILL_FIELD_IN_ONE_BYTE(value, \
                                   pucByteBase, \
                                   ByteOffset, \
                                   FieldMask, \
                                   BitOffset) \
        (*((pucByteBase) + (ByteOffset)) |= ((value) << (BitOffset)) & (FieldMask))

#define RLC_FILL_FILED_IN_TWO_BYTE(value, \
                                   pucByteBase, \
                                   ByteHighOffset,\
                                   FieldHighMask,\
                                   LowPartBitLen,\
                                   FieldLowMask,\
                                   BitLowOffset)\
        (*((pucByteBase) + (ByteHighOffset))) |= (((value) >> (LowPartBitLen)) & (FieldHighMask)); \
        (*((pucByteBase) + (ByteHighOffset) + 1)) |= (((value) << (BitLowOffset))  & (FieldLowMask))

#define RLC_PARSE_ITEM_FIELD_IN_TWO_BYTE(pucByteBase,\
                                       ByteHighOffset,\
                                       FieldHighMask,\
                                       LowPartBitLen,\
                                       FieldLowMask,\
                                       BitLowOffset)\
         ((((U16)((*((pucByteBase) + (ByteHighOffset)))\
            & (FieldHighMask)))\
         << (LowPartBitLen))\
        + (((*((pucByteBase) + ((ByteHighOffset) + 1)))\
            & (FieldLowMask))\
         >> (BitLowOffset)))

#define RLC_PARSE_ITEM_FIELD_IN_ONE_BYTE(pucByteBase,\
                                           ByteOffset,\
                                           FieldMask,\
                                           BitOffset)\
            (((*((pucByteBase) + (ByteOffset)))\
                & (FieldMask))\
             >> (BitOffset))


typedef enum
{
    L2_PARSE_NO_MAC = 0,
    L2_PARSE_MAC
}L2_PARSE_E_FIELD_E;

typedef enum
{
    DRLC_REASMB_MODE_MORE_SDU,

    DRLC_REASMB_MODE_LESS_SDU,
    DRLC_REASMB_MODE_MAX_VALUE
}DRLC_REASMB_MODE_ENUM;
typedef struct
{
#ifdef HARD_TIMER_IMPL
    U16   usRunFlag;/*flag for whether the timer is running , TIMER_TRUE OR TIMER_FALSE*/
    U8	  ucModuleId; /*Module ID, LtePsModule*/
    U8    ucTmrId;  /*TIMER ID , RRC_TMR_ID_E*/
    U32   ulTmrLen; /*timer length*/
    U32   ulParam;  /*timer parameter*/
    timer stPlTmr;  /*the timer provided by platform*/
#else
    u8    runFlag;  /*running flag*/
	u8	  nodeId;   /*for which source node in two hop*/ 
	u8    moduleId; /*module id , e.g. MAX_RX*/
	u8    tmrId;    /*timer id, reorder timer*/
    u32   tmrTick10ms;  /*timer tick, 0 and +10 every 10ms tick*/
	u32   tmrLen; 	/*tmrTick10ms >= tmrLen, timer expire*/ 
#endif
}TIMER_CONTEXT_S;/*TIMER FOR PS*/

typedef struct
{

    u8    runFlag;  /*running flag*/
    u32  tickCntr;  /*periodical tick counter*/
    u32  tickTh;    /*periodical tick threshold to trigger dummy sdu report*/
}AM_DUMMY_PROC_CNXT_S;/*TIMER FOR PS*/


typedef struct
{
    U16           usOrgSN;             /*Original SN*/
    U16           usPduSN;
    U8            ucSourceNodeId;        /*Source Node Id*/
    U8            ucTarNodeId;           /*Target Node Id*/
    U8            ucRouteHopMax;
    U8            ucRouteHopRemains;
    U8            ucSduFragTag;     
    U8            ucMacOpt;
    U8            ucPriority; 
    U8            ucCipherFlag; 
    U8            ucCipherInfo;     
    U8            aucDestNodeMacAddr[MAC_ADDRESS_LENGTH];
    U8            aucSrcNodeMacAddr[MAC_ADDRESS_LENGTH];
    U16           usSdulen;             /*each sdu length in this pdu*/
    U16           ulHeadLen;    
}PDU_HEAD_S;


typedef struct
{
    PDU_HEAD_S stPduHead;
    U16 usRlcSduLen;
    U8* pucRlcSdu;
}L2_DL_RLC_SDU_INFO_S;

/*******************************
define DRLC context structure
*******************************/
/********************************
define DRLC UM context structure
********************************/
#define MAX_DL_RLC_SDU_NUM_IN_RLC_PDU 1

#if 0
    typedef struct
    {
    U8            ucSourceNodeId;
    U8            ucTarNodeId;          /*Target Node Id*/
        U16           usOrgSN;             /*Original SN*/
    U16           usPduSN;             /*pdu SN*/
        U16           usSdulen;  /*each sdu length in this pdu*/
    U16           ulHeadLen;
        U8            ucPriority; 
    U8            ucSduFragTag;
        U8            ucCipherFlag; 
        U8            ucCipherInfo;
    U8            ucRouteHopMax;
    U8            ucRouteHopRemains;   
    }UM_PDU_HEAD_S;
#else
typedef PDU_HEAD_S UM_PDU_HEAD_S;
#endif
    typedef struct  UM_PDU_TAG
    {
        UM_PDU_HEAD_S     stPduHead;
    U16               ulPayloadLen;
        U8* pucPayload;
        struct UM_PDU_TAG* pstNextPdu;
    }UM_PDU_S;

    typedef struct
    {
        UM_PDU_S* pstHeadPdu;
        UM_PDU_S* pstTailPdu;
        U32                     ulPduNum;
        U32                     ulDataLen;  /*data length of all pdus in list, including payload and head len*/
    } UM_PDU_LIST_S;
#if 0
    typedef struct
    {
        U16                 usTReordering;    /*t_Reordering*/
        U16                 usExpectAsmbSN;
        U16                 usExpectSuccAsmbSN;
        U16                 usReasmbSduLen;  /*sdu length in ausReasmbSdu, must initailize to 0, maximum value is RLC_MAX_SDU_LEN*/
        U8* pucReasmbSdu;  /*һ��SDU���鵽���PDU��ʱʹ�ã���ָ����ڴ�������ŴӲ�ͬPDU�н����ͬһ��SDU������*/
        L2_DL_RLC_SDU_INFO_S stRlcSduInfo;  /*�����Ѿ�������������ǻ�û�еݽ���DPDCP��RLC SDU*/
        UM_PDU_S* pstPduBeforeVRUX; /*point to PDU in list with SN == (usVRUX - 1),
                                                use this pointer make VR(UR) update easily
                                                when t_Reordering experies.
                                                thie pointer is initialize NULL*/
        UM_PDU_LIST_S  stReorderList;

        TIMER_CONTEXT_S     stTimerReorder; /*stTimerT1*/
    }DRLC_UM_ITEM_S;
#endif

/*******************************
define DRLC AM context structure
*******************************/
typedef struct
{
    U8            ucStatusPduTriggerFlag;       /*L2_FLAG_VALID: a status report is triggered*/
    U8            ucStatusPduDelayTriggerFlag;  /*L2_FLAG_VALID: delay to trigger a status report*/
    U16           usMaxDelayPollSn; /*max sn of PDU poll bit of which is set 1 but need to delay trigger status report*/
    U16           usMinDelayPollSn; /*min sn of PDU poll bit of which is set 1 but need to delay trigger status report*/
}DRLC_AM_STATUS_RPT_INFO_S;

typedef struct
{
    U32            ulHeadLen;        /*this segment head length, including fixed and extension head length*/
    U16            usSOStart;       /*this Segment payload Offset(SO) first byte position*/
    U16            usSOEnd;         /*this Segment payload Offset(SO) last byte position*/
    U8             ucRF;            /*this segment Re-segmentation Flag(RF), 1: RLC_AM_RF_SEG, 0: RLC_AM_RF_PDU*/
    U8             ucSegFI;         /*this segment Frame Info(FI)*/
    U8             ucLastSegFlag;   /*this segment Last Segment Flag(LSF), L2_FLAG_VALID, L2_FLAG_INVALID*/
    U16            usSduNum;        /*sdu num in this segment*/
    U16            ausSdulen[MAX_DL_RLC_SDU_NUM_IN_RLC_PDU];  /*each sdu length in this segment*/
}DRLC_AM_PDU_SEG_HEAD_INFO_S;

typedef struct DRLC_AM_PDU_SEG_TAG
{
    DRLC_AM_PDU_SEG_HEAD_INFO_S         stSegHead;          /*this segment head info*/
    U32                                 ulPayloadLen;       /*this segment payload length, excluding head len*/
    U8                                  ucAsmbFlag;         /*L2_FLAG_VALID: this segment has been assembled, otherwise, L2_FLAG_INVALID*/
    U8* pucPayload;        /*the pointer of segment payload, excluding head*/
    struct DRLC_AM_PDU_SEG_TAG* pstNextSeg;        /*next segment pointer*/
}DRLC_AM_PDU_SEG_S;

typedef struct DRLC_AM_PDU_TAG
{
    PDU_HEAD_S        stPduHead;  /*this pdu head info*/
    U32                                   ulSegsLen;  /*data length of all current segments
                                                                                        including payload and head len*/
    U8                                    ucSegNum;   /*current segment number*/
    DRLC_AM_PDU_SEG_S* pstSeg;    /*Bob: The first Segment in this PDU*/
    DRLC_AM_PDU_SEG_S* pstLastAsmbSeg;    /*Bob: The last segment which has been assembled, not the last segment*/
    struct DRLC_AM_PDU_TAG* pstNextPdu;
}DRLC_AM_PDU_S;

typedef struct AM_SDU_TAG
{
    U16         usSduSN;
    U32         ulSduLen;  /*data length*/
    U8          ucPriority; 
    U8          ucCipherFlag; 
    U8          ucCipherInfo;      
    U8* pucPayload;
    struct AM_SDU_TAG* pstNextSdu;
}AM_SDU_S;

typedef struct
{
    DRLC_AM_PDU_S* pstHeadPdu;/*change to pstHeadPdu*/
    DRLC_AM_PDU_S* pstTailPdu;
    U32                 ulPduNum;
    U32                 ulDataLen; /*data length of all pdus in list, including payload and head len*/
} DRLC_AM_PDU_LIST_S;

typedef struct
{
    AM_SDU_S* pstHeadSdu;/*change to pstHeadPdu*/
    AM_SDU_S* pstTailSdu;
    U32                 ulSduNum;
    U32                 ulDataLen; /*data length of all pdus in list, including payload and head len*/
} AM_SDU_LIST_S;


typedef struct
{
    /*variable in in 3gpp TS 36.322*/
    U16         usTReordering;          /*t_Reordering */
    U16         usVRR;                  /*VR_R */
    U16         usVRMR;                 /*VR_MR*/
    U16         usVRX;                  /*VR_X*/
    U16         usVRMS;                 /*VR_MS*/
    U16         usVRH;
    U16     usReasmbSduLen;  /*sdu length in ausReasmbSdu, must initailize to 0, maximum value is RLC_MAX_SDU_LEN*/
    U8* pucReasmbSdu;  /*һ��SDU���鵽���PDU��ʱʹ�ã���ָ����ڴ�������ŴӲ�ͬPDU�н����ͬһ��SDU������*/
    L2_DL_RLC_SDU_INFO_S stRlcSduInfo;  /*�����Ѿ�������������ǻ�û�еݽ���DPDCP��RLC SDU*/

    U8 SrcIdCurrentHop;  /*src node id for this jump from mac pdu*/
	
	/*timer in in 3gpp TS 36.322*/
    TIMER_CONTEXT_S       stTimerReorder;
    /*reordering context*/
    DRLC_AM_PDU_LIST_S       stReorderList; /*reordering buffer*/
    /*Reassemble context*/

    U16     usExpectAsmbTSN;                /*next TSN to be reassembled*/
    U16     usExpectAsmbSO;                 /*next Segment Offset to be reassembled*/
    /*satus report context*/
    DRLC_AM_STATUS_RPT_INFO_S     stDrlcStatusReportInfo;
}DRLC_AM_ITEM_S;

typedef struct
{
    /*Indicate if this DRLC RB has been suspend during RRC Reestablishment
      L2_FLAG_VALID: this rb suspend; L2_FLAG_INVALID: this rb not suspend;
      init to L2_FLAG_INVALID*/

    DRLC_AM_ITEM_S                stDrlcAmItem;
    u32 dataToken;
}DRLC_CONTEXT_S;

typedef struct
{
    DRLC_CONTEXT_S stDrlcContext;
}MAC_CONTEXT_S;

typedef struct
{
    /*variable in in 3gpp TS 36.322*/
    TIMER_CONTEXT_S       stTimerReorder;          /*t_Reordering */
    U16         usVRR;                  /*VR_R */
    U16         usVRMR;                 /*VR_MR*/
    U16         usVRX;                  /*VR_X*/
    U16         usVRMS;                 /*VR_MS*/
    U16         usVRH;
    U16 usCurrSduLen;
    U8* puCurrSdu;
    /*reordering context*/
    AM_SDU_LIST_S       stReorderList; /*reordering buffer*/
    /*Reassemble context*/
    U16     usExpectAsmbTSN;                /*next TSN to be reassembled*/
    U8 ucSourceNodeId;
    /*variable for LC_SON adaptive last reorder*/
    AM_DUMMY_PROC_CNXT_S stDummyProcVar;
}AM_REORDER_ITEM_S;

typedef struct
{
    U16                 usTReordering;    /*t_Reordering*/
    U16                 usVRUX;    /*T1_TSN*/
    U16                 usVRUH; /*usWinHigh*/
    U16                 usVRUL;/*usWinLow. i.e. VR(UH) - UM_Window_Size. init UM_Window_Size*/
    U16                 usVRUR; /*usNextExpectTSN*/
    U16                 usExpectAsmbSN;
    U16                 usExpectSuccAsmbSN;
    U16                 usReasmbSduSn;   /*sdu sn in ausReasmbSdu*/
    U16                 usReasmbSduLen;  /*sdu length in ausReasmbSdu, must initailize to 0, maximum value is RLC_MAX_SDU_LEN*/
    U8                  *pucReasmbSdu;  /*一个SDU被组到多个PDU中时使用，其指向的内存用来存放从不同PDU中解出的同一个SDU的数据*/
    L2_DL_RLC_SDU_INFO_S stRlcSduInfo;  /*RLC SDU*/
    UM_PDU_S* pstPduBeforeVRUX; /*point to PDU in list with SN == (usVRUX - 1),
                                        use this pointer make VR(UR) update easily
                                        when t_Reordering experies.
                                        thie pointer is initialize NULL*/
    UM_PDU_LIST_S  stReorderList;

    TIMER_CONTEXT_S     stTimerReorder; /*stTimerT1*/
}UM_REORDER_ITEM_S;

typedef struct
{
    UM_REORDER_ITEM_S                stUmItem;
    AM_REORDER_ITEM_S                stAmItem;
}REORDER_CONTEXT_S;

typedef struct
{
    U8 ucDataType;
    U8 ucSourceNodeId;
    U16 ulReqDataLen;
    U16 srcSn; // add src sn as requirement for um and am
    U8* pData;
}SDU_INFO_S;



typedef struct
{
    SDU_INFO_S sduInfo[DATA_SDU_MAX_COUNT];
    U8 sduNum;
}RX_APP_SDU_RX_IND_S;


/*************** Decision max granuality of all rx rlc malloc *********************/
typedef union {
    DRLC_AM_PDU_S a;
    DRLC_AM_PDU_SEG_S b;
    AM_SDU_S c;
    UM_PDU_S d;
}Max_Size_Malloc_Type_Elem;

typedef struct {
    Max_Size_Malloc_Type_Elem a;
    U32 memBarrier[1];
}Rlc_Ctrl_Elem_Alloc_T;

// Enable code below to get Rlc_Ctrl_Elem_Alloc_T size in pre-compile stage.
#if 0
static inline void PRINT_SIZEOF(){
        char (*__kaboom)[sizeof( Rlc_Ctrl_Elem_Alloc_T)] = 1; // do not delete this line
}
#endif

#ifndef WIN32
// Current size is 48, it is used in ps_sw_config.h.
//CHECK_SIZE(Rlc_Ctrl_Elem_Alloc_T, 52)
#endif

typedef struct{
    u64 bitmap;           // this is clean, each tti need to be cleaned.
    u8 queueSize;       // this is clean, each tti need to be cleaned.
    u8 queueId[64];  // this is dirty, no clean action.
}Rlc_Data_Report_Tti_t;

U16 drlc_am_item_init(DRLC_AM_ITEM_S* pstDrlcItem);
void am_reorder_item_reset(AM_REORDER_ITEM_S* pstReorderItem, U8 ucSourceNodeId);
void um_reorder_item_reset(UM_REORDER_ITEM_S* pstReorderItem);

U16 drlc_am_data_proc(
    DRLC_AM_ITEM_S* pstDrlcItem,
    U8* pucData,
    U32 ulPduLen,
    tDataSduHeader stDataSduHdr);

U16 drlc_um_data_proc(
    U8* pucData,
    U32 ulPduLen,
    tDataSduHeader stDataSduHdr);

U16 drlc_recv_data_proc(U8* pucPduData, U32 ulPduLen, 
    U8 ucType, DRLC_CONTEXT_S* pRlcContext, tDataSduHeader stDataSduHdr);

U16 am_reorder_data_proc(AM_REORDER_ITEM_S * pstAmItem, PDU_HEAD_S * pPduHead, U8 * pucData, U32 ulDataLen);
U16 drlc_am_dump_data_to_reassemble(DRLC_AM_ITEM_S* pstDrlcItem);
U16 drlc_am_accept_new_pdu_in_order(
    PDU_HEAD_S  stPduCommonInfo,
    DRLC_AM_PDU_SEG_HEAD_INFO_S stPduSegInfo,
    U8* pucData,
    DRLC_AM_ITEM_S* pstDrlcItem);

U16 um_reordering_t_expire(UM_REORDER_ITEM_S* pstUmReorderItem);
void rx_save_sdu_to_pending_list(U8 * pucPayload, U16 usSdulen, U8 ucSourceNodeId, U8 ucDataType, u16 srcSn);
void rx_send_pending_sdu_to_app(U8 ucSourceNodeId);
void rx_send_sdu_to_app(U8 * pucPayload, U16 usSdulen, U8 ucSourceNodeId, U8 ucDataType, u16 srcSn);
void rx_send_data_to_tx(U8* pucPayload, U16 usSdulen, PDU_HEAD_S *stPduHead, U8 ucDataType);
void rx_send_arq_feedback_to_tx(
			tArqFeedBackSduInfo *pstArqFeedBackInfo);

U16 drlc_am_tick_timer(DRLC_CONTEXT_S *pRlcContext);
U16 drlc_am_stop_reordering(TIMER_CONTEXT_S * pTmr);
void um_tick_timer(UM_REORDER_ITEM_S* pstUmReorderItem);
U16 drlc_recv_set_pdu_info(tMac_Pdu_Header_Info* pPduHeader, DRLC_CONTEXT_S* pRlcContext);

void drlc_getArqFeedbackInfo(u8 nodeId, BOOL* hasArqInfo, tArqFeedBackSduInfo* pstFeedBackInfo);

VOID um_pdu_list_exception_handle(UM_REORDER_ITEM_S* pstDrlcItem);
VOID am_reorder_list_exception_handle(AM_REORDER_ITEM_S *pstAmItem);
VOID drlc_am_pdu_list_exception_handle(DRLC_AM_ITEM_S* pstDrlcItem);
void drlc_handleArqDiscardInfo(tArqDiscardSduInfo *pstArqDiscardInfo);
void am_tick_timer(AM_REORDER_ITEM_S* pRlcContext);

//extern u8 getSelfNodeId();
void drlc_am_adaptive_reset(DRLC_CONTEXT_S* pRlcContext, u32 dataToken);
u8 drlc_recv_data_token_hdl(u32 srcID, u32 dataToken);
U16 am_reorder_data_proc_dummy_data(AM_REORDER_ITEM_S* pstAmItem);
void am_dummy_proc_data_tick(AM_REORDER_ITEM_S* pRlcContext);
void  am_dummy_proc_ctrl_tick(AM_REORDER_ITEM_S* pRlcContext);

void debug_for_loss_sduSn(U8 ucDataType, u16 sduSn);
void drlc_am_pdu_list_adaptive_flush(DRLC_AM_PDU_LIST_S* pstList, BOOL upload);

/* ARQ feedback report cadence aligns with the NW 10 ms feedback target.
 * mac_common.h defines the default as 20 ms; this MAC header is included
 * after mac_common.h by tx_mac_task.c, so override the effective cadence here
 * without touching the legacy ANSI-encoded header. */
#ifdef ARQ_RPT_PERIOD_TH_MS
#undef ARQ_RPT_PERIOD_TH_MS
#define ARQ_RPT_PERIOD_TH_MS (10)
#endif

/* Keep the high-frequency per-PDU MAC trace below the default INF module
 * threshold.  These macros are used by TX/RX MAC for AmF/UmF, ARQ-info and
 * DMA traces; set the TxMac/RxMac module level to DBG (5) at runtime when the
 * detailed packet trace is needed. */
#ifdef TX_MAC_SYS_DBG_LVL
#undef TX_MAC_SYS_DBG_LVL
#define TX_MAC_SYS_DBG_LVL DBG
#endif
#ifdef RX_MAC_SYS_DBG_LVL
#undef RX_MAC_SYS_DBG_LVL
#define RX_MAC_SYS_DBG_LVL DBG
#endif


#ifndef WIN32
void* rx_rlc_malloc(u16 len);
void rx_rlc_free(void* p);
#endif
#ifdef __cplusplus
}
#endif

#endif

