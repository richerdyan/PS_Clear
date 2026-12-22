/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _TX_MAC_TASK_H_
#define _TX_MAC_TASK_H_

#include "data_type_def.h"
#include "psinterface.h"
#include "mac_common.h"
#include "mac_rlc_common.h"
#include <assert.h>

// tx mac pendling list protection is disabled by default, and using assert instead.
#define TXMAC_PENDING_LIST_PROTECT 1

#define SDU_SN_MASK                 (0x3FF)
#define MAX_TPUT_NUM                (4)
#define REPORT_TPUT_DIFF            (2)

typedef struct
{
    u8 control_buff_id:2;
    u8 psch_datatype:3;
    u8 hasNewData:1;//1 
    u8 reserve:2;
    u8 frame;
    u8 subframe;
    u8 target_nodeid;
    u32 max_tb_size;
    u16 payload_size;
    
    //following is interface for L1C & TX MAC
    Shared_Pdu_Buffer_Info* current_pdu_info;
    u8 *pdubuffer[2];//given by L1C 
}Current_tx_info;

typedef struct
{
    SDU_SPLIT_STAT_E splitStat;  // for splitting status
    SDU_RELEASE_LOCK_E  release;  // if data finish, this data will be unlock for resource collection
    u16 splittedLen;                // for the splitted length of the payload. in case of head, data is counted from head
                                    // in case of tail, length means data is counted from tail. so need to calculated the data address offset.
    tDataSduInfo        sdu;        // original data information from rx or host.
}tDataSduInfoTx_t;

// ring buffer for am / um pending list for new sdu from host and neighbor's relay data
typedef struct
{
    tDataSduInfoTx_t* elem;  // array entry
    u16 headIdx;             // head position
    u16 currLen;             // current length
    
}txRingBuffer_t;

// ring buffer for am / um pending list for new sdu from host and neighbor's relay data
typedef struct
{    
    u16 head;       /* 头地址 */
    u16 tail;       /* 尾地址 */
    u32 capacity;   /* FIFO长度，实际存放的数据*/

    tDataSduInfo *elem;  // array entry
}rxRingBuffer_t;

typedef struct
{
    u32 tPutFlag[NODE_CAPACITY];

    u32 newTxSduNum[NODE_CAPACITY][DATA_PRIORITY_LEVEL_MAX];    
    u32 newTxBytes[NODE_CAPACITY][DATA_PRIORITY_LEVEL_MAX];

    u32 reTxSduNum[NODE_CAPACITY];
    u32 reTxBytes[NODE_CAPACITY];

    u32 arqRptSduNum[NODE_CAPACITY];
    u32 arqRptBytes[NODE_CAPACITY];

	u32 harqnum[NODE_CAPACITY];


}tPutStatistic_t;

typedef struct 
{
    u32 nodeIdx;
    u32 umSduPrioNum;
    u32 umSduInfo[DATA_PRIORITY_LEVEL_MAX];
    u32 amSduPrioNum;
    u32 amSduInfo[DATA_PRIORITY_LEVEL_MAX];   
}nodeSduInfo_t;

// use u64 to do easy statistics in case there is a wrap-around / overflow of the the u32
typedef struct
{
    u32 totalTxBytesNum;
    u32 totalTxSduNum;
    
    u8 tail;

    tPutStatistic_t  increaseTput[NODE_CAPACITY];

    u32 nodeNum;
    nodeSduInfo_t    nodeSduInfo[NODE_CAPACITY];
    
    /* error control for multi message sending error*/
}txTputStatistic_t;

typedef struct
{
    u16 sn_host2InitDst[NODE_CAPACITY];
    u16 sn_host2NextHop[NODE_CAPACITY];
}txUmManagement_t;


