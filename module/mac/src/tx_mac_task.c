/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "psinterface.h"
#include   "tx_mac_task.h"
#include   "pl_log.h"
#include   "simu_common.h"
#include   "sysmem.h"
#include   "sysmem_second.h"
#include   "mac_common.h"
#include   "node_infos_base.h"
#include   "nw_buffer.h"
#include   "mac_rlc_common.h"
#include   "app_task.h"
#include   "tx_mac_data_task.h"
#include   "nw_access.h"
#ifdef DYN_SF_SCHDL
#include   "l1c_common.h"
#endif
#undef   THIS_MODULE
#define THIS_MODULE           MODULE_TXMAC

#define TX_MAC_DEBUG_VERBOSE 0

/* Queue small latency-sensitive payloads for SF1 control PDUs.  A single
 * control-buffer slot is not enough for an ICMP burst: every new packet used
 * to overwrite the previous pending packet.  Keep a small FIFO here and let
 * fillControlPdu drain several entries per control PDU. */
#define TX_URGENT_QUEUE_DEPTH   (32)
#define TX_URGENT_FREE_MAX      (32)
typedef struct
{
    u8* payload;
    u16 len;
}txUrgentQueueEntry_t;

static txUrgentQueueEntry_t s_urgentQueue[TX_URGENT_QUEUE_DEPTH];
static u8  s_urgentQueueHead;
static u8  s_urgentQueueTail;
static u8  s_urgentQueueCount;
static u8* s_urgentToFree[TX_URGENT_FREE_MAX];
static u8  s_urgentToFreeCount;

int txMacQueueUrgentData(u8 dstNodeId, u8 rlcMode, u8 sduDataPriority,
                         u16 length, u8* pSDU, u8 cipherFlag, u8 cipherInfo,
                         u16 srcSn)
{
    u8* msg = TX_NULL;
    nwUrgentDataMsg_t* pUrgent;
    u16 total;
    tx_mac_buff_t* lockBuf = TX_NULL;
    u32 semSts;
    BOOL queued = FALSE;

    if((pSDU == TX_NULL) || (length == 0) || (length > NW_URGENT_DATA_MAX_LEN))
    {
        return -1;
    }

    total = (u16)(1U + sizeof(nwUrgentDataMsg_t) + length);
    if(osalBlockGetApi((void**)&msg, SDU_BLOCK, total, 0, __func__, __LINE__) != TX_SUCCESS)
    {
        return -1;
    }
    memset(msg, 0, total);
    msg[0] = (u8)NW_URGENT_DATA;
    pUrgent = (nwUrgentDataMsg_t*)(msg + 1);
    pUrgent->srcNodeId = get_own_node_id();
    pUrgent->dstNodeId = dstNodeId;
    pUrgent->sduType = rlcMode;
    pUrgent->cipherFlag = cipherFlag;
    pUrgent->cipherInfo = cipherInfo;
    pUrgent->priority = sduDataPriority;
    pUrgent->srcSn = srcSn;
    pUrgent->dataLen = length;
    memcpy(pUrgent->data, pSDU, length);

    semSts = ENTER_TX_MAC_BUFF(lockBuf);
    if((semSts == TX_SUCCESS) &&
       (s_urgentQueueCount < TX_URGENT_QUEUE_DEPTH))
    {
        s_urgentQueue[s_urgentQueueTail].payload = msg;
        s_urgentQueue[s_urgentQueueTail].len = total;
        s_urgentQueueTail++;
        if(s_urgentQueueTail >= TX_URGENT_QUEUE_DEPTH)
        {
            s_urgentQueueTail = 0;
        }
        s_urgentQueueCount++;
        queued = TRUE;
    }
    if(semSts == TX_SUCCESS)
    {
        LEAVE_TX_MAC_BUFF;
    }

    if(!queued)
    {
        /* Let the caller fall back to the normal UM pending queue instead of
         * silently overwriting an already queued ICMP packet. */
        osalBlockPutApi((void*)msg, __func__, __LINE__);
        return -1;
    }

    plLog(INF, "FIDBG urgent ctrl: queued dst=%u len=%u cipher=%u\r\n",
          (unsigned int)dstNodeId, (unsigned int)length, (unsigned int)cipherFlag);
    return 0;
}


/* Return 1 if the urgent-control FIFO holds a pending packet for dstNodeId,
 * else 0.  Called by the NW resource-grant scheduler to decide whether to
 * reserve urgent-data RUs for that one-hop link. */
u8 txMacUrgentActiveTo(u8 dstNodeId)
{
    u8 active = 0;
    u8 i;
    tx_mac_buff_t* nwMsgBuff = TX_NULL;
    u32 semSts;

    semSts = ENTER_TX_MAC_BUFF(nwMsgBuff);
    if(semSts == TX_SUCCESS)
    {
        for(i = 0; i < s_urgentQueueCount; i++)
        {
            u8 idx = (u8)((s_urgentQueueHead + i) % TX_URGENT_QUEUE_DEPTH);
            u8* payload = s_urgentQueue[idx].payload;
            if((payload != TX_NULL) &&
               (((nwUrgentDataMsg_t*)(payload + 1))->dstNodeId == dstNodeId))
            {
                active = 1;
                break;
            }
        }
        LEAVE_TX_MAC_BUFF;
    }

    return active;
}
#define TX_MAC_DMA_TIMING_PROFILE 0
// uncomment or add compiling opt if tx mac need to be enabled.

#ifdef DYN_SF_SCHDL
static res_mon_ctl_t res_ctl;
#endif

// just for debug
#ifdef PC_TEST
#define TXMAC_TAG_VAL(dbg, tag, val)
#else
#define TXMAC_TAG_VAL(dbg, tag, val)  ((dbg) = (((u32)tag) | (((u32)(val)) << 16)))
#endif

#define TX_MAC_DMA_DBG_PRINT 0
u8 g_TxMAC_UT_ARQ_FB_En = 0;

#ifdef PC_TEST
extern u32 g_ut_pdu_size[2];
extern u16 g_ut_periodic_timer_hdl_tx;
#endif

  _NO_INSTRUMENT_   extern u8 get_net_dist(void);
extern s32 g_dmaInitSts;
extern unsigned char cipherMode;

const u8 INC_RETX_NUM_MAX = 15;
const u16 INC_TX_BYTES_NUM_MAX = 0xFFFF;

Current_tx_info tx_info = {0};

Shared_Pdu_Buffer_Info  g_pdu_shared_ringbuffer[4] = {0};//this buffer is filled by TX at n-4, and L1C read at n-3, the buffer id is given by l1c 

macPduInfo_t g_macPduInfo[2]; // MPDU header

u8*  g_localControlBuffer[4];

//Beacon_info  g_localBeaconInfo;//prepared BY NW at n-5

//extern u8 *g_testPduBuffer;
//u32 g_testbeaconBuffer[128] = {0};
//u32 g_testControlBuffer[128] = {0};

// define pending list for um and am, similar data structure.
// in totoal, NODE_CAPACITY of the list for each neighbor 
rxRingBuffer_t g_rxAmPendingList[NODE_CAPACITY][DATA_PRIORITY_LEVEL_MAX] = {0};
rxRingBuffer_t g_rxUmPendingList[NODE_CAPACITY][DATA_PRIORITY_LEVEL_MAX] = {0};

// make room for all list buffers
tDataSduInfo g_rxAmPendingListBuffers[NODE_CAPACITY][APP_DATA_PRIORITY_LEVEL_MAX][MAC_AM_PENDING_LIST_LEN] = {0};
tDataSduInfo g_rxUmPendingListBuffers[NODE_CAPACITY][APP_DATA_PRIORITY_LEVEL_MAX][MAC_UM_PENDING_LIST_LEN] = {0};
tDataSduInfo g_rxAmRelayPendingListBuffers[NODE_CAPACITY][APP_DATA_PRIORITY_LEVEL_MAX][MAC_AM_RELAY_PENDING_LIST_LEN] = {0};
tDataSduInfo g_rxUmRelayPendingListBuffers[NODE_CAPACITY][APP_DATA_PRIORITY_LEVEL_MAX][MAC_UM_RELAY_PENDING_LIST_LEN] = {0};

txRingBuffer_t g_txUmPendingList[NODE_CAPACITY] = {0};
txRingBuffer_t g_txAmPendingList[NODE_CAPACITY] = {0};

// make room for all list buffers
tDataSduInfoTx_t g_txUmPendingListBuffers[NODE_CAPACITY][MAC_UM_PENDING_LIST_LEN] = {0};
tDataSduInfoTx_t g_txAmPendingListBuffers[NODE_CAPACITY][MAC_AM_PENDING_LIST_LEN] = {0};

// make room for tx AM entity sdu information.
txAmEntitySdu_t g_amEntitySduBuffers[NODE_CAPACITY][TX_AM_ARQ_MAX_WIN_LEN] = {0};

// define tx am management variables
txAmManagement_t sg_txAmManagementInfo = {0};


// define Um management variable
txUmManagement_t sg_txUmManagementInfo = {0};


// define global statistics for reporting tput to nw.
// attention: currently, we only use both variables in this file.
txTputStatistic_t sg_macLastReportedTput = {0};
txTputStatistic_t sg_macCurrentTput = {0};

u32   g_TxDmaAllocErrCnt = 0;

txMacPduDMACtrl_t g_txMacPduDMACtrlPool[TX_MAC_MAX_DMA_TASK] = {0};
Dma_Transfer g_txMacPduDMAConfigPool[TX_MAC_MAX_DMA_TASK] = {0};
macPduDMADbg_t g_txMacPduDMADebugPool[TX_MAC_MAX_DMA_TASK] = {0};
macDmaProfile_t g_txMacDmaProfile = {0};

unsigned int g_TickFillData = 0;
u16 g_txMacDataPayloadSize = 0;   /* data SDU bytes of the PDU being packed (ARQ feedback excluded) */
u32 g_srcUmSdnDataSn[NODE_CAPACITY] = {0};
u32 g_srcAmSdnDataSn[NODE_CAPACITY] = {0};

txMacSduStatistics_t    g_txMacSduStatistics = {0};


extern arqRptCtrl_t g_ArqRptCtrl;
const u16 MAX_ARQ_PAYLOAD_SIZE = (8<<1)  \
             + ARQ_FEEDBACK_SDU_INFO_FIX_PART_LEN;

u8 g_maxAmArqTxTimes = MAX_AM_ARQ_TX_TIMES;

tArqFeedBackSduInfo g_arqInfoBackUp[32] = {0};

dynPduPackInfo g_dynPduPackInfo = {0};

BOOL g_dbgPduLossTokenUpdate = FALSE;
u32    g_dbgPduLossToken = 0;

u32 g_dbg_delta_ttc = 0;
#if MAC_RST_TOKEN
static inline u32 genDataTokenProtoVer(u8 idx){
    const u32 PROTO_VER_MSK = 0x0000000F;
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    return (pAmEntity->token_host2NextHop & PROTO_VER_MSK);
}
static inline u32 genDataTokenNetType(u8 idx){
    const u32 NTYPE_MSK = 0x0000000F;
    const u32 NTYPE_SHFT = 4;
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    return ((pAmEntity->token_host2NextHop >> NTYPE_SHFT) & NTYPE_MSK);
}
static inline u32 genDataTokenNetID(u8 idx){
    const u32 NID_MSK = 0x000000FF;
    const u32 NID_SHFT = 8;
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    return ((pAmEntity->token_host2NextHop >> NID_SHFT) & NID_MSK);
}
#else
static inline u32 genDataTokenProtoVer(u8 idx){
    const u32 PROTO_VER_MSK = 0x0000000F;
    //txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    return (g_dbgPduLossToken & PROTO_VER_MSK);
}
static inline u32 genDataTokenNetType(u8 idx){
    const u32 NTYPE_MSK = 0x0000000F;
    const u32 NTYPE_SHFT = 4;
    //txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    return ((g_dbgPduLossToken >> NTYPE_SHFT) & NTYPE_MSK);
}
static inline u32 genDataTokenNetID(u8 idx){
    const u32 NID_MSK = 0x000000FF;
    const u32 NID_SHFT = 8;
    //txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    return ((g_dbgPduLossToken >> NID_SHFT) & NID_MSK);
}
#endif
// Hijack RX_TX_ARQ_FEEDBACK_MSG_S info bits window and rsv to compose the am arq token
static inline u16 getArqToken(u16 window, u8 rsv){
    const u16 WIN_MSK = 0x03FF;
    const u16 RSV_MSK = 0x003F;
    const u16 RSV_SHFT = 10;
    u16 rsv_u16 = rsv;
    return ((window & WIN_MSK) | ((rsv_u16 & RSV_MSK) << RSV_SHFT));
}

static inline void touchArqRpt(u8 targetNodeId, u32 tick, u32 bdgts){
#ifdef WIN32
    u8 idx = getNodeIdx(targetNodeId);
#else
    u8 idx = getNodeIdx(targetNodeId, __func__, __LINE__);
#endif
    u32 bdgtsCurr = g_ArqRptCtrl.arqRptElem[idx].arqByteBudgets;
    g_ArqRptCtrl.arqRptElem[idx].arqLastTxTs = tick;
    g_ArqRptCtrl.arqRptElem[idx].arqByteBudgets = (bdgts > bdgtsCurr) ? 0 : (bdgtsCurr-bdgts);
}

static inline u16 getArqRptSize(macPduInfo_t* pPdu){
    if(!pPdu->sduNum){return 0;} 
    u8 bufferIdx = pPdu->sduNum-1;
    return (ARQ_FEEDBACK_SDU_INFO_FIX_PART_LEN +  \
               ((1 + pPdu->astMacSduInfo[bufferIdx].sdu.stArqFeedBackInfo.sduFeedBackMapNumIdx) << 1));
}

#ifdef PC_TEST
static int Dma_Init(void) { return XST_SUCCESS; }
static int Dma_Instance_Create(u16 ChannelNum, Dma_Transfer_Complete_t Complete, u16* InstId) { *InstId = 0; return XST_SUCCESS; }
static int Dma_Data_Transfer(u16 InstId, Dma_Transfer* Data) { return XST_SUCCESS; }
static unsigned int TTC_getSleepTTCCounterValue(void){return 0;}

static unsigned int TTC_counterPerMs(){return 1000000;}

static unsigned int TTC_getCounterValue(void){return 0;}

extern void sdu_test_save_frag_info(tMacSduInfo *pAstMacSduInfo);

#endif

#if 0
#if defined(ZYNQ7S)
BOOL g_TxMacSduDMA = FALSE;
#else
BOOL g_TxMacSduDMA = TRUE;
#endif
#else
BOOL g_TxMacSduDMA = TRUE;
#endif

int push_elem_to_rx_ring_buffer(rxRingBuffer_t *pRingBuffer, tDataSduInfo *pElemData)
{
    u32 tail = 0;
    tDataSduInfo *pSduData = NULL;

    if(NULL == pRingBuffer || NULL == pElemData)
    {
        return -1;
    }
    
    if(rx_ring_buffer_isFull(pRingBuffer))
    {
        return -1;
    }

    tail = pRingBuffer->tail;

    pSduData = &pRingBuffer->elem[tail];
    
    memcpy(pSduData, pElemData, sizeof(tDataSduInfo));


#if TX_MAC_DEBUG
    plLog(INF, "push_elem_to_rx_ring_buffer push tail %d initDstnodeId %d priority %d pSDU %p payloadLen %d",
        pRingBuffer->tail, pElemData->initDestID, pElemData->priority, pSduData->pucPayload, pSduData->payloadLen);
#endif

#if TX_MAC_HIGH_DEBUG
    if(pElemData->priority == DATA_PRIORITY_LEVEL_0)
    {
        plLog(INF, "push_elem_to_rx_ring_buffer push tail %d initDstnodeId %d priority %d pSDU %p payloadLen %d",
        pRingBuffer->tail, pElemData->initDestID, pElemData->priority, pSduData->pucPayload, pSduData->payloadLen);
    }
#endif
#if 0

    int cmpRst = 0;
    
    cmpRst = memcmp(g_txSduData, pSduData->pucPayload, pSduData->payloadLen);
    if(cmpRst)
    {
        plLog(INF,"pushrxlist checkData dataCmpRes:%d len %d pucPayload %p", cmpRst, pSduData->payloadLen, pSduData->pucPayload);
    }
#endif
    
    pRingBuffer->tail = (tail + 1) % pRingBuffer->capacity;
    
    return 0;
    
}


tDataSduInfo *pop_elem_from_rx_ring_buffer(rxRingBuffer_t *pRingBuffer)
{
    tDataSduInfo    *sduInfo = NULL;
    
    if(rx_ring_buffer_isEmpty(pRingBuffer))
    {
        return NULL;
    }

    sduInfo = &pRingBuffer->elem[pRingBuffer->head];
    pRingBuffer->head = (pRingBuffer->head + 1) % pRingBuffer->capacity;
    return sduInfo;
}

int pop_batch_elem_from_rx_ring_buffer(rxRingBuffer_t *pRingBuffer, u32 maxPopSduCnt, u32 *actPopSduCnt, tDataSduInfo *batchPopSdu)
{
    u32 popSduCnt = 0;
    u32 sduCnt = 0;
    u32 tmpSduCnt = 0;

    if (pRingBuffer == NULL || batchPopSdu == NULL)
    {
        *actPopSduCnt = 0;
        return -1;
    }


    sduCnt = rx_ring_buffer_count(pRingBuffer);
    if(!sduCnt)
    {
        *actPopSduCnt = 0;
        return -1;
    }

    popSduCnt = (sduCnt >= maxPopSduCnt) ? maxPopSduCnt: sduCnt;

    // 4. 计算连续空间（避免边界问题）
    u32 toEnd = pRingBuffer->capacity - pRingBuffer->head;
    
    if (popSduCnt <= toEnd)
    {
        // 不跨边界情况
        memcpy(batchPopSdu, 
               &pRingBuffer->elem[pRingBuffer->head], 
               sizeof(tDataSduInfo) * popSduCnt);
    }
    else
    {
        // 跨边界情况
        tmpSduCnt = toEnd;
        
        // 第一部分：从head到数组末尾
        memcpy(batchPopSdu, 
               &pRingBuffer->elem[pRingBuffer->head], 
               sizeof(tDataSduInfo) * tmpSduCnt);
        
        // 第二部分：从数组开头继续
        memcpy(batchPopSdu + tmpSduCnt,  // 指针按元素大小偏移
               pRingBuffer->elem, 
               sizeof(tDataSduInfo) * (popSduCnt - tmpSduCnt));
    }


    pRingBuffer->head = (pRingBuffer->head + popSduCnt) % pRingBuffer->capacity;

    *actPopSduCnt = popSduCnt;

    return 0;
}

int rx_ring_buffer_init(rxRingBuffer_t *pRingBuffer, u16 capacity, tDataSduInfo *pDataSduInfoRx)
{
    if(NULL == pRingBuffer || NULL == pDataSduInfoRx)
    {
        return -1;
    }
    
    if (capacity == 0 || (capacity & (capacity - 1)) != 0)
    {
        return -1;
    }

    pRingBuffer->head = 0;
    pRingBuffer->tail = 0;

    pRingBuffer->capacity = capacity;
    pRingBuffer->elem = pDataSduInfoRx;

    return 0;
}

static inline u32 getAndIncUmSduSn(u8 initDestId){
#ifdef WIN32
    u8 initDestIdx = getNodeIdx(initDestId);
#else
    u8 initDestIdx = getNodeIdx(initDestId, __func__, __LINE__);
#endif    // get current new initSSN from database.
    u32 initSSn = g_srcUmSdnDataSn[initDestIdx];
    // update database.
    g_srcUmSdnDataSn[initDestIdx] = (initSSn + 1) & SDU_SN_MASK;
    // return ssn.
    return initSSn;
}
static inline u32 getAndIncAmSduSn(u8 initDestId){
#ifdef WIN32
    u8 initDestIdx = getNodeIdx(initDestId);
#else
    u8 initDestIdx = getNodeIdx(initDestId, __func__, __LINE__);
#endif
    // get current new initSSN from database.
    u32 initSSn = g_srcAmSdnDataSn[initDestIdx];
    // update database.
    g_srcAmSdnDataSn[initDestIdx] = (initSSn + 1) & SDU_SN_MASK;
    // return ssn.
    return initSSn;
}

int moveSdu(SDU_TYPE_E sduType, u32 nodeIdx, u32 sduPriority, u32 maxTxRingBuffSduCnt)
{
    u32 moveRingSduCnt = 0;
    u32 rxRingBuffSduCnt = 0;    
    u32 txRingBuffSduCnt = 0;
    rxRingBuffer_t  *rxRingBuffer = NULL;
    txRingBuffer_t  *txRingBuffer = NULL;
    tDataSduInfo    *sduInfo = NULL;
    // u16 sndSn = 0;
    u8  localNodeId = get_own_node_id();
    
    if(SDU_TYPE_UM_DATA == sduType)
    {
        rxRingBuffer = &g_rxUmPendingList[nodeIdx][sduPriority];
        txRingBuffer = &g_txUmPendingList[nodeIdx];        
        // sndSn = g_srcUmSdnDataSn[nodeIdx];
    }
    else
    {
        rxRingBuffer = &g_rxAmPendingList[nodeIdx][sduPriority];
        txRingBuffer = &g_txAmPendingList[nodeIdx];        
        // sndSn = g_srcAmSdnDataSn[nodeIdx]; 
    }


    rxRingBuffSduCnt = rx_ring_buffer_count(rxRingBuffer);
    if(!rxRingBuffSduCnt)
    {
        return -1;
    }

    txRingBuffSduCnt = txRingBuffer->currLen;  
    if(txRingBuffSduCnt >= maxTxRingBuffSduCnt)
    {
        return -1;
    }
    
    moveRingSduCnt = (maxTxRingBuffSduCnt - txRingBuffSduCnt) >= rxRingBuffSduCnt ? rxRingBuffSduCnt : (maxTxRingBuffSduCnt - txRingBuffSduCnt);        


#if TX_MAC_DEBUG
    plLog(INF, "moveSdu sduType %d nodeIdx %d sduPriority %d rxSduCnt %d maxTxSduCnt %d TxSduCnt %d moveRingSduCnt %d", 
            sduType, nodeIdx, sduPriority, rxRingBuffSduCnt, maxTxRingBuffSduCnt, txRingBuffSduCnt, moveRingSduCnt);
#endif

    for(u32 i = 0 ; i < moveRingSduCnt; i++)
    {
        sduInfo = &rxRingBuffer->elem[rxRingBuffer->head];
        if(NULL == sduInfo)
        {
            break;
        }
 
        u16 pos = txRingBuffer->headIdx + txRingBuffer->currLen;
        if(pos >= MAC_UM_PENDING_LIST_LEN)
        {
            pos = pos - MAC_UM_PENDING_LIST_LEN;
        }

        if(SDU_TYPE_UM_DATA == sduType)
        {
            if(localNodeId == sduInfo->initSrcID)
            {
                sduInfo->initSendSduSN = getAndIncUmSduSn( sduInfo->initDestID);
                txRingBuffer->elem[pos].splitStat = e_SDU_UNSPLIT;
            }
            else
            {
                txRingBuffer->elem[pos].splitStat = sduInfo->sduFragTag;
            }
        }
        else
        {
            // TBD: need to be debugged [boris]
            if(localNodeId == sduInfo->initSrcID)
            {
                sduInfo->initSendSduSN = getAndIncAmSduSn( sduInfo->initDestID);
                txRingBuffer->elem[pos].splitStat = e_SDU_UNSPLIT;
            }
            else
            {
                txRingBuffer->elem[pos].splitStat = sduInfo->sduFragTag;
            }
        }
        


        txRingBuffer->elem[pos].splittedLen = 0;
        txRingBuffer->elem[pos].release = e_SDU_LOCK;
        memcpy(&txRingBuffer->elem[pos].sdu, sduInfo, sizeof(tDataSduInfo));
        /* Payload ownership has moved to the TX ring: clear the source RX slot
         * pointer so the payload is not released twice on offline cleanup. */
        sduInfo->pucPayload = NULL;
        
        plLog(DBG,"moveSdu sduType %d i-sid %d i-did %d selfId %d i-sn %d sn %d len %d \n", 
             sduType, sduInfo->initSrcID, sduInfo->initDestID, localNodeId,
             sduInfo->initSendSduSN, sduInfo->sduSendSN, sduInfo->payloadLen);

        txRingBuffer->currLen++;

#if 0

        int cmpRst = 0;
        
        cmpRst = memcmp(g_txSduData, txRingBuffer->elem[pos].sdu.pucPayload, txRingBuffer->elem[pos].sdu.payloadLen);
        if(cmpRst)
        {
            plLog(INF,"moveSdu txlist checkData dataCmpRes:%d  isn %d len %d pucPayload %p",
                cmpRst, txRingBuffer->elem[pos].sdu.initSendSduSN, 
                txRingBuffer->elem[pos].sdu.payloadLen, txRingBuffer->elem[pos].sdu.pucPayload);
        }
#endif

        if(SDU_TYPE_UM_DATA == sduType)
        {
            g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduCnt++;
            g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduToTalLen += sduInfo->payloadLen;
            g_txMacSduStatistics.sduStaticsCnt[0].pushPriTxSduCnt[sduPriority]++;
            g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduDataTypeCnt[sduInfo->dataType]++;
        }
        else
        {
            g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduCnt++;
            g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduToTalLen += sduInfo->payloadLen;
            g_txMacSduStatistics.sduStaticsCnt[1].pushPriTxSduCnt[sduPriority]++;            
            g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduDataTypeCnt[sduInfo->dataType]++;   
        }
        rxRingBuffer->head = (rxRingBuffer->head + 1) % rxRingBuffer->capacity;

    }

    
    plLog(DBG, "movesdp sduType %d nodeIdx %d sduPriority %d sdumove %d rxBuffer(h-%d t-%d) txBuffer %d", 
            sduType, nodeIdx, sduPriority, moveRingSduCnt, rxRingBuffer->head, rxRingBuffer->tail, txRingBuffer->currLen);

    return 0;

}

void moveUmSdu(u32 nodeIdx, u32 maxTxRingBuffSduCnt, nodeSduInfo_t *nodeSduInfo)
{
    u32 dataPriorityGroup = 0;
    u32 priorityIdx1 = 0;
    u32 priorityIdx2 = 0;
    u32 txRingSduCnt = 0;

    txRingSduCnt = g_txUmPendingList[nodeIdx].currLen;
    if(txRingSduCnt >= maxTxRingBuffSduCnt)
    {
        return;
    }

    for (dataPriorityGroup = 0; dataPriorityGroup < 3; dataPriorityGroup++)
    {       
        priorityIdx1 = dataPriorityGroup;
        priorityIdx2 = dataPriorityGroup + 3;

#if 0
        if(nodeSduInfo)
        {
            if(nodeSduInfo->umSduInfo[priorityIdx1])
            {
                moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx1, maxTxRingBuffSduCnt);                
            }
        }
        else
        {
            moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx1, maxTxRingBuffSduCnt);            
        }
        

        if(nodeSduInfo)
        {
            if(nodeSduInfo->umSduInfo[priorityIdx2])
            {
                moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx2, maxTxRingBuffSduCnt);                
            }        
        }
        else
        {
            moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx2, maxTxRingBuffSduCnt);
        }
#else
       if(nodeSduInfo)
       {
           if(nodeSduInfo->umSduInfo[priorityIdx1])
           {
               moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx1, maxTxRingBuffSduCnt);                
           }
       }
       else
       {
           moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx1, maxTxRingBuffSduCnt);            
       }
       
       if(nodeSduInfo)
       {
           if(nodeSduInfo->umSduInfo[priorityIdx2])
           {
               moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx2, maxTxRingBuffSduCnt);                
           }        
       }
       else
       {
           moveSdu(SDU_TYPE_UM_DATA, nodeIdx, priorityIdx2, maxTxRingBuffSduCnt);
       }
#endif
   }

    return;

}
void moveAmSdu(u32 nodeIdx, u32 maxTxRingBuffSduCnt, nodeSduInfo_t *nodeSduInfo)
{
     u32 dataPriorityGroup = 0;
     u32 priorityIdx1 = 0;
     u32 priorityIdx2 = 0;
     u32 txRingSduCnt = 0;

     txRingSduCnt = g_txAmPendingList[nodeIdx].currLen;
     if(txRingSduCnt >= maxTxRingBuffSduCnt)
     {
         return;
     }

     for (dataPriorityGroup = 0; dataPriorityGroup < 3; dataPriorityGroup++)
     {       
         priorityIdx1 = dataPriorityGroup;
         priorityIdx2 = dataPriorityGroup + 3;


         if(nodeSduInfo)
         {
             if(nodeSduInfo->amSduInfo[priorityIdx1])
             {
                 moveSdu(SDU_TYPE_AM_DATA, nodeIdx, priorityIdx1, maxTxRingBuffSduCnt);
             }

         }
         else
         {
             moveSdu(SDU_TYPE_AM_DATA, nodeIdx, priorityIdx1, maxTxRingBuffSduCnt);            
         }
         
         
         if(nodeSduInfo)
         {
             if(nodeSduInfo->amSduInfo[priorityIdx2])
             {
                 moveSdu(SDU_TYPE_AM_DATA, nodeIdx, priorityIdx2, maxTxRingBuffSduCnt);                
             }          
         }
         else
         {
             moveSdu(SDU_TYPE_AM_DATA, nodeIdx, priorityIdx2, maxTxRingBuffSduCnt);
         }
         
    }
    
    return;

}

void updateTxNodeSduInfo()
{
    int i = 0;
    int j = 0;
    int nodeNum = 0;
    int flag = 0;

    sg_macCurrentTput.nodeNum = 0;
    memset(&sg_macCurrentTput.nodeSduInfo[0], 0 , sizeof(nodeSduInfo_t) * NODE_CAPACITY);
    
    for(i = 0; i < NODE_CAPACITY; i++)
    {
        flag = 0;
        
        for(j = 0; j <  DATA_PRIORITY_LEVEL_MAX; j++)
        {
            if(!rx_ring_buffer_isEmpty(&g_rxUmPendingList[i][j]))
            {
                sg_macCurrentTput.nodeSduInfo[nodeNum].umSduInfo[j] = 1;
                sg_macCurrentTput.nodeSduInfo[nodeNum].nodeIdx = i;
                sg_macCurrentTput.nodeSduInfo[nodeNum].umSduPrioNum++;
                flag = 1;
            }
            
            if(!rx_ring_buffer_isEmpty(&g_rxAmPendingList[i][j]))
            {
                sg_macCurrentTput.nodeSduInfo[nodeNum].amSduInfo[j] = 1;
                sg_macCurrentTput.nodeSduInfo[nodeNum].nodeIdx = i; 
                sg_macCurrentTput.nodeSduInfo[nodeNum].amSduPrioNum++;                
                flag = 1;
            }
        }

        if(flag)
        {
            nodeNum++;
        }
    }

    sg_macCurrentTput.nodeNum = nodeNum;

    return;
}
void moveSduToTxRingBuffer()
{
    u32 i = 0;
    u32 nodeIdx = 0;

    if(!sg_macCurrentTput.nodeNum)
    {
        return;
    }

    for(i = 0; i < sg_macCurrentTput.nodeNum; i++)
    {
        nodeIdx = sg_macCurrentTput.nodeSduInfo[i].nodeIdx;

        if(sg_macCurrentTput.nodeSduInfo[i].umSduPrioNum)
        {
            moveUmSdu(nodeIdx, MAC_TX_PENDING_LIST_LEN >> 1, &sg_macCurrentTput.nodeSduInfo[i]);
        }

        if(sg_macCurrentTput.nodeSduInfo[i].amSduPrioNum)
        {
            moveAmSdu(nodeIdx, MAC_TX_PENDING_LIST_LEN >> 1, &sg_macCurrentTput.nodeSduInfo[i]);
        }
    }

    return;
}

void moveFixNodeSduToTxRingBuffer(u32 nodeId)
{
#ifdef WIN32
    u8 nodeIdx = getNodeIdx(nodeId);
#else
    u8 nodeIdx = getNodeIdx(nodeId, __func__, __LINE__);
#endif


    if(!cipherMode)
    {
        moveUmSdu(nodeIdx, DATA_SDU_MAX_COUNT >> 1, NULL);
        moveAmSdu(nodeIdx, DATA_SDU_MAX_COUNT >> 1, NULL);
    }
    else
    {
        moveUmSdu(nodeIdx, CIPHER_DATA_SDU_MAX_COUNT >> 1, NULL);
        moveAmSdu(nodeIdx, CIPHER_DATA_SDU_MAX_COUNT >> 1, NULL);
    }



    return;
}

void moveFixNodeUmSduToTxRingBuffer(u32 nodeId)
{
    nodeSduInfo_t    nodeSduInfo = {0};
    int i = 0;
    
#ifdef WIN32
    u8 nodeIdx = getNodeIdx(nodeId);
#else
    u8 nodeIdx = getNodeIdx(nodeId, __func__, __LINE__);
#endif

    nodeSduInfo.nodeIdx = nodeIdx;

    for(i = 0; i <  DATA_PRIORITY_LEVEL_MAX; i++)
    {
        if(!rx_ring_buffer_isEmpty(&g_rxUmPendingList[nodeIdx][i]))
        {
            nodeSduInfo.umSduInfo[i] = 1;
            nodeSduInfo.umSduPrioNum++;
        }
    }

    if(nodeSduInfo.umSduPrioNum)
    {
        if(!cipherMode)
        {
            moveUmSdu(nodeIdx, DATA_SDU_MAX_COUNT, &nodeSduInfo);
        }
        else
        {
            moveUmSdu(nodeIdx, CIPHER_DATA_SDU_MAX_COUNT, &nodeSduInfo);
        }    
    }
    
    return;
}
void moveFixNodeAmSduToTxRingBuffer(u32 nodeId)
{
    nodeSduInfo_t    nodeSduInfo = {0};
    int i = 0;

#ifdef WIN32
    u8 nodeIdx = getNodeIdx(nodeId);
#else
    u8 nodeIdx = getNodeIdx(nodeId, __func__, __LINE__);
#endif

    nodeSduInfo.nodeIdx = nodeIdx;

    for(i = 0; i <  DATA_PRIORITY_LEVEL_MAX; i++)
    {
        if(!rx_ring_buffer_isEmpty(&g_rxAmPendingList[nodeIdx][i]))
        {
            nodeSduInfo.amSduInfo[i] = 1;
            nodeSduInfo.amSduPrioNum++;
        }
    }

    if(nodeSduInfo.amSduPrioNum)
    {
        if(!cipherMode)
        {
            moveAmSdu(nodeIdx, DATA_SDU_MAX_COUNT, &nodeSduInfo);
        }
        else
        {
            moveAmSdu(nodeIdx, CIPHER_DATA_SDU_MAX_COUNT, &nodeSduInfo);
        }    
    }

    return;
}

u32 fixSduPriorityRxRingBuffiIsFull(SDU_TYPE_E sduType, u8 nodeId, u32 sduDataPriority)
{
    rxRingBuffer_t  *pRxPendingList = NULL;
    u8 nextHopNodeId = getNextHopNodeId(nodeId);
    u32 nextHopNodeIdX = 0;
    
    if(0 == nextHopNodeId)
    {   
        return 0;
    }

#ifdef WIN32
    nextHopNodeIdX = getNodeIdx(nextHopNodeId);
#else
    nextHopNodeIdX = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

    if(sduType == SDU_TYPE_UM_DATA)
    {
        pRxPendingList = &g_rxUmPendingList[nextHopNodeIdX][sduDataPriority];
    }
    else
    {
        pRxPendingList = &g_rxAmPendingList[nextHopNodeIdX][sduDataPriority];
    }

    return  rx_ring_buffer_isFull(pRxPendingList);
    
}

u32 fixSduPriorityRxRingBuffiFreeCount(SDU_TYPE_E sduType, u8 nodeId, u32 sduDataPriority)
{
    rxRingBuffer_t  *pRxPendingList = NULL;
    u8 nextHopNodeId = getNextHopNodeId(nodeId);
    u32 nextHopNodeIdX = 0;
    
    if(0 == nextHopNodeId)
    {   
        return 0;
    }

#ifdef WIN32
    nextHopNodeIdX = getNodeIdx(nextHopNodeId);
#else
    nextHopNodeIdX = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

    if(sduType == SDU_TYPE_UM_DATA)
    {
        pRxPendingList = &g_rxUmPendingList[nextHopNodeIdX][sduDataPriority];
    }
    else
    {
        pRxPendingList = &g_rxAmPendingList[nextHopNodeIdX][sduDataPriority];
    }

    return  rx_ring_buffer_free_count(pRxPendingList);
    
}

u32 fixSduPriorityRxRingBuffSduCount(SDU_TYPE_E sduType, u8 nodeId, u32 sduDataPriority)
{
    rxRingBuffer_t  *pRxPendingList = NULL;
    u8 nextHopNodeId = getNextHopNodeId(nodeId);
    u32 nextHopNodeIdX = 0;
    
    if(0 == nextHopNodeId)
    {   
        return 0;
    }

#ifdef WIN32
    nextHopNodeIdX = getNodeIdx(nextHopNodeId);
#else
    nextHopNodeIdX = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

    if(sduType == SDU_TYPE_UM_DATA)
    {
        pRxPendingList = &g_rxUmPendingList[nextHopNodeIdX][sduDataPriority];
    }
    else
    {
        pRxPendingList = &g_rxAmPendingList[nextHopNodeIdX][sduDataPriority];
    }

    return  rx_ring_buffer_count(pRxPendingList);
    
}


u32 fixNodeTxRingBuffSduCount(SDU_TYPE_E sduType, u8 nodeId)
{
    txRingBuffer_t  *pTxPendingList = NULL;
    u8 nextHopNodeId = getNextHopNodeId(nodeId);
    u32 nextHopNodeIdX = 0;
    
    if(0 == nextHopNodeId)
    {   
        return 0;
    }

#ifdef WIN32
    nextHopNodeIdX = getNodeIdx(nextHopNodeId);
#else
    nextHopNodeIdX = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

    if(sduType == SDU_TYPE_UM_DATA)
    {
        pTxPendingList = &g_txUmPendingList[nextHopNodeIdX];
    }
    else
    {
        pTxPendingList = &g_txAmPendingList[nextHopNodeIdX];
    }

    return  pTxPendingList->currLen;
    
}

u8 g_TxMacAmUmRRFlag = 0;

void txMacPduDMACtrlCfgSduDMA(txMacPduDMACtrl_t* pThis, u8* dst, u8* src, u16 len){
    // fill real dma api data structure.
    pThis->m_pDmaCfg->SrcData[pThis->m_pDmaCfg->SrcNum].Addr = (u32)src;
    pThis->m_pDmaCfg->SrcData[pThis->m_pDmaCfg->SrcNum].Size = len;
    pThis->m_pDmaCfg->DstData[pThis->m_pDmaCfg->DstNum].Addr = (u32)dst;
    pThis->m_pDmaCfg->DstData[pThis->m_pDmaCfg->DstNum].Size = len;
    pThis->m_pDmaCfg->SrcNum++;
    pThis->m_pDmaCfg->DstNum++;
    return;
}

