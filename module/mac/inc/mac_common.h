/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _MAC_COMMON_H_
#define _MAC_COMMON_H_
#ifndef WIN32
#include "global_types.h"
#include "xstatus.h"
#include "dma.h"
// for dma timing budget debug.
#include "hal_misc.h"
#include "hal_misc_drivers.h"
#endif
#include "data_type_def.h"
#include "sysmem.h"
#include "routing.h"
#include "node_infos_base.h"

//include "mac_rlc_common.h"

//#define USE_LINK_MEMORY

#define MAC_ASSERT(x) if(!(x)) {plLog(ERR,"Assert failed  %s:%d", __FILE__, __LINE__);}

#define SUCCESS (0)
#undef FAIL
#define FAIL (1)

#define TX_MAC_SYS_DBG_LVL INF
#define RX_MAC_SYS_DBG_LVL INF
#define RX_MAC_DMA_TIMING_PROFILE 0
#define RX_MAC_APP_DATA_IND_PRINT 0
#define RX_MAC_RLC_UMCK_DETAIL 0
#define RX_MAC_RLC_AMCK_DETAIL 0

#if 1
#define TX_MAC_SYS_DBG
#endif

#define MAC_RST_TOKEN 1

#ifndef PC_TEST
#define NET_CONTROL_SDU_MAX_COUNT	(64)
#define ARQ_SDU_MAX_COUNT			(32)
#define DATA_SDU_MAX_COUNT			(64)
#define PDU_DMA_UL_SEG_MAX_COUNT	(128)
#define CIPHER_DATA_SDU_MAX_COUNT	(DATA_SDU_MAX_COUNT)
#else
#define NET_CONTROL_SDU_MAX_COUNT	(64)
#define ARQ_SDU_MAX_COUNT			(32)
#define DATA_SDU_MAX_COUNT			(64)
#define PDU_DMA_UL_SEG_MAX_COUNT	(32)
#define CIPHER_DATA_SDU_MAX_COUNT	(DATA_SDU_MAX_COUNT)
#endif

#define CIPHER_DEBUG	1
#define TX_MAC_DEBUG	0
#define TX_MAC_HIGH_DEBUG	0

#if !defined(ZYNQ7S) //ultra
#define DYN_UM_PDU_PACK_OFFSET  (8000)
#define DYN_AM_PDU_PACK_OFFSET  (15000)
#define TM2_OFFSET              (2000)
#define TTC_PACK_UM_SDU_HDR (837)
#define TTC_PACK_AM_SDU_HDR (1084)
#define DEFAULT_TTC_TWO_SDU (1500)
#else//7035 & 7100
#define DYN_UM_PDU_PACK_OFFSET  (8000)
#define DYN_AM_PDU_PACK_OFFSET  (60000)
#define TM2_OFFSET              (2000)
#define TTC_PACK_UM_SDU_HDR (2188)
#define TTC_PACK_AM_SDU_HDR (2066)
#define DEFAULT_TTC_TWO_SDU (1500)
#endif


#define MAC_MAX_PDU_NUM_SF     (2)          // max pdu number in a subframe
#define MAC_RX_PDU_LEN              (10240)   //need modify
#define MAC_MAX_SUBHEADER_NUM       (255)  //最大MAC子头部个数
#define MAC_HEADER_LEN_WO_SDU_TLV   (6)   // MAC header length excluding variable SDU type/len field
#define MAC_ADDRESS_LENGTH      (6)
#if 1
#define MAC_AM_PENDING_LIST_LEN (1024)    // currently, using array to buffering all pending am data, length=1024
#define MAC_UM_PENDING_LIST_LEN (1024)    // currently, using array to buffering all pending um data, length=1024

#define MAC_AM_RELAY_PENDING_LIST_LEN (MAC_AM_PENDING_LIST_LEN * 2)    // currently, using array to buffering all pending um data, length=1024
#define MAC_UM_RELAY_PENDING_LIST_LEN (MAC_UM_PENDING_LIST_LEN * 2)    // currently, using array to buffering all pending um data, length=1024

