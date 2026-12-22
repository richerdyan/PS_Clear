/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/********************************PROJECT INCLUDES***************************************/
#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "psinterface.h"
#include   "pl_log.h"
#include   "mac_common.h"
#include   "rx_mac_task.h"
#include    "l1_interface.h"
#include    "codec.h"
#include   "sysmem_second.h"
#include   "nw_buffer.h"
#include   "sysmem.h"
#include   "nw_access.h"
#include   "nw_resource_grant.h"
#include   "mac_rlc_common.h"
#include   "tx_mac_data_task.h"
#include   "cipher.h"
#include   "cipher_key.h"




/******************************** GLOBAL ***********************************************/
#define MAC_TEST

#undef THIS_MODULE
#define THIS_MODULE           MODULE_RXMAC


extern s32 g_dmaInitSts;
extern arqRptCtrl_t g_ArqRptCtrl;

dmacContext_t          g_stDmacContext;


// 10ms timer for rlc related tasks
OSAL_TIMER timer10ms_macRlc;

// for pc simulation, 10ms timer setup is 50X larger for better simulation
// for real ARM, 1 is for 10ms.
// gernally, when arm test / full system test is running, periodic timer will be switch on by default.
// otherwise, the switch is off by default and only on by demand, for example:
// 1, ut test that has to involves this timer.
// 2, subsystem level test which is designed for a more larger scope simulation and the periodic timer is a necessary part.

#ifdef PC_TEST
#define TIMER_10MS_MAC_RLC_VAL TIME_TO_TICKS(50)
BOOL g_macRlcPeriodicTimerEn = FALSE;
#else
#define TIMER_10MS_MAC_RLC_VAL TIME_TO_TICKS(RE_ORDER_TIM_INTV)
BOOL g_macRlcPeriodicTimerEn = TRUE;
#endif

#ifdef PC_TEST
extern u16 g_ut_periodic_timer_hdl_rx;
#endif

// move tMac_TB_Info context here, from stack to global area to make larger var use less stack area.
// tMac_TB_Info g_stMacDlTbInfo[2] = {0};  //TODO: need to adapt it, boris

rxMacPduCtrl_t g_rxMacPduCtrlPool[RX_MAC_MAX_DMA_TASK] = {0};
rxMacPduSduHdrsInfo_t g_rxMacPduSduHdrsInfoPool[RX_MAC_MAX_DMA_TASK][MAC_MAX_TB_NUM] = {0};
tMac_TB_Info g_stMacDlTbInfoPool[RX_MAC_MAX_DMA_TASK][MAC_MAX_TB_NUM] = {0};
rxMacPduDMACtrl_t g_rxMacPduDMACtrlPool[RX_MAC_MAX_DMA_TASK] = {0};
Dma_Transfer g_rxMacPduDMAConfigPool[RX_MAC_MAX_DMA_TASK] = {0};
macPduDMADbg_t g_rxMacPduDMADebugPool[RX_MAC_MAX_DMA_TASK] = {0};
macDmaProfile_t g_rxMacDmaProfile = {0};
u32 g_RxDmaAllocErrCnt = 0;
u32 g_RxMacCtrlAllocErrCnt = 0;
u32 g_RxMacCtrlPoolDeMapErrCnt = 0;
extern BOOL g_codecGetFailure;

rxMacTputInfo_t g_rxMacTputInfo = {0};

u32 g_rxDataTbNoErrAccuSz = 0;
u32 g_rxDataSduAccuSz = 0;
u32 g_rxDataSduAccuSzAm = 0;
u32 g_rxDataSduAccuSzAmRe = 0;

extern u8  checkData[MAX_SDU_SIZE];
extern Rlc_Data_Report_Tti_t rlcDataReportMan;
#ifdef PC_TEST
static int Dma_Init(void) { return XST_SUCCESS; }
static int Dma_Instance_Create(u16 ChannelNum, Dma_Transfer_Complete_t Complete, u16* InstId) { *InstId = 0; return XST_SUCCESS; }
static int Dma_Data_Transfer(u16 InstId, Dma_Transfer* Data) { return XST_SUCCESS; }
static unsigned int TTC_getSleepTTCCounterValue(void){return 0;}

#endif
static inline u32 getDataToken(tMac_TB_Info* pMacInfo){
    // hijack mac header infomation bits to construct AM ARQ Token.
    const u32 PROTO_VER_MSK = 0x0000000F;
    const u32 NTYPE_MSK = 0x0000000F;
    const u32 NID_MSK = 0x000000FF;
    const u32 NTYPE_SHFT = 4;
    const u32 NID_SHFT = 8;

    u32 ver = pMacInfo->stMacPduHdrInfo.protoVer & PROTO_VER_MSK;
    u32 nType = (pMacInfo->stMacPduHdrInfo.netType & NTYPE_MSK) << NTYPE_SHFT;
    u32 nId = (pMacInfo->stMacPduHdrInfo.netID & NID_MSK) << NID_SHFT;
    return (nId | nType | ver);
}

static inline void enArqRptGenPeriodical(u8 srcID){
    u8 idx =  nodeIdToIndex(srcID);
    g_ArqRptCtrl.arqRptElem[idx].periodicRpt = TRUE;
    g_ArqRptCtrl.arqRptElem[idx].arqSduRxMarks = g_ArqRptCtrl.arqRptElem[idx].arqRptHeartBeats;
}

static inline void initCodecFailureStatus(){
    g_codecGetFailure = FALSE;
}

static inline void getFailureStatus(BOOL *codecErr)
{
    *codecErr = g_codecGetFailure;
}

#ifndef PC_TEST
static inline void criticalWrite(BOOL *var, BOOL val){
    unsigned int primask;    
    // TX_CRIT_SESSION_ENTER
    asm volatile (" MRS %0,CPSR; CPSID i ": "=r" (primask) );
    *var = val;
    // TX_CRIT_SESSION_LEAVE
    asm volatile (" MSR CPSR_c,%0 "::"r" (primask) );
}
#endif	

void dmacL1cBufferRelease(void* p){
#ifndef PC_TEST
    if (TX_NULL == p)
    {
        plLog(WARN, "dmacL1cBufferRelease, L1C  NULL buffer");
        return;
    }
    u32 status = osalBlockPutAlign((void *)p);
    if(TX_SUCCESS == status){
        plLog(TRC, "Put rxed Pdu buffer: 0x%x", p);
    }else{
        plLog(ERR, "Put rxed Pdu buffer error, status:%u, value: 0x%x", status, p);
    }
    plLog(TRC, "Rx sdu: \n");
#endif	
    return;
}

// refund all applied sdu data memory in dst data.
void rxMacMemoryReleaseAll(rxMacPduDMACtrl_t* pThis){
    u16 i = 0;
    for(i=0; i < pThis->m_pDmaCfg->DstNum; i++){
#if RX_MAC_SYSTEM_MALLOC
        pl_l2_free_dl(pThis->m_pDmaCfg->DstData[i].Addr);
#else
        osalBlockPutApi((void*)(pThis->m_pDmaCfg->DstData[i].Addr), __func__, __LINE__);
#endif
    }
}


u16 calcRxMacPduCtrlInstIdxByTbInfo(tMac_TB_Info* offset){
    tMac_TB_Info* pBase = NULL;
    u16 i = 0;
    for(i = 0; i < RX_MAC_MAX_DMA_TASK; i++){
        pBase = g_stMacDlTbInfoPool[i];
        if((offset - pBase) < MAC_MAX_TB_NUM){ 
            return i;
        }
    }
    return 0xffff;
}

u16 calcRxMacPduTbIdxByTbInfo(tMac_TB_Info* pstMacDlTbInfo, u16 rxMacPduCtrlInstIdx){
    tMac_TB_Info* pBase = g_rxMacPduCtrlPool[rxMacPduCtrlInstIdx].m_rxMacTbInfoEntry;
    return (pstMacDlTbInfo - pBase);
}

u16 calcRxMacPduCtrlInstIdxByDmaCnxt(Dma_Transfer* offset){
    Dma_Transfer* pBase = g_rxMacPduDMAConfigPool;
    u16 i = offset - pBase;
    if (i<RX_MAC_MAX_DMA_TASK){
        return i;
    }
    return 0xffff;
}

void rxMacPduDMACtrlCfgSduDMA(rxMacPduDMACtrl_t* pThis, u8* dst, u8* src, u16 len){
    // fill real dma api data structure.
    pThis->m_pDmaCfg->SrcData[pThis->m_pDmaCfg->SrcNum].Addr = (u32)src;
    pThis->m_pDmaCfg->SrcData[pThis->m_pDmaCfg->SrcNum].Size = len;
    pThis->m_pDmaCfg->DstData[pThis->m_pDmaCfg->DstNum].Addr = (u32)dst;
    pThis->m_pDmaCfg->DstData[pThis->m_pDmaCfg->DstNum].Size = len;
    pThis->m_pDmaCfg->SrcNum++;
    pThis->m_pDmaCfg->DstNum++;
    return;
}
void rxMacPduDMACtrlFinSduDMA(rxMacPduDMACtrl_t* pThis){
	pThis->m_status = e_DMA_CTRL_FIN;
}

u16 rxMacPduDMACtrlNumDMA(rxMacPduDMACtrl_t* pThis){
    return pThis->m_pDmaCfg->SrcNum;
}

int rxMacDmaCbEntry(void* context){
    u32 status = 0;
    rxMacPduCtrl_t* pBase = g_rxMacPduCtrlPool;
    u16 idx = calcRxMacPduCtrlInstIdxByDmaCnxt((Dma_Transfer*)(context));
    if(idx>=RX_MAC_MAX_DMA_TASK){
        // protection: array index out of bounds
        plLog(FATAL, "R-MAC DMA DBG, Calc RxMac Ctrl Idx Error: %u", idx);
        return 1;
    }
    rxMacPduDMACtrl_t* pThisDMA = pBase[idx].m_pRxMacPduDmaCtrl;
    pThisDMA->m_finDma(pThisDMA);
    // release buffer between l1c and mac
    dmacL1cBufferRelease(pBase[idx].dmac_l1c_buffer_p);
    unsigned int callBackTs = TTC_getSleepTTCCounterValue();
    pThisDMA->m_pDmaDbg->callBackTs = callBackTs;
    // post message to rxMac to inform post actions.
    // Low 8-bit used as context.
    u16 srcIdx = 0xFF & idx;
    // High 8-bit used as DMA SRC
    u16 dmaId = ((u16)(MAC_RX_DMA_ID)) << 8;
    // send msg to rxMac, and insert it at the front of the message Q.
    msg_head_struct_t msg = { 0 };
    msg.msgId = MAC_RX_DMA_FIN_EVENT;
    msg.dstId = MAC_RX_TASK_ID;
    msg.srcId = dmaId | srcIdx;
    msg.length = 0;
    msg.msgBody = TX_NULL;
    status = osalQueuePost(&rxMacQ, &msg);
    if (status != TX_SUCCESS){
        plLog(ERR, "R-MAC DMA: MAC_RX_DMA_FIN_EVENT Post Fail: %u", status);
        rxMacMemoryReleaseAll(pThisDMA);
        destructRxMacPduCtrl(pBase + idx);
    }

    // in case there are too many dma delay in rx side, just print log for warning 
    // after idx greater than half of the capacity.
    if(idx >= (RX_MAC_MAX_DMA_TASK>>1))
        plLog(RX_MAC_SYS_DBG_LVL, "RxMacDmaINTR, InstIdx: %u", idx);
    return status;
}

rxMacPduDMACtrl_t* constructRxMacPduDMACtrl(u8 idx){
    if((g_rxMacDmaProfile.initSts != XST_SUCCESS) || (g_rxMacDmaProfile.createSts != XST_SUCCESS)){
        return NULL;
    }
    if (g_rxMacPduDMACtrlPool[idx].m_status == e_DMA_CTRL_INIT){
        g_rxMacPduDMACtrlPool[idx].m_status = e_DMA_CTRL_ALLOC;
        g_rxMacPduDMACtrlPool[idx].m_pDmaCfg = &(g_rxMacPduDMAConfigPool[idx]);
        g_rxMacPduDMACtrlPool[idx].m_pDmaDbg = &(g_rxMacPduDMADebugPool[idx]);
        g_rxMacPduDMACtrlPool[idx].m_pDmaCfg->SrcNum = 0;
        g_rxMacPduDMACtrlPool[idx].m_pDmaCfg->DstNum = 0;
        g_rxMacPduDMACtrlPool[idx].m_cfgDma = rxMacPduDMACtrlCfgSduDMA;
        g_rxMacPduDMACtrlPool[idx].m_finDma = rxMacPduDMACtrlFinSduDMA;
        g_rxMacPduDMACtrlPool[idx].m_lenDma = rxMacPduDMACtrlNumDMA;
		
        return &g_rxMacPduDMACtrlPool[idx];
    }
    g_RxDmaAllocErrCnt++;
    return NULL;
}

void destructRxMacPduDMACtrl(rxMacPduDMACtrl_t* pThis){
    if (!pThis) { return;}
    pThis->m_status = e_DMA_CTRL_INIT;
    pThis->m_pDmaCfg = NULL;
    pThis->m_pDmaDbg = NULL;
    pThis->m_cfgDma = NULL;
    pThis->m_finDma = NULL;
    pThis->m_lenDma = NULL;
    return;
}