void txMacPduDMACtrlFinSduDMA(txMacPduDMACtrl_t* pThis){
    pThis->m_status = e_DMA_CTRL_FIN;
#if TX_MAC_DMA_TIMING_PROFILE
    pThis->m_pDmaDbg->callBackTs = TTC_getSleepTTCCounterValue();
#endif
}

void txMacPduDMACtrlCfgSduRel(txMacPduDMACtrl_t* pThis, u8* addr){
    pThis->m_addr2Rel[pThis->m_num2Rel] = addr;
    pThis->m_num2Rel++;
}

void txMacPduDMACtrlSrcSduRel(txMacPduDMACtrl_t* pThis){
    u16 i = 0;
    for(i = 0; i < pThis->m_num2Rel; i++)
    {
        osalBlockPutApi((void *)pThis->m_addr2Rel[i], __func__, __LINE__);        
        g_txMacSduStatistics.sduStaticsCnt[0].relSduCnt++;
    }
    pThis->m_num2Rel = 0;
}

txMacPduDMACtrl_t* constructTxMacPduDMACtrl(){
    u8 i = 0;
    if((g_txMacDmaProfile.initSts != XST_SUCCESS) || (g_txMacDmaProfile.createSts != XST_SUCCESS)){
        return NULL;
    }
    for(i=0; i<TX_MAC_MAX_DMA_TASK; i++){
        if (g_txMacPduDMACtrlPool[i].m_status == e_DMA_CTRL_INIT){
            g_txMacPduDMACtrlPool[i].m_status = e_DMA_CTRL_ALLOC;
            g_txMacPduDMACtrlPool[i].m_num2Rel = 0;
            g_txMacPduDMACtrlPool[i].m_pDmaCfg = &g_txMacPduDMAConfigPool[i];
            g_txMacPduDMACtrlPool[i].m_pDmaDbg = &g_txMacPduDMADebugPool[i];
            g_txMacPduDMACtrlPool[i].m_pDmaCfg->SrcNum = 0;
            g_txMacPduDMACtrlPool[i].m_pDmaCfg->DstNum = 0;
            g_txMacPduDMACtrlPool[i].m_pL1Itf = tx_info.current_pdu_info;  // init l1c buffer indication address.
            g_txMacPduDMACtrlPool[i].m_cfgDma = txMacPduDMACtrlCfgSduDMA;
            g_txMacPduDMACtrlPool[i].m_finDma = txMacPduDMACtrlFinSduDMA;
            g_txMacPduDMACtrlPool[i].m_cfgRel = txMacPduDMACtrlCfgSduRel;
            g_txMacPduDMACtrlPool[i].m_srcRel = txMacPduDMACtrlSrcSduRel;
            return &g_txMacPduDMACtrlPool[i];
        }
    }
    g_TxDmaAllocErrCnt++;
    return NULL;
}

BOOL triggerTxMacPduDMACtrl(txMacPduDMACtrl_t* pThis){
    BOOL statusOK = FALSE;
    if(pThis->m_pDmaCfg->SrcNum > 0){

#ifdef PC_TEST
        pThis->m_pL1Itf->status = PDU_DELAY;
#else
        __asm volatile ("DMB");
        pThis->m_pL1Itf->status = PDU_DELAY;
        __asm volatile ("DMB");

#endif
       pThis->m_status = e_DMA_CTRL_CFG;

        s32 ret = Dma_Data_Transfer(g_txMacDmaProfile.instId, pThis->m_pDmaCfg);
        statusOK = (ret==XST_SUCCESS) ? TRUE : FALSE;
    }

    if (!statusOK){
        pThis->m_status = e_END_OF_DMA_CTRL_STAT;
    }

    return statusOK;
}

void fallbackTxMacPduDMACtrl(txMacPduDMACtrl_t* pThis){
    // note: m_pDmaCfg->SrcNum always equal to m_pDmaCfg->SrcNum->DstNum
    // so, just pick up m_pDmaCfg->SrcNum as the total number to transfer.
    u16 length =  pThis->m_pDmaCfg->SrcNum;
    // pThis->m_pDmaCfg->SrcNum / pThis->m_pDmaCfg->DstNum should >= pThis->m_num2Rel;
    u16 i = 0;
    // memory cpy
    for (i = 0; i<length; i++){
        memcpy((u8*)(pThis->m_pDmaCfg->DstData[i].Addr),  (u8*)(pThis->m_pDmaCfg->SrcData[i].Addr), pThis->m_pDmaCfg->SrcData[i].Size);
    }
    // memory release (um sdu)
    // length =  pThis->m_num2Rel;
    pThis->m_srcRel(pThis);
}
void destructTxMacPduDMACtrl(txMacPduDMACtrl_t* pThis){
    pThis->m_status = e_DMA_CTRL_INIT;
    pThis->m_num2Rel = 0;
    pThis->m_pDmaCfg = NULL;
    pThis->m_pDmaDbg = NULL;
    pThis->m_pL1Itf = NULL;
    pThis->m_cfgDma = NULL;
    pThis->m_finDma = NULL;
    pThis->m_cfgRel = NULL;
    pThis->m_srcRel = NULL;
}

// define tx mac call back function for DMA finish.
int txMacDmaCbEntry(void* context){
    Dma_Transfer* pBase = g_txMacPduDMAConfigPool;
    // get id from data context.
    u16 idx = ((Dma_Transfer*)context) - pBase;
    // inform L1c that dma is done.
    txMacPduDMACtrl_t* pDmaCtrl = &g_txMacPduDMACtrlPool[idx];

#if TX_MAC_DMA_DBG_PRINT
    plLog(TRC, "T-MAC DMA Done, Callback and Context ID is: %u, L1C Buff Info Sts(2 is expected) and Addr: %u,  0x%x",idx, pDmaCtrl->m_pL1Itf->status, pDmaCtrl->m_pL1Itf);
#endif

#ifdef PC_TEST
    if(pDmaCtrl->m_pL1Itf->status == PDU_DELAY){
        pDmaCtrl->m_pL1Itf->status = PDU_SETED;
    }
#else
    __asm volatile ("DMB");
    if (pDmaCtrl->m_pL1Itf->status == PDU_DELAY) {
        pDmaCtrl->m_pL1Itf->status = PDU_SETED;
    }
    __asm volatile ("DMB");
#endif
    pDmaCtrl->m_finDma(pDmaCtrl);

    // post message to txMac to inform post actions.
    // Low 8-bit used as context.
    u16 srcIdx = 0xFF & idx;
    // High 8-bit used as DMA SRC
    u16 dmaId = ((u16)(MAC_TX_DMA_ID)) << 8;
    ps_SendMsg(dmaId | srcIdx, MAC_TX_DMA_FIN_EVENT, MAC_TX_TASK_ID, NULL, 0);
    return 0;
}

void mac_tx_dma_pre_hdl(txMacPduDMACtrl_t** pdmaCtrl)
{
    txMacPduDMACtrl_t *dmaCtrl = NULL;

#if TX_MAC_DMA_DBG_PRINT
        u16 debug_dmaCtrl_idx = 0xffff;
#endif
    
        if  (g_TxMacSduDMA && ((g_macPduInfo[0].dataSduCnt > 0) || (g_macPduInfo[1].dataSduCnt > 0))){
            dmaCtrl = constructTxMacPduDMACtrl();
    
#if TX_MAC_DMA_DBG_PRINT
            // for debug usage
            debug_dmaCtrl_idx = (dmaCtrl == NULL) ? 0x00ff:(dmaCtrl - g_txMacPduDMACtrlPool);
#endif
    
#if TX_MAC_DMA_TIMING_PROFILE
            if(dmaCtrl){
                dmaCtrl->m_pDmaDbg->constructTs= TTC_getSleepTTCCounterValue();
            }
#endif
        }

        *pdmaCtrl = dmaCtrl;
#if TX_MAC_DMA_DBG_PRINT
        plLog(TX_MAC_SYS_DBG_LVL, "T-MAC DMA Ctrl ALLOC IDX: %u, Init Status: %u, %u",debug_dmaCtrl_idx, g_txMacDmaProfile.initSts, g_txMacDmaProfile.createSts);
#endif

}

BOOL mac_tx_dma_trigger_hdl(txMacPduDMACtrl_t* dmaCtrl)
{
    BOOL               triggerOK = FALSE;

    if(dmaCtrl){
#if TX_MAC_DMA_TIMING_PROFILE
        unsigned int triggerTs = TTC_getSleepTTCCounterValue();
#endif
        triggerOK = triggerTxMacPduDMACtrl(dmaCtrl);
        if(!triggerOK){
            // fall back to memcpy
            fallbackTxMacPduDMACtrl(dmaCtrl);
            destructTxMacPduDMACtrl(dmaCtrl);
        }else{
#if TX_MAC_DMA_TIMING_PROFILE
            dmaCtrl->m_pDmaDbg->triggerTs = triggerTs;
#endif
        }
    }
#if TX_MAC_DMA_DBG_PRINT
    plLog(TX_MAC_SYS_DBG_LVL, "T-MAC DMA Ctrl trigger sts: %u, DMA Inst ID: %u",triggerOK, g_txMacDmaProfile.instId);
#endif
    return triggerOK;
}


void mac_tx_dma_finish_hdl(u16 srcId){
    u16 srcIdx = 0xFF & srcId;
    // dmaId is not used yet, this is just used to identify which entity is using dma and the interrupt returns id of this entity.
    // see txMacDmaCbEntry, dmaId will be packed into srcId of the message.
    // u16 dmaId = 0xFF & (srcId >> 8);
    txMacPduDMACtrl_t* pDmaCtrl = &g_txMacPduDMACtrlPool[srcIdx];
#if TX_MAC_DMA_TIMING_PROFILE
    pDmaCtrl->m_pDmaDbg->postMsgTs = TTC_getSleepTTCCounterValue();
#endif
    pDmaCtrl->m_srcRel(pDmaCtrl);

#if TX_MAC_DMA_DBG_PRINT
    plLog(TX_MAC_SYS_DBG_LVL, "T-MAC DMA MSG: MAC_TX_DMA_FIN_EVENT, input: %u, srcIdx: %u",srcId, srcIdx);
#endif

#if TX_MAC_DMA_TIMING_PROFILE
    plLog(TX_MAC_SYS_DBG_LVL, "T-MAC DMA Timing Profile(C/T/I/P):%u, %u, %u, %u", pDmaCtrl->m_pDmaDbg->constructTs, pDmaCtrl->m_pDmaDbg->triggerTs, pDmaCtrl->m_pDmaDbg->callBackTs, pDmaCtrl->m_pDmaDbg->postMsgTs);
#endif

    destructTxMacPduDMACtrl(pDmaCtrl);
}

void txMacDmaInit(){
    // Init txMacDmaProfile.
    g_txMacDmaProfile.initSts = XST_FAILURE;
    g_txMacDmaProfile.createSts = XST_FAILURE;
    // currently, tx mac use 2 channel to get some redunency time budget.
    g_txMacDmaProfile.chanNum  = 2;
    g_txMacDmaProfile.instId = 0xFFFF;
    g_txMacDmaProfile.cb     = txMacDmaCbEntry;
#ifdef PC_TEST
    g_txMacDmaProfile.initSts = Dma_Init();
#else
    g_txMacDmaProfile.initSts = g_dmaInitSts;
#endif
    g_txMacDmaProfile.createSts = Dma_Instance_Create(g_txMacDmaProfile.chanNum, g_txMacDmaProfile.cb, &g_txMacDmaProfile.instId);

}

void debug_dma_init_tx(){
    static u16 count = 0;
    if ((count%50) == 0){
        plLog(TRC, "T-MAC DMA Ctrl Init Sts: %u, Create Sts: %u, Inst ID: %u", g_txMacDmaProfile.initSts, g_txMacDmaProfile.createSts, g_txMacDmaProfile.instId);
    }
    count++;
}
  _NO_INSTRUMENT_  
void getNWRouterInfo(u8 initSrcId, u8 initDstNodeId, u32* routeHopMax, u32* routeHopRemains){
    // for 2, 2 configuration, data is allowed to hop twice, e.g. node 1 -> node 2 -> node 3.
    // for 1, 1 configuration, data is allowed to hop once,  e.g. node 1 -> node 2
    //*routeHopMax = 9;
    //*routeHopRemains = 9;

    *routeHopMax = (u32) get_net_dist();
    *routeHopRemains = (u32) get_net_dist();

    return;
}
#if TXMAC_PENDING_LIST_PROTECT
  _NO_INSTRUMENT_  
void txMacPendingBuffErrHandling(tDataSduInfo* pSdu){
    // currently only payload need to release, in order to prevent memory leak.
    // in the further, there might be message feedback to app
    system_data_free((void*)(pSdu->pucPayload));
    // reset the pointer to TX_NULL
    pSdu->pucPayload = TX_NULL;
}
#endif


/*************************************************************
*   TX UM and AM common functions
**************************************************************/

// need to call one-shot in the beginning of the program for initialization.
// it could be called as reset func too.
void initTxDataPendingList()
{
    u16 j = 0;
    u16 i = 0;

    memset(&g_rxAmPendingListBuffers, 0, sizeof(g_rxAmPendingListBuffers));
    memset(&g_rxUmPendingListBuffers, 0, sizeof(g_rxUmPendingListBuffers));
    
    
    for (i=0;i<NODE_CAPACITY;i++)
    {
        for(j = 0; j < APP_DATA_PRIORITY_LEVEL_MAX; j++)
        {
            rx_ring_buffer_init(&g_rxAmPendingList[i][j], MAC_AM_PENDING_LIST_LEN, &g_rxAmPendingListBuffers[i][j][0]);
            rx_ring_buffer_init(&g_rxUmPendingList[i][j], MAC_UM_PENDING_LIST_LEN, &g_rxUmPendingListBuffers[i][j][0]);   

            u8 relayIdx = j + APP_DATA_PRIORITY_LEVEL_MAX;
            rx_ring_buffer_init(&g_rxAmPendingList[i][relayIdx], MAC_AM_RELAY_PENDING_LIST_LEN, &g_rxAmRelayPendingListBuffers[i][j][0]);
            rx_ring_buffer_init(&g_rxUmPendingList[i][relayIdx], MAC_UM_RELAY_PENDING_LIST_LEN, &g_rxUmRelayPendingListBuffers[i][j][0]);

        }
    }

    memset(&sg_macCurrentTput, 0, sizeof(sg_macCurrentTput));


    memset(&g_txAmPendingListBuffers, 0, sizeof(g_txAmPendingListBuffers));
    memset(&g_txUmPendingListBuffers, 0, sizeof(g_txUmPendingListBuffers));

    for (i=0;i<NODE_CAPACITY;i++)
    {
        g_txAmPendingList[i].elem = &g_txAmPendingListBuffers[i][0];
        g_txAmPendingList[i].currLen = 0;
        g_txAmPendingList[i].headIdx = 0;
        g_txUmPendingList[i].elem = &g_txUmPendingListBuffers[i][0];
        g_txUmPendingList[i].currLen = 0;
        g_txUmPendingList[i].headIdx = 0;
    }

    memset(&g_txMacSduStatistics, 0, sizeof(g_txMacSduStatistics));

    return;
}

  _NO_INSTRUMENT_  
// need to call one-shot in the beginning of the program for initialization.
// it could be called as reset func too.
void initTxAmManagementInfo()
{
    u16 i=0;
    for (i=0;i<NODE_CAPACITY;i++){
        sg_txAmManagementInfo.amEntity[i].pTxAmEntitySduBuffer = &g_amEntitySduBuffers[i][0];
        sg_txAmManagementInfo.amEntity[i].arqWinStartIdx = 0;
        sg_txAmManagementInfo.amEntity[i].arqWinLen = 0;
        sg_txAmManagementInfo.amEntity[i].isEmpty = TRUE;
        sg_txAmManagementInfo.amEntity[i].sn_host2NextHop = 0;
        sg_txAmManagementInfo.amEntity[i].token_host2NextHop = 0;
        sg_txAmManagementInfo.sn_host2InitDst[i] = 0;
    }
    
    return;
}

// need to call one-shot in the beginning of the program for initialization.
// it could be called as reset func too.
  _NO_INSTRUMENT_  
void initTxUmManagementInfo()
{
    memset(&sg_txUmManagementInfo, 0, sizeof(txUmManagement_t));
    return;
}

  _NO_INSTRUMENT_  
void initTxMacRlc(){
    initTxDataPendingList();
    initTxAmManagementInfo();
    initTxUmManagementInfo();
    initArqReportCtrl();
// for DMA enablement
#ifndef PC_TEST
    txMacDmaInit();
#endif
}

  _NO_INSTRUMENT_  
void resetMacAmEntity(u8 nodeId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(nodeId);
#else
    u8 idx = getNodeIdx(nodeId, __func__, __LINE__);
#endif
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];

    // Reset AmEntitySduBuffer
    u16 pos = 0;
    for(u16 i=0; i<pAmEntity->arqWinLen; i++){
        pos = pAmEntity->arqWinStartIdx + i;
        pos = (pos >= TX_AM_ARQ_MAX_WIN_LEN) ? (pos - TX_AM_ARQ_MAX_WIN_LEN) : pos;
        arqEntityElemRelease(&(pAmEntity->pTxAmEntitySduBuffer[i]));
    }

    // Reset sg_txAmManagementInfo
    sg_txAmManagementInfo.amEntity[idx].pTxAmEntitySduBuffer = &g_amEntitySduBuffers[idx][0];
    sg_txAmManagementInfo.amEntity[idx].arqWinStartIdx = 0;
    sg_txAmManagementInfo.amEntity[idx].arqWinLen = 0;
    sg_txAmManagementInfo.amEntity[idx].isEmpty = TRUE;
    sg_txAmManagementInfo.amEntity[idx].sn_host2NextHop = 0;
    sg_txAmManagementInfo.sn_host2InitDst[idx] = 0;
    
}

void rlsPayloadInRxRingBuffer(u32 sduType, rxRingBuffer_t *pRingBuffer)
{   
    u16 index = pRingBuffer->head;

    while(index != pRingBuffer->tail)
    {
        if(pRingBuffer->elem[index].pucPayload)
        {
            osalBlockPutApi((void*)pRingBuffer->elem[index].pucPayload, __func__,__LINE__);
            pRingBuffer->elem[index].pucPayload = NULL;
            if(SDU_TYPE_UM_DATA == sduType)
            {
                g_txMacSduStatistics.sduStaticsCnt[0].relSduCnt++;
            }
            else
            {
                g_txMacSduStatistics.sduStaticsCnt[1].relSduCnt++;
            }
        }

        index = (index + 1) % pRingBuffer->capacity;
    }
    /* NOTE: elem[tail] is the free slot (next insertion point), never a valid
     * element, so it must not be released here. */
    
    return;
    
}

void rlsPayloadInTxRingBuffer(u32 sduType, txRingBuffer_t *pRingBuffer)
{   
    u16 index = pRingBuffer->headIdx;
    u16 i     = 0;

    for(i = 0; i < pRingBuffer->currLen; i++)
    {
        if(pRingBuffer->elem[index].sdu.pucPayload)
        {
            osalBlockPutApi((void*)pRingBuffer->elem[index].sdu.pucPayload, __func__,__LINE__);
            pRingBuffer->elem[index].sdu.pucPayload = NULL;
        }
        if(SDU_TYPE_UM_DATA == sduType)
        {
            g_txMacSduStatistics.sduStaticsCnt[0].relSduCnt++;
        }
        else
        {
            g_txMacSduStatistics.sduStaticsCnt[1].relSduCnt++;
        }        
        index = (index + 1) % MAC_UM_PENDING_LIST_LEN;
    }
    
    return;
    
}

void nbrNodeOfflineRstTxMac(u8 nodeId)
{
    u8 index = nodeIdToIndex(nodeId);
    u16 i = 0;
    u16 j = 0;

    //Initial rx data pending list
    for(i = 0; i < DATA_PRIORITY_LEVEL_MAX; i++)
    {
        rlsPayloadInRxRingBuffer(SDU_TYPE_AM_DATA, &g_rxAmPendingList[index][i]);
        rlsPayloadInRxRingBuffer(SDU_TYPE_UM_DATA, &g_rxUmPendingList[index][i]);
    }
    
    memset(&g_rxAmPendingListBuffers[index], 0, sizeof(g_rxAmPendingListBuffers[index]));
    memset(&g_rxUmPendingListBuffers[index], 0, sizeof(g_rxUmPendingListBuffers[index]));
    memset(&g_rxAmRelayPendingListBuffers[index], 0, sizeof(g_rxAmRelayPendingListBuffers[index]));
    memset(&g_rxUmRelayPendingListBuffers[index], 0, sizeof(g_rxUmRelayPendingListBuffers[index]));

    for(j = 0; j < APP_DATA_PRIORITY_LEVEL_MAX; j++)
    {
        rx_ring_buffer_init(&g_rxAmPendingList[index][j], MAC_AM_PENDING_LIST_LEN, &g_rxAmPendingListBuffers[index][j][0]);
        rx_ring_buffer_init(&g_rxUmPendingList[index][j], MAC_UM_PENDING_LIST_LEN, &g_rxUmPendingListBuffers[index][j][0]);

        u8 relayIdx = j + APP_DATA_PRIORITY_LEVEL_MAX;
        rx_ring_buffer_init(&g_rxAmPendingList[index][relayIdx], MAC_AM_RELAY_PENDING_LIST_LEN, &g_rxAmRelayPendingListBuffers[index][j][0]);
        rx_ring_buffer_init(&g_rxUmPendingList[index][relayIdx], MAC_UM_RELAY_PENDING_LIST_LEN, &g_rxUmRelayPendingListBuffers[index][j][0]);
    }


    rlsPayloadInTxRingBuffer(SDU_TYPE_AM_DATA, &g_txAmPendingList[index]);
    rlsPayloadInTxRingBuffer(SDU_TYPE_UM_DATA, &g_txUmPendingList[index]);
    //Initial tx data pending list
    memset(&g_txAmPendingListBuffers[index], 0, sizeof(g_txAmPendingListBuffers[index]));
    memset(&g_txUmPendingListBuffers[index], 0, sizeof(g_txUmPendingListBuffers[index]));

    g_txAmPendingList[index].elem = &g_txAmPendingListBuffers[index][0];
    g_txAmPendingList[index].currLen = 0;
    g_txAmPendingList[index].headIdx = 0;
    g_txUmPendingList[index].elem = &g_txUmPendingListBuffers[index][0];
    g_txUmPendingList[index].currLen = 0;
    g_txUmPendingList[index].headIdx = 0;


    //Initial txAmManagementInfo
    sg_txAmManagementInfo.amEntity[index].pTxAmEntitySduBuffer = &g_amEntitySduBuffers[index][0];
    sg_txAmManagementInfo.amEntity[index].arqWinStartIdx = 0;
    sg_txAmManagementInfo.amEntity[index].arqWinLen = 0;
    sg_txAmManagementInfo.amEntity[index].isEmpty = TRUE;
    sg_txAmManagementInfo.amEntity[index].sn_host2NextHop = 0;
    sg_txAmManagementInfo.amEntity[index].token_host2NextHop = 0;
    sg_txAmManagementInfo.sn_host2InitDst[index] = 0;

    //Initial txUmManagementInfo
    sg_txUmManagementInfo.sn_host2InitDst[index] = 0;
    sg_txUmManagementInfo.sn_host2NextHop[index] = 0;

    //Initial arq report info
    memset(&g_ArqRptCtrl.arqRptElem[index], 0, sizeof(arqRptCtrlElem_t));
	//add by dengyiyun
    memset(&g_arqInfoBackUp[index],0,sizeof(tArqFeedBackSduInfo));
    return;
}

// currently only um and am data are supported to queue push, pushing into the tail, and list length ++
// input1: sduType: am or um for the pending data.
// input2: nodeId:  node id for transmition to next neighbor node.
// input3: pSdu:    sdu data information, due to rx mac de-assemble / de-mux definition, need to align with tDataSduInfo
// output: return value of type RET_STAT_E, indicate api function running status.
RET_STAT_E pushSduToPendingList(SDU_TYPE_E sduType, u8 nodeIdx, tDataSduInfo* pSdu)
{
    if(pSdu == NULL){
        return e_NULL_PTR;
    }

    pSdu->macIdOptFlag = 1; // TxToDo: check macIdOptFlag from NW
    if(sduType == SDU_TYPE_UM_DATA)
    {
       if(peak_test == 1)
        {
            if (g_txUmPendingList[nodeIdx].currLen >= MAC_UM_PENDING_LIST_LEN){
                plLog(ERR, "Tx Um Pending List is full ! : nodeIdx %u, length:%u", nodeIdx, g_txUmPendingList[nodeIdx].currLen);
                txMacPendingBuffErrHandling(pSdu);
                return e_SYSTEM_ERR ;
            }
        }
       else
       {
           if(g_txUmPendingList[nodeIdx].currLen >= MAC_UM_PENDING_LIST_LEN)
           {
               plLog(ERR, "Tx Um Pending List is full ! : nodeIdx %u, length:%u \n",nodeIdx, g_txUmPendingList[nodeIdx].currLen);
               if(TX_SUCCESS != osalBlockPutApi(pSdu->pucPayload, __func__, __LINE__))
               {
                   plLog(FATAL, "pushSduToPendingList for nodeId 0, to free sdu is error! \n");
               }
               return e_SYSTEM_ERR;
           }
       }
        // memcpy for adding sdu info at the end of the pending list
        u16 pos = g_txUmPendingList[nodeIdx].headIdx + g_txUmPendingList[nodeIdx].currLen;
        if(pos >= MAC_UM_PENDING_LIST_LEN){
            pos = pos - MAC_UM_PENDING_LIST_LEN;
        }
        memcpy(&g_txUmPendingList[nodeIdx].elem[pos].sdu, pSdu, sizeof(tDataSduInfo));
        g_txUmPendingList[nodeIdx].elem[pos].splitStat = e_SDU_UNSPLIT;
        g_txUmPendingList[nodeIdx].elem[pos].release = e_SDU_LOCK;
        g_txUmPendingList[nodeIdx].elem[pos].splittedLen = 0;
        g_txUmPendingList[nodeIdx].currLen++;

        // boris: comment out most frequent message
        // plLog(INF,"pushSduToPendingList, pending um sdu num: %d \n",g_txUmPendingList[idx].currLen);
        
        return e_NORMAL;
    }
    
    if(sduType == SDU_TYPE_AM_DATA){
        if(peak_test == 1)
        {
            if (g_txAmPendingList[nodeIdx].currLen >= MAC_AM_PENDING_LIST_LEN){
                plLog(ERR, "Tx Am Pending List is full ! : nodeIdx %u, length:%u", nodeIdx, g_txAmPendingList[nodeIdx].currLen);  
                txMacPendingBuffErrHandling(pSdu);
                return e_SYSTEM_ERR ;
            }
        }
        else
        {
            if(g_txAmPendingList[nodeIdx].currLen >= MAC_AM_PENDING_LIST_LEN)
            {
                plLog(ERR, "Tx Am Pending List is full ! : nodeId %u, length:%u \n",nodeIdx, g_txAmPendingList[nodeIdx].currLen);
                if(TX_SUCCESS != osalBlockPutApi(pSdu->pucPayload, __func__, __LINE__))
                {
                   plLog(FATAL, "pushSduToPendingList for nodeId 0, to free sdu is error! \n");
                }
                return e_SYSTEM_ERR;
            }
        }
        // memcpy for adding sdu info at the end of pending list
        u16 pos = g_txAmPendingList[nodeIdx].headIdx + g_txAmPendingList[nodeIdx].currLen;
        if(pos >= MAC_AM_PENDING_LIST_LEN){
            pos = pos - MAC_AM_PENDING_LIST_LEN;
        }
        memcpy(&g_txAmPendingList[nodeIdx].elem[pos].sdu, pSdu, sizeof(tDataSduInfo));
        g_txAmPendingList[nodeIdx].elem[pos].splitStat = e_SDU_UNSPLIT;
        g_txAmPendingList[nodeIdx].elem[pos].release = e_SDU_LOCK;
        g_txAmPendingList[nodeIdx].elem[pos].splittedLen = 0;
        g_txAmPendingList[nodeIdx].currLen++;
        
        return e_NORMAL;
    }

    //plLog(TRC, "pushSduToPendingList, error Sdu type ! \n");
    if(TX_SUCCESS != osalBlockPutApi(pSdu->pucPayload, __func__,__LINE__))
    {
       plLog(FATAL, "pushSduToPendingList, to free sdu is error! \n");
    }
    return e_CALLER_MAL;
}

// currently only um and am data are supported to queue pop, popping from head and list length decrease.
// input1:  sduType: am or um for the pending data.
// input2:  nodeId:  node id for transmition to next neighbor node.
// output1: pNumSdu: pointer, indicate if there is a sdu in the list or not, 1 for popping a normal data, 0 for nothing there in the queue
// output2: pSdu:    pointer, sdu data information, due to rx mac de-assemble / de-mux definition, need to align with tDataSduInfo
// output3: return value of type RET_STAT_E, indicate api function running status.

RET_STAT_E popSduFromPendingList(SDU_TYPE_E sduType, u8 nodeId, u16* pNumSdu,  tDataSduInfoTx_t* pSdu)
{
    u16* num = pNumSdu;
    *num = 0;
#ifdef WIN32
    u8 idx = getNodeIdx(nodeId);
#else
    u8 idx = getNodeIdx(nodeId, __func__, __LINE__);
#endif

    if(sduType == SDU_TYPE_UM_DATA){
        if(g_txUmPendingList[idx].currLen == 0){
            return e_NORMAL;
        }else{
            *num = 1;
        }
        // memcpy for adding sdu info at the end of the pending list
        u16 pos = g_txUmPendingList[idx].headIdx;
        memcpy(pSdu, &g_txUmPendingList[idx].elem[pos], sizeof(tDataSduInfoTx_t));

        g_txUmPendingList[idx].headIdx += 1;
        if(g_txUmPendingList[idx].headIdx >= MAC_UM_PENDING_LIST_LEN){
           g_txUmPendingList[idx].headIdx -= MAC_UM_PENDING_LIST_LEN;
        }
        g_txUmPendingList[idx].currLen -= 1;

        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt++;
        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[pSdu->sdu.dataType]++;            
        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduToTalLen += pSdu->sdu.payloadLen;

#if TX_MAC_DEBUG
        plLog(INF, "pop um sdu sdnSn %d priority %d pSDU %p payloadLen %d", 
        pSdu->sdu.initSendSduSN, pSdu->sdu.priority, pSdu->sdu.pucPayload, pSdu->sdu.payloadLen);
#endif
        return e_NORMAL;
    }

    if(sduType == SDU_TYPE_AM_DATA){
        if(g_txAmPendingList[idx].currLen == 0){
            return e_NORMAL;
        }else{
            *num = 1;
        }
        // memcpy for adding sdu info at the end of the pending list
        u16 pos = g_txAmPendingList[idx].headIdx;
        memcpy(pSdu, &g_txAmPendingList[idx].elem[pos], sizeof(tDataSduInfoTx_t));

#if TX_MAC_DEBUG
        plLog(INF, "pop am sdu sdnSn %d priority %d pSDU %p payloadLen %d", 
        pSdu->sdu.sduSendSN, pSdu->sdu.priority, pSdu->sdu.pucPayload, pSdu->sdu.payloadLen);
#endif

        g_txAmPendingList[idx].headIdx += 1;
        if(g_txAmPendingList[idx].headIdx >= MAC_AM_PENDING_LIST_LEN){
           g_txAmPendingList[idx].headIdx -= MAC_AM_PENDING_LIST_LEN;
        }
        g_txAmPendingList[idx].currLen -= 1;
        
        g_txMacSduStatistics.sduStaticsCnt[1].popTxSduCnt++;
        g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[pSdu->sdu.dataType]++;
        g_txMacSduStatistics.sduStaticsCnt[1].popTxSduToTalLen += pSdu->sdu.payloadLen;

        return e_NORMAL;
    }

    return e_NORMAL;

}


static inline RET_STAT_E popUmSduFromPendingList(u8 nodeId, u16* pNumSdu,  tDataSduInfoTx_t* pSdu)
{
    u16* num = pNumSdu;
    *num = 0;
	#ifdef WIN32
	u8 idx = getNodeIdx(nodeId);
	#else
    u8 idx = getNodeIdx(nodeId, __func__, __LINE__);
	#endif

    if(g_txUmPendingList[idx].currLen == 0){
        return e_NORMAL;
    }else{
        *num = 1;
    }
    // memcpy for adding sdu info at the end of the pending list
    u16 pos = g_txUmPendingList[idx].headIdx;
    memcpy(pSdu, &g_txUmPendingList[idx].elem[pos], sizeof(tDataSduInfoTx_t));

    g_txUmPendingList[idx].headIdx += 1;
    if(g_txUmPendingList[idx].headIdx >= MAC_UM_PENDING_LIST_LEN){
       g_txUmPendingList[idx].headIdx -= MAC_UM_PENDING_LIST_LEN;
    }
    g_txUmPendingList[idx].currLen -= 1;

#if TX_MAC_DEBUG
    plLog(INF, "pop um sdu sdnSn %d priority %d pSDU %p payloadLen %d", 
    pSdu->sdu.initSendSduSN, pSdu->sdu.priority, pSdu->sdu.pucPayload, pSdu->sdu.payloadLen);
#endif

    g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt++;
    g_txMacSduStatistics.sduStaticsCnt[0].popTxSduToTalLen += pSdu->sdu.payloadLen;
    g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[pSdu->sdu.dataType]++;

    return e_NORMAL;
}


static inline RET_STAT_E popAmSduFromPendingList(u8 nodeId, u16* pNumSdu,  tDataSduInfoTx_t* pSdu)
{
    u16* num = pNumSdu;
    *num = 0;
	#ifdef WIN32
	u8 idx = getNodeIdx(nodeId);
	#else
    u8 idx = getNodeIdx(nodeId, __func__, __LINE__);
	#endif

    if(g_txAmPendingList[idx].currLen == 0){
        return e_NORMAL;
    }else{
        *num = 1;
    }
    // memcpy for adding sdu info at the end of the pending list
    u16 pos = g_txAmPendingList[idx].headIdx;
    memcpy(pSdu, &g_txAmPendingList[idx].elem[pos], sizeof(tDataSduInfoTx_t));

#if TX_MAC_DEBUG
    plLog(INF, "pop am sdu sdnSn %d priority %d pSDU %p payloadLen %d", 
    pSdu->sdu.sduSendSN, pSdu->sdu.priority, pSdu->sdu.pucPayload, pSdu->sdu.payloadLen);
#endif

    g_txAmPendingList[idx].headIdx += 1;
    if(g_txAmPendingList[idx].headIdx >= MAC_AM_PENDING_LIST_LEN){
       g_txAmPendingList[idx].headIdx -= MAC_AM_PENDING_LIST_LEN;
    }
    g_txAmPendingList[idx].currLen -= 1;

    g_txMacSduStatistics.sduStaticsCnt[1].popTxSduCnt++;
    g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[pSdu->sdu.dataType]++;            
    g_txMacSduStatistics.sduStaticsCnt[1].popTxSduToTalLen += pSdu->sdu.payloadLen;

    return e_NORMAL;
}


// check if there is any pending data in the pending list
// if yes, return true, and also payload size in byte.
// if no, return false, and payload size is 0;
BOOL hasSduInPendingList(SDU_TYPE_E sduType, u8 nodeId, u16* pPayloadLen, SDU_SPLIT_STAT_E* pSplitStat, u16* pSplittedLen, u8* optMacAddrEn)
{
    BOOL ret  = FALSE;
    u16* size = pPayloadLen;
    SDU_SPLIT_STAT_E* split = pSplitStat;
    u16* splittedLen = pSplittedLen;
#ifdef WIN32
    u8 idx = getNodeIdx(nodeId);
#else
    u8 idx = getNodeIdx(nodeId, __func__, __LINE__);
#endif
    *optMacAddrEn = 0;

    if(pPayloadLen == NULL){
        return FALSE;
    }else{
        *size = 0;
    }

    if(sduType == SDU_TYPE_UM_DATA){
        if(g_txUmPendingList[idx].currLen == 0){
            ;
        }else{
            u16 pos = g_txUmPendingList[idx].headIdx;
            *size = g_txUmPendingList[idx].elem[pos].sdu.payloadLen;
            *split= g_txUmPendingList[idx].elem[pos].splitStat;
            *splittedLen = g_txUmPendingList[idx].elem[pos].splittedLen;
            *optMacAddrEn = g_txUmPendingList[idx].elem[pos].sdu.macIdOptFlag;
            ret = TRUE;
        }
    }else if(sduType == SDU_TYPE_AM_DATA){
        if(g_txAmPendingList[idx].currLen == 0){
            ;
        }else{
            u16 pos = g_txAmPendingList[idx].headIdx;
            *size = g_txAmPendingList[idx].elem[pos].sdu.payloadLen;
            *split= g_txAmPendingList[idx].elem[pos].splitStat;
            *splittedLen = g_txAmPendingList[idx].elem[pos].splittedLen;
            *optMacAddrEn = g_txAmPendingList[idx].elem[pos].sdu.macIdOptFlag;
            ret = TRUE;
        }
    }
    return ret;
}

#ifndef PC_TEST
static inline void txMacSysDbgTput(u8 idx){
    // Boris: debug traces
    u16 len = g_txAmPendingList[idx].currLen;
    u16 payloadLenH = (len == 0) ? 0 : g_txAmPendingList[idx].elem[g_txAmPendingList[idx].headIdx].sdu.payloadLen;

    u8 idxT = g_txAmPendingList[idx].headIdx + g_txAmPendingList[idx].currLen - 1;
    idxT = (idxT >= MAC_AM_PENDING_LIST_LEN) ? (idxT - MAC_AM_PENDING_LIST_LEN) : idxT;
    u16 payloadLenT = (len == 0) ? 0 : g_txAmPendingList[idx].elem[idxT].sdu.payloadLen;

    u16 ulen = g_txUmPendingList[idx].currLen;
    u16 upayloadLenH = (ulen == 0) ? 0 : g_txUmPendingList[idx].elem[g_txUmPendingList[idx].headIdx].sdu.payloadLen;

    u8 uidxT = g_txUmPendingList[idx].headIdx + g_txUmPendingList[idx].currLen - 1;
    uidxT = (uidxT >= MAC_UM_PENDING_LIST_LEN) ? (uidxT - MAC_UM_PENDING_LIST_LEN) : uidxT;
    u16 upayloadLenT = (ulen == 0) ? 0 : g_txUmPendingList[idx].elem[uidxT].sdu.payloadLen;

    plLog(TX_MAC_SYS_DBG_LVL,"MacTputPendSts(A/U):%d,%d(H)-%d(T); %d,%d(H)-%d(T)\n", len, payloadLenH,payloadLenT,  ulen, upayloadLenH, upayloadLenT);
}