#else
#define MAC_AM_PENDING_LIST_LEN (256)    // currently, using array to buffering all pending am data, length=1024
#define MAC_UM_PENDING_LIST_LEN (256)    // currently, using array to buffering all pending um data, length=1024
#endif

#define MAC_TX_PENDING_LIST_LEN (DATA_SDU_MAX_COUNT)      // currently, using array to buffering all pending um data, length=1024
#define NODE_CAPACITY  (MAX_NODE_NUM)
#define NODE_CAPACITY_MSK (0x3F)  // 0x3F in case the is from 1~32 
#define MIN_SEGMENT_LEN (50)     // Minmum remaining tb size that a AM PDU can be segmented
#define MAX_AM_ARQ_TX_TIMES (8)   // Max tx am arq sdu transmitted times.
#define MAC_HEADER_SDU_BASICS_LEN (7)
#define MAC_HEADER_SDU_CIPHER_LEN (1)
#define MAC_HEADER_SDU_MAC_ADDR_LEN (12)
#define MAC_HEADER_SDU_RF_LEN (4)
#define MAC_HEADER_SDU_OVERHEAD_LEN (3)
#define MAC_HEADER_2_SDU_OVERHEAD_LEN (5)
#define ARQ_DISCARD_SDU_INFO_FIX_PART_LEN (4)  // 4
#define ARQ_FEEDBACK_SDU_INFO_FIX_PART_LEN (6)  // 6
#define ARQ_FEEDBACK_MAP_LEN               (32)  // 32 max windos len 512
#ifdef WIN32
#define UM_INIT_SN_MSK (0xFFFF)    // 10-bit SN for init-src to init-dest
#define UM_SEND_SN_MSK (0xFFFF)    // 10-bit SN for host-src to next-hop
#else
#define UM_INIT_SN_MSK (0xFFFF)    // 10-bit SN for init-src to init-dest
#define UM_SEND_SN_MSK (0xFFFF)    // 10-bit SN for host-src to next-hop
#endif
#define AM_INIT_SN_MSK (0x3FF)    // 10-bit SN for init-src to init-dest
#define AM_SEND_SN_MSK (0x3FF)    // 10-bit SN for host-src to next-hop
#ifdef PC_TEST
#define TX_AM_ARQ_MAX_WIN_LEN (128)  // TX ARQ maximum windows length
#else
#define TX_AM_ARQ_MAX_WIN_LEN (128)  // TX ARQ maximum windows length
#endif
#define TX_NW_DATA_DEMAND_INCREASED_SDU_NUM (10) // define how many increased SDU number will trigger TX_NW_DATA_DEMAND_MSG
#define TX_NW_DATA_DEMAND_INCREASED_BYTE_NUM (100) // define how many increased bytes will trigger TX_NW_DATA_DEMAND_MSG
#define TX_AM_ARQ_SEND_SN_UPPER (1024)
#define ARQ_RETX_TH_MS (100)
#define ARQ_RPT_PERIOD_TH_MS (20)
#define NAK_RETX_HARQ_DELAY_MS (40)
#define TX_MAC_MAX_DMA_TASK (3)
#define RX_MAC_MAX_DMA_TASK (8)
#define MAC_MAX_TB_NUM (2)


#define GET_MAC_HEADER_SDU_LEN(macEn,cipherEn,rfEn) \
    (MAC_HEADER_SDU_BASICS_LEN + macEn * MAC_HEADER_SDU_MAC_ADDR_LEN + \
     cipherEn * MAC_HEADER_SDU_CIPHER_LEN + rfEn * MAC_HEADER_SDU_RF_LEN)

#define GET_MAC_HEADER_SDU_OVER_LEN(currSduNum) \
    (MAC_HEADER_SDU_OVERHEAD_LEN - (currSduNum & 1))

#define GET_MAC_SDU_OCCUPY_LEN(sdu_len, currSduNum, macEn, cipherEn, rfEn) \
    (MAC_HEADER_SDU_OVERHEAD_LEN - (currSduNum & 1))