rxMacPduCtrl_t* constructRxMacPduCtrl(u8* dmac_l1c_buffer_p){
    u8 i = 0;
    for(i=0; i<RX_MAC_MAX_DMA_TASK; i++){
        if (g_rxMacPduCtrlPool[i].m_status == e_RX_PDU_CTRL_FREE){
            g_rxMacPduCtrlPool[i].m_pRxMacPduDmaCtrl = constructRxMacPduDMACtrl(i); 
            if (g_rxMacPduCtrlPool[i].m_pRxMacPduDmaCtrl == NULL){
                continue;
            }
            g_rxMacPduCtrlPool[i].m_status = e_RX_PDU_CTRL_ALLOC;
            g_rxMacPduCtrlPool[i].tbBitMsk = 0;
            g_rxMacPduCtrlPool[i].m_rxMacTbInfoEntry = g_stMacDlTbInfoPool[i];
            g_rxMacPduCtrlPool[i].m_pRxMacPduSduHdrsInfo = g_rxMacPduSduHdrsInfoPool[i];
            g_rxMacPduCtrlPool[i].dmac_l1c_buffer_p = dmac_l1c_buffer_p;
            return &g_rxMacPduCtrlPool[i];
        }
    }
    g_RxMacCtrlAllocErrCnt++;
    u32 statusPduSts = ( (u32)g_rxMacPduCtrlPool[0].m_status)  \
		| (((u32)g_rxMacPduCtrlPool[1].m_status) << 8)  \
		| (((u32)g_rxMacPduCtrlPool[2].m_status) << 16)  \
		| (((u32)g_rxMacPduCtrlPool[3].m_status) << 24);
    u32 statusDmaSts = ( (u32)g_rxMacPduDMACtrlPool[0].m_status)  \
		| (((u32)g_rxMacPduDMACtrlPool[1].m_status) << 8)  \
		| (((u32)g_rxMacPduDMACtrlPool[2].m_status) << 16)  \
		| (((u32)g_rxMacPduDMACtrlPool[3].m_status) << 24);
    plLog(ERR, "R-MAC DMA PduCtrlPoolSts: 0x%08lx", statusPduSts);
    plLog(ERR, "R-MAC DMA DmaCtrlPoolSts: 0x%08lx", statusDmaSts);

    return NULL;
}

void destructRxMacPduCtrl(rxMacPduCtrl_t* pThis){
    pThis->m_status = e_RX_PDU_CTRL_FREE;
    pThis->tbBitMsk = 0;
    pThis->m_rxMacTbInfoEntry = NULL;
    pThis->dmac_l1c_buffer_p = NULL;
    pThis->m_pRxMacPduSduHdrsInfo = NULL;
    destructRxMacPduDMACtrl(pThis->m_pRxMacPduDmaCtrl);
    pThis->m_pRxMacPduDmaCtrl = NULL;
    return;
}

s32 triggerRxMacPduDMACtrl(rxMacPduDMACtrl_t* pThis){
    BOOL statusOK = FALSE;
    s32 ret = 0x7FFFFFFF;
    if(pThis->m_pDmaCfg->SrcNum > 0){
        pThis->m_status = e_DMA_CTRL_CFG;
        ret = Dma_Data_Transfer(g_rxMacDmaProfile.instId, pThis->m_pDmaCfg);
        statusOK = (ret==XST_SUCCESS) ? TRUE : FALSE;
    }

    if (!statusOK){
        pThis->m_status = e_END_OF_DMA_CTRL_STAT;
    }

    return ret;
}

// fall back to memcpy, due to trigger DMA fail.
void fallbackRxMacPduDMACtrl(rxMacPduDMACtrl_t* pThis){
    u16 i = 0;
    for(i = 0; i < pThis->m_pDmaCfg->SrcNum; i++){
        memcpy((u8*)(pThis->m_pDmaCfg->DstData[i].Addr),  (u8*)(pThis->m_pDmaCfg->SrcData[i].Addr), pThis->m_pDmaCfg->SrcData[i].Size);
    }
}

/**********************************PRIVATE FUNCTION PROTOYPES***************************/
void rxMacDmaInit(){
    // Init rxMacDmaProfile.
    g_rxMacDmaProfile.initSts = XST_FAILURE;
    g_rxMacDmaProfile.createSts = XST_FAILURE;
    // currently, rx mac use 2 channel to get some redunency time budget.
    g_rxMacDmaProfile.chanNum  = 2;
    g_rxMacDmaProfile.instId = 0xFFFF;
    g_rxMacDmaProfile.cb     = rxMacDmaCbEntry;
#ifdef PC_TEST
    g_rxMacDmaProfile.initSts = Dma_Init();
#else
    g_rxMacDmaProfile.initSts = g_dmaInitSts;
#endif
    g_rxMacDmaProfile.createSts = Dma_Instance_Create(g_rxMacDmaProfile.chanNum, g_rxMacDmaProfile.cb, &g_rxMacDmaProfile.instId);

}
/**********************************PRIVATE FUNCTION DEFINTIONS**************************/
/***************************************************************************************
* Function:     dmac_getNwDataBuffer
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
  _NO_INSTRUMENT_  
int dmac_getNwDataBuffer(u8 **pdataBuffer,u32 length, char* funcN, u32 line)
{
    u8 status = osalBlockGetApi((void**)pdataBuffer, NW_SDU_BLOCK,length,0,funcN,line);
    if ((TX_SUCCESS == status) && (TX_NULL != *pdataBuffer))
    {
        return TX_TRUE;
    }
    else
    {
        plLog(FATAL, "%s osalByteGet msgBuffPool status:%u", __func__,status);
        return TX_FALSE;
    }
}
/***************************************************************************************
* Function:     get_networkSduType
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
  _NO_INSTRUMENT_  
static u16 get_networkSduType(u8* payload)
{
    u8* nwSdu = payload;
    u16 msgId = 0;
    

    switch (*nwSdu)
    {
        case NW_CONFIG_AND_MAGEMENT:
            msgId = RX_NW_BEACON_RX_IND;
            break;
        case NW_RANDOM_ACCESS_REQUEST:
            msgId = RX_NW_RANDOM_ACCESS_REQUEST_RX_IND;
            break;
        case NW_RANDOM_ACCESS_RESPONSE:
            msgId = RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND;
            break;
        case NW_JOIN_IN_NW_REQUEST:
            msgId = RX_NW_JOIN_IN_NW_REQUEST_RX_IND;
            break;
        case NW_JOIN_IN_NW_CONFIRM:
            msgId = RX_NW_JOIN_IN_NW_CONFIRM_RX_IND;
            break;
        case NW_BANDWIDTH_REQUEST:
            msgId = RX_NW_BANDWIDTH_REQUEST_RX_IND;
            break;
        case NW_BANDWIDTH_GRANT:
            msgId = RX_NW_BANDWIDTH_GRANT_RX_IND;
            break;
        case NW_BANDWIDTH_CONFIRM:
            msgId = RX_NW_BANDWIDTH_CONFIRM_RX_IND;
            break;
        case NW_BANDWIDTH_USED_UPDATE:
            msgId = RX_NW_BANDWIDTH_USED_UPD_RX_IND;
            break;
        case NW_BANDWIDTH_FI:
            msgId = RX_NW_BANDWIDTH_FI_RX_IND;
            break;
        case NW_HELLO:
            //msgId = RX_NW_HELLO_RX_IND;
            break;
        default:
            break;
    }

    return msgId;
}

  _NO_INSTRUMENT_  
RLC_MODE_E mapSduTypeToRlcMode(u8 sduType) 
{
    u8 mode = RLC_BUTT_MODE;
    
    switch (sduType)
    {
       case SDU_TYPE_AM_DATA:
       case SDU_TYPE_AM_RE_DATA:
           mode = RLC_AM_MODE;
           break;
       case SDU_TYPE_UM_DATA:
           mode = RLC_UM_MODE;
           break;
       default:
           break;
    }
    return mode;
}

/***************************************************************************************
* Function:     dmac_dataSduProc
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
  _NO_INSTRUMENT_  
int dmac_dataSduProc(u8 sduType,tDataSduHeader *pstDataSduHeader,void *pSduData)
{

    switch(sduType)
    {
        case SDU_TYPE_TM_DATA:
        {

        }break;
        case SDU_TYPE_UM_DATA:
        {

        }break;
        case SDU_TYPE_AM_RE_DATA:
        case SDU_TYPE_AM_DATA:
        {

        }break;
        default :
        {

        }break;
    }

    return SUCCESS;
}
/***************************************************************************************
* Function:     getFrameType
*
* Parameters:  
*               
*               
*
* Returns:      hdrLen
*
* Description:  
***************************************************************************************/
  _NO_INSTRUMENT_   int getFrameType(u8  frame, u8  subframe)
{
    //.............
    return SUB_FRAME_BEACON;
}
/***************************************************************************************
* Function:     dmac_networkBtwDiffSduProc
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
  _NO_INSTRUMENT_   int dmac_networkBtwDiffSduProc(u8 srcID,u8 destID,void *pdata,u32 length)
{    
    
    return FAIL;
}

// rx data debug function, debfault is disabled. open it when data debug is required.
#if 0
void validateDataBuffRx(tDataSduHeader* pSduHdr, tMac_TB_Info* pPduInfo, u32 sduIndx){
    const u16 cmpLen = 4;
    u16 length = pSduHdr->sduDataLen;
    u8* pData  = (u8*)(pPduInfo->astDataSduInfo[sduIndx].pSduData);
    if(length<4){
        return;
    }
    // compare head cmplen bytes with tail cmplen bytes.
    int res = memcmp(pData, (pData + length-cmpLen), cmpLen);
    // error logging when not same.
    if(res!=0){
        plLog(ERR,"Error Catch before rlc handling");
    }
}
#endif

/***************************************************************************************
* Function:     dmac_networkSduProc_linkMem
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int dmac_networkSduProc_linkMem(u8 srcID,u8 destID,tData_Unit *pstSduDataUnit,u32 length)
{    
    tData_Unit *pstNwHdrDataUnit = NULL;
    macRxheader_t *pstMacRxheader = NULL;
    u16 msgId = 0;
    
    
    plLog(INF, " %s network data,pPayLoad[0]:%d\n",__func__,pstSduDataUnit->pDataSeg[0]);

    SYS_LOCAL_MEM_ALLOC_DL_BLK_LOCK(sizeof(macRxheader_t),pstNwHdrDataUnit);
    pstNwHdrDataUnit->pNext = pstSduDataUnit;
    
    pstMacRxheader = (macRxheader_t *)pstNwHdrDataUnit->pDataSeg;
    pstMacRxheader->srcID = srcID;
    pstMacRxheader->destID = destID;
    pstMacRxheader->dataLen = length;
    pstMacRxheader->sduType = SDU_TYPE_NETWORK;

    msgId = get_networkSduType(pstSduDataUnit->pDataSeg);
    msgId = msgId; //compile warning

    //send msg to nw task
    #if 0
    ps_SendMsg(MAC_RX_TASK_ID, msgId, NW_TASK_ID, (u32 *)pstNwHdrDataUnit, length+sizeof(macRxheader_t));
    #endif
    
    return 0;
}
/***************************************************************************************
* Function:     dmac_networkSduProc_lineMem
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int dmac_networkSduProc_lineMem(u8 srcID,u8 destID,u8 *pSduData,u32 length, u8 frameIdx)
{
    nw_resource_grant_note_master_rx(srcID);
    if((pSduData != TX_NULL) && (pSduData[0] == (u8)NW_URGENT_DATA) &&
       (length >= (u32)(1U + sizeof(nwUrgentDataMsg_t))))
    {
        nwUrgentDataMsg_t* pUrgent = (nwUrgentDataMsg_t*)(pSduData + 1);
        if((pUrgent->dstNodeId == get_own_node_id()) &&
           (pUrgent->dataLen <= (u16)(length - 1U - sizeof(nwUrgentDataMsg_t))))
        {
            u8* pCopy = rxMacMemoryAlloc(pUrgent->dataLen, __func__, __LINE__);
            if(pCopy != TX_NULL)
            {
                plLog(INF, "FIDBG urgent ctrl: rx src=%u len=%u sdu=%u cipher=%u\r\n",
                      (unsigned int)pUrgent->srcNodeId, (unsigned int)pUrgent->dataLen,
                      (unsigned int)pUrgent->sduType, (unsigned int)pUrgent->cipherFlag);
                memcpy(pCopy, pUrgent->data, pUrgent->dataLen);
                if(pUrgent->cipherFlag != 0)
                {
                    addNewSduDataToDecrySduPendingList(pCopy, pUrgent->dataLen,
                        pUrgent->srcNodeId, pUrgent->sduType, pUrgent->priority,
                        pUrgent->srcSn, pUrgent->cipherInfo);
                }
                else
                {
                    rx_send_sdu_to_app(pCopy, pUrgent->dataLen, pUrgent->srcNodeId,
                                       pUrgent->sduType, pUrgent->srcSn);
                }
            }
        }
        return 0;
    }

    
    u8 *pdataBuffer = NULL;
    nwSduIndMsg_t *pstDmacOtNwMsg = NULL;
    int rslt = 0;
    u16 msgId = 0;
    static u32 count=0;
    u16 msgLen;
#ifndef WIN32
    u8 *pIntegrityKey;
    u32 integrityCount;   
    IntegrityCommand  integrityCmd;
#endif
    
    plLog(TRC, " %s network data,pSduData[0]:%d\n",__func__,pSduData[0]);
    
	rslt = osalBlockGetApi((void**)&pdataBuffer, NW_SDU_BLOCK, length + sizeof(nwSduIndMsg_t) + 1, 0, __func__,__LINE__);
    // memset to 0
    if (TX_SUCCESS != rslt)
    {
        plLog(ERR, "%s dmac_getNwDataBuffer error\n", __func__);
        return FAIL;
    }

    // memset to 0
    memset(pdataBuffer,0x0,length + sizeof(nwSduIndMsg_t));

#ifndef WIN32
    //detect integrity error
    if(0){//cipherMode != 0){
        pIntegrityKey = get_integirty_key();
        integrityCount = get_integirty_count();
        msgLen = length - 4;
        SetKey(AES, 2, (unsigned char*)pIntegrityKey, 16);
        integrity_cfg(&integrityCmd, (unsigned int *)pSduData, (unsigned int *)integrityResult,msgLen,AES, 1,2,5,integrityCount);
        CalculateIntegirtyEIA2_HW(&integrityCmd, 1);
        if(memcmp(pSduData+msgLen, integrityResult, 4) != 0){
            plLog(ERR, "%s integrity error\n", __func__);
            return 0;
        }
    }else{
#endif
        msgLen = length;
#ifndef WIN32
    }
#endif
    pstDmacOtNwMsg = (nwSduIndMsg_t *)pdataBuffer;
    memcpy(&pstDmacOtNwMsg->aucData[0],pSduData,msgLen);
    pstDmacOtNwMsg->stMacRxhdr.srcID = srcID;
    pstDmacOtNwMsg->stMacRxhdr.destID = destID;
    pstDmacOtNwMsg->stMacRxhdr.dataLen = msgLen;
    pstDmacOtNwMsg->stMacRxhdr.sduType = SDU_TYPE_NETWORK;

    msgId = get_networkSduType(pSduData);
	if(msgId == RX_NW_BEACON_RX_IND)
	{
       get_local_node_infos()->beaconRxSfIdx |= (1L<<frameIdx); 
	}
    plLog(TRC, "%d msgid--%d\n",count++,msgId);
    //send msg to nw task
    int status = ps_SendMsg(MAC_RX_TASK_ID, msgId, NW_TASK_ID, (u32 *)pdataBuffer, msgLen + sizeof(nwSduIndMsg_t)+1);
    if(TX_SUCCESS != status)
		return FAIL;
    return 0;
}

/***************************************************************************************
* Function:     dmac_arqSduProc
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/

void dmac_arqSduProc(u8 srcID, u8 destID, tArqSduInfo *pstArqSduInfo)
{    
    nw_resource_grant_note_master_rx(srcID);
    u8 arqType = pstArqSduInfo->sduType;

    if (arqType == SDU_TYPE_ARQ_FEEDBACK)
    {
        tArqFeedBackSduInfo *pstArqFeedBackInfo = &pstArqSduInfo->sdu.stArqFeedBackInfo;
        //RxToDo: post RX_TX_ARQ_FEEDBACK_MSG to tx_mac task
         rx_send_arq_feedback_to_tx(pstArqFeedBackInfo);
        
    }else if (arqType == SDU_TYPE_ARQ_DISCARD)
    {
        tArqDiscardSduInfo *pstArqDiscardInfo = &pstArqSduInfo->sdu.stArqDiscardInfo;
        //
        drlc_handleArqDiscardInfo(pstArqDiscardInfo);
        
    }else if (arqType == SDU_TYPE_ARQ_RESET)
    {
        //tArqResetSduInfo *pstArqResetSduInfo = &pstArqSduInfo->sdu.stArqResetInfo;
    }
}

/***************************************************************************************
* Function:     dmac_rlc_init
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void dmac_rlc_init()
{
    for (u8 i = 0; i < MAX_NODE_NUM; i++) 
    {
        drlc_am_item_init(&g_stDmacContext.rlcRxContext[i].stDrlcAmItem);
        // for AM Entity Adaptive Resetting.
        g_stDmacContext.rlcRxContext[i].dataToken = 0;

        am_reorder_item_reset(&g_stDmacContext.rlcLastReorderContext[i].stAmItem, i+1);
        um_reorder_item_reset(&g_stDmacContext.rlcLastReorderContext[i].stUmItem);   
        rlsPendingSduToApp(&g_stDmacContext.pendingSduToApp[i]);
     }
}
 

/***************************************************************************************
* Function:     dmac_init
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void dmac_init()
{
    //int status;
    //s8* pointer = OSAL_NULL;

    plLog(INF, "%s entry.\n",__func__);
    
    g_stDmacContext.ucDmacState = DMAC_IDLE;//DMAC_INIT;

    rxMacDmaInit();

    dmac_rlc_init();
}

void rlsAmFirstReorderItem(DRLC_AM_ITEM_S *pstDrlcAmItem)
{
    if(pstDrlcAmItem->pucReasmbSdu){
        rxMacMemoryRelease(pstDrlcAmItem->pucReasmbSdu);
        pstDrlcAmItem->pucReasmbSdu = NULL;
    }
    
    drlc_am_pdu_list_adaptive_flush(&pstDrlcAmItem->stReorderList, TRUE);
    
    memset(pstDrlcAmItem, 0, sizeof(DRLC_AM_ITEM_S));

    return;
}


void rlsAmReorderItem(AM_REORDER_ITEM_S *pstReorderItem)
{
    if(pstReorderItem->puCurrSdu)
    {
        rxMacMemoryRelease(pstReorderItem->puCurrSdu);
        pstReorderItem->puCurrSdu = NULL;
    }
    
    AM_SDU_S* pstNextSdu = NULL;
    AM_SDU_S* pstCurSdu = NULL;
    AM_SDU_LIST_S* pstReorderList = &pstReorderItem->stReorderList;

    pstCurSdu = pstReorderList->pstHeadSdu;

    
    while (NULL != pstCurSdu)
    {
        pstNextSdu = pstCurSdu->pstNextSdu;
        pstReorderList->ulSduNum--;
        pstReorderList->ulDataLen -= pstCurSdu->ulSduLen;
        pstReorderList->pstHeadSdu = pstNextSdu;
        if (NULL == pstReorderList->pstHeadSdu)
        {
            //list is null after delete
            pstReorderList->pstTailSdu = NULL;
        }
        pl_l2_free_dl(pstCurSdu);
    
        /*update current pdu*/
        pstCurSdu = pstNextSdu;
    }
    
    memset(pstReorderItem, 0, sizeof(AM_REORDER_ITEM_S));

    return;
}

