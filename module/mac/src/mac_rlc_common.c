#include "os_porting.h"
#include "mac_common.h"
#include "tx_mac_task.h"
#include "mac_rlc_common.h"
#include "rx_mac_task.h"
#include <assert.h>
#include "cipher.h"
#include "cipher_key.h"

#ifdef __cplusplus
extern "C" {
#endif
#ifdef WIN32
    #ifdef PC_TEST
    extern U32 ulSend2AppAmDataCount;
    extern U32 ulSend2AppUmDataCount;
    extern U32 ulSend2TxAmDataCount;
    extern U32 ulSend2TxUmDataCount;
    extern U32 ulSend2AppDataLen;
    extern U8 aucSend2AppData[2048];
    extern RX_TX_DATA_RELAY_MSG_S stRxSend2TxMsg;
    #endif
#else
 U32 ulSend2AppAmDataCount;
 U32 ulSend2AppUmDataCount;
 U32 ulSend2TxAmDataCount;
 U32 ulSend2TxUmDataCount;
 U32 ulSend2AppDataLen;
 U8 aucSend2AppData[2048];
 RX_TX_DATA_RELAY_MSG_S stRxSend2TxMsg;
#endif
extern OSAL_BLOCK_POOL         sduPool_1536;
extern OSAL_BLOCK_POOL         sduPool_rx_rlc;

extern dmacContext_t g_stDmacContext;

#undef   THIS_MODULE
#define THIS_MODULE           MODULE_RXMAC

rxMacSduStatistics_t g_rxMacSduCnt[NODE_CAPACITY + 1] = {0};
extern rxMacTputInfo_t g_rxMacTputInfo;

Rlc_Data_Report_Tti_t rlcDataReportMan = {0};

//REORDER_CONTEXT_S gstReorderContext[32];
/**********************************************************************
Function:

Description:

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_item_init(DRLC_AM_ITEM_S* pstDrlcItem)
{
    //#pragma warning(disable:4127)
    pl_memset(pstDrlcItem, 0, sizeof(DRLC_AM_ITEM_S));
    //#pragma warning(default:4127)
    pstDrlcItem->usVRMR = RLC_BIT_WINDOW_SIZE;

    drlc_am_stop_reordering(&(pstDrlcItem->stTimerReorder));
    
    return DRLC_SUCC;
}
void am_reorder_item_reset(AM_REORDER_ITEM_S* pstReorderItem, U8 ucSourceNodeId)
{
    //#pragma warning(disable:4127)
    AM_SDU_S* pstNextSdu = NULL;
    //U32 ulSduNum = 0;
    AM_SDU_S* pstCurSdu = NULL;
    AM_SDU_LIST_S* pstReorderList = &pstReorderItem->stReorderList;
    if (pstReorderList != NULL)
    {
        pstCurSdu = pstReorderList->pstHeadSdu;
        //ulSduNum = pstReorderList->ulSduNum;
    }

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
    pl_memset(pstReorderItem, 0, sizeof(AM_REORDER_ITEM_S));
    pstReorderItem->ucSourceNodeId = ucSourceNodeId;
    pstReorderItem->usVRMR = RLC_REORDER_WINDOW_SIZE;
    pstReorderItem->stTimerReorder.tmrLen = REORDERING_TIMER_DURATION;
}


void um_reorder_item_reset(UM_REORDER_ITEM_S* pstReorderItem)
{
    //#pragma warning(disable:4127)
    UM_PDU_S* pstNextPdu = NULL;
    //U32 ulPduNum = 0;
    UM_PDU_S* pstCurPdu = NULL;
    UM_PDU_LIST_S* pstReorderList = &pstReorderItem->stReorderList;
    if (pstReorderList != NULL)
    {
        pstCurPdu = pstReorderList->pstHeadPdu;
        //ulPduNum = pstReorderList->ulPduNum;
    }

    while (NULL != pstCurPdu)
    {
        pstNextPdu = pstCurPdu->pstNextPdu;
        pstReorderList->ulPduNum--;
        pstReorderList->ulDataLen -= pstCurPdu->ulPayloadLen;
        pstReorderList->pstHeadPdu = pstNextPdu;
        if (NULL == pstReorderList->pstHeadPdu)
        {
            //list is null after delete
            pstReorderList->pstTailPdu = NULL;
        }
        // boris: internal memory release for zero copy.
        if(pstCurPdu->pucPayload){
            rxMacMemoryRelease(pstCurPdu->pucPayload);
        }
        pl_l2_free_dl(pstCurPdu);

        /*update current pdu*/
        pstCurPdu = pstNextPdu;
    }
    pl_memset(pstReorderItem, 0, sizeof(UM_REORDER_ITEM_S));
    pstReorderItem->usVRUL = L2_DIFF_MOD(pstReorderItem->usVRUH, RLC_REORDER_WINDOW_SIZE_UM, RLC_BIT_SN_MODULUS_UM);
    pstReorderItem->stTimerReorder.tmrLen = REORDERING_TIMER_DURATION_UM;
}

