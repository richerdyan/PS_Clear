#include "mac_rlc_common.h"
#include "rx_mac_task.h"
#include "tx_mac_data_task.h"

#ifdef __cplusplus
//extern "C" {
#endif

#undef   THIS_MODULE
#define THIS_MODULE           MODULE_RXMAC

extern dmacContext_t g_stDmacContext;
extern unsigned      char cipherMode;

U16 drlc_um_pdu_check_validity(
    tDataSduHeader stDataSduHdr,
    U32 ulPduLen,
    UM_PDU_HEAD_S* pstPduInfo,
    PDU_HEAD_S*    pstPduHead)
{
    /*minimum value of data pdu is RLC_PDU_10BIT_FIXED_HDR_LEN+1*/
    // boris: zero copy, ulPduLen is pure sdu data payload now, so the length will be > 0 should be fine.
    // if (ulPduLen <= RLC_PDU_FIXED_UM_HDR_LEN)
    if (ulPduLen == 0)
    {
        pl_log(ERR, "%s: receive invalid"
            "UM pdu, pdu len=%d", __FUNCTION__, ulPduLen);
        return DRLC_ERR_PDU_LEN;
    }
    //print the info of sdu seq.
#ifndef PC_TEST
    pl_log(DBG, "umck: i-sid %d i-did %d isn %ld, sn %d, sduFrag %d realyReseg %d %d %d %d cipherInfo %d %d Len %d ",
        stDataSduHdr.initSrcID, stDataSduHdr.initDestID, stDataSduHdr.initSendSduSN, stDataSduHdr.sduSendSN,
        stDataSduHdr.sduFragTag, stDataSduHdr.reSegFI, stDataSduHdr.reSegLastFlag, stDataSduHdr.reSegOffSet, 
        stDataSduHdr.reSegOrgSduPayLen, stDataSduHdr.cipherFlag, stDataSduHdr.cipherInfo, stDataSduHdr.sduDataLen);
#else
    pl_log(INF, "umck: ISN %ld, SN %ld I-DID %ld, sduFrag %d Len %ld",
            stDataSduHdr.initSendSduSN, stDataSduHdr.sduSendSN, stDataSduHdr.initDestID, stDataSduHdr.sduFragTag, ulPduLen);
#endif

    pstPduHead->ucRouteHopMax = (U8)stDataSduHdr.routeHopMax;
    pstPduHead->ucRouteHopRemains = (U8)stDataSduHdr.routeHopRemains;
    pstPduHead->ucSourceNodeId = (U8)stDataSduHdr.initSrcID;
    pstPduHead->ucTarNodeId = (U8)stDataSduHdr.initDestID;
    pstPduHead->usOrgSN = (U16)stDataSduHdr.initSendSduSN;
    pstPduHead->usPduSN = (U16)stDataSduHdr.sduSendSN;
    pstPduHead->ucSduFragTag = (U8)stDataSduHdr.sduFragTag;
    pstPduHead->ucMacOpt = (U8)(stDataSduHdr.macIdOptFlag);
    pstPduHead->ucPriority = (U8)(stDataSduHdr.priority);
    pstPduHead->ucCipherFlag = (U8)(stDataSduHdr.cipherFlag);
    pstPduHead->ucCipherInfo = stDataSduHdr.cipherInfo;
    pstPduHead->usSdulen = (U16)(ulPduLen);
    pstPduHead->ulHeadLen = GET_MAC_HEADER_SDU_LEN(stDataSduHdr.macIdOptFlag, stDataSduHdr.cipherFlag, stDataSduHdr.reSegFI);    
    pl_memcpy(pstPduHead->aucDestNodeMacAddr, stDataSduHdr.initDestNodeMacAddr, MAC_ADDRESS_LENGTH);
    pl_memcpy(pstPduHead->aucSrcNodeMacAddr, stDataSduHdr.initSrcNodeMacAddr, MAC_ADDRESS_LENGTH);
    // pstPduHead->ucRouteHopMax = stDataSduHdr.routeHopMax;
    // pstPduHead->ucRouteHopRemains = stDataSduHdr.routeHopRemains;
    // pstPduHead->ucMacOpt = (U8)(stDataSduHdr.macIdOptFlag);

    pstPduInfo->ucSourceNodeId = (U8)stDataSduHdr.initSrcID;
    pstPduInfo->ucTarNodeId = (U8)stDataSduHdr.initDestID;
    pstPduInfo->usOrgSN = (U16)stDataSduHdr.initSendSduSN;//lint !e835
    pstPduInfo->usPduSN = (U16)stDataSduHdr.sduSendSN;
    pstPduInfo->usSdulen = (U16)(ulPduLen);
    pstPduInfo->ucSduFragTag = (U8)stDataSduHdr.sduFragTag;    
    pstPduInfo->ucPriority = (U8)(stDataSduHdr.priority);
    pstPduInfo->ucCipherFlag = (U8)(stDataSduHdr.cipherFlag);
    pstPduInfo->ucCipherInfo = stDataSduHdr.cipherInfo;
    pstPduInfo->ucRouteHopMax = stDataSduHdr.routeHopMax;
    pstPduInfo->ucRouteHopRemains= stDataSduHdr.routeHopRemains;
   
    pstPduInfo->ulHeadLen = GET_MAC_HEADER_SDU_LEN(stDataSduHdr.macIdOptFlag, stDataSduHdr.cipherFlag, 0);
    // TODO:Boris, need to check comments below.
    // [SON Mark], boris: original sdu supported length in LTE is much larger,  8190
    if (pstPduInfo->usSdulen > RLC_MAX_SDU_LEN)
    {
        pl_log(ERR, "%s: error sdu length[%d]", __FUNCTION__, pstPduInfo->usSdulen);
        return DRLC_ERR_SDU_LEN_FAIL;
    }
    return DRLC_SUCC;
}
/**********************************************************************
Function: um_start_reordering 

Description: reorder timer handling when a PDU placed in repection buffer

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
  _NO_INSTRUMENT_   void um_start_reordering(TIMER_CONTEXT_S *pTmr)
{ 
    pTmr->tmrTick10ms = 0;
    pTmr->tmrLen      = REORDERING_TIMER_DURATION_UM;
    pTmr->runFlag = TIMER_TRUE;
}


/**********************************************************************
Function: um_stop_reordering 

Description: reorder timer handling when a PDU placed in repection buffer

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
  _NO_INSTRUMENT_   void um_stop_reordering(TIMER_CONTEXT_S *pTmr)
{ 
    pTmr->runFlag = TIMER_FALSE;
    pTmr->tmrTick10ms = 0;
}


/**********************************************************************
Function: um_tick_timer 

Description: reorder timer handling when a PDU placed in repection buffer

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
  _NO_INSTRUMENT_  
void um_tick_timer(UM_REORDER_ITEM_S* pstUmReorderItem)
{ 
    /*tick all rlc timer */
    if( pstUmReorderItem->stTimerReorder.runFlag == TIMER_TRUE)
    {
        pstUmReorderItem->stTimerReorder.tmrTick10ms += RE_ORDER_TIM_INTV;
    }
    if (pstUmReorderItem->stTimerReorder.tmrTick10ms >= pstUmReorderItem->stTimerReorder.tmrLen)
    {
        pl_log(INF, "UM reorder timer Expired, Triggering UM reordering");
        um_reordering_t_expire(pstUmReorderItem);
    }
}

// boris: zero memcpy for data payload and exepctional cases, flushing is dangerous because list is already
//         in a abnormal status. This is the last action that we do not want to do.
void flush_um_reorder_list(UM_PDU_LIST_S*  p){
    UM_PDU_S* pCur = NULL;
    UM_PDU_S* pNxt = NULL;
    if(!p){
        return;
    }
    if(!p->pstHeadPdu){
        return;
    }
    // logging behavior
    pl_log(ERR, "Flushing um reorder list in exception handle, please check system status.");

    pCur = p->pstHeadPdu;
    while(pCur)
    {
        pNxt = pCur->pstNextPdu;
        // payload release
        rxMacMemoryRelease(pCur->pucPayload);
        // node release.
        pl_l2_free_dl(pCur);
        pCur = pNxt;
    }
    p->pstHeadPdu = NULL;
    return;
}