void rlsUmReorderItem(UM_REORDER_ITEM_S *pstReorderItem)
{
    if(pstReorderItem->pucReasmbSdu)
    {
        rxMacMemoryRelease(pstReorderItem->pucReasmbSdu);
        pstReorderItem->pucReasmbSdu = NULL;
    }

    UM_PDU_LIST_S* pstReorderList = &pstReorderItem->stReorderList;
    
    pstReorderList = &(pstReorderItem->stReorderList);

    flush_um_reorder_list(pstReorderList);
    
    memset(pstReorderItem, 0, sizeof(UM_REORDER_ITEM_S));

    return;
}

void rlsPendingSduToApp(RX_APP_SDU_RX_IND_S *pstSduInfo)
{
    for(u8 i = 0; i < DATA_SDU_MAX_COUNT; i++)
    {
        if(pstSduInfo->sduInfo[i].pData)
        {
            rxMacMemoryRelease(pstSduInfo->sduInfo[i].pData);
            pstSduInfo->sduInfo[i].pData = NULL;
        }
    }

    memset(pstSduInfo, 0, sizeof(RX_APP_SDU_RX_IND_S));

    return;
}

void nbrNodeOfflineRstRxMac(u8 nodeId)
{
    u8 index = nodeIdToIndex(nodeId);
    
    rlsAmFirstReorderItem(&g_stDmacContext.rlcRxContext[index].stDrlcAmItem);

    rlsAmReorderItem(&g_stDmacContext.rlcLastReorderContext[index].stAmItem);

    rlsUmReorderItem(&g_stDmacContext.rlcLastReorderContext[index].stUmItem);
    
    rlsPendingSduToApp(&g_stDmacContext.pendingSduToApp[index]);    

    drlc_am_item_init(&g_stDmacContext.rlcRxContext[index].stDrlcAmItem);
    // for AM Entity Adaptive Resetting.
    am_reorder_item_reset(&g_stDmacContext.rlcLastReorderContext[index].stAmItem, nodeId);
    um_reorder_item_reset(&g_stDmacContext.rlcLastReorderContext[index].stUmItem);   
    rlsPendingSduToApp(&g_stDmacContext.pendingSduToApp[index]);
    g_stDmacContext.rlcRxContext[index].dataToken = 0;

    return;
}