static inline void txMacSysDbgArqMsg(RX_TX_ARQ_FEEDBACK_MSG_S* msg){
#if 0
    plLog(TX_MAC_SYS_DBG_LVL, "ArqInfo-1(T->R; SN/MN): %d=>%d; %d,%d,%d,%d", 
        msg->sendID, msg->receiveID, msg->sduSN, msg->sduFeedBackMapNumIdx, msg->receiveWindows, msg->rsv);
    plLog(TX_MAC_SYS_DBG_LVL, "ArqInfo-2(FbMap): %d,%d,%d,%d",  msg->feedBackMap[0], msg->feedBackMap[1], msg->feedBackMap[2], msg->feedBackMap[3]);
#else
    plLog(TX_MAC_SYS_DBG_LVL, 
        "Rx ArqInfo(T->R; SN/MN): %d=>%d; %d,%d,%d,%d (FbMap): %d,%d,%d,%d,%d,%d,%d,%d", 
        msg->sendID, msg->receiveID, msg->sduSN, msg->sduFeedBackMapNumIdx, msg->receiveWindows, msg->rsv,
        msg->feedBackMap[0], msg->feedBackMap[1], msg->feedBackMap[2], msg->feedBackMap[3], msg->feedBackMap[4], msg->feedBackMap[5], msg->feedBackMap[6], msg->feedBackMap[7]);
#endif
}

static inline void txMacSysDbgSfTxInd(L1C_TX_SF_TX_IND_MSG_S* pMsg){
    // Boris: debug traces
    BOOL dbgEn = FALSE;
    static u8 g_id = 0xFF;
    u8 id, dbgId, idx;
    u16 len, payloadLen, ulen, upayloadLen, idxAmL, uSnNxt, rxUmLen, rxAmLen;
    txAmEntity_t* pAmEntity;
    txAmEntitySdu_t* pAmSduF;
    id = pMsg->targetNodeId;

    plLog(TX_MAC_SYS_DBG_LVL,"TxSfInd:MaxTbSz:%u,D-type:%u,TargetId:%u,targetSfn:%u.%u,TbMap:%u buffId:%d ttcNxtSfBorder:%lu \n ", pMsg->maxTbSize, pMsg->pschDataType, id, 
                                                                       pMsg->targetFrame, pMsg->targetSubframe, pMsg->tbBitmap, pMsg->pduBufferid, pMsg->ttcNxtSfBorder); 

    //plLog(INF,"TxSfInd-2: TargetF: %u, TargetSubF: %u, TbMap: %u", pMsg->targetFrame, pMsg->targetSubframe, pMsg->tbBitmap); 

    if (id >= 1 && id <= 32) {
        g_id = id;
        dbgEn = TRUE;
        dbgId = id;
    }else if(g_id != 0xFF){
        // keep a default printing, the last valid id.
        dbgEn = TRUE;
        dbgId = g_id;                        
    }

    if (dbgEn) {
        idx = getNodeIdx(dbgId,  __func__,  __LINE__);

        rxAmLen = rx_ring_buffer_count(&g_rxAmPendingList[idx][DATA_PRIORITY_LEVEL_0]) + rx_ring_buffer_count(&g_rxAmPendingList[idx][DATA_PRIORITY_LEVEL_1]) + rx_ring_buffer_count(&g_rxAmPendingList[idx][DATA_PRIORITY_LEVEL_2]);
    
        rxUmLen = rx_ring_buffer_count(&g_rxUmPendingList[idx][DATA_PRIORITY_LEVEL_0]) + rx_ring_buffer_count(&g_rxUmPendingList[idx][DATA_PRIORITY_LEVEL_1]) + rx_ring_buffer_count(&g_rxUmPendingList[idx][DATA_PRIORITY_LEVEL_2]);
        
        len = g_txAmPendingList[idx].currLen;
        payloadLen = (len == 0) ? 0 : g_txAmPendingList[idx].elem[g_txAmPendingList[idx].headIdx].sdu.payloadLen;

        ulen = g_txUmPendingList[idx].currLen;
        upayloadLen = (ulen == 0) ? 0 : g_txUmPendingList[idx].elem[g_txUmPendingList[idx].headIdx].sdu.payloadLen;
        uSnNxt = (ulen == 0) ? 0xFFFF : g_txUmPendingList[idx].elem[g_txUmPendingList[idx].headIdx].sdu.initSendSduSN;

        pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
        pAmSduF = &(pAmEntity->pTxAmEntitySduBuffer[pAmEntity->arqWinStartIdx]);
        idxAmL = pAmEntity->arqWinStartIdx;
        if(pAmEntity->arqWinLen)
            idxAmL = pAmEntity->arqWinStartIdx + pAmEntity->arqWinLen - 1;
        idxAmL = (idxAmL >= TX_AM_ARQ_MAX_WIN_LEN) ? (idxAmL - TX_AM_ARQ_MAX_WIN_LEN) : idxAmL;
        txAmEntitySdu_t* pAmSduL = &(pAmEntity->pTxAmEntitySduBuffer[idxAmL]);
#if 0
        plLog(TX_MAC_SYS_DBG_LVL,"AmUmPend:%d,%d; %d,%d. UmSnNxt: %d, rxAmLen: %d, rxUmLen: %d \n", len, payloadLen, ulen, upayloadLen, uSnNxt, rxAmLen, rxUmLen);
        plLog(TX_MAC_SYS_DBG_LVL,"AmEntityInfo(id,len,snNxt): %d, %d, %d\n", dbgId, pAmEntity->arqWinLen, pAmEntity->sn_host2NextHop);
        plLog(TX_MAC_SYS_DBG_LVL,"AmElemF %d, %d, %d, %d\n", pAmSduF->initSendSduSN, pAmSduF->sduSendSN, pAmSduF->sduSts, pAmSduF->transmittedTimes);
        plLog(TX_MAC_SYS_DBG_LVL,"AmElemL %d, %d, %d, %d\n", pAmSduL->initSendSduSN, pAmSduL->sduSendSN, pAmSduL->sduSts, pAmSduL->transmittedTimes);
#else
        plLog(TX_MAC_SYS_DBG_LVL,
            "TxMacInnerSts: PendInfo(A::U) %d,%d::%d,%d UmSnNxt %d rxLen(A/U) %d %d Am(id,len,snNxt) %d %d %d AmElemF %d %d %d %d AmElemL %d %d %d %d",
            len, payloadLen, ulen, upayloadLen, uSnNxt, rxAmLen, rxUmLen,
            dbgId, pAmEntity->arqWinLen, pAmEntity->sn_host2NextHop,
            pAmSduF->initSendSduSN, pAmSduF->sduSendSN, pAmSduF->sduSts, pAmSduF->transmittedTimes,
            pAmSduL->initSendSduSN, pAmSduL->sduSendSN, pAmSduL->sduSts, pAmSduL->transmittedTimes);
#endif
    }
}
#endif


// update mac throughput and trigger TX_NW_DATA_DEMAND_MSG if needed
void updateMacTput(u16 payloadLen, u8 nextHopId, u8 sduPrioLevel){
    // update mac throughput

#ifdef WIN32
    u8 idx = getNodeIdx(nextHopId);
#else
    u8 idx = getNodeIdx(nextHopId, __func__, __LINE__);
#endif
    u32 tputIdx = 0;
    tPutStatistic_t  *pIncreaseTput = NULL;

    tputIdx = sg_macCurrentTput.tail % MAX_TPUT_NUM;

    pIncreaseTput = &sg_macCurrentTput.increaseTput[tputIdx];

    if(!pIncreaseTput->tPutFlag[idx])
    {
       pIncreaseTput->tPutFlag[idx] = 1; 
	   plLog(INF,"set flag %d %d ",tputIdx,idx);
    }


    pIncreaseTput->newTxSduNum[idx][sduPrioLevel]++;
    pIncreaseTput->newTxBytes[idx][sduPrioLevel] += payloadLen;   

    return;

}

void updateMacReTput(u16 payloadLen, u8 nextHopId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopId);
#else
    u8 idx = getNodeIdx(nextHopId, __func__, __LINE__);
#endif
    u32 tputIdx = 0;
    tPutStatistic_t  *pIncreaseTput = NULL;

    tputIdx = sg_macCurrentTput.tail % MAX_TPUT_NUM;
    
    pIncreaseTput = &sg_macCurrentTput.increaseTput[tputIdx];

    if(!pIncreaseTput->tPutFlag[idx])
    // trigger TX_NW_DATA_DEMAND_MSG if needed, for this nodeId only
    {
       pIncreaseTput->tPutFlag[idx] = 1; 
    }

    pIncreaseTput->reTxSduNum[idx]++;
    pIncreaseTput->reTxBytes[idx] += payloadLen;

    return;

}

// update mac throughput and trigger TX_NW_DATA_DEMAND_MSG if needed
void updateMacTputArqRpt(u16 payloadLen, u8 nextHopId, u16 incSdu){
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopId);
#else
    u8 idx = getNodeIdx(nextHopId, __func__, __LINE__);
#endif
    u32 tputIdx = 0;
    tPutStatistic_t  *pIncreaseTput = NULL;

    tputIdx = sg_macCurrentTput.tail % MAX_TPUT_NUM;
    
    pIncreaseTput = &sg_macCurrentTput.increaseTput[tputIdx];

    if(!pIncreaseTput->tPutFlag[idx])
    // trigger TX_NW_DATA_DEMAND_MSG if needed, for this nodeId only
    {
       pIncreaseTput->tPutFlag[idx] = 1; 
    }

    pIncreaseTput->arqRptSduNum[idx] += incSdu;
    pIncreaseTput->arqRptBytes[idx] += payloadLen;

    return;

}

// update mac throughput and trigger TX_NW_DATA_DEMAND_MSG if needed
void updateMacTputHARQ(u16 payloadLen, u8 nextHopId, u16 incSdu){
	(void) payloadLen;
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopId);
#else
    u8 idx = getNodeIdx(nextHopId, __func__, __LINE__);
#endif
    u32 tputIdx = 0;
    tPutStatistic_t  *pIncreaseTput = NULL;

    tputIdx = sg_macCurrentTput.tail % MAX_TPUT_NUM;
    
    pIncreaseTput = &sg_macCurrentTput.increaseTput[tputIdx];

    if(!pIncreaseTput->tPutFlag[idx])
    // trigger TX_NW_DATA_DEMAND_MSG if needed, for this nodeId only
    {
       pIncreaseTput->tPutFlag[idx] = 1; 
    }
    pIncreaseTput->harqnum[idx] += incSdu;
    return;
}

void txMacSduCntDbg()
{
    static u32  count = 0;
    count++;

    if (0 == (count % 200))
    {
#if 1
        if(g_txMacSduStatistics.sduStaticsCnt[0].rxNewSduCnt || 
           g_txMacSduStatistics.sduStaticsCnt[0].rxCipherSduCnt ||
           g_txMacSduStatistics.sduStaticsCnt[0].rxRelaySduCnt)
        {
        plLog(INF,"txMacTask umPriSduCnt(rx-tx): %u-%u %u-%u %u-%u %u-%u %u-%u %u-%u",
                    g_txMacSduStatistics.sduStaticsCnt[0].rxPriSduCnt[0], g_txMacSduStatistics.sduStaticsCnt[0].pushPriTxSduCnt[0],
                    g_txMacSduStatistics.sduStaticsCnt[0].rxPriSduCnt[1], g_txMacSduStatistics.sduStaticsCnt[0].pushPriTxSduCnt[1],
                    g_txMacSduStatistics.sduStaticsCnt[0].rxPriSduCnt[2], g_txMacSduStatistics.sduStaticsCnt[0].pushPriTxSduCnt[2],
                    g_txMacSduStatistics.sduStaticsCnt[0].rxPriSduCnt[3], g_txMacSduStatistics.sduStaticsCnt[0].pushPriTxSduCnt[3],
                    g_txMacSduStatistics.sduStaticsCnt[0].rxPriSduCnt[4], g_txMacSduStatistics.sduStaticsCnt[0].pushPriTxSduCnt[4],
                    g_txMacSduStatistics.sduStaticsCnt[0].rxPriSduCnt[5], g_txMacSduStatistics.sduStaticsCnt[0].pushPriTxSduCnt[5]);

            plLog(INF,"txMacTask umSduDataTypeCnt: arp-%u %u %u icmp-%u %u %u dhcp-%u %u %u",
                        g_txMacSduStatistics.sduStaticsCnt[0].rxSduDataTypeCnt[DATA_TYPE_ARP],  g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduDataTypeCnt[DATA_TYPE_ARP],  g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[DATA_TYPE_ARP],
                        g_txMacSduStatistics.sduStaticsCnt[0].rxSduDataTypeCnt[DATA_TYPE_ICMP], g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduDataTypeCnt[DATA_TYPE_ICMP], g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[DATA_TYPE_ICMP],
                        g_txMacSduStatistics.sduStaticsCnt[0].rxSduDataTypeCnt[DATA_TYPE_DHCP], g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduDataTypeCnt[DATA_TYPE_DHCP], g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[DATA_TYPE_DHCP]);                        
            plLog(INF,"txMacTask umSduDataTypeCnt: udp-%u %u %u tcp-%u %u %u def-%u %u %u",
                        g_txMacSduStatistics.sduStaticsCnt[0].rxSduDataTypeCnt[DATA_TYPE_UDP], g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduDataTypeCnt[DATA_TYPE_UDP], g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[DATA_TYPE_UDP],
                        g_txMacSduStatistics.sduStaticsCnt[0].rxSduDataTypeCnt[DATA_TYPE_TCP], g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduDataTypeCnt[DATA_TYPE_TCP], g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[DATA_TYPE_TCP],
                        g_txMacSduStatistics.sduStaticsCnt[0].rxSduDataTypeCnt[DATA_TYPE_DEF], g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduDataTypeCnt[DATA_TYPE_DEF], g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[DATA_TYPE_DEF]);
            plLog(INF,"txMacTask umSdu: new-%u relay-%u cipher-%u pushTx-%u popTx-%u dmaRel-%u rel-%u",
                        g_txMacSduStatistics.sduStaticsCnt[0].rxNewSduCnt,    g_txMacSduStatistics.sduStaticsCnt[0].rxRelaySduCnt,
                        g_txMacSduStatistics.sduStaticsCnt[0].rxCipherSduCnt, g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduCnt,
                        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt,    g_txMacSduStatistics.sduStaticsCnt[0].dmaRelSduCnt,
                        g_txMacSduStatistics.sduStaticsCnt[0].relSduCnt);

        }

       if(g_txMacSduStatistics.sduStaticsCnt[1].rxNewSduCnt || 
          g_txMacSduStatistics.sduStaticsCnt[1].rxCipherSduCnt ||
          g_txMacSduStatistics.sduStaticsCnt[1].rxRelaySduCnt)
       {
        plLog(INF,"txMacTask amPriSduCnt(rx-tx): %u-%u %u-%u %u-%u %u-%u %u-%u %u-%u",
                    g_txMacSduStatistics.sduStaticsCnt[1].rxPriSduCnt[0], g_txMacSduStatistics.sduStaticsCnt[1].pushPriTxSduCnt[0],
                    g_txMacSduStatistics.sduStaticsCnt[1].rxPriSduCnt[1], g_txMacSduStatistics.sduStaticsCnt[1].pushPriTxSduCnt[1],
                    g_txMacSduStatistics.sduStaticsCnt[1].rxPriSduCnt[2], g_txMacSduStatistics.sduStaticsCnt[1].pushPriTxSduCnt[2],
                    g_txMacSduStatistics.sduStaticsCnt[1].rxPriSduCnt[3], g_txMacSduStatistics.sduStaticsCnt[1].pushPriTxSduCnt[3],
                    g_txMacSduStatistics.sduStaticsCnt[1].rxPriSduCnt[4], g_txMacSduStatistics.sduStaticsCnt[1].pushPriTxSduCnt[4],
                    g_txMacSduStatistics.sduStaticsCnt[1].rxPriSduCnt[5], g_txMacSduStatistics.sduStaticsCnt[1].pushPriTxSduCnt[5]);

            plLog(INF,"txMacTask amSduDataTypeCnt: arp-%u %u %u icmp-%u %u %u dhcp-%u %u %u ",
                        g_txMacSduStatistics.sduStaticsCnt[1].rxSduDataTypeCnt[DATA_TYPE_ARP],  g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduDataTypeCnt[DATA_TYPE_ARP],  g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[DATA_TYPE_ARP],
                        g_txMacSduStatistics.sduStaticsCnt[1].rxSduDataTypeCnt[DATA_TYPE_ICMP], g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduDataTypeCnt[DATA_TYPE_ICMP], g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[DATA_TYPE_ICMP],
                        g_txMacSduStatistics.sduStaticsCnt[1].rxSduDataTypeCnt[DATA_TYPE_DHCP], g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduDataTypeCnt[DATA_TYPE_DHCP], g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[DATA_TYPE_DHCP]);

            plLog(INF,"txMacTask amSduDataTypeCnt: udp-%u %u %u tcp-%u %u %u def-%u %u %u",
                        g_txMacSduStatistics.sduStaticsCnt[1].rxSduDataTypeCnt[DATA_TYPE_UDP], g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduDataTypeCnt[DATA_TYPE_UDP], g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[DATA_TYPE_UDP],
                        g_txMacSduStatistics.sduStaticsCnt[1].rxSduDataTypeCnt[DATA_TYPE_TCP], g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduDataTypeCnt[DATA_TYPE_TCP], g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[DATA_TYPE_TCP],
                        g_txMacSduStatistics.sduStaticsCnt[1].rxSduDataTypeCnt[DATA_TYPE_DEF], g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduDataTypeCnt[DATA_TYPE_DEF], g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[DATA_TYPE_DEF]);

            plLog(INF,"txMacTask amSdu: new-%u relay-%u cipher-%u pushTx-%u popTx-%u rel-%u",
                        g_txMacSduStatistics.sduStaticsCnt[1].rxNewSduCnt,    g_txMacSduStatistics.sduStaticsCnt[1].rxRelaySduCnt,
                        g_txMacSduStatistics.sduStaticsCnt[1].rxCipherSduCnt, g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduCnt,
                        g_txMacSduStatistics.sduStaticsCnt[1].popTxSduCnt, g_txMacSduStatistics.sduStaticsCnt[1].relSduCnt);

        }
          
        plLog(INF,"txMacTask :tput: %u--%llu ttiIndCnt: %u %u %u %u %u, ttiFinCnt: %u %u-- %llu",
                    g_txMacSduStatistics.txReportTput,  g_txMacSduStatistics.txReportTputLen, 
                    g_txMacSduStatistics.ttiIndCnt,     g_txMacSduStatistics.ttiIndBeconCnt, 
                    g_txMacSduStatistics.ttiIndCtrlCnt, g_txMacSduStatistics.ttiIndDataCnt,
                    g_txMacSduStatistics.ttiIndErrCnt,  g_txMacSduStatistics.ttiIndTxCtrlFinshIndCnt,
                    g_txMacSduStatistics.ttiIndTxFinshIndCnt,g_txMacSduStatistics.ttiIndTxFinshLen);
          
        plLog(INF,"CipherInfo: encryUmCnt:%u, encryAmCnt:%u, decryUmCnt:%u, decryAmCnt:%u",
            g_txMacSduStatistics.cipherCnt.encryCnt[0], g_txMacSduStatistics.cipherCnt.encryCnt[1],
            g_txMacSduStatistics.cipherCnt.decryCnt[0], g_txMacSduStatistics.cipherCnt.decryCnt[1]);    
#else
        plLog(INF,"txMacTask umSdu: new-%u:%llu relay-%u:%llu cipher-%u:%llu pushTx-%u:%llu popTx-%u:%llu",
                    g_txMacSduStatistics.sduStaticsCnt[0].rxNewSduCnt,    g_txMacSduStatistics.sduStaticsCnt[0].rxNewSduLen,
                    g_txMacSduStatistics.sduStaticsCnt[0].rxRelaySduCnt,  g_txMacSduStatistics.sduStaticsCnt[0].rxRelaySduLen,
                    g_txMacSduStatistics.sduStaticsCnt[0].rxCipherSduCnt, g_txMacSduStatistics.sduStaticsCnt[0].rxCipherSduLen,
                    g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduCnt,   g_txMacSduStatistics.sduStaticsCnt[0].pushTxSduToTalLen,
                    g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt,    g_txMacSduStatistics.sduStaticsCnt[0].popTxSduToTalLen);
        plLog(INF,"txMacTask amSdu: new-%u:%llu relay-%u:%llu cipher-%u:%llu pushTx-%u:%llu popTx-%u:%llu",
                    g_txMacSduStatistics.sduStaticsCnt[1].rxNewSduCnt,    g_txMacSduStatistics.sduStaticsCnt[1].rxNewSduLen,
                    g_txMacSduStatistics.sduStaticsCnt[1].rxRelaySduCnt,  g_txMacSduStatistics.sduStaticsCnt[1].rxRelaySduLen,
                    g_txMacSduStatistics.sduStaticsCnt[1].rxCipherSduCnt, g_txMacSduStatistics.sduStaticsCnt[1].rxCipherSduLen,
                    g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduCnt,   g_txMacSduStatistics.sduStaticsCnt[1].pushTxSduToTalLen,
                    g_txMacSduStatistics.sduStaticsCnt[1].popTxSduCnt,    g_txMacSduStatistics.sduStaticsCnt[1].popTxSduToTalLen);
        plLog(INF,"txMacTask :tput: %u--%llu ttiIndCnt: %u %u %u %u %u, ttiFinCnt: %u %u-- %llu",
                    g_txMacSduStatistics.txReportTput,  g_txMacSduStatistics.txReportTputLen, 
                    g_txMacSduStatistics.ttiIndCnt,     g_txMacSduStatistics.ttiIndBeconCnt, 
                    g_txMacSduStatistics.ttiIndCtrlCnt, g_txMacSduStatistics.ttiIndDataCnt,
                    g_txMacSduStatistics.ttiIndErrCnt,  g_txMacSduStatistics.ttiIndTxCtrlFinshIndCnt,
                    g_txMacSduStatistics.ttiIndTxFinshIndCnt,g_txMacSduStatistics.ttiIndTxFinshLen);
        plLog(INF,"CipherInfo: encryUmCnt:%u, encryAmCnt:%u, decryUmCnt:%u, decryAmCnt:%u",
            g_txMacSduStatistics.cipherCnt.encryCnt[0], g_txMacSduStatistics.cipherCnt.encryCnt[1],
            g_txMacSduStatistics.cipherCnt.decryCnt[0], g_txMacSduStatistics.cipherCnt.decryCnt[1]);
#endif
    }

    return;
}
// Periodically trigger TX_NW_DATA_DEMAND_MSG
static u32 mac_rx_pending_bytes(u8 nodeIdx, u8 isAm)
{
    rxRingBuffer_t *pRing;
    u8 prio;
    u32 total = 0;

    for(prio = 0; prio < DATA_PRIORITY_LEVEL_MAX; prio++){
        pRing = isAm ? &g_rxAmPendingList[nodeIdx][prio] : &g_rxUmPendingList[nodeIdx][prio];
        if((pRing->capacity > 0) && (pRing->elem != NULL)){
            u32 cnt = rx_ring_buffer_count(pRing);
            u32 q;
            for(q = 0; q < cnt; q++){
                u32 idx = (pRing->head + q) % pRing->capacity;
                total += pRing->elem[idx].payloadLen;
            }
        }
    }
    return total;
}

static u32 mac_tx_pending_bytes(u8 nodeIdx, u8 isAm)
{
    txRingBuffer_t *pRing = isAm ? &g_txAmPendingList[nodeIdx] : &g_txUmPendingList[nodeIdx];
    u16 cap = isAm ? MAC_AM_PENDING_LIST_LEN : MAC_UM_PENDING_LIST_LEN;
    u32 total = 0;
    u16 k;

    if(pRing->elem == NULL){
        return 0;
    }
    for(k = 0; k < pRing->currLen; k++){
        u16 idx = (u16)((pRing->headIdx + k) % cap);
        u32 len = pRing->elem[idx].sdu.payloadLen;
        if(pRing->elem[idx].splitStat != e_SDU_UNSPLIT){
            if(pRing->elem[idx].splittedLen <= len){
                len -= pRing->elem[idx].splittedLen;
            }else{
                len = 0;
            }
        }
        total += len;
    }
    return total;
}

static u32 mac_get_pending_data_bytes(u8 nodeIdx)
{
    return mac_rx_pending_bytes(nodeIdx, TRUE) + mac_rx_pending_bytes(nodeIdx, FALSE)
         + mac_tx_pending_bytes(nodeIdx, TRUE) + mac_tx_pending_bytes(nodeIdx, FALSE);
}

/* Periodic 80 ms status sync: the NW uses pendingDataBytes to clear demand
   that has no business behind it, and to make an idle AM/UM link drain without
   a reboot.  type=2 means "status only", byteNum is intentionally 0. */
static void reportMacDemandSync(void)
{
    TX_NW_DATA_BYTE_DEMAND_MSG_S *msgBody = TX_NULL;
    byte_request_t *pReq = TX_NULL;
    neighborList_t *pNbr = get_neighbour_list();
    u32 oneHopMap = (pNbr != TX_NULL) ? pNbr->nListFor1HopMap : 0;
    u8 myNodeId = get_own_node_id();
    u8 peerCnt = 0;
    u8 i;
    int status;

    if(myNodeId == 0){
        return;
    }
    oneHopMap &= ~(1UL << (myNodeId - 1));
    for(i = 0; i < NODE_CAPACITY; i++){
        if(oneHopMap & (1UL << i)){
            peerCnt++;
        }
    }
    if(peerCnt == 0){
        return;
    }
    if(TX_SUCCESS != osalBlockGetApi((void **)&msgBody, MSG_BLOCK, sizeof(TX_NW_DATA_BYTE_DEMAND_MSG_S), 0, __func__, __LINE__)){
        return;
    }
    memset(msgBody, 0, sizeof(TX_NW_DATA_BYTE_DEMAND_MSG_S));
    msgBody->dstNodeNum = peerCnt;
    pReq = &msgBody->byteReqPtr[0];
    for(i = 0; i < NODE_CAPACITY; i++){
        if((oneHopMap & (1UL << i)) == 0){
            continue;
        }
        pReq->dstNodeId = (u8)(i + 1);
        pReq->type = 2;
        pReq->amWinUsed = (u8)((sg_txAmManagementInfo.amEntity[i].arqWinLen > 255) ? 255 : sg_txAmManagementInfo.amEntity[i].arqWinLen);
        pReq->pendingDataBytes = mac_get_pending_data_bytes(i);
        pReq++;
    }
    status = ps_SendMsg(MAC_TX_TASK_ID, TX_NW_DATA_BYTE_DEMAND_REQ, NW_TASK_ID, (u32 *)msgBody, sizeof(TX_NW_DATA_BYTE_DEMAND_MSG_S));
    if(0 != status){
        osalBlockPutApi((void *)msgBody, __func__, __LINE__);
    }
}

void reportMacTput(){
    u8 nodeIdx = 0;
    u8 dstNodeNum = 0;
    int status = 0;
    u32 reportTputIdx = 0;
    u64 tail = 0;
    tPutStatistic_t  *pReportTput = NULL;
    TX_NW_DATA_BYTE_DEMAND_MSG_S* msgBody = TX_NULL;
    byte_request_t  *p_byte_reuest = NULL;
    u32 sduPrioLevelIdx = 0;
    
    tail = sg_macCurrentTput.tail;

    if(tail < REPORT_TPUT_DIFF)
    {
        sg_macCurrentTput.tail++;
        return;
    }

    reportTputIdx = (tail  - REPORT_TPUT_DIFF) % MAX_TPUT_NUM;

    pReportTput =  &sg_macCurrentTput.increaseTput[reportTputIdx];

#ifdef PC_TEST
    memset(pReportTput, 0 ,sizeof(tPutStatistic_t));
    sg_macCurrentTput.tail++;
    return;
#else

    for(nodeIdx = 0; nodeIdx < NODE_CAPACITY; nodeIdx++)
    {
        if(pReportTput->tPutFlag[nodeIdx])
        {
            dstNodeNum++;
        }
    }
    
    if(!dstNodeNum)
    {
        sg_macCurrentTput.tail++;
        return;
    }

    if(TX_SUCCESS == osalBlockGetApi((void **)&msgBody, MSG_BLOCK, sizeof(TX_NW_DATA_BYTE_DEMAND_MSG_S), 0, __func__, __LINE__))
    {    
        memset(msgBody, 0, sizeof(TX_NW_DATA_BYTE_DEMAND_MSG_S));
        
        msgBody->dstNodeNum = dstNodeNum;
        p_byte_reuest = &msgBody->byteReqPtr[0];
        
        for (nodeIdx=0; nodeIdx < NODE_CAPACITY; nodeIdx++)
        {            
            if(pReportTput->tPutFlag[nodeIdx])
            {
                p_byte_reuest->dstNodeId = nodeIdx + 1;
                p_byte_reuest->type = 0;
                
                for(sduPrioLevelIdx = 0; sduPrioLevelIdx < DATA_PRIORITY_LEVEL_MAX; sduPrioLevelIdx++)
                {
                    p_byte_reuest->byteNum += pReportTput->newTxBytes[nodeIdx][sduPrioLevelIdx];
                }
                
                p_byte_reuest->byteNum += pReportTput->reTxBytes[nodeIdx];
                p_byte_reuest->retxNum = pReportTput->reTxSduNum[nodeIdx];

                /* ARQ feedback is control-plane demand: report it separately so NW
                   does not turn a 14-byte feedback into a whole data RU. */
                p_byte_reuest->arqByteNum = (pReportTput->arqRptBytes[nodeIdx] > 0xFFFFU) ? 0xFFFFU : (u16)pReportTput->arqRptBytes[nodeIdx];
                p_byte_reuest->amWinUsed = (u8)((sg_txAmManagementInfo.amEntity[nodeIdx].arqWinLen > 255) ? 255 : sg_txAmManagementInfo.amEntity[nodeIdx].arqWinLen);
                p_byte_reuest->pendingDataBytes = mac_get_pending_data_bytes(nodeIdx);
                
                g_txMacSduStatistics.txReportTputLen += (p_byte_reuest->byteNum + p_byte_reuest->arqByteNum);

                p_byte_reuest++;
            }
        }
               
        status = ps_SendMsg(MAC_TX_TASK_ID, TX_NW_DATA_BYTE_DEMAND_REQ, NW_TASK_ID, (u32 *)msgBody, sizeof(TX_NW_DATA_BYTE_DEMAND_MSG_S));
        if (0 != status)
        {
            plLog(ERR,"sendMsg TX_NW_DATA_BYTE_DEMAND_REQ fail,%x\n",msgBody->dstNodeNum);
            //osalBlockPutApi(msgBody,__func__,__LINE__);
            return;
        }
        else
        {
            plLog(DBG,"%s:%d, tail  %d dstNodeNum %d",__func__,__LINE__, tail, dstNodeNum);

            memset(pReportTput, 0, sizeof(tPutStatistic_t));
            
            sg_macCurrentTput.tail++;        
            g_txMacSduStatistics.txReportTput++;
        }

    }
    else
    {
        plLog(DBG,"reportMacTput, To get msg buffer fail! \n");
    }

    return;
#endif    
}    


/*************************************************************
*   TX UM related functions
**************************************************************/
#if 0
u16 genTxUmSnHost2InitDst(u8 initDstNodeId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(initDstNodeId);
#else
    u8 idx = getNodeIdx(initDstNodeId, __func__, __LINE__);
#endif
    u16 sn = sg_txUmManagementInfo.sn_host2InitDst[idx];
    sg_txUmManagementInfo.sn_host2InitDst[idx]++;
    sg_txUmManagementInfo.sn_host2InitDst[idx] = sg_txUmManagementInfo.sn_host2InitDst[idx] & UM_INIT_SN_MSK;
    return sn;
}
#endif

u16 genTxUmSnHost2NextHop(u8 nextHopNodeId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopNodeId);
#else
    u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif
    u16 sn = sg_txUmManagementInfo.sn_host2NextHop[idx];
    sg_txUmManagementInfo.sn_host2NextHop[idx]++;
    sg_txUmManagementInfo.sn_host2NextHop[idx] = sg_txUmManagementInfo.sn_host2NextHop[idx] & UM_SEND_SN_MSK;
    return sn;
}

u16 genTxUmSnHost2Dst(u8 dstNodeId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(dstNodeId);
#else
    u8 idx = getNodeIdx(dstNodeId, __func__, __LINE__);
#endif
    u16 sn = sg_txUmManagementInfo.sn_host2InitDst[idx];
    sg_txUmManagementInfo.sn_host2InitDst[idx]++;
    sg_txUmManagementInfo.sn_host2InitDst[idx] = sg_txUmManagementInfo.sn_host2InitDst[idx] & UM_SEND_SN_MSK;
    return sn;
}

// fill um header information for data from the host.
// change part of the information for the data from the relay data.
void fillUmHeader(u8 nextHopNodeId, tDataSduInfo* pSdu)
{
    BOOL isHost = (pSdu->initSrcID == getSelfNodeId() && pSdu->routeHopMax == 0 && pSdu->routeHopRemains == 0);
    if(isHost){
        u32 initDstNodeId = pSdu->initDestID;
        u32 initSrcId     = pSdu->initSrcID;
        // Init send sn is already handled in the new data tx request.
        // pSdu->initSendSduSN = genTxUmSnHost2InitDst((u8)initDstNodeId);
        u32 routeHopMax = 0;
        u32 routeHopRemains = 0;

        getNWRouterInfo((u8)initSrcId, (u8)initDstNodeId, &routeHopMax, &routeHopRemains);
        pSdu->routeHopMax = routeHopMax;
        // here, data is about to transmitted, so remaining hops need to directly - 1.
        pSdu->routeHopRemains = routeHopRemains;

        // TBD need to check how to set rsv and macIdOptFlag
        //pSdu->macIdOptFlag = 0;
    }else{
        u32 routeHopRemains = pSdu->routeHopRemains;
        
        if(routeHopRemains == 0){
            routeHopRemains = 1;
            plLog(WARN,"fillUmHeader, routeHopRemains == 0, use value 1\n");
        }

        if(!pSdu->reSegFI)
        {
            routeHopRemains--;
        }
        else
        {
            if(1 == pSdu->reSegNum)
            {
                routeHopRemains--;
            }
        }
                
        pSdu->routeHopRemains = routeHopRemains;
    }
}

#if 0
// filling UM data into the mac pdu
// input0  : nodeId
// input1  : remainingLen, intial size is for um max length.
// output1 : macPduinfo
// output2 : remainingLen for the macpdu or remaining bits for the tb
// output3 :fillSts: filling status,0 for empty pending list, no um data, 1 for all data are filled into PDU, 
//           2 for have data but not large enough length.
void fillUmSduIntoPdu(u8 nodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 currLenCapacity = *pRemainingLen;
    *pFillSts = 0;
    u16 payloadLen = 0;
    u32 accUmData = 0;
    u16 numSdu = 0;
    RET_STAT_E sts = e_NORMAL;
    tDataSduInfoTx_t sduInfoTx = {0};
    tDataSduInfo *pSdu = NULL;
    SDU_SPLIT_STAT_E splitStat = e_SDU_UNSPLIT;
    u16 splittedLen = 0;
    BOOL dataFilled = FALSE;
    u8 optMacAddrEn = 0;
    
    moveFixNodeUmSduToTxRingBuffer(nodeId);

    BOOL hasData = hasSduInPendingList(SDU_TYPE_UM_DATA, nodeId, &payloadLen, &splitStat, &splittedLen, &optMacAddrEn);

    // abnormal status check and return.
    if(!hasData){
        *pFillSts = 0;
        return;
    }else if(!hasBitsForOneUm(currLenCapacity, pMacPduInfo->sduNum, payloadLen, optMacAddrEn)){
        *pFillSts = 2;
        return;
    }

    plLog(TRC,"pushSduToPendingList, pending um sdu num: %d \n",g_txUmPendingList[nodeId-1].currLen);
    
    // normal status check and filling. remaining length is good enough for at lease 1 um data.
    for(;accUmData <= currLenCapacity;){
        // check the um data at the head of the list
        hasData = hasSduInPendingList(SDU_TYPE_UM_DATA, nodeId, &payloadLen, &splitStat, &splittedLen, &optMacAddrEn);
        if(hasData){
            if(hasBitsForOneUm(currLenCapacity - accUmData, pMacPduInfo->sduNum, payloadLen, optMacAddrEn)){
                u8 bufferIdx = pMacPduInfo->sduNum;
                if(pMacPduInfo->dataSduCnt < pMacPduInfo->maxDataSduCnt){
                    // get the um data at the head of the list.
                    sts = popSduFromPendingList(SDU_TYPE_UM_DATA, nodeId, &numSdu, &sduInfoTx);
                    if(sts == e_NORMAL){
                        pMacPduInfo->astMacSduInfo[bufferIdx].sduType = SDU_TYPE_UM_DATA;
                        pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength = (optMacAddrEn == 1) ? MAC_UM_HEADER_LEN : (MAC_UM_HEADER_LEN- MAC_UM_AM_MAC_ADDR_LEN);
                        pMacPduInfo->astMacSduInfo[bufferIdx].sduLength = payloadLen + pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength;
                        // No data splitting is happened in UM data, so no usage of the splitStat.
                        memcpy(&(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo), &sduInfoTx.sdu, sizeof(tDataSduInfo));
                        pSdu = &(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo);
                        fillUmHeader(nodeId, pSdu);
                        pMacPduInfo->sduNum++;
                        pMacPduInfo->dataSduCnt++;
                        dataFilled = TRUE;
                        accUmData = accUmData + payloadLen + MAC_UM_HEADER_LEN + MAC_HEADER_SDU_OVERHEAD_LEN;
                        accUmData -= (1-optMacAddrEn)*MAC_UM_AM_MAC_ADDR_LEN;
                        accUmData -= (1 - (pMacPduInfo->sduNum & 1));
                    }else{
                        break;
                    }
                }else{
                    break;
                }
            }else{
                break;
            }
        }
        else
        {
            break;
        }
    }
    
    *pRemainingLen = currLenCapacity - accUmData;
    if(dataFilled){
        hasData = hasSduInPendingList(SDU_TYPE_UM_DATA, nodeId, &payloadLen, &splitStat, &splittedLen, &optMacAddrEn);
        if(hasData){
            *pFillSts = 2;
        }else{
            *pFillSts = 1;
        }
    }else{
        *pFillSts = 2;
    }
    return;
    
}
#endif

void initDynPduPackInfo(u32 ttcNxtSfBorder)
{
    g_dynPduPackInfo.ttcNxtSfBorder    = ttcNxtSfBorder;
    g_dynPduPackInfo.last_recorded_ttc = 0;
    g_dynPduPackInfo.timeHasExpired    = FALSE;
    g_dynPduPackInfo.numTB             = 0;

    return;
}

unsigned int calcDeltaTtc(unsigned int ttc_before, unsigned int ttc_after)
{
    unsigned int delta_ttc = 0;

    if(ttc_after >= ttc_before)
    {
        delta_ttc = ttc_after - ttc_before;
    }
    else
    {
        delta_ttc = 0xFFFFFFFF - ttc_before + ttc_after;
    }

    return delta_ttc;
}