#define MAX_RESEG_REASSEMBLE_UM_SDU_CNT     1024
#define MAX_RESEG_REASSEMBLE_AM_SDU_CNT     1024
#define MAX_RESEG_REASSEMBLE_SDU_TH         512

#ifdef WIN32
#define XST_SUCCESS 0L
#define XST_FAILURE 1L
/*param is Data pointer in Dma_Data_Transfer*/
typedef int (*Dma_Transfer_Complete_t)(void *);

typedef struct {
    u32 Addr;  /**< Address */
    u32 Size;   /**< Size of the data to be transferred */
} Dma_Data;
/**
*
* This typedef contains the fields for transfer of data.
*/
typedef struct {
	Dma_Data SrcData[512];
	Dma_Data DstData[512];
	u16 SrcNum;		/**< Number of the source data to be transferred */
	u16 DstNum;		/**< Number of the destination data to be transferred, if SrcNum == 1, DstNum > 1, the SrcData will be unpacked, if DstNum == 1, SrcNum > 1, the SrcData will be packed, others the Dstnum must equals to SrcNum*/
} Dma_Transfer;
#endif

typedef enum
{
    SDU_TYPE_TM_DATA = 0,           //TM模式数据包
    SDU_TYPE_UM_DATA = 1,           //UM模式数据包
    SDU_TYPE_AM_DATA = 2,           //AM模式数据包    
    SDU_TYPE_AM_RE_DATA = 3,        //重传数据

    SDU_TYPE_ARQ_FEEDBACK = 4,      //ARQ反馈消息
    SDU_TYPE_ARQ_DISCARD = 5,       //ARQ丢弃消息
    SDU_TYPE_ARQ_RESET = 6,         //ARQ reset消息
    
    SDU_TYPE_NETWORK = 7,       	//网络管理消息
    SDU_TYPE_BETWEEN_DIFF_NETWORKS = 8,      //网间管理消息
    SDU_TYPE_NETWORK_CONFIG = 9,       	//网络配置消息
    
    SDU_TYPE_RSV    
}SDU_TYPE_E;


typedef enum
{
    SUB_FRAME_TYPE_BCH = 1,           	//广播子帧
    SUB_FRAME_TYPE_CCH = 2,           	//控制子帧    
    SUB_FRAME_TYPE_DCH = 3,        		//数据子帧

    SUB_FRAME_TYPE_INVALID    
}MAC_SUB_FRAME_TYPE_E;


typedef enum
{
    e_NORMAL     = 0,
    e_SYSTEM_ERR = 1,
    e_NULL_PTR   = 2,
    e_CALLER_MAL = 3,
    e_CIPHER_ING = 4,
    e_END_OF_RET_STAT
}RET_STAT_E;

typedef enum
{
    e_DMA_CTRL_INIT = 0,
    e_DMA_CTRL_ALLOC = 1,
    e_DMA_CTRL_CFG = 2,
    e_DMA_CTRL_FIN = 3,

    e_END_OF_DMA_CTRL_STAT
}DMA_CTRL_STAT_E;

// in current design, e_TX_PENDING is not in control of the AM entity.
// pending data is in the pending list buffer.
// when there is a request of the l1c data indication with ul grant.
// mac will try to push pending data into corresponding am entity.
// and e_TXED_WO_CONFIRM with be the first status for the am sdu inside of 
// am entity.
typedef enum
{
    e_TX_PENDING = 0,
    e_TXED_WO_CONFIRM,
    e_TXED_ACK,
    e_TXED_NAK,
    e_TXED_NAK_RETX_TMR,
    e_TXED_DIS,
    e_TXED_DIS_ACK,
    e_TXED_NAK_HARQ_DEALY_TMR,
    e_END_OF_AM_SDU_STAT
}AM_SDU_STAT_E;