/***************************************************************************************
* Function:     mac_dlDeMuxAsm_linkMem
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void mac_dlDeMuxAsm_linkMem(tData_Unit * pPduDataUnit,u32 pduLen,tMac_TB_Info *pstMacDlTbInfo)
{
    tData_Unit *pUnpackSduHeader = NULL;
    tData_Unit *pUnpackNextSduHeader = NULL;
    u32 index = 0;

    //解析pdu头部信息，释放pdu头占用内存管理单元、增加复用的内存分段引用、获得下一个sdu的头部位置
    pUnpackNextSduHeader = pUnpackSduHeader = mac_unPackPduHeader_linkMem(pPduDataUnit,pstMacDlTbInfo);

    if (pstMacDlTbInfo->netCfgValidFlag)
    {
        //解析网络配置消息，增加复用的内存分段引用、获得下一个sdu的位置
        pUnpackNextSduHeader = mac_parsSduDataBlk(pUnpackSduHeader,pstMacDlTbInfo->stNetCfgSduInfo.length);
        //设置头指针
        pstMacDlTbInfo->stNetCfgSduInfo.pData = pUnpackSduHeader;

        //need add proc function
    }
    
    if (pstMacDlTbInfo->netCtrlSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netCtrlSduCnt;index++)
        {
            pUnpackSduHeader = pUnpackNextSduHeader;
            //解析网络消息 ，增加复用的内存分段引用、获得下一个sdu的头部位置
            pUnpackNextSduHeader = mac_parsSduDataBlk(pUnpackSduHeader,pstMacDlTbInfo->astNetCtrlSduInfo[index].length);
            //设置头指针
            //pstMacDlTbInfo->astNetCtrlSduInfo[index].pData = pUnpackSduHeader;
            dmac_networkSduProc_linkMem(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pUnpackSduHeader,pstMacDlTbInfo->astNetCtrlSduInfo[index].length);
        }
    }   

    if (pstMacDlTbInfo->netBtwDiffSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netBtwDiffSduCnt;index++)
        {
            pUnpackSduHeader = pUnpackNextSduHeader;
            //解析网络消息 ，增加复用的内存分段引用、获得下一个sdu的头部位置
            pUnpackNextSduHeader = mac_parsSduDataBlk(pUnpackSduHeader,pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length);
            //设置头指针
            //pstMacDlTbInfo->astNetCtrlSduInfo[index].pData = pUnpackSduHeader;
            dmac_networkBtwDiffSduProc(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pUnpackSduHeader,pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length);
        }
    }   

    if (pstMacDlTbInfo->arqSduCnt > 0)
    {
        tArqSduInfo stArqSduInfo = {0};
        
        for (index = 0; index < pstMacDlTbInfo->arqSduCnt;index++)
        {
            pUnpackSduHeader = pUnpackNextSduHeader;
            
            pUnpackNextSduHeader = mac_parsSduDataBlk(pUnpackSduHeader,pstMacDlTbInfo->astArqSduInfo[index].length);
            //设置头指针
            //pstMacDlTbInfo->astArqSduInfo[index].pData = pUnpackSduHeader;

            memset(&stArqSduInfo,0x0,sizeof(tArqSduInfo));

            mac_unPackArqSdu_linkMem(pstMacDlTbInfo->astArqSduInfo[index].sduType,&stArqSduInfo.sdu,pUnpackSduHeader);
            
            stArqSduInfo.sduType = pstMacDlTbInfo->astArqSduInfo[index].sduType;
            
            dmac_arqSduProc(pstMacDlTbInfo->stMacPduHdrInfo.srcID, pstMacDlTbInfo->stMacPduHdrInfo.destID, &stArqSduInfo);

            SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pUnpackSduHeader);
        }
    }   

    if (pstMacDlTbInfo->dataSduCnt > 0)
    {
        tDataSduHeader stDataSduHdr = { 0 };
        u32 dataHdrLen = 0;

        for (index = 0; index < pstMacDlTbInfo->dataSduCnt;index++)
        {
                            
            pUnpackSduHeader = pUnpackNextSduHeader;
            //解析数据SDU，释放数据sdu头占用内存管理单元、增加复用的内存分段引用、获得下一个sdu的头部位置
            pUnpackNextSduHeader = mac_parsSduDataBlk(pUnpackSduHeader,pstMacDlTbInfo->astDataSduInfo[index].length);
            //设置头指针

            memset(&stDataSduHdr, 0x0, sizeof(tDataSduHeader));
            //解析数据SDU头信息，并获取SDU头信息长度
            pstMacDlTbInfo->astDataSduInfo[index].pSduData = mac_unPackDataSduHdr_linkMem(pstMacDlTbInfo->astDataSduInfo[index].sduType,&stDataSduHdr,pUnpackSduHeader,&dataHdrLen);

            stDataSduHdr.sduDataLen = pstMacDlTbInfo->astDataSduInfo[index].length - dataHdrLen;
            dmac_dataSduProc(pstMacDlTbInfo->astDataSduInfo[index].sduType,&stDataSduHdr,pstMacDlTbInfo->astDataSduInfo[index].pSduData);

        }
    }   

    
}

/***************************************************************************************
* Function:     mac_dlDeMuxAsm_lineMem
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/


s32 mac_dlDeMuxAsm_lineMem(u8 *pPduData,u32 pduLen,tMac_TB_Info *pstMacDlTbInfo, u8 frameIdx)
{
    //u8 sduIdx = 0;
    //u8 sduType = 0;
    //u8 fcs = 0;
    //u32 unPackOffset = 0;
    int result = 0;
    u32 prasLen = 0;
    u32 index = 0;
    u8 *pCurrDataSeg = NULL;
    u32 remainsLen = 0; 
    BOOL allocErr = FALSE;
    BOOL codecErr = FALSE;
    u16 idxPduCtrl = calcRxMacPduCtrlInstIdxByTbInfo(pstMacDlTbInfo);
    BOOL periodicalArqRpt = FALSE;
    u32 rxDataSduAccuSzAm = 0;
    u32 rxDataSduAccuSzAmRe = 0;
    u32 rxDataSduAccuSzUm = 0;
    u32 rxDataSduAccuSz = 0;

#ifndef PC_TEST
    if(idxPduCtrl == 0xffff){
        return FAIL;
    }
#endif

    //unpack pdu header and get header len
    initCodecFailureStatus();
    result = mac_unPackPduHeader_lineMem(pPduData,pduLen,pstMacDlTbInfo,&prasLen);
    getFailureStatus(&codecErr);
    if (result || codecErr)
    {
        plLog(ERR, "%s call mac_unPackPduHeader_lineMem error,drop pdu.\n",__func__);
        return FAIL;
    }

    //check crc value
    if (FALSE == checkFcsValue(pPduData,prasLen - 1,pstMacDlTbInfo->stMacPduHdrInfo.FCS))
    {
        plLog(ERR, "%s CRC ERROR drop pdu.\n",__func__);
        return FAIL;
    }

    //move to sdu location
    pCurrDataSeg = pPduData + prasLen;
    remainsLen = pduLen - prasLen;  

    if (pstMacDlTbInfo->netCfgValidFlag)
    {
        pstMacDlTbInfo->stNetCfgSduInfo.pData = pCurrDataSeg;

        pCurrDataSeg += pstMacDlTbInfo->stNetCfgSduInfo.length;
        remainsLen -= pstMacDlTbInfo->stNetCfgSduInfo.length;

        //Call processing function
        dmac_networkSduProc_lineMem(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pstMacDlTbInfo->stNetCfgSduInfo.pData,pstMacDlTbInfo->stNetCfgSduInfo.length, frameIdx);
    }
    
    //network msg
    if (pstMacDlTbInfo->netCtrlSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netCtrlSduCnt;index++)
        {
            pstMacDlTbInfo->astNetCtrlSduInfo[index].pData = pCurrDataSeg;

            pCurrDataSeg += pstMacDlTbInfo->astNetCtrlSduInfo[index].length;
            remainsLen -= pstMacDlTbInfo->astNetCtrlSduInfo[index].length;
            
            //Call processing function
            dmac_networkSduProc_lineMem(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pstMacDlTbInfo->astNetCtrlSduInfo[index].pData,pstMacDlTbInfo->astNetCtrlSduInfo[index].length,frameIdx);
            
        }
    }   

    //msg between different networks
    if (pstMacDlTbInfo->netBtwDiffSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netBtwDiffSduCnt;index++)
        {
            pstMacDlTbInfo->astNetBtwDiffSduInfo[index].pData = pCurrDataSeg;

            pCurrDataSeg += pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length;
            remainsLen -= pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length;
            
            //Call processing function
            dmac_networkBtwDiffSduProc(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pstMacDlTbInfo->astNetBtwDiffSduInfo[index].pData,pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length);
            
        }
    }

    //arq msg
    if (pstMacDlTbInfo->arqSduCnt > 0)
    {
        tArqSduInfo stArqSduInfo = {0};
        initCodecFailureStatus();
        for (index = 0; index < pstMacDlTbInfo->arqSduCnt;index++)
        {
            //reset 
            memset(&stArqSduInfo,0x0,sizeof(tArqSduInfo));

            //upack arq sdu            
            prasLen = mac_unPackArqSdu_lineMem(pstMacDlTbInfo->astArqSduInfo[index].sduType,&stArqSduInfo.sdu,pCurrDataSeg,remainsLen);
            getFailureStatus(&codecErr); 
            
            if(codecErr)
            {
                plLog(ERR,"codec_Get failure in mac_unPackArqSdu_lineMem, abandon this ArqSdu");
                return FAIL;
            }
            
            //move
            pCurrDataSeg += prasLen;
            remainsLen -= prasLen;
            
            //call arq handler
            stArqSduInfo.sduType = pstMacDlTbInfo->astArqSduInfo[index].sduType;
            //RxToCheck: check receiveID == self        
            if (stArqSduInfo.sdu.stArqDiscardInfo.receiveID != getSelfNodeId())
            {
                continue;
            }
            dmac_arqSduProc(pstMacDlTbInfo->stMacPduHdrInfo.srcID, pstMacDlTbInfo->stMacPduHdrInfo.destID, &stArqSduInfo);

        }
    }   

    //data sdu
    //RxToCheck: check pstMacDlTbInfo->stMacPduHdrInfo.destID == self
    if ( (pstMacDlTbInfo->dataSduCnt > 0) && (pstMacDlTbInfo->stMacPduHdrInfo.destID == getSelfNodeId()) )
    {
        rxMacPduDMACtrl_t* pThisDMA = g_rxMacPduCtrlPool[idxPduCtrl].m_pRxMacPduDmaCtrl;
        u16 sduHdrsIdx = calcRxMacPduTbIdxByTbInfo(pstMacDlTbInfo, idxPduCtrl);
        rxMacPduSduHdrsInfo_t* pSduHdrs = &(g_rxMacPduCtrlPool[idxPduCtrl].m_pRxMacPduSduHdrsInfo[sduHdrsIdx]);
        plLog(TRC,"R-MAC DMA: Data PDU Ctrl Idx:%u, TB SDU Hdrs Idx: %u", idxPduCtrl, sduHdrsIdx);

        initCodecFailureStatus();

        // request SDU data memory and configure DMA.
        for (index = 0; index < pstMacDlTbInfo->dataSduCnt;index++)
        {
            // allocate a larger buffer which is big enough to contain a whole sdu payload
            u8* dst = rxMacMemoryAlloc(pstMacDlTbInfo->astDataSduInfo[index].length, __func__, __LINE__);
            if (!dst){
                allocErr = TRUE;
                break;
            }
            // get global header context.
            tDataSduHeader* pHdr = pSduHdrs->m_sduHdrs + index;
            u8* pSduData = NULL;
            // init global header memory
            memset(pHdr, 0x0, sizeof(tDataSduHeader));
            // unpack header in sdu payload
            prasLen = mac_unPackDataSduHdr_lineMem(pstMacDlTbInfo->astDataSduInfo[index].sduType, pHdr, pCurrDataSeg, remainsLen);

            getFailureStatus(&codecErr);

            if(codecErr)
            {
                plLog(ERR,"codec_Get failure in mac_unPackDataSduHdr_lineMem, Release all");
				break;
            }

            // calculate sdu data payload length
            pHdr->sduDataLen = pstMacDlTbInfo->astDataSduInfo[index].length - prasLen;
            // calculate sdu data payload source address
            pSduData = pCurrDataSeg + prasLen;
            // set sdu payload to allocated destination address
            pstMacDlTbInfo->astDataSduInfo[index].pSduData = dst;
#if 0
            int cmpRst = 0;
            
            if(0 == pHdr->sduFragTag || 1 == pHdr->sduFragTag)
            {
                cmpRst = memcmp(checkData, pSduData, pHdr->sduDataLen);
                if(cmpRst)
                {
                    plLog(INF,"rxmac dma before checkData dataCmpRes:%d, isn %d sn %d, fi %d dataLen %d", 
                        cmpRst, pHdr->initSendSduSN, pHdr->sduSendSN, pHdr->macIdOptFlag, pHdr->sduDataLen);
                }
            }
#endif
            // configure dma
            pThisDMA->m_cfgDma(pThisDMA, dst, pSduData, pHdr->sduDataLen);
            // move to next sdu total 
            pCurrDataSeg += pstMacDlTbInfo->astDataSduInfo[index].length;
            // total un-handled data length reduction.
            remainsLen  -= pstMacDlTbInfo->astDataSduInfo[index].length;
            // keep logging sdu data length.
            if (pstMacDlTbInfo->astDataSduInfo[index].sduType == SDU_TYPE_AM_DATA)
            {
                rxDataSduAccuSzAm += pHdr->sduDataLen;
            }
            else if(pstMacDlTbInfo->astDataSduInfo[index].sduType == SDU_TYPE_AM_RE_DATA)
            {
                rxDataSduAccuSzAmRe += pHdr->sduDataLen;
            }
            else if(pstMacDlTbInfo->astDataSduInfo[index].sduType == SDU_TYPE_UM_DATA)
            {
                rxDataSduAccuSzUm += pHdr->sduDataLen;
            }
            rxDataSduAccuSz += pHdr->sduDataLen;
        }
        
        if (allocErr || codecErr){
            plLog(ERR,"SduHdrProcErr, Release all: %d, %d", allocErr, codecErr);
            rxMacMemoryReleaseAll(pThisDMA);
            rxDataSduAccuSz = 0;
            rxDataSduAccuSzAm = 0;
            rxDataSduAccuSzAmRe = 0;
            rxDataSduAccuSzUm = 0;
            calcTxMacSduCnt();
            calcTxMacDataSduCnt();
            osaMemBlockPoolStatsDebug(1);
#ifndef PC_TEST
        }else if(pstMacDlTbInfo->dataSduCnt){
        	// Boris: debug trace
        	u32 sizeF = pThisDMA->m_pDmaCfg->SrcData[0].Size;
        	u32 sizeL = pThisDMA->m_pDmaCfg->SrcData[pstMacDlTbInfo->dataSduCnt-1].Size;
        	u8 typeF = pstMacDlTbInfo->astDataSduInfo[0].sduType;
        	u8 typeL = pstMacDlTbInfo->astDataSduInfo[pstMacDlTbInfo->dataSduCnt-1].sduType;
        	plLog(TRC, "RxMac SDU Size Info, sduNum: %d, first sdu (type, size): (%d, %d); last sdu (type, size): (%d, %d)", pstMacDlTbInfo->dataSduCnt, typeF, sizeF, typeL, sizeL);
#endif
        }
        enArqRptGenPeriodical(pstMacDlTbInfo->stMacPduHdrInfo.srcID);
        periodicalArqRpt = TRUE;
    }   
    g_rxDataSduAccuSz += rxDataSduAccuSz;
    g_rxDataSduAccuSzAm += rxDataSduAccuSzAm;
    g_rxDataSduAccuSzAmRe += rxDataSduAccuSzAmRe;

    g_rxMacTputInfo.l1c2MacDataSduLen     += rxDataSduAccuSz;
    g_rxMacTputInfo.l1c2MacUmDataSduLen   += rxDataSduAccuSzUm;
    g_rxMacTputInfo.l1c2MacAmDataSduLen   += rxDataSduAccuSzAm;
    g_rxMacTputInfo.l1c2MacAmReDataSduLen += rxDataSduAccuSzAmRe;
    
    plLog(TRC,"RxMac PDU->SDU ByteLeft:%u, RxPeriArqRptTrigger: %d",remainsLen, periodicalArqRpt);
    //MAC_ASSERT(0 == remainsLen);    //The remaining length usually not 0 because of padding
    return (allocErr || codecErr ? FAIL : SUCCESS);
    
}

#if 0
// boris: due to the change impact a lot of code, need to refactor this function to small scale functions to pass the current code test cases.
s32 mac_dlDeMuxAsm_lineMem_debug(u8 *pPduData,u32 pduLen,tMac_TB_Info *pstMacDlTbInfo)
{
    //u8 sduIdx = 0;
    //u8 sduType = 0;
    //u8 fcs = 0;
    //u32 unPackOffset = 0;
    int result = 0;
    u32 prasLen = 0;
    u32 index = 0;
    u8 *pCurrDataSeg = NULL;
    u32 remainsLen = 0; 
    BOOL allocErr = FALSE;
    u16 idxPduCtrl = calcRxMacPduCtrlInstIdxByTbInfo(pstMacDlTbInfo);

#ifndef PC_TEST
    if(idxPduCtrl == 0xffff){
        return FAIL;
    }
#endif

    //unpack pdu header and get header len
    result = mac_unPackPduHeader_lineMem(pPduData,pduLen,pstMacDlTbInfo,&prasLen);
    if (result != 0)
    {
        plLog(ERR, "%s call mac_unPackPduHeader_lineMem error,drop pdu.\n",__func__);
        return FAIL;
    }

    
    //check crc value
    if (FALSE == checkFcsValue(pPduData,prasLen - 1,pstMacDlTbInfo->stMacPduHdrInfo.FCS))
    {
        plLog(ERR, "%s CRC ERROR drop pdu.\n",__func__);
        return FAIL;
    }

    //move to sdu location
    pCurrDataSeg = pPduData + prasLen;
    remainsLen = pduLen - prasLen;  

    if (pstMacDlTbInfo->netCfgValidFlag)
    {
        pstMacDlTbInfo->stNetCfgSduInfo.pData = pCurrDataSeg;

        pCurrDataSeg += pstMacDlTbInfo->stNetCfgSduInfo.length;
        remainsLen -= pstMacDlTbInfo->stNetCfgSduInfo.length;

        //Call processing function
        dmac_networkSduProc_lineMem(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pstMacDlTbInfo->stNetCfgSduInfo.pData,pstMacDlTbInfo->stNetCfgSduInfo.length);
    }
    
    //network msg
    if (pstMacDlTbInfo->netCtrlSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netCtrlSduCnt;index++)
        {
            pstMacDlTbInfo->astNetCtrlSduInfo[index].pData = pCurrDataSeg;

            pCurrDataSeg += pstMacDlTbInfo->astNetCtrlSduInfo[index].length;
            remainsLen -= pstMacDlTbInfo->astNetCtrlSduInfo[index].length;
            
            //Call processing function
            dmac_networkSduProc_lineMem(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pstMacDlTbInfo->astNetCtrlSduInfo[index].pData,pstMacDlTbInfo->astNetCtrlSduInfo[index].length);
            
        }
    }   

    //msg between different networks
    if (pstMacDlTbInfo->netBtwDiffSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netBtwDiffSduCnt;index++)
        {
            pstMacDlTbInfo->astNetBtwDiffSduInfo[index].pData = pCurrDataSeg;

            pCurrDataSeg += pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length;
            remainsLen -= pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length;
            
            //Call processing function
            dmac_networkBtwDiffSduProc(pstMacDlTbInfo->stMacPduHdrInfo.srcID,pstMacDlTbInfo->stMacPduHdrInfo.destID,\
            pstMacDlTbInfo->astNetBtwDiffSduInfo[index].pData,pstMacDlTbInfo->astNetBtwDiffSduInfo[index].length);
            
        }
    }

    //arq msg
    if (pstMacDlTbInfo->arqSduCnt > 0)
    {
        tArqSduInfo stArqSduInfo = {0};
        
        for (index = 0; index < pstMacDlTbInfo->arqSduCnt;index++)
        {
            //reset 
            memset(&stArqSduInfo,0x0,sizeof(tArqSduInfo));

            //upack arq sdu
            prasLen = mac_unPackArqSdu_lineMem(pstMacDlTbInfo->astArqSduInfo[index].sduType,&stArqSduInfo.sdu,pCurrDataSeg,remainsLen);

            //move
            pCurrDataSeg += prasLen;
            remainsLen -= prasLen;
            
            //call arq handler
            stArqSduInfo.sduType = pstMacDlTbInfo->astArqSduInfo[index].sduType;
            //RxToCheck: check receiveID == self        
            if (stArqSduInfo.sdu.stArqDiscardInfo.receiveID != getSelfNodeId())
            {
                continue;
            }
            dmac_arqSduProc(pstMacDlTbInfo->stMacPduHdrInfo.srcID, pstMacDlTbInfo->stMacPduHdrInfo.destID, &stArqSduInfo);

        }
    }   

    //data sdu
    //RxToCheck: check pstMacDlTbInfo->stMacPduHdrInfo.destID == self
    if ( (pstMacDlTbInfo->dataSduCnt > 0) && (pstMacDlTbInfo->stMacPduHdrInfo.destID == getSelfNodeId()) )
    {
        rxMacPduDMACtrl_t* pThisDMA = g_rxMacPduCtrlPool[idxPduCtrl].m_pRxMacPduDmaCtrl;
        u16 sduHdrsIdx = calcRxMacPduTbIdxByTbInfo(pstMacDlTbInfo, idxPduCtrl);
        rxMacPduSduHdrsInfo_t* pSduHdrs = &(g_rxMacPduCtrlPool[idxPduCtrl].m_pRxMacPduSduHdrsInfo[sduHdrsIdx]);
        plLog(TRC,"R-MAC DMA: Data PDU Ctrl Idx:%u, TB SDU Hdrs Idx: u%", idxPduCtrl, sduHdrsIdx);


        // request SDU data memory and configure DMA.
        for (index = 0; index < pstMacDlTbInfo->dataSduCnt;index++)
        {
            // allocate a larger buffer which is big enough to contain a whole sdu payload
            u8* dst = rxMacMemoryAlloc(pstMacDlTbInfo->astDataSduInfo[index].length);
            if (!dst){
                allocErr = TRUE;
                break;
            }
            // get global header context.
            // tDataSduHeader* pHdr = pSduHdrs->m_sduHdrs + index;
            // u8* pSduData = NULL;
            // init global header memory
            // memset(pHdr, 0x0, sizeof(tDataSduHeader));
            // unpack header in sdu payload
            // prasLen = mac_unPackDataSduHdr_lineMem(pstMacDlTbInfo->astDataSduInfo[index].sduType, pHdr, pCurrDataSeg, remainsLen);
            // calculate sdu data payload length
            // pHdr->sduDataLen = pstMacDlTbInfo->astDataSduInfo[index].length - prasLen;
            // calculate sdu data payload source address
            // pSduData = pCurrDataSeg + prasLen;
            // set sdu payload to allocated destination address
            // pstMacDlTbInfo->astDataSduInfo[index].pSduData = dst;
            // configure dma
            pThisDMA->m_cfgDma(pThisDMA, dst, pCurrDataSeg, pstMacDlTbInfo->astDataSduInfo[index].length);
            // move to next sdu total 
            pCurrDataSeg += pstMacDlTbInfo->astDataSduInfo[index].length;
            // total un-handled data length reduction.
            remainsLen  -= pstMacDlTbInfo->astDataSduInfo[index].length;
        }
        if (allocErr){
            plLog(ERR,"R-MAC DMA DBG, Memory Allocation Fail, Release all");
            rxMacMemoryReleaseAll(pThisDMA);
        }
    }   
    plLog(TRC,"remainsLen:%u",remainsLen);
    //MAC_ASSERT(0 == remainsLen);    //The remaining length usually not 0 because of padding
    return (allocErr ? FAIL : SUCCESS);
    
}
#endif

void setArqFeedbackInfo(u8 nodeId)
{
     u8                  index           = nodeIdToIndex(nodeId);
     tArqFeedBackSduInfo pstFeedBackInfo = {0};
     BOOL                hasArqInfo      = FALSE;

     drlc_getArqFeedbackInfo(nodeId, &hasArqInfo, &pstFeedBackInfo);

     if(hasArqInfo){
        BOOL* arqRptValid = &g_ArqRptCtrl.arqRptElem[index].arqRptValid;
    
#ifndef PC_TEST
        criticalWrite(arqRptValid, FALSE);
#else
        *arqRptValid = FALSE;
#endif
        memcpy(&g_ArqRptCtrl.arqRptElem[index].arqRpt, &pstFeedBackInfo, sizeof(tArqFeedBackSduInfo));

        *arqRptValid = TRUE;    
    }

}


// call handling pdu directly
void handleMacDataSdu(rxMacPduCtrl_t* pRxMacPduCtrl){
    tMac_TB_Info* pstMacDlTbInfo = NULL;
    u8 srcNodeId = 0;
    u8 srcNodeIndex = 0;
    // u32 prasLen = 0;
    u32 sduLen = 0; 
    u32 index = 0;
    u8* pCurrDataSeg = NULL;
    u8 tbCnt = 0;
    u8 tbMsk = 0;
    BOOL amDataExist = FALSE;
    Rlc_Data_Report_Tti_t* pDataRep = &rlcDataReportMan;
    pDataRep->queueSize = 0;
    pDataRep->bitmap = 0;

    while (tbCnt < MAC_MAX_TB_NUM){
        tbMsk = (0b01 << tbCnt);
        if (pRxMacPduCtrl->tbBitMsk & tbMsk){
            pstMacDlTbInfo = &(pRxMacPduCtrl->m_rxMacTbInfoEntry[tbCnt]);
            srcNodeId = pstMacDlTbInfo->stMacPduHdrInfo.srcID;
            if ((srcNodeId > 32) || (srcNodeId < 1))
            {
                plLog(ERR, "%s pdu src node id :%d is error in TB Index %d.\n",__func__, srcNodeId, tbCnt);
            }
            srcNodeIndex = nodeIdToIndex(srcNodeId);
            drlc_recv_set_pdu_info(&(pstMacDlTbInfo->stMacPduHdrInfo), &(g_stDmacContext.rlcRxContext[srcNodeIndex]));
            for (index = 0; index < pstMacDlTbInfo->dataSduCnt;index++)
            {
                pCurrDataSeg = pstMacDlTbInfo->astDataSduInfo[index].pSduData;
                tDataSduHeader* pSduHdr = pRxMacPduCtrl->m_pRxMacPduSduHdrsInfo[tbCnt].m_sduHdrs + index;
                sduLen = pSduHdr[0].sduDataLen;

#if 0

                int cmpRst = 0;

                if(0 == pSduHdr->sduFragTag || 1 == pSduHdr->sduFragTag)
                {
                    cmpRst = memcmp(checkData, pCurrDataSeg, sduLen);
                    if(cmpRst)
                    {
                        plLog(INF,"rxmac dma after checkData dataCmpRes:%d, isn %d sn %d, fi %d dataLen %d", 
                            cmpRst, pSduHdr->initSendSduSN, pSduHdr->sduSendSN, pSduHdr->macIdOptFlag, sduLen);
                    }
                }
#endif                
                // validate rx mac sdu info
                #if 0
                validateDataBuffRx(&stDataSduHdr,pstMacDlTbInfo, index);
                #endif
                //Need to allocate new memory for sdu data
                // RxToDo: call osalBlockGet to allocate a memory

                //dmac_dataSduProc(pstMacDlTbInfo->astDataSduInfo[index].sduType,&stDataSduHdr,pstMacDlTbInfo->astDataSduInfo[index].pSduData);
                {
                    u8 mode = mapSduTypeToRlcMode(pstMacDlTbInfo->astDataSduInfo[index].sduType);

                    if(RLC_AM_MODE == mode){
                        amDataExist = TRUE;
                    }
                    u16 usRslt = drlc_recv_data_proc(pCurrDataSeg, sduLen, mode, &(g_stDmacContext.rlcRxContext[srcNodeIndex]),pSduHdr[0]);
                    if (usRslt !=DRLC_SUCC){
                        // boris: zero memory copy. memory leak protection.
                        plLog(ERR,"R-MAC DMA DBG, Memory Release, Err Code: %u",usRslt);
                        rxMacMemoryRelease(pCurrDataSeg);
                        g_rxMacTputInfo.macDropDataSduLen += sduLen;
                    }
                    
                    g_rxMacTputInfo.macDataSduLen += sduLen;
                    
                }  
            }
        }
        tbCnt++;
    }
#ifndef PC_TEST        
    if(cipherMode == 0)
    {
        plLog(INF, "handleMacDataSdu pending Q list: %u 0x%016llx",pDataRep->queueSize, pDataRep->bitmap);
        for(u8 k = 0; k < pDataRep->queueSize; k++){
            u8 srcId = pDataRep->queueId[k];
            if(0 != g_stDmacContext.pendingSduToApp[nodeIdToIndex(srcId)].sduNum)
            {
                rx_send_pending_sdu_to_app(srcId);
            }
        }
    }
#endif

    if(TRUE == amDataExist)
    {
        setArqFeedbackInfo(srcNodeId);

        // send message to txmac to indicate arq report update
        ps_SendMsg(srcNodeId, MAC_TX_ARQ_RPT_UPDATE_EVENT, MAC_TX_TASK_ID, NULL, 0);
    }
}
/***************************************************************************************
* Function:     dmac_handle_pdu_data
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int dmac_handle_pdu_data(void* pdata, u32 length,u32 subFrametype, tMac_TB_Info* pTbInfo, u8 frameIdx)
{
    // due to the large size of the type tMac_TB_Info, move context to global area.
    tMac_TB_Info* pstMacDlTbInfo = pTbInfo;
    s32 ret = SUCCESS;
    // reset mem.
    memset(pstMacDlTbInfo, 0x0, sizeof(tMac_TB_Info));
    u32 rxDataTbNoErrAccuSz = 0;
#ifdef  USE_LINK_MEMORY
    tData_Unit* pstDataUnitHeader = (tData_Unit*)(pdata);
    tData_Unit* pstTmp = pstDataUnitHeader;
    tData_Unit* pstDeallocUnit = NULL;
    u32 len = length;    

    while(pstTmp)
    {
        if (len <= pstTmp->length)
        {
            pstTmp->length = len;
            len = 0;
            break;
        }

        len -= pstTmp->length;

        pstTmp = pstTmp->pNext;
    }

    if (len > 0)
    {
        plLog(ERR, "%s pdu data length:%d is error.\n",__func__,len);
    }

    if (pstTmp->pNext)
    {
        pstDeallocUnit = pstTmp->pNext;
        pstTmp->pNext = NULL;
        SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pstDeallocUnit);
    }

    mac_dlDeMuxAsm_linkMem(pstDataUnitHeader,length,pstMacDlTbInfo);
#else
    ret = mac_dlDeMuxAsm_lineMem(pdata,length,pstMacDlTbInfo,frameIdx);
#endif
    rxDataTbNoErrAccuSz = ((ret == FAIL) || (pstMacDlTbInfo->netCfgValidFlag)) ? 0 : length;
    g_rxDataTbNoErrAccuSz += rxDataTbNoErrAccuSz;

    g_rxMacTputInfo.l1c2MacSduLen += length;
    g_rxMacTputInfo.l1c2MacErrSduLen += ((ret == FAIL) ? length : 0);;

    return ret;
}

/***************************************************************************************
* Function:     dmac_handleL1cDataIndication
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int dmac_handleL1cDataIndication(L1C_RX_SF_RX_IND_MSG_S* rxdata)
{
    L1C_RX_SF_RX_IND_MSG_S* pL1cRxIndMsg = rxdata;
    int subFrametype;
    int result;
    // suppose tb1 and tb2 has same token and srcID [Boris]
    u32 dataToken = 0;
    BOOL isTokenDecoded[2] = {0};
    BOOL isMe = FALSE;
    u32 srcID = 0;
    u32 dbgInfo[2] = {0};

    subFrametype = getFrameType(rxdata->frame, rxdata->subframe);
    void* p = (void*)(rxdata->dmac_l1c_buffer_p);
    unsigned int constructTs = TTC_getSleepTTCCounterValue();
    rxMacPduCtrl_t* pRxMacPduCtrl = constructRxMacPduCtrl(rxdata->dmac_l1c_buffer_p);
    if(pRxMacPduCtrl == NULL){
        dmacL1cBufferRelease(p);
        plLog(RX_MAC_SYS_DBG_LVL,"handleL1cDataInd Fr %d Sf %d Type %d TbNum %d TB1 %d TB2 %d", 
             rxdata->frame, rxdata->subframe, subFrametype, rxdata->tb_num, rxdata->lengthTB1, rxdata->lengthTB2);
        plLog(ERR, "R-MAC DMA DBG, Construct Fail \n");
        return FAIL;
    }
    
    rxMacPduDMACtrl_t* pThisDMA = pRxMacPduCtrl->m_pRxMacPduDmaCtrl;
    
    //decode tb1
    if (pL1cRxIndMsg->pPayloadTB1 != NULL && pL1cRxIndMsg->tb_num >= 1 && pL1cRxIndMsg->lengthTB1 > 0 && (pL1cRxIndMsg->discardTB1 == 0))
    {
        pRxMacPduCtrl->tbBitMsk |= 0b01;
        result = dmac_handle_pdu_data((u8*)pL1cRxIndMsg->pPayloadTB1, pL1cRxIndMsg->lengthTB1, subFrametype, &(pRxMacPduCtrl->m_rxMacTbInfoEntry[0]), pL1cRxIndMsg->frame);

        dataToken = getDataToken(&(pRxMacPduCtrl->m_rxMacTbInfoEntry[0]));
        srcID = pRxMacPduCtrl->m_rxMacTbInfoEntry[0].stMacPduHdrInfo.srcID;
        isMe = (pRxMacPduCtrl->m_rxMacTbInfoEntry[0].stMacPduHdrInfo.destID == getSelfNodeId());
        isTokenDecoded[0] = (pRxMacPduCtrl->m_rxMacTbInfoEntry[0].dataSduCnt > 0) && isMe;
        dbgInfo[0] =  pRxMacPduCtrl->m_rxMacTbInfoEntry[0].dataSduCnt | (((u32)isMe)<<16);

        

        if (result != SUCCESS){
            dmacL1cBufferRelease(p);
            if(pThisDMA->m_lenDma(pThisDMA)){
                rxMacMemoryReleaseAll(pThisDMA);
            }
            destructRxMacPduCtrl(pRxMacPduCtrl);
            plLog(RX_MAC_SYS_DBG_LVL,"handleL1cDataInd Fr %d Sf %d Type %d TbNum %d TB1 %d TB2 %d", 
                rxdata->frame, rxdata->subframe, subFrametype, rxdata->tb_num, rxdata->lengthTB1, rxdata->lengthTB2);
            plLog(ERR, "R-MAC DMA DBG, TB1 Handle Error : %u \n", result);
            return FAIL;
        }
    }

    //decode tb2
    if (pL1cRxIndMsg->pPayloadTB2 != NULL && pL1cRxIndMsg->tb_num >= 1 && pL1cRxIndMsg->lengthTB2 > 0 && (pL1cRxIndMsg->discardTB2 == 0))
    {
        pRxMacPduCtrl->tbBitMsk |= 0b10;
        result = dmac_handle_pdu_data((u8*)pL1cRxIndMsg->pPayloadTB2, pL1cRxIndMsg->lengthTB2, subFrametype, &(pRxMacPduCtrl->m_rxMacTbInfoEntry[1]), pL1cRxIndMsg->frame);

        if(!isTokenDecoded[0]){
            dataToken = getDataToken(&(pRxMacPduCtrl->m_rxMacTbInfoEntry[1]));
            srcID = pRxMacPduCtrl->m_rxMacTbInfoEntry[1].stMacPduHdrInfo.srcID;
        }
        isMe = (pRxMacPduCtrl->m_rxMacTbInfoEntry[1].stMacPduHdrInfo.destID == getSelfNodeId());
        isTokenDecoded[1] = (pRxMacPduCtrl->m_rxMacTbInfoEntry[1].dataSduCnt > 0) && isMe;
        dbgInfo[1] =  pRxMacPduCtrl->m_rxMacTbInfoEntry[1].dataSduCnt | (((u32)isMe)<<16);

        if (result != SUCCESS){
            dmacL1cBufferRelease(p);
            if(pThisDMA->m_lenDma(pThisDMA)){
                rxMacMemoryReleaseAll(pThisDMA);
            }
            destructRxMacPduCtrl(pRxMacPduCtrl);
            plLog(RX_MAC_SYS_DBG_LVL,"handleL1cDataInd Fr %d Sf %d Type %d TbNum %d TB1 %d TB2 %d", 
                rxdata->frame, rxdata->subframe, subFrametype, rxdata->tb_num, rxdata->lengthTB1, rxdata->lengthTB2);
            plLog(ERR, "R-MAC DMA DBG, TB2 Handle Error : %u \n", result);
            return FAIL;
        }
    }
#ifndef PC_TEST
        plLog(RX_MAC_SYS_DBG_LVL,
            "handleL1cDataInd Fr %d Sf %d Type %d TbNum %d TB1 %d TB2 %d Discard-Sts (%d %d) TKN:%d SID:%d DEC(%02lx | %02lx) TB0(isSelf | sduNum) %08lx TB1(isSelf | sduNum) %08lx", 
            rxdata->frame,
            rxdata->subframe,
            subFrametype,
            rxdata->tb_num,
            rxdata->lengthTB1,
            rxdata->lengthTB2,
            pL1cRxIndMsg->discardTB1,
            pL1cRxIndMsg->discardTB2,
            dataToken,
            srcID,
            isTokenDecoded[0],
            isTokenDecoded[1],
            dbgInfo[0],
            dbgInfo[1]);
#endif
    // here all pdu data handling are done correctly.
#if MAC_RST_TOKEN
    if(isTokenDecoded[0] || isTokenDecoded[1]){
        //TBD: potential check of token status [Boris]
        // u8 tokenJitter = drlc_recv_data_token_hdl(srcID, dataToken);
        if(SUCCESS != drlc_recv_data_token_hdl(srcID, dataToken)){
            dmacL1cBufferRelease(p);
            destructRxMacPduCtrl(pRxMacPduCtrl);
            plLog(INF, "dataToken is invalid");
            return FAIL;
        }
    }
#endif

    if(pThisDMA->m_lenDma(pThisDMA)){
        unsigned int triggerTs = TTC_getSleepTTCCounterValue();
        s32 sts = triggerRxMacPduDMACtrl(pThisDMA);
        BOOL triggerOK = (sts==XST_SUCCESS);
        pThisDMA->m_pDmaDbg->triggerTs = triggerTs;
        pThisDMA->m_pDmaDbg->constructTs = constructTs;
        if(!triggerOK){
            plLog(ERR, "R-MAC DMA DBG, DMA Trigger Error: %d \n", sts);
            // fall back to memcpy and finish buffer release.
            fallbackRxMacPduDMACtrl(pThisDMA);
            dmacL1cBufferRelease(p);
            // call handling pdu directly
            handleMacDataSdu(pRxMacPduCtrl);
            destructRxMacPduCtrl(pRxMacPduCtrl);
        }
    }else{
#ifndef PC_TEST
        plLog(TRC, "RxMacNoDmaCfg");
#endif
        dmacL1cBufferRelease(p);
        destructRxMacPduCtrl(pRxMacPduCtrl);
    }
    return SUCCESS;
}

void mac_rx_dma_finish_hdl(u16 srcId){
    u16 srcIdx = 0xFF & srcId;
    // dmaId is not used yet, this is just used to identify which entity is using dma and the interrupt returns id of this entity.
    // see rxMacDmaCbEntry, dmaId will be packed into srcId of the message.
    // u16 dmaId = 0xFF & (srcId >> 8);
#if RX_MAC_DMA_TIMING_PROFILE
    unsigned int postMsgInTs = TTC_getSleepTTCCounterValue();
#endif

    if(srcIdx >= (RX_MAC_MAX_DMA_TASK>>1))
        plLog(RX_MAC_SYS_DBG_LVL, "R-MAC DMA DBG, Msg: MAC_RX_DMA_FIN_EVENT. Ctrl Idx: %u", srcIdx);
    rxMacPduCtrl_t* pMacPduCtrl = &g_rxMacPduCtrlPool[srcIdx];
    // dmacL1cBufferRelease(pMacPduCtrl->dmac_l1c_buffer_p);

    handleMacDataSdu(pMacPduCtrl);
    unsigned int postMsgTs = TTC_getSleepTTCCounterValue();
    pMacPduCtrl->m_pRxMacPduDmaCtrl->m_pDmaDbg->postMsgTs = postMsgTs;

#if RX_MAC_DMA_TIMING_PROFILE
    macPduDMADbg_t* pDbg = pMacPduCtrl->m_pRxMacPduDmaCtrl->m_pDmaDbg;
    plLog(TRC, "R-MAC DMA DBG, Timing Profile(C/T/I/P) %u, %u, %u, %u \n", pDbg->constructTs, pDbg->triggerTs, pDbg->callBackTs, pDbg->postMsgTs);
    plLog(RX_MAC_SYS_DBG_LVL, "R-MAC handleMacDataSdu Timing Profile  In: %u, Out: %u,", postMsgInTs, postMsgTs);
#endif

    destructRxMacPduCtrl(pMacPduCtrl);
}

/*****************************
* boris.xu
* mac tx/rx automated 10ms timer
*****************************/
// compose message and sent it to rxmac it self
int macRlc10msTimerExpiredMsgSend(TASK_ID_T id, ul32 timerId)
{    

#if 0
    TIMER_MSG_S* msgBody = TX_NULL;
    //send to nw update neighbor node ta to prsync info
	if(TX_SUCCESS == osalBlockGetApi((void**)&msgBody, MSG_BLOCK, sizeof(TIMER_MSG_S), 0, __func__, __LINE__))	
    {
        // filling default value, no usage for now
        msgBody->pid =     0;
        msgBody->sid =     0;
        msgBody->timerId = 0;
        msgBody->cyc =     0;
        msgBody->dwPara =  0;

        ps_SendMsg(id, TIMER_EXPIRY_MSG, id, (u32 *)msgBody, sizeof(TIMER_MSG_S));
    }
#else
    ps_SendMsg(TIMER_THREAD_ID,(u16)timerId, id, NULL, 0);
#endif
    return 0;
}