/**********************************************************************
Function:

Description:
    把重组出的RLC SDU保存.
Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 um_sdu_save(
    UM_REORDER_ITEM_S *pstUmDrlcItem,
    U8* pucData,
    U16 usDataLen)
{        
    pstUmDrlcItem->stRlcSduInfo.usRlcSduLen = usDataLen;
    // boris: just pointer passing. either from new incoming data, or from reasmbled data.
    // btw: after reasmbled, the reasmbled control element will be NULLed. the ownership 
    //        of the reasmbled data will be passed to pstDrlcItem->stRlcSduInfo.pucRlcSdu
    pstUmDrlcItem->stRlcSduInfo.pucRlcSdu = pucData;
    
    return DRLC_SUCC;
}


/**********************************************************************
Function: 
    
Description: 
    新解出的部分SDU拷贝到BUFF中此SDU的前面部分之后.
Input:
     
Output:
    
Return: 
    DRLC_SUCC
Others:        
************************************************************************/
U16 um_buff_reasmb_sdu_combine(UM_REORDER_ITEM_S *pstUmItem,          U8 *pucSduData, U16 usSduDataLen)
{
    U16 usSrcReasmbSduLen = 0;
   
    usSrcReasmbSduLen = pstUmItem->usReasmbSduLen;

    pstUmItem->usReasmbSduLen += usSduDataLen;

    if (pstUmItem->usReasmbSduLen > RLC_MAX_MALLOC_SDU_LEN)
    {
        pl_log(ERR, "%s: error reasmblen = %d", __FUNCTION__, pstUmItem->usReasmbSduLen);
        rxMacMemoryRelease(pstUmItem->pucReasmbSdu);
        pstUmItem->usReasmbSduSn = 0;
        pstUmItem->usReasmbSduLen = 0;
        pstUmItem->pucReasmbSdu = NULL;
        return DRLC_ERR_REASMB_LEN;
    }

    //将新解出的部分SDU拷入
    pl_memcpy(pstUmItem->pucReasmbSdu + usSrcReasmbSduLen, pucSduData, usSduDataLen);
    return DRLC_SUCC;
}

/**********************************************************************
Function: 
    
Description: 
    This function used to reassemble sdus from a rlc um pdu.
Input:
     
Output:
    
Return: 
    DRLC_SUCC
Others:        
************************************************************************/
U16 um_sdu_send_to_reorder(UM_REORDER_ITEM_S* pstUmItem, U8 usFI, U8 *pucData, U16 usDataLen)
{
    U16               usRslt = DRLC_SUCC;
    U8                *pucReasmbSdu = NULL;

    pucReasmbSdu    = pstUmItem->pucReasmbSdu;
 
    if (NULL == pucReasmbSdu)
    {
        pstUmItem->pucReasmbSdu = pucData;
        pstUmItem->usReasmbSduLen += usDataLen;
    }
    else
    {
        usRslt = um_buff_reasmb_sdu_combine(pstUmItem,pucData,usDataLen);
        if (DRLC_SUCC != usRslt)
        {
            rxMacMemoryRelease(pucData);
            pl_log(ERR, "%s: sdu_combine fail, EC[%d]",__FUNCTION__, usRslt);
            return usRslt;
        }

        rxMacMemoryRelease(pucData);
                
        if(e_SDU_SPLIT_TAIL == usFI)
        {
//            um_sdu_save(pstUmItem, pstUmItem->pucReasmbSdu, pstUmItem->usReasmbSduLen);
//            pstUmItem->usReasmbSduLen = 0;
//            pstUmItem->pucReasmbSdu = NULL;
        }
    }

    return DRLC_SUCC;
    //lint -restore
}

/**********************************************************************
Function: 
    
Description: 
    将解出的SDU的第一部分保存至BUFF中.
Input:
     
Output:
    
Return: 
    DRLC_SUCC
Others:        
************************************************************************/
U16 um_buff_reasmb_sdu(UM_REORDER_ITEM_S* pstUmItem, U8 *pucSduData, U16 usSduDataLen)
{
    // boris: zero memory copy, just pass the incoming data ptr(which is already allocated by dma movement)
    //         to pstDrlcItem->pucReasmbSdu.
    U8* pucReasmbSdu = pucSduData;
    // boris: SON solution, we could use SON-defined maximum SDU size to avoid memory adjusting.
    // TODO: could change usMallocSduLen from RLC_MAX_MALLOC_SDU_LEN to 
    //          SON defined max sdu size. not urgent. just minor optimized for better understanding.
    // U16 usMallocSduLen = RLC_MAX_MALLOC_SDU_LEN;
    // boris: in SON, this protection will never be touched, just keep as a sanity check.
    if (pstUmItem->usReasmbSduLen > RLC_MAX_SDU_LEN)
    {
        plLog(FATAL, "%s: error reasmblen=%d",
            __FUNCTION__, pstUmItem->usReasmbSduLen);
        rxMacMemoryRelease(pstUmItem->pucReasmbSdu);
        pstUmItem->usReasmbSduLen = 0;
        pstUmItem->usReasmbSduSn = 0;
        pstUmItem->pucReasmbSdu = NULL; 
        return DRLC_ERR_REASMB_LEN;
    }
    // boris: in SON, this protection will never be touched, just keep as a sanity check.
    if (pstUmItem->usReasmbSduLen > RLC_MAX_MALLOC_SDU_LEN)
    {
        plLog(WARN, "RB, %s: ReasmbSduLen[%d] > RLC_MAX_MALLOC_SDU_LEN",
            __FUNCTION__, pstUmItem->usReasmbSduLen);
        rxMacMemoryRelease(pstUmItem->pucReasmbSdu);
        pstUmItem->usReasmbSduLen = 0;
        pstUmItem->usReasmbSduSn = 0;
        pstUmItem->pucReasmbSdu = NULL; 
        return DRLC_ERR_REASMB_LEN;
    }
    
    pstUmItem->usReasmbSduLen   = usSduDataLen;
    pstUmItem->pucReasmbSdu     = pucReasmbSdu;
    return DRLC_SUCC;

}