// in case there is splitting of the am data
// all enum maniplulation should use bit 'or'
typedef enum
{
    e_SDU_LOCK = 0,
    e_AM_SDU_HEAD_UNLOCK = 0b01,  //0x01
    e_AM_SDU_TAIL_UNLOCK = 0b10,  //0x02
    e_AM_SDU_RELEASE     = 0b11,  //0x03

    e_END_OF_RELEASE_LOCK
}SDU_RELEASE_LOCK_E;

// data split for am sdu
typedef enum
{
    e_SDU_UNSPLIT,
    e_SDU_SPLIT_HEAD,
    e_SDU_SPLIT_TAIL,
    e_SDU_SPLIT_MIDDLE,
    e_END_OF_SDU_SPLIT_STAT
}SDU_SPLIT_STAT_E;


//cipher status 
typedef enum
{
    SDU_CIPHER_INIT,
    SDU_CIPHER_ING,
    SDU_CIPHER_SUCC,
    SDU_CIPHER_ERR,
}SDU_CIPHER_STATUS;

typedef enum
{
    DATA_TYPE_ARP,
    DATA_TYPE_ICMP,
    DATA_TYPE_DHCP,    
    DATA_TYPE_UDP,
    DATA_TYPE_TCP,
    DATA_TYPE_DEF,
    DATA_TYPE_MAX
}DATA_TYPE;

typedef struct
{
    u8  dataType;       
    
    u8* pucPayload;
    u16 payloadLen;

    u32 initSrcID:6;        //6bits
    u32 initDestID:6;       //6bits
    u32 initSendSduSN:10;   //10bits
    u32 routeHopMax:5;     //5bits
    u32 routeHopRemains:5; //5bits

    u16 sduSendSN;          //16bits
    
    u8  sduFragTag:2;        //2bits
    u8  macIdOptFlag:1;      //1bit
    u8  priority:2;          //2bit
    u8  cipherFlag:1;       //1bit
    u8  reSegFI:1;
    u8  reSegLastFlag:1;

    u8  reSegNum;
    u16 reSegOffSet;
    u16 reSegOrgSduPayLen;

    u8 cipherInfo;      //8bits     
    
    u8 initSrcNodeMacAddr[MAC_ADDRESS_LENGTH];
    u8  initDestNodeMacAddr[MAC_ADDRESS_LENGTH];

    u16 sduPayloadLen;      // sdu payload data length
    u8* sduPayload;         // sdu payload data
}tDataSduInfo;

typedef struct
{
    u8 sendID;                  //6bits
    u8 receiveID;               //6bits
    u16 sduSN;                  //10bits
    u16 receiveWindows;         //10bits
    u8 sduFeedBackMapNumIdx;    //6bits
    u8 rsv;                     //6bits use for receiveWindows and rsv to represent arq token
    u8 rsv1;                    //4bits unuse   
    u16 feedBackMap[32];        //16*n
}tArqFeedBackSduInfo;

typedef struct
{
    u8 sendID;                  //6bits
    u8 receiveID;               //6bits
    u16 discardSduSN;           //10bits
    u8 sduDiscardMapNumIdx;     //6bits
    u8 rsv;                     //4bits     
    u16 discardMap[32];          //16*n
}tArqDiscardSduInfo;

typedef struct
{   
    u8 sendID;          //6bits
    u8 receiveID;       //6bits
    u8 resetReason;     //4bits
}tArqResetSduInfo;

typedef struct
{
    u32 payLoadLen;
    u8 *pPayLoad;
}tNetworkSduInfo;

typedef struct
{
    u8 sduType;
    union
    {
        tArqFeedBackSduInfo stArqFeedBackInfo;
        tArqDiscardSduInfo stArqDiscardInfo;
        tArqResetSduInfo stArqResetInfo;
    }sdu;
}tArqSduInfo;


typedef struct
{
    u8 sduType;
    u16 sduLength;
	u16 sduHeaderLength;
    union
    {
        tDataSduInfo stDataSduInfo;
        tArqFeedBackSduInfo stArqFeedBackInfo;
        tArqDiscardSduInfo stArqDiscardInfo;
        tArqResetSduInfo stArqResetInfo;
        tNetworkSduInfo stNetworkInfo;
    }sdu;
}tMacSduInfo;