// timer entry
  _NO_INSTRUMENT_  
void timer10ms_macRlcEntry(ul32 input){
    // post message to the macRlcEntry and return
    u32 statusRx = macRlc10msTimerExpiredMsgSend(MAC_RX_TASK_ID, input);
    assert(statusRx == 0);
    u32 statusTx = macRlc10msTimerExpiredMsgSend(MAC_TX_TASK_ID, input);
    assert(statusTx == 0);
    return;
}
// compose 10ms timer trigger.
  _NO_INSTRUMENT_  
void timer10ms_macRlcSetup()
{
    // Build 10ms timer, and start to run.
#ifdef WIN32    
    // Get current timer
    // u32 curTime = osalTimeGet();
    // TBD: Get timer allocation status, need to check if the parameter is correct
    u32 status = osalTimerCreate(&timer10ms_macRlc, "10 ms timer for rx mac-rlc", timer10ms_macRlcEntry, MAC_PERIODIC_TIMER_ID, (TIMER_10MS_MAC_RLC_VAL), TIMER_10MS_MAC_RLC_VAL);
#else
    u32 status = osalTimerCreate(&timer10ms_macRlc, "10 ms timer for rx mac-rlc", timer10ms_macRlcEntry, MAC_PERIODIC_TIMER_ID, (TIMER_10MS_MAC_RLC_VAL), TIMER_10MS_MAC_RLC_VAL);
#endif   
    if (status == TX_SUCCESS){
        PRINT("timer10ms_rxMacRlc is succesfully created. Start 10ms timer. \n");
        osalTimerStart(&timer10ms_macRlc);
    }else{
        PRINT("timer10ms_rxMacRlc is not allocated correctly. Error. \n");
        plLog(FATAL, "timer10ms_rxMacRlc is not allocated correctly. Error \n");
    }

    return;
}
// kill 10ms timer if there is any reset process
// this function is for just kill periodic timer when necessary.
  _NO_INSTRUMENT_  