/**********************************************************************
Function: 
    
Description: 
    This function used to reassemble sdus from a rlc um pdu.
Input:
     
Output:
    
Return: 
    DRLC_SUCC
Others:        
************************************************************************/
U16 um_reasmb_sdu(UM_REORDER_ITEM_S* pstUmItem, 
                      u8 *pucPayload, u16 pusSdulen, UM_PDU_HEAD_S *pUmPduHead)
{
    U16     usRslt = DRLC_SUCC;
    U8      *pucReasmbSdu = NULL;
    U16     ulReasmbSduLen = 0;

    ulReasmbSduLen = pstUmItem->usReasmbSduLen;
    pucReasmbSdu = pstUmItem->pucReasmbSdu;    

    plLog(DBG, "reasmb um sdu (i-sid %d i-did %d usOrgSN %d usSduSN %d usFI %d sdulen %d sduReasmLen %d)",
                pUmPduHead->ucSourceNodeId, pUmPduHead->ucTarNodeId, 
                pUmPduHead->usOrgSN, pUmPduHead->usPduSN, 
                pUmPduHead->ucSduFragTag, pusSdulen, ulReasmbSduLen);

    switch(pUmPduHead->ucSduFragTag)
    {
        /*First byte of the Data field corresponds to 
            the first byte of a RLC SDU
          Last byte of the Data field corresponds to 
            the last byte of a RLC SDU*/
        case e_SDU_UNSPLIT:
        {
            if ((0 != ulReasmbSduLen) || (NULL != pucReasmbSdu))
            {
                plLog(ERR, "um sdu reassemble (reasmSdu: sn %d len %d , curSdu: sn %d fi %d ) error", 
                        pstUmItem->usReasmbSduSn, pstUmItem->usReasmbSduLen, 
                        pUmPduHead->usPduSN, pUmPduHead->ucSduFragTag);
                rxMacMemoryRelease(pstUmItem->pucReasmbSdu);
                pstUmItem->usReasmbSduSn = 0;
                pstUmItem->usReasmbSduLen = 0;
                pstUmItem->pucReasmbSdu = NULL;
            }

#if !defined(WIN32) && CIPHER_DEBUG
            if(cipherMode != 0)
            {
                addNewSduDataToDecrySduPendingList(pucPayload, pusSdulen, pUmPduHead->ucSourceNodeId, 
                                                   RLC_UM_MODE, pUmPduHead->ucPriority, 
                                                   pUmPduHead->usOrgSN, pUmPduHead->ucCipherInfo);
            }
            else
#endif
            {
                if(pstUmItem->stRlcSduInfo.stPduHead.ucTarNodeId == getSelfNodeId())
                {
#ifndef PC_TEST
                    rx_save_sdu_to_pending_list(pucPayload, pusSdulen, 
                                                pUmPduHead->ucSourceNodeId, RLC_UM_MODE, pUmPduHead->usOrgSN);
#else            
                    rx_send_sdu_to_app(pucPayload, pusSdulen, pUmPduHead->ucSourceNodeId, RLC_UM_MODE, pUmPduHead->usOrgSN);
#endif
                }
                else
                {
                    rx_send_data_to_tx(pucPayload, pusSdulen, pUmPduHead, SDU_TYPE_UM_DATA);                    
                }
            }

            break;
        }            
        /*First byte of the Data field corresponds to 
            the first byte of a RLC SDU
        Last byte of the Data field does not correspond to 
            the last byte of a RLC SDU*/
        case e_SDU_SPLIT_HEAD:
        {
            if ((0 != ulReasmbSduLen) ||(NULL != pucReasmbSdu))
            {
                plLog(ERR, "um sdu reassemble (reasmSdu: sn %d len %d , curSdu: sn %d fi %d ) error", 
                    pstUmItem->usReasmbSduSn, pstUmItem->usReasmbSduLen, pUmPduHead->usPduSN, pUmPduHead->ucSduFragTag);
                rxMacMemoryRelease(pstUmItem->pucReasmbSdu);
                pstUmItem->usReasmbSduSn = 0;
                pstUmItem->usReasmbSduLen = 0;
                pstUmItem->pucReasmbSdu = NULL;
            }

            pstUmItem->usReasmbSduSn = pUmPduHead->usPduSN;
            
            usRslt = um_sdu_send_to_reorder(pstUmItem, pUmPduHead->ucSduFragTag, pucPayload, pusSdulen);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(FATAL, "%s: sdu send fail,FI[1], EC[%d]", __FUNCTION__, usRslt);
                return usRslt;
            }
            break;
        }
        /*First byte of the Data field does not correspond to 
            the first byte of a RLC SDU
          Last byte of the Data field corresponds to 
            the last byte of a RLC SDU*/
        case e_SDU_SPLIT_TAIL:
        {
            if ((0 == ulReasmbSduLen) || (NULL == pucReasmbSdu) || 
                 (((pstUmItem->usReasmbSduSn + 1) % RLC_BIT_SN_MODULUS_UM) != pUmPduHead->usPduSN))
            {
                plLog(ERR, "um sdu reassemble (reasmSdu: sn %d len %d , curSdu: sn %d fi %d ) error", 
                    pstUmItem->usReasmbSduSn, pstUmItem->usReasmbSduLen, pUmPduHead->usPduSN, pUmPduHead->ucSduFragTag);
                rxMacMemoryRelease(pucPayload);
                rxMacMemoryRelease(pstUmItem->pucReasmbSdu);
                pstUmItem->usReasmbSduSn = 0;
                pstUmItem->usReasmbSduLen = 0;   
                pstUmItem->pucReasmbSdu = NULL;
                return DRLC_ERR_REASMB_PDU;
            }

            usRslt = um_sdu_send_to_reorder(pstUmItem, pUmPduHead->ucSduFragTag, pucPayload, pusSdulen);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(FATAL, "%s: sdu send fail,FI[1], EC[%d]",__FUNCTION__, usRslt);
                return usRslt;
            }

#if !defined(WIN32) && CIPHER_DEBUG
            if(cipherMode != 0)
            {
                addNewSduDataToDecrySduPendingList(pstUmItem->pucReasmbSdu, pstUmItem->usReasmbSduLen,
                                                   pUmPduHead->ucSourceNodeId, RLC_UM_MODE,
                                                   pUmPduHead->ucPriority, pUmPduHead->usOrgSN, pUmPduHead->ucCipherInfo);
            }
            else
#endif
            {
                if(pstUmItem->stRlcSduInfo.stPduHead.ucTarNodeId == getSelfNodeId())
                {            
#ifndef PC_TEST
                rx_save_sdu_to_pending_list(pstUmItem->pucReasmbSdu, pstUmItem->usReasmbSduLen, 
                                                pUmPduHead->ucSourceNodeId, RLC_UM_MODE, pUmPduHead->usOrgSN);
#else             
                rx_send_sdu_to_app(pstUmItem->pucReasmbSdu, pstUmItem->usReasmbSduLen,
                                       pUmPduHead->ucSourceNodeId, RLC_UM_MODE, pUmPduHead->usOrgSN);
#endif
                }
                else
                {
                    rx_send_data_to_tx(pucPayload, pstUmItem->usReasmbSduLen, pUmPduHead, SDU_TYPE_UM_DATA);             
                }
            }
            pstUmItem->usReasmbSduSn = 0;
            pstUmItem->usReasmbSduLen = 0;
            pstUmItem->pucReasmbSdu = NULL;

            break;             
        }
         /*First byte of the Data field does not correspond to 
            the first byte of a RLC SDU
           Last byte of the Data field does not correspond to 
            the last byte of a RLC SDU*/
        case e_SDU_SPLIT_MIDDLE:
        {
            if ((0 == ulReasmbSduLen) || (NULL == pucReasmbSdu) || 
                 (((pstUmItem->usReasmbSduSn + 1) % RLC_BIT_SN_MODULUS_UM) != pUmPduHead->usPduSN))
            {
                plLog(ERR, "um sdu reassemble (reasmSdu: sn %d len %d , curSdu: sn %d fi %d ) error",
                        pstUmItem->usReasmbSduSn, pstUmItem->usReasmbSduLen, pUmPduHead->usPduSN, pUmPduHead->ucSduFragTag);
                rxMacMemoryRelease(pucPayload);
                rxMacMemoryRelease(pstUmItem->pucReasmbSdu);
                pstUmItem->usReasmbSduSn = 0;
                pstUmItem->usReasmbSduLen = 0;
                pstUmItem->pucReasmbSdu = NULL;
                return DRLC_ERR_REASMB_PDU;
            }

            pstUmItem->usReasmbSduSn = pUmPduHead->usPduSN;

            usRslt = um_sdu_send_to_reorder(pstUmItem, pUmPduHead->ucSduFragTag, pucPayload, pusSdulen);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(FATAL, "%s: sdu send fail,FI[1], EC[%d]",__FUNCTION__, usRslt);
                return usRslt;
            }

            break;
        }
        default:
        {
            pl_log(FATAL, "%s: error seg fi[%d]",__FUNCTION__, pUmPduHead->ucSduFragTag);
            rxMacMemoryRelease(pucPayload);            
            return DRLC_ERR_PDU_FI;
        }
    }
    return DRLC_SUCC;
}