typedef struct
{
    u32 protoVer:4;    //4bits
    u32 netType:4;     //4bits
    u32 netID:8;       //8bits
    u32 srcID:6;       //6bits   
    u32 destID:6;      //6bits
    u32 dataSduFlg:1;  //1bits
    u32 rsv:3;         //3bits
    
    u8 sduNum;      //8bits
    u8 FCS;         //8bits
    u8 netCtrlSduCnt;
    u8 netBtwDiffSduCnt;
    u8 arqSduCnt;
    u8 dataSduCnt;
    u8 maxDataSduCnt;
    tMacSduInfo  astMacSduInfo[MAC_MAX_SUBHEADER_NUM];
    u16 dataSduNetSize;
    BOOL dataSplit;
}macPduInfo_t;

typedef struct
{
    u32 protoVer:4;    //4bits
    u32 netType:4;     //4bits
    u32 netID:8;       //8bits
    u32 srcID:6;       //6bits   
    u32 destID:6;      //6bits
    u32 dataSduFlg:1;  //1bits
    u32 rsv:3;         //3bits
    
    u8 sduNum;      //8bits
    u8 FCS;         //8bits
}tMac_Pdu_Header_Info;


typedef enum
{
    DMAC_INIT = 0,
    DMAC_CFG_SUCC,    
    DMAC_WAIT_RA_SUCC,
    DMAC_IDLE
}DMAC_STATE_E;

typedef enum
{
    SUB_FRAME_BEACON = 0,
    SUB_FRAME_CONTROL,    
    SUB_FRAME_DATA
}L1C_SUB_FRAME_TYPE_E;



#pragma pack(1)
typedef struct
{
    u16 sduType:4;
    u16 srcID:6;
    u16 destID:6;
    u16 dataLen;
}macRxheader_t;

#pragma warning(push)
#pragma warning(disable:4200)
typedef struct
{
    macRxheader_t stMacRxhdr;
    u8 aucData[0];
}nwSduIndMsg_t;

#pragma warning(pop)
#pragma pack()

typedef struct
{
    u32 initSrcID:6;       //6bits
    u32 initDestID:6;      //6bits
    u32 initSendSduSN:10;  //10bits
    u32 routeHopMax:5;     //5bits
    u32 routeHopRemains:5; //5bits
    u16 sduSendSN;          //16bits    
    u8 sduFragTag:2;        //2bits
    u8 macIdOptFlag:1;      //1bit
    u8 priority:2;          //2bit
    u8 cipherFlag:1;        //1bits
    u8  reSegFI:1;
    u8  reSegLastFlag:1;

    u16 reSegOffSet;
    u16 reSegOrgSduPayLen;

    u8  cipherInfo;         //8bits

    u8 initSrcNodeMacAddr[MAC_ADDRESS_LENGTH];
    u8 initDestNodeMacAddr[MAC_ADDRESS_LENGTH];

	u16 sduDataLen;

}tDataSduHeader;

typedef struct
{
	u8 sduType;
	u16 length;
	void *pData;
}tArq_sdu_Info;

typedef struct
{
	u8 sduType;
	u16 length;
	void *pData;
}tNet_sdu_Info;

typedef struct
{
	u8 sduType;
	u16 length;
	u16 headerLen;
	u16 dataLen;
	void *pSduHeader;
	void *pSduData;
}tData_sdu_Info;

typedef struct
{
	u8 *pDataSeg;
	u32 dataSegLen; 
}tPdu_SegUnit;

typedef struct
{	
	u32 pduUnitCnt;
	tPdu_SegUnit astPduSegUnit[PDU_DMA_UL_SEG_MAX_COUNT];
}tPdu_ul_dma_info;