#ifndef WIN32
void debug_for_loss_sduSrcSn(U8 ucNodeId, U8 ucDataType, u16 srcSn)
{
    if (!ucNodeId || ucNodeId > NODE_CAPACITY)
    {
        plLog(ERR, "Invalid NodeId %u, support 0~%u", ucNodeId, NODE_CAPACITY);
        return;
    }

    static u16 lastUmSrcSn[NODE_CAPACITY+1] = {[0 ... NODE_CAPACITY] = 0xFFFF};
    static u16 lastAmSrcSn[NODE_CAPACITY+1] = {[0 ... NODE_CAPACITY] = 0xFFFF};
    u16 lossSduSrcSn = 0;

    if (RLC_UM_MODE == ucDataType)
    {
        if ((0xFFFF == lastUmSrcSn[ucNodeId] && srcSn == 0) ||      // 初始状态
            (srcSn == lastUmSrcSn[ucNodeId] + 1) ||                 // 连续+1
            (srcSn == 0 && lastUmSrcSn[ucNodeId] == 1023))          // 循环1023→0
        {
            g_rxMacSduCnt[ucNodeId].totalUmSduSrcSn++;
        }
        else
        {
            // 计算丢包数量
            if (0xFFFF == lastUmSrcSn[ucNodeId])
            {
                lossSduSrcSn = srcSn;
            }
            else
            {
                lossSduSrcSn = L2_DIFF_MOD(srcSn, lastUmSrcSn[ucNodeId], RLC_BIT_SN_MODULUS);
            }

            // 累计统计
            g_rxMacSduCnt[ucNodeId].totalUmLossSduSrcSn += lossSduSrcSn;
            g_rxMacSduCnt[ucNodeId].totalUmSduSrcSn += lossSduSrcSn;

            // 丢包日志（对齐你原版格式）
            plLog(ERR, "NODE[%u] UM sduSrcSn IS DISCONTINUOUS: lastSn:%u, newSn:%u lossSn:%u totalSn:%u totalLossSn:%u",
                  ucNodeId, lastUmSrcSn[ucNodeId], srcSn, lossSduSrcSn,
                  g_rxMacSduCnt[ucNodeId].totalUmSduSrcSn,
                  g_rxMacSduCnt[ucNodeId].totalUmLossSduSrcSn);
        }

        // 更新最后SN
        lastUmSrcSn[ucNodeId] = srcSn;
    }
    else
    {
        // ==================== AM 模式 ====================
        if ((0xFFFF == lastAmSrcSn[ucNodeId] && srcSn == 0) ||      // 初始状态
            (srcSn == lastAmSrcSn[ucNodeId] + 1) ||                 // 连续+1
            (srcSn == 0 && lastAmSrcSn[ucNodeId] == 1023))          // 循环1023→0
        {
            g_rxMacSduCnt[ucNodeId].totalAmSduSrcSn++;
        }
        else
        {
            // 计算丢包数量
            if (0xFFFF == lastAmSrcSn[ucNodeId])
            {
                lossSduSrcSn = srcSn;
            }
            else
            {
                lossSduSrcSn = L2_DIFF_MOD(srcSn, lastAmSrcSn[ucNodeId], RLC_BIT_SN_MODULUS);
            }

            // 累计统计
            g_rxMacSduCnt[ucNodeId].totalAmLossSduSrcSn += lossSduSrcSn;
            g_rxMacSduCnt[ucNodeId].totalAmSduSrcSn += lossSduSrcSn;

            // 丢包日志（对齐你原版格式）
            plLog(ERR, "NODE[%u] AM sduSrcSn IS DISCONTINUOUS: lastSn:%u, newSn:%u lossSn:%u totalSn:%u totalLossSn:%u",
                  ucNodeId, lastAmSrcSn[ucNodeId], srcSn, lossSduSrcSn,
                  g_rxMacSduCnt[ucNodeId].totalAmSduSrcSn,
                  g_rxMacSduCnt[ucNodeId].totalAmLossSduSrcSn);
        }

        // 更新最后SN
        lastAmSrcSn[ucNodeId] = srcSn;
    }

    return;
}