/**********************************************************************
Function:

Description: DRLC UM pdu 链表异常保护处理

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/

void um_pdu_list_exception_handle(UM_REORDER_ITEM_S* pstDrlcItem)
{
    //U16                             usUmWinSize = 0;
    UM_PDU_LIST_S* pstReorderList = NULL;
    U16                             usVRUH = 0;

    pstReorderList = &(pstDrlcItem->stReorderList);
    usVRUH = pstDrlcItem->usVRUH;

    /*更新状态参数*/
    pl_log(FATAL, "%s List addr[%p] head[%p] tail[%p],num[%d], and set VRR and VRX to VRUH[%d]",
        __FUNCTION__, pstReorderList, pstReorderList->pstHeadPdu,
        pstReorderList->pstTailPdu, pstReorderList->ulPduNum, usVRUH);

    // boris: in this pdu list handling in zero copy case, there should be a list memory protection handling
    // now, we dont have this handling, should be chained payload release to avoid memory leak.
    // here, we put list flush to do the chained memory release, but it is not 100% safe
    flush_um_reorder_list(pstReorderList);

    pstDrlcItem->usVRUX = usVRUH;
    pstDrlcItem->usVRUR = usVRUH;
    pstDrlcItem->usVRUL = L2_DIFF_MOD(usVRUH, RLC_REORDER_WINDOW_SIZE_UM, RLC_BIT_SN_MODULUS_UM);
    pstDrlcItem->usExpectAsmbSN = usVRUH;
    pstDrlcItem->usExpectSuccAsmbSN = usVRUH;
    pstDrlcItem->usReasmbSduLen = 0;
    pstDrlcItem->usReasmbSduSn = 0;
    rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
    pstDrlcItem->pucReasmbSdu = NULL;
    /*mr10506 Q51*/
    pstDrlcItem->pstPduBeforeVRUX = NULL;
    pl_memset(&(pstDrlcItem->stRlcSduInfo), 0, sizeof(L2_DL_RLC_SDU_INFO_S));
    if (TIMER_TRUE == pstDrlcItem->stTimerReorder.runFlag)
    {
        //ps_kill_timer(&(pstDrlcItem->stTimerReorder));
        um_stop_reordering(&pstDrlcItem->stTimerReorder);
        //pstDrlcItem->stTimerReorder.runFlag = TIMER_FALSE;
    }
    //#pragma warning(disable:4127)
    pl_memset(pstReorderList, 0, sizeof(UM_PDU_LIST_S));
    //#pragma warning(default:4127)
}
void um_update_vrur(UM_REORDER_ITEM_S* pstDrlcItem,
    UM_PDU_S* pstBasePdu)
{
    U16                             usVRUR = 0;
    UM_PDU_S* pstCurPdu = NULL;
    U16                             usCurSn = 0;
    usVRUR = pstDrlcItem->usVRUR;
    usVRUR = (pstBasePdu->stPduHead.usPduSN + 1) % RLC_BIT_SN_MODULUS_UM;
    pstDrlcItem->usVRUR = usVRUR;
    if (NULL == pstBasePdu->pstNextPdu)
    {
        pl_log(TRC, "UM, updated VR(UR)=%d",
            pstDrlcItem->usVRUR);
        return;
    }
    pstCurPdu = pstBasePdu->pstNextPdu;
    while (NULL != pstCurPdu)
    {
        usCurSn = pstCurPdu->stPduHead.usPduSN;
        if ((L2_DIFF_MOD(usCurSn, usVRUR, RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM)
            || (usCurSn >= RLC_BIT_SN_MODULUS_UM))
        {
            pl_log(FATAL, "warning!! error list node sn[%d] VR(UR)[%d]", usCurSn, usVRUR);
            um_pdu_list_exception_handle(pstDrlcItem);
            return;
        }
        if (usCurSn != usVRUR)
        {
            break;
        }
        usVRUR = (usVRUR + 1) % RLC_BIT_SN_MODULUS_UM;
        pstDrlcItem->usVRUR = usVRUR;
        pstCurPdu = pstCurPdu->pstNextPdu;
    }
    pl_log(TRC, "UM, updated VR(UR)=%d",
        pstDrlcItem->usVRUR);
}

/**********************************************************************
Function:

Description:

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
void um_dump_data_to_reassemble(UM_REORDER_ITEM_S* pstDrlcItem, U16 usFirstUnasmbSn)
{
    U16             usRslt = DRLC_SUCC;
    U32                             ulPduNum = 0;
    U16             usCurSn = 0;
    UM_PDU_LIST_S   *pstReorderList = NULL;
    UM_PDU_S* pstCurPdu = NULL;
    UM_PDU_S* pstNextPdu = NULL;

    pstReorderList = &(pstDrlcItem->stReorderList);
    ulPduNum = pstReorderList->ulPduNum;
    pstCurPdu = pstReorderList->pstHeadPdu;

    while (NULL != pstCurPdu)
    {
        if (0 == ulPduNum)
        {
            um_pdu_list_exception_handle(pstDrlcItem);
            return;
        }
        ulPduNum--;

        usCurSn = pstCurPdu->stPduHead.usPduSN;


        /*usCurSn >= usFirstUnasmbSn,
            excluding usCurSn == usFirstUnasmbSn + usUmWinSize*/
        if (L2_DIFF_MOD(usCurSn, usFirstUnasmbSn,
            RLC_BIT_SN_MODULUS_UM) < RLC_REORDER_WINDOW_SIZE_UM)
        {
            break;
        }

        /*usCurSn < usFirstUnasmbSn,
            including usCurSn == usFirstUnasmbSn + usUmWinSize*/
        pstNextPdu = pstCurPdu->pstNextPdu;

        if (usCurSn >= RLC_BIT_SN_MODULUS_UM)     /*SN超过最大范围*/
        {
            pl_log(FATAL, "%s:UM error list node sn[%d],UmSnModulus[%d]",
                __FUNCTION__, usCurSn, RLC_BIT_SN_MODULUS_UM);
            um_pdu_list_exception_handle(pstDrlcItem);
            return;
        }

        pl_log(TRC, "%s: TSN=%d",
            __FUNCTION__, pstCurPdu->stPduHead.usPduSN);

        if (pstDrlcItem->usExpectAsmbSN != pstCurPdu->stPduHead.usPduSN)
        {
            pl_log(INF, "%s: "
                "expect SN[%d], cur SN[%d], lost num[%d]",
                __FUNCTION__,
                pstDrlcItem->usExpectAsmbSN,
                pstCurPdu->stPduHead.usPduSN,
                L2_DIFF_MOD(pstCurPdu->stPduHead.usPduSN, pstDrlcItem->usExpectAsmbSN, RLC_BIT_SN_MODULUS_UM));
        }

        /*bugfix 2004,by dinglijie 2011-10-31，
      usExpectSuccAsmbSN: 期待的下一个重组SDU成功的PDU的SN*/
        if (pstDrlcItem->usExpectSuccAsmbSN != pstCurPdu->stPduHead.usPduSN)
        {
            pl_log(INF, "%s: "
                "ExpectSuccAsmbSN[%d], cur SN[%d]",
                __FUNCTION__,
                pstDrlcItem->usExpectSuccAsmbSN,
                pstCurPdu->stPduHead.usPduSN);
            pstDrlcItem->usReasmbSduLen = 0;
        }

        /*一个PDU重组完成后，将保存的RLC SDU递交给APP*/
        usRslt = um_reasmb_sdu(pstDrlcItem, pstCurPdu->pucPayload,pstCurPdu->ulPayloadLen, &pstCurPdu->stPduHead);
        if (DRLC_SUCC != usRslt)
        {
            pl_log(ERR, "%s: ""Seg reassemble sdu fail, EC[%d]", __FUNCTION__, usRslt);
            //不应该返回失败，当前PDU需要释放后面的PDU需要继续处理
            //return usRslt;
            // boris: zero memory copy. unify memory release behavior in the caller of drlc_am_reasmb_sdu.
        }

        /*bugfix 2004,by dinglijie 2011-10-31
           当前PDU重组SDU成功后，才更新usExpectSuccAsmbSN*/
        pstDrlcItem->usExpectSuccAsmbSN = (pstCurPdu->stPduHead.usPduSN + 1) % RLC_BIT_SN_MODULUS_UM;
        pstDrlcItem->usExpectAsmbSN = (pstCurPdu->stPduHead.usPduSN + 1) % RLC_BIT_SN_MODULUS_UM;

        /*delete this pdu from list*/
        pstReorderList->pstHeadPdu = pstNextPdu;
        pstReorderList->ulPduNum--;
        pstReorderList->ulDataLen -= pstCurPdu->ulPayloadLen;
         if (NULL == pstReorderList->pstHeadPdu)
        {
            pstReorderList->pstTailPdu = NULL;
        }
        // boris, zero memcpy for data payload, ptr handover to app.
	 #if 0
        pl_l2_free_dl(pstCurPdu->pucPayload);
	 #endif
        pstCurPdu->pucPayload = NULL ;
        pl_l2_free_dl(pstCurPdu);

        pstCurPdu = pstNextPdu;
    }
}