typedef struct
{
	tMac_Pdu_Header_Info stMacPduHdrInfo;
	MAC_SUB_FRAME_TYPE_E subFrameType;
	u8 netCfgValidFlag;
	u8 netCtrlSduCnt;
	u8 netBtwDiffSduCnt;
	u8 arqSduCnt;
	u8 dataSduCnt;
	tNet_sdu_Info stNetCfgSduInfo;
	tNet_sdu_Info astNetCtrlSduInfo[NET_CONTROL_SDU_MAX_COUNT];
	tNet_sdu_Info astNetBtwDiffSduInfo[NET_CONTROL_SDU_MAX_COUNT];
	tArq_sdu_Info astArqSduInfo[ARQ_SDU_MAX_COUNT];
	tData_sdu_Info astDataSduInfo[DATA_SDU_MAX_COUNT];
	
}tMac_TB_Info;


typedef struct
{
	u8 targetNodeId; // 8bit destination node ID
	u8 sduType;      // SDU type, TM/UM/AM
	u16 SDU_SN;      // SDU SN
	u16 length;		 // SDU length
	u32 *pSDU;       // SDU data pointer
}tApp_sdu_Info;

/*------------     Common DMA Types ---------------------*/
typedef struct{
    s32 initSts;
    s32 createSts;
    u16 chanNum;
    u16 instId;
    int (*cb)(void *);
}macDmaProfile_t;

typedef struct macPduDMADbg_t
{
    unsigned int constructTs;
    unsigned int triggerTs;
    unsigned int callBackTs;
    unsigned int postMsgTs;
}macPduDMADbg_t;

/*------------     TX DMA Types ---------------------*/
struct txMacPduDMACtrl_t;
typedef void (*txDmaConfigFunc_t)(struct txMacPduDMACtrl_t*, u8*, u8*, u16);
typedef void (*txDmaFinishFunc_t)(struct txMacPduDMACtrl_t*);
typedef void (*txCfgReleaseFunc_t)(struct txMacPduDMACtrl_t*, u8*);
typedef void (*txSrcReleaseFunc_t)(struct txMacPduDMACtrl_t*);

typedef struct txMacPduDMACtrl_t
{
    DMA_CTRL_STAT_E m_status;
    u16 m_num2Rel;
    Dma_Transfer* m_pDmaCfg;
    macPduDMADbg_t* m_pDmaDbg;
    Shared_Pdu_Buffer_Info* m_pL1Itf;
    u8* m_addr2Rel[MAC_MAX_SUBHEADER_NUM * MAC_MAX_PDU_NUM_SF];
    txDmaConfigFunc_t m_cfgDma;
    txDmaFinishFunc_t m_finDma;
    txCfgReleaseFunc_t m_cfgRel;
    txSrcReleaseFunc_t m_srcRel;
}txMacPduDMACtrl_t;

/*------------     RX DMA Types ---------------------*/
typedef enum
{
    e_RX_PDU_CTRL_FREE = 0,
    e_RX_PDU_CTRL_ALLOC = 1,
    e_END_OF_RX_PDU_CTRL_STAT
}RX_PDU_CTRL_STAT_E;

struct rxMacPduDMACtrl_t;
typedef void (*rxDmaConfigFunc_t)(struct rxMacPduDMACtrl_t*, u8*, u8*, u16);
typedef void (*rxDmaFinishFunc_t)(struct rxMacPduDMACtrl_t*);
typedef u16 (*rxDmaLenFunc_t)(struct rxMacPduDMACtrl_t*);

typedef struct rxMacPduDMACtrl_t
{
    DMA_CTRL_STAT_E m_status;
    Dma_Transfer* m_pDmaCfg;
    macPduDMADbg_t* m_pDmaDbg;
    rxDmaConfigFunc_t m_cfgDma;
    rxDmaLenFunc_t m_lenDma;
    rxDmaFinishFunc_t m_finDma;
}rxMacPduDMACtrl_t;

typedef struct rxMacPduSduHdrsInfo_t
{
    tDataSduHeader m_sduHdrs[DATA_SDU_MAX_COUNT];
}rxMacPduSduHdrsInfo_t;