typedef struct
{
    AM_SDU_STAT_E sduSts;          // am entity status for sdu
    u8 transmittedTimes;           // transmitted times
    u16 sduSendSN;                 // next hop sn, record of the generated one, in case for the arq retransmitting
    u32 initSendSduSN;             // src sdu sn from host,  in case for the arq retransmitting, currently is not used due to the init sn is given by app(host)
    u32 txTick;
    u32 nakHarqDelayTick;    
    tDataSduInfoTx_t sduInfoTx;    // data status and information.
}txAmEntitySdu_t;


typedef struct
{
    BOOL isEmpty;
    txAmEntitySdu_t* pTxAmEntitySduBuffer;
    u16 arqWinStartIdx;
    u16 arqWinLen;
    u32 ttlTick;    // time-to-live tick
    u32 token_host2NextHop;  // token for AM procedure, if there is no reset condition triggered, token will never be changed, 
                                            //but if mac reset condition is fulfilled, tx am proc will increase token to indicate this is a new am proc
                                            // token will be tagged along with data all the time.
    u16 sn_host2NextHop;   // seed for each AM entity of next hop, for generating usage.
}txAmEntity_t;


typedef struct
{
    txAmEntity_t amEntity[NODE_CAPACITY];
    u16 sn_host2InitDst[NODE_CAPACITY];
}txAmManagement_t;

#ifdef DYN_SF_SCHDL

typedef struct res_mon_ctl{
	BOOL res_check_start;
	BOOL start_res_req;
	u32  last_used_tbsize;  //use this value as sfs caluation for next half calucation
	u16  waiting_ticks;   //in unit of 10ms
	u32  last_recv_data_sf_time; //record the ticks value of last time of receiving sfs.
	BOOL res_req_sent_in_master;   // TRUE: resource sent in expected frame of half superframe , FALSE: resource not sent in expected frame in half superframe
	BOOL res_grant_sent_in_air; // TRUE:for master to check grant SDU has been sent to MAC buffer, FALSE: no sending in air.
	u8   curr_used_prio;       //check the actual sending MAC buffer ,to get real prio under used.
	BOOL escalate_prio;         //need to escalate prio so it could get resource assignment from master.
	                     
}res_mon_ctl_t;

#pragma pack(push, 1)

typedef struct
{
	u8 total_data;
	u8 reTX_times;
}rank_data_req;
/*this struct is for message RX_NW_BANDWIDTH_REQUEST_RX_IND*/
#pragma warning(push)
#pragma warning(disable:4200)
typedef struct
{
	u8     seq;
	u8     req_data_amount;
	u8     pri_bitmap :4;
	u8     reserved:4;
	rank_data_req data_req[0];  //the size of this field depends on ie:pri_bitmap;
}BANDWIDTH_REQUEST_SDU_S;
#pragma pack(pop)

#pragma warning(pop)
void res_req_process_init(void);

s8  eval_sfs_for_target(u8 target_idx);

void eval_sfs_in_total(void);

BOOL has_data_in_mac_buff(void);

void mon_res_schedule(void);

void  get_cached_resource_req_data_in_master(void);

void fill_send_RES_REQ_SDU(macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts);

void resource_req_in_master_to_nw(void);

void report_txdata_in_master(void);

BOOL is_sending_res_req_chance(u8 target_frame);

void harq_retx_pdu_req_hdl(L1C_MAC_RETX_PDU_DEMAND_MSG_S *msgbody);

void node_res_calc_opti(void);
void master_res_calc_opti(void);

#endif
#define TXMAC_ASSERT  assert