U16 um_reordering_t_expire(UM_REORDER_ITEM_S* pstUmReorderItem)
{
    U16 usVRUR = pstUmReorderItem->usVRUR;
    U16 usVRUH = pstUmReorderItem->usVRUH;
    U16 usVRUX = pstUmReorderItem->usVRUX;
    U16 usSnBeforeVRUX = 0;
    //stop reordering timer
    um_stop_reordering(&pstUmReorderItem->stTimerReorder);
    //pstUmReorderItem->stTimerReorder.runFlag = TIMER_FALSE;

    if(L2_DIFF_MOD(usVRUR, usVRUX, RLC_BIT_SN_MODULUS_UM) < RLC_REORDER_WINDOW_SIZE_UM){
        pstUmReorderItem->pstPduBeforeVRUX = NULL;
        return DRLC_SUCC;
    }
    if (NULL == pstUmReorderItem->pstPduBeforeVRUX){
        pl_log(FATAL, "NULL pstPduBeforeVRUX !");        
        return DRLC_ERR_NULL_PDU;
    }
    usSnBeforeVRUX = pstUmReorderItem->pstPduBeforeVRUX->stPduHead.usPduSN;
    if (usVRUX != ((usSnBeforeVRUX + 1)%RLC_BIT_SN_MODULUS_UM)){
        return DRLC_ERR_VRUX;
    }
    UM_PDU_LIST_S *pstReorderList = &(pstUmReorderItem->stReorderList);
    if(NULL == pstReorderList)
    {
        pl_log(FATAL, "NULL pstReorderList !");        
        return DRLC_ERR_NULL_PDU;
    }

    if(NULL == pstReorderList->pstHeadPdu)
    {
        pl_log(FATAL, "NULL pstReorderList pstHeadPdu!");        
        return DRLC_ERR_NULL_PDU;
    }

    um_update_vrur(pstUmReorderItem, pstReorderList->pstHeadPdu);
    usVRUR = pstUmReorderItem->usVRUR;
    um_dump_data_to_reassemble(pstUmReorderItem, usVRUR);
    if ((L2_DIFF_MOD(usVRUR, usVRUH, RLC_BIT_SN_MODULUS_UM) >= RLC_REORDER_WINDOW_SIZE_UM)){
        //start reorder timer
        um_start_reordering(&pstUmReorderItem->stTimerReorder);
        //pstUmReorderItem->stTimerReorder.runFlag = TIMER_TRUE;
        pstUmReorderItem->usVRUX = usVRUH;
        pstUmReorderItem->pstPduBeforeVRUX = pstReorderList->pstTailPdu;
        pl_log(INF, "start reordering timer, set VR(UX) to VR(UH)[%d]", pstUmReorderItem->usVRUX);
    }
    return DRLC_SUCC;
}

/**********************************************************************
    Function:

    Description:

    Input:

    Output:

    Return:
        DRLC_SUCC
    Others:
    ************************************************************************/