typedef struct rxMacPduCtrl_t
{
    RX_PDU_CTRL_STAT_E m_status;
    u8 tbBitMsk;
    tMac_TB_Info* m_rxMacTbInfoEntry;
    rxMacPduDMACtrl_t* m_pRxMacPduDmaCtrl;
    rxMacPduSduHdrsInfo_t* m_pRxMacPduSduHdrsInfo;
    u8* dmac_l1c_buffer_p; // for free the l1c buffer after dma action.
}rxMacPduCtrl_t;

/*------------     RX-TX ARQ Report Ctrl ---------------------*/
typedef struct arqRptCtrlElem_t
{
    u32 arqLastTxTs;
    tArqFeedBackSduInfo arqRpt;
    BOOL arqRptValid;
    BOOL periodicRpt;
    u32 arqByteBudgets;
    u32 arqRptHeartBeats;
    u32 arqSduRxMarks;
}arqRptCtrlElem_t;

typedef struct arqRptCtrl_t
{
    arqRptCtrlElem_t arqRptElem[32];
}arqRptCtrl_t;

/*----------------- Dynamic TxMac Pdu Packing Info ------------------*/
typedef struct dynPduPackInfo
{
    u32  ttcNxtSfBorder;
    u32  last_recorded_ttc;
    BOOL timeHasExpired;
    u8   numTB;
}dynPduPackInfo;


typedef struct
{
    u32 rxNewSduCnt;    
    u32 rxRelaySduCnt;
    u32 rxCipherSduCnt;

    u32 pushTxSduCnt;
    u32 popTxSduCnt;
    u32 dmaRelSduCnt;
    u32 relSduCnt;
    
    u64 rxNewSduLen;
    u64 rxRelaySduLen;
    u64 rxCipherSduLen;
    u64 pushTxSduToTalLen;
    u64 popTxSduToTalLen;

    u32 rxPriSduCnt[DATA_PRIORITY_LEVEL_MAX];
    u64 rxPriSduLen[DATA_PRIORITY_LEVEL_MAX];
    u32 pushPriTxSduCnt[DATA_PRIORITY_LEVEL_MAX];

    u32 rxSduDataTypeCnt[DATA_TYPE_MAX];
    u32 pushTxSduDataTypeCnt[DATA_TYPE_MAX];
    u32 popTxSduDataTypeCnt[DATA_TYPE_MAX];
}sduStatics_t;

typedef struct
{
    u32 encryCnt[2];
    u32 decryCnt[2];
}cipherPrintInfo_t;

typedef struct 
{
    u32 rxAppSduLen;
    u32 txL1cSduLen;
    u32 txL1cAmNewSduLen;
    u32 txL1cAmReSduLen;
}sduTput_t;

typedef struct
{
    sduStatics_t    sduStaticsCnt[2];       /*0 - um 1 -- am*/

    u32 txReportTput;
    u64 txReportTputLen;

    u32 ttiIndCnt;        
    u32 ttiIndBeconCnt;
    u32 ttiIndCtrlCnt;
    u32 ttiIndDataCnt;
    u32 ttiIndErrCnt;
    
    u32 ttiIndTxCtrlFinshIndCnt;
    u32 ttiIndTxFinshIndCnt;
    
    u64 ttiIndTxFinshLen;
    cipherPrintInfo_t cipherCnt;

    sduTput_t totalSduTput[2];
    
}txMacSduStatistics_t;

typedef struct
{
    struct list_head    listNode;
    u16             used; 
    u16             lastFlag;
    u16             totalLen;
    u16             recvLen; 
    u32             timestamp;
    tDataSduHeader  sduhead;
    u8              *pSduData;
} reSegSduItem_t;

typedef struct
{
    u32             capacity;   /*实际存放的带重组数据个数*/
    reSegSduItem_t  *sduElem;    

    struct list_head sduReasmList;

} reSegSduItemPool_t;

u8 get_macPduHdrFCS_linkMem(tData_Unit *pDataUnit,u32 start,u32 length);