void timer10ms_rxMacRlcKill()
{
    osalTimerDelete(&timer10ms_macRlc);
    return;
}

  _NO_INSTRUMENT_  
 void timer10ms_rxMacRlcDeactive()
 {
     osalTimerDeactivatee(&timer10ms_macRlc);
 }

// boot strap mac rlc 10ms timer
  _NO_INSTRUMENT_  
void timer10ms_macRlcBootStrap()
{
    // static, and one short to do timer first self-bootstrap
    static BOOL bootStrapped = FALSE;
    if ((bootStrapped != TRUE) && g_macRlcPeriodicTimerEn){
        // Set to true to avoid entering more than once
        bootStrapped = TRUE;
        timer10ms_macRlcSetup();
    }else{
        return;
    }
}

static inline void arqRptGenRxTick(u8 peer){
    const u32 ARQ_PROC_DEAD_TH = 200;  // 10ms per timer tick, and the threshold is 2s
    if((peer+1) == getSelfNodeId()){return;}

    arqRptCtrlElem_t* report = &(g_ArqRptCtrl.arqRptElem[peer]);
    if(report->periodicRpt){
        report->arqRptHeartBeats++;
        u32 diff = (report->arqRptHeartBeats > report->arqSduRxMarks) \
                ? (report->arqRptHeartBeats - report->arqSduRxMarks) \
                : (0xffffffff - report->arqSduRxMarks + report->arqRptHeartBeats);
        report->periodicRpt = (diff > ARQ_PROC_DEAD_TH)  \
                ? FALSE \
                : report->periodicRpt;
        if(!report->periodicRpt){
            report->arqRptHeartBeats = 0;
            report->arqSduRxMarks = 0;
            plLog(INF, "RxPeriArqRptDisId: %d \n", (peer+1));
        }    
    }
}


// just respond the the timer, there is no message body need to handle.
  _NO_INSTRUMENT_  
void rx_mac_periodic_timer_hdl()
{
#ifdef PC_TEST
        g_ut_periodic_timer_hdl_rx += 1;
#endif

#ifndef PC_TEST
    static u32  printTicker = 0;
    static BOOL validStart = FALSE;
    Rlc_Data_Report_Tti_t* pDataRep = &rlcDataReportMan;
    pDataRep->queueSize = 0;
    pDataRep->bitmap = 0;
    
    if(printTicker % 100 == 0){
        if (validStart){
            //pl_log(WARN, "MacRxDataTput, L12MAC:%lu, Mac2APP:%lu", (g_rxDataTbNoErrAccuSz<<3), (g_rxDataSduAccuSz<<3));
            //pl_log(WARN, "MacRxDataTputDetail, UmNew-%lu, AmNew-%lu, AmReTx-%lu", (g_rxDataSduAccuSz-g_rxDataSduAccuSzAm-g_rxDataSduAccuSzAmRe)<<3, (g_rxDataSduAccuSzAm<<3), (g_rxDataSduAccuSzAmRe<<3));
            g_rxDataTbNoErrAccuSz = 0;
            g_rxDataSduAccuSz = 0;
            g_rxDataSduAccuSzAm = 0;
            g_rxDataSduAccuSzAmRe = 0;

            pl_log(WARN, "MacRxTput, l1c2Mac:%lu, l1c2MacDataSdu:%lu, l1c2MacErr:%u dmaData:%lu dmaDropData:%lu dmaMac2App:%lu ",
                    g_rxMacTputInfo.l1c2MacSduLen << 3,     g_rxMacTputInfo.l1c2MacDataSduLen << 3, 
                    g_rxMacTputInfo.l1c2MacErrSduLen << 3,  g_rxMacTputInfo.macDataSduLen << 3,
                    g_rxMacTputInfo.macDropDataSduLen << 3, g_rxMacTputInfo.mac2AppDataLen << 3);
            
            pl_log(WARN, "MacRxTputDetail, UmNew-%lu, AmNew-%lu, AmReTx-%lu",
                    g_rxMacTputInfo.l1c2MacUmDataSduLen << 3, 
                    g_rxMacTputInfo.l1c2MacAmDataSduLen << 3, 
                    g_rxMacTputInfo.l1c2MacAmReDataSduLen << 3);

            memset(&g_rxMacTputInfo, 0, sizeof(rxMacTputInfo_t));


        }else{
            validStart = TRUE;
        }
    }
    printTicker++;
#endif
    pl_log(TRC, "RxMac periodic ticker");
    for (u8 i = 0; i < MAX_NODE_NUM; i++) 
    {
        drlc_am_tick_timer(&g_stDmacContext.rlcRxContext[i]);
        am_tick_timer(&g_stDmacContext.rlcLastReorderContext[i].stAmItem);
        um_tick_timer(&g_stDmacContext.rlcLastReorderContext[i].stUmItem);
    }
    for (u8 i = 0; i < MAX_NODE_NUM; i++) 
    {
        arqRptGenRxTick(i);
    }
#ifndef WIN32
    reSegSduReassembleTimeoutCheck();
#endif
#ifndef PC_TEST        
    if(cipherMode == 0)
    {
        if(pDataRep->bitmap){
            plLog(INF, "rx_mac_periodic_timer_hdl pending Q list: %u 0x%016llx",pDataRep->queueSize, pDataRep->bitmap);
        }
        for(u8 k = 0; k < pDataRep->queueSize; k++){
            u8 srcId = pDataRep->queueId[k];
            if(0 != g_stDmacContext.pendingSduToApp[nodeIdToIndex(srcId)].sduNum)
            {
                rx_send_pending_sdu_to_app(srcId);
            }
        }
     }
#endif  
    return;
}