#endif
#if 0

void debug_for_loss_sduSn(U8 ucDataType, u16 sduSn)
{
    static u16 lastUmSduSn = 0xFFFF;
    static u16 lastAmSduSn = 0xFFFF;
    u16 lossSduSn = 0;
        
    if(RLC_UM_MODE == ucDataType){
        if((0 == sduSn && lastUmSduSn == 1023) || (sduSn == lastUmSduSn + 1) || (0xFFFF == lastUmSduSn && 0 == sduSn))
        {
            g_rxMacSduCnt.totalUmSduSn++;
        }
        else
        {
            if(0xFFFF == lastUmSduSn)
            {
                lossSduSn = sduSn; 
            }
            else
            { 
                lossSduSn = L2_DIFF_MOD(sduSn, lastUmSduSn, RLC_BIT_SN_MODULUS);                
            }
            
            g_rxMacSduCnt.totalUmLossSduSn += lossSduSn;
            g_rxMacSduCnt.totalUmSduSn += lossSduSn;
            
            plLog(ERR, "UM sduSn IS DISCONTINUOUS: lastSn:%u, newSn:%u lossSn:%u totalSn:%u totalLossSn:%u", 
                    lastUmSduSn, sduSn, lossSduSn, g_rxMacSduCnt.totalUmSduSn, g_rxMacSduCnt.totalUmLossSduSn);
        }

        lastUmSduSn = sduSn;
    }
    else{
        if((0 == sduSn && lastAmSduSn == 1023) || (sduSn == lastAmSduSn + 1) || (0xFFFF == lastAmSduSn && 0 == sduSn))
        {
            g_rxMacSduCnt.totalAmSduSn++;
        }
        else
        {
            if(0xFFFF == lastAmSduSn)
            {
                lossSduSn += sduSn; 
            }
            else
            { 
                lossSduSn += L2_DIFF_MOD(sduSn, lastAmSduSn, RLC_BIT_SN_MODULUS);                
            }
            
            g_rxMacSduCnt.totalAmLossSduSn += lossSduSn;
            g_rxMacSduCnt.totalAmSduSn += lossSduSn;
            
            plLog(ERR, "AM sduSn IS DISCONTINUOUS: lastSn:%u, newSn:%u lossSn:%u totalSn:%u totalLossSn:%u", 
                lastAmSduSn, sduSn, lossSduSn, g_rxMacSduCnt.totalAmSduSn, g_rxMacSduCnt.totalAmLossSduSn);
        }
        
        lastAmSduSn = sduSn;
    }

    return;
}
#endif
void rx_save_sdu_to_pending_list(U8* pucPayload, U16 usSdulen, U8 ucSourceNodeId, U8 ucDataType, u16 srcSn)
{
    RX_APP_SDU_RX_IND_S *psduPendingList = NULL;
    SDU_INFO_S          *psduInfo        = NULL;
    Rlc_Data_Report_Tti_t* pDataRep = &rlcDataReportMan;
    const u64 c_nodeIdMsk = 0x0000000000000001;
    u8 addSrcId = 0;

#ifndef WIN32
    debug_for_loss_sduSrcSn(ucSourceNodeId, ucDataType, srcSn);
#endif
    if(ucSourceNodeId <= 32 && ucSourceNodeId >= 1){
        if (!(pDataRep->bitmap & (c_nodeIdMsk << ucSourceNodeId))){
            // no record in the database. keep it in bitmap.
            pDataRep->bitmap |= c_nodeIdMsk << ucSourceNodeId;
            pDataRep->queueId[pDataRep->queueSize++] = ucSourceNodeId;
            addSrcId = ucSourceNodeId;
        }
    }
    psduPendingList = &g_stDmacContext.pendingSduToApp[nodeIdToIndex(ucSourceNodeId)];

    psduInfo = &psduPendingList->sduInfo[psduPendingList->sduNum];

    psduInfo->ucDataType     = ucDataType;
    psduInfo->ucSourceNodeId = ucSourceNodeId;
    psduInfo->ulReqDataLen   = usSdulen;
    psduInfo->srcSn          = srcSn;
    psduInfo->pData          = pucPayload;

    psduPendingList->sduNum++;

    g_rxMacTputInfo.mac2AppDataLen += usSdulen;

    if(addSrcId !=0){
        plLog(INF, "rx_save_sdu_to_pending_list: %d, %d, %d, %d, %d, 0x%016llx", 
            ucDataType, 
            ucSourceNodeId, 
            usSdulen, 
            srcSn,  
            psduPendingList->sduNum,
            pDataRep->bitmap);
    }
    if(DATA_SDU_MAX_COUNT == psduPendingList->sduNum)
    {
        rx_send_pending_sdu_to_app(ucSourceNodeId);
    }

    return;

}