void dmac_init();
tData_Unit *mac_unPackDataSduHdr_linkMem(u8 sduType,tDataSduHeader *pDataSduHdr,tData_Unit *pDataPktHeader,u32 *pDataHdrLen);
tData_Unit *mac_unPackPduHeader_linkMem(tData_Unit * pPduDataUnit,tMac_TB_Info *pstMacDlTbInfo);
tData_Unit* mac_parsSduDataBlk(tData_Unit * pPduSduStart,u32 sduLen);
tData_Unit * mac_packDataSduHdr_linkMem(u8 sduType,tDataSduHeader *pDataSduHdr);
u32 mac_packDataSduHdr_lineMem(u8 sduType, tDataSduHeader *pDataSduHdr,u8 *pSduHdrBuffer,u32 bufferLen);

tData_Unit * mac_ulMuxAsm_linkMem(tMac_TB_Info *pstMacUlTbInfo,u32 *pMacPduLen);
tData_Unit* mac_dataSduSplit(tData_Unit *    pSduDataHeader,u32 sduDataLen,u32 splitFirstSduDataLen);
int mac_unPackArqSdu_linkMem(u8 sduType,void *pArqSduInfo,tData_Unit *pSduPktHeader);
u16 mac_packArqSdu_lineMem(u8 sduType,void *pArqSduInfo,u8 *pArqBuffer,u16 bufferLen);
int mac_ulMuxAsm_lineMem(tMac_TB_Info *pstMacUlTbInfo,u8 *pPduHdrBuffer,u32 bufferLen);
int mac_ulMuxAsm_lineMem_tx(macPduInfo_t* pMacPduInfo,u8 *pPduHdrBuffer,u16 *payloadLen,u32 bufferLen, txMacPduDMACtrl_t* dmaCtrl);
u32 mac_unPackDataSduHdr_lineMem(u8 sduType,tDataSduHeader *pDataSduHdr,u8 *pPayLoad,u32 payLoadLen);
int mac_unPackPduHeader_lineMem(u8 *pPduData,u32 pduLen,tMac_TB_Info *pstMacDlTbInfo,u32 *parsLen);
u32 mac_unPackArqSdu_lineMem(u8 sduType,void *pArqSduInfo,u8 *pPayLoad,u32 payLoadLen);
u32 get_macPduHeaderLen_lineMem(tMac_TB_Info *pstMacUlTbInfo);
BOOL checkFcsValue(u8 *pSduHdr,u32 hdrlen,u8 fcsEpt);
u8 getNextHopNodeId(u8 nodeId);
u8 getSelfNodeId();
void system_data_free(void* ptr);
// disable data validate func, enable it when necessary 
#if 0
void validateDataBuff(u8* pData, u16 length);
#endif

/*
*  current injection is only for node id
*  integration test only
*/
void nodeInfoMacInjection(u32* param0);
void rxMacMemoryFree(u8* p, const char *func, u32 line);


/*
*  for rx mac pdu memory allocation.
*  2 methods are defined. system defined malloc and 
*  SON defined blockget
*/

u8* rxMacMemoryAlloc(u16 byteLen, const char *func, u32 line);
void initArqReportCtrl();
u32 cipher_complex_convert(u16 base_value, u8 rule);
u16 cipher_generate_base(u16 a, u16 b);

void nbrNodeOfflineCheck(void);
void nbrNodeOfflineRstTxMac(u8 nodeId);
void nbrNodeOfflineRstRxMac(u8 nodeId);
void nbrNodeOfflineRstCipher(u8 nodeId);

#define rxMacMemoryRelease(p)  rxMacMemoryFree(p, __func__,__LINE__)

u32 calcTxMacSduCnt();
u32 calcTxMacDataSduCnt();

void reSegReassembleInit(void);
void reSegSduReassembleTimeoutCheck(void);
void freeReSegSduItem(reSegSduItem_t *item);
reSegSduItem_t *reSegSduReassembleData(tDataSduHeader *pHeader, u8 *pData, u32 dataLen, BOOL isUm);

void mac_rlf_clear(u32 node_list);

#endif