void txMacTaskEntry(ul32 taskInPara);
void initTxMacRlc();
void resetMacAmEntity(u8 nodeId);
void arqEntityElemRelease(txAmEntitySdu_t* pElem);
void fillDataPdu(u8 tbBitmap, u32 maxtbsize, u8 targetNodeId, u8* dataBuffer[2]);
void fillDataPduAm(u8 tbBitmap, u32 maxtbsize, u8 targetNodeId, u8* dataBuffer[2]);
void fillDataPduUm(u8 tbBitmap, u32 maxtbsize, u8 targetNodeId, u8* dataBuffer[2]);
void fillBeaconPdu(u8 tbBitmap, u32 maxtbsize, u8* dataBuffer[2]);
void fillControlPdu(u8 tbBitmap, u32 maxtbsize, u8* dataBuffer[2], u8 arqOnly);
void fillArqFeedbackSdu(u8 nodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts);
void fillArqDiscardSdu(u8 nodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts);
void mac_arq_feedback_msg_hdl(RX_TX_ARQ_FEEDBACK_MSG_S* msg);
BOOL setAmArqNack(u8 nextHopId, u16 arqNakSn, u16* offsetArqHeadOffset);
void updateAmArqWindow(u8 nextHopId);
BOOL hasSduInPendingList(SDU_TYPE_E sduType, u8 nodeId, u16* pPayloadLen, SDU_SPLIT_STAT_E* pSplitStat, u16* pSplittedLen, u8* optMacAddrEn);
void new_data_tx_request_hdl(APP_TX_NEW_DATA_TX_REQUEST_MSG_S* msg);
void mac_data_relay_from_rx_hdl(RX_TX_DATA_RELAY_MSG_S* msg);
void tx_mac_periodic_timer_hdl();
void reportTxDataBytes();
void fillControlSdu(macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts);
void mac_muxAsm_lineMem(u8 nextHopNodeId, MAC_SUB_FRAME_TYPE_E subFrameType, macPduInfo_t* pMacPduInfo, u8* mPduAddr, u16*payloadLen, txMacPduDMACtrl_t* dmaCtrl);
RET_STAT_E pushSduToPendingList(SDU_TYPE_E sduType, u8 nodeId, tDataSduInfo* pSdu);

txMacPduDMACtrl_t* constructTxMacPduDMACtrl();
BOOL triggerTxMacPduDMACtrl(txMacPduDMACtrl_t* pThis);
void destructTxMacPduDMACtrl(txMacPduDMACtrl_t* pThis);
void fallbackTxMacPduDMACtrl(txMacPduDMACtrl_t* pThis);

void txMacPduDMACtrlCfgSduDMA(txMacPduDMACtrl_t* pThis, u8* dst, u8* src, u16 len);
void txMacPduDMACtrlFinSduDMA(txMacPduDMACtrl_t* pThis);
void txMacPduDMACtrlCfgSduRel(txMacPduDMACtrl_t* pThis, u8* addr);
void txMacPduDMACtrlSrcSduRel(txMacPduDMACtrl_t* pThis);

int addNewSduDataToSduPendingList(u8 dstNodeId, SDU_TYPE_E sduType, u8 dataType, u8 sduDataPriority, u16 length, u8* pSDU);
int addRelaySduDataToSduaPendingList(SDU_TYPE_E sduType, PDU_HEAD_S *pPduHead, U16 usSdulen, U8* pucPayload);
int addEncrySduDataToSduPendingList(u8 dstNodeId, SDU_TYPE_E sduType, u8 sduDataPriority, tDataSduInfo *newSduInfo);
u32 fixSduPriorityRxRingBuffiIsFull(SDU_TYPE_E sduType, u8 nodeId, u32 sduDataPriority);
u32 fixSduPriorityRxRingBuffSduCount(SDU_TYPE_E sduType, u8 nodeId, u32 sduDataPriority);
u32 fixNodeTxRingBuffSduCount(SDU_TYPE_E sduType, u8 nodeId);
u32 fixSduPriorityRxRingBuffiFreeCount(SDU_TYPE_E sduType, u8 nodeId, u32 sduDataPriority);

#ifdef WIN32
static inline u8 getNodeIdx(u8 nodeId)
{
    // assumption is : node id is from 1 to 32, if the node id is other value, need to do mapping.
    if((nodeId == 0) || (nodeId > 32))
    {
        printf("nodeId: %d, oneHopMap:%x connectMap[0]-[1]:%x-%x \n",nodeId, get_neighbour_list()->nListFor1HopMap, 
			       get_topology()->connectMap[0], get_topology()->connectMap[1]);
    }
    TXMAC_ASSERT(nodeId > 0);
    return ((nodeId & NODE_CAPACITY_MSK) - 1);
}
#else
  _NO_INSTRUMENT_   