void rx_send_pending_sdu_to_app(U8 ucSourceNodeId)
{
    RX_APP_SDU_RX_IND_S *psduPendingList = NULL;
    RX_APP_SDU_RX_IND_S *pstRxAppDataInd = NULL;
    int                  status          = TX_SUCCESS;
    
    psduPendingList =  &g_stDmacContext.pendingSduToApp[nodeIdToIndex(ucSourceNodeId)];

    if(TX_SUCCESS != osalBlockGetApi((void**)&pstRxAppDataInd, MSG_BLOCK, sizeof(RX_APP_SDU_RX_IND_S), 0, __func__, __LINE__)){
        plLog(ERR, "RxAppDataInd FailAlloc,0x%x", pstRxAppDataInd);

        for (int i = 0; i < psduPendingList->sduNum; i++) {
            rxMacMemoryRelease(psduPendingList->sduInfo[i].pData);
            
            plLog(ERR, "%s:abandon sdu:%d", __func__,psduPendingList->sduInfo[i].srcSn);
        }
    }
    memcpy(pstRxAppDataInd, psduPendingList,sizeof(RX_APP_SDU_RX_IND_S));
    
    status = ps_SendMsg(MAC_RX_TASK_ID, RX_APP_SDU_RX_IND, APP_TASK_ID, (u32*)pstRxAppDataInd, sizeof(RX_APP_SDU_RX_IND_S));
    
    plLog(DBG, "rx_send_pending_sdu_to_app:ucSourceNodeId: %d, SDU NUM: %d, status: %d", ucSourceNodeId, pstRxAppDataInd->sduNum, status);

    if(TX_SUCCESS != status){
        plLog(ERR, "RxAppDataInd FailSend,0x%x", pstRxAppDataInd);
        for (int i = 0; i < psduPendingList->sduNum; i++) {
            rxMacMemoryRelease(psduPendingList->sduInfo[i].pData);
            plLog(ERR, "%s:abandon sdu:%d", __func__,psduPendingList->sduInfo[i].srcSn);
        }
    }

    memset(psduPendingList, 0, sizeof(RX_APP_SDU_RX_IND_S));
        
    return;
}

    void rx_send_sdu_to_app(U8* pucPayload, U16 usSdulen, U8 ucSourceNodeId, U8 ucDataType, u16 srcSn)
    {
        //U16               usRslt = DRLC_SUCC;
        RX_APP_DATA_SEND_IND_MSG_S *pstRxAppDataInd = NULL;
#ifndef WIN32
#if RX_MAC_APP_DATA_IND_PRINT
        u8  myNodeId = get_own_node_id();
#endif
#endif
        int status = TX_SUCCESS;
		if(TX_SUCCESS == osalBlockGetApi((void**)&pstRxAppDataInd, MSG_BLOCK, sizeof(RX_APP_DATA_SEND_IND_MSG_S), 0, __func__, __LINE__))
        {
            // boris, zero copy change: memory alloc
            #if 0
			status = osalBlockGetApi((void**)&(pstRxAppDataInd->pData), SDU_BLOCK, usSdulen, 0, __func__,__LINE__);
            if (status != TX_SUCCESS)
            {
                //assert(0);
                plLog(ERR,"Get msg buffer fail! %u \n", status);
				if(osalBlockPutApi(pstRxAppDataInd,__func__,__LINE__) != TX_SUCCESS)
                {
                    plLog(FATAL, "Free msg buffer is error! \n");
				}
				return;				
            }
	      #endif
            //pstRxAppDataInd->pData = pl_malloc(usSdulen);
            //pl_memcpy(pstRxAppDataInd->pData, pucPayload, usSdulen);

            // boris, zero copy change: pl_memcpy
#if 0
            	pl_memcpy(pstRxAppDataInd->pData, pucPayload, usSdulen);
#endif
			pstRxAppDataInd->pData = pucPayload;
			// disable data validate by default. enable it when data debug is required.
        #if 0
            validateDataBuff(pstRxAppDataInd->pData, usSdulen);
        #endif
            pstRxAppDataInd->ulReqDataLen = usSdulen;
            pstRxAppDataInd->ucSourceNodeId = ucSourceNodeId;
            pstRxAppDataInd->srcSn = srcSn;
#ifdef PC_TEST
            ulSend2AppDataLen = pstRxAppDataInd->ulReqDataLen;
            pl_memcpy(aucSend2AppData, pstRxAppDataInd->pData, pstRxAppDataInd->ulReqDataLen);
#endif
            if(RLC_AM_MODE == ucDataType) {
                status = ps_SendMsg(MAC_RX_TASK_ID, RX_APP_AM_SDU_RX_IND, APP_TASK_ID, 
                    (u32*)pstRxAppDataInd, sizeof(RX_APP_DATA_SEND_IND_MSG_S));
	            if (status == 0)
	            {
	                ulSend2AppAmDataCount++;
	            }
	            else
	            {
	                plLog(ERR, "RxAppDataInd AmFailSend,0x%x", pucPayload);
					
	                rxMacMemoryRelease(pucPayload);				
	            }	
            }else {
                status = ps_SendMsg(MAC_RX_TASK_ID, RX_APP_UM_SDU_RX_IND, APP_TASK_ID,
                    (u32*)pstRxAppDataInd, sizeof(RX_APP_DATA_SEND_IND_MSG_S));
                if (status == 0)
                {
                    ulSend2AppUmDataCount++;
                }
                else
                {
                    plLog(ERR, "RxAppDataInd UmFailSend,0x%x", pucPayload);
					
                    rxMacMemoryRelease(pucPayload);
                }

            }
#ifndef WIN32
#if RX_MAC_APP_DATA_IND_PRINT
            plLog(RX_MAC_SYS_DBG_LVL, "RxAppDataInd: S-ID: %u, D-ID: %u, Len: %u, S-SN: %u\n", ucSourceNodeId, myNodeId, usSdulen, srcSn);
#endif
#endif
        }else{
            // boris: zero copy
            // memory leak protection.
			// TODO: add some warning prints
            plLog(ERR, "RxAppDataInd FailAlloc,0x%x", pstRxAppDataInd);
            rxMacMemoryRelease(pucPayload);
        }
    }
    void rx_send_data_to_tx(
	    U8* pucPayload, U16 usSdulen,
	    PDU_HEAD_S *stPduHead, 
	    U8 ucDataType)
    {

		pl_log(DBG, "relay sdu 1: I-SID %d I-DID %d ISN %d SN %d hops %d-%d Len %d",
                stPduHead->ucSourceNodeId, stPduHead->ucTarNodeId, stPduHead->usOrgSN, 
                stPduHead->usPduSN, stPduHead->ucRouteHopMax,stPduHead->ucRouteHopRemains, usSdulen);	
        // U8* pucTxData = NULL;
        if (stPduHead->ucRouteHopRemains <= 1) {
            pl_log(ERR, "%s: remain route hop is %d, discard!", __FUNCTION__, stPduHead->ucRouteHopRemains);
			// boris, zero copy change
            // memory leak protection, just drop the stored data.
            rxMacMemoryRelease(pucPayload);
            return;
        }

        if(0 == addRelaySduDataToSduaPendingList(ucDataType, stPduHead, usSdulen, pucPayload))
        {
            //rx put the data to tx buffer
            if(SDU_TYPE_AM_DATA == ucDataType)
            {
                ulSend2TxAmDataCount++;
            }
            else
            {
                ulSend2TxUmDataCount++;
	        }
#ifdef WIN32
            stRxSend2TxMsg.initDestID = stPduHead->ucTarNodeId;
            pl_memcpy(stRxSend2TxMsg.initDestNodeMacAddr,
                stPduHead->aucDestNodeMacAddr,
                MAC_ADDRESS_LENGTH);
            stRxSend2TxMsg.initSendSduSN = stPduHead->usOrgSN;
            stRxSend2TxMsg.initSrcID = stPduHead->ucSourceNodeId;
            pl_memcpy(stRxSend2TxMsg.initSrcNodeMacAddr,
                stPduHead->aucSrcNodeMacAddr,
                MAC_ADDRESS_LENGTH);
            stRxSend2TxMsg.macIdOptFlag = stPduHead->ucMacOpt;
            stRxSend2TxMsg.payloadLen = usSdulen;
            // boris, zero copy change
            stRxSend2TxMsg.pucPayload = pucPayload;
            stRxSend2TxMsg.routeHopMax = stPduHead->ucRouteHopMax;
            stRxSend2TxMsg.routeHopRemains = stPduHead->ucRouteHopRemains;
            stRxSend2TxMsg.sduType = ucDataType;

#endif            
        }
        else
        {
            // boris, zero copy change
            // memory leak protection, just drop the stored data.
			// TODO: add warning prints.
            pl_log(RX_MAC_SYS_DBG_LVL, "free relay sdu: I-SID %d I-DID %d ISN %d SN %d fi %d hops %d-%d Len %d",
                    stPduHead->ucSourceNodeId, stPduHead->ucTarNodeId, stPduHead->usOrgSN, 
                    stPduHead->usPduSN, stPduHead->ucSduFragTag, stPduHead->ucRouteHopMax,stPduHead->ucRouteHopRemains, usSdulen);   
            rxMacMemoryRelease(pucPayload);//can_not_be_covered
        }
    }