/***************************************************************************************
* Function:     rxMacTaskEntry
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
  _NO_INSTRUMENT_  
void    rxMacTaskEntry(ul32 taskInPara)
{
    THREAD_STATS_INIT;
    u32 status;
    msg_head_struct_t msg = { 0 };

    //u32 rxMacCnt = 0;
    //u32 eventInFact = 0;

    memset(&g_rxMacTputInfo, 0, sizeof(rxMacTputInfo_t));
    reSegReassembleInit();

    /* rxMactask */
    while (1)
    {
        /* Print results.  */
        //plLog(INF, "RxMac task : %d \n", rxMacCnt++);

        //status = osalEventFlagsPend(&eventFlags1ms, BIT_MASK_GEN(taskInPara), TX_AND_CLEAR, &flagInRxMac);  //&eventInFact);
        //plLog(INF,"Task %d: eveFlag status:= %d \n", taskInPara, status);
		extern BOOL g_RxMacTaskOn;
		g_RxMacTaskOn = TRUE;

        status = osalQueuePend(&rxMacQ, &msg);
        //plLog(INF,"%s msg.msgId:%d\n", __func__, msg.msgId);
        if (status != TX_SUCCESS)
            continue;

        THREAD_STATS_ENTER(taskInPara-1);
        switch (g_stDmacContext.ucDmacState)
        {
            case DMAC_INIT:
            {

            }break;

            case DMAC_CFG_SUCC:
            {

            }break;

            case DMAC_WAIT_RA_SUCC:
            {

            }break;

            case DMAC_IDLE:
            {
                // bootstrap 10ms timer, one-shot, in dmac_idle state.
                timer10ms_macRlcBootStrap();

                plLog(DBG, "msgID = %x is received! \n", msg.msgId);
                switch (msg.msgId)
                {
                    case L1C_RX_SF_RX_IND:
                    {
                        if (msg.msgBody && (msg.length != 0))
                        {
                            //pPayloadSpecialPsch pPayloadTB1 pPayloadTB2 should be RELEASE 
                            // when l1c dmac buffer occupy release dmac copy data to MAC BUFFER 
                            dmac_handleL1cDataIndication((L1C_RX_SF_RX_IND_MSG_S*)msg.msgBody);

                        }
                        //add
                    }break;
                    case MAC_PERIODIC_TIMER_ID:
                    {                        
                        // periodic timer for RX 10ms message.
                        rx_mac_periodic_timer_hdl();
                    }break;
                    case MAC_RX_DMA_FIN_EVENT:
                    {                        
                        // handle all sdu after dma actions in one rx_sf_ind.
                        mac_rx_dma_finish_hdl(msg.srcId);
                    }break;
                    default:
                    {
                        //add
                        //
                        break;
                    }
                       
                }


            }break;

            default:
            {

            }
        }

        /*needs decide to free the msgBody block in RX or  */
        if (msg.msgBody)
        {
        #ifdef MEMORY_POOL_USED
                SYS_MEM_DEALLOC((void *)msg.msgBody);
        #else
                status = osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
                if(TX_SUCCESS == status)
                {
                plLog(TRC, "rxMac Free msgBody \n");
                    msg.msgBody = TX_NULL;
                }
                else
                {
                plLog(ERR, "rxMac Free msgBody %p status:%u \n", msg.msgBody,status);
                }
        #endif        

        }
		THREAD_STATS_EXIT(taskInPara-1);
        /* Sleep for 10 ticks.  */
        //osalTaskSleep(10);
    }

}


u8 netCfgDataInfo[100];
u8 netCtrlDataInfo_0[100];
u8 netCtrlDataInfo_1[100];
u8 arqDataInfo_0[100];
u8 arqDataInfo_1[100];
u8 srcDataBuffer[1024] = {0};
u8 destDataBuffer[1024] = {0};

/*
void deallocDlPduMem_TEST(tMac_TB_Info *pstMacDlTbInfo)
{
u32 index = 0;
    if (pstMacDlTbInfo->netCfgValidFlag)
    {

        SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pstMacDlTbInfo->stNetCfgSduInfo.pData);
    }
    
    if (pstMacDlTbInfo->netCtrlSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netCtrlSduCnt;index++)
        {
            SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pstMacDlTbInfo->astNetCtrlSduInfo[index].pData);
        }
    }

    if (pstMacDlTbInfo->netBtwDiffSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->netBtwDiffSduCnt;index++)
        {
            SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pstMacDlTbInfo->astNetBtwDiffSduInfo[index].pData);
        }
    }

    if (pstMacDlTbInfo->arqSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->arqSduCnt;index++)
        {
            SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pstMacDlTbInfo->astArqSduInfo[index].pData);

        }
    }   

    if (pstMacDlTbInfo->dataSduCnt > 0)
    {
        for (index = 0; index < pstMacDlTbInfo->dataSduCnt;index++)
        {
            SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pstMacDlTbInfo->astDataSduInfo[index].pSduHeader);
        }
    }   

}
*/
void mac_muxAsm_linkMem_UT0()
{
    tMac_TB_Info stMacUlTbInfo = {0};
    tData_Unit *pDataUnitTmp = NULL;
    tDataSduHeader DataSduHdr = {0};
    tData_Unit * pMacPduHeader = NULL;
    tData_Unit * pMacPduHeader_DL = NULL;
    u32 macPudLen = 0;
    u32 dataSduHdrLen = 0;
    tData_Unit * pMacPduHeader_old = NULL;
    tData_Unit * pMacPduHeader_DL_old = NULL;
    u8 crc1 = 0,crc2 = 0;
    u32 macPduCpyLen = 0;
    u32 length = 0;

    stMacUlTbInfo.stMacPduHdrInfo.protoVer = 11;
    stMacUlTbInfo.stMacPduHdrInfo.netType = 12;
    stMacUlTbInfo.stMacPduHdrInfo.netID = 130;
    stMacUlTbInfo.stMacPduHdrInfo.srcID = 30;
    stMacUlTbInfo.stMacPduHdrInfo.destID = 31;
    stMacUlTbInfo.stMacPduHdrInfo.dataSduFlg = 1;

    stMacUlTbInfo.netCfgValidFlag = 1;
    stMacUlTbInfo.stNetCfgSduInfo.length = 100;
    netCfgDataInfo[0] = 0x11;
    netCfgDataInfo[99] = 0x22;
    stMacUlTbInfo.stNetCfgSduInfo.pData = netCfgDataInfo;

    stMacUlTbInfo.netCtrlSduCnt = 2;
    netCtrlDataInfo_0[0] = 0x11;
    netCtrlDataInfo_0[99] = 0x22;
    stMacUlTbInfo.astNetCtrlSduInfo[0].length = 100;
    stMacUlTbInfo.astNetCtrlSduInfo[0].pData = netCtrlDataInfo_0;

    netCtrlDataInfo_1[0] = 0x11;
    netCtrlDataInfo_1[99] = 0x22;
    stMacUlTbInfo.astNetCtrlSduInfo[1].length = 100;
    stMacUlTbInfo.astNetCtrlSduInfo[1].pData = netCtrlDataInfo_1;

    stMacUlTbInfo.arqSduCnt = 2;
    tArqFeedBackSduInfo stFeedBackInfo = {0};
    stFeedBackInfo.receiveID = 5;
    stFeedBackInfo.sendID = 6;
    stFeedBackInfo.receiveWindows = 100;
    stFeedBackInfo.sduSN = 10;
    stFeedBackInfo.sduFeedBackMapNumIdx = 1;
    stFeedBackInfo.feedBackMap[0] = 0xaa;
    stFeedBackInfo.feedBackMap[1] = 0xbb;

    stMacUlTbInfo.astArqSduInfo[0].sduType = SDU_TYPE_ARQ_FEEDBACK;
    stMacUlTbInfo.astArqSduInfo[0].pData = arqDataInfo_0;
    stMacUlTbInfo.astArqSduInfo[0].length = mac_packArqSdu_lineMem(SDU_TYPE_ARQ_FEEDBACK,&stFeedBackInfo,arqDataInfo_0,100);

    tArqDiscardSduInfo stDiscardInfo = {0};
    stDiscardInfo.receiveID = 5;
    stDiscardInfo.sendID = 6;
    stDiscardInfo.discardSduSN = 100;
    stDiscardInfo.sduDiscardMapNumIdx = 1;
    stDiscardInfo.discardMap[0] = 0xaa;
    stDiscardInfo.discardMap[1] = 0xbb;

    stMacUlTbInfo.astArqSduInfo[1].sduType = SDU_TYPE_ARQ_DISCARD;
    stMacUlTbInfo.astArqSduInfo[1].pData = arqDataInfo_1;
    stMacUlTbInfo.astArqSduInfo[1].length = mac_packArqSdu_lineMem(SDU_TYPE_ARQ_DISCARD,&stDiscardInfo,arqDataInfo_1,100);

    stMacUlTbInfo.dataSduCnt = 2;
    
    dataSduHdrLen = 18;
    stMacUlTbInfo.astDataSduInfo[0].sduType = SDU_TYPE_AM_DATA;
    stMacUlTbInfo.astDataSduInfo[0].length = 100+dataSduHdrLen;
    stMacUlTbInfo.astDataSduInfo[0].pSduHeader = NULL;//SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(dataSduHdrLen);
    #if 0
    pDataUnitTmp = stMacUlTbInfo.astDataSduInfo[0].pSduHeader;
    while(pDataUnitTmp)
    {
        pDataUnitTmp->pDataSeg[0] = 0x99;
        pDataUnitTmp->pDataSeg[7] = 0x99;
        pDataUnitTmp = pDataUnitTmp->pNext;
    }
    #endif
    stMacUlTbInfo.astDataSduInfo[0].pSduData = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(stMacUlTbInfo.astDataSduInfo[0].length - dataSduHdrLen);
    pDataUnitTmp = stMacUlTbInfo.astDataSduInfo[0].pSduData;
    while(pDataUnitTmp)
    {
        pDataUnitTmp->pDataSeg[0] = 0xaa;
        pDataUnitTmp->pDataSeg[pDataUnitTmp->length - 1] = 0xbb;
        pDataUnitTmp = pDataUnitTmp->pNext;
    }
    DataSduHdr.initDestID = 5;
    DataSduHdr.macIdOptFlag = 1;
    DataSduHdr.sduFragTag = 2;
    DataSduHdr.sduSendSN = 100;
    DataSduHdr.initDestNodeMacAddr[5] = 0xaa;
    DataSduHdr.initSrcNodeMacAddr[5] = 0xbb;
    stMacUlTbInfo.astDataSduInfo[0].pSduHeader = mac_packDataSduHdr_linkMem(stMacUlTbInfo.astDataSduInfo[0].sduType,&DataSduHdr);

    dataSduHdrLen = 17;
    stMacUlTbInfo.astDataSduInfo[1].sduType = SDU_TYPE_UM_DATA;
    stMacUlTbInfo.astDataSduInfo[1].length = 100+dataSduHdrLen;
    stMacUlTbInfo.astDataSduInfo[1].pSduHeader = NULL;//SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(dataSduHdrLen);
    #if 0
    pDataUnitTmp = stMacUlTbInfo.astDataSduInfo[1].pSduHeader;
    while(pDataUnitTmp)
    {
        pDataUnitTmp->pDataSeg[0] = 0x99;
        pDataUnitTmp->pDataSeg[7] = 0x99;
        pDataUnitTmp = pDataUnitTmp->pNext;
    }
    #endif
    stMacUlTbInfo.astDataSduInfo[1].pSduData = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(stMacUlTbInfo.astDataSduInfo[1].length - dataSduHdrLen);
    pDataUnitTmp = stMacUlTbInfo.astDataSduInfo[1].pSduData;
    while(pDataUnitTmp)
    {
        pDataUnitTmp->pDataSeg[0] = 0xaa;
        pDataUnitTmp->pDataSeg[pDataUnitTmp->length - 1] = 0xbb;
        pDataUnitTmp = pDataUnitTmp->pNext;
    }
    DataSduHdr.initDestID = 5;
    DataSduHdr.macIdOptFlag = 1;
    DataSduHdr.sduFragTag = 2;
    DataSduHdr.sduSendSN = 100;
    DataSduHdr.initDestNodeMacAddr[5] = 0xaa;
    DataSduHdr.initSrcNodeMacAddr[5] = 0xbb;
    stMacUlTbInfo.astDataSduInfo[1].pSduHeader = mac_packDataSduHdr_linkMem(stMacUlTbInfo.astDataSduInfo[1].sduType,&DataSduHdr);

    stMacUlTbInfo.subFrameType = SUB_FRAME_TYPE_BCH;
    //stMacUlTbInfo.subFrameType = SUB_FRAME_TYPE_CCH;
    //stMacUlTbInfo.subFrameType = SUB_FRAME_TYPE_DCH;

    pMacPduHeader_old = pMacPduHeader = mac_ulMuxAsm_linkMem(&stMacUlTbInfo,&macPudLen);

    pMacPduHeader_DL_old = pMacPduHeader;

    while(pMacPduHeader_DL_old)
    {
        length += pMacPduHeader_DL_old->length;
        pMacPduHeader_DL_old = pMacPduHeader_DL_old->pNext;
    }

    SYS_LOCAL_MEM_ALLOC_DL_BLK_LOCK(macPudLen,pMacPduHeader_DL);
    pMacPduHeader_DL_old = pMacPduHeader_DL;

    tData_Unit *pDataUnitSrc = pMacPduHeader;
    tData_Unit *pDataUnitDest = pMacPduHeader_DL;
    u32 currSegPos = 0;
    while(pDataUnitSrc != NULL)
    {
        u8 *pdataSrc = pDataUnitSrc->pDataSeg;
        u32 dataSrcLen = pDataUnitSrc->length;
        u32 cpyLen = 0;

        while (dataSrcLen > 0 && pDataUnitDest)
        {
            if (pDataUnitDest->length > dataSrcLen + currSegPos)
            {
                memcpy(pDataUnitDest->pDataSeg + currSegPos,pdataSrc + cpyLen,dataSrcLen);
                macPduCpyLen += dataSrcLen;
                currSegPos += dataSrcLen;
                break;
            }
            
            memcpy(pDataUnitDest->pDataSeg + currSegPos,pdataSrc + cpyLen,pDataUnitDest->length - currSegPos);
            cpyLen += (pDataUnitDest->length - currSegPos);

            macPduCpyLen += (pDataUnitDest->length - currSegPos);
            
            dataSrcLen -= (pDataUnitDest->length - currSegPos);
            pDataUnitDest = pDataUnitDest->pNext;
            currSegPos = 0;
        }

        pDataUnitSrc = pDataUnitSrc->pNext;
        cpyLen = 0;
        
    }

    
    pMacPduHeader = pMacPduHeader_old;
    macPduCpyLen = 0;
    while(pMacPduHeader)
    {
        memcpy(srcDataBuffer+macPduCpyLen,pMacPduHeader->pDataSeg,pMacPduHeader->length);
        macPduCpyLen += pMacPduHeader->length;
        pMacPduHeader = pMacPduHeader->pNext;
    }

    pMacPduHeader = pMacPduHeader_DL_old;
    macPduCpyLen = 0;
    while(pMacPduHeader)
    {
        memcpy(destDataBuffer+macPduCpyLen,pMacPduHeader->pDataSeg,pMacPduHeader->length);
        macPduCpyLen += pMacPduHeader->length;
        pMacPduHeader = pMacPduHeader->pNext;
    }
#if 0
    int loop ;// = memcmp(srcDataBuffer,destDataBuffer,macPudLen);

    for (loop = 0; loop < macPudLen; loop++)
    {
        if (srcDataBuffer[loop] != destDataBuffer[loop])
            break;

        if (loop > 450)
        {
            loop = loop;
        }
    }
#endif
    crc1 = get_macPduHdrFCS_linkMem(pMacPduHeader_old,0,macPudLen);
    crc1 = crc1; //compile warning

    crc2 = get_macPduHdrFCS_linkMem(pMacPduHeader_DL_old,0,macPudLen);
    crc2 = crc2;//compile warning

    
    
    tMac_TB_Info stMacDlTbInfo = {0};
    mac_dlDeMuxAsm_linkMem(pMacPduHeader_DL_old,macPudLen,&stMacDlTbInfo);

    //deallocDlPduMem_TEST(&stMacDlTbInfo);
    

}

  _NO_INSTRUMENT_   void dumpHexData(u8 *pdata,u32 len)
{
    plLog(INF, "%s hex data begin len:%d\n", __func__,len);

    for (u32 i = 0; i < len; i++)
    {
        //plLog(INF, "%02x", pdata[i]);
        printf("%02x", pdata[i]);
    }

    plLog(INF, "\n %s hex data end\n", __func__);
}