static inline u8 getNodeIdx(u8 nodeId, const char *funcN, u32 line)
{
    // assumption is : node id is from 1 to 32, if the node id is other value, need to do mapping.
    if(nodeId == 0)
    {
        printf("nodeId: %d, oneHopMap:%lx connectMap[0]-[1]:%lx-%lx, func: %s, line:%ld \n",nodeId, get_neighbour_list()->nListFor1HopMap, 
			       get_topology()->connectMap[0], get_topology()->connectMap[1], funcN, line);
        return 0;
	}
    //TXMAC_ASSERT(nodeId > 0);
    return ((nodeId & NODE_CAPACITY_MSK) - 1);
}
#endif

  _NO_INSTRUMENT_   
static inline void setBitmap64(u16 pos, u16* arr)
{
// LSB Set
#if 0
    u16 lsb = 0x0001;
    if(pos < 16){
        arr[0] |= lsb << pos;
    }else if(pos < 32){
        arr[1] |= lsb << (pos-16);
    }else if(pos < 48){
        arr[2] |= lsb << (pos-32);
    }else if(pos < 64){
        arr[3] |= lsb << (pos-48);
    }
#else
// MSB Set
    u16 msb = 0x8000;
    u16 arrIdx = 0;
    u16 posIdx = 0;

    if(pos > TX_AM_ARQ_MAX_WIN_LEN)
    {
        return;
    }

    arrIdx = pos >> 4;
    posIdx = pos - 16 * arrIdx;
    
    arr[arrIdx] |= msb >> posIdx;

#if 0
    if(pos < 16){
        arr[0] |= msb >> pos;
    }else if(pos < 32){
        arr[1] |= msb >> (pos-16);
    }else if(pos < 48){
        arr[2] |= msb >> (pos-32);
    }else if(pos < 64){
        arr[3] |= msb >> (pos-48);
    }
#endif    
#endif
    return;
}

  _NO_INSTRUMENT_   
static inline u8 numWordBitmap64(u16* arr)
{
    int i = 0;
    u8 numWord = 0;

    for(i = 0; i < 32; i++)
    {
        if(arr[i])
        {
            numWord = i + 1;
        }
    }

    return numWord;
    
#if 0
    if(arr[3] > 0){
        return 4;
    }else if(arr[2] > 0){
        return 3;
    }else if(arr[1] > 0){
        return 2;
    }else if(arr[0] > 0){
        return 1;
    }else{
        return 0;
    }
#endif    
}

  _NO_INSTRUMENT_   
static inline BOOL isSetBitmap64(u16 pos, u16* arr)
{
#if 0
// LSB Set
    u16 lsb = 0x0001;
    if(pos < 16){
        return ((arr[0] & (lsb << pos)) != 0);
    }else if(pos < 32){
        return ((arr[1] & (lsb << (pos-16))) != 0);
    }else if(pos < 48){
        return ((arr[2] & (lsb << (pos-32))) != 0);
    }else if(pos < 64){
        return ((arr[3] & (lsb << (pos-48))) != 0);
    }
#else
// MSB Set
    u16 msb = 0x8000;
    u16 arrIdx = 0;
    u16 posIdx = 0;

    if(pos > TX_AM_ARQ_MAX_WIN_LEN)
    {
        return FALSE;
    }

    arrIdx = pos >> 4;
    posIdx = pos - 16 * arrIdx;
    
    return ((arr[arrIdx] & (msb >> posIdx)) != 0);

#if 0
       
    if(pos < 16){
        return ((arr[0] & (msb >> pos)) != 0);
    }
    else if(pos < 32)
    {
        return ((arr[1] & (msb >> (pos-16))) != 0);
    }
    else if(pos < 48)
    {
        return ((arr[2] & (msb >> (pos-32))) != 0);
    }
    else if(pos < 64)
    {
        return ((arr[3] & (msb >> (pos-48))) != 0);
    }
    else
    {
        return FALSE;
    }    
#endif
#endif
}