void rx_send_arq_feedback_to_tx(
			tArqFeedBackSduInfo *pstArqFeedBackInfo)
{
	RX_TX_ARQ_FEEDBACK_MSG_S *pstMsg = {0};
	
	if(TX_SUCCESS == osalBlockGetApi((void**)&pstMsg, MSG_BLOCK, sizeof(RX_TX_ARQ_FEEDBACK_MSG_S), 0, __func__, __LINE__))
      {
          pstMsg->sendID = pstArqFeedBackInfo->sendID;
          pstMsg->receiveID = pstArqFeedBackInfo->receiveID;
          pstMsg->sduSN = pstArqFeedBackInfo->sduSN;
          pstMsg->sduFeedBackMapNumIdx = pstArqFeedBackInfo->sduFeedBackMapNumIdx;
          // Hijack these 2 bit domain to indicate mac data token to complete mac reset proc. [boris]
          pstMsg->receiveWindows = pstArqFeedBackInfo->receiveWindows;
          pstMsg->rsv= pstArqFeedBackInfo->rsv;
          pl_memcpy(pstMsg->feedBackMap, pstArqFeedBackInfo->feedBackMap,32 * sizeof(u16));
          int status = ps_SendMsg(MAC_RX_TASK_ID, RX_TX_ARQ_FEEDBACK_MSG, MAC_TX_TASK_ID, 
              (u32*)pstMsg, sizeof(RX_TX_ARQ_FEEDBACK_MSG_S));
		  if(TX_SUCCESS != status)
		  {
              plLog(ERR,"Fail to sent RX_TX_ARQ_FEEDBACK_MSG ! \n");
		  }
	}
}


    /**********************************************************************
    Function:
        drlc_recv_data_proc
    Description:
        This function used to process received data from DMAC,
        and it is called by rxd.cpp
    Input:
        U8        *pucPduData: point to received RLC PDU,this buffer is  from
                                        DMAC's ring buffer, no necessary to free here
        U32        ulPduLen: received PDU length
        U8        ucType:    UM/AM/TM
    Output:
        none
    Return:
        DRLC_SUCC
        DRLC_ERR_NULL_PDU
        DRLC_ERR_ZERO_PDU_LEN
        DRLC_ERR_INVALID_MODE
    Others:
    ************************************************************************/
    U16 drlc_recv_data_proc(
        U8* pucPduData,
        U32   ulPduLen,
        U8    ucType,
        DRLC_CONTEXT_S* pRlcContext,
        tDataSduHeader stDataSduHdr)
    {
        U16                 usRslt = DRLC_SUCC;
        reSegSduItem_t      *pRestructuredSdu = NULL;
        if (NULL == pucPduData)
        {
            pl_log(FATAL, "NULL PDU received!");
            return DRLC_ERR_NULL_PDU;
        }

        if (ulPduLen < RLC_PDU_MIN_LEN)
        {
            pl_log(FATAL, "receive too small um pdu len[%d]", ulPduLen);
            return DRLC_ERR_PDU_LEN;
        }
        switch (ucType)
        {
        case RLC_UM_MODE:
        {
            if(stDataSduHdr.reSegFI)
            {
                pRestructuredSdu = reSegSduReassembleData(&stDataSduHdr, pucPduData, ulPduLen, 1);
                if(NULL == pRestructuredSdu)
                {
                    return usRslt;
                }
                else
                {
                    usRslt = drlc_um_data_proc(pRestructuredSdu->pSduData, pRestructuredSdu->totalLen, pRestructuredSdu->sduhead);
                    if (DRLC_SUCC != usRslt)
                    {
                        pl_log(FATAL, "%s: UM PDU handling ERROR, reseg restore [%d]", __FUNCTION__, usRslt);
                        rxMacMemoryFree(pRestructuredSdu->pSduData, __func__, __LINE__);                        
                    }
                    freeReSegSduItem(pRestructuredSdu);
                    return DRLC_SUCC;
                }
            }
            else
            {
                usRslt = drlc_um_data_proc(pucPduData, ulPduLen, stDataSduHdr);
                if (DRLC_SUCC != usRslt)
                {
                    pl_log(FATAL, "%s: UM PDU handling ERROR, [%d]", __FUNCTION__, usRslt);
                    return usRslt;
                }
            }

            break;
        }

        case RLC_AM_MODE:
        {
            usRslt = drlc_am_data_proc(&(pRlcContext->stDrlcAmItem), pucPduData, ulPduLen, stDataSduHdr);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(FATAL, "%s: AM PDU handling ERROR, EC[%d]", __FUNCTION__, usRslt);

                return usRslt;
            }
            break;
        }

        default:
            pl_log(FATAL, "%s: error RLC mode[%d]", __FUNCTION__, ucType);
            return DRLC_ERR_INVALID_MODE;
        }
        return DRLC_SUCC;
    }  