BOOL isttcBudgetsEnough(u8 sduNum, U8 sduType)
{
    u32 ttcNow = TTC_getCounterValue();


    u32  ttcPackSduHeader = 0;
    U16  dnyPduOffest     = 0;
    BOOL isEnough         = TRUE;
    u32  ttcTwoSdu        = 0;
    u32  ttcLeft          = 0;
        
    ttcLeft = calcDeltaTtc(ttcNow, g_dynPduPackInfo.ttcNxtSfBorder);

    if(ttcLeft > (TTC_counterPerMs()<<1)){
        plLog(ERR, "isttcBudgetsEnough: ttc_left is err, ttc_now:%lu, ttcNxtSfBorder:%lu, ttc_left:%lu",
            ttcNow, g_dynPduPackInfo.ttcNxtSfBorder, ttcLeft);
        g_dynPduPackInfo.timeHasExpired = TRUE;
        return FALSE;
    }
    
    if(0 == g_dynPduPackInfo.last_recorded_ttc){
        ttcTwoSdu = DEFAULT_TTC_TWO_SDU;
    }
    else{
        ttcTwoSdu = calcDeltaTtc(g_dynPduPackInfo.last_recorded_ttc, ttcNow);
    }

    g_dynPduPackInfo.last_recorded_ttc = ttcNow;

    if(SDU_TYPE_UM_DATA == sduType){
        ttcPackSduHeader = TTC_PACK_UM_SDU_HDR;
        dnyPduOffest     = DYN_UM_PDU_PACK_OFFSET;
    }
    else{
        ttcPackSduHeader = TTC_PACK_AM_SDU_HDR;
        dnyPduOffest     = DYN_AM_PDU_PACK_OFFSET;
    
        if(g_dynPduPackInfo.numTB == 2)
        {
            dnyPduOffest = dnyPduOffest + TM2_OFFSET;
        }
    }
    
    u32 ttcTotal =  ttcTwoSdu + (sduNum + 2) * ttcPackSduHeader + dnyPduOffest;

    if(ttcTotal > ttcLeft){
        isEnough = FALSE;
    }

    if(FALSE == isEnough)
    {
        plLog(INF,"ttc budgets is not enouth: ttcNxtSfBorder:%lu, ttc_now:%lu, ttc_two_sdu:%lu, ttc_total:%lu, ttc_left:%lu", 
            g_dynPduPackInfo.ttcNxtSfBorder, ttcNow, ttcTwoSdu, ttcTotal, ttcLeft);

        g_dynPduPackInfo.timeHasExpired = TRUE;
    }

    return isEnough;
    
}

void fillUmSduIntoPduOpt(u8 nodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{

    u32 currLenCapacity = *pRemainingLen;
    *pFillSts = 0;
    u32 accUmData = 0;
    tDataSduInfoTx_t *curSduInfoTx = NULL;
    BOOL dataFilled = FALSE;
    u32 maxSduHeaderLen = 0;
    u32 sduHeaderLen = 0;
    u32 txSduPayloadLen = 0;    
    u32 macSduOverheadLen = 0;
    u32 requiredLen = 0;
    u32 availableLen = 0;
    u16 payloadCapacity = 0;
    u16 maxPayloadCapacity = 0;
    u8  sduIdx = 0;
#ifdef WIN32
    u8 idx = getNodeIdx(nodeId);
#else
    u8 idx = getNodeIdx(nodeId, __func__, __LINE__);
#endif
    u8 localNodeId = get_own_node_id();


    moveFixNodeUmSduToTxRingBuffer(nodeId);

    txRingBuffer_t* pList = &g_txUmPendingList[idx];
    if (pList->currLen == 0)
    {
        *pFillSts = 0;
        return;
    }
    
    while (pList->currLen >0 && pMacPduInfo->dataSduCnt < pMacPduInfo->maxDataSduCnt)
    {
        curSduInfoTx = &pList->elem[pList->headIdx];
#ifdef DYN_SF_SCHDL
		res_ctl.curr_used_prio |= curSduInfoTx->sdu.priority;
#endif
        maxSduHeaderLen = GET_MAC_HEADER_SDU_LEN(curSduInfoTx->sdu.macIdOptFlag, curSduInfoTx->sdu.cipherFlag, 1);
        
        if(localNodeId == curSduInfoTx->sdu.initSrcID)
        {
            if(curSduInfoTx->sdu.reSegFI)
            {
                plLog(ERR, "umSdu i-sid %d i-did %d i-sn %d sn %d fi %d reSegFI %d len %d\n", 
                        curSduInfoTx->sdu.initSrcID, curSduInfoTx->sdu.initDestID, curSduInfoTx->sdu.initSendSduSN, 
                        curSduInfoTx->sdu.sduSendSN, curSduInfoTx->sdu.sduFragTag, curSduInfoTx->sdu.reSegFI, 
                        curSduInfoTx->sdu.sduPayloadLen);
            }

            sduHeaderLen = GET_MAC_HEADER_SDU_LEN(curSduInfoTx->sdu.macIdOptFlag, curSduInfoTx->sdu.cipherFlag, 0);
            macSduOverheadLen = MAC_HEADER_SDU_OVERHEAD_LEN - (pMacPduInfo->sduNum & 1);
            
            if(accUmData > currLenCapacity)
            {
                break;
            }
            
            // 空间不足，需要分段处理
            availableLen = currLenCapacity - accUmData;
            
            // 空间不足以容纳任何数据（1字节的有效载荷加上头部和开销）
            if (availableLen < (sduHeaderLen + macSduOverheadLen + RLC_PDU_MIN_LEN))
            {
                break;
            }
        
            // 计算需要的长度
            if (e_SDU_UNSPLIT == curSduInfoTx->splitStat)
            {
                txSduPayloadLen = curSduInfoTx->sdu.payloadLen;
            }
            else
            {
                // 对于分段的情况，计算剩余需要发送的长度
                txSduPayloadLen = curSduInfoTx->sdu.payloadLen - curSduInfoTx->splittedLen;
            }
            
            requiredLen = sduHeaderLen + txSduPayloadLen + macSduOverheadLen;
            
            sduIdx = pMacPduInfo->sduNum;
            pMacPduInfo->astMacSduInfo[sduIdx].sduType = SDU_TYPE_UM_DATA;
            pMacPduInfo->astMacSduInfo[sduIdx].sduHeaderLength = sduHeaderLen;
            
            curSduInfoTx->sdu.sduSendSN = genTxUmSnHost2Dst(nodeId);
            
            if (availableLen >= requiredLen)
            {
                // 有足够空间容纳整个SDU或当前分段
                if (e_SDU_UNSPLIT == curSduInfoTx->splitStat)
                {
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = curSduInfoTx->sdu.payloadLen + sduHeaderLen;
            
                    curSduInfoTx->sdu.sduPayload= curSduInfoTx->sdu.pucPayload;
                    curSduInfoTx->sdu.sduPayloadLen = curSduInfoTx->sdu.payloadLen;
                    curSduInfoTx->sdu.sduFragTag = e_SDU_UNSPLIT;
            
                    fillUmHeader(nodeId, &curSduInfoTx->sdu);
                }
                else
                {
                    // 分段SDU的最后一个分段
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = txSduPayloadLen + sduHeaderLen;
            
                    curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload + curSduInfoTx->splittedLen;
                    curSduInfoTx->sdu.sduPayloadLen = txSduPayloadLen;
                    curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_TAIL;
                    // 标记为可释放
                    curSduInfoTx->release = 0;
                }
            
                plLog(DBG, "popUmSdu i-sid %d i-did %d i-sn %d sn %d fi %d len %d\n", 
                        curSduInfoTx->sdu.initSrcID, curSduInfoTx->sdu.initDestID, curSduInfoTx->sdu.initSendSduSN, 
                        curSduInfoTx->sdu.sduSendSN, curSduInfoTx->sdu.sduFragTag, curSduInfoTx->sdu.sduPayloadLen);
            
                // 复制原始SDU信息
                memcpy(&pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo, &curSduInfoTx->sdu, sizeof(tDataSduInfo));
                            
                pMacPduInfo->sduNum++;
                pMacPduInfo->dataSduCnt++;
                dataFilled = TRUE;
                accUmData += requiredLen;
            
                g_txUmPendingList[idx].headIdx = (g_txUmPendingList[idx].headIdx + 1) % MAC_UM_PENDING_LIST_LEN;
                g_txUmPendingList[idx].currLen -= 1;
                    
                g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt++;
                g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[curSduInfoTx->sdu.dataType]++;            
                g_txMacSduStatistics.sduStaticsCnt[0].popTxSduToTalLen += curSduInfoTx->sdu.sduPayloadLen;
                
            
            }
            else
            {
                // 计算可以容纳的有效载荷长度
                payloadCapacity = availableLen - sduHeaderLen - macSduOverheadLen;
                // 计算剩余数据为最小分片长度下的最大容纳的有效载荷长度
                maxPayloadCapacity = txSduPayloadLen - RLC_PDU_MIN_LEN;
            
                if(maxPayloadCapacity < payloadCapacity)
                {
                    payloadCapacity = maxPayloadCapacity;
                }
                
                if (e_SDU_UNSPLIT == curSduInfoTx->splitStat)
                {
                    // 未分段的SDU，需要分段
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = sduHeaderLen + payloadCapacity;
            
                    curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload;
                    curSduInfoTx->sdu.sduPayloadLen = payloadCapacity;
                    curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_HEAD;
                    
                    fillUmHeader(nodeId, &curSduInfoTx->sdu);
            
                    curSduInfoTx->splitStat = e_SDU_SPLIT_HEAD;
                    curSduInfoTx->splittedLen = payloadCapacity;
                }
                else if (e_SDU_SPLIT_HEAD == curSduInfoTx->splitStat || e_SDU_SPLIT_MIDDLE == curSduInfoTx->splitStat)
                {
                    // 已经分段的SDU，继续发送下一段
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = payloadCapacity + sduHeaderLen;
                    
                    curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload + curSduInfoTx->splittedLen;
                    curSduInfoTx->sdu.sduPayloadLen = payloadCapacity;
            
                    // 判断是否是最后一个分段
                    if ((curSduInfoTx->splittedLen + payloadCapacity) >= curSduInfoTx->sdu.payloadLen)
                    {
                        curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_TAIL;
                    }
                    else
                    {
                        curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_MIDDLE;
                    }
            
                    curSduInfoTx->splittedLen += payloadCapacity;
                    
                    // 判断是否所有分段都已发送
                    if (curSduInfoTx->splittedLen >= curSduInfoTx->sdu.payloadLen)
                    {
                        curSduInfoTx->splitStat = e_SDU_UNSPLIT;
                        curSduInfoTx->release = e_AM_SDU_RELEASE;
                        
                        // 从队列中移除
                        g_txUmPendingList[idx].headIdx = (g_txUmPendingList[idx].headIdx + 1) % MAC_UM_PENDING_LIST_LEN;
                        g_txUmPendingList[idx].currLen -= 1;
                        
                        // 更新统计信息
                        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt++;
                        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[curSduInfoTx->sdu.dataType]++;                   
                    }
                    else
                    {
                        curSduInfoTx->splitStat = e_SDU_SPLIT_MIDDLE;
                    }
                }
                else
                {
                    plLog(ERR,"UM sdu splitStat (%d) error\n", curSduInfoTx->splitStat);
                    break;
                }
            
                plLog(DBG, "popUmSdu seg i-sid %d i-did %d i-sn %d sn %d fi %d len %d\n", 
                        curSduInfoTx->sdu.initSrcID, curSduInfoTx->sdu.initDestID, curSduInfoTx->sdu.initSendSduSN, 
                        curSduInfoTx->sdu.sduSendSN, curSduInfoTx->sdu.sduFragTag, curSduInfoTx->sdu.sduPayloadLen);
                
                // 复制原始SDU信息
                memcpy(&pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo, &curSduInfoTx->sdu, sizeof(tDataSduInfo));
                
                pMacPduInfo->sduNum++;
                pMacPduInfo->dataSduCnt++;
                dataFilled = TRUE;
                accUmData += sduHeaderLen + payloadCapacity + macSduOverheadLen;   
                
                g_txMacSduStatistics.sduStaticsCnt[0].popTxSduToTalLen += payloadCapacity;
            
            }
        }
        else
        {            
            if(accUmData >= currLenCapacity)
            {
                break;
            }

            // 空间不足，需要分段处理
            availableLen = currLenCapacity - accUmData;

            // 空间不足以容纳任何数据（1字节的有效载荷加上头部和开销）
            if (availableLen < (maxSduHeaderLen + macSduOverheadLen + RLC_PDU_MIN_LEN))
            {
                break;
            }

            sduHeaderLen = GET_MAC_HEADER_SDU_LEN(curSduInfoTx->sdu.macIdOptFlag, curSduInfoTx->sdu.cipherFlag, curSduInfoTx->sdu.reSegFI);
            macSduOverheadLen = MAC_HEADER_SDU_OVERHEAD_LEN - (pMacPduInfo->sduNum & 1);
            txSduPayloadLen = curSduInfoTx->sdu.payloadLen - curSduInfoTx->splittedLen;
            requiredLen = sduHeaderLen + txSduPayloadLen + macSduOverheadLen;
            
            sduIdx = pMacPduInfo->sduNum;
            
            if (availableLen >= requiredLen)
            {
                if(!curSduInfoTx->sdu.reSegFI)
                {
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = txSduPayloadLen + sduHeaderLen;

                    curSduInfoTx->sdu.reSegFI = 0;
                    curSduInfoTx->sdu.reSegLastFlag = 0;                    
                    curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload;
                    curSduInfoTx->sdu.sduPayloadLen = curSduInfoTx->sdu.payloadLen;

                    fillUmHeader(nodeId, &curSduInfoTx->sdu);
                }
                else
                {
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = txSduPayloadLen + sduHeaderLen;

                    curSduInfoTx->sdu.reSegLastFlag = 1;
                    curSduInfoTx->sdu.reSegOffSet = curSduInfoTx->splittedLen;
                    curSduInfoTx->sdu.reSegOrgSduPayLen = curSduInfoTx->sdu.payloadLen;
                    curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload + curSduInfoTx->splittedLen;
                    curSduInfoTx->sdu.sduPayloadLen = txSduPayloadLen;
                    curSduInfoTx->release = 0;
                }

                curSduInfoTx->sdu.reSegNum++;


                plLog(DBG, "popUmSdu relay i-sid %d i-did %d i-sn %d sn %d len %d fi %d reSeg %d %d %d %d %d \n", 
                        curSduInfoTx->sdu.initSrcID, curSduInfoTx->sdu.initDestID, curSduInfoTx->sdu.initSendSduSN, 
                        curSduInfoTx->sdu.sduSendSN, curSduInfoTx->sdu.sduPayloadLen, curSduInfoTx->sdu.sduFragTag, 
                        curSduInfoTx->sdu.reSegFI, curSduInfoTx->sdu.reSegLastFlag, curSduInfoTx->sdu.reSegNum, 
                        curSduInfoTx->sdu.reSegOffSet, curSduInfoTx->sdu.reSegOrgSduPayLen);

                g_txUmPendingList[idx].headIdx = (g_txUmPendingList[idx].headIdx + 1) % MAC_UM_PENDING_LIST_LEN;
                g_txUmPendingList[idx].currLen -= 1;

                g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt++;
                g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[curSduInfoTx->sdu.dataType]++;
            }
            else
            {
                sduHeaderLen = GET_MAC_HEADER_SDU_LEN(curSduInfoTx->sdu.macIdOptFlag, curSduInfoTx->sdu.cipherFlag, 1);
                // 计算可以容纳的有效载荷长度
                payloadCapacity = availableLen - sduHeaderLen - macSduOverheadLen;
                // 计算剩余数据为最小分片长度下的最大容纳的有效载荷长度
                maxPayloadCapacity = txSduPayloadLen - RLC_PDU_MIN_LEN;
                
                if(maxPayloadCapacity < payloadCapacity)
                {
                    payloadCapacity = maxPayloadCapacity;
                }

                curSduInfoTx->sdu.reSegOrgSduPayLen = curSduInfoTx->sdu.payloadLen;                    

                if(!curSduInfoTx->sdu.reSegFI)
                {
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = sduHeaderLen + payloadCapacity;
                
                    curSduInfoTx->sdu.reSegFI = 1;
                    curSduInfoTx->sdu.reSegLastFlag = 0;
                    curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload;
                    curSduInfoTx->sdu.sduPayloadLen = payloadCapacity;
                                        
                    curSduInfoTx->splittedLen = payloadCapacity;
                    
                    fillUmHeader(nodeId, &curSduInfoTx->sdu);
                }
                else
                {
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = payloadCapacity + sduHeaderLen;
                    
                    curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload + curSduInfoTx->splittedLen;
                    curSduInfoTx->sdu.sduPayloadLen = payloadCapacity;

                    curSduInfoTx->splittedLen += payloadCapacity;
                    // 判断是否是最后一个分段
                    if (curSduInfoTx->splittedLen >= curSduInfoTx->sdu.payloadLen)
                    {
                        curSduInfoTx->sdu.reSegLastFlag = 1;
                        // 从队列中移除
                        g_txUmPendingList[idx].headIdx = (g_txUmPendingList[idx].headIdx + 1) % MAC_UM_PENDING_LIST_LEN;
                        g_txUmPendingList[idx].currLen -= 1;
                        
                        // 更新统计信息
                        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduCnt++;
                        g_txMacSduStatistics.sduStaticsCnt[0].popTxSduDataTypeCnt[curSduInfoTx->sdu.dataType]++;                   

                    }                    
                }

                plLog(DBG, "popUmSdu relay seg i-sid %d i-did %d i-sn %d sn %d len %d fi %d reSeg %d %d %d %d %d \n", 
                        curSduInfoTx->sdu.initSrcID, curSduInfoTx->sdu.initDestID, curSduInfoTx->sdu.initSendSduSN, 
                        curSduInfoTx->sdu.sduSendSN, curSduInfoTx->sdu.sduPayloadLen, curSduInfoTx->sdu.sduFragTag, 
                        curSduInfoTx->sdu.reSegFI, curSduInfoTx->sdu.reSegLastFlag, curSduInfoTx->sdu.reSegNum, 
                        curSduInfoTx->sdu.reSegOffSet, curSduInfoTx->sdu.reSegOrgSduPayLen);
            }
                
            curSduInfoTx->sdu.reSegNum++;

            pMacPduInfo->astMacSduInfo[sduIdx].sduType = SDU_TYPE_UM_DATA;
            pMacPduInfo->astMacSduInfo[sduIdx].sduHeaderLength = sduHeaderLen;        
            
            memcpy(&pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo, &curSduInfoTx->sdu, sizeof(tDataSduInfo));

            curSduInfoTx->sdu.reSegOffSet = curSduInfoTx->splittedLen;
            
            pMacPduInfo->sduNum++;
            pMacPduInfo->dataSduCnt++;
            dataFilled = TRUE;
            accUmData += requiredLen;
            
       
            g_txMacSduStatistics.sduStaticsCnt[0].popTxSduToTalLen += curSduInfoTx->sdu.sduPayloadLen;

            
        }

        
#ifdef PC_TEST
        sdu_test_save_frag_info(&pMacPduInfo->astMacSduInfo[sduIdx]);
#endif

    plLog(DBG,  "%s: popumSdu:sduIdx %d sduNum %d iSrcID %d iDstID %d iSn %d sn %d subFragFlag %d pucSdu:%p-%d sdu:%p-%d",
                __func__, sduIdx, pMacPduInfo->sduNum,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.initSrcID,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.initDestID,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.initSendSduSN,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.sduSendSN,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.sduFragTag,                
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.pucPayload,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.payloadLen,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.sduPayload, 
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.sduPayloadLen);
#ifndef PC_TEST
        if(0 == pMacPduInfo->sduNum % 2)
        {
            if(FALSE == isttcBudgetsEnough(pMacPduInfo->sduNum, SDU_TYPE_UM_DATA))
            {
                *pRemainingLen = currLenCapacity - accUmData;
                *pFillSts      = 2;
                return;
            }
        }
#endif
    }

    *pRemainingLen = currLenCapacity - accUmData;
    if (dataFilled) {
        *pFillSts = (pList->currLen > 0) ? 2 : 1;
    } else {
        *pFillSts = (pList->currLen > 0) ? 2 : 0;
    }

    return;
}


/*************************************************************
*   TX AM related functions
**************************************************************/
#if 0
u16 genTxAmSnHost2InitDst(u8 initDstNodeId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(initDstNodeId);
#else
    u8 idx = getNodeIdx(initDstNodeId, __func__, __LINE__);
#endif
    u16 sn = sg_txAmManagementInfo.sn_host2InitDst[idx];
    sg_txAmManagementInfo.sn_host2InitDst[idx]++;
    sg_txAmManagementInfo.sn_host2InitDst[idx] = sg_txAmManagementInfo.sn_host2InitDst[idx] & AM_INIT_SN_MSK;
    return sn;
}
#endif


  _NO_INSTRUMENT_   
u16 genTxAmSnHost2NextHop(u8 nextHopNodeId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopNodeId);
#else
    u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif  
    u16 sn = sg_txAmManagementInfo.amEntity[idx].sn_host2NextHop;
    sg_txAmManagementInfo.amEntity[idx].sn_host2NextHop++;
    sg_txAmManagementInfo.amEntity[idx].sn_host2NextHop = sg_txAmManagementInfo.amEntity[idx].sn_host2NextHop & AM_SEND_SN_MSK;
    return sn;
}

  _NO_INSTRUMENT_  
BOOL isAmEntityArqWinFull(u8 nextHopNodeId)
{
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopNodeId);
#else
    u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif  
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    if(pAmEntity->arqWinLen >= TX_AM_ARQ_MAX_WIN_LEN){
        return TRUE;
    }else{
        return FALSE;
    }
}

RET_STAT_E splitAmPendingListHeader(u8 nextHopNodeId, u16 headLen, tDataSduInfoTx_t* headerSduInfoTx)
{
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopNodeId);
#else
    u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif
    u16 headSplittedLen = 0;
    u16 tailSplittedLen = 0;

    if(g_txAmPendingList[idx].currLen == 0){
        return e_CALLER_MAL;
    }else if(headerSduInfoTx == NULL){
        return e_NULL_PTR;
    }

    if(headLen < RLC_PDU_MIN_LEN)
    {
        return e_CALLER_MAL;
    }
    
    u16 pos = g_txAmPendingList[idx].headIdx;
    tDataSduInfoTx_t* pPendingSduInfoTx = &g_txAmPendingList[idx].elem[pos];
    tDataSduInfoTx_t* pHead = headerSduInfoTx;
    tDataSduInfoTx_t* pTail = pPendingSduInfoTx;

    // intialization of the header tDataSduInfoTx_t, mainly for copy sdu values into head.
    memcpy(pHead, pPendingSduInfoTx, sizeof(tDataSduInfoTx_t));
    // modify head
    if((headLen + RLC_PDU_MIN_LEN) > pTail->sdu.payloadLen)
    {
        headSplittedLen = pTail->sdu.payloadLen - RLC_PDU_MIN_LEN;
        tailSplittedLen = RLC_PDU_MIN_LEN;
    }
    else
    {
        headSplittedLen = headLen;
        tailSplittedLen = pTail->sdu.payloadLen - headLen;
    }
    
    plLog(DBG,"%s:%d payloadLen %d headLen %d headSplittedLen %d tailSplittedLen %d\n", 
        __func__, __LINE__, pTail->sdu.payloadLen, headLen, headSplittedLen, tailSplittedLen);

    pHead->splitStat = e_SDU_SPLIT_HEAD;
    pHead->splittedLen = headSplittedLen;
    // modify tail
    pTail->splitStat = e_SDU_SPLIT_TAIL;
    pTail->splittedLen = tailSplittedLen;
    
    return e_NORMAL;
}

RET_STAT_E pushSduIntoAmEntity(u8 nextHopNodeId, tDataSduInfoTx_t* pSduInfoTx, txAmEntitySdu_t** pNewAdded)
{
#ifdef WIN32
    u8 idx = getNodeIdx(nextHopNodeId);
#else
    u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];
    if(pAmEntity->arqWinLen >= TX_AM_ARQ_MAX_WIN_LEN){
        return e_CALLER_MAL;
    }else if(pSduInfoTx == NULL){
        return e_NULL_PTR;
    }

    // get the next available pos in the arq buffer.
    u16 pos = pAmEntity->arqWinStartIdx + pAmEntity->arqWinLen;
    pos = (pos >= TX_AM_ARQ_MAX_WIN_LEN) ? (pos - TX_AM_ARQ_MAX_WIN_LEN) : pos;
    tDataSduInfoTx_t* pDstSduInfoTx = &(pAmEntity->pTxAmEntitySduBuffer[pos].sduInfoTx);
    memcpy(pDstSduInfoTx, pSduInfoTx, sizeof(tDataSduInfoTx_t));
    pAmEntity->pTxAmEntitySduBuffer[pos].sduSts = e_TX_PENDING;
    pAmEntity->pTxAmEntitySduBuffer[pos].transmittedTimes = 0;
    pAmEntity->arqWinLen++;
    if(pAmEntity->isEmpty == TRUE){
        pAmEntity->ttlTick = g_TickFillData;
    }
    pAmEntity->isEmpty = FALSE;

    *pNewAdded = &(pAmEntity->pTxAmEntitySduBuffer[pos]);
    return e_NORMAL;
}



void fillAmHeader(u8 nextHopNodeId, tDataSduInfo* pSdu, u16 sduLen, SDU_SPLIT_STAT_E stat, BOOL isFromPendingList, txAmEntitySdu_t* pTxAmEntitySdu)
{

    BOOL isHost = (pSdu->initSrcID == getSelfNodeId() && pSdu->routeHopMax == 0 && pSdu->routeHopRemains == 0);
    if(isHost){
        u32 initDstNodeId = pSdu->initDestID;
        u32 initSrcId     = pSdu->initSrcID;

        // generating sn related information
        // init send sn is already generated in new data tx request.
        // pSdu->initSendSduSN = isFromPendingList ? genTxAmSnHost2InitDst((u8)initDstNodeId) : pTxAmEntitySdu->initSendSduSN;
        pSdu->sduSendSN     = isFromPendingList ? genTxAmSnHost2NextHop(nextHopNodeId)     : pTxAmEntitySdu->sduSendSN;

        // write back to sn information for keeping the sn record in case this is the first time sn gen from pending list.
        pTxAmEntitySdu->initSendSduSN = pSdu->initSendSduSN;
        pTxAmEntitySdu->sduSendSN     = pSdu->sduSendSN;

        // generating routing information.
        u32 routeHopMax = 0;
        u32 routeHopRemains = 0;

        getNWRouterInfo((u8)initSrcId, (u8)initDstNodeId, &routeHopMax, &routeHopRemains);
        pSdu->routeHopMax = routeHopMax;
        // here, data is about to transmitted, so remaining hops need to directly - 1.
        pSdu->routeHopRemains = routeHopRemains;

        // TBD need to check how to set rsv and macIdOptFlag
        //pSdu->macIdOptFlag = 0;
    }else{
        // generating sn related information
        pSdu->sduSendSN = isFromPendingList ? genTxAmSnHost2NextHop(nextHopNodeId): pTxAmEntitySdu->sduSendSN;
        // write back to sn information for keeping the sn record in case this is the first time sn gen from pending list.
        pTxAmEntitySdu->sduSendSN = pSdu->sduSendSN;

        u32 routeHopRemains = pSdu->routeHopRemains;
        
        if(routeHopRemains == 0){
            routeHopRemains = 1;
            plLog(WARN,"fillAmHeader, routeHopRemains == 0, use value 1\n");
        }

        routeHopRemains--;
        pSdu->routeHopRemains = routeHopRemains;
    }


    return;
}