U16 um_accept_new_sdu_in_order(UM_REORDER_ITEM_S* pstUmItem)
{
    U16                             usRslt = DRLC_SUCC;
    U16                             usVRUL = 0;
    U16                             usVRUR = 0;
    U16                             usVRUH = 0;
    U16                             usVRUX = 0;
//    U8                              ucReasmbMode = DRLC_REASMB_MODE_LESS_SDU;
    UM_PDU_LIST_S* pstReorderList = NULL;
    UM_PDU_S* pstListHead = NULL;
    U16 usSn = pstUmItem->stRlcSduInfo.stPduHead.usPduSN;
    U8* pucSduData = pstUmItem->stRlcSduInfo.pucRlcSdu;
    U16 ulSduLen = pstUmItem->stRlcSduInfo.usRlcSduLen;
    
    pstReorderList = &(pstUmItem->stReorderList);
    usVRUR = pstUmItem->usVRUR;
    usVRUL = pstUmItem->usVRUL;
    usVRUH = pstUmItem->usVRUH;
    usVRUX = pstUmItem->usVRUX;
    pl_log(TRC, "%s: TSN=%d", __FUNCTION__, usSn);
    if (L2_DIFF_MOD(usSn, usVRUL, RLC_BIT_SN_MODULUS_UM) >= RLC_REORDER_WINDOW_SIZE_UM)     //更新URUH
    {
        usVRUH = (usSn + 1) % RLC_BIT_SN_MODULUS_UM;
        usVRUL = L2_DIFF_MOD(usVRUH, RLC_REORDER_WINDOW_SIZE_UM, RLC_BIT_SN_MODULUS_UM);
        pstUmItem->usVRUH = usVRUH;
        pstUmItem->usVRUL = usVRUL;
        pl_log(TRC, "%s:update VRUH=%d,URUL=%d", __FUNCTION__, usVRUH, usVRUL);
    }
    usVRUR = (usVRUR + 1) % RLC_BIT_SN_MODULUS_UM;       //若PDU链表中还有可以重组的PDU，后续VRUR还需要更新
    pstUmItem->usVRUR = usVRUR;
    if (pstUmItem->usExpectAsmbSN != usSn)
    {
        pl_log(INF, "%s: "
            "expect SN[%d], cur SN[%d], lost num[%d]",
            __FUNCTION__,
            pstUmItem->usExpectAsmbSN,
            usSn,
            L2_DIFF_MOD(usSn, pstUmItem->usExpectAsmbSN, RLC_BIT_SN_MODULUS_UM));
    }
    
    if (pstUmItem->usExpectSuccAsmbSN != usSn)
    {
        pl_log(INF, "%s: ExpectSuccAsmbSN[%d], cur SN[%d]",
            __FUNCTION__, pstUmItem->usExpectSuccAsmbSN, usSn);
        pstUmItem->usReasmbSduLen = 0;
    }

    usRslt = um_reasmb_sdu(pstUmItem, pucSduData, ulSduLen, &pstUmItem->stRlcSduInfo.stPduHead);
    
    if (DRLC_SUCC != usRslt){
        pl_log(ERR, "%s: parts of segments reassemble sdu fail, EC[%d]", __FUNCTION__, usRslt);
        }

    /*------------------------------------------------------------------------*/
    /*--------------------------- function split ----------------------------------*/
    /*------------------------------------------------------------------------*/
    pstUmItem->usExpectSuccAsmbSN = (usSn + 1) % RLC_BIT_SN_MODULUS_UM;
    pstUmItem->usExpectAsmbSN = (usSn + 1) % RLC_BIT_SN_MODULUS_UM;
    if (((0 == pstReorderList->ulPduNum)
        && ((NULL != pstReorderList->pstTailPdu) || (NULL != pstReorderList->pstHeadPdu)))
        || ((0 != pstReorderList->ulPduNum)
            && ((NULL == pstReorderList->pstTailPdu) || (NULL == pstReorderList->pstHeadPdu))))
    {
        pl_log(FATAL, "%s,UM pdu list head,tail and num mismatch!", __FUNCTION__);
        um_pdu_list_exception_handle(pstUmItem);
        return DRLC_ERR_PDU_LIST_EXCEPTION;
    }
    pstListHead = pstReorderList->pstHeadPdu;
    if (NULL == pstListHead)
    {
        pl_log(TRC, "%s:update VRUR =%d", __FUNCTION__, usVRUR);
        return DRLC_SUCC;                //链表中无PDU，处理结束
    }
    if (pstListHead->stPduHead.usPduSN != usVRUR)     //链表中无可以重组的PDU
    {
        if ((L2_DIFF_MOD(pstListHead->stPduHead.usPduSN, usVRUR, RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM)
            || (pstListHead->stPduHead.usPduSN >= RLC_BIT_SN_MODULUS_UM))
        {
            pl_log(FATAL, "%s: error list node sn[%d],VR(UR)[%d],UmSnModulus[%d]",
                __FUNCTION__, pstListHead->stPduHead.usPduSN, usVRUR, RLC_BIT_SN_MODULUS_UM);
            um_pdu_list_exception_handle(pstUmItem);
            return DRLC_ERR_PDU_LIST_EXCEPTION;
        }
        pl_log(TRC, "%s:update VRUR =%d", __FUNCTION__,
            usVRUR);
    }
    else
    {
        um_update_vrur(pstUmItem, pstListHead);
        usVRUR = pstUmItem->usVRUR;
        um_dump_data_to_reassemble(pstUmItem, usVRUR);
    }
    if(NULL == pstReorderList->pstHeadPdu)
    {
    	if (TIMER_TRUE == pstUmItem->stTimerReorder.runFlag)/*timer is running*/
        {    
            um_stop_reordering(&pstUmItem->stTimerReorder);
            pl_log(INF, "kill reordering timer****, Cur VR(UX)=%d, VR(UR)=%d",
                pstUmItem->usVRUX, pstUmItem->usVRUR);
        }
    }
    else
    {
        if (TIMER_TRUE == pstUmItem->stTimerReorder.runFlag)/*timer is running*/
        {
            if ((L2_DIFF_MOD(usVRUR, usVRUX, RLC_BIT_SN_MODULUS_UM) < RLC_REORDER_WINDOW_SIZE_UM)
                || (L2_DIFF_MOD(usVRUX, usVRUL, RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM))
            {
                um_stop_reordering(&pstUmItem->stTimerReorder);
                //pstUmItem->stTimerReorder.runFlag = TIMER_FALSE;
                pl_log(INF, "kill reordering timer****, Cur VR(UX)=%d, VR(UR)=%d",
                    pstUmItem->usVRUX, pstUmItem->usVRUR);
            }
            else
            {
                //start reordering timer
                um_start_reordering(&pstUmItem->stTimerReorder);
                //pstUmItem->stTimerReorder.runFlag = TIMER_TRUE;
                    
                pstUmItem->usVRUX = usVRUH;
                pstUmItem->pstPduBeforeVRUX = pstReorderList->pstTailPdu;
                pl_log(INF, "start reordering timer[%dms],update VR(UX)toUR(UH)=%d, Cur VR(UR)=%d",
    	            pstUmItem->usTReordering, pstUmItem->usVRUX, pstUmItem->usVRUR);
            }
        }
        if (TIMER_FALSE == pstUmItem->stTimerReorder.runFlag)/*timer is not running*/
        {
            if ((L2_DIFF_MOD(usVRUR, usVRUH, RLC_BIT_SN_MODULUS_UM) >= RLC_REORDER_WINDOW_SIZE_UM))
            {
                //start reordering timer
                um_start_reordering(&pstUmItem->stTimerReorder);
                //pstUmItem->stTimerReorder.runFlag = TIMER_TRUE;
                
                pstUmItem->usVRUX = usVRUH;
                pstUmItem->pstPduBeforeVRUX = pstReorderList->pstTailPdu;
                pl_log(INF, "start reordering timer[%dms],update VR(UX)toUR(UH)=%d, Cur VR(UR)=%d",
                pstUmItem->usTReordering, pstUmItem->usVRUX, pstUmItem->usVRUR);
            }
        }
    }
    return DRLC_SUCC;
}
U16 um_check_pdu_in_dup_window(
    U16 usRecvPduSn,
    UM_REORDER_ITEM_S *pstDrlcItem)
{
    // ========== 步骤1：异常防护（空指针/非法输入） ==========
    if (pstDrlcItem == NULL) {
        pl_log(TRC, "Null pointer! SN=%d, default reserve", usRecvPduSn);
        return DRLC_ERR_NOT_IN_DUP_WINDOW; // 空指针默认保留，避免崩溃
    }

    // ========== 步骤2：标准化SN（确保16bit范围内） ==========
    //U16 usVRUL = pstDrlcItem->usVRUL & UM_SEND_SN_MSK;  // 476
    //U16 usVRUR = pstDrlcItem->usVRUR & UM_SEND_SN_MSK;  // 1500
    //U16 usRecvSn = usRecvPduSn & UM_SEND_SN_MSK;        // 100

    // ========== 步骤3：计算环形差值（核心，处理SN翻转） ==========
    // 差值1：RecvSN - VRUL（模65536）→ 100-476+65536=65160（>1024）
    U16 diff_recv_ul = L2_DIFF_MOD(usRecvPduSn, pstDrlcItem->usVRUL, RLC_BIT_SN_MODULUS_UM);
    // 差值2：VRUL - RecvSN（模65536）→ 476-100=376（<1024，关键判定值）
    U16 diff_ul_recv = L2_DIFF_MOD(pstDrlcItem->usVRUL, usRecvPduSn, RLC_BIT_SN_MODULUS_UM);
    // 差值3：RecvSN - VRUR（模65536）→ 100-1500+65536=64136（≥1024）
    U16 diff_recv_ur = L2_DIFF_MOD(usRecvPduSn, pstDrlcItem->usVRUR, RLC_BIT_SN_MODULUS_UM);

    // ========== 步骤4：SN=100 核心判定（翻转超窗重复） ==========
    // 条件1：正常重复（SN∈[VRUL, VRUR)）→ 100不满足
    // 条件2：翻转超窗（SN∈[VRUL-1024, VRUL)）→ 100满足（376<1024）
    if (
        (diff_recv_ul < RLC_REORDER_WINDOW_SIZE_UM && diff_recv_ur >= RLC_REORDER_WINDOW_SIZE_UM) 
        || 
        (diff_ul_recv < RLC_REORDER_WINDOW_SIZE_UM && diff_recv_ul > RLC_REORDER_WINDOW_SIZE_UM)
    )
    {
        pl_log(INF, "UM receive duplicated/over-window pdu SN=%d usVRUL %d usVRUR %d . discard!!", 
            usRecvPduSn, pstDrlcItem->usVRUL, pstDrlcItem->usVRUR);
        return DRLC_SUCC;
    }

    return DRLC_ERR_NOT_IN_DUP_WINDOW;
}

U16 um_create_sdu(
    L2_DL_RLC_SDU_INFO_S stSduInfo,
    UM_PDU_S** ppstRecvPdu)
{
    UM_PDU_S* pstRecvPdu = NULL;
    *ppstRecvPdu = NULL;
    pstRecvPdu = (UM_PDU_S*)pl_l2_malloc_dl(sizeof(UM_PDU_S));
    if (NULL == pstRecvPdu)
    {
        pl_log(ERR, "malloc um pdu fail, len=%d", sizeof(UM_PDU_S));
        return DRLC_ERR_MALLOC_FAIL;
    }
    pstRecvPdu->pstNextPdu = NULL;
    pstRecvPdu->ulPayloadLen = stSduInfo.usRlcSduLen;

    // boris, zero copy change: pl_l2_malloc_dl / pl_memcpy
    #if 0
    pstRecvPdu->pucPayload = (U8*)pl_l2_malloc_dl(pstRecvPdu->ulPayloadLen);
    if (NULL == pstRecvPdu->pucPayload)
    {
        pl_log(ERR, "malloc um pdu payload fail, len=%d",
            pstRecvPdu->ulPayloadLen);
        pl_l2_free_dl(pstRecvPdu);
        return DRLC_ERR_MALLOC_FAIL; //lint !e438       
    }
    pl_memcpy(pstRecvPdu->pucPayload,
        stSduInfo.pucRlcSdu,
        pstRecvPdu->ulPayloadLen);
    #endif
    pstRecvPdu->pucPayload = stSduInfo.pucRlcSdu;
    pstRecvPdu->stPduHead.ucSourceNodeId = stSduInfo.stPduHead.ucSourceNodeId;
    pstRecvPdu->stPduHead.ucTarNodeId= stSduInfo.stPduHead.ucTarNodeId;
    pstRecvPdu->stPduHead.usOrgSN = stSduInfo.stPduHead.usOrgSN;
    pstRecvPdu->stPduHead.usPduSN = stSduInfo.stPduHead.usPduSN;
    pstRecvPdu->stPduHead.usSdulen = stSduInfo.usRlcSduLen;
    pstRecvPdu->stPduHead.ucPriority = stSduInfo.stPduHead.ucPriority;
    pstRecvPdu->stPduHead.ucCipherFlag = stSduInfo.stPduHead.ucCipherFlag;
    pstRecvPdu->stPduHead.ucCipherInfo = stSduInfo.stPduHead.ucCipherInfo;
    pstRecvPdu->stPduHead.ucSduFragTag = stSduInfo.stPduHead.ucSduFragTag;
    pstRecvPdu->stPduHead.ucRouteHopMax = stSduInfo.stPduHead.ucRouteHopMax;
    pstRecvPdu->stPduHead.ucRouteHopRemains= stSduInfo.stPduHead.ucRouteHopRemains;
    *ppstRecvPdu = pstRecvPdu;
    return DRLC_SUCC;
}
/**********************************************************************
Function:

Description:

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 um_pdu_insert_inorder(
    UM_PDU_LIST_S* pstList,
    UM_PDU_S* pstNewNode)
{
    U16   usNewNodeSn = 0;
    U16   usCurSn = 0;
    UM_PDU_S* pstCurNode = NULL;
    UM_PDU_S* pstPreNode = NULL;
    U32             ulPduNum = 0;
    usNewNodeSn = pstNewNode->stPduHead.usPduSN;
    if (NULL == pstList->pstHeadPdu)
    {
        pstList->pstHeadPdu = pstNewNode;
        pstList->pstTailPdu = pstNewNode;
        return DRLC_SUCC;
    }
    usCurSn = pstList->pstTailPdu->stPduHead.usPduSN;
    if (L2_DIFF_MOD(usCurSn, usNewNodeSn, RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM)
    {
        pstList->pstTailPdu->pstNextPdu = pstNewNode;
        pstList->pstTailPdu = pstNewNode;
        return DRLC_SUCC;
    }
    ulPduNum = pstList->ulPduNum;
    pstCurNode = pstList->pstHeadPdu;
    pstPreNode = NULL;
    while (NULL != pstCurNode)
    {
        if (0 == ulPduNum)
        {
            pl_log(FATAL, "%s: pdu num mismatch", __FUNCTION__);
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
        ulPduNum--;
        usCurSn = pstCurNode->stPduHead.usPduSN;
        if (usNewNodeSn == usCurSn)
        {
            pl_log(ERR, "%s: discard duplicated pdu SN[%d]", __FUNCTION__,
                usNewNodeSn);
        
            return DRLC_ERR_DUP_PDU;
        }
        if (L2_DIFF_MOD(usNewNodeSn, usCurSn, RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM)
        {
            if (NULL == pstPreNode)
            {
                pstNewNode->pstNextPdu = pstList->pstHeadPdu;
                pstList->pstHeadPdu = pstNewNode;
            }
            else
            {
                pstNewNode->pstNextPdu = pstCurNode;
                pstPreNode->pstNextPdu = pstNewNode;
            }
            return DRLC_SUCC;
        }
        pstPreNode = pstCurNode;
        pstCurNode = pstCurNode->pstNextPdu;
    }
    pl_log(FATAL, "%s: list node info error", __FUNCTION__);
    return DRLC_ERR_LIST_NODE_INFO;
}

/**********************************************************************
Function:

Description:

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 um_var_update(UM_REORDER_ITEM_S* pstDrlcItem)
{
    U16                             usVRUL = 0;
    U16                             usVRUR = 0;
    U16                             usVRUH = 0;
    U16                             usVRUX = 0;
	U16 usRecvSN = pstDrlcItem->stRlcSduInfo.stPduHead.usPduSN;
    UM_PDU_LIST_S* pstReorderList = NULL;
    UM_PDU_S* pstListHead = NULL;
    pstReorderList = &(pstDrlcItem->stReorderList);
    usVRUR = pstDrlcItem->usVRUR;
    usVRUL = pstDrlcItem->usVRUL;
    usVRUH = pstDrlcItem->usVRUH;
    usVRUX = pstDrlcItem->usVRUX;
    if (((0 == pstReorderList->ulPduNum)
        && ((NULL != pstReorderList->pstTailPdu) || (NULL != pstReorderList->pstHeadPdu)))
        || ((0 != pstReorderList->ulPduNum)
            && ((NULL == pstReorderList->pstTailPdu) || (NULL == pstReorderList->pstHeadPdu))))
    {
        um_pdu_list_exception_handle(pstDrlcItem);
        return DRLC_ERR_PDU_LIST_EXCEPTION;
    }
    pstListHead = pstReorderList->pstHeadPdu;
    if (NULL == pstListHead)
    {
        pl_log(FATAL, "%s: reorder list is null", __FUNCTION__);
        return DRLC_ERR_NULL_PDU_LIST;
    }
    if (L2_DIFF_MOD(usRecvSN, usVRUL, RLC_BIT_SN_MODULUS_UM) >= RLC_REORDER_WINDOW_SIZE_UM)
    {
        usVRUH = (usRecvSN + 1) % RLC_BIT_SN_MODULUS_UM;
        usVRUL = L2_DIFF_MOD(usVRUH, RLC_REORDER_WINDOW_SIZE_UM, RLC_BIT_SN_MODULUS_UM);
        pstDrlcItem->usVRUH = usVRUH;
        pstDrlcItem->usVRUL = usVRUL;
        pl_log(TRC, "%s:update VRUH=%d,URUL=%d", __FUNCTION__,
            usVRUH, usVRUL);
        if ((L2_DIFF_MOD(pstListHead->stPduHead.usPduSN, usVRUL,
            RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM))
        {
            um_dump_data_to_reassemble(pstDrlcItem, usVRUL);
        }
        if (L2_DIFF_MOD(usVRUR, usVRUL, RLC_BIT_SN_MODULUS_UM) >= RLC_REORDER_WINDOW_SIZE_UM)
        {
            usVRUR = usVRUL;
            pstDrlcItem->usVRUR = usVRUR;
            pl_log(TRC, "%s:update VRUR to URUL=%d", __FUNCTION__, usVRUR);
        }
        pstListHead = pstReorderList->pstHeadPdu;
        if (NULL == pstListHead)
        {
            pl_log(FATAL, "%s: reorder list is null after updating VR(UH)", __FUNCTION__);
            return DRLC_ERR_NULL_PDU_LIST;
        }
    }
    if (L2_DIFF_MOD(pstListHead->stPduHead.usPduSN, usVRUR, RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM)
    {
        pl_log(WARN, "warning!! error list node sn[%d]<VR(UR)[%d]", pstListHead->stPduHead.usPduSN, usVRUR);
    }
    if (pstListHead->stPduHead.usPduSN == usVRUR)
    {
        um_update_vrur(pstDrlcItem, pstListHead);
        usVRUR = pstDrlcItem->usVRUR;
        um_dump_data_to_reassemble(pstDrlcItem, usVRUR);
    }
    if (TIMER_TRUE == pstDrlcItem->stTimerReorder.runFlag)/*timer is running*/
    {
        if ((L2_DIFF_MOD(usVRUR, usVRUX, RLC_BIT_SN_MODULUS_UM) < RLC_REORDER_WINDOW_SIZE_UM)
            || (L2_DIFF_MOD(usVRUX, usVRUL, RLC_BIT_SN_MODULUS_UM) > RLC_REORDER_WINDOW_SIZE_UM))
        {
            um_stop_reordering(&pstDrlcItem->stTimerReorder);
            //pstDrlcItem->stTimerReorder.runFlag = TIMER_FALSE;
            pl_log(INF, "kill reordering timer****, Cur VR(UX)=%d, VR(UR)=%d",
                pstDrlcItem->usVRUX, pstDrlcItem->usVRUR);
        }
    }
    if (TIMER_FALSE == pstDrlcItem->stTimerReorder.runFlag)/*timer is not running*/
    {
        if ((L2_DIFF_MOD(usVRUR, usVRUH, RLC_BIT_SN_MODULUS_UM) >= RLC_REORDER_WINDOW_SIZE_UM))
        {
            //start reordering timer
            um_start_reordering(&pstDrlcItem->stTimerReorder);
            //pstDrlcItem->stTimerReorder.runFlag = TIMER_TRUE;
            
            pstDrlcItem->usVRUX = usVRUH;
            pstDrlcItem->pstPduBeforeVRUX = pstReorderList->pstTailPdu;
            pl_log(INF, "start reordering timer[%dms],update VR(UX)toUR(UH)=%d, Cur VR(UR)=%d",
                pstDrlcItem->usTReordering, pstDrlcItem->usVRUX, pstDrlcItem->usVRUR);
        }
    }
    return DRLC_SUCC;
}
U16 um_accept_new_pdu_out_order(
    UM_PDU_S *pstRecvPdu,
    UM_REORDER_ITEM_S *pstDrlcItem)
{
	U16 usRslt = DRLC_SUCC;
	UM_PDU_LIST_S* pstList = NULL;
	pstList = &(pstDrlcItem->stReorderList);
    if (((0 == pstList->ulPduNum)
        && ((NULL != pstList->pstTailPdu) || (NULL != pstList->pstHeadPdu)))
        || ((0 != pstList->ulPduNum)
            && ((NULL == pstList->pstTailPdu) || (NULL == pstList->pstHeadPdu))))
    {
        um_pdu_list_exception_handle(pstDrlcItem);
        usRslt = um_check_pdu_in_dup_window(pstRecvPdu->stPduHead.usPduSN,
            pstDrlcItem);
        if (DRLC_SUCC == usRslt)
        {
            pl_log(ERR, "%s,UM recv pdu isn:%d sn: %d is duplicated after pdu list exception handling!",
                __FUNCTION__, pstRecvPdu->stPduHead.usOrgSN, pstRecvPdu->stPduHead.usPduSN);            
            // boris: zero memcpy, if there is a dup, return none DRLC_SUCC status to caller, and let top entry to handle the memory controlling
            #if 0
            pl_l2_free_dl(pstRecvPdu->pucPayload);
            #endif
            pl_l2_free_dl(pstRecvPdu);
            return DRLC_ERR_PDU_NUM_MISMATCH;//lint !e438
        }
    }
    usRslt = um_pdu_insert_inorder(pstList, pstRecvPdu);
    if (DRLC_ERR_DUP_PDU == usRslt)
    {
        pl_log(ERR, "UM DRB receive duplicated TSN=%d,length=%d,discard!!",
            pstRecvPdu->stPduHead.usPduSN,
            pstRecvPdu->ulPayloadLen);
        // boris: zero memcpy, if there is a dup, return none DRLC_SUCC status to caller, and let top entry to handle the memory controlling
        #if 0
        pl_l2_free_dl(pstRecvPdu->pucPayload);
        #endif
        pl_l2_free_dl(pstRecvPdu);
        return DRLC_ERR_DUP_PDU;//lint !e438
    }
    if (DRLC_SUCC != usRslt)
    {
         // boris: zero memcpy, if there is a dup, return none DRLC_SUCC status to caller, and let top entry to handle the memory controlling
        #if 0
        pl_l2_free_dl(pstRecvPdu->pucPayload);
        #endif
        pl_l2_free_dl(pstRecvPdu);
        pl_log(ERR, "UM insert pdu fail, EC[%d]", usRslt);
        if (DRLC_ERR_PDU_NUM_MISMATCH == usRslt)
        {
            um_pdu_list_exception_handle(pstDrlcItem);
        }
        return usRslt;//lint !e438
    }
    pstDrlcItem->stReorderList.ulPduNum++;
    pstDrlcItem->stReorderList.ulDataLen += pstRecvPdu->ulPayloadLen;

    /*------------------------------------------------------------------------------------------*/
    /*------------------------- function splitting, not insertion related --------------------------------*/
    /*---------- update um var status, need to consider top entry memroy controlling ---------------------*/
    /*------------------------------------------------------------------------------------------*/

    usRslt = um_var_update(pstDrlcItem);
    if (DRLC_SUCC != usRslt)
    {
        pl_log(ERR, "UM update variable fail, EC[%d]",
            usRslt);
        // boris: zero memcpy unified controlling.
        // if there is an error, just log it out, not return non-DRLC_SUCC status here
        // because it is not related to current sdu payload manipulation. it is just a routine triggering for each sdu out of order.
        // which is that insertion operation is successful now.
        // return usRslt;
    }
    return DRLC_SUCC;
}
	

    /**********************************************************************
    Function:
        um_reorder_data_proc
    Description:
        This function is used to handle UM PDU
        and it is called in Drlc.cpp
    Input:
        U16 usRbTblIdx: RB context table index
        U8    *pucData: UM PDU data
        U32 ulPduLen: UM PDU data length
    Output:
        none
    Return:
        DRLC_SUCC
        DRLC_ERR_WRONG_RB_TBL
        DRLC_ERR_PDU_LEN
    Others:
    ************************************************************************/
    U16 um_reorder_data_proc(
        UM_REORDER_ITEM_S *pstUmItem,
        U16 usSn,
        U8* pucData,
        U32 ulSduLen)
    {
        /*local copy of the current handling pdu*/
        UM_PDU_S *pstRecvPdu = NULL;
        //UM_PDU_LIST_S *pstSduReorderList = NULL;
        U16 usRslt = DRLC_SUCC;
        //pstSduReorderList = &(pstUmItem->stReorderList);

        /****************顺序接收*********************/
        if (pstUmItem->usVRUR == usSn)
        {
            um_accept_new_sdu_in_order(pstUmItem);
            return DRLC_SUCC;
        }

        usRslt = um_check_pdu_in_dup_window(usSn, pstUmItem);
        if (DRLC_SUCC == usRslt)
        {
            /* already in local allocated memory, need to handle it, return none successful state.*/
            // boris: release data which is already after dma copied.
            pl_log(ERR, "%s: um_check_pdu_in_dup_window fail: ISN %d, SN %d, sduFrag %d usVRUR %d Len %d", 
                __FUNCTION__, pstUmItem->stRlcSduInfo.stPduHead.usOrgSN, 
                pstUmItem->stRlcSduInfo.stPduHead.usPduSN, pstUmItem->stRlcSduInfo.stPduHead.ucSduFragTag, pstUmItem->usVRUR, ulSduLen);            
            return DRLC_ERR_DUP_PDU;
        }

        usRslt = um_create_sdu(  pstUmItem->stRlcSduInfo, &pstRecvPdu);
        if ((NULL == pstRecvPdu) || (DRLC_SUCC != usRslt))
        {
            pl_log(ERR, "%s: create um pdu fail", __FUNCTION__);
            return DRLC_ERR_MALLOC_FAIL;
        }

        usRslt = um_accept_new_pdu_out_order(pstRecvPdu, pstUmItem);
        if (DRLC_SUCC != usRslt)
        {
            pl_log(ERR, "%s: accept new pdu error, EC[%d]", __FUNCTION__, usRslt);
            return usRslt;
        }

        return DRLC_SUCC;
    }
U16 drlc_um_data_proc(
    U8* pucData,
    U32 ulPduLen, 
    tDataSduHeader stDataSduHdr)
{
    U16                             usRslt = DRLC_SUCC;
    UM_PDU_HEAD_S              stUmPduHead;
    //UM_PDU_S* pstRecvPdu = NULL;
    PDU_HEAD_S    stPduHead;
    /*check pdu validity*/
    usRslt = drlc_um_pdu_check_validity(
        stDataSduHdr, ulPduLen, &stUmPduHead, &stPduHead);
    if (DRLC_SUCC != usRslt)
    {
        pl_log(ERR, "%s: "
            "check pdu validity fail! EC[%d]", __FUNCTION__, usRslt);
        return usRslt;
    }
    if(stDataSduHdr.initDestID == getSelfNodeId()) {
        U8 index = nodeIdToIndex(stDataSduHdr.initSrcID);
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucSourceNodeId = stDataSduHdr.initSrcID;
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucTarNodeId = stDataSduHdr.initDestID;
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.usRlcSduLen = stUmPduHead.usSdulen;
        // boris: zero copy. just pass the pointer.
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.pucRlcSdu  = pucData;
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.usOrgSN = stDataSduHdr.initSendSduSN;
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.usPduSN = stDataSduHdr.sduSendSN;
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucRouteHopMax = stDataSduHdr.routeHopMax;
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucRouteHopRemains = stDataSduHdr.routeHopRemains;
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucSduFragTag = (U8)(stDataSduHdr.sduFragTag);
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucMacOpt = (U8)(stDataSduHdr.macIdOptFlag);
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucPriority = (U8)(stDataSduHdr.priority);
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucCipherFlag = (U8)(stDataSduHdr.cipherFlag);
        g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.ucCipherInfo = (U8)(stDataSduHdr.cipherInfo);
        pl_memcpy(g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.aucDestNodeMacAddr,
                  stDataSduHdr.initDestNodeMacAddr,
                  MAC_ADDRESS_LENGTH);
        pl_memcpy(g_stDmacContext.rlcLastReorderContext[index].stUmItem.stRlcSduInfo.stPduHead.aucSrcNodeMacAddr,
                  stDataSduHdr.initSrcNodeMacAddr,
                  MAC_ADDRESS_LENGTH);
        usRslt = um_reorder_data_proc(&g_stDmacContext.rlcLastReorderContext[index].stUmItem,
                  stDataSduHdr.sduSendSN,
                  pucData,
                  stUmPduHead.usSdulen);
        return usRslt;
    } else {
        pl_log(DBG, "relay umck 1: i-sid %d i-did %d selfNodeId %d ISN %d, SN %d sduFrag %d Len %d",
                stDataSduHdr.initSrcID, stDataSduHdr.initDestID, getSelfNodeId(), 
                stDataSduHdr.initSendSduSN, stDataSduHdr.sduSendSN, 
                stDataSduHdr.sduFragTag, ulPduLen);
        // boris: zero copy memory.
        // release data memory inside...
        rx_send_data_to_tx(pucData, (U16)stUmPduHead.usSdulen, &stPduHead, SDU_TYPE_UM_DATA);
        
        return usRslt;
    }
}


#ifdef __cplusplus
//}
#endif