/**********************************************************************
Function:
    drlc_recv_data_token_hdl
Description:
    This function is for checking and flushing corresponding AM entity adaptively.
Input:
    U32        srcID, check corresponding AM list
    U32        dataToken, check dataToken is the same as the one stored in local database,
                 if not, reset local AM list, flush data to last reorder. update new data token.
Output:
    none
Return:
    none
Others:
************************************************************************/
u8 drlc_recv_data_token_hdl(u32 srcID, u32 dataToken){
    u32 srcNodeIndex = nodeIdToIndex(srcID);
    DRLC_CONTEXT_S* pRlcContext = &(g_stDmacContext.rlcRxContext[srcNodeIndex]);
    const u32 DATA_TOKEN_MSK = 0xFFFF;
    if (pRlcContext->dataToken == dataToken){
        return SUCCESS;
    }else if ((dataToken & DATA_TOKEN_MSK) == 0 && (pRlcContext->dataToken & DATA_TOKEN_MSK) == 0xFFFF){
        pl_log(WARN, "MacAmReset, TokenOverFlow, SID:%u, CurrT:%d, IncomeT:%d", srcID, pRlcContext->dataToken, dataToken);
    }else if(dataToken < pRlcContext->dataToken){
        if((((dataToken + 1) ^ pRlcContext->dataToken) & DATA_TOKEN_MSK) == 0)
            pl_log(WARN, "MacAmReset, PotentialTokenJitter, SID:%u, CurrT:%d, IncomeT:%d", srcID, pRlcContext->dataToken, dataToken);
        else
            pl_log(WARN, "MacAmReset, TokenUntrusted, SID:%u, CurrT:%d, IncomeT:%d", srcID, pRlcContext->dataToken, dataToken);
        return FAIL;
    }
    // local dataToken is not the same as the dataToken from air, need to flush and reset the queue locally.
    // currently, only AM use this sidecar signalling, but it also can be expanded to um reset. due to the re-ordering mechanism
    // UM has its own data purge mechanism, so, it is not that urgent to do so in UM.
    pl_log(ERR, "MacAmReset, SID:%u, CurrT:%d, IncomeT:%d", srcID, pRlcContext->dataToken, dataToken);
    
    drlc_am_adaptive_reset(pRlcContext, dataToken);
    return SUCCESS;
}

#ifndef WIN32
void* rx_rlc_malloc(u16 len){
    void* p = NULL;
    int status = TX_SUCCESS;
    if(len){
        status = osalBlockGetApi((void **)&p, RXMAC_RLC_BLOCK, len, 0, __func__, __LINE__);
    }
    return (status == TX_SUCCESS) ? ((void*)p) : NULL;
}

void rx_rlc_free(void* p){
	if ((void*)p != TX_NULL) {
		osalBlockPutApi((void*)p, __func__, __LINE__);
	}
}
#endif
#ifdef __cplusplus
}
#endif