extern tPdu_ul_dma_info gstPduUlDmaInfo;
void mac_muxAsm_lineMem_UT0()
{
    tMac_TB_Info stMacUlTbInfo = {0};

    tDataSduHeader DataSduHdr = {0};
    //tData_Unit * pMacPduHeader = NULL;
    //tData_Unit * pMacPduHeader_DL = NULL;
    //u32 macPudLen = 0;
    u32 dataSduHdrLen = 0;
    //u32 macPduCpyLen = 0;
    //u32 length = 0;
    //int result = 0;
    u8* pData = NULL;
    
    stMacUlTbInfo.stMacPduHdrInfo.protoVer = 11;
    stMacUlTbInfo.stMacPduHdrInfo.netType = 12;
    stMacUlTbInfo.stMacPduHdrInfo.netID = 130;
    stMacUlTbInfo.stMacPduHdrInfo.srcID = 30;
    stMacUlTbInfo.stMacPduHdrInfo.destID = 31;
    stMacUlTbInfo.stMacPduHdrInfo.dataSduFlg = 1;

    stMacUlTbInfo.netCfgValidFlag = 1;
    stMacUlTbInfo.stNetCfgSduInfo.length = 10;
    netCfgDataInfo[0] = NW_RANDOM_ACCESS_REQUEST;
    netCfgDataInfo[9] = 0x22;
    stMacUlTbInfo.stNetCfgSduInfo.pData = netCfgDataInfo;

    stMacUlTbInfo.netCtrlSduCnt = 2;
    netCtrlDataInfo_0[0] = NW_RANDOM_ACCESS_RESPONSE;
    netCtrlDataInfo_0[9] = 0x22;
    stMacUlTbInfo.astNetCtrlSduInfo[0].length = 10;
    stMacUlTbInfo.astNetCtrlSduInfo[0].pData = netCtrlDataInfo_0;

    netCtrlDataInfo_1[0] = NW_JOIN_IN_NW_REQUEST;
    netCtrlDataInfo_1[9] = 0x22;
    stMacUlTbInfo.astNetCtrlSduInfo[1].length = 10;
    stMacUlTbInfo.astNetCtrlSduInfo[1].pData = netCtrlDataInfo_1;

    stMacUlTbInfo.arqSduCnt = 2;
    tArqFeedBackSduInfo stFeedBackInfo = {0};
    stFeedBackInfo.receiveID = 5;
    stFeedBackInfo.sendID = 6;
    stFeedBackInfo.receiveWindows = 100;
    stFeedBackInfo.sduSN = 10;
    stFeedBackInfo.sduFeedBackMapNumIdx = 1;
    stFeedBackInfo.feedBackMap[0] = 0xaa;
    stFeedBackInfo.feedBackMap[1] = 0xbb;

    stMacUlTbInfo.astArqSduInfo[0].sduType = SDU_TYPE_ARQ_FEEDBACK;
    stMacUlTbInfo.astArqSduInfo[0].pData = arqDataInfo_0;
    stMacUlTbInfo.astArqSduInfo[0].length = mac_packArqSdu_lineMem(SDU_TYPE_ARQ_FEEDBACK,&stFeedBackInfo,arqDataInfo_0,100);

    tArqDiscardSduInfo stDiscardInfo = {0};
    stDiscardInfo.receiveID = 7;
    stDiscardInfo.sendID = 8;
    stDiscardInfo.discardSduSN = 99;
    stDiscardInfo.sduDiscardMapNumIdx = 1;
    stDiscardInfo.discardMap[0] = 0xcc;
    stDiscardInfo.discardMap[1] = 0xdd;

    stMacUlTbInfo.astArqSduInfo[1].sduType = SDU_TYPE_ARQ_DISCARD;
    stMacUlTbInfo.astArqSduInfo[1].pData = arqDataInfo_1;
    stMacUlTbInfo.astArqSduInfo[1].length = mac_packArqSdu_lineMem(SDU_TYPE_ARQ_DISCARD,&stDiscardInfo,arqDataInfo_1,100);

    stMacUlTbInfo.dataSduCnt = 2;

    #define SDU_DATA_LEN    (16)
    dataSduHdrLen = 18;
    stMacUlTbInfo.astDataSduInfo[0].sduType = SDU_TYPE_AM_DATA;
    stMacUlTbInfo.astDataSduInfo[0].length = SDU_DATA_LEN+dataSduHdrLen;
    stMacUlTbInfo.astDataSduInfo[0].pSduHeader = malloc(dataSduHdrLen);
    memset(stMacUlTbInfo.astDataSduInfo[0].pSduHeader,0x0,dataSduHdrLen);
    stMacUlTbInfo.astDataSduInfo[0].pSduData = malloc(stMacUlTbInfo.astDataSduInfo[0].length - dataSduHdrLen);
    memset(stMacUlTbInfo.astDataSduInfo[0].pSduData,0x0,stMacUlTbInfo.astDataSduInfo[0].length - dataSduHdrLen);
    stMacUlTbInfo.astDataSduInfo[0].dataLen = (stMacUlTbInfo.astDataSduInfo[0].length - dataSduHdrLen);
    pData = (u8*)(stMacUlTbInfo.astDataSduInfo[0].pSduData);
    pData[0] = 0xaa;
    pData[1] = 0xbb;
    pData[stMacUlTbInfo.astDataSduInfo[0].length - dataSduHdrLen - 1] = 0xcc;
    DataSduHdr.initDestID = 5;
    DataSduHdr.macIdOptFlag = 1;
    DataSduHdr.sduFragTag = 2;
    DataSduHdr.sduSendSN = 100;
    DataSduHdr.initDestNodeMacAddr[5] = 0xaa;
    DataSduHdr.initSrcNodeMacAddr[5] = 0xbb;
    
    stMacUlTbInfo.astDataSduInfo[0].headerLen = mac_packDataSduHdr_lineMem(stMacUlTbInfo.astDataSduInfo[0].sduType,&DataSduHdr,
                            stMacUlTbInfo.astDataSduInfo[0].pSduHeader,stMacUlTbInfo.astDataSduInfo[0].length - dataSduHdrLen);

    dataSduHdrLen = 17;
    stMacUlTbInfo.astDataSduInfo[1].sduType = SDU_TYPE_UM_DATA;
    stMacUlTbInfo.astDataSduInfo[1].length = SDU_DATA_LEN+dataSduHdrLen;
    stMacUlTbInfo.astDataSduInfo[1].pSduHeader = malloc(dataSduHdrLen);
    memset(stMacUlTbInfo.astDataSduInfo[1].pSduHeader,0x0,dataSduHdrLen);
    stMacUlTbInfo.astDataSduInfo[1].pSduData = malloc(stMacUlTbInfo.astDataSduInfo[1].length - dataSduHdrLen);
    memset(stMacUlTbInfo.astDataSduInfo[1].pSduData,0x0,stMacUlTbInfo.astDataSduInfo[1].length - dataSduHdrLen);
    stMacUlTbInfo.astDataSduInfo[1].dataLen = (stMacUlTbInfo.astDataSduInfo[1].length - dataSduHdrLen);
    
    pData = (u8*)(stMacUlTbInfo.astDataSduInfo[1].pSduData);
    pData[0] = 0xaa;
    pData[1] = 0xbb;
    pData[stMacUlTbInfo.astDataSduInfo[1].length - dataSduHdrLen - 1] = 0xdd;

    DataSduHdr.initSrcID = 4;
    DataSduHdr.initDestID = 5;
    DataSduHdr.macIdOptFlag = 1;
    DataSduHdr.sduFragTag = 2;
    DataSduHdr.sduSendSN = 99;
    DataSduHdr.initDestNodeMacAddr[5] = 0xcc;
    DataSduHdr.initSrcNodeMacAddr[5] = 0xdd;
    
    stMacUlTbInfo.astDataSduInfo[1].headerLen = mac_packDataSduHdr_lineMem(stMacUlTbInfo.astDataSduInfo[1].sduType,&DataSduHdr,
                            stMacUlTbInfo.astDataSduInfo[1].pSduHeader,stMacUlTbInfo.astDataSduInfo[1].length - dataSduHdrLen);
    
    //stMacUlTbInfo.subFrameType = SUB_FRAME_TYPE_BCH;
    //stMacUlTbInfo.subFrameType = SUB_FRAME_TYPE_CCH;
    stMacUlTbInfo.subFrameType = SUB_FRAME_TYPE_DCH;

    u8 *pduHeaderBuff = NULL;
    u32 pduHdrLen = get_macPduHeaderLen_lineMem(&stMacUlTbInfo);

    pduHeaderBuff = (u8*)malloc(pduHdrLen);
    
    mac_ulMuxAsm_lineMem(&stMacUlTbInfo,pduHeaderBuff,pduHdrLen);


    char *pPduBuffer = malloc(4096);
    tMac_TB_Info stMacDlTbInfo = {0};
    u32 cpyLen = 0;

    for (u32 index = 0; index < gstPduUlDmaInfo.pduUnitCnt; index++)
    {
        memcpy(pPduBuffer + cpyLen,gstPduUlDmaInfo.astPduSegUnit[index].pDataSeg,gstPduUlDmaInfo.astPduSegUnit[index].dataSegLen);

        cpyLen += gstPduUlDmaInfo.astPduSegUnit[index].dataSegLen;
    }

    dumpHexData((u8*)pPduBuffer,cpyLen);
    
    mac_dlDeMuxAsm_lineMem((u8*)pPduBuffer,cpyLen,&stMacDlTbInfo,0);

    free(pPduBuffer);

}


void mac_mux_UT_001()
{
extern void packDataSduHdr_UT0();
extern void packArqSduHdr_UT0();

    packDataSduHdr_UT0();
    packArqSduHdr_UT0();
    mac_muxAsm_linkMem_UT0();
}