void fillAmEntitySduIntoPdu(u8 nextHopNodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{

    u32 currLenCapacity = *pRemainingLen;
    *pFillSts = 0;
    //u16 payloadLen = 0;
    u32 accAmData = 0;
    tDataSduInfoTx_t* pSduInfoTx = NULL;
    tDataSduInfo *pSdu = NULL;
    BOOL outOfMacIdx = FALSE;
    BOOL outOfTbCap = FALSE;
    BOOL noReTx = TRUE;
    u8 optMacAddrEn = 0;

    u32 dbgInitSendSduSN = 0xffffffff;
    u16 dbgSduSendSN = 0xffff;
    u16 dbgSduCnt = 0;
    u32 sduHeaderLength = 0;
    u32 macSduOverheadLen = 0;
    u32 requiredLen = 0;

    #ifdef WIN32
    u8 idx = getNodeIdx(nextHopNodeId);
    #else
    u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
    #endif
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[idx];

    if(pAmEntity->isEmpty){
        return;
    } 
    
    BOOL isttcEnough = TRUE;
    u16 arqWinStartIdx = pAmEntity->arqWinStartIdx;
    u16 arqWinLen      = pAmEntity->arqWinLen;
    u16 i = 0;
    u16 pos;
    for(pos = 0; pos < arqWinLen; pos++){
        i = pos + arqWinStartIdx;
        i = (i >= TX_AM_ARQ_MAX_WIN_LEN) ? (i - TX_AM_ARQ_MAX_WIN_LEN) : i;
        if((pAmEntity->pTxAmEntitySduBuffer[i].sduSts == e_TXED_NAK || pAmEntity->pTxAmEntitySduBuffer[i].sduSts == e_TXED_NAK_RETX_TMR) &&
           (pAmEntity->pTxAmEntitySduBuffer[i].transmittedTimes < g_maxAmArqTxTimes)){  // need to less than max tx times.
            pSduInfoTx = &pAmEntity->pTxAmEntitySduBuffer[i].sduInfoTx;
            u16 sduLen = 0;
            optMacAddrEn = pSduInfoTx->sdu.macIdOptFlag;
            sduLen = pSduInfoTx->sdu.sduPayloadLen;

            sduHeaderLength = GET_MAC_HEADER_SDU_LEN(optMacAddrEn, pSduInfoTx->sdu.cipherFlag, 0);
            macSduOverheadLen = GET_MAC_HEADER_SDU_OVER_LEN(pMacPduInfo->sduNum);
            requiredLen = macSduOverheadLen + sduHeaderLength + sduLen;

            if((currLenCapacity - accAmData) >= requiredLen)
            {
#ifdef DYN_SF_SCHDL
				res_ctl.curr_used_prio |= pSduInfoTx->sdu.priority;
#endif            
                u8 bufferIdx = pMacPduInfo->sduNum;
                if(pMacPduInfo->dataSduCnt < pMacPduInfo->maxDataSduCnt){
                    pMacPduInfo->astMacSduInfo[bufferIdx].sduType = SDU_TYPE_AM_RE_DATA;
                    pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength = sduHeaderLength;
                    pMacPduInfo->astMacSduInfo[bufferIdx].sduLength = sduLen + pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength;
                    // No data re-splitting is happened in AM data in AM ARQ Entity, so no usage of the splitStat.
                    memcpy(&(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo), &pSduInfoTx->sdu, sizeof(tDataSduInfo));
                    pSdu = &(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo);
                    // fill am header and do the sn update.
                    fillAmHeader(nextHopNodeId, pSdu, sduLen, pSduInfoTx->splitStat,FALSE, &pAmEntity->pTxAmEntitySduBuffer[i]);
#if 0
                    int cmpRst = 0;
                    
                    cmpRst = memcmp(g_txSduData, 
                                    pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.pucPayload, 
                                    pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.payloadLen);
                    if(cmpRst)
                    {
                        plLog(INF,"am retx checkData dataCmpRes:%d isn %d sn %d fi %d len %d sdulen %d pucPayload %p",
                            cmpRst, 
                            pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.initSendSduSN,
                            pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.sduSendSN,
                            pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.sduFragTag,
                            pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.payloadLen,
                            pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.sduPayloadLen,
                            pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo.pucPayload);
                    }
#endif
                    // update sdu num in pac pdu header.
                    pMacPduInfo->sduNum++;
                    pMacPduInfo->dataSduCnt++;

                    // dataFilled = TRUE;
                    // update total number of sdu bits inside of the mac pdu.
                    accAmData += requiredLen;

                    // update AM Entity SDU data transmitted time.
                    pAmEntity->pTxAmEntitySduBuffer[i].transmittedTimes++;
                    // update sdu transmitted status back to txed without confirm
                    pAmEntity->pTxAmEntitySduBuffer[i].sduSts = e_TXED_WO_CONFIRM;
                    // record of tx-time(scheduled)
                    pAmEntity->pTxAmEntitySduBuffer[i].txTick  = g_TickFillData;
                    //print resend seq in AM entity
                    dbgInitSendSduSN = pAmEntity->pTxAmEntitySduBuffer[i].initSendSduSN;
                    dbgSduSendSN = pAmEntity->pTxAmEntitySduBuffer[i].sduSendSN;
                    dbgSduCnt++;
                } else{
                    outOfMacIdx = TRUE;
                    // have capacity, but mac idx is running out.
                    break;
                }
            } else {

                plLog(INF,"%s capacity less requiredLen :curlen %d requiredLen %d  iSrcId %u iDstId %u iSduSn %u sduSn %u fi %u payLen %u sduPayLen %u\n",
                    __func__, (currLenCapacity - accAmData), requiredLen, 
                    pSduInfoTx->sdu.initSrcID, pSduInfoTx->sdu.initDestID, pSduInfoTx->sdu.initSendSduSN, 
                    pSduInfoTx->sdu.sduSendSN, pSduInfoTx->sdu.sduFragTag, pSduInfoTx->sdu.payloadLen, pSduInfoTx->sdu.sduPayloadLen);
                
                outOfTbCap = TRUE;
                // in AM entity, just check by orders, so if there is sdu need to be re-tx,
                // but the remaining tb size is not large enough for this sdu, just break the loop.
                break;
            }
            // tag the noReTx to false.
            noReTx = (noReTx && FALSE);
        }else{
            noReTx = (noReTx && TRUE);
        }
#ifndef PC_TEST
        if(0 == pMacPduInfo->sduNum % 2)
        {
            if(FALSE == isttcBudgetsEnough(pMacPduInfo->sduNum, SDU_TYPE_AM_DATA))
            {
                 isttcEnough   = FALSE;
                break;
            }
        }
#endif        
    }
    //print resend seq in AM entity
    plLog(INF,"AmReSeInfo %d:%d, %d\n",dbgInitSendSduSN,dbgSduSendSN, dbgSduCnt);

    *pRemainingLen = currLenCapacity - accAmData;

    if(FALSE == isttcEnough){
        *pFillSts = 2;
        return;
    }

    if (noReTx) {
        // all sdu in AM are not qualified to do reTx
        *pFillSts = 0;
    }else {
        if (outOfTbCap) {
            // scenario 1: data is filled: return 2, 
            // scenario 2: data is not filled: the first retx sdu could not fit into mac, return 2.
            *pFillSts = 2;
        } else {
            // do we need to consider the case: out-of-mac sdu idx scenario? yes
            if (outOfMacIdx) {
                // scenario 1: data is filled: return 2, but mac pdu header idx is ran out.
                // scenario 2: data is not filled: the first retx sdu could not fit into 
                //             mac because of the mac idx is already ran out, return 2.
                *pFillSts = 2;
            } else {
                *pFillSts = 1; // has reTx sdu, and all reTx sdu are fit into the mac
            }
        }
    }
    
    
    return;
}

#if 0
void fillAmPendingListSduIntoPdu(u8 nextHopNodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 currLenCapacity = *pRemainingLen;
    *pFillSts = 0;
    u16 payloadLen = 0;
    u32 accAmData = 0;
    u16 numSdu = 0;
    //RET_STAT_E sts = e_NORMAL;
    tDataSduInfoTx_t sduInfoTx = {0};
    tDataSduInfo *pSdu = NULL;
    SDU_SPLIT_STAT_E splitStat = e_SDU_UNSPLIT;
    u16 splittedLen = 0;
    //BOOL dataFilled = FALSE;
    u8 optMacAddrEn = 0; 
    
    moveFixNodeAmSduToTxRingBuffer(nextHopNodeId);
    
    BOOL hasData = hasSduInPendingList(SDU_TYPE_AM_DATA, nextHopNodeId, &payloadLen, &splitStat, &splittedLen, &optMacAddrEn);

    // abnormal status check and return.
    if(!hasData){
        *pFillSts = 0;
        return;
    }else{
        // just set the fill status to 2 due to have data. and re-check if all data could fit into the mac pdu, 
        // then set fill status to 1.
        *pFillSts = 2;
    }

    // normal status check and filling. remaining length is good enough for at lease 1 am data.
    for(;accAmData <= currLenCapacity;){
        // check the am data at the head of the list
        hasData = hasSduInPendingList(SDU_TYPE_AM_DATA, nextHopNodeId, &payloadLen, &splitStat, &splittedLen, &optMacAddrEn);
        u16 sduLen = 0;
        if(hasData){
            if(splitStat == e_SDU_UNSPLIT){
                sduLen = payloadLen;
            }else{
                sduLen = splittedLen;
            }
            if(hasBitsForOneAm(currLenCapacity - accAmData, pMacPduInfo->sduNum, sduLen, optMacAddrEn)){
                u8 bufferIdx = pMacPduInfo->sduNum;
                BOOL isArqWinFull = isAmEntityArqWinFull(nextHopNodeId);
                if((pMacPduInfo->dataSduCnt < pMacPduInfo->maxDataSduCnt) && (!isArqWinFull)){ 
                    // pop one element from pending list directly.
                    RET_STAT_E ret = popSduFromPendingList(SDU_TYPE_AM_DATA, nextHopNodeId, &numSdu, &sduInfoTx);

                    if(ret != e_NORMAL){
                        plLog(ERR, "popSduFromPendingList mal-functioning! error :%u, nextHopNodeId: %u", ret, nextHopNodeId);
                        break;
                    }

                    // modify sduInfoTx status first.
                    // push sduInfoTx into corresponding AM entity. sduInfoTx is ready for pushing into the AM ARQ entity.
                    // and initialize the new entity element.
                    txAmEntitySdu_t* pNewAdded = NULL;
                    ret = pushSduIntoAmEntity(nextHopNodeId, &sduInfoTx, &pNewAdded);

                    if(ret != e_NORMAL){
                        plLog(ERR, "pushSduIntoAmEntity mal-functioning! error :%u, nextHopNodeId: %u", ret, nextHopNodeId);
                        break;
                    }

                    pMacPduInfo->astMacSduInfo[bufferIdx].sduType = SDU_TYPE_AM_DATA;
                    pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength = (optMacAddrEn == 1) ? MAC_AM_HEADER_LEN : (MAC_AM_HEADER_LEN- MAC_UM_AM_MAC_ADDR_LEN);
                    pMacPduInfo->astMacSduInfo[bufferIdx].sduLength = sduLen + pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength;
                    memcpy(&(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo), &sduInfoTx.sdu, sizeof(tDataSduInfo));
                    pSdu = &(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo);
                    fillAmHeader(nextHopNodeId, pSdu, sduLen, sduInfoTx.splitStat,TRUE, pNewAdded);
                    pMacPduInfo->sduNum++;
                    pMacPduInfo->dataSduCnt++;
                    accAmData = accAmData + sduLen + MAC_AM_HEADER_LEN + MAC_HEADER_SDU_OVERHEAD_LEN;
                    accAmData -= (1-optMacAddrEn)*MAC_UM_AM_MAC_ADDR_LEN;
                    accAmData -= (1 - (pMacPduInfo->sduNum & 1));
                    pNewAdded->transmittedTimes++;
                    pNewAdded->sduSts = e_TXED_WO_CONFIRM;
                    pNewAdded->txTick  = g_TickFillData;
                }else{
                    break;
                }
            }else{
                // capacity is not large enough for the data length, check if the data could be splitted.
                if((currLenCapacity - accAmData) >= MIN_SEGMENT_LEN){
                    if(splitStat == e_SDU_UNSPLIT){
                        // could be splitted into head and tail                        
                        u8 bufferIdx = pMacPduInfo->sduNum;
                        BOOL isArqWinFull = isAmEntityArqWinFull(nextHopNodeId);
                        if((pMacPduInfo->dataSduCnt < pMacPduInfo->maxDataSduCnt) && (!isArqWinFull)){
                            // ready to split sdu in the pending list.
                            // return header, leave tail still into the pending list
                            RET_STAT_E ret = splitAmPendingListHeader(nextHopNodeId, getBitsForOneAm(currLenCapacity - accAmData, pMacPduInfo->sduNum, optMacAddrEn), &sduInfoTx);

                            if(ret != e_NORMAL){
                                plLog(ERR, "splitAmPendingListHeader mal-functioning! error :%u, nextHopNodeId: %u", ret, nextHopNodeId);
                                break;
                            }

                            // modify sduInfoTx status first.
                            // push sduInfoTx into corresponding AM entity. sduInfoTx is ready for pushing into the AM ARQ entity.
                            // and initialize the new entity element.
                            txAmEntitySdu_t* pNewAdded = NULL;
                            ret = pushSduIntoAmEntity(nextHopNodeId, &sduInfoTx, &pNewAdded);
                            if(ret != e_NORMAL){
                                plLog(ERR, "pushSduIntoAmEntity mal-functioning! error :%u, nextHopNodeId: %u", ret, nextHopNodeId);
                                break;
                            }
                            pMacPduInfo->astMacSduInfo[bufferIdx].sduType = SDU_TYPE_AM_DATA;
                            pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength = (optMacAddrEn == 1) ? MAC_AM_HEADER_LEN : (MAC_AM_HEADER_LEN- MAC_UM_AM_MAC_ADDR_LEN);
                            pMacPduInfo->astMacSduInfo[bufferIdx].sduLength = sduInfoTx.splittedLen + pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength;
                            memcpy(&(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo), &sduInfoTx.sdu, sizeof(tDataSduInfo));
                            pSdu = &(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stDataSduInfo);
                            fillAmHeader(nextHopNodeId, pSdu, sduInfoTx.splittedLen, sduInfoTx.splitStat,TRUE, pNewAdded);
                            pMacPduInfo->sduNum++;
                            pMacPduInfo->dataSduCnt++;
                            accAmData = accAmData + sduInfoTx.splittedLen + MAC_AM_HEADER_LEN + MAC_HEADER_SDU_OVERHEAD_LEN;
                            accAmData -= (1-optMacAddrEn)*MAC_UM_AM_MAC_ADDR_LEN;
                            accAmData -= (1 - (pMacPduInfo->sduNum & 1));
                            pNewAdded->transmittedTimes++;
                            pNewAdded->sduSts = e_TXED_WO_CONFIRM;
                            pNewAdded->txTick  = g_TickFillData;
                        }
                    }
                }
                break;
            }
        }else{
            // no data left.
            *pFillSts = 1;
            break;
        }
    }

    *pRemainingLen = currLenCapacity - accAmData;

    return;
}
#endif
void fillAmPendingListSduIntoPduOpt(u8 nextHopNodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 currLenCapacity = *pRemainingLen;
    *pFillSts = 0;
    u32 accAmData = 0;
	tDataSduInfoTx_t *curSduInfoTx = NULL;
    u32 sduHeaderLen = 0;
    u32 txSduPayloadLen = 0;    
    u32 macSduOverheadLen = 0;
    u32 requiredLen = 0;
    RET_STAT_E ret = e_NORMAL;    
    BOOL isttcEnough = TRUE;
#ifdef WIN32
        u8 idx = getNodeIdx(nextHopNodeId);
#else
        u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif
    moveFixNodeAmSduToTxRingBuffer(nextHopNodeId);

    txRingBuffer_t* pList = &g_txAmPendingList[idx];

    // abnormal status check and return.
    if (pList->currLen == 0) {
        *pFillSts = 0;
        return;
    }
    
    // just set the fill status to 2 due to have data. and re-check if all data could fit into the mac pdu, 
    // then set fill status to 1.
    *pFillSts = 2;

    while (pList->currLen >0 && pMacPduInfo->dataSduCnt < pMacPduInfo->maxDataSduCnt)
    {
        if (isAmEntityArqWinFull(nextHopNodeId))
        {
            break; 
        }

        if(accAmData > currLenCapacity)
        {
            break;
        }

        curSduInfoTx = &pList->elem[pList->headIdx];
        
        sduHeaderLen = GET_MAC_HEADER_SDU_LEN(curSduInfoTx->sdu.macIdOptFlag, curSduInfoTx->sdu.cipherFlag, 0);
        macSduOverheadLen = MAC_HEADER_SDU_OVERHEAD_LEN - (pMacPduInfo->sduNum & 1);

        // 空间不足，需要分段处理
        u32 availableLen = currLenCapacity - accAmData;

        // 空间不足以容纳任何数据（1字节的有效载荷加上头部和开销）
        if (availableLen < (sduHeaderLen + macSduOverheadLen + RLC_PDU_MIN_LEN))
        {
            break;
        }

        // 计算需要的长度
        if (e_SDU_UNSPLIT == curSduInfoTx->splitStat)
        {
            txSduPayloadLen = curSduInfoTx->sdu.payloadLen;
        }
        else
        {
            // 对于分段的情况，计算剩余需要发送的长度
            txSduPayloadLen = curSduInfoTx->sdu.payloadLen - curSduInfoTx->splittedLen;
        }
#ifdef DYN_SF_SCHDL
		res_ctl.curr_used_prio |= curSduInfoTx->sdu.priority;
#endif

        requiredLen = sduHeaderLen + txSduPayloadLen + macSduOverheadLen;
        
        u8 sduIdx = pMacPduInfo->sduNum;
        pMacPduInfo->astMacSduInfo[sduIdx].sduType = SDU_TYPE_AM_DATA;
        pMacPduInfo->astMacSduInfo[sduIdx].sduHeaderLength = sduHeaderLen;

        if (availableLen >= requiredLen)
        {
            // 有足够空间容纳整个SDU或当前分段
            if (e_SDU_UNSPLIT == curSduInfoTx->splitStat)
            {
                pMacPduInfo->astMacSduInfo[sduIdx].sduLength = curSduInfoTx->sdu.payloadLen + sduHeaderLen;

                curSduInfoTx->sdu.sduPayload= curSduInfoTx->sdu.pucPayload;
                curSduInfoTx->sdu.sduPayloadLen = curSduInfoTx->sdu.payloadLen;
                curSduInfoTx->sdu.sduFragTag = e_SDU_UNSPLIT;

                curSduInfoTx->splitStat = e_SDU_UNSPLIT;                
            }
            else
            {
                // 分段SDU的最后一个分段
                pMacPduInfo->astMacSduInfo[sduIdx].sduLength = txSduPayloadLen + sduHeaderLen;

                curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload + curSduInfoTx->splittedLen;
                curSduInfoTx->sdu.sduPayloadLen = txSduPayloadLen;
                curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_TAIL;
                // 标记为可释放
                curSduInfoTx->release = e_AM_SDU_RELEASE;
                curSduInfoTx->splitStat = e_SDU_SPLIT_TAIL;
                curSduInfoTx->splittedLen += txSduPayloadLen;
            }

        }
        else
        {
            // 计算可以容纳的有效载荷长度
            u16 payloadCapacity = availableLen - sduHeaderLen - macSduOverheadLen;
            // 计算剩余数据为最小分片长度下的最大容纳的有效载荷长度
            u16 maxPayloadCapacity = txSduPayloadLen - RLC_PDU_MIN_LEN;

            if(maxPayloadCapacity < payloadCapacity)
            {
                payloadCapacity = maxPayloadCapacity;
            }
            
            if (e_SDU_UNSPLIT == curSduInfoTx->splitStat)
            {
                // 未分段的SDU，需要分段
                pMacPduInfo->astMacSduInfo[sduIdx].sduLength = sduHeaderLen + payloadCapacity;

                curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload;
                curSduInfoTx->sdu.sduPayloadLen = payloadCapacity;
                curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_HEAD;
                
                curSduInfoTx->splitStat = e_SDU_SPLIT_HEAD;
                curSduInfoTx->splittedLen = payloadCapacity;
            }
            else if (e_SDU_SPLIT_HEAD == curSduInfoTx->splitStat || e_SDU_SPLIT_MIDDLE == curSduInfoTx->splitStat)
            {
                // 已经分段的SDU，继续发送下一段
                pMacPduInfo->astMacSduInfo[sduIdx].sduLength = payloadCapacity + sduHeaderLen;
                
                curSduInfoTx->sdu.sduPayload = curSduInfoTx->sdu.pucPayload + curSduInfoTx->splittedLen;
                curSduInfoTx->sdu.sduPayloadLen = payloadCapacity;

                // 判断是否是最后一个分段
                if ((curSduInfoTx->splittedLen + payloadCapacity) >= curSduInfoTx->sdu.payloadLen)
                {
                    curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_TAIL;
                }
                else
                {
                    curSduInfoTx->sdu.sduFragTag = e_SDU_SPLIT_MIDDLE;
                }

                curSduInfoTx->splittedLen += payloadCapacity;
                
                // 判断是否所有分段都已发送
                if (curSduInfoTx->splittedLen >= curSduInfoTx->sdu.payloadLen)
                {
                    curSduInfoTx->splitStat = e_SDU_SPLIT_TAIL;
                    curSduInfoTx->release = e_AM_SDU_RELEASE;
                }
                else
                {
                    curSduInfoTx->splitStat = e_SDU_SPLIT_MIDDLE;
                }
            }
            else
            {
                plLog(ERR,"UM sdu splitStat (%d) error\n", curSduInfoTx->splitStat);
                break;
            }
        }


        // modify sduInfoTx status first.
        // push sduInfoTx into corresponding AM entity. sduInfoTx is ready for pushing into the AM ARQ entity.
        // and initialize the new entity element.
        txAmEntitySdu_t* pNewAdded = NULL;
        ret = pushSduIntoAmEntity(nextHopNodeId, curSduInfoTx, &pNewAdded);
        if (ret != e_NORMAL) {
            plLog(ERR, "pushSduIntoAmEntity mal-functioning! error :%u, nextHopNodeId: %u", ret, nextHopNodeId);
            break;
        }
   
        // 复制原始SDU信息
        memcpy(&pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo, &curSduInfoTx->sdu, sizeof(tDataSduInfo));

        fillAmHeader(nextHopNodeId, &pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo, 
                        curSduInfoTx->sdu.sduPayloadLen, curSduInfoTx->splitStat, TRUE, pNewAdded);    
#if 0

        int cmpRst = 0;

        cmpRst = memcmp(g_txSduData, 
                        pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.pucPayload, 
                        pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.payloadLen);
        if(cmpRst)
        {
            plLog(INF,"am popout checkData dataCmpRes:%d isn %d sn %d fi %d len %d sdulen %d pucPayload %p",
                cmpRst, 
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.initSendSduSN,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.sduSendSN,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.sduFragTag,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.payloadLen,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.sduPayloadLen,
                pMacPduInfo->astMacSduInfo[sduIdx].sdu.stDataSduInfo.pucPayload);
        }
#endif
        pMacPduInfo->sduNum++;
        pMacPduInfo->dataSduCnt++;
        accAmData += sduHeaderLen + curSduInfoTx->sdu.sduPayloadLen + macSduOverheadLen;   
        
        pNewAdded->transmittedTimes++;
        pNewAdded->sduSts = e_TXED_WO_CONFIRM;
        pNewAdded->txTick = g_TickFillData;
                
        if(e_SDU_UNSPLIT == curSduInfoTx->splitStat || e_SDU_SPLIT_TAIL == curSduInfoTx->splitStat)
        {
            g_txAmPendingList[idx].headIdx = (g_txAmPendingList[idx].headIdx + 1) % MAC_AM_PENDING_LIST_LEN;
            g_txAmPendingList[idx].currLen -= 1;
            g_txMacSduStatistics.sduStaticsCnt[1].popTxSduCnt++;
            g_txMacSduStatistics.sduStaticsCnt[1].popTxSduDataTypeCnt[curSduInfoTx->sdu.dataType]++;
            
        }
        
        g_txMacSduStatistics.sduStaticsCnt[1].popTxSduToTalLen += curSduInfoTx->sdu.sduPayloadLen;

#ifndef PC_TEST
        if(0 == pMacPduInfo->sduNum % 2)
        {
            if(FALSE == isttcBudgetsEnough(pMacPduInfo->sduNum, SDU_TYPE_AM_DATA))
            {
                isttcEnough = FALSE;
                break;
            }
        }
#endif
	}

    *pRemainingLen = currLenCapacity - accAmData;

    if(FALSE == isttcEnough){
        *pFillSts = 2;
        return;
    }

    if (pList->currLen == 0) {
        // no data left.
        *pFillSts = 1;
    }

    return;
}


void getArqFeedbackInfo(u8 nodeId, BOOL *hasArqInfo, tArqFeedBackSduInfo* pstFeedBackInfo)

{
    u8 index = nodeIdToIndex(nodeId);

    if((g_ArqRptCtrl.arqRptElem[index].arqRptValid)
        && (0 != g_ArqRptCtrl.arqRptElem[index].arqRpt.sendID)){
        *hasArqInfo = TRUE;
        memcpy(pstFeedBackInfo,&g_ArqRptCtrl.arqRptElem[index].arqRpt,sizeof(tArqFeedBackSduInfo));
    }
}

BOOL isArqFeedbackDuplicate(u8 nodeIndex, tArqFeedBackSduInfo* newFeedBackInfo)
{
    unsigned int       lastRpt, delta; 
    unsigned int       now               = g_TickFillData;
    const unsigned int MAX_TICK_CNT      = 0xFFFFFFFF;
    const unsigned int ARQ_RPT_PERIOD_TH = ARQ_RPT_PERIOD_TH_MS * TTC_counterPerMs(); 
    
    lastRpt = g_ArqRptCtrl.arqRptElem[nodeIndex].arqLastTxTs;
    delta = (now >= lastRpt) ? (now - lastRpt) : (MAX_TICK_CNT - lastRpt + now);

    if((delta < ARQ_RPT_PERIOD_TH)
        && (0 == memcmp(&g_arqInfoBackUp[nodeIndex], newFeedBackInfo, sizeof(tArqFeedBackSduInfo))))
    {
        plLog(INF, "isArqFeedbackDuplicate:TRUE");
        return TRUE;
    }

    return FALSE;
}

void fillArqFeedbackSdu(u8 nodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 currLenCapacity = *pRemainingLen;
    *pFillSts = 0;
    if(nodeId == getSelfNodeId()){return;}


#ifdef WIN32
    u8 index = getNodeIdx(nodeId);    
#else
    u8 index = getNodeIdx(nodeId, __func__, __LINE__);
#endif

#if 0
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[index];    
    if(pAmEntity->isEmpty)
    {        
        return;    
    }
#endif

    // TxToDo: Call RxMAC API to get ARQ feedback info for the target nodeId
    tArqFeedBackSduInfo stFeedBackInfo = {0};
    BOOL hasArqInfo = FALSE;

#ifndef PC_TEST
    getArqFeedbackInfo(nodeId, &hasArqInfo, &stFeedBackInfo);
#endif
    
    // UT test only
    if (g_TxMAC_UT_ARQ_FB_En == 1)
    {
        hasArqInfo = TRUE;
        stFeedBackInfo.sduSN = 0;
        stFeedBackInfo.sduFeedBackMapNumIdx = 3;
        stFeedBackInfo.sendID = getSelfNodeId();
        stFeedBackInfo.receiveID = nodeId;
    }
    
    if (!hasArqInfo)
    {
        *pFillSts = 0;
        return;
    }
    
#ifndef PC_TEST
    if(isArqFeedbackDuplicate(index,&stFeedBackInfo))
    {
        *pFillSts = 0;
        return;  
    }

    memcpy(&g_arqInfoBackUp[index], &stFeedBackInfo,sizeof(tArqFeedBackSduInfo));
#endif
    // Fill ARQ
    u8 numWord = stFeedBackInfo.sduFeedBackMapNumIdx + 1;
    u8 bufferIdx = pMacPduInfo->sduNum;
    u8 sduLength = (numWord << 1) + ARQ_FEEDBACK_SDU_INFO_FIX_PART_LEN;
    u8 totalLen = sduLength + MAC_HEADER_SDU_OVERHEAD_LEN - (pMacPduInfo->sduNum & 1);
    if(pMacPduInfo->arqSduCnt < ARQ_SDU_MAX_COUNT){
        if (currLenCapacity >= totalLen){
            pMacPduInfo->astMacSduInfo[bufferIdx].sduType = SDU_TYPE_ARQ_FEEDBACK;
            pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength = sduLength;
            pMacPduInfo->astMacSduInfo[bufferIdx].sduLength = sduLength;
            tArqFeedBackSduInfo* pData = &(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stArqFeedBackInfo);
            pData->sendID = getSelfNodeId();
            pData->receiveID = nodeId;
            pData->sduSN = stFeedBackInfo.sduSN;
            // hijack receiveWindows and rsv information bits to represent arq token.
        #if 0
            pData->receiveWindows = 0;
        #else
            pData->receiveWindows = stFeedBackInfo.receiveWindows;
            pData->rsv = stFeedBackInfo.rsv;
            pData->rsv1 = 0;
        #endif
            pData->sduFeedBackMapNumIdx = stFeedBackInfo.sduFeedBackMapNumIdx;
            u8 k = 0;
            for(k=0;k<numWord;k++){
                pData->feedBackMap[k] = stFeedBackInfo.feedBackMap[k];
            }
            pMacPduInfo->sduNum++;
            pMacPduInfo->arqSduCnt++;
            *pFillSts = 1;
            *pRemainingLen = currLenCapacity - totalLen;

            plLog(TX_MAC_SYS_DBG_LVL, 
                "Tx ArqInfo(T->R; SN/MN): %d=>%d; %d,%d,%d,%d (FbMap): %d,%d,%d,%d,%d,%d,%d,%d", 
                pData->sendID, pData->receiveID, pData->sduSN, pData->sduFeedBackMapNumIdx, pData->receiveWindows, 
                pData->rsv, pData->feedBackMap[0], pData->feedBackMap[1], pData->feedBackMap[2], pData->feedBackMap[3], pData->feedBackMap[4], pData->feedBackMap[5], pData->feedBackMap[6], pData->feedBackMap[7]);
                        
        }else{
            *pFillSts = 2;
        }
    }else{
        *pFillSts = 2;
    }
    return;
}

void fillArqDiscardSdu(u8 nodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 currLenCapacity = *pRemainingLen;
    *pFillSts = 0;
#ifdef WIN32
    u8 index = getNodeIdx(nodeId);
#else
    u8 index = getNodeIdx(nodeId, __func__, __LINE__);
#endif
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[index];
    
    if(pAmEntity->isEmpty){
        return;
    }

    //u16 len = pAmEntity->arqWinLen;
    u16 idx = 0;
    u16 Invalid_Val_U16 = 0xFFFF;
    u16 firstDisSn  = Invalid_Val_U16; // initialize with invalid value;
    u16 firstDisIdx = Invalid_Val_U16; // initialize with invalid value;
    u16 bitmap[32] = {0}; 
    txAmEntitySdu_t* arqSduBuffer = pAmEntity->pTxAmEntitySduBuffer;

    
    for(idx = pAmEntity->arqWinStartIdx; idx < (pAmEntity->arqWinStartIdx + pAmEntity->arqWinLen); idx++){
        u16 pos = (idx >= TX_AM_ARQ_MAX_WIN_LEN) ? (idx - TX_AM_ARQ_MAX_WIN_LEN) : idx;
        if(arqSduBuffer[pos].sduSts == e_TXED_DIS){
            firstDisSn = firstDisSn == Invalid_Val_U16 ? arqSduBuffer[pos].sduSendSN : firstDisSn;
            firstDisIdx = firstDisIdx == Invalid_Val_U16 ? idx : firstDisIdx;
            setBitmap64(idx - firstDisIdx, bitmap);
            continue;
        }
        if((arqSduBuffer[pos].transmittedTimes == g_maxAmArqTxTimes) && (arqSduBuffer[pos].sduSts == e_TXED_NAK)){
            firstDisSn = firstDisSn == Invalid_Val_U16 ? arqSduBuffer[pos].sduSendSN : firstDisSn;
            firstDisIdx = firstDisIdx == Invalid_Val_U16 ? idx : firstDisIdx;
            setBitmap64(idx - firstDisIdx, bitmap);
            arqSduBuffer[pos].sduSts = e_TXED_DIS;
        }
    }

    u8 numWord = numWordBitmap64(bitmap);
    if(numWord == 0){
        return;
    }

    u8 bufferIdx = pMacPduInfo->sduNum;
    u8 sduLength = (numWord << 1) + ARQ_DISCARD_SDU_INFO_FIX_PART_LEN;
    u8 totalLen = sduLength + MAC_HEADER_SDU_OVERHEAD_LEN - (pMacPduInfo->sduNum & 1);
    if(pMacPduInfo->arqSduCnt < ARQ_SDU_MAX_COUNT){
        if (currLenCapacity >= totalLen){
            pMacPduInfo->astMacSduInfo[bufferIdx].sduType = SDU_TYPE_ARQ_DISCARD;
            pMacPduInfo->astMacSduInfo[bufferIdx].sduHeaderLength = sduLength;
            pMacPduInfo->astMacSduInfo[bufferIdx].sduLength = sduLength;
            tArqDiscardSduInfo* pData = &(pMacPduInfo->astMacSduInfo[bufferIdx].sdu.stArqDiscardInfo);
            pData->sendID = getSelfNodeId();
            pData->receiveID = nodeId;
            pData->discardSduSN = firstDisSn;
            pData->sduDiscardMapNumIdx = (u8)(numWord-1);
            u8 k = 0;
            for(k=0;k<numWord;k++){
                pData->discardMap[k] = bitmap[k];
            }
            pMacPduInfo->sduNum++;
            pMacPduInfo->arqSduCnt++;
            *pFillSts = 1;
            *pRemainingLen = currLenCapacity - totalLen;
        }else{
            *pFillSts = 2;
        }
    }else{
        *pFillSts = 2;
    }
    return;
}
// set SDU tagged with sn < sduSN to ACK
void setAmArqAckRange(u8 nextHopId, u16 sduSN, BOOL* isValidArq)
{
#ifdef WIN32
    u8 index = getNodeIdx(nextHopId);
#else
    u8 index = getNodeIdx(nextHopId, __func__, __LINE__);
#endif
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[index];
    if (pAmEntity->isEmpty) {
        return;
    }
    u16 i = 0;
    u16 arqWinIdx;
    u16 arqWinStartIdx = pAmEntity->arqWinStartIdx;
    u16 arqWinStartSn = pAmEntity->pTxAmEntitySduBuffer[arqWinStartIdx].sduSendSN;
    u16 sduSNDiff = (sduSN<arqWinStartSn) ? (sduSN+TX_AM_ARQ_SEND_SN_UPPER-arqWinStartSn) : (sduSN-arqWinStartSn);
    BOOL isLegalRange = (sduSNDiff <= pAmEntity->arqWinLen);

    // actually sduSnLastACKed == (firstSN + TX_AM_ARQ_SEND_SN_UPPER -1)%TX_AM_ARQ_SEND_SN_UPPER
    // is kind of a legal case, which means the sdu tagged with firstSN is not received. 
    // but this case is not fall into this function.
    // so isLegalRange here means at least we have 1 element could be set to ACK by only use parameter sduSN
    // in function of setAmArqAckRange;

    if (!isLegalRange)
    {
        return;
    }
    else{
        // sduSnLastACKed is in legal range. start to set ACK.
        for(i = 0; i<sduSNDiff; i++){
            arqWinIdx = arqWinStartIdx + i;
            arqWinIdx = (arqWinIdx >= TX_AM_ARQ_MAX_WIN_LEN) ? (arqWinIdx - TX_AM_ARQ_MAX_WIN_LEN) : arqWinIdx;
            if ((pAmEntity->pTxAmEntitySduBuffer[arqWinIdx].sduSts == e_TXED_DIS) ||
                (pAmEntity->pTxAmEntitySduBuffer[arqWinIdx].sduSts == e_TXED_DIS_ACK)){
                pAmEntity->pTxAmEntitySduBuffer[arqWinIdx].sduSts = e_TXED_DIS_ACK;
            }
            else{
                pAmEntity->pTxAmEntitySduBuffer[arqWinIdx].sduSts = e_TXED_ACK;
            }
        }
        *isValidArq = TRUE;
    }

}


// set SDU tagged with sn == arqNakSn to NACK
BOOL setAmArqNack(u8 nextHopId, u16 arqNakSn, u16* offsetArqHeadOffset)
{
#ifdef WIN32
    u8 index = getNodeIdx(nextHopId);
#else
    u8 index = getNodeIdx(nextHopId, __func__, __LINE__);
#endif
    u16 offsetIdx = (*offsetArqHeadOffset);
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[index];
    if(pAmEntity->isEmpty)
    {
        return FALSE;
    }

    u16 idx=0;
    for(idx = offsetIdx; idx < pAmEntity->arqWinLen; idx++)
    {    
        // TX_AM_ARQ_MAX_WIN_LEN should be 2^N, otherwise wrap around could not use bit-and.
        u16 i = (pAmEntity->arqWinStartIdx + idx) & (TX_AM_ARQ_MAX_WIN_LEN-1);
        if(pAmEntity->pTxAmEntitySduBuffer[i].sduSendSN == arqNakSn)
        {
            // If SDU has been discarded, don't change its sduSts to NACK
            if ((pAmEntity->pTxAmEntitySduBuffer[i].sduSts != e_TXED_DIS) &&
                (pAmEntity->pTxAmEntitySduBuffer[i].sduSts != e_TXED_DIS_ACK))
            {
                /* First NACK after a transmission: reserve exactly one   */
                /* retransmission demand.  Further NACKs only advance the */
                /* state; they must not count the same retransmission again. */
                if(pAmEntity->pTxAmEntitySduBuffer[i].sduSts == e_TXED_WO_CONFIRM)
                {
                    updateMacReTput(pAmEntity->pTxAmEntitySduBuffer[i].sduInfoTx.sdu.payloadLen, nextHopId);
                    pAmEntity->pTxAmEntitySduBuffer[i].sduSts = e_TXED_NAK_HARQ_DEALY_TMR;
                    pAmEntity->pTxAmEntitySduBuffer[i].nakHarqDelayTick = TTC_getCounterValue();
                    plLog(DBG, "arqNakSn %d sduSts %d nakHarqDelayTick %u", arqNakSn,
                          pAmEntity->pTxAmEntitySduBuffer[i].sduSts,
                          pAmEntity->pTxAmEntitySduBuffer[i].nakHarqDelayTick);
                }
                else if(pAmEntity->pTxAmEntitySduBuffer[i].sduSts == e_TXED_NAK_HARQ_DEALY_TMR)
                {
                    pAmEntity->pTxAmEntitySduBuffer[i].sduSts = e_TXED_NAK;
                    pAmEntity->pTxAmEntitySduBuffer[i].nakHarqDelayTick = 0;
                    plLog(DBG, "arqNakSn %d sduSts NAK_HARQ_DEALY->NAK", arqNakSn);
                }
                /* Already e_TXED_NAK / e_TXED_NAK_RETX_TMR: keep it   */
                /* retransmittable; a repeated NACK must not reset it  */
                /* back to the HARQ-delay state.                        */
            }
            *offsetArqHeadOffset = idx;
            return TRUE;
        }
    }

    return FALSE;
}

void arqEntityElemRelease(txAmEntitySdu_t* pElem)
{
    pElem->initSendSduSN = 0;
    pElem->sduSendSN = 0;
    pElem->sduSts = e_TX_PENDING;    
    pElem->transmittedTimes = 0;
    if (pElem->sduInfoTx.splitStat == e_SDU_SPLIT_HEAD || pElem->sduInfoTx.splitStat == e_SDU_SPLIT_MIDDLE)
    {
        memset(&(pElem->sduInfoTx),0,sizeof(tDataSduInfoTx_t));
    }else{
        u8* payloadAddr = pElem->sduInfoTx.sdu.pucPayload;
        memset(&(pElem->sduInfoTx),0,sizeof(tDataSduInfoTx_t));
//        plLog(INF, "mem free :addr %p", payloadAddr);
        system_data_free((void*)payloadAddr);
        g_txMacSduStatistics.sduStaticsCnt[1].relSduCnt++;
    }
}


// update AM entity ARQ variables and status.
void updateAmArqWindow(u8 nextHopId)
{
#ifdef WIN32
    u8 index = getNodeIdx(nextHopId);
#else
    u8 index = getNodeIdx(nextHopId, __func__, __LINE__);
#endif
    txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[index];
    if(pAmEntity->isEmpty){
        return;
    }
    u16 offset=0;
    u16 releasedNum = 0;
    u16 arqWinStartIdx = pAmEntity->arqWinStartIdx;
    for(offset=0; offset<pAmEntity->arqWinLen; offset++){
        // TX_AM_ARQ_MAX_WIN_LEN should be 2^N, otherwise wrap around could not use bit-and.
        u16 i = (pAmEntity->arqWinStartIdx + offset) & (TX_AM_ARQ_MAX_WIN_LEN-1);
        if ((pAmEntity->pTxAmEntitySduBuffer[i].sduSts == e_TXED_ACK) || 
           (pAmEntity->pTxAmEntitySduBuffer[i].sduSts == e_TXED_DIS_ACK)){
            arqEntityElemRelease(&(pAmEntity->pTxAmEntitySduBuffer[i]));
            releasedNum++;
        }
        else{
            break;
        }
    }
    pAmEntity->arqWinLen -= releasedNum;
    arqWinStartIdx += releasedNum;
    pAmEntity->arqWinStartIdx = (arqWinStartIdx >= TX_AM_ARQ_MAX_WIN_LEN) ? (arqWinStartIdx - TX_AM_ARQ_MAX_WIN_LEN) : arqWinStartIdx;
    if(pAmEntity->arqWinLen == 0){
        pAmEntity->isEmpty = TRUE;
    }

}

  _NO_INSTRUMENT_  
void fillTxInfo(u32 pdu_size[2], BOOL dmaTriggered)
{
    tx_info.hasNewData = ((pdu_size[0]>0)||(pdu_size[1]>0));
    Shared_Pdu_Buffer_Info* pdubuffer = tx_info.current_pdu_info;

    if (tx_info.hasNewData)
    {
#ifndef PC_TEST
        pdubuffer->pdu_size[0] = pdu_size[0];
        pdubuffer->pdu_size[1] = pdu_size[1];
        pdubuffer->type = PDU_DATA_ONLY;
        pdubuffer->numTbDciR = (pdu_size[0]>0)+(pdu_size[1]>0);
        pdubuffer->tbMaskforDciR = (pdu_size[0]>0)+((pdu_size[1]>0)<<1);
        if(!dmaTriggered)
            pdubuffer->status = PDU_SETED;
#endif
    }
#ifdef PC_TEST
       g_ut_pdu_size[0] = pdu_size[0];
       g_ut_pdu_size[1] = pdu_size[1];
#endif

}

#if 0
u16 getNewTxBufferSize()
{
    return 128;
}

u32 packNewtxMsg(u8* buffer)
{
    memset(buffer, 0x33, 32);//todo
    return 128;//todo
}

u32 packControlMsg(u8* buffer)
{
    memset(buffer, 0x22, 128);
    return 128;//todo
}
#endif



// Handling of arq_feedback
void mac_arq_feedback_msg_hdl(RX_TX_ARQ_FEEDBACK_MSG_S* msg)
{
    // u8 sendID;                  // send id
    // u8 receiveID;               // receive id

    /*********************
     *  Definition of sduSN:
     *  if the sn < sduSN, 
     *  then the data tagged with this sn is ACKed
     *********************/
    // u16 sduSN;                  // smallest sn
    // u8 sduFeedBackMapNumIdx;    // bitmap number idx

    /********************* 
     * feedBackMap means: the MSB in one bitmap mean the reception status of smallest sn
     * bitset to 1 mean the sdu tagged with this sn need to be re-TXed. a.k.a. NACK.
     * bitset to 0 mean the sdu tagged with this sn is not confirmed or already received.
     * so, message handling need to focus on NACK and windows sliding.
     *********************/
    // u16 feedBackMap[4];         // max array 4

    // u16 receiveWindows;         // window length
    // u8 rsv;                     // rsv

    // msg handling
    // not for self arq
    if(msg->receiveID != getSelfNodeId())
    {
        // if the sdu was not sent from this node.
        // return.
        return;
    }
#ifndef PC_TEST
#ifdef TX_MAC_SYS_DBG
    txMacSysDbgArqMsg(msg);
#endif
#endif
    const u32 TOKEN_MSK = 0x0000FFFF;
    u32 arqToken = (u32)getArqToken(msg->receiveWindows, msg->rsv);
#ifdef WIN32
    u16 idx = getNodeIdx(msg->sendID);
#else
    u16 idx = getNodeIdx(msg->sendID, __func__, __LINE__);
#endif

    u32 sduToken = sg_txAmManagementInfo.amEntity[idx].token_host2NextHop & TOKEN_MSK;
    arqToken &= TOKEN_MSK;

// disable arq token. after disable, token check is just for debug pdu loss
#if MAC_RST_TOKEN
    if ( arqToken != sduToken){
        // discard all arq feedback when the AM Tx Token is not matched.
        plLog(WARN, "Discard ARQ Msg, Token Mismatch : sduToken %u, arqToken :%u",  sduToken, arqToken);      
        return;
    }
#endif
    u16 wordNum = msg->sduFeedBackMapNumIdx+1; // 0-7 to 1-8
    u16 maxIter = wordNum << 4; // wordNum * 16
    u16 iter = 0;
    BOOL isValidArq = FALSE;
    setAmArqAckRange(msg->sendID, msg->sduSN, &isValidArq);
    // check legalness of the parameter from message.
    if(!isValidArq){
       return;
    }

    /* msg->sduSN is the receiver's first missing SDU (VR_R). setAmArqAckRange only
       ACKs the SDUs before it. If the bitmap does not carry a NACK for this SDU
       (e.g. feedBackMap is all zero), mark it here so the ARQ window does not
       stall until the 100ms retransmission timer. */
    if(!isSetBitmap64(0, msg->feedBackMap))
    {
        u16 firstMissingOffset = 0;
        (void)setAmArqNack(msg->sendID, msg->sduSN, &firstMissingOffset);
    }

    //reset g_maxAmArqTxTimes after reciving valid arq_feedback
    g_maxAmArqTxTimes = MAX_AM_ARQ_TX_TIMES;

    u16 cmpMap[32] = {0};

    if(memcmp(msg->feedBackMap, cmpMap, 32 * sizeof(u16)) == 0){
        plLog(DBG, "feedBackMap is empty (no bitmap NACK), first missing SN:%u", msg->sduSN);
    }
    else{
        u16 offset = 0;
        BOOL legal = FALSE;

        for(iter=0; iter < maxIter; iter++){
            BOOL isSet = isSetBitmap64(iter, msg->feedBackMap);
            if(isSet){
                u16 arqNakSn = (msg->sduSN + iter) & AM_SEND_SN_MSK;
                legal = setAmArqNack(msg->sendID, arqNakSn, &offset);
            }
            if(!legal){
                // if the bit map somehow not fully legal, it will break out of the loop.
                // and ignore the illegal part of the bitmap.
                plLog(WARN, "illegal bitmap is detected in setAmArqNack in MAC Tx ARQ ! : send nodeId %u, rcv nodeId :%u", 
                      msg->sendID, msg->receiveID);
                break;
            }
        }
    }

    updateAmArqWindow(msg->sendID);
    return;
}

void mac_muxAsm_lineMem(u8 nextHopNodeId, MAC_SUB_FRAME_TYPE_E subFrameType, macPduInfo_t* pMacPduInfo, u8* mPduAddr, u16*payloadLen, txMacPduDMACtrl_t* dmaCtrl)
{

    //tDataSduHeader DataSduHdr = {0};
    //u32 macPudLen = 0;
    //u32 dataSduHdrLen = 0;
    //u32 macPduCpyLen = 0;
    //u32 length = 0;
    //int result = 0;
    //u8* pData = NULL;
    //u8 addrOffset = 0;
    //u8 i = 0;
    //u8 arqSduCnt = 0;
    //u8 dataSduCnt = 0;
    u32 pduHdrLen;
    u32 srcIDTemp;

// disable local node info for mac reset data domain hijack
#if 0
    localNodeInfos_t *pLocalNodeInfos;
    pLocalNodeInfos = get_local_node_infos();
#endif

// Hijack MPDU head info (protoVer / netType / netID) for representing AM mode ARQ Session TOKEN
    pMacPduInfo->protoVer = 0;
    pMacPduInfo->netType = 0;
    pMacPduInfo->netID = 0;
    
    if(subFrameType == SUB_FRAME_TYPE_DCH){
#ifdef WIN32
        u8 idx = getNodeIdx(nextHopNodeId);
#else
        u8 idx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

#if 1
        if(pMacPduInfo->dataSduCnt){
            pMacPduInfo->protoVer = genDataTokenProtoVer(idx);
            pMacPduInfo->netType = genDataTokenNetType(idx);
            pMacPduInfo->netID = genDataTokenNetID(idx);
            g_dbgPduLossTokenUpdate = TRUE;
        }
#else
        // MPDU head info
        pMacPduInfo->protoVer = pLocalNodeInfos->ver;
        pMacPduInfo->netType = pLocalNodeInfos->netType;
        pMacPduInfo->netID = pLocalNodeInfos->networkId;
#endif
    }
    
    srcIDTemp = getSelfNodeId();
    nodeInfoMacInjection(&srcIDTemp);
    
    pMacPduInfo->srcID = srcIDTemp;
    pMacPduInfo->destID = nextHopNodeId;

    // Fill MPDU
    pduHdrLen = (MAC_HEADER_LEN_WO_SDU_TLV + MAC_HEADER_2_SDU_OVERHEAD_LEN*(pMacPduInfo->sduNum>>1) + MAC_HEADER_SDU_OVERHEAD_LEN*(pMacPduInfo->sduNum&1));
    mac_ulMuxAsm_lineMem_tx(pMacPduInfo,mPduAddr,payloadLen,pduHdrLen, dmaCtrl);

}

void fillBeaconSdu(macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 capacity = *pRemainingLen;
    u16 msgLen = 0;
    u16 accLen = 0;
    u8* sts = pFillSts;
    tx_mac_buff_t* nwMsgBuff = (tx_mac_buff_t*)TX_NULL;
    u32 semSts = 0;
    u8 nwMsgBuffOffset = NW_CONFIG_AND_MAGEMENT;
    u8 curIdx = 0;
#ifndef PC_TEST
    u32 stepDbg[8] = {0};
#endif
    *sts = 0; // initialize the status to 0;
    // get buffer entry.
    semSts = ENTER_TX_MAC_BUFF(nwMsgBuff);
    // check if we could get the entry or not. 0 is good to go.
    TXMAC_TAG_VAL(stepDbg[0], 1, semSts);
    if(semSts == TX_SUCCESS){
        curIdx = NW_CONFIG_AND_MAGEMENT - nwMsgBuffOffset;
        TXMAC_TAG_VAL(stepDbg[1], 2, nwMsgBuff[curIdx].valid);
        if(nwMsgBuff[curIdx].valid == 1){
            // valid
            msgLen = nwMsgBuff[curIdx].len;
            TXMAC_TAG_VAL(stepDbg[2], 3, (capacity >= msgLen));
            TXMAC_TAG_VAL(stepDbg[3], 4, msgLen);
            
            if(capacity >= msgLen){
                u8 sduIdx = pMacPduInfo->sduNum;

                // directly use this pointer and release it till mac pdu finish packing.
                u8* payload = nwMsgBuff[curIdx].sdu;
                TXMAC_TAG_VAL(stepDbg[4], 5, sduIdx);
                TXMAC_TAG_VAL(stepDbg[5],6, payload);
                if((sduIdx < MAC_MAX_SUBHEADER_NUM) && (payload !=(u8*)TX_NULL))
                {
                    pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.payLoadLen = msgLen;
                    pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.pPayLoad = payload;

                    // TxToDo: need confirm. there is no header, just message, so keep it as 0.
                    pMacPduInfo->astMacSduInfo[sduIdx].sduHeaderLength = 0;
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = msgLen;
                    pMacPduInfo->astMacSduInfo[sduIdx].sduType = SDU_TYPE_NETWORK;
                    pMacPduInfo->sduNum++;
                    accLen = msgLen + MAC_HEADER_SDU_OVERHEAD_LEN - ((pMacPduInfo->sduNum + 1)&0x1);
                    nwMsgBuff[curIdx].valid = 0; // invalidate the flag, data alreayd been read out of the buffer.

                    *sts = 1;
                }else{
                    *sts = 2;
                    
                    plLog(WARN,"fillBeaconSdu, sduIdx >= MAC_MAX_SUBHEADER_NUM or payload is NULL\n");
                }
            }else{
                // if the message could not fill into the mac pdu, just return and leave it the same as before.
                // no valid flag reset, and no memory deallocation.
                *sts = 2;
            }
        }
    }
    LEAVE_TX_MAC_BUFF;
    TXMAC_TAG_VAL(stepDbg[6], 7, (*sts));
    *pRemainingLen -= accLen;
    TXMAC_TAG_VAL(stepDbg[7], 8, (*pRemainingLen));

#ifndef PC_TEST
    plLog(TX_MAC_SYS_DBG_LVL, 
        "F-B-Con: %08lx,%08lx,%08lx,%08lx,%08lx,%08lx,%08lx,%08lx", 
        stepDbg[0],stepDbg[1],stepDbg[2],stepDbg[3],stepDbg[4],stepDbg[5],stepDbg[6],stepDbg[7]);
#endif
    return;
}
#define SET_CLK_IN_MSG(TYPE,ADDR)   \
{   \
    TYPE* ptr = (TYPE*)(ADDR); \
    ptr->master_clk = getLogRefTimestamp();/*osalTimeGet();*/ \
    ptr->offset = 4; \
}

void fillControlSdu(macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 capacity = *pRemainingLen;
    u16 msgLen = 0;
    u16 accLen = 0;
    u8* sts = pFillSts;
    tx_mac_buff_t* nwMsgBuff = (tx_mac_buff_t*)TX_NULL;
    u32 semSts = 0;
    u8 nwMsgBuffOffset = NW_CONFIG_AND_MAGEMENT;
    u8 curBuffIdx = 0;

    *sts = 0; // initialize the status to 0;
    // get buffer entry.
    semSts = ENTER_TX_MAC_BUFF(nwMsgBuff);
    // check if we could get the entry or not. 0 is good to go.
    if(semSts == TX_SUCCESS){
        // start with NW_CONFIG_AND_MAGEMENT+1
        for(u8 nwSduType = ((u8)NW_CONFIG_AND_MAGEMENT+1); nwSduType < (u8)NW_MSG_MAX; nwSduType++){
            if(nwSduType == (u8)NW_URGENT_DATA){
                continue;
            }
            curBuffIdx = nwSduType - nwMsgBuffOffset;

            if(nwMsgBuff[curBuffIdx].valid == 1){
                // valid
                msgLen = nwMsgBuff[curBuffIdx].len;
                if(hasBitsForOneNwSdu((capacity - accLen), pMacPduInfo->sduNum, msgLen)){
                    u8 sduIdx = pMacPduInfo->sduNum;

                    u8* payload = nwMsgBuff[curBuffIdx].sdu;
                    if((sduIdx < MAC_MAX_SUBHEADER_NUM) && (payload !=(u8*)TX_NULL))
                    {
                        pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.payLoadLen = msgLen;
                        pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.pPayLoad = payload;
    
                        // TxToDo: need confirm. there is no header, just message, so keep it as 0.
                        pMacPduInfo->astMacSduInfo[sduIdx].sduHeaderLength = 0;
                        pMacPduInfo->astMacSduInfo[sduIdx].sduLength = msgLen;
                        pMacPduInfo->astMacSduInfo[sduIdx].sduType = SDU_TYPE_NETWORK;
                        pMacPduInfo->sduNum++;
                        accLen += msgLen + MAC_HEADER_SDU_OVERHEAD_LEN - ((pMacPduInfo->sduNum + 1)&0x1);
                        if(nwSduType == NW_JOIN_IN_NW_CONFIRM)
                        {
#ifndef ANTI_INTERFERE                        
                        	SET_CLK_IN_MSG(RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S,payload+1);  //1: 1 bytes for msgtype size;
#else
							SET_CLK_IN_MSG(RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_V2_S, payload+1);
#endif
                        }
#ifdef DYN_SF_SCHDL						
						else if(nwSduType == NW_BANDWIDTH_GRANT)
						{
							res_ctl.res_grant_sent_in_air = TRUE;
						}
						else
						{
						}
#endif						
                        nwMsgBuff[curBuffIdx].valid = 0; // invalidate the flag, data alreayd been read out of the buffer.
                        *sts = 1;
                    }else{
                        *sts = 2;
                        plLog(WARN,"fillControlSdu, sduIdx >= MAC_MAX_SUBHEADER_NUM or payload is NULL\n");
                    }
                }else{
                    // if the message could not fill into the mac pdu, just return and leave it the same as before.
                    // no valid flag reset, and no memory deallocation.
                    *sts = 2;
                    break;
                }
            }
        }
    }
    LEAVE_TX_MAC_BUFF;

    *pRemainingLen -= accLen;
    return;
}

void fillBeaconPdu(u8 tbBitmap, u32 maxtbsize, u8* dataBuffer[2])
{
    u8 dataBufferId = 0;
    u32 pdu_size = 0;
    u32 remainingLen = maxtbsize;
    u8 fillStatus = 0;
    u16 payloadLen = 0;

    if (tbBitmap == 1)
    {
        dataBufferId = 0;
    }
    else if (tbBitmap == 2)
    {
        dataBufferId = 1;
    }
    else
    {
        plLog(ERR, "fillBeaconPdu tbmap err:%u %u", tbBitmap, maxtbsize);
        return;
    }
    memset(&g_macPduInfo[dataBufferId], 0, sizeof(macPduInfo_t));

    // MPDU header w/o type/length TLV
    if(MAC_HEADER_LEN_WO_SDU_TLV > remainingLen)
    {
        plLog(WARN, "fillBeaconPdu remainingLen:%u < MAC_HEADER_LEN_WO_SDU_TLV", remainingLen);
        return;
    }
    else
    {
        remainingLen -= MAC_HEADER_LEN_WO_SDU_TLV;
    }

    // 1. Fill NW_CONFIG_AND_MAGEMENT buffer
    fillBeaconSdu(&g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
#ifdef DYN_SF_SCHDL
	if((get_own_node_id() != 1) 
		&& (NW_BE_RUNNING == get_nw_ra_state()))
	{
		fill_send_RES_REQ_SDU(&g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
	}
#endif
    // 2. Check and fill all active ARQ
    if (fillStatus != 2)
    {
        for (u8 targetNodeId = 1; targetNodeId<=NODE_CAPACITY; targetNodeId++)
        {
            fillArqFeedbackSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
            if (fillStatus == 2)
            {
                break;
            }else if(fillStatus==1){
                touchArqRpt(targetNodeId, g_TickFillData, 0);
            }
        }
    }

    if (g_macPduInfo[dataBufferId].sduNum == 0)
    {
        pdu_size = 0;
    }
    else
    {
        pdu_size = maxtbsize - remainingLen;
    }

    // 3. Fill into MPDU
    if (pdu_size > 0)
    {
        mac_muxAsm_lineMem(0, SUB_FRAME_TYPE_BCH, &g_macPduInfo[dataBufferId], dataBuffer[dataBufferId],&payloadLen, NULL);
        tx_info.payload_size += payloadLen;
        // Fill tx_info
#ifndef PC_TEST
        Shared_Pdu_Buffer_Info* pdubuffer = tx_info.current_pdu_info;
        pdubuffer->type = PDU_BEACON;
        pdubuffer->numTbDciR = 1;
        pdubuffer->status = PDU_SETED;
        pdubuffer->tbMaskforDciR = (1<<dataBufferId);
        pdubuffer->pdu_size[dataBufferId] = pdu_size;
#endif
    }
    
}

static void fillUrgentControlSdu(u8 targetNodeId, macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
    u32 capacity = *pRemainingLen;
    u8* payload = TX_NULL;
    tx_mac_buff_t* nwMsgBuff = TX_NULL;
    u32 semSts;
    u8 sduIdx;
    u16 msgLen;

    *pFillSts = 0;
    semSts = ENTER_TX_MAC_BUFF(nwMsgBuff);
    if(semSts == TX_SUCCESS)
    {
        if((s_urgentQueueCount > 0) &&
           (s_urgentToFreeCount < TX_URGENT_FREE_MAX))
        {
            msgLen = s_urgentQueue[s_urgentQueueHead].len;
            payload = s_urgentQueue[s_urgentQueueHead].payload;
            if((payload != TX_NULL) &&
               ((targetNodeId == 0) ||
                (((nwUrgentDataMsg_t*)(payload + 1))->dstNodeId == targetNodeId)) &&
               hasBitsForOneNwSdu(capacity, pMacPduInfo->sduNum, msgLen))
            {
                sduIdx = pMacPduInfo->sduNum;
                if(sduIdx < MAC_MAX_SUBHEADER_NUM)
                {
                    pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.payLoadLen = msgLen;
                    pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.pPayLoad = payload;
                    pMacPduInfo->astMacSduInfo[sduIdx].sduHeaderLength = 0;
                    pMacPduInfo->astMacSduInfo[sduIdx].sduLength = msgLen;
                    pMacPduInfo->astMacSduInfo[sduIdx].sduType = SDU_TYPE_NETWORK;
                    pMacPduInfo->sduNum++;
                    s_urgentToFree[s_urgentToFreeCount++] = payload;
                    s_urgentQueueHead++;
                    if(s_urgentQueueHead >= TX_URGENT_QUEUE_DEPTH)
                    {
                        s_urgentQueueHead = 0;
                    }
                    s_urgentQueueCount--;
                    plLog(INF, "FIDBG urgent ctrl: send rf=%u sf=%u len=%u\r\n",
                          (unsigned int)tx_info.frame,
                          (unsigned int)tx_info.subframe,
                          (unsigned int)msgLen);
                    *pFillSts = 1;
                    *pRemainingLen -= (u32)(msgLen + MAC_HEADER_SDU_OVERHEAD_LEN -
                                             ((pMacPduInfo->sduNum + 1) & 0x1));
                }
                else
                {
                    *pFillSts = 2;
                }
            }
            else
            {
                *pFillSts = 2;
            }
        }
    }
    LEAVE_TX_MAC_BUFF;
}

static void freeUrgentSduList(void)
{
    u8 i;

    for(i = 0; i < s_urgentToFreeCount; i++)
    {
        osalBlockPutApi((void*)s_urgentToFree[i], __func__, __LINE__);
        s_urgentToFree[i] = TX_NULL;
    }
    s_urgentToFreeCount = 0;
}

void fillControlPdu(u8 tbBitmap, u32 maxtbsize, u8* dataBuffer[2], u8 arqOnly)
{
    u8 dataBufferId = 0;
    u32 pdu_size = 0;
    u32 remainingLen = maxtbsize;
    u8 fillStatus = 0;
    u16 payloadLen = 0;

    if (tbBitmap == 1)
    {
        dataBufferId = 0;
    }
    else if (tbBitmap == 2)
    {
        dataBufferId = 1;
    }
    else
    {
        plLog(ERR, "fillControlPdu tbmap err:%u %u", tbBitmap, maxtbsize);
        return;
    }
    memset(&g_macPduInfo[dataBufferId], 0, sizeof(macPduInfo_t));

    // MPDU header w/o type/length TLV
    if(MAC_HEADER_LEN_WO_SDU_TLV > remainingLen)
    {
        plLog(WARN, "fillControlPdu remainingLen:%u < MAC_HEADER_LEN_WO_SDU_TLV", remainingLen);
        return;
    }
    else
    {
        remainingLen -= MAC_HEADER_LEN_WO_SDU_TLV;
    }
    if(arqOnly == 0)
    {

    // 1. Fill NW control buffer
    fillControlSdu(&g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
#ifdef DYN_SF_SCHDL
	//just for slave side and has accessed to network.
    if((get_own_node_id() != 1)
		&& (NW_BE_RUNNING == get_nw_ra_state()))
    {
    	fill_send_RES_REQ_SDU(&g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
    }
	else  //for master
	{
		if(res_ctl.res_grant_sent_in_air)
		{
			report_txdata_in_master();
			res_ctl.res_grant_sent_in_air = false;
		}
	}
#endif
    }
    // 2. Check and fill all active ARQ
    if (fillStatus != 2)
    {
        for (u8 targetNodeId = 1; targetNodeId<=NODE_CAPACITY; targetNodeId++)
        {
            fillArqFeedbackSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
            if (fillStatus == 2)
            {
                break;
            }else if(fillStatus==1){
                touchArqRpt(targetNodeId, g_TickFillData, 0);
            }
        }
    }

    if((arqOnly == 0) && (fillStatus != 2))
    {
        u8 urgentSts = 0;

        do
        {
            fillUrgentControlSdu(0, &g_macPduInfo[dataBufferId], &remainingLen, &urgentSts);
            if(urgentSts == 1)
            {
                fillStatus = 1;
            }
        } while(urgentSts == 1);
        if(urgentSts == 2)
        {
            fillStatus = 2;
        }
    }

    if (g_macPduInfo[dataBufferId].sduNum == 0)
    {
        pdu_size = 0;
    }
    else
    {
        pdu_size = maxtbsize - remainingLen;
    }

    // 3. Fill into MPDU
    if (pdu_size > 0)
    {
        mac_muxAsm_lineMem(0, SUB_FRAME_TYPE_CCH, &g_macPduInfo[dataBufferId], dataBuffer[dataBufferId],&payloadLen, NULL);
        tx_info.payload_size += payloadLen;
        // Fill tx_info
#ifndef PC_TEST
        Shared_Pdu_Buffer_Info* pdubuffer = tx_info.current_pdu_info;
        pdubuffer->type = PDU_CONTROL;
        pdubuffer->numTbDciR = 1;
        pdubuffer->tbMaskforDciR = (1<<dataBufferId);
        pdubuffer->status = PDU_SETED;
        pdubuffer->pdu_size[dataBufferId] = pdu_size;
#endif // !PC_TEST
    freeUrgentSduList();

    }
}

void fillDataPdu(u8 tbBitmap, u32 maxtbsize, u8 targetNodeId, u8* dataBuffer[2]){}

static u16 mac_data_sdu_bytes(macPduInfo_t* pPdu)
{
    u16 total = 0;
    u8 k;
    for(k = 0; k < pPdu->sduNum; k++)
    {
        u8 t = pPdu->astMacSduInfo[k].sduType;
        if((t == SDU_TYPE_TM_DATA) || (t == SDU_TYPE_UM_DATA) || (t == SDU_TYPE_AM_DATA) || (t == SDU_TYPE_AM_RE_DATA))
        {
            total = (u16)(total + pPdu->astMacSduInfo[k].sduLength);
        }
    }
    return total;
}

void fillDataPduUm(u8 tbBitmap, u32 maxtbsize, u8 targetNodeId, u8* dataBuffer[2])
{
    memset(&g_macPduInfo[0], 0, sizeof(macPduInfo_t));
    memset(&g_macPduInfo[1], 0, sizeof(macPduInfo_t));
    u8 numTB = (tbBitmap==3)+1;
    u8 dataBufferId;
    u32 pdu_size[2] = {0};
    u32 remainingLen;
    u8 fillStatus = 0;
    u16 payloadLen = 0;
    txMacPduDMACtrl_t* dmaCtrl = NULL;
    BOOL triggerOK = FALSE;
    u8  maxTbSduDataCnt = 0;

    g_dynPduPackInfo.numTB = numTB;

    if(!cipherMode)
    {
        maxTbSduDataCnt = DATA_SDU_MAX_COUNT / numTB;    
    }
    else
    {
        maxTbSduDataCnt = CIPHER_DATA_SDU_MAX_COUNT / numTB;
    }

    // Loop all TBs to fill MPDU
    for (u8 tbIdx=0; tbIdx<numTB; tbIdx++)
    {
        remainingLen = maxtbsize;
        // If TB size less than MAC header length, return
        if (remainingLen <= MAC_HEADER_LEN_WO_SDU_TLV)
        {
            return;
        }
        else
        {
           remainingLen -= MAC_HEADER_LEN_WO_SDU_TLV;
        }
    
        // Select the buffer id filled in tx_info
        if ((tbBitmap == 2 && tbIdx == 1) || (tbBitmap !=2 && tbIdx == 0))
            dataBufferId = 0;
        else//(tbBitmap == 2 && tbIdx == 0) ||(tbBitmap ==3 && tbIdx == 1)
            dataBufferId = 1;
        g_macPduInfo[dataBufferId].maxDataSduCnt = maxTbSduDataCnt;
        
        // 1. Fill ARQ feedback SDU
        if (tbIdx==0)
        {
            fillArqFeedbackSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
            if (fillStatus==2)
            {
                // TODO: need to review the change, borris.
                // pdu_size[dataBufferId] = maxtbsize - remainingLen;
                plLog(WARN, "Tx ARQ Feedback size can not fit into current pdu. ");
                break;
            }else if(fillStatus==1){
                u32 size = getArqRptSize(&g_macPduInfo[dataBufferId]);
                touchArqRpt(targetNodeId, g_TickFillData, size);
            }
        }
#if 0  // disable the data discard feature
        // 2. Fill ARQ discard SDU
        if (tbIdx==0)
        {
            fillArqDiscardSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
            if (fillStatus==2)
            {
                pdu_size[dataBufferId] = maxtbsize - remainingLen;
                break;
            }
        }
#endif
        if(tbIdx == 0)
        {
            u8 urgentSts = 0;

            do
            {
                fillUrgentControlSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &urgentSts);
                if(urgentSts == 1)
                {
                    fillStatus = 1;
                }
            } while(urgentSts == 1);
            if(urgentSts == 2)
            {
                fillStatus = 2;
            }
        }
        // Set dataSduFlg: if no ARQ feedback/discard SDU, set it to 1
        if (g_macPduInfo[dataBufferId].arqSduCnt == 0)
        {
            g_macPduInfo[dataBufferId].dataSduFlg = 1;
        }

        // 3. Fill UM SDU
        fillUmSduIntoPduOpt(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
        if (fillStatus==2)
        {
            pdu_size[dataBufferId] = maxtbsize - remainingLen;
            if(g_dynPduPackInfo.timeHasExpired){
                break;
            }
            continue;
        }

        // 4. Fill AM ARQ entity SDU
        fillAmEntitySduIntoPdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
        if (fillStatus==2)
        {
            pdu_size[dataBufferId] = maxtbsize - remainingLen;
            if(g_dynPduPackInfo.timeHasExpired){
                break;
            }
            continue;
        }

        // 5. Fill AM pending SDU
        fillAmPendingListSduIntoPduOpt(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
        if ((g_macPduInfo[dataBufferId].dataSduCnt == 0) &&
            (g_macPduInfo[dataBufferId].arqSduCnt == 0) &&
            (g_macPduInfo[dataBufferId].sduNum == 0))
        {
            pdu_size[dataBufferId] = 0;
            break;
        }
        if (fillStatus!=2)
        {
            pdu_size[dataBufferId] = maxtbsize - remainingLen;
            if (pdu_size[dataBufferId] <= MAC_HEADER_LEN_WO_SDU_TLV)
            {
                pdu_size[dataBufferId] = 0;
            }
            break;
        }

        // End: there is still some SDU to be filled, goto next TB
        pdu_size[dataBufferId] = maxtbsize - remainingLen;
        if(g_dynPduPackInfo.timeHasExpired){
            break;
        } 
    }
// for DMA enablement
#ifndef PC_TEST
    mac_tx_dma_pre_hdl(&dmaCtrl);
#endif

    unsigned int ttc_before = TTC_getCounterValue();

    // Now we have filled the macPduInfo, call mac_muxAsm_lineMem to fill MPDU
    for (u8 bufferId = 0; bufferId < 2; bufferId++)
    {
        if (pdu_size[bufferId] > 0)
        {
            mac_muxAsm_lineMem(targetNodeId, SUB_FRAME_TYPE_DCH, &g_macPduInfo[bufferId], dataBuffer[bufferId],&payloadLen, dmaCtrl);
            tx_info.payload_size += payloadLen;
            g_txMacDataPayloadSize = (u16)(g_txMacDataPayloadSize + mac_data_sdu_bytes(&g_macPduInfo[bufferId]));
        }
    }
    
    unsigned int ttc_after = TTC_getCounterValue();
    unsigned int delta_ttc = 0;
    
    if(ttc_after >= ttc_before)
    {
        delta_ttc = ttc_after - ttc_before;
    }
    else
    {

        delta_ttc = 0xFFFFFFFF - ttc_before + ttc_after;
    }
    
      if(dmaCtrl)
      {
#if 0
           plLog(TX_MAC_SYS_DBG_LVL, "UmF-TickCost:%u, SduNum:%d\n", delta_ttc ,dmaCtrl->m_pDmaCfg->SrcNum);
#endif
           g_dbg_delta_ttc = delta_ttc;
      }

// for DMA enablement
#ifndef PC_TEST
    triggerOK = mac_tx_dma_trigger_hdl(dmaCtrl);
#endif
    // Fill tx_info
    fillTxInfo(pdu_size, triggerOK);
    freeUrgentSduList();

}
void fillDataPduAm(u8 tbBitmap, u32 maxtbsize, u8 targetNodeId, u8* dataBuffer[2])
{
    memset(&g_macPduInfo[0], 0, sizeof(macPduInfo_t));
    memset(&g_macPduInfo[1], 0, sizeof(macPduInfo_t));
    u8 numTB = (tbBitmap==3)+1;
    u8 dataBufferId;
    u32 pdu_size[2] = {0};
    u32 remainingLen;
    u8 fillStatus = 0;
    u16 payloadLen = 0;
    txMacPduDMACtrl_t* dmaCtrl = NULL;
    BOOL triggerOK = FALSE;
    u8  maxTbSduDataCnt = 0;
    g_dynPduPackInfo.numTB = numTB;

    if(!cipherMode)
    {
        maxTbSduDataCnt = DATA_SDU_MAX_COUNT / numTB;    
    }
    else
    {
        maxTbSduDataCnt = CIPHER_DATA_SDU_MAX_COUNT / numTB;
    }

    // Loop all TBs to fill MPDU
    for (u8 tbIdx=0; tbIdx<numTB; tbIdx++)
    {
        remainingLen = maxtbsize;
        // If TB size less than MAC header length, return
        if (remainingLen <= MAC_HEADER_LEN_WO_SDU_TLV)
        {
            return;
        }
        else
        {
           remainingLen -= MAC_HEADER_LEN_WO_SDU_TLV;
        }
    
        // Select the buffer id filled in tx_info
        if ((tbBitmap == 2 && tbIdx == 1) || (tbBitmap != 2 && tbIdx == 0))
            dataBufferId = 0;
        else //(tbBitmap ==2 && tbIdx == 0) || (tbBitmap ==3 && tbIdx==1)
            dataBufferId = 1;
        g_macPduInfo[dataBufferId].maxDataSduCnt = maxTbSduDataCnt;
        
        // 1. Fill ARQ feedback SDU
        if (tbIdx==0)
        {
            fillArqFeedbackSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
            if (fillStatus==2)
            {
                // TODO: need to review the change, borris.
                // pdu_size[dataBufferId] = maxtbsize - remainingLen;
                plLog(WARN, "Tx ARQ Feedback size can not fit into current pdu. ");
                break;
            }else if(fillStatus==1){
                u32 size = getArqRptSize(&g_macPduInfo[dataBufferId]);
                touchArqRpt(targetNodeId, g_TickFillData, size);                
            }
        }

#if 0   // disable the data discard feature
        // 2. Fill ARQ discard SDU
        if (tbIdx==0)
        {
            fillArqDiscardSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
            if (fillStatus==2)
            {
                pdu_size[dataBufferId] = maxtbsize - remainingLen;
                break;
            }
        }
#endif
        if(tbIdx == 0)
        {
            u8 urgentSts = 0;

            do
            {
                fillUrgentControlSdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &urgentSts);
                if(urgentSts == 1)
                {
                    fillStatus = 1;
                }
            } while(urgentSts == 1);
            if(urgentSts == 2)
            {
                fillStatus = 2;
            }
        }
        // Set dataSduFlg: if no ARQ feedback/discard SDU, set it to 1
        if (g_macPduInfo[dataBufferId].arqSduCnt == 0)
        {
            g_macPduInfo[dataBufferId].dataSduFlg = 1;
        }
#if 0
        // 3. Fill UM SDU
        fillUmSduIntoPduOpt(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
        if (fillStatus==2)
        {
            pdu_size[dataBufferId] = maxtbsize - remainingLen;
            continue;
        }
#endif
        // 4. Fill AM ARQ entity SDU
        fillAmEntitySduIntoPdu(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
        if (fillStatus==2)
        {
            pdu_size[dataBufferId] = maxtbsize - remainingLen;

            if(g_dynPduPackInfo.timeHasExpired){
                break;
            }

            continue;
        }

        // 5. Fill AM pending SDU
        fillAmPendingListSduIntoPduOpt(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
        if ((fillStatus==2) && (isAmEntityArqWinFull(targetNodeId) == FALSE))
        {
            pdu_size[dataBufferId] = maxtbsize - remainingLen;

            if(g_dynPduPackInfo.timeHasExpired){
                break;
            }
            continue;
        }
        if(g_dynPduPackInfo.timeHasExpired){
           break;
        }
        // 6. Fill UM SDU
        fillUmSduIntoPduOpt(targetNodeId, &g_macPduInfo[dataBufferId], &remainingLen, &fillStatus);
        if (fillStatus!=2)
        {
            pdu_size[dataBufferId] = maxtbsize - remainingLen;
            if (pdu_size[dataBufferId] <= MAC_HEADER_LEN_WO_SDU_TLV)
            {
                pdu_size[dataBufferId] = 0;
            }
            break;
        }

        // End: there is still some SDU to be filled, goto next TB
        pdu_size[dataBufferId] = maxtbsize - remainingLen;
        if(g_dynPduPackInfo.timeHasExpired){
            break;
        } 
    
    }
// for DMA enablement
#ifndef PC_TEST
    mac_tx_dma_pre_hdl(&dmaCtrl);
#endif

    unsigned int ttc_before = TTC_getCounterValue();

    // Now we have filled the macPduInfo, call mac_muxAsm_lineMem to fill MPDU
    for (u8 bufferId = 0; bufferId < 2; bufferId++)
    {
        if (pdu_size[bufferId] > 0)
        {
            mac_muxAsm_lineMem(targetNodeId, SUB_FRAME_TYPE_DCH, &g_macPduInfo[bufferId], dataBuffer[bufferId],&payloadLen, dmaCtrl);
            tx_info.payload_size += payloadLen;
            g_txMacDataPayloadSize = (u16)(g_txMacDataPayloadSize + mac_data_sdu_bytes(&g_macPduInfo[bufferId]));
        }
    }
    
    unsigned int ttc_after = TTC_getCounterValue();
    unsigned int delta_ttc = 0;
    
    if(ttc_after >= ttc_before)
    {
        delta_ttc = ttc_after - ttc_before;
    }
    else
    {

        delta_ttc = 0xFFFFFFFF - ttc_before + ttc_after;
    }
    
    if(dmaCtrl)
      {
#if 0
           plLog(TX_MAC_SYS_DBG_LVL, "AmF-TickCost:%u, SduNum:%d\n", delta_ttc ,dmaCtrl->m_pDmaCfg->SrcNum);
#endif
           g_dbg_delta_ttc = delta_ttc;
      }

// for DMA enablement
#ifndef PC_TEST
    triggerOK = mac_tx_dma_trigger_hdl(dmaCtrl);
#endif
    // Fill tx_info
    fillTxInfo(pdu_size, triggerOK);
    freeUrgentSduList();

}

// Report data payload size to NW
void reportTxDataBytes()
{
    if(tx_info.psch_datatype == BEACON_SUBFRAME)
        return;

    TX_NW_DATA_BYTE_TX_FINISH_MSG_S* msgBody = TX_NULL;
    if(TX_SUCCESS == osalBlockGetApi((void**)&msgBody, MSG_BLOCK, sizeof(TX_NW_DATA_BYTE_TX_FINISH_MSG_S), 0, __func__, __LINE__))
        {
            msgBody->rf = tx_info.frame;
            msgBody->sf = tx_info.subframe;
            msgBody->nodeId = tx_info.target_nodeid;
            msgBody->byteNum = tx_info.payload_size;
            msgBody->dataByteNum = g_txMacDataPayloadSize;
            msgBody->dataByteValid = 1;
            msgBody->dataType = 3;
            if (tx_info.psch_datatype == DATA_SUBFRAME){
                msgBody->dataType = 0;
                g_txMacSduStatistics.ttiIndTxFinshIndCnt++;
                g_txMacSduStatistics.ttiIndTxFinshLen += msgBody->byteNum;               
            }
            else if(tx_info.psch_datatype == CONTROL_SUBFRAME)
            {
                msgBody->dataType = 1;
                g_txMacSduStatistics.ttiIndTxCtrlFinshIndCnt++;
            }
            ps_SendMsg(MAC_TX_TASK_ID, TX_NW_DATA_BYTE_TX_FINISH, NW_TASK_ID, (u32 *)msgBody, sizeof(TX_NW_DATA_BYTE_TX_FINISH_MSG_S));
        }
        return;

}

#if 0
void clearCurrentSharedBuffer(u8 tbBitmap)//todo
{
    Shared_Pdu_Buffer* pdubuffer = tx_info.current_pdu_info;

    if (tbBitmap & 1)
    {
        pdubuffer->pdu_size[0] = 0;
        pdubuffer->dataBuffer[0] = TX_NULL;
    }
    if (tbBitmap & 2)
    {
        pdubuffer->pdu_size[1] = 0;
        pdubuffer->dataBuffer[1] = TX_NULL;
    }
    pdubuffer->numTbDciR = 0;
    pdubuffer->tbMaskforDciR = 0;
    pdubuffer->type = PDU_EMPTY;

}
#endif

void   subframe_tx_indication_hdl(L1C_TX_SF_TX_IND_MSG_S* msg)
{
#ifdef  ANTI_INTERFERE
	static u8 expect_fn = 0xff;
	static u8 curr_fn = 0;
	static u32 mac_total_lost_send = 0;
#endif

    initDynPduPackInfo(msg->ttcNxtSfBorder);

    g_txMacSduStatistics.ttiIndCnt++;
    
    tx_info.current_pdu_info = &g_pdu_shared_ringbuffer[msg->pduBufferid];
    //check L1C has read and clear the ring buffer after DMA end
    if(tx_info.current_pdu_info->status != PDU_CLEAR)
    {
        plLog(ERR, "previous pdu buffer not free,tppe:%u, Bufferid:%u", 
            tx_info.current_pdu_info->type, msg->pduBufferid);
        tx_info.current_pdu_info->status = PDU_DELAY;//not send anything on this sf, wait buffer ready
        return;
    }

    tx_info.current_pdu_info->bufferId = msg->pduBufferid;//for l1c to check the bufferid

    tx_info.pdubuffer[0] = msg->pduBuffer[0];//L1C send pdu buffer address(not null), TX will pack pdu to this buffer
    tx_info.pdubuffer[1] = msg->pduBuffer[1];//TX will pack pdu to this buffer if needed

    tx_info.target_nodeid = msg->targetNodeId;
    tx_info.frame = msg->targetFrame;
    tx_info.subframe = msg->targetSubframe;
    tx_info.psch_datatype = msg->pschDataType;
    tx_info.max_tb_size = msg->maxTbSize;
    tx_info.payload_size = 0;

    // why clear current buffer before calling fill data
    // it will wipe out all mac pdu address. just comment out here.
    // clearCurrentSharedBuffer(msg->tbBitmap);

#if 0
    u16 dataSduNetSz, overHeadBytes, extraSplitted;
    BOOL reportDemd = (msg->pschDataType == DATA_SUBFRAME);
#endif
    g_TickFillData = TTC_getCounterValue();
    g_txMacDataPayloadSize = 0;
    const char strFunc[2][4] = { "UmF", "AmF" };
    switch(msg->pschDataType)
    {
        case DATA_SUBFRAME:
        {
            g_dbgPduLossToken += (g_dbgPduLossTokenUpdate ? 1 : 0); 
            g_dbgPduLossTokenUpdate = FALSE;
            g_dbg_delta_ttc = 0;
            if(g_TxMacAmUmRRFlag & 0x1){
                fillDataPduAm(msg->tbBitmap,msg->maxTbSize,msg->targetNodeId,tx_info.pdubuffer);
            }else{
                fillDataPduUm(msg->tbBitmap,msg->maxTbSize,msg->targetNodeId,tx_info.pdubuffer);
            }
            if(g_macPduInfo[0].dataSduCnt || g_macPduInfo[1].dataSduCnt){
                plLog(TX_MAC_SYS_DBG_LVL,"%s, PDU1 sduNum: %u, PDU2 sduNum: %u, PDU_Token %u, fillDataPdu Cost %u", 
                    strFunc[g_TxMacAmUmRRFlag & 0x1], 
                    g_macPduInfo[0].dataSduCnt, 
                    g_macPduInfo[1].dataSduCnt, 
                    g_dbgPduLossToken,
                    g_dbg_delta_ttc);
            }
            g_TxMacAmUmRRFlag++;
            g_txMacSduStatistics.ttiIndDataCnt++;
            //set buffer status after tx filled all info to shared buffer
#ifdef DYN_SF_SCHDL
			res_ctl.last_used_tbsize = tx_info.max_tb_size;
			plLog(INF,"last data size %d\n",res_ctl.last_used_tbsize);

#endif
        }break;
        case BEACON_SUBFRAME:
        {
            fillBeaconPdu(msg->tbBitmap,msg->maxTbSize,tx_info.pdubuffer);
            //set buffer status after tx filled all info to shared buffer
            plLog(TX_MAC_SYS_DBG_LVL,"BEACON, PDU1 sduNum: %u", g_macPduInfo[0].sduNum);
            g_txMacSduStatistics.ttiIndBeconCnt++;
        }break;
        case CONTROL_SUBFRAME:
        {
            extern u16 get_l1c_sfn(void);
        	extern u8 get_l1c_sf(void);
        	u16 radio = get_l1c_sfn();
        	u16 subframe = get_l1c_sf();
            u8 arqOnly = (msg->reserve == 3) ? 1 : 0;
            fillControlPdu(msg->tbBitmap,msg->maxTbSize,tx_info.pdubuffer, arqOnly);
            //set buffer status after tx filled all info to shared buffer
            plLog(TX_MAC_SYS_DBG_LVL,"CONTROL, PDU1 sduNum: %u cfrm %u, csf %u,sent fram %u , sf %u", g_macPduInfo[0].sduNum,radio, subframe,tx_info.frame,tx_info.subframe);
            g_txMacSduStatistics.ttiIndCtrlCnt++;
        }break;
        default:
            plLog(ERR, "ERR PSCH TX DATA TYPE:%u", msg->pschDataType);
            g_txMacSduStatistics.ttiIndErrCnt++;
            break;
    }

    if(tx_info.current_pdu_info->status == PDU_SETED)
    {        
        plLog(INF,"target-Rf.sf:%u.%u,DATATYPE:%u,maxtbSize:%ld,payload_size %d, tbNum:%u,size:[0]:%u,[1]:%u \r\n",
                msg->targetFrame, msg->targetSubframe, msg->pschDataType,
                tx_info.max_tb_size, tx_info.payload_size, tx_info.current_pdu_info->numTbDciR,
                tx_info.current_pdu_info->pdu_size[0], tx_info.current_pdu_info->pdu_size[1]);
#ifdef  ANTI_INTERFERE
		if(msg->pschDataType == BEACON_SUBFRAME)
		{
			curr_fn = msg->targetFrame;
			if((expect_fn != curr_fn) && (expect_fn != 0xff))
			{
				u32 lost = (curr_fn > expect_fn) ? (curr_fn - expect_fn)>>1 : (curr_fn+32-expect_fn)>>1;
				mac_total_lost_send += lost;
				plLog(INF,"anti:lost mac sen lost expect %d curr %d total %d lost %d\n", expect_fn,curr_fn,g_txMacSduStatistics.ttiIndBeconCnt,mac_total_lost_send);
			}
			expect_fn = (curr_fn + 2)%32;		
		}
#endif
    }
    // Report payload length to NW
    if (tx_info.payload_size > 0)
	{
		if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR) || (default_nw_type == NW_MESH_D2D))
		{
            if(  ((get_own_node_id() == 1) && (default_nw_type == NW_STAR)) 
			  || (tx_info.psch_datatype == CONTROL_SUBFRAME))
            {
                reportTxDataBytes();
            }
		}
		else
		{
            reportTxDataBytes();
		}
#if 0
        if (reportDemd){
            dataSduNetSz = g_macPduInfo[0].dataSduNetSize + g_macPduInfo[1].dataSduNetSize;
            overHeadBytes = (tx_info.payload_size > dataSduNetSz) ? (tx_info.payload_size - dataSduNetSz) : 0;
            extraSplitted = (g_macPduInfo[0].dataSplit ? 1:0) +  (g_macPduInfo[1].dataSplit ? 1:0);
            if(overHeadBytes)
                plLog(INF,"DataSdu: ExtraBytes: %u; ExtraSplit: %u", overHeadBytes, extraSplitted);
                updateMacTput(overHeadBytes, msg->targetNodeId, FALSE, extraSplitted);
        }
#endif
    }
}

void amEntityReTxTick(){
    unsigned int tickNow = TTC_getCounterValue();
    u8 nodeIdx = 0; 
    u32 arqRetxTickDiff = 0;
    u32 arqRetxHarqDelayTickDiff = 0;    
    const u32 MAX_TICK_CNT = 0xFFFFFFFF;
    const u32 ARQ_RETX_TH   = ARQ_RETX_TH_MS * TTC_counterPerMs();
    const u32 ARQ_RETX_HARQ_DELAY_MS   = NAK_RETX_HARQ_DELAY_MS * TTC_counterPerMs();

    for(nodeIdx = 0; nodeIdx < NODE_CAPACITY; nodeIdx++){
        txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[nodeIdx];
        if (pAmEntity->isEmpty){
            continue;
        }
        txAmEntitySdu_t* sduEntry = pAmEntity->pTxAmEntitySduBuffer;
        u16 i = 0;
        u16 pos = 0;
        for(i = 0; i < pAmEntity->arqWinLen; i++){
            pos =  pAmEntity->arqWinStartIdx + i;
            pos = (pos >= TX_AM_ARQ_MAX_WIN_LEN) ? (pos - TX_AM_ARQ_MAX_WIN_LEN) : pos;
            if (sduEntry[pos].sduSts == e_TXED_WO_CONFIRM)
            {
                arqRetxTickDiff = (tickNow >= sduEntry[pos].txTick) ? (tickNow - sduEntry[pos].txTick) : (MAX_TICK_CNT - sduEntry[pos].txTick + tickNow);
                if(arqRetxTickDiff >= ARQ_RETX_TH){
                    // set to NACK, add one status, but not used now: e_TXED_NAK_RETX_TMR
                    sduEntry[pos].sduSts = e_TXED_NAK_RETX_TMR;
                    updateMacReTput(sduEntry[pos].sduInfoTx.sdu.payloadLen, nodeIdx+1);
                    plLog(TX_MAC_SYS_DBG_LVL,"AM-Auto-ReTx: WinStart: %d, Idx: %d, staus:CONFIRM -> NAK_RETX, transmittedtimes: %d, initSn: %d, sendSn:%d", 
                        pAmEntity->arqWinStartIdx, i, sduEntry[pos].transmittedTimes, sduEntry[pos].initSendSduSN, sduEntry[pos].sduSendSN);
					plLog(INF,"CHECK: AMENTIY %d %d \n",sduEntry[pos].sduInfoTx.sdu.payloadLen,sduEntry[pos].sduInfoTx.sdu.priority);
                }
            }
            else if(sduEntry[pos].sduSts == e_TXED_NAK_HARQ_DEALY_TMR)
            {
                arqRetxTickDiff = (tickNow >= sduEntry[pos].txTick) ? (tickNow - sduEntry[pos].txTick) : (MAX_TICK_CNT - sduEntry[pos].txTick + tickNow);
                if(arqRetxTickDiff >= ARQ_RETX_TH)
                {
                    sduEntry[pos].sduSts = e_TXED_NAK_RETX_TMR;
                    /* req demand is counted when the SDU is actually refilled */
                    plLog(TX_MAC_SYS_DBG_LVL,"AM-Auto-ReTx: WinStart: %d, Idx: %d, staus:NAK_HARQ_DELAY -> NAK_RETX transmittedtimes: %d, initSn: %d, sendSn:%d", 
                        pAmEntity->arqWinStartIdx, i, sduEntry[pos].transmittedTimes, sduEntry[pos].initSendSduSN, sduEntry[pos].sduSendSN);

					plLog(INF,"CHECK: AMENTIY22 %d %d \n",sduEntry[pos].sduInfoTx.sdu.payloadLen,sduEntry[pos].sduInfoTx.sdu.priority);
                }
                else
                {
                    arqRetxHarqDelayTickDiff = (tickNow >= sduEntry[pos].nakHarqDelayTick) ? (tickNow - sduEntry[pos].nakHarqDelayTick) : (MAX_TICK_CNT - sduEntry[pos].nakHarqDelayTick + tickNow);
                    if(arqRetxHarqDelayTickDiff >= ARQ_RETX_HARQ_DELAY_MS)
                    {
                        // set to NACK, add one status, but not used now: e_TXED_NAK_RETX_TMR
                        sduEntry[pos].sduSts = e_TXED_NAK;
                        /* req demand is counted when the SDU is actually refilled */
                        plLog(TX_MAC_SYS_DBG_LVL,"AM-Auto-ReTx: WinStart: %d, Idx: %d, staus:NAK_HARQ_DELAY -> NAK, transmittedtimes: %d, initSn: %d, sendSn:%d", 
                            pAmEntity->arqWinStartIdx, i, sduEntry[pos].transmittedTimes, sduEntry[pos].initSendSduSN, sduEntry[pos].sduSendSN);
						plLog(INF,"CHECK: AMENTIY33 %d %d \n",sduEntry[pos].sduInfoTx.sdu.payloadLen,sduEntry[pos].sduInfoTx.sdu.priority);
                    }
                }
                
            }
        }
    }
    return;
}

#if 0
void amPendingElemPopRst(u16 nodeIdx){
    u16 pos = g_txAmPendingList[nodeIdx].headIdx;
    u8* payload = g_txAmPendingList[nodeIdx].elem[pos].sdu.pucPayload;

    g_txAmPendingList[nodeIdx].headIdx += 1;
    if(g_txAmPendingList[nodeIdx].headIdx >= MAC_AM_PENDING_LIST_LEN){
        g_txAmPendingList[nodeIdx].headIdx -= MAC_AM_PENDING_LIST_LEN;
    }
    g_txAmPendingList[nodeIdx].currLen -= 1;

    system_data_free((void*)payload);
}

void arqEntityElemRst(txAmEntity_t* pAmEntity, u16 pos){
    arqEntityElemRelease(&(pAmEntity->pTxAmEntitySduBuffer[pos]));
    pAmEntity->arqWinStartIdx++;
    pAmEntity->arqWinStartIdx = (pAmEntity->arqWinStartIdx >= TX_AM_ARQ_MAX_WIN_LEN) ? 0 : pAmEntity->arqWinStartIdx;
    pAmEntity->arqWinLen--;
    pAmEntity->isEmpty = (pAmEntity->arqWinLen == 0);
    return;
}
#endif

#if 0
// clean up all pending list element.
void amEntitySyncLostCleanup(u16 nodeIdx){
    u16 pendingCnt = g_txAmPendingList[nodeIdx].currLen;
    u16 headIdx = g_txAmPendingList[nodeIdx].headIdx;
    u16 i = 0;
    plLog(INF,"AM-Reset amEntitySyncLostCleanup: nodeIdx: %d, pendingCnt: %d", nodeIdx, pendingCnt);
    for (i = 0; i<pendingCnt; i++ ){
        u16 pos = headIdx + i;
        pos = (pos >= MAC_AM_PENDING_LIST_LEN) ? (pos - MAC_AM_PENDING_LIST_LEN) : pos;
        // TODO: need to recycle data if necessary instead of data free. [boris]
        u8* payload = g_txAmPendingList[nodeIdx].elem[pos].sdu.pucPayload;
        system_data_free((void*)payload);
    }
    g_txAmPendingList[nodeIdx].currLen = 0;
    g_txAmPendingList[nodeIdx].headIdx = 0;
    return;
}
#else
// just clean up the first pending list element if it is segmented already.
void amEntitySyncLostCleanup(u16 nodeIdx){
    u16 pendingCnt = g_txAmPendingList[nodeIdx].currLen;
    u16 headIdx = g_txAmPendingList[nodeIdx].headIdx;
    u16 i = 0;
    plLog(INF,"AM-Reset amEntitySyncLostCleanup: nodeIdx: %d, pendingCnt: %d", nodeIdx, pendingCnt);
    for (i = 0; i<pendingCnt; i++ ){
        u16 pos = headIdx + i;
        pos = (pos >= MAC_AM_PENDING_LIST_LEN) ? (pos - MAC_AM_PENDING_LIST_LEN) : pos;
        // head elem check
        SDU_SPLIT_STAT_E sts = g_txAmPendingList[nodeIdx].elem[pos].splitStat;
        plLog(INF,"AmSyncLostCleanup: %d", sts);
        if (sts == e_SDU_UNSPLIT){
            return;
        }
        // clean up the segmented data at the head of the pending list and then break.
        // TODO: need to recycle data if necessary instead of data free. [boris]
        u8* payload = g_txAmPendingList[nodeIdx].elem[pos].sdu.pucPayload;
        system_data_free((void*)payload);
        g_txMacSduStatistics.sduStaticsCnt[1].relSduCnt++;
        g_txAmPendingList[nodeIdx].currLen--;
        g_txAmPendingList[nodeIdx].headIdx++;
        if(g_txAmPendingList[nodeIdx].headIdx >= MAC_AM_PENDING_LIST_LEN){
           g_txAmPendingList[nodeIdx].headIdx -= MAC_AM_PENDING_LIST_LEN;
        }
        // maximum one element check, and break.
        break;
    }
    return;
}
#endif

 void amEntitySyncLostTick(){
    u8 nodeIdx = 0;
    u16 arqRst = 0;
    const u16 MAX_ARQ_RST_PER_TICK = 4;
    
    for(nodeIdx = 0; nodeIdx < NODE_CAPACITY; nodeIdx++){
        txAmEntity_t* pAmEntity = &sg_txAmManagementInfo.amEntity[nodeIdx];
        if (pAmEntity->isEmpty){
            continue;
        }
        txAmEntitySdu_t* sduEntry = pAmEntity->pTxAmEntitySduBuffer;
        u16 i = 0;
        u16 pos = 0;
        u16 arqWinLen = pAmEntity->arqWinLen;
        u16 arqWinStartIdx = pAmEntity->arqWinStartIdx;
        if((sduEntry[arqWinStartIdx].sduSts == e_TXED_NAK_RETX_TMR || sduEntry[arqWinStartIdx].sduSts == e_TXED_NAK) 
           && (sduEntry[arqWinStartIdx].transmittedTimes >= g_maxAmArqTxTimes)){
            arqRst++;
            plLog(INF,"AM-Reset Triggered: nodeIdx: %d, arqWinLen: %d, CurrT: %d, NextT: %d, transtimes: %d, sendsn: %d. inisn: %d",
                nodeIdx, arqWinLen, pAmEntity->token_host2NextHop, pAmEntity->token_host2NextHop + 1, sduEntry[arqWinStartIdx].transmittedTimes,
                sduEntry[arqWinStartIdx].sduSendSN, sduEntry[arqWinStartIdx].initSendSduSN);
            for(i = 0; i<arqWinLen; i++){
                pos = arqWinStartIdx + i;
                pos = (pos >= TX_AM_ARQ_MAX_WIN_LEN) ? (pos - TX_AM_ARQ_MAX_WIN_LEN) : pos;
                // TODO: need to recycle data if necessary instead of data free. [boris]
                arqEntityElemRelease(&(pAmEntity->pTxAmEntitySduBuffer[pos]));
            }
            pAmEntity->arqWinStartIdx = 0;
            pAmEntity->arqWinLen = 0;
            pAmEntity->isEmpty = TRUE;
            // sn reset
            pAmEntity->sn_host2NextHop = 0;
            // token update
            pAmEntity->token_host2NextHop++;
            // TODO: need to review how to handle pending list data. [boris]
            amEntitySyncLostCleanup(nodeIdx);

            //double g_maxAmArqTxTimes when mac reset happens
            g_maxAmArqTxTimes = g_maxAmArqTxTimes < 32 ? (g_maxAmArqTxTimes << 1) : (32);
        }
        if(arqRst > MAX_ARQ_RST_PER_TICK){
            return;
        }
    }
    return;
 }

void arqRptGenTxTick(){
    u8 i = 0;
    u32 bdgts = 0;
    unsigned int lastRpt, delta; 
    unsigned int now = TTC_getCounterValue();
    const unsigned int MAX_TICK_CNT = 0xFFFFFFFF;
    const unsigned int ARQ_RPT_PERIOD_TH = ARQ_RPT_PERIOD_TH_MS * TTC_counterPerMs(); // 40ms
    // const u16 int MAX_WORD = 4;
/*
    const u16 MIN_ARQ_PAYLOAD_SIZE = MAC_HEADER_LEN_WO_SDU_TLV  \
             + MAC_HEADER_SDU_OVERHEAD_LEN  \
             + (MAX_WORD<<1)  \
             + ARQ_FEEDBACK_SDU_INFO_FIX_PART_LEN;
*/

    for(i=0; i < NODE_CAPACITY; i++){
        if(g_ArqRptCtrl.arqRptElem[i].periodicRpt){
            bdgts = g_ArqRptCtrl.arqRptElem[i].arqByteBudgets;
            lastRpt = g_ArqRptCtrl.arqRptElem[i].arqLastTxTs;
            delta = (now >= lastRpt) ? (now - lastRpt) : (MAX_TICK_CNT - lastRpt + now);
            if ((delta >= ARQ_RPT_PERIOD_TH) && (bdgts < MAX_ARQ_PAYLOAD_SIZE)){
                updateMacTputArqRpt(MAX_ARQ_PAYLOAD_SIZE, i+1, 1);
				
                g_ArqRptCtrl.arqRptElem[i].arqByteBudgets += MAX_ARQ_PAYLOAD_SIZE;

				plLog(INF,"CHECK: arq %d %d \n",MAX_ARQ_PAYLOAD_SIZE,1);
            }
        }
    }
}

extern u32 g_TotTxByteUm;
extern u32 g_TotTxByteAm;
extern u32 g_TotTxByteAmTot;
// just respond the the timer, there is no message body need to handle.
void tx_mac_periodic_timer_hdl()
{
    // Things to do:
    arqRptGenTxTick();
    {
        static u8 demandSyncTicks = 0;
        if(++demandSyncTicks >= 8){
            demandSyncTicks = 0;
            reportMacDemandSync();
        }
    }
    // 1. Report MAC throughput
    //reportMacTput();
#ifdef PC_TEST
    g_ut_periodic_timer_hdl_tx += 1;
#endif

    amEntityReTxTick();

    amEntitySyncLostTick();
#ifndef PC_TEST
    static u32 printTickerTx = 0;
    static BOOL validStartTx = FALSE;
    if(printTickerTx % 100 == 0){
        if (validStartTx){
            //pl_log(WARN, "MacTxDataTput, MAC2L1: UmTot-%lu, AmTot-%lu, AmNew-%lu AmRe-%lu", 
            //        (g_TotTxByteUm << 3), (g_TotTxByteAmTot<<3), (g_TotTxByteAm<<3), (g_TotTxByteAmTot - g_TotTxByteAm)<<3);
            g_TotTxByteUm = 0;
            g_TotTxByteAm = 0;
            g_TotTxByteAmTot = 0;

            pl_log(WARN, "MacTxDataTput um: app2Mac-%lu  umTot-%lu ", 
                    g_txMacSduStatistics.totalSduTput[0].rxAppSduLen << 3, g_txMacSduStatistics.totalSduTput[0].txL1cSduLen << 3);

            pl_log(WARN, "MacTxDataTput am: app2Mac-%lu  amTot-%lu amNew-%lu amRe-%lu", 
                    g_txMacSduStatistics.totalSduTput[1].rxAppSduLen << 3, g_txMacSduStatistics.totalSduTput[1].txL1cSduLen << 3,
                    g_txMacSduStatistics.totalSduTput[1].txL1cAmNewSduLen << 3, g_txMacSduStatistics.totalSduTput[1].txL1cAmReSduLen << 3);

            memset(&g_txMacSduStatistics.totalSduTput, 0, sizeof(sduTput_t) * 2);

        }else{
            validStartTx = TRUE;
        }
    }
    printTickerTx++;
#endif
    nbrNodeOfflineCheck();

    txMacSduCntDbg();
#ifdef DYN_SF_SCHDL
	mon_res_schedule();
#endif 
    return;
}


/*
void stub_init_harq_buffer()
{
    Harq_tx_table *harqlist = &g_harqinfo[3];//target node 3
    harqlist->harq_tx_info[31].tx_num = 0;
    harqlist->harq_tx_info[31].payload_size = 128;
    harqlist->harq_tx_info[31].state = 0;
    harqlist->harq_tx_info[31].dataBuffer =  (unsigned char*)malloc(harqlist->harq_tx_info[31].payload_size);
}*/

#if 0
#define  MAC_UM_FOR_IN      (MAC_UM_PENDING_LIST_LEN - 32*10)
u16 get_um_free_buffer_num(u8 targetNodeId, u8 userId)
{
    u8 idx = targetNodeId - 1;
    u16 freeNum = 0;
    //if(g_txUmPendingList[idx].currLen < MAC_UM_PENDING_LIST_LEN)
    if(g_txUmPendingList[idx].currLen < MAC_UM_FOR_IN)
    {
        freeNum = MAC_UM_FOR_IN - g_txUmPendingList[idx].currLen;
    }
    return freeNum;
    
}

#define  MAC_AM_FOR_IN      (MAC_AM_PENDING_LIST_LEN - 32*10)
u16 get_am_free_buffer_num(u8 targetNodeId, u8 userId)
{
    u8 idx = targetNodeId - 1;
    u16 freeNum = 0;    
    
    //if(g_txAmPendingList[idx].currLen < MAC_AM_PENDING_LIST_LEN)
    if(g_txAmPendingList[idx].currLen < MAC_AM_FOR_IN)
    {
        freeNum = MAC_AM_FOR_IN - g_txAmPendingList[idx].currLen;
    }
    return freeNum; 
}
#else
int addNewSduDataToSduPendingList(u8 dstNodeId, SDU_TYPE_E sduType, u8 dataType, u8 sduDataPriority, u16 length, u8* pSDU)
{
    rxRingBuffer_t      *pRxPendingList = NULL;
    tDataSduInfo        newSduInfo = {0};
    u8 nextHopNodeId = getNextHopNodeId(dstNodeId);
    u8 myNodeId = get_own_node_id();    
    u32 nextHopNodeIdX = 0;
    u32 sduCntDbgIdx = 0;
    
    if(0 == nextHopNodeId)
    {
        plLog(INF, "[%s:%d] oneHopMap:%lx; connectMap[%d]:%lx; initTargetNodeId:%d; nextHopNodeId:%d \n",
                   __func__, __LINE__, get_neighbour_list()->nListFor1HopMap, myNodeId, 
                   get_topology()->connectMap[myNodeId - 1], dstNodeId, nextHopNodeId);
        return -1;
    }

    if((dataType == DATA_TYPE_ICMP) &&
       (sduType == SDU_TYPE_UM_DATA) &&
       (nextHopNodeId == dstNodeId) &&
       (length > 0) && (length <= NW_URGENT_DATA_MAX_LEN))
    {
        if(txMacQueueUrgentData(dstNodeId, RLC_UM_MODE, sduDataPriority,
                                length, pSDU, 0, 0, 0) == 0)
        {
            osalBlockPutApi((void*)pSDU, __func__, __LINE__);
            return 0;
        }
    }

#ifdef WIN32
    nextHopNodeIdX = getNodeIdx(nextHopNodeId);
#else
    nextHopNodeIdX = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

    if(SDU_TYPE_UM_DATA == sduType)
    {
        pRxPendingList = &g_rxUmPendingList[nextHopNodeIdX][sduDataPriority];
        sduCntDbgIdx = 0;
    }
    else if(SDU_TYPE_AM_DATA == sduType)
    {
        pRxPendingList = &g_rxAmPendingList[nextHopNodeIdX][sduDataPriority];
        sduCntDbgIdx = 1;
    }
    else
    {
        plLog(ERR, "tx sdu err (dstNodeId %d sduType %d sduPriority %d)", dstNodeId, sduType, sduDataPriority);    
        return -1;
    }

    if (rx_ring_buffer_isFull(pRxPendingList))
    {
        plLog(DBG, "tx sdu ring buff (dstNodeId %d sduType %d sduPriority %d head %d tail %d ) is full", 
            dstNodeId, sduType, sduDataPriority, pRxPendingList->head, pRxPendingList->tail); 
#ifdef  DYN_SF_SCHDL
					extern void updateMacTput(u16 payloadLen, u8 nextHopId, u8 sduPrioLevel);
					plLog(INF,"CHECK: drop44 %d id %d\n",length,dstNodeId);
					/* dropped SDU must not become a permanent NW demand */				                              
#endif	            
        return -1;
    }

    memset(&newSduInfo, 0, sizeof(tDataSduInfo));

#ifdef PC_TEST
    newSduInfo.macIdOptFlag = 1;
#else
    newSduInfo.macIdOptFlag = 0;
#endif
    newSduInfo.initDestID = dstNodeId;
    newSduInfo.initSrcID = get_own_node_id();
    newSduInfo.priority = sduDataPriority;
    newSduInfo.pucPayload = pSDU;
    newSduInfo.payloadLen = length;
    newSduInfo.dataType = dataType;
    

#if TX_MAC_DEBUG
    plLog(INF, "new sdu dstNodeId %d nextHopNodeId %d %d sduType %d sduPriority %d ", 
        dstNodeId, nextHopNodeId, nextHopNodeIdX, sduType, sduDataPriority);
#endif
    if(0 != push_elem_to_rx_ring_buffer(pRxPendingList, &newSduInfo))
    {
        return -1;
    }
    
    updateMacTput(length, nextHopNodeId, sduDataPriority);
	plLog(INF,"CHECK: new sdu %d %d %d\n",length,nextHopNodeId,sduDataPriority);    
    debug_dma_init_tx();    

    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxNewSduCnt++;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxNewSduLen += length;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxPriSduCnt[sduDataPriority]++;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxPriSduLen[sduDataPriority] += length;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxSduDataTypeCnt[dataType]++;

    g_txMacSduStatistics.totalSduTput[sduCntDbgIdx].rxAppSduLen += length;
        
    return 0;
}


int addRelaySduDataToSduaPendingList(SDU_TYPE_E sduType, PDU_HEAD_S *pPduHead, U16 usSdulen, U8* pucPayload)
{
    rxRingBuffer_t      *pRxPendingList = NULL;
    tDataSduInfo        relaySduInfo = {0};
    u32 relayDataPriority =  DATA_PRIORITY_RELAY_LEVEL_0;
    u32 nextNodeId = 0;
    u32 nextNodeIdx = 0;
    u8  myNodeId = get_own_node_id();
    u32 sduCntDbgIdx = 0;
    
    if(NULL == pPduHead || NULL == pucPayload || !usSdulen)
    {
        return -1;
    }

    nextNodeId = getNextHopNodeId(pPduHead->ucTarNodeId);
    if(0 == nextNodeId)
    {
        plLog(INF, "[%s:%d] oneHopMap:%lx; connectMap[%d]:%lx; initTargetNodeId:%d; nextHopNodeId:%d \n",
                   __func__, __LINE__, get_neighbour_list()->nListFor1HopMap, myNodeId, 
                   get_topology()->connectMap[myNodeId - 1], pPduHead->ucTarNodeId, nextNodeId);
        return -1;
    }

#ifdef WIN32
    nextNodeIdx = getNodeIdx(nextNodeId);
#else
    nextNodeIdx = getNodeIdx(nextNodeId, __func__, __LINE__);
#endif

    relayDataPriority += pPduHead->ucPriority;

    if(sduType == SDU_TYPE_UM_DATA)
    {
        pRxPendingList = &g_rxUmPendingList[nextNodeIdx][relayDataPriority];
        sduCntDbgIdx = 0;
    }
    else if(sduType == SDU_TYPE_AM_DATA)
    {
        pRxPendingList = &g_rxAmPendingList[nextNodeIdx][relayDataPriority];
        sduCntDbgIdx = 1;
    }
    else
    {
        plLog(ERR, "tx relay sdu err (dstNodeId %d sduType %d sduPriority %d )", pPduHead->ucTarNodeId, sduType, relayDataPriority);    
        return -1;
    }
    
    if (rx_ring_buffer_isFull(pRxPendingList))
    {
        plLog(INF, "relay sduData isfull : headidx %d tailidx %d nextNodeId %d %d, relayDataPriority %d, drop sdu: isid %d idid %d isdn %d sn %d, len %d",
            pRxPendingList->head, pRxPendingList->tail, nextNodeId, nextNodeIdx, relayDataPriority,
            pPduHead->ucSourceNodeId, pPduHead->ucTarNodeId, pPduHead->usOrgSN, pPduHead->usPduSN, usSdulen);            
#ifdef  DYN_SF_SCHDL	
		extern void updateMacTput(u16 payloadLen, u8 nextHopId, u8 sduPrioLevel);
		/* dropped relay SDU must not become a permanent NW demand */
		plLog(INF,"CHECK: relay  drop 55 %d id %d \n",usSdulen,nextNodeId);
#endif		
        return -1;
    }
   
    memset(&relaySduInfo, 0, sizeof(tDataSduInfo));

    relaySduInfo.initSrcID = pPduHead->ucSourceNodeId;    
    relaySduInfo.initDestID = pPduHead->ucTarNodeId;
    relaySduInfo.initSendSduSN = pPduHead->usOrgSN;
    relaySduInfo.sduSendSN = pPduHead->usPduSN;
    relaySduInfo.routeHopMax = pPduHead->ucRouteHopMax;
    relaySduInfo.routeHopRemains = pPduHead->ucRouteHopRemains;
    relaySduInfo.sduFragTag = pPduHead->ucSduFragTag;
    relaySduInfo.macIdOptFlag = pPduHead->ucMacOpt;
    relaySduInfo.priority = pPduHead->ucPriority;
    relaySduInfo.cipherFlag = pPduHead->ucCipherFlag;
    relaySduInfo.cipherInfo = pPduHead->ucCipherInfo;
    relaySduInfo.payloadLen = usSdulen;
    relaySduInfo.pucPayload = pucPayload;
    
    if(relaySduInfo.macIdOptFlag == 1)
    {
        memcpy(relaySduInfo.initSrcNodeMacAddr,  pPduHead->aucSrcNodeMacAddr ,MAC_ADDRESS_LENGTH);
        memcpy(relaySduInfo.initDestNodeMacAddr, pPduHead->aucDestNodeMacAddr,MAC_ADDRESS_LENGTH);
    }

    if(0 != push_elem_to_rx_ring_buffer(pRxPendingList, &relaySduInfo))
    {
        plLog(ERR, "push relay sduData error: ", relayDataPriority);        
        return -1;
    }
    
    updateMacTput(usSdulen, nextNodeId, relayDataPriority);
	plLog(INF,"CHECK: relay %d %d \n",usSdulen,relayDataPriority);

    debug_dma_init_tx();    

    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxRelaySduCnt++;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxRelaySduLen += usSdulen;

    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxPriSduCnt[relayDataPriority]++;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxPriSduLen[relayDataPriority] += usSdulen;

    g_txMacSduStatistics.totalSduTput[sduCntDbgIdx].rxAppSduLen += usSdulen;
    
    return 0;
}


int addEncrySduDataToSduPendingList(u8 dstNodeId, SDU_TYPE_E sduType, u8 sduDataPriority, tDataSduInfo *newSduInfo)
{
    rxRingBuffer_t      *pRxPendingList = NULL;
    u8 myNodeId = get_own_node_id();    
    u32 nextHopNodeIdX = 0;
    u32 sduCntDbgIdx = 0;
    


#ifdef WIN32
    u8 nextHopNodeId = dstNodeId;
    nextHopNodeIdX = getNodeIdx(nextHopNodeId);
#else
    u8 nextHopNodeId = getNextHopNodeId(dstNodeId);
    nextHopNodeIdX = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif
    if(0 == nextHopNodeId)
    {
        plLog(INF, "[%s:%d] oneHopMap:%lx; connectMap[%d]:%lx; initTargetNodeId:%d; nextHopNodeId:%d \n",
                   __func__, __LINE__, get_neighbour_list()->nListFor1HopMap, myNodeId, 
                   get_topology()->connectMap[myNodeId - 1], dstNodeId, nextHopNodeId);     
        return -1;
    }


    if((newSduInfo != TX_NULL) &&
       (newSduInfo->dataType == DATA_TYPE_ICMP) &&
       (sduType == SDU_TYPE_UM_DATA) &&
       (nextHopNodeId == dstNodeId) &&
       (newSduInfo->payloadLen > 0) &&
       (newSduInfo->payloadLen <= NW_URGENT_DATA_MAX_LEN))
    {
        if(txMacQueueUrgentData(dstNodeId, RLC_UM_MODE, sduDataPriority,
                                newSduInfo->payloadLen, newSduInfo->pucPayload,
                                1, newSduInfo->cipherInfo, newSduInfo->sduSendSN) == 0)
        {
            osalBlockPutApi((void*)newSduInfo->pucPayload, __func__, __LINE__);
            newSduInfo->pucPayload = TX_NULL;
            return 0;
        }
    }

    if(sduType == SDU_TYPE_UM_DATA)
    {
        pRxPendingList = &g_rxUmPendingList[nextHopNodeIdX][sduDataPriority];
        sduCntDbgIdx = 0;

    }
    else if(sduType == SDU_TYPE_AM_DATA)
    {
        pRxPendingList = &g_rxAmPendingList[nextHopNodeIdX][sduDataPriority];
        sduCntDbgIdx = 1;
    }
    else
    {
        plLog(ERR, "tx cipher sdu err (dstNodeId %d sduType %d sduPriority %d)", dstNodeId, sduType, sduDataPriority);    
        return -1;
    }

    if (rx_ring_buffer_isFull(pRxPendingList))
    {
        plLog(DBG, "tx sdu ring buff (dstNodeId %d sduType %d sduPriority %d head %d tail %d ) is full", 
            dstNodeId, sduType, sduDataPriority, pRxPendingList->head, pRxPendingList->tail);    
#ifdef  DYN_SF_SCHDL	
		extern void updateMacTput(u16 payloadLen, u8 nextHopId, u8 sduPrioLevel);
		/* dropped encrypted SDU must not become a permanent NW demand */
		plLog(INF,"CHECK: encry drop 66 %d  id %d \n",newSduInfo->payloadLen,nextHopNodeId);		
#endif
        return -1;
    }

    if(0 != push_elem_to_rx_ring_buffer(pRxPendingList, newSduInfo))
    {
        return -1;
    }
    
#if TX_MAC_DEBUG
    plLog(INF,"add new sduData to RingBuffer: initSrcID %d initDestID %d sduType %d sduPriority %d tail %d sduLen %d",
                newSduInfo->initSrcID, newSduInfo->initDestID, sduType, sduDataPriority, pRxPendingList->tail, newSduInfo->payloadLen);
#endif
    
    updateMacTput(newSduInfo->payloadLen, nextHopNodeId, sduDataPriority);
    plLog(INF,"CHECK: encry  %d %d \n",newSduInfo->payloadLen,sduDataPriority);
    debug_dma_init_tx();    

    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxCipherSduCnt++;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxCipherSduLen += newSduInfo->payloadLen;

    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxPriSduCnt[sduDataPriority]++;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxPriSduLen[sduDataPriority] += newSduInfo->payloadLen;
    g_txMacSduStatistics.sduStaticsCnt[sduCntDbgIdx].rxSduDataTypeCnt[newSduInfo->dataType]++;

    g_txMacSduStatistics.totalSduTput[sduCntDbgIdx].rxAppSduLen += newSduInfo->payloadLen;

    return 0;
}

#endif

void whiteBoxTestInitMac(void)
{
    u16 j = 0;
    u16 k = 0;
    
    for (k=0;k<NODE_CAPACITY;k++)
    {
        for(j = 0; j < DATA_PRIORITY_LEVEL_MAX; j++)
        {
            rlsPayloadInRxRingBuffer(SDU_TYPE_AM_DATA, &g_rxAmPendingList[k][j]);
            rlsPayloadInRxRingBuffer(SDU_TYPE_UM_DATA, &g_rxUmPendingList[k][j]);
        }
    }

    memset(&g_rxAmPendingListBuffers, 0, sizeof(g_rxAmPendingListBuffers));
    memset(&g_rxUmPendingListBuffers, 0, sizeof(g_rxUmPendingListBuffers));
    
    for (k=0;k<NODE_CAPACITY;k++)
    {
        for(j = 0; j < APP_DATA_PRIORITY_LEVEL_MAX; j++)
        {
            rx_ring_buffer_init(&g_rxAmPendingList[k][j], MAC_AM_PENDING_LIST_LEN, &g_rxAmPendingListBuffers[k][j][0]);
            rx_ring_buffer_init(&g_rxUmPendingList[k][j], MAC_UM_PENDING_LIST_LEN, &g_rxUmPendingListBuffers[k][j][0]);  

            u8 relayIdx = j + APP_DATA_PRIORITY_LEVEL_MAX;
            rx_ring_buffer_init(&g_rxAmPendingList[k][relayIdx], MAC_AM_RELAY_PENDING_LIST_LEN, &g_rxAmRelayPendingListBuffers[k][j][0]);
            rx_ring_buffer_init(&g_rxUmPendingList[k][relayIdx], MAC_UM_RELAY_PENDING_LIST_LEN, &g_rxUmRelayPendingListBuffers[k][j][0]);

        }
    }
    
    plLog(INF,"whiteBoxTestInitMac");

    osaMemBlockPoolStatsDebug(1);

    return;
}

  _NO_INSTRUMENT_  
void txMacTaskEntry(ul32 taskInPara)
{
    THREAD_STATS_INIT;
    u32 status;
    msg_head_struct_t msg = { 0 };
    //u32 txMacCnt = 0;
    //u32 eventInFact = 0;
    initTxMacRlc();
    unsigned int ttc_before = 0;
    unsigned int ttc_after = 0;
    unsigned int delta_ttc = 0;
#ifdef DYN_SF_SCHDL
	res_req_process_init();
#endif
    /* txMactask */
    while (1)
    {
        /* Print results.  */
        //txMacCnt++;
        //if(txMacCnt%30==0)
        //{
           // plLog(INF, "TxMac task: %d \n",txMacCnt);
        //}
		extern BOOL g_TxMacTaskOn;
		g_TxMacTaskOn = TRUE;

        status = osalQueuePend(&txMacQ, &msg);
        THREAD_STATS_ENTER(taskInPara-1);
        //plLog(INF,"Task %d: eveFlag status:= %d \n", taskInPara, status);
        if (status == TX_SUCCESS)
        {
            if (msg.dstId == taskInPara)
            {
                if(msg.msgId != MAC_PERIODIC_TIMER_ID)
                {
                    //plLog(INF, "msgID = %x is received! \n", msg.msgId);
                }
                switch (msg.msgId)
                {
                    case APP_TX_DATA_SDU_SEND_REQ:
                    {
                        #ifdef SIMU_EXAMPLE_ENABLE
                        appToTxDataInfo_t *pAppToTxDataInfo_t = (appToTxDataInfo_t *)msg.msgBody;

                        tData_Unit *pDataUnit = pAppToTxDataInfo_t->pSduData;
                        u8 *pdata = pAppToTxDataInfo_t->pSduData;
                        #endif
                        //add
                    }break;
                    case L1C_TX_SF_TX_IND://handle at n-4
                    {
#ifndef PC_TEST
#ifdef TX_MAC_SYS_DBG
                        txMacSysDbgSfTxInd((L1C_TX_SF_TX_IND_MSG_S*)msg.msgBody);
#endif
#endif
                        ttc_before = TTC_getCounterValue();                                     

                        /* debug for dynamic filling sdu*/
                        /*
                        if(DATA_SUBFRAME == ((L1C_TX_SF_TX_IND_MSG_S*)msg.msgBody)->pschDataType){
                            hal_usleep(750);
                        }
                        */
                        subframe_tx_indication_hdl((L1C_TX_SF_TX_IND_MSG_S*)msg.msgBody);
#ifndef DYN_SF_SCHDL						
                        if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR) || (default_nw_type == NW_MESH_D2D))
						{
							if((get_own_node_id() == 1) && (default_nw_type == NW_STAR))
	                        {
							    reportMacTput();    
	                        }
                    	}
						else
						{
                            reportMacTput(); 
						}
#else
#ifdef ESCALATE_PRI_RANK
						if(DATA_SUBFRAME == ((L1C_TX_SF_TX_IND_MSG_S*)msg.msgBody)->pschDataType)  // to record data frame
     						res_ctl.last_recv_data_sf_time = osalTimeGet();
#endif						

#endif						
                        ttc_after = TTC_getCounterValue();
                        delta_ttc = 0;
                        
                        if(ttc_after >= ttc_before)
                        {
                            delta_ttc = ttc_after - ttc_before;
                        }
                        else
                        {
                            delta_ttc = 0xFFFFFFFF - ttc_before + ttc_after;
                        }

                        plLog(TRC, "deltaTtc_of_L1C_TX_SF_TX_IND_is:%u\n ",  delta_ttc);
                    }break;
                    // mac_arq_feedback_msg_hdl(RX_TX_ARQ_FEEDBACK_MSG_S* msg)
                    case RX_TX_ARQ_FEEDBACK_MSG:
                        mac_arq_feedback_msg_hdl((RX_TX_ARQ_FEEDBACK_MSG_S*)msg.msgBody);
                        break;
                    case MAC_PERIODIC_TIMER_ID:
                        // periodic timer for TX 10ms message.
                        tx_mac_periodic_timer_hdl();
                        break;
                    case MAC_TX_DMA_FIN_EVENT:
                        mac_tx_dma_finish_hdl(msg.srcId);
                        break;
                    case L1C_TXMAC_TTI_IND:
#ifndef DYN_SF_SCHDL						
						if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR) || (default_nw_type == NW_MESH_D2D))
						{
				
                            if((get_own_node_id() == 1) && (default_nw_type == NW_STAR))
                            {
                                reportMacTput();
                            }
				

						}
						else
						{
                            reportMacTput();
						}
#endif						
                        break;
                    case MAC_TX_ARQ_RPT_UPDATE_EVENT:
                        plLog(INF,"CHECK:MAC_TX_ARQ_RPT_UPDATE_EVENT,nextHopId is: %d", msg.srcId);
                        updateMacTputArqRpt(MAX_ARQ_PAYLOAD_SIZE, (u8)msg.srcId, 1);
                        break;
                    case APP_TX_WHITE_BOX_RESET_MAC:
                        whiteBoxTestInitMac();
                        break;
#ifdef DYN_SF_SCHDL					
					case L1C_MAC_RETX_PDU_DEMAND:
						harq_retx_pdu_req_hdl((L1C_MAC_RETX_PDU_DEMAND_MSG_S *)msg.msgBody);
						break;
#endif                    
                    default:
                        break;
                }
                /*Receiver needs to free the msgBody block into block pool.  */
                if (msg.msgBody)
                {
                    status = osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
#if TX_MAC_DEBUG_VERBOSE
                    if(TX_SUCCESS == status)
                    {
                        //plLog(INF, "Free msgBody status");
                        msg.msgBody = TX_NULL;
                    }
                    else
                    {
                        plLog(ERR, "Free msgBody status:%u", status);
                    }
#else
                    //TXMAC_ASSERT(TX_SUCCESS == status);
                    if(TX_SUCCESS != status)
                    {
                        plLog(ERR, "Free msgBody status:%u", status);
                    }
                    msg.msgBody = TX_NULL;
#endif
                }

            }
            else
            {
                plLog(ERR, "Destination Id error! Discards this msg! \n");
            }
        }
        THREAD_STATS_EXIT(taskInPara-1);
        /* Sleep for 5 ticks.  */
       // osalTaskSleep(5);
    }

}

u32 calcTxMacSduCnt()
{
    u32 sduCnt = 0;
    int i = 0;
    int j = 0;

    for(i = 0; i < NODE_CAPACITY; i++)
    {
        for(j = 0; j < DATA_PRIORITY_LEVEL_MAX; j++)
        {
            sduCnt += rx_ring_buffer_count(&g_rxUmPendingList[i][j]);
            sduCnt += rx_ring_buffer_count(&g_rxAmPendingList[i][j]);
        }
        
        sduCnt += g_txAmPendingList[i].currLen;
        sduCnt += g_txUmPendingList[i].currLen;        
    }

    plLog(INF, "calcTxMacSduCnt occupySduCnt %d\n", sduCnt);

    return sduCnt;
    
}

#ifdef  DYN_SF_SCHDL
static u16 sfs_num_p0[NODE_CAPACITY] = {0};
static u16 sfs_num_p1[NODE_CAPACITY] = {0};
static u16 sfs_num_p2[NODE_CAPACITY] = {0};
static u8  prio[NODE_CAPACITY] = {0};

static u16 cached_sfs_num_p0[NODE_CAPACITY] = {0};
static u16 cached_sfs_num_p1[NODE_CAPACITY] = {0};
static u16 cached_sfs_num_p2[NODE_CAPACITY] = {0};
static u8  cached_prio[NODE_CAPACITY] = {0};

static u32 sfs_num_p0_total = 0;
static u32 sfs_num_p1_total = 0;
static u32 sfs_num_p2_total = 0;
static u32 sfs_num = 0;
static u8 p0_exist = 0;
static u8 p1_exist = 0;
static u8 p2_exist = 0;
static u32 cached_sfs_num_p0_total = 0;
static u32 cached_sfs_num_p1_total = 0;
static u32 cached_sfs_num_p2_total = 0;
static u32 cached_sfs_num = 0;
static u8 cached_p0_exist = 0;
static u8 cached_p1_exist = 0;
static u8 cached_p2_exist = 0;


static u8 node_num = 0;
static u32 node_map=0;
static u8 cached_node_num = 0;
static u32 cached_node_map =0;

#define UNUSE_FRAME (32)
static U8 slave_last_sche_frame = UNUSE_FRAME; //to record the last sche frame in which the resource request sent

#define UPPER_RES_START_FRAME  (13)       //MASTER SIDE:to define data frame allocation started in upper half super frame
#define LATTER_RES_START_FRAME  (29)     // MASTER SIDE:to define data frame alltocion started in latter half super frame

#define UPPER_SUPERFRAME_STARTED   (31)
#define UPPER_SUPERFRAME_END       (14)

#define LATTER_SUPERFRAME_STARTED  (15)
#define LATTER_SUPERFRAME_END      (30)
#define MON_RES_REQ_PERIOD (32)    //a super frame time, in unit of 10ms

#define MAX_PRIO_RANK (3)

#define IS_IN_UPPER_SUPER_FRAME(FRAME) (((FRAME)<=UPPER_SUPERFRAME_END) || ((FRAME)==UPPER_SUPERFRAME_STARTED))
#define IS_IN_LATTER_SUPER_FRAME(FRAME) (((FRAME)>=LATTER_SUPERFRAME_STARTED) && ((FRAME)<=LATTER_SUPERFRAME_END))
#define EVAL_OK  (0)
#define EVAL_NO_TBSIZE (-1)

static res_mon_ctl_t res_ctl;

extern u16 get_l1c_superframe(void);
extern u16 get_l1c_sfn(void);


/**
  ****************************************************************************************
  * @brief initialize the resource request process, initialize values 
  *        
  * @param  void
  *
  * @return void
  * 
  * @note   called in TX_MAC_TASK initializtion
  ****************************************************************************************
  */
void res_req_process_init(void)
{
	memset(&res_ctl,0,sizeof(res_mon_ctl_t));
	
}

/**
  ****************************************************************************************
  * @brief evaluate a rough requiremnt of sub_frame numbers to send data collected in  half 
  *        superframe of a target node.
  * @param[in]  index  of buffer (nodeid -1)
  *
  * @return -1: TBsize get wrong .
  *          0: calculation sub_frams number  OK.
  * 
  * @note   called in eval_sfs_in total
  ****************************************************************************************
  */
s8  eval_sfs_for_target(u8 target_idx)
{
	u64 index = sg_macCurrentTput.tail;
	tPutStatistic_t  *pReportTput = NULL;
 	pReportTput =  &sg_macCurrentTput.increaseTput[index];
	u32 total_data[3] = {0};
	u16 sfs_num_of_target = 0;
	u8 m = 0;
	u8 eval_mac_head_len = 0;
	//for a target calc its mac head;
    eval_mac_head_len = GET_MAC_HEADER_SDU_LEN(0,(cipherMode > 0 ? 1 : 0),0);
	for(m=0;m<DATA_PRIORITY_LEVEL_MAX;m++)
	{
		if(m==DATA_PRIORITY_LEVEL_0)
		{
			total_data[0] = pReportTput->arqRptBytes[target_idx]
			         +pReportTput->newTxBytes[target_idx][m]
			         +pReportTput->newTxSduNum[target_idx][m] * eval_mac_head_len  //add possible MAC head len
			         +pReportTput->arqRptSduNum[target_idx]*eval_mac_head_len;
			if(total_data[0]>0)
			{
				prio[target_idx] = 1;
				if(p0_exist == 0)
				{
					p0_exist = 1;
				}
				pReportTput->arqRptBytes[target_idx] = 0;
				pReportTput->newTxBytes[target_idx][m] = 0;
				pReportTput->newTxSduNum[target_idx][m] = 0;
				pReportTput->arqRptSduNum[target_idx] = 0;
			}
		}
		else if (m==DATA_PRIORITY_LEVEL_1)
		{
			total_data[1] = pReportTput->newTxBytes[target_idx][m]
			         +pReportTput->reTxBytes[target_idx]
			         +pReportTput->newTxSduNum[target_idx][m]*eval_mac_head_len
					 +pReportTput->reTxSduNum[target_idx] * eval_mac_head_len;
			if(total_data[1]>0)
			{
				prio[target_idx] |=2;
				if(p1_exist == 0)
				{
					p1_exist = 2;
				}
				pReportTput->newTxBytes[target_idx][m] = 0;
				pReportTput->reTxBytes[target_idx] = 0;
				pReportTput->reTxSduNum[target_idx] = 0;
				pReportTput->newTxSduNum[target_idx][m] = 0;
			}
		}
		else   // take relay package as the priority DATA_PRIORITY_LEVEL_2
		{
		    if(m<DATA_PRIORITY_LEVEL_MAX)
		    {
				total_data[2] += pReportTput->newTxBytes[target_idx][m]
								+ pReportTput->newTxSduNum[target_idx][m] * eval_mac_head_len;
				if (total_data[2]>0)
		        {
		        	prio[target_idx] |=4;
					if(p2_exist==0)
					{
						p2_exist = 4;
					}
					pReportTput->newTxBytes[target_idx][m] = 0;
					pReportTput->newTxSduNum[target_idx][m] = 0;					
				}
		    }
		}
	}
	extern u8 getMaxMcsSnr(u8 isDataSf, u8 targetNodeId);
	extern u32 mac_calc_maxTB_size(u8,u8);
	u8 mcs = getMaxMcsSnr(true, target_idx+1);
	u32 tbsize = 0;
	if(res_ctl.last_used_tbsize == 0)
	{
    	tbsize =mac_calc_maxTB_size(6,mcs);  //PHY_SF_TYPE_7  get a rough calculation
	}
	else
	{
		tbsize = res_ctl.last_used_tbsize;   //use history recorded value as a reference to calc sfs.
	}
	if(tbsize == 0)
	{
		return EVAL_NO_TBSIZE;
	}
	u32 total_data_temp = (total_data[0]+total_data[1]+total_data[2]);
	while(total_data_temp >= tbsize)
	{
		sfs_num_of_target++;
		total_data_temp -= tbsize;
	}
	if(total_data_temp >0)
		sfs_num_of_target++;
	sfs_num += sfs_num_of_target;
	for(m =0;m<3;m++)
	{
		sfs_num_of_target = 0;
		total_data_temp = total_data[m];
        if (total_data_temp == 0)
        {
            continue;
        }
	    while(total_data_temp >= tbsize)
	    {
	    	sfs_num_of_target++;
			total_data_temp -=tbsize;
	    }
		if(total_data_temp)
			sfs_num_of_target++;
		switch(m)
		
		{
			case DATA_PRIORITY_LEVEL_0:
				//to calc HARQ sfs, currently HARQ retex package solely occupied whole sfs.
				if(pReportTput->harqnum[target_idx])
				{
					extern l1c_t l1c;
					//according to TM2 , 2 harq retx packages could packed into one sfs
					if(l1c.tm==2)  //.0:TM0(single ante port), 1: TM1(diversity), 2: TM2(spatial multiplexing)
					{
						sfs_num_of_target += (pReportTput->harqnum[target_idx]+1)>>1;	
					}
					else	
					{
						sfs_num_of_target += pReportTput->harqnum[target_idx];		
					}					
					sfs_num += sfs_num_of_target; 
					pReportTput->harqnum[target_idx] = 0;
				}
				sfs_num_p0[target_idx]=sfs_num_of_target;
				sfs_num_p0_total+=sfs_num_of_target;
				break;
			case DATA_PRIORITY_LEVEL_1:
				sfs_num_p1[target_idx]=sfs_num_of_target;
				sfs_num_p1_total+=sfs_num_of_target;
				break;
			case DATA_PRIORITY_LEVEL_2:
				sfs_num_p2[target_idx]=sfs_num_of_target;
				sfs_num_p2_total+=sfs_num_of_target;
				break;	
			default:
				break;
		}
	}
	plLog(INF,"calc for  sfs %d  %d %d %d : %d %d %d  TB size %d \n",target_idx,sfs_num_p0[target_idx],sfs_num_p1[target_idx],
	sfs_num_p2[target_idx],sfs_num_p0_total,sfs_num_p1_total,sfs_num_p2_total,tbsize);
	//update priority 0 blocks due to harq feature
#if 0
	if (pReportTput->harqnum[target_idx] >0)
	{
		extern l1c_t l1c;
		//according to TM2 , 2 harq retx packages could packed into one sfs
		if(l1c.tm==2)  //.0:TM0(single ante port), 1: TM1(diversity), 2: TM2(spatial multiplexing)
		{
			sfs_num_p0[target_idx] += (pReportTput->harqnum[target_idx]+1)>>1;
			sfs_num_p0_total+=sfs_num_p0[target_idx];		
		}
		else
		{
			sfs_num_p0[target_idx]= pReportTput->harqnum[target_idx];
			sfs_num_p0_total+=pReportTput->harqnum[target_idx];			
		}
		pReportTput->harqnum[target_idx] = 0;
	}
#endif
	return EVAL_OK;
}

/**
  ****************************************************************************************
  * @brief evaluate a rough requiremnt of sub_frame numbers to send data collected in half  
  *        superframe for all nodes.
  * @param  void
  *
  * @return void
  *         
  * 
  * @note   it called by both master and slave. master should called in an expected frame, 
  *         slave would call it in beaon sub_fram or control sub_frame
  *         currently this function called in message :L1C_TX_SF_TX_IND, it would take up 
  *         some time to calculate the resource in this timing. If this timing is busy ,
  *         this function should be called in relatively idle timing.
  ****************************************************************************************
  */

void eval_sfs_in_total()
{
	u8 index = sg_macCurrentTput.tail;
	u8 i = 0;
	tPutStatistic_t  *pReportTput = NULL;
	pReportTput =  &sg_macCurrentTput.increaseTput[index];
	p0_exist = 0;
	p1_exist = 0;
	p2_exist = 0;
	sfs_num_p0_total = 0;
	sfs_num_p1_total = 0;
	sfs_num_p2_total = 0;
	node_num=0;
	node_map=0;
	sfs_num= 0;
	for(i=0;i<NODE_CAPACITY;i++)
	{
		sfs_num_p0[i] = 0;
		sfs_num_p1[i] = 0;
		sfs_num_p2[i] = 0;
		prio[i] = 0;
		if(pReportTput->tPutFlag[i])
		{
			node_num++;
			node_map |= 1<<i;
			if(eval_sfs_for_target(i)!=EVAL_OK)
			{
				plLog(INF, "eval MAC TB size failed\n");
			}
			pReportTput->tPutFlag[i] = 0;
		}
	}
	plLog(INF,"eval index %d node_num %d  p0 %d ,p1 %d ,p2 %d, %d %d %d",index,node_num,sfs_num_p0_total,sfs_num_p1_total,sfs_num_p2_total,
	sfs_num_p0[1],sfs_num_p1[1],sfs_num_p2[1]);
}

/*FALSE: NO DATA IN mac TO SEND
  TRUE : MAC has data  to send*/
/**
  ****************************************************************************************
  * @brief  check whether the buffer inside MAC still has data in sending  
  *        
  * @param  void
  *
  * @return   FALSE: NO DATA IN mac TO SEND
  *           TRUE : MAC has data  to send
  *         
  * 
  * @note   a rough calculation for resource would not equal to real calculation,so if 
  *         no data in upper layer comes in , it should still check whether data still
  *         in MAC buffer in sending. need to ask for resource for these data.
  *      
  ****************************************************************************************
  */  
BOOL has_data_in_mac_buff(void)
{
	//first check rx buffeu
	u8 i= 0;
	u8 m= 0;
	u8 prio0=0;
	u8 prio1=0;
	u8 prio2=0;
	u8 left_bit = 0;
    //use node map to decrease the check times.
	for(i=0;i<32;i++)
	{
		if(node_map & (1<<i))
		{
			for(m=0;m<DATA_PRIORITY_LEVEL_MAX;m++)
			{
			    //check AM data buffer, head != tail ,means data still in buffer
				if(g_rxAmPendingList[i][m].head != g_rxAmPendingList[i][m].tail)
				{
					if(m==0)
					{
						prio0++;
					}
					else if(m==1)
					{
						prio1++;
					}
					else
					{
						prio2++;
					}
				 	goto  endl;
			    }
				//check UM data buffer, head != tail ,means data still in buffer
				if(g_rxUmPendingList[i][m].head != g_rxUmPendingList[i][m].tail)
				{
					if(m==0)
					{
						prio0++;
					}
					else if(m==1)
					{
						prio1++;
					}
					else
					{
						prio2++;
					}				
					goto endl;
				}
				//no need to check g_encryUmSduPendingList and g_encryAmSduPendingList
				//it will finally go into buffer g_rxAmPendingList and g_rxUmPendingList

			}
			
			if(sg_txAmManagementInfo.amEntity[i].isEmpty == false)
			{
				plLog(WARN,"am entity left");
				left_bit|=0x01;
				goto endl;
				break;
			}

		
			if(g_ArqRptCtrl.arqRptElem[i].arqRptValid == true)
			{
				plLog(WARN,"arq entity left");
				left_bit|=0x02;
				goto endl;
				break;
			}
		

			if(g_txUmPendingList[i].currLen !=0)
			{
				left_bit|=0x04;
				plLog(WARN,"tx um  left");			
			    goto endl;
				break;
			}


			if(g_txAmPendingList[i].currLen !=0)
			{
				left_bit|=0x08;
			    plLog(WARN,"tx Am  left");	
				goto endl;
				break;
			}
	
	}
	}
	return FALSE;
	endl:
	plLog(WARN,"still data not send in mac buffer prio %d %d %d bit %d\n",prio0,prio1,prio2,left_bit);			
	return TRUE;
}

#ifdef PS_TEST
static u8 test_value =0;
#endif

/**
  ****************************************************************************************
  * @brief  config the minest resource sfs num 
  
  * @param  void
  *
  * @return   void   
  * 
  * @note   if there is still data in mac buffer,but no UPPER data comes,then config minum 
  *         resource sfs.      
  *      
  ****************************************************************************************
  */
static inline void config_min_res(void)
{
	u32 i = 0;
	u8 m = 0;
	cached_sfs_num_p0_total = 1;
	cached_sfs_num_p1_total = 0;
	cached_sfs_num_p2_total = 0;
	cached_p0_exist  = 1;
	cached_p1_exist  = 0;
	cached_p2_exist  = 0;
	cached_sfs_num   = 0;
	for(i=0;i<NODE_CAPACITY;i++)
	{
		if(cached_node_map & (1<<i))
		{

			cached_prio[i] = 1;
			cached_sfs_num_p0[i] = 1;
			cached_sfs_num_p1[i] = 0;
			cached_sfs_num_p2[i] = 0;
			m++;
		}
		if(m==cached_node_num)
		{
			break;
		}
	}	
}

/**
  ****************************************************************************************
  * @brief  if no new data comes or no arq ,harq package produce. it would call this   
  *         function to start to monitor resource requst in this context.
  * @param  void
  *
  * @return   void   
  * 
  * @note   1. it would last 1 superframe to use last resource request parameters avoid of 
  *            possible new data coming ,and sent these new data ASAP.
  *         2. after 1 superframe, if still no new data coming ,then call has_data_in_mac_buff
  *            to check whether data still in sending.
  *         3. master resource request in this function . it would be periodically call in 
  *      
  ****************************************************************************************
  */ 
void mon_res_schedule(void)
{
	if(res_ctl.res_check_start==TRUE)
	{
		plLog(INF,"waiting_ticks %d\n",res_ctl.waiting_ticks);
		if(res_ctl.waiting_ticks-- == 0)
		{
			//has already apply for resource req for 2 times even there is no data sending in upper layer.
			// and now need to stop resource req.
			if(FALSE == has_data_in_mac_buff())
			{
				res_ctl.res_check_start = FALSE;
				res_ctl.start_res_req = FALSE;
				plLog(INF,"no data in mac buff,stop resource request\n");
			}
			else
			{
				res_ctl.waiting_ticks = MON_RES_REQ_PERIOD; //continue ask for resource.
				//config_min_res();
				plLog(INF,"data in mac buff set min resource,continue resource request\n");
			}
		}
	}
	//if master,then check to update resource request to NW.
	if(get_own_node_id() == 1)
	{
	//check the designed slots to send resource rquest to NW
	//in upper superframe ,it occurs at 13th frame, 
	//in latter superframe, it occured at 29th frame
		u16 fram = get_l1c_sfn();
#ifdef PS_TEST
        switch (test_value++%3)
        {
        case 0:
            fram = 13;
            break;
        case 1:
            fram = 15;
            break;
        case 2:
            fram = 29;
            break;
        default:
            break;
        }
#endif 
		if(fram == UPPER_RES_START_FRAME || fram == LATTER_RES_START_FRAME)
		{
			if(!res_ctl.res_req_sent_in_master)
			{
				resource_req_in_master_to_nw();
				res_ctl.res_req_sent_in_master = TRUE;
				plLog(DBG,"MAC ask resource to NW\n");
			}
		}
		else
		{
			res_ctl.res_req_sent_in_master = FALSE;
		}
	
	}
#ifdef ESCALATE_PRI_RANK	
	//check if NW has not schedul the data resource to MAC, then need to ask resource.
	u32 current_ticks = osalTimeGet();
    #define A_LARGER_B_BY_VAL(a,b,diff)  ((a)>(b)? ((a)-(b)>=(diff)) : (b)+(diff)<=(a))
	//maybe slave still has data ,but not assigned resource due to lower priority from master.
	if (A_LARGER_B_BY_VAL(current_ticks,res_ctl.last_recv_data_sf_time,32))  // more than 1 superframe has not get sending resource 
	{
		//check if priority is not consitent between upper layer and MAC.
        if (res_ctl.curr_used_prio != (p0_exist + p1_exist + p2_exist))
        {
            //need to escalate the priority.
            if (p0_exist == 0)
            {
                res_ctl.escalate_prio = TRUE;
                plLog(INF, "MAC escalate prority\n");
            }
		}
		
	}
#endif	
	
}

/**
  ****************************************************************************************
  * @brief  cached last resource request parameters.
  
  * @param  void
  *
  * @return   void   
  * 
  * @note   should cached these parameter to sustain a resource request.
  *      
  ****************************************************************************************
  */
static inline void cache_resoure_req_data(void)
{
	cached_sfs_num_p0_total = sfs_num_p0_total;
	cached_sfs_num_p1_total = sfs_num_p1_total;
	cached_sfs_num_p2_total = sfs_num_p2_total;
	cached_p0_exist = p0_exist;
	cached_p1_exist = p1_exist;
	cached_p2_exist = p2_exist;
	cached_sfs_num  = sfs_num;

}

/**
  ****************************************************************************************
  * @brief  get the cached value to ask new resource reuqest.
  
  * @param  void
  *
  * @return   void   
  * 
  * @note 
  *      
  ****************************************************************************************
  */
static inline void get_cached_resource_req_data(void)
{
	sfs_num_p0_total = cached_sfs_num_p0_total;
	sfs_num_p1_total = cached_sfs_num_p1_total;
	sfs_num_p2_total = cached_sfs_num_p2_total;
	p0_exist = cached_p0_exist;
	p1_exist = cached_p1_exist;
	p2_exist = cached_p2_exist;
	sfs_num  = cached_sfs_num;
	node_num = cached_node_num;

}

/**
  ****************************************************************************************
  * @brief  get the cached value to ask new resource reuqest for master side.
  
  * @param  void
  *
  * @return   void   
  * 
  * @note 
  *      
  ****************************************************************************************
  */
void  get_cached_resource_req_data_in_master(void)
{
	u32 i= 0;
	u8 m = 0;
	node_num = cached_node_num;
	node_map = cached_node_map;
	for(i=0;i<NODE_CAPACITY;i++)
	{
		if(node_map & (1<<i))
		{

			prio[i] = cached_prio[i];
			sfs_num_p0[i] = cached_sfs_num_p0[i];
			sfs_num_p1[i] = cached_sfs_num_p1[i];
			sfs_num_p2[i] = cached_sfs_num_p2[i];
			m++;
		}
		if(m==node_num)
		{
			break;
		}
	}
	plLog(WARN,"get cached SCHEDULE PARAMS ");

}

/**
  ****************************************************************************************
  * @brief  salve side to contruct resource reuest SDU to MASTER
  
  * @param[IN] pMacPduInfo: the mac buffer to hold resource request SDU
  *            pRemaingLen: the remaining unused data space in pMacPduInfo
  *            pFillSts   : the result status of packing SDU 
  * @return   void   
  * 
  * @note   this called in beaon frame or in control frame
  *      
  ****************************************************************************************
  */
void fill_send_RES_REQ_SDU(macPduInfo_t* pMacPduInfo, u32* pRemainingLen, u8* pFillSts)
{
	u32 status = 0;
    u32 capacity = *pRemainingLen;
    u16 msgLen = 0;
    u16 accLen = 0;
	BOOL used_cached = false;
    u8* sts = pFillSts;	
	eval_sfs_in_total();

	//if no data in upper layer at this time,BUT still need to keep requirement of resource 
	//for data still in TX_MAC buffer.
	if((node_num == 0) && (res_ctl.start_res_req == TRUE))
	{
        //use last request resource
        if(!res_ctl.res_check_start)
        {
        	res_ctl.res_check_start = TRUE;
			res_ctl.waiting_ticks = MON_RES_REQ_PERIOD;
        }
        get_cached_resource_req_data();
		used_cached = TRUE;
	}
	else if(node_num == 0) //no need to ask for resource
	{
		plLog(INF,"no need ask for resource\n");	
		return;
	}
	else
	{
	    node_res_calc_opti();
		res_ctl.start_res_req = TRUE;   // MAC in slave side ,that should start res req process.
	}
	u8* ppmsgbody = NULL;
	ctrl_msg_t* ctrl_msg = NULL;
	u8 i =0;
	rank_data_req*ptr= NULL;
 	u8 count = p0_exist+p1_exist+p2_exist;
	u8 m = 0;
	for(i=0;i<3;i++)
	{
	  if(count & (1<<i))
	  	m++;
	}
	//if need to escalte the priority ,then use P0
	//abnormal case: that node has get resource more than 1 superframe time.
#ifdef ESCALATE_PRI_RANK	
	if(res_ctl.escalate_prio && (node_num>0))
	{
		u32 curr_ticks = osalTimeGet();
		if(p0_exist==0)
		{
			sfs_num_p0_total = 1;
			p0_exist = 1;
		}
		res_ctl.escalate_prio = FALSE;
		res_ctl.last_recv_data_sf_time = curr_ticks; //reset control value last_recv_data_sf_time with current value.
		plLog(INF, "escalate slave prio to P0 %d",curr_ticks);
	}	
#endif
	status = osalBlockGetApi((void **)&ppmsgbody, SDU_BLOCK, sizeof(ctrl_msg_t) + sizeof(BANDWIDTH_REQUEST_SDU_S) +m*sizeof(rank_data_req) + 1, 0, __func__,__LINE__);
	if(TX_SUCCESS == status)
	{
		ctrl_msg = (ctrl_msg_t*)ppmsgbody;
		ctrl_msg->msg_type = NW_BANDWIDTH_REQUEST;
		BANDWIDTH_REQUEST_SDU_S* resreq_msg = (BANDWIDTH_REQUEST_SDU_S*)ctrl_msg->msgbody;
		u16 su_frame = get_l1c_superframe();
		u16 frame = get_l1c_sfn();		
		resreq_msg->seq = ((su_frame & 0x07)<<5)|frame;
		resreq_msg->pri_bitmap = p0_exist+p1_exist+p2_exist;
		resreq_msg->req_data_amount = sfs_num>255?255:sfs_num;
		ptr=resreq_msg->data_req;
		plLog(INF,"SLAVE send res_req SDU seq %d total %d map %d  %d %d %d \n",resreq_msg->seq,resreq_msg->req_data_amount,resreq_msg->pri_bitmap,
			sfs_num_p0_total,sfs_num_p1_total,sfs_num_p2_total);
		for(i = 0;i<MAX_PRIO_RANK;i++)
		{
			if(resreq_msg->pri_bitmap & (1<<i))
			{
				switch(i)
				{
				case 0:
					ptr->total_data = sfs_num_p0_total>255?255:sfs_num_p0_total;
					ptr->reTX_times = 0;
					ptr++;
				break;
				case 1:
					ptr->total_data = sfs_num_p1_total>255?255:sfs_num_p1_total;
					ptr->reTX_times = 0;
					ptr++;
				break;
				case 2:
					ptr->total_data = sfs_num_p2_total>255?255:sfs_num_p2_total;
					ptr->reTX_times = 0;
					ptr++;
				break;
				default:
					break;
				}
					
			}
		}
		if(!used_cached)
		{
			cache_resoure_req_data();
		}
	}
	else
	{
        plLog(ERR,"resource req sent to master failed, To get msg buffer fail! \n");		
	}
                // valid
    msgLen = sizeof(ctrl_msg_t) + sizeof(BANDWIDTH_REQUEST_SDU_S) +m*sizeof(rank_data_req);
    if(hasBitsForOneNwSdu((capacity - accLen), pMacPduInfo->sduNum, msgLen)){
        u8 sduIdx = pMacPduInfo->sduNum;

        u8* payload = (u8*)ctrl_msg;

        if((sduIdx < MAC_MAX_SUBHEADER_NUM) && (payload !=(u8*)TX_NULL))
        {
            pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.payLoadLen = msgLen;
            pMacPduInfo->astMacSduInfo[sduIdx].sdu.stNetworkInfo.pPayLoad = payload;

            // TxToDo: need confirm. there is no header, just message, so keep it as 0.
            pMacPduInfo->astMacSduInfo[sduIdx].sduHeaderLength = 0;
            pMacPduInfo->astMacSduInfo[sduIdx].sduLength = msgLen;
            pMacPduInfo->astMacSduInfo[sduIdx].sduType = SDU_TYPE_NETWORK;
            pMacPduInfo->sduNum++;
            accLen += msgLen + MAC_HEADER_SDU_OVERHEAD_LEN - ((pMacPduInfo->sduNum + 1)&0x1);
            *sts = 1;
			
			sg_macCurrentTput.tail = (sg_macCurrentTput.tail +1) % MAX_TPUT_NUM;
        }else{
            *sts = 2;
            plLog(WARN,"fillControlSdu, sduIdx >= MAC_MAX_SUBHEADER_NUM or payload is NULL\n");
        }
    }else{
        // if the message could not fill into the mac pdu, just return and leave it the same as before.
        // no valid flag reset, and no memory deallocation.
        *sts = 2;
        return;
    }	

}

/**
  ****************************************************************************************
  * @brief  master side MAC send message to NW to ask for resource
  
  * @param void
  *
  * @return   void   
  * 
  * @note 
  *      
  ****************************************************************************************
  */

void resource_req_in_master_to_nw()
{
	u32 status = 0;
	u32 i=0,m=0;
	u8* ppmsgbody = NULL;
	BOOL used_cached = false;	
	eval_sfs_in_total();
	if((node_num == 0) && (res_ctl.start_res_req == TRUE))
	{
        //use last request resource
        if(!res_ctl.res_check_start)
        {
        	res_ctl.res_check_start = TRUE;
			res_ctl.waiting_ticks = MON_RES_REQ_PERIOD;
        }
        get_cached_resource_req_data_in_master();
		used_cached = TRUE;
	}
	else if(node_num == 0) //no need to ask for resource
	{
		plLog(INF,"no need ask for resource\n");	
		return;
	}	
    else
    {
    	master_res_calc_opti();
    	res_ctl.start_res_req = TRUE;   //NW in master side should start res req process
    }	
	status = osalBlockGetApi((void **)&ppmsgbody, MSG_BLOCK, sizeof(TX_NW_SF_REQ_MSG_S) , 0, __func__,__LINE__);
	if(status == TX_SUCCESS)
	{
		TX_NW_SF_REQ_MSG_S *req = (TX_NW_SF_REQ_MSG_S*)ppmsgbody;
		req->dstNodeNum = node_num;
		for(i=0;i<NODE_CAPACITY;i++)
		{
		    if(node_map & (1<<i))
		    {
#ifdef ESCALATE_PRI_RANK
				//abnormal case: that master side  has get resource more than 1 superframe time.
				if(res_ctl.escalate_prio && (node_num>0))
				{
					u32 curr_ticks = osalTimeGet();
					if(p0_exist==0)
					{
						prio[i] |=1;
						p0_exist = 1;
					}
					sfs_num_p0[i] =1;
					res_ctl.escalate_prio = FALSE;
					res_ctl.last_recv_data_sf_time = curr_ticks; //reset control value last_recv_data_sf_time with current value.
					plLog(INF, "escalate master  prio to P0 %d",curr_ticks);
				}		
#endif				
				req->sfReqEle[m].dstNodeId = i+1; 
				req->sfReqEle[m].prioMap = prio[i];
				req->sfReqEle[m].reqSfNum[0] = sfs_num_p0[i]>255?255:sfs_num_p0[i];
				req->sfReqEle[m].reqSfNum[1] = sfs_num_p1[i]>255?255: sfs_num_p1[i];
				req->sfReqEle[m].reqSfNum[2] = sfs_num_p2[i]>255?255:sfs_num_p2[i];
				req->sfReqEle[m].retxNum[0] = 0;
				req->sfReqEle[m].retxNum[1] = 0;
				req->sfReqEle[m].retxNum[2] = 0;
				if(used_cached == false)
				{
					cached_prio[i] = prio[i];
					cached_sfs_num_p0[i]= sfs_num_p0[i];
					cached_sfs_num_p1[i]= sfs_num_p1[i];
					cached_sfs_num_p2[i]= sfs_num_p2[i];
				}
				m++;
		    }
			if(m==node_num)
			{
				break;
			}
		}
		if(used_cached == false)
		{
			cached_node_num = node_num;
			cached_node_map = node_map;
		}
		ps_SendMsg(MAC_TX_TASK_ID,TX_NW_SF_REQ, NW_TASK_ID, (u32 *)ppmsgbody, sizeof(TX_NW_SF_REQ_MSG_S));	
		sg_macCurrentTput.tail = (sg_macCurrentTput.tail +1) % MAX_TPUT_NUM;
	}
	else
	{
        plLog(ERR,"resource req failed in master, To get msg buffer fail! \n");		
	}
}


/**
  ****************************************************************************************
  * @brief  MAC in master side should report to NW that has sent the SDU of resource grant
  
  * @param void
  *
  * @return   void   
  * 
  * @note  only used for master side and just report the SDU of resource grant sending .
  *        it should called in controller frame.
  *      
  ****************************************************************************************
  */
void report_txdata_in_master(void)
{
	//only report the controll message ,not for data service.
	u32 status = 0;
	TX_NW_SF_TX_FINISH_MSG_S* msgBody = TX_NULL;
	status = osalBlockGetApi((void **)&msgBody, MSG_BLOCK, sizeof(TX_NW_SF_TX_FINISH_MSG_S) , 0, __func__,__LINE__);
	if(status == TX_SUCCESS)
	{
		TX_NW_SF_TX_FINISH_MSG_S* msg = (TX_NW_SF_TX_FINISH_MSG_S*)msgBody;
		msg->nodeId = tx_info.target_nodeid;
		msg->rf= tx_info.frame;
		msg->sf = tx_info.subframe;
		msg->prioMap= 8; //bit4: controlling message.
		msg->sfNum[3] = 1;

		ps_SendMsg(MAC_TX_TASK_ID,TX_NW_SF_TX_FINISH, NW_TASK_ID, (u32 *)msgBody, sizeof(TX_NW_SF_REQ_MSG_S));		
	}
	else
	{
        plLog(ERR,"data_sent_finish_in_master failed,To get msg buffer fail! \n");		
	}

}

/**
  ****************************************************************************************
  * @brief  check
  
  * @param void
  *
  * @return   void   
  * 
  * @note  currently no used.
  *      
  ****************************************************************************************
  */

BOOL is_sending_res_req_chance(u8 target_frame)
{
	if(slave_last_sche_frame != UNUSE_FRAME)
	{
		if((IS_IN_UPPER_SUPER_FRAME(slave_last_sche_frame) && IS_IN_UPPER_SUPER_FRAME(target_frame))
			|| (IS_IN_LATTER_SUPER_FRAME(slave_last_sche_frame) && IS_IN_LATTER_SUPER_FRAME(target_frame)))
		{
			return FALSE;	
		}
		else
		{
			return TRUE;
		}
	}
	else
	{
		return true;
	}
}

/**
  ****************************************************************************************
  * @brief  to do with HARQ package request
  
  * @param L1C_MAC_RETX_PDU_DEMAND_MSG_S to harq resource request 
  *
  * @return   void   
  * 
  * @note  currently no used.
  *      
  ****************************************************************************************
  */
void harq_retx_pdu_req_hdl(L1C_MAC_RETX_PDU_DEMAND_MSG_S *msgbody)
{
    L1C_MAC_RETX_PDU_DEMAND_MSG_S* ptr = msgbody;
    harqRetxDemand_t *demandPtr0 = &(get_local_node_infos()->harqRetxDemand[0]);
    harqRetxDemand_t *demandPtr = NULL;
    retx_byte_request_t* reqPtr = &(ptr->byteReqPtr[0]);
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap; 
    u8 nodeNum = ptr->nodeNum;  
    u8 nodeId = 0,i = 0;
    u32 status = 0;

    
    if (reqPtr == TX_NULL)
    {
        plLog(ERR, "L1C_MAC_RETX_PDU_DEMAND_MSG_S is NULL! \r\n");
        return;
    }
    
    if ((nodeNum == 0) || (nodeNum > (max_node_cnt-1)))
    {
        status = osalBlockPutApi(reqPtr,__func__,__LINE__);
        if(status != TX_SUCCESS)
        {
            plLog(ERR, "nodenum is error and L1C_MAC_RETX_PDU_DEMAND_MSG_S free fail! \n");
        }
        else
        {
            plLog(ERR, "L1C_MAC_RETX_PDU_DEMAND_MSG_S nodenum is error! \r\n");
        }
        return;
    }

    for(i=0; i<nodeNum; i++)
    {
        nodeId = reqPtr->target_node_id;
        demandPtr = demandPtr0 + (nodeId - 1);
        if ((nodeId == 0) || (nodeId > max_node_cnt) || (!(oneHopMap & (1<<(nodeId-1)))))
        {
            plLog(ERR, "nodeId: %d error, or not is 1 hop node. \r\n",nodeId);
            continue;
            
        }
        else
        {
            demandPtr->pduNum += reqPtr->pduNum;    ///< update the total num
            plLog(INF,"harq retx: nodeId:%d, req pdu num: %d \n",nodeId, reqPtr->pduNum);
 			updateMacTputHARQ(reqPtr->pduNum,reqPtr->target_node_id,DATA_PRIORITY_LEVEL_0);
        }
        
        /*! point to next element of request infos. */
        reqPtr++;       
    }

}

void node_res_calc_opti(void)
{
	if(cached_sfs_num_p0_total>sfs_num_p0_total && sfs_num_p0_total>0)
		sfs_num_p0_total = (cached_sfs_num_p0_total + sfs_num_p0_total)>>1;
	if(cached_sfs_num_p1_total > sfs_num_p1_total && sfs_num_p1_total>0)
		sfs_num_p1_total = (cached_sfs_num_p1_total + sfs_num_p1_total)>>1;
	if(cached_sfs_num_p2_total > sfs_num_p2_total && sfs_num_p2_total >0)
		sfs_num_p2_total = (cached_sfs_num_p2_total + sfs_num_p2_total)>>1;
	plLog(INF,"slave res opti 0 %d :1 %d : 2:%d",sfs_num_p0_total,sfs_num_p1_total,sfs_num_p2_total);	
}
void master_res_calc_opti(void)
{
	u32 i= 0;
	u8 m = 0;
	for(i=0;i<NODE_CAPACITY;i++)
	{
		if(node_map & (1<<i))
		{
			if(cached_sfs_num_p0[i]>sfs_num_p0[i] && sfs_num_p0[i]>0)
				sfs_num_p0[i] = (cached_sfs_num_p0[i] + sfs_num_p0[i])>>1 ;
			if(cached_sfs_num_p1[i]>sfs_num_p1[i] && sfs_num_p1[i]>0)
				sfs_num_p1[i] = (cached_sfs_num_p1[i] + sfs_num_p1[i])>>1 ;
			if(cached_sfs_num_p2[i]>sfs_num_p2[i] && sfs_num_p2[i]>0)
				sfs_num_p2[i] = (cached_sfs_num_p2[i] + sfs_num_p2[i])>>1 ;
			plLog(INF,"master res opti index %d 0 %d :1 %d : 2:%d",i,sfs_num_p0[i],sfs_num_p1[i],sfs_num_p2[i]);
			m++;
		}
		if(m==node_num)
		{
			break;
		}
	} 
}
#endif