// Check remaining mac pdu capacity for 1 um sdu
  _NO_INSTRUMENT_   
static inline BOOL hasBitsForOneUm(u32 currLenCapacity, u8 currSduNum, u16 payloadLen, u8 macAddressEn, u8 cipherEn)
{
     u32 macSduOverhead = MAC_HEADER_SDU_OVERHEAD_LEN - (currSduNum & 1);
     u32 sduHeader = GET_MAC_HEADER_SDU_LEN(macAddressEn, cipherEn, 0);
     return (currLenCapacity >= (macSduOverhead + sduHeader + payloadLen));
}

// Check remaining mac pdu capacity for 1 am sdu
  _NO_INSTRUMENT_   
static inline BOOL hasBitsForOneAm(u32 currLenCapacity, u8 currSduNum, u16 payloadLen, u8 macAddressEn, u8 cipherEn)
{
     u32 macSduOverhead = MAC_HEADER_SDU_OVERHEAD_LEN - (currSduNum & 1);
     u32 sduHeader = GET_MAC_HEADER_SDU_LEN(macAddressEn, cipherEn, 0);
          
     return (currLenCapacity >= (macSduOverhead + sduHeader + payloadLen));
}
// calc bits for 1 am
  _NO_INSTRUMENT_   
static inline u16 getBitsForOneAm(u32 currLenCapacity, u8 currSduNum, u8 macAddressEn, u8 cipherEn)
{
     u32 macSduOverhead = MAC_HEADER_SDU_OVERHEAD_LEN - (currSduNum & 1);
     u32 sduHeader = GET_MAC_HEADER_SDU_LEN(macAddressEn, cipherEn, 0);

     return (u16)(currLenCapacity - (macSduOverhead + sduHeader));
}

// Check remaining mac pdu capacity for 1 nw sdu
  _NO_INSTRUMENT_   
static inline BOOL hasBitsForOneNwSdu(u32 currLenCapacity, u8 currSduNum, u16 payloadLen)
{
     u32 macSduOverhead = MAC_HEADER_SDU_OVERHEAD_LEN - (currSduNum & 1);
     return (currLenCapacity >= (macSduOverhead + payloadLen));
}


static inline u32 rx_ring_buffer_isEmpty(rxRingBuffer_t *pRingBuffer)
{    
    return pRingBuffer->head == pRingBuffer->tail;
}

static inline u32 rx_ring_buffer_isFull(rxRingBuffer_t *pRingBuffer)
{
    return (((pRingBuffer->tail + 1) % pRingBuffer->capacity)  == pRingBuffer->head);    
}

static inline u32 rx_ring_buffer_count(rxRingBuffer_t *pRingBuffer)
{
    if(pRingBuffer->tail >= pRingBuffer->head)
    {
         return (pRingBuffer->tail - pRingBuffer->head);       
    }
    else
    {
        return (pRingBuffer->capacity + pRingBuffer->tail - pRingBuffer->head);
    }
}
static inline u32 rx_ring_buffer_free_count(rxRingBuffer_t *pRingBuffer)
{
    return (pRingBuffer->capacity - 1) - rx_ring_buffer_count(pRingBuffer);
}

/* Queue a small latency-sensitive payload for the SF1 control PDU.  It is
 * packed only after FI and ARQ feedback, so control-plane traffic keeps
 * priority; callers fall back to the normal data path when this returns -1. */
int txMacQueueUrgentData(u8 dstNodeId, u8 rlcMode, u8 sduDataPriority,
                         u16 length, u8* pSDU, u8 cipherFlag, u8 cipherInfo,
                         u16 srcSn);
/* Return 1 if the urgent-control FIFO holds a pending packet for dstNodeId. */
u8 txMacUrgentActiveTo(u8 dstNodeId);
#endif
