#include "mac_rlc_common.h"
#include "pl_log.h"

#include "rx_mac_task.h"
#include "tx_mac_data_task.h"

#ifdef __cplusplus
extern "C" {
#endif

#undef THIS_MODULE
#define THIS_MODULE           MODULE_RXMAC

//REORDER_CONTEXT_S gstReorderContext[32];
extern dmacContext_t g_stDmacContext;
extern unsigned char cipherMode;

static inline u16 genArqTokenReceiveWindows(u32 rxToken){
    const u32 WIN_MSK = 0x000003FF;
    return (u16)(rxToken & WIN_MSK);

}
static inline u8 genArqTokenRsv(u32 rxToken){
    const u32 RSV_MSK = 0x0000003F;
    const u8  RSV_SHFT = 10;
    return (u8)((rxToken >> RSV_SHFT) & RSV_MSK);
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
U16 drlc_am_sdu_save(
    DRLC_AM_ITEM_S* pstDrlcItem,
    U8* pucData,
    U16 usDataLen,
    PDU_HEAD_S stPduHeadInfo)
{
    pstDrlcItem->stRlcSduInfo.usRlcSduLen = usDataLen;
    // boris: just pointer passing. either from new incoming data, or from reasmbled data.
    // btw: after reasmbled, the reasmbled control element will be NULLed. the ownership 
    //        of the reasmbled data will be passed to pstDrlcItem->stRlcSduInfo.pucRlcSdu
    pstDrlcItem->stRlcSduInfo.pucRlcSdu = pucData;
    pl_memcpy(&pstDrlcItem->stRlcSduInfo.stPduHead, &stPduHeadInfo, sizeof(PDU_HEAD_S));
    
    return DRLC_SUCC;
}


U16 drlc_am_buff_reasmb_sdu(DRLC_AM_ITEM_S* pstDrlcItem, U8* pucSduData, U16 usSduDataLen)
{
    // boris: zero memory copy, just pass the incoming data ptr(which is already allocated by dma movement)
    //         to pstDrlcItem->pucReasmbSdu.
    U8* pucReasmbSdu = pucSduData;
    // boris: SON solution, we could use SON-defined maximum SDU size to avoid memory adjusting.
    // TODO: could change usMallocSduLen from RLC_MAX_MALLOC_SDU_LEN to 
    //          SON defined max sdu size. not urgent. just minor optimized for better understanding.
    // U16 usMallocSduLen = RLC_MAX_MALLOC_SDU_LEN;
    pstDrlcItem->usReasmbSduLen = usSduDataLen;
    // boris: in SON, this protection will never be touched, just keep as a sanity check.
    if (pstDrlcItem->usReasmbSduLen > RLC_MAX_SDU_LEN)
    {
        plLog(FATAL, "%s: error reasmblen=%d",
            __FUNCTION__, pstDrlcItem->usReasmbSduLen);
        pstDrlcItem->usReasmbSduLen = 0;
        return DRLC_ERR_REASMB_LEN;
    }
    // boris: in SON, this protection will never be touched, just keep as a sanity check.
    if (pstDrlcItem->usReasmbSduLen > RLC_MAX_MALLOC_SDU_LEN)
    {
        plLog(WARN, "RB, %s: ReasmbSduLen[%d] > RLC_MAX_MALLOC_SDU_LEN",
            __FUNCTION__, pstDrlcItem->usReasmbSduLen);
        // usMallocSduLen = RLC_MAX_SDU_LEN;
    }
    /*no PDCP OFFSET, ginjia*/
    // boris: zero memory copy
    #if 0
    pucReasmbSdu = (U8*)pl_l2_malloc_dl(usMallocSduLen /* + RLC_PDCP_OFFSET * 2*/);      //MALLOC一块内存用来存放被组到多个PDU的SDU数据
    if (NULL == pucReasmbSdu)
    {
        plLog(ERR, "RB, %s: malloc failure len=%d!",
            __FUNCTION__, usMallocSduLen);
        pstDrlcItem->usReasmbSduLen = 0;
        return DRLC_ERR_MALLOC_FAIL;
    }
    /*no PDCP OFFSET, ginjia*/
    pl_memcpy(pucReasmbSdu /* + RLC_PDCP_OFFSET*/, pucSduData, pstDrlcItem->usReasmbSduLen);
    #endif
    // pucSduData ==> pucReasmbSdu ==> (pstDrlcItem->pucReasmbSdu)
    pstDrlcItem->pucReasmbSdu = pucReasmbSdu;
    return DRLC_SUCC;
}


U16 drlc_am_buff_reasmb_sdu_combine(
    DRLC_AM_ITEM_S* pstDrlcItem,
    U8* pucSduData,
    U16 usSduDataLen)
{
    U8* pucReasmbSdu = NULL;
    //U16 usMallocSduLen = RLC_MAX_MALLOC_SDU_LEN;
    U16 usSrcReasmbSduLen = 0;
    // keep current Reasmbled data length.
    usSrcReasmbSduLen = pstDrlcItem->usReasmbSduLen;
    // calc Reasmbled data length after data concatenation.
    pstDrlcItem->usReasmbSduLen += usSduDataLen;
    // Error if new Reasmbled data length is larger than RLC_MAX_SDU_LEN
    if (pstDrlcItem->usReasmbSduLen > RLC_MAX_SDU_LEN)
    {
        plLog(FATAL, "%s: error reasmblen=%d",
            __FUNCTION__, pstDrlcItem->usReasmbSduLen);
        pstDrlcItem->usReasmbSduLen = 0;
        // boris: should use memory release instead of free.
        #if 0
        pl_l2_free_dl(pstDrlcItem->pucReasmbSdu);
        #endif
        rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
        pstDrlcItem->pucReasmbSdu = NULL;
        return DRLC_ERR_REASMB_LEN;
    }
    // TODO: in general, below if( len > RLC_MAX_MALLOC_SDU_LEN) will never be true, could be optimized.[boris]
    // optimization method, just change RLC_MAX_MALLOC_SDU_LEN to RLC_MAX_SDU_LEN, and it will never go inside.
    // currently, the sdu size in SON is less than RLC_MAX_MALLOC_SDU_LEN, so it is safe now.
/*
    Understanding of the original code: 
    original meaning of this section of the code: allocation memory will be less than RLC_MAX_MALLOC_SDU_LEN,
    but if Reasmbled data length grow larger than RLC_MAX_MALLOC_SDU_LEN, there will be a second allocation adjusting, 
    which means, the smaller buffer of pucReasmbSdu will be release, and a maximum buffer of size RLC_MAX_SDU_LEN
    will be allocate again. After memory adjusting, original buffered data in smaller memory will be re-copied to the after-adjusted buffer.
*/
    if (pstDrlcItem->usReasmbSduLen > RLC_MAX_MALLOC_SDU_LEN)
    {
        plLog(WARN, "%s: Reasmble buffer size adjusting occur,usReasmbSduLen %d", __FUNCTION__, pstDrlcItem->usReasmbSduLen);
        if (usSrcReasmbSduLen <= RLC_MAX_MALLOC_SDU_LEN)       //之前MALLOC的BUFF不够大，需重新MALLOC一块大的BUFF，并将之前保存的部分SDU拷入新的BUFF
        {
            /*no PDCP OFFSET, ginjia*/
            // boris: zero copy mem
            #if 0
            pucReasmbSdu = (U8*)pl_l2_malloc_dl(RLC_MAX_SDU_LEN /*+ RLC_PDCP_OFFSET * 2*/);
            #endif
            pucReasmbSdu = rxMacMemoryAlloc(RLC_MAX_SDU_LEN /*+ RLC_PDCP_OFFSET * 2*/, __func__, __LINE__);
            if (NULL == pucReasmbSdu)
            {
                // boris: zero copy mem
                #if 0
                pl_l2_free_dl(pstDrlcItem->pucReasmbSdu);
                #endif
                rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
                pstDrlcItem->pucReasmbSdu = NULL;
                pstDrlcItem->usReasmbSduLen = 0;
                return DRLC_ERR_MALLOC_FAIL;
            }
            // boris: data storage adjusting. from small one to larger one
            pl_memcpy(pucReasmbSdu, pstDrlcItem->pucReasmbSdu, (usSrcReasmbSduLen /* + RLC_PDCP_OFFSET*/));
            // boris: zero copy mem
            #if 0
            pl_l2_free_dl(pstDrlcItem->pucReasmbSdu);
            #endif
            // release small mem addr.
            rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
            // re-assign the control var by larger mem addr just allocated above.
            pstDrlcItem->pucReasmbSdu = pucReasmbSdu;
        }
    }
    /*no PDCP OFFSET, ginjia*/
    // boris:  concatenate the incoming data with(after) the current data section.
    // (pstDrlcItem->usReasmbSduLen - usSrcReasmbSduLen) could be replaced by usSduDataLen for better understanding.
    pl_memcpy(pstDrlcItem->pucReasmbSdu /* + RLC_PDCP_OFFSET*/ + usSrcReasmbSduLen, pucSduData,
        (pstDrlcItem->usReasmbSduLen - usSrcReasmbSduLen));       //将新解出的部分SDU拷入
    return DRLC_SUCC;
}


/**********************************************************************
Function:

Description:
    This function used to reassemble sdus from a rlc am pdu.
Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_sdu_send_to_reorder(
    DRLC_AM_ITEM_S* pstDrlcItem,
    U8* pucData,
    U16 usDataLen,
    PDU_HEAD_S stPduHeadInfo)
{
    U16               usRslt = DRLC_SUCC;
    U8* pucReasmbSdu = NULL;
    U16               usReasmbSduLen = 0;
    U8* pucSdu = NULL;
    U16               usSduLen = 0;
    pucReasmbSdu = pstDrlcItem->pucReasmbSdu;
    usReasmbSduLen = pstDrlcItem->usReasmbSduLen;
    usSduLen = usReasmbSduLen + usDataLen;
    if (NULL == pucReasmbSdu)
    {
        if (usSduLen > RLC_MAX_SDU_LEN)
        {
            plLog(ERR, "%s: sdu_Length fail, EC[%d]", __FUNCTION__, usRslt);
            return DRLC_ERR_SDU_LEN_FAIL;
        }
        pucSdu = pucData; // no combine
    }
    else
    {
        usRslt = drlc_am_buff_reasmb_sdu_combine(pstDrlcItem, pucData, usDataLen);   //pucData指向的是整个SDU的最后一部分分段
        if (DRLC_SUCC != usRslt)
        {
            plLog(ERR, "%s: sdu_combine fail, EC[%d]", __FUNCTION__, usRslt);
            return usRslt;
        }
        pucSdu = pstDrlcItem->pucReasmbSdu;
        pstDrlcItem->usReasmbSduLen = 0;
        pstDrlcItem->pucReasmbSdu = NULL;
        // boris: zero memory copy, release incoming data after sdu concatenation.
        rxMacMemoryRelease(pucData);        
    }
    drlc_am_sdu_save(pstDrlcItem, pucSdu, usSduLen, stPduHeadInfo);
    return DRLC_SUCC;
}


U16 drlc_am_reasmb_sdu(
    DRLC_AM_ITEM_S* pstDrlcItem,
    U8* pucPayload,
    U16 usSduNum,
    U16* pusSdulen,
    U16 usFI,
    PDU_HEAD_S stPduHeadInfo)
{
    U16               usRslt = DRLC_SUCC;
    U8* pucCurSrcData = NULL;
    U8* pucReasmbSdu = NULL;
    U16               ulReasmbSduLen = 0;
    U16* pusSrcSduLen = NULL;
    U16               usSrcSduNum = 0;
    U16               usSduIdx = 0;
    pucCurSrcData = pucPayload;
    ulReasmbSduLen = pstDrlcItem->usReasmbSduLen;
    pucReasmbSdu = pstDrlcItem->pucReasmbSdu;
    pusSrcSduLen = pusSdulen;
    usSrcSduNum = usSduNum;

    plLog(DBG, "am reasmb sdu Isn %d sn %d usFI %d-%d len %d", 
        stPduHeadInfo.usOrgSN, stPduHeadInfo.usPduSN, usFI, stPduHeadInfo.ucSduFragTag, pusSdulen[0]);

    switch (usFI)
    {
    case 0:
    {
        if ((0 != ulReasmbSduLen) || (NULL != pucReasmbSdu))
        {
            plLog(INF, "FI[0],reassemble len=%d error, should be 0", ulReasmbSduLen);
            pstDrlcItem->usReasmbSduLen = 0;
            // boris: should use memory release instead of free.
            // error handling, release reasmbled sdu buffer ptr.
            // [bug report] boris: pucReasmbSdu == pstDrlcItem->pucReasmbSdu == NULL
            //                  could not do memory release. so check cond need be added.
            #if 0
            pl_l2_free_dl(pstDrlcItem->pucReasmbSdu); 
            #endif
            if(pstDrlcItem->pucReasmbSdu){
                rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
                pstDrlcItem->pucReasmbSdu = NULL;
            }
        }
        // boris: usSrcSduNum always be 1, which is originated in drlc_am_data_pdu_check_validity
        for (usSduIdx = 0; usSduIdx < usSrcSduNum; usSduIdx++)
        {
            usRslt = drlc_am_sdu_send_to_reorder(pstDrlcItem,
                pucCurSrcData,
                pusSrcSduLen[usSduIdx],
                stPduHeadInfo);
            if (DRLC_SUCC != usRslt)
            {
                plLog(FATAL, "%s: sdu send fail,FI[0], EC[%d]", __FUNCTION__, usRslt);
                return usRslt;
            }
            pucCurSrcData += pusSrcSduLen[usSduIdx];
        }
        break;
    }
    case 1:
    {
        if ((0 != ulReasmbSduLen) || (NULL != pucReasmbSdu))
        {
            pl_log(INF, "FI[1],reassemble len=%d error, should be 0", ulReasmbSduLen);
            pstDrlcItem->usReasmbSduLen = 0;
            // boris: should use memory release instead of free.
            // [bug report] boris: pucReasmbSdu == pstDrlcItem->pucReasmbSdu == NULL
            //                  could not do memory release. so check cond need be added.
            #if 0
            pl_l2_free_dl(pstDrlcItem->pucReasmbSdu);
            #endif
            if(pstDrlcItem->pucReasmbSdu){
                rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
                pstDrlcItem->pucReasmbSdu = NULL;
            }
        }
        // boris: usSrcSduNum always be 1, which is originated in drlc_am_data_pdu_check_validity
        //          so, in this case (case 1), there is no chance to call drlc_am_sdu_send_to_reorder below
        //          only drlc_am_buff_reasmb_sdu will be called. so, with this assuption, assert could be add here in side of the for-loop
        for (usSduIdx = 0; usSduIdx < (usSrcSduNum - 1); usSduIdx++)
        {
            usRslt = drlc_am_sdu_send_to_reorder(pstDrlcItem,
                pucCurSrcData,
                pusSrcSduLen[usSduIdx],
                stPduHeadInfo);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(FATAL, "%s: sdu send fail,FI[1], EC[%d]", __FUNCTION__, usRslt);
                return usRslt;
            }
            pucCurSrcData += pusSrcSduLen[usSduIdx];
        }
        usRslt = drlc_am_buff_reasmb_sdu(pstDrlcItem, pucCurSrcData, pusSrcSduLen[usSduIdx]);
        if (DRLC_SUCC != usRslt)
        {
            pl_log(ERR, "%s: buff_sdu fail,FI[1], EC[%d]", __FUNCTION__, usRslt);
            return usRslt;
        }
        break;
    }
    case 2:
    {
        if ((0 == ulReasmbSduLen) || (NULL == pucReasmbSdu))
        {
            pl_log(INF, "FI[2],reassemble sdu len error, should not be 0");
            pstDrlcItem->usReasmbSduLen = 0;
            // [bug report] boris: pucReasmbSdu == pstDrlcItem->pucReasmbSdu == NULL
            //                  could not do memory release. so check cond need be added.
            #if 0
            pl_l2_free_dl(pstDrlcItem->pucReasmbSdu);
            #endif
            if(pstDrlcItem->pucReasmbSdu){
                rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
                pstDrlcItem->pucReasmbSdu = NULL;
            }

            pucCurSrcData += pusSdulen[0];
            usSduIdx = 1;
            if (usSduIdx == usSrcSduNum)
            {
                return DRLC_ERR_REASMB_LEN;
            }
        }
        for (; usSduIdx < usSrcSduNum; usSduIdx++)
        {
            usRslt = drlc_am_sdu_send_to_reorder(pstDrlcItem,
                pucCurSrcData,
                pusSrcSduLen[usSduIdx],
                stPduHeadInfo);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(FATAL, "%s: sdu send fail,FI[2], EC[%d]", __FUNCTION__, usRslt);
                return usRslt;
            }
            pucCurSrcData += pusSrcSduLen[usSduIdx];
        }
        break;
    }
    case 3:
    {
        if ((0 == ulReasmbSduLen) || (NULL == pucReasmbSdu))
        {
            pl_log(INF, "FI[3],reassemble sdu len error, should not be 0");
            pstDrlcItem->usReasmbSduLen = 0;
            if(pstDrlcItem->pucReasmbSdu)
            {
                rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
                pstDrlcItem->pucReasmbSdu = NULL;
            }
            pucCurSrcData += pusSdulen[0];
            usSduIdx = 1;
            if (usSduIdx == usSrcSduNum)
            {
                return DRLC_ERR_REASMB_LEN;
            }
        }

        usRslt = drlc_am_buff_reasmb_sdu_combine(pstDrlcItem, pucCurSrcData, pusSrcSduLen[usSduIdx]);  //当前处理的部分SDU是整个SDU的中间部分
        if (DRLC_SUCC != usRslt)
        {
            pl_log(ERR, "%s: sdu_combine fail,FI[3], EC[%d]", __FUNCTION__, usRslt);
            return usRslt;
        }

        rxMacMemoryRelease(pucCurSrcData);        

        break;
    }
    default:
    {
        pl_log(FATAL, "%s: error seg fi[%d]", __FUNCTION__, usFI);
        return DRLC_ERR_PDU_FI;
    }
    }
    return DRLC_SUCC;
}


void drlc_am_free_pdu(DRLC_AM_PDU_S* pstPdu, BOOL flushPayload)
{
    if (NULL == pstPdu)
    {
        pl_log(ERR, "drlc am free null pdu");
        return;
    }
    if (pstPdu->pstSeg->pucPayload != NULL && flushPayload) {
        // boris: zero memory copy.
        #if 0
        pl_l2_free_dl(pstPdu->pstSeg->pucPayload);
        #endif
        rxMacMemoryRelease(pstPdu->pstSeg->pucPayload);
    }
    pl_l2_free_dl(pstPdu->pstSeg);
    pl_l2_free_dl(pstPdu);
}
U16 drlc_am_free_pdu_node(DRLC_AM_PDU_S* pstPdu, BOOL flushPayload)
{
    DRLC_AM_PDU_SEG_S* pstNextSeg = NULL;
    DRLC_AM_PDU_SEG_S* pstCurSeg = NULL;
    U8                  ucSegNum = 0;
    if (NULL == pstPdu)
    {
        pl_log(ERR, "drlc am free null pdu node");
        return DRLC_ERR_FREE_NULL_PDU;
    }
    ucSegNum = pstPdu->ucSegNum;
    pstCurSeg = pstPdu->pstSeg;
    while (NULL != pstCurSeg)
    {
        if (0 == ucSegNum)
        {
            pl_log(FATAL, "%s: seg num mismatch", __FUNCTION__);
            pl_l2_free_dl(pstPdu);
            return DRLC_ERR_SEG_NUM_MISMATCH;
        }
        ucSegNum--;
        pstNextSeg = pstCurSeg->pstNextSeg;

        /*check whether valid sdu segment*/
        if (pstCurSeg->pucPayload > 0 && flushPayload) {
            // boris: zero memory copy
            #if 0
            pl_l2_free_dl(pstCurSeg->pucPayload);
            #endif
            rxMacMemoryRelease(pstCurSeg->pucPayload);
        }
        pl_l2_free_dl(pstCurSeg);
        pstCurSeg = pstNextSeg;
    }
    pl_l2_free_dl(pstPdu);
    return DRLC_SUCC;
}

/**********************************************************************
Function:
    drlc_am_pdu_list_flush
Description:
    This function is used to flush list
Input:
    DRLC_AM_PDU_LIST_S* pstList
Output:
    none
Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_pdu_list_flush(
    DRLC_AM_PDU_LIST_S* pstList) {
    DRLC_AM_PDU_S* pstNextNode = NULL;
    DRLC_AM_PDU_S* pstCurNode = NULL;
    U16                usRslt = DRLC_SUCC;
    U32                 ulPduNum = 0;

    if (NULL == pstList)
    {
        pl_log(ERR, "%s: list is null", __FUNCTION__);
        return DRLC_ERR_NULL_PDU_LIST;
    }

    pstCurNode = pstList->pstHeadPdu;
    ulPduNum = pstList->ulPduNum;
    while (NULL != pstCurNode)
    {
        if (0 == ulPduNum)
        {
            pl_log(ERR, "%s: pdu num mismatch", __FUNCTION__);
            //#pragma warning(disable:4127)
            pl_memset(pstList, 0, sizeof(DRLC_AM_PDU_LIST_S));
            //#pragma warning(default:4127)
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
        ulPduNum--;

        pstNextNode = pstCurNode->pstNextPdu;

        usRslt = drlc_am_free_pdu_node(pstCurNode, TRUE);
        if (DRLC_SUCC != usRslt)
        {
            pl_log(FATAL, "%s: "
                "free node fail, EC[%d]", __FUNCTION__, usRslt);
        }

        pstCurNode = pstNextNode;
    }

    //#pragma warning(disable:4127)
    pl_memset(pstList, 0, sizeof(DRLC_AM_PDU_LIST_S));
    //#pragma warning(default:4127)

    return DRLC_SUCC;
}

U16 drlc_am_pdu_list_insert_inorder(
    DRLC_AM_PDU_LIST_S* pstList,
    DRLC_AM_PDU_S* pstPduNode,
    DRLC_AM_PDU_S** ppstInsertPdu)
{
    DRLC_AM_PDU_S* pstCurPdu = NULL;
    DRLC_AM_PDU_S* pstPrePdu = NULL;
    //DRLC_AM_PDU_SEG_S* pstSeg = NULL;
    //U16                 usRslt = DRLC_SUCC;
    U32                 ulPduNum = 0;
    *ppstInsertPdu = NULL;
    //pstSeg = pstPduNode->pstSeg;
    if (NULL == pstList->pstHeadPdu)
    {
        pstList->pstHeadPdu = pstPduNode;
        pstList->pstTailPdu = pstPduNode;
        pstList->ulPduNum++;
        pstList->ulDataLen += pstPduNode->ulSegsLen;
        pl_log(TRC, "Insert as head: TSN=%d,list_PDUnum=%d, head_TSN = tail_TSN = %d",
            pstPduNode->stPduHead.usPduSN,
            pstList->ulPduNum,
            pstList->pstTailPdu->stPduHead.usPduSN);
        *ppstInsertPdu = pstPduNode;
        return DRLC_SUCC;
    }
    if (L2_DIFF_MOD(pstList->pstTailPdu->stPduHead.usPduSN,
        pstPduNode->stPduHead.usPduSN,
        RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
    {
        pstList->pstTailPdu->pstNextPdu = pstPduNode;
        pstList->pstTailPdu = pstPduNode;
        pstList->ulPduNum++;
        pstList->ulDataLen += pstPduNode->ulSegsLen;
        pl_log(TRC, "Insert as tail: TSN=%d, list_PDUnum=%d, head_TSN=%d, tail_TSN=%d",
            pstPduNode->stPduHead.usPduSN,
            pstList->ulPduNum,
            pstList->pstHeadPdu->stPduHead.usPduSN,
            pstList->pstTailPdu->stPduHead.usPduSN);
        *ppstInsertPdu = pstPduNode;
        return DRLC_SUCC;
    }
    ulPduNum = pstList->ulPduNum;
    pstCurPdu = pstList->pstHeadPdu;
    while (NULL != pstCurPdu)
    {
        if (0 == ulPduNum)
        {
            pl_log(FATAL, "%s: pdu num mismatch", __FUNCTION__);
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
        ulPduNum--;
        if (L2_DIFF_MOD(pstPduNode->stPduHead.usPduSN, pstCurPdu->stPduHead.usPduSN,
            RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
        {
            pstList->ulPduNum++;
            pstList->ulDataLen += pstPduNode->ulSegsLen;
            if (NULL == pstPrePdu)
            {
                pstList->pstHeadPdu = pstPduNode;
                pstPduNode->pstNextPdu = pstCurPdu;
                pl_log(TRC, "Insert before head: TSN=%d,list_PDUnum=%d, head_TSN=%d, tail_TSN=%d",
                    pstPduNode->stPduHead.usPduSN,
                    pstList->ulPduNum,
                    pstList->pstHeadPdu->stPduHead.usPduSN,
                    pstList->pstTailPdu->stPduHead.usPduSN);
            }
            else
            {
                pstPrePdu->pstNextPdu = pstPduNode;
                pstPduNode->pstNextPdu = pstCurPdu;
                pl_log(TRC, "Insert in middle: TSN=%d,list_PDUnum=%d, head_TSN=%d, tail_TSN=%d",
                    pstPduNode->stPduHead.usPduSN,
                    pstList->ulPduNum,
                    pstList->pstHeadPdu->stPduHead.usPduSN,
                    pstList->pstTailPdu->stPduHead.usPduSN);
            }
            *ppstInsertPdu = pstPduNode;
            return DRLC_SUCC;
        }
        if (pstPduNode->stPduHead.usPduSN == pstCurPdu->stPduHead.usPduSN)
        {
            pl_log(ERR, "%s: discard duplicated pdu SN[%d],RF[%d],So[%d]~[%d]", __FUNCTION__,
                pstPduNode->stPduHead.usPduSN,
                pstPduNode->pstSeg->stSegHead.ucRF,
                pstPduNode->pstSeg->stSegHead.usSOStart,
                pstPduNode->pstSeg->stSegHead.usSOEnd);
            // boris: for duplicated data, do not have to flush payload inside this insertion routine. 
            //          hand it over to top caller by just returning error status.
            // drlc_am_free_pdu(pstPduNode, FALSE);
            return DRLC_ERR_DUP_PDU;

        }
        pstPrePdu = pstCurPdu;
        pstCurPdu = pstCurPdu->pstNextPdu;
    }
    return DRLC_ERR_LIST_NODE_INFO;
}
U16 drlc_am_create_pdu_node(U32 ulPayLoadLen,
    DRLC_AM_PDU_S** ppstPdu)
{
    DRLC_AM_PDU_S* pstPdu = NULL;
    *ppstPdu = NULL;
    pstPdu = (DRLC_AM_PDU_S*)pl_l2_malloc_dl(sizeof(DRLC_AM_PDU_S));
    if (NULL == pstPdu)
    {
        pl_log(ERR, "%s "
            "malloc DRLC_AM_PDU_S failure"
            "len=%d", __FUNCTION__, sizeof(DRLC_AM_PDU_S));
        return DRLC_ERR_MALLOC_FAIL;
    }
    pstPdu->pstSeg = (DRLC_AM_PDU_SEG_S*)pl_l2_malloc_dl(sizeof(DRLC_AM_PDU_SEG_S));
    if (NULL == pstPdu->pstSeg)
    {
        pl_log(ERR, "%s: "
            "malloc DRLC_AM_PDU_SEG_S failure "
            "len=%d", __FUNCTION__, sizeof(DRLC_AM_PDU_SEG_S));
        pl_l2_free_dl(pstPdu);
        return DRLC_ERR_MALLOC_FAIL;
    }

    /* no payload for dummy pdu */
    if (ulPayLoadLen > 0) {
        // boris: zero memory allocation
        #if 0
        pstPdu->pstSeg->pucPayload = (U8*)pl_l2_malloc_dl(ulPayLoadLen);
        if (NULL == pstPdu->pstSeg->pucPayload)
        {
            pl_log(ERR, "%s: malloc data failure "
            "len=%d", __FUNCTION__, ulPayLoadLen);
            pl_l2_free_dl(pstPdu->pstSeg);
            pl_l2_free_dl(pstPdu);
            return DRLC_ERR_MALLOC_FAIL;
        }
        #endif
        // boris: zero memory allocation, just a hack for zero memory allocation to avoid memory allocation. use 1 as the magic number.
        pstPdu->pstSeg->pucPayload = (U8*)0x1;

    }
    else
    {
        pstPdu->pstSeg->pucPayload = NULL;
    }
	
    *ppstPdu = pstPdu;
    return DRLC_SUCC;
}
U16 drlc_am_data_pdu_check_validity(
    tDataSduHeader stDataSduHdr,
    U32 ulPduLen,
    PDU_HEAD_S* pstPduCommonInfo,
    DRLC_AM_PDU_SEG_HEAD_INFO_S* pstSegInfo)
{
    /*minimum value of data pdu is RLC_PDU_10BIT_FIXED_HDR_LEN+1*/
    // boris: zero copy, ulPduLen is sdu data payload length instead of total sdu length now
    if (ulPduLen ==  0)
    {
        pl_log(ERR, "%s: receive invalid"
            "AM pdu, pdu len=%d", __FUNCTION__, ulPduLen);
        return DRLC_ERR_PDU_LEN;
    }
#ifndef PC_TEST
    pl_log(RX_MAC_SYS_DBG_LVL, "amck: isid %d idid %d, isn %d, sn %ld, fi %d, Len %ld", 
                stDataSduHdr.initSrcID, stDataSduHdr.initDestID, stDataSduHdr.initSendSduSN, 
                stDataSduHdr.sduSendSN, stDataSduHdr.sduFragTag, ulPduLen);
#endif

    pstPduCommonInfo->ucSourceNodeId = (U8)stDataSduHdr.initSrcID;

    pstPduCommonInfo->ucTarNodeId =(U8)stDataSduHdr.initDestID;
    pstPduCommonInfo->usOrgSN = (U16)stDataSduHdr.initSendSduSN;//lint !e835

    pstPduCommonInfo->usPduSN = stDataSduHdr.sduSendSN;//lint !e835
    pl_memcpy(pstPduCommonInfo->aucDestNodeMacAddr, 
        stDataSduHdr.initDestNodeMacAddr, 
        MAC_ADDRESS_LENGTH);
    pl_memcpy(pstPduCommonInfo->aucSrcNodeMacAddr, 
        stDataSduHdr.initSrcNodeMacAddr, 
        MAC_ADDRESS_LENGTH);
    pstPduCommonInfo->ucRouteHopMax = (U8)stDataSduHdr.routeHopMax;
    pstPduCommonInfo->ucRouteHopRemains = (U8)stDataSduHdr.routeHopRemains;
    pstPduCommonInfo->ucMacOpt = (U8)(stDataSduHdr.macIdOptFlag);
    pstPduCommonInfo->ucPriority = (U8)(stDataSduHdr.priority);
    pstPduCommonInfo->ucCipherFlag = (U8)(stDataSduHdr.cipherFlag);
    pstPduCommonInfo->ucCipherInfo = stDataSduHdr.cipherInfo;   
    pstSegInfo->ucSegFI = (U8)(stDataSduHdr.sduFragTag);

    pstSegInfo->ucLastSegFlag = L2_FLAG_VALID;
    pstSegInfo->usSOStart = RLC_SO_MINIMUM;

    pstSegInfo->usSduNum = 1;

    // boris: zero copy, ulPduLen is sdu data payload length instead of total sdu length now
    pstSegInfo->ausSdulen[0] = (U16)(ulPduLen);
    if (L2_PARSE_MAC == stDataSduHdr.macIdOptFlag)
    {
        pstSegInfo->ulHeadLen = RLC_PDU_FIXED_AM_HDR_LEN + RLC_PDU_FIXED_MAC_LEN;
    }
    else
    {
        pstSegInfo->ulHeadLen = RLC_PDU_FIXED_AM_HDR_LEN;
    }
    if (pstSegInfo->ausSdulen[0] > RLC_MAX_SDU_LEN)
    {
        pl_log(ERR, "%s: error sdu length[%d]",
            __FUNCTION__, pstSegInfo->ausSdulen[0]);
        return DRLC_ERR_SDU_LEN_FAIL;
    }

    // boris: zero copy, ulPduLen is already data sdu now.
#if 0
    pstSegInfo->usSOEnd = (pstSegInfo->usSOStart)
        + (U16)((ulPduLen - pstSegInfo->ulHeadLen) - 1);
#endif
    pstSegInfo->usSOEnd = (pstSegInfo->usSOStart)
        + (U16)((ulPduLen) - 1);

    if (pstSegInfo->usSOEnd > RLC_SO_MAXIMUM)
    {
        pl_log(ERR, "%s: "
            "error so_end[%d]", __FUNCTION__, pstSegInfo->usSOEnd);
        return DRLC_ERR_SO_END;
    }

    return DRLC_SUCC;
}

VOID drlc_am_pdu_list_exception_handle(DRLC_AM_ITEM_S* pstDrlcItem)
{
    DRLC_AM_PDU_LIST_S* pstReorderList = NULL;
    U16                                 usVRH = 0;
    pstReorderList = &(pstDrlcItem->stReorderList);
    usVRH = pstDrlcItem->usVRH;
    pstDrlcItem->usVRR = usVRH;
    pstDrlcItem->usVRX = usVRH;
    pstDrlcItem->usVRMS = usVRH;
    pstDrlcItem->usVRMR = (usVRH + RLC_BIT_WINDOW_SIZE) % RLC_BIT_SN_MODULUS;
    pstDrlcItem->usExpectAsmbTSN = usVRH;
    pstDrlcItem->usExpectAsmbSO = RLC_SO_MINIMUM;
    pstDrlcItem->usReasmbSduLen = 0;
    // boris: zero memory copy.
    if(pstDrlcItem->pucReasmbSdu){
        #if 0
        pl_l2_free_dl(pstDrlcItem->pucReasmbSdu);
        #endif
        rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
        pstDrlcItem->pucReasmbSdu = NULL;
    }
    pl_memset(&(pstDrlcItem->stRlcSduInfo), 0, sizeof(L2_DL_RLC_SDU_INFO_S));
    if (TIMER_TRUE == pstDrlcItem->stTimerReorder.runFlag)
    {
        drlc_am_stop_reordering(&pstDrlcItem->stTimerReorder);
    }
    // TODO: do we need to flush payload and list node to avoid  memory leak? [boris]
    // flush function is already there, not used yet, could be called right here.
    pl_memset(pstReorderList, 0, sizeof(DRLC_AM_PDU_LIST_S));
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
U16 drlc_am_update_vrr(
    DRLC_AM_PDU_S* pstBasePdu,
    DRLC_AM_ITEM_S* pstDrlcItem)
{
    U16                             usVRR = 0;
    U16                             usVRMR = 0;
    DRLC_AM_PDU_LIST_S* pstReorderList = NULL;
    DRLC_AM_PDU_S* pstCurPdu = NULL;
    DRLC_AM_PDU_S* pstListHead = NULL;


    pstReorderList = &(pstDrlcItem->stReorderList);
    pstListHead = pstReorderList->pstHeadPdu;

    usVRR = pstDrlcItem->usVRR;

    pstCurPdu = pstListHead;
    if (pstBasePdu->stPduHead.usPduSN == usVRR)
    {
        while (NULL != pstCurPdu)
        {
            if (usVRR != pstCurPdu->stPduHead.usPduSN)
            {
                break;
            }
            usVRR = (usVRR + 1) % RLC_BIT_SN_MODULUS;
            pstCurPdu = pstCurPdu->pstNextPdu;
        }
        pstDrlcItem->usVRR = usVRR;

        usVRMR = (usVRR + RLC_BIT_WINDOW_SIZE) % RLC_BIT_SN_MODULUS;
        pstDrlcItem->usVRMR = usVRMR;
        pl_log(TRC, "%s: updated VR_R=%d VR_MR=%d", __FUNCTION__, usVRR, usVRMR);
    }
    return DRLC_SUCC;
}//lint !e818

/**********************************************************************
Function:

Description:

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_update_vrms(
    DRLC_AM_PDU_S* pstBasePdu,
    DRLC_AM_ITEM_S* pstDrlcItem)
{
    U16                             usVRMS = 0;
    DRLC_AM_PDU_S* pstCurPdu = NULL;
    U16                             usCurSn = 0;

    usVRMS = pstDrlcItem->usVRMS;
    //pstCurPdu = pstListHead;                             
    if (pstBasePdu->stPduHead.usPduSN == usVRMS)
    {
        usCurSn = usVRMS;
        pstCurPdu = pstBasePdu;
        while (NULL != pstCurPdu)
        {
            if (usCurSn != pstCurPdu->stPduHead.usPduSN)
            {
                break;
            }
            usCurSn = (usCurSn + 1) % RLC_BIT_SN_MODULUS;
            pstCurPdu = pstCurPdu->pstNextPdu;
        }
        usVRMS = usCurSn;
        pstDrlcItem->usVRMS = usVRMS;

        pl_log(TRC, "%s: updated VR_MS= %d", __FUNCTION__, usVRMS);
    }
    return DRLC_SUCC;
}
/**********************************************************************
Function:
    drlc_am_dump_data_to_reassemble
Description:
    This function is used to reassemble RLC SDUs from any byte segments
            of AMD PDUs with SN that falls
        outside of the receiving window and
        in-sequence byte segments of the AMD PDU
        with SN = VR(R), remove RLC headers when doing so
        and deliver the reassembled RLC SDUs to upper layer
        in sequence if not delivered before;
Input:
   U16 usRbTblIdx: RB Table Index
Output:
    none
Return:
    DRLC_SUCC
    DRLC_ERR_PDU_NUM_MISMATCH
    DRLC_ERR_SEG_NUM_MISMATCH
    DRLC_ERR_REASMB_PDU
Others:
************************************************************************/
U16 drlc_am_dump_data_to_reassemble(DRLC_AM_ITEM_S* pstDrlcItem)
{
    U16                         usRslt = DRLC_SUCC;
    DRLC_AM_PDU_LIST_S* pstReorderList = NULL;
    DRLC_AM_PDU_S* pstCurPdu = NULL;
    DRLC_AM_PDU_S* pstNextPdu = NULL;
    DRLC_AM_PDU_SEG_S* pstCurSeg = NULL;
    U32                         ulPduNum = 0;
    U8                          ucSegNum = 0;
    U16                         usCurSN = 0;

    pstReorderList = &(pstDrlcItem->stReorderList);

    pstCurPdu = pstReorderList->pstHeadPdu;
    ulPduNum = pstReorderList->ulPduNum;

    while (NULL != pstCurPdu)
    {
        if (0 == ulPduNum)
        {
            pl_log(FATAL, "%s: pdu num mismatch", __FUNCTION__);
            drlc_am_pdu_list_exception_handle(pstDrlcItem);
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
        ulPduNum--;

        pstNextPdu = pstCurPdu->pstNextPdu;
        usCurSN = pstCurPdu->stPduHead.usPduSN;

        /*SN > VR(R) 处理结束*/
        if ((L2_DIFF_MOD(pstDrlcItem->usVRR, usCurSN,
            RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE))
        {
            break;
        }

        /*SN大于等于1024*/
        if (usCurSN >= RLC_BIT_SN_MODULUS)
        {
            pl_log(FATAL, "%s:error list node sn[%d],VRR[%d]",
                __FUNCTION__, usCurSN, pstDrlcItem->usVRR);
            drlc_am_pdu_list_exception_handle(pstDrlcItem);
            return DRLC_ERR_PDU_LIST_EXCEPTION;
        }

        /*SN == VR(R), reassemble RLC SDUs from in-sequence byte segments
        of the AMD PDU with SN = VR(R)*/
        if (pstCurPdu->stPduHead.usPduSN == pstDrlcItem->usVRR)
        {
            pl_log(FATAL, "%s: "
                "SN=VR_R[%d] is completed received：", __FUNCTION__, pstDrlcItem->usVRR);
            return DRLC_ERR_REASMB_PDU;
        }

        /*check next expect reassemble TSN*/
        if (usCurSN != pstDrlcItem->usExpectAsmbTSN)
        {
            pstDrlcItem->usReasmbSduLen = 0;
            pl_log(WARN, "%s: "
                "expect_TSN=%d, cur_TSN=%d",
                __FUNCTION__,
                pstDrlcItem->usExpectAsmbTSN,
                usCurSN);
        }
        pstDrlcItem->usExpectAsmbTSN
            = (usCurSN + 1) % RLC_BIT_SN_MODULUS;

        /*reassemble pdu from first segment until last one*/
        pl_log(TRC, "%s: SN=%d", __FUNCTION__, usCurSN);
        ucSegNum = pstCurPdu->ucSegNum;
        pstCurSeg = pstCurPdu->pstSeg;
        while (NULL != pstCurSeg)
        {
            if (0 == ucSegNum)
            {
                pl_log(FATAL, "%s: "
                    "seg num mismatch", __FUNCTION__);
                return DRLC_ERR_SEG_NUM_MISMATCH;
            }
            ucSegNum--;

            if (L2_FLAG_INVALID == pstCurSeg->ucAsmbFlag)
            {
                usRslt = drlc_am_reasmb_sdu(pstDrlcItem,
                    pstCurSeg->pucPayload,
                    pstCurSeg->stSegHead.usSduNum,
                    pstCurSeg->stSegHead.ausSdulen,
                    (U16)pstCurSeg->stSegHead.ucSegFI,
                    pstCurPdu->stPduHead);
                if (DRLC_SUCC != usRslt)
                {
                    pl_log(ERR, "%s: "
                        "Seg reassemble sdu fail, EC[%d]", __FUNCTION__, usRslt);
                    //不应该返回失败，当前PDU需要释放后面的PDU需要继续处理
                    //return usRslt;
                    // boris: zero memory copy. unify memory release behavior in the caller of drlc_am_reasmb_sdu.
                    rxMacMemoryRelease(pstCurSeg->pucPayload);
                    pstCurSeg->pucPayload = NULL;
                }
            }
            pstCurSeg = pstCurSeg->pstNextSeg;
        }

        /*一个PDU重组完成后，将保存的RLC SDU递交给DPDCP*/
        if (pstDrlcItem->stRlcSduInfo.usRlcSduLen > 0)
        {
            /*send data to des*/
            if(pstCurPdu->stPduHead.ucTarNodeId == getSelfNodeId() /*stub CurrentNodeId*/) {
                // boris: zero memory copy. unify memory release behavior in the caller of the am reorder proc.
                U16 ret = DRLC_SUCC;
                ret = am_reorder_data_proc(&g_stDmacContext.rlcLastReorderContext[nodeIdToIndex(pstCurPdu->stPduHead.ucSourceNodeId)].stAmItem,
                    &pstCurPdu->stPduHead,
                    pstDrlcItem->stRlcSduInfo.pucRlcSdu,
                    pstDrlcItem->stRlcSduInfo.usRlcSduLen);
                if(DRLC_SUCC != ret){ 
                    rxMacMemoryRelease(pstDrlcItem->stRlcSduInfo.pucRlcSdu);
                }
            }
            else {
                /*send data to tx*/
                rx_send_data_to_tx(pstDrlcItem->stRlcSduInfo.pucRlcSdu,
                    pstDrlcItem->stRlcSduInfo.usRlcSduLen,
                    &pstCurPdu->stPduHead,
                    SDU_TYPE_AM_DATA);
            }
            pstDrlcItem->stRlcSduInfo.pucRlcSdu = NULL;
            pstDrlcItem->stRlcSduInfo.usRlcSduLen = 0;
        }

        pstDrlcItem->usExpectAsmbSO = RLC_SO_MINIMUM;

        /*delete reassembled pdu node*/
        pstReorderList->ulPduNum--;
        pstReorderList->ulDataLen -= pstCurPdu->ulSegsLen;
        pstReorderList->pstHeadPdu = pstNextPdu;
        if (NULL == pstReorderList->pstHeadPdu)
        {
            //list is null after delete
            pstReorderList->pstTailPdu = NULL;
        }
        // boris: normal release of the the pdu node, payload ownership is changed, data is still valid.
        // several cases to demostrate that we dont want to flush payload in pstCurPdu:
        // case 1, no need to assemble: handover to last reorder directly. data-keep, no need to flush payload.
        // case 2, data assemble: data is flushed inside of the drlc_am_reasmb_sdu, no need to flush payload again.
        // case 3, data is handed over to tx mac, data-keep, no need to flush payload.
        drlc_am_free_pdu_node(pstCurPdu, FALSE);

        /*update current pdu*/
        pstCurPdu = pstNextPdu;

    }

    return DRLC_SUCC;
}


/**********************************************************************
Function: drlc_am_start_reordering 

Description: reorder timer handling when a PDU placed in repection buffer

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
  _NO_INSTRUMENT_   
U16 drlc_am_start_reordering(u8 moduleId, TIMER_CONTEXT_S *pTmr, u8 timerId, u32 timerDuration, u8 nodeId)
{ 
    
    pTmr->tmrTick10ms = 0;
    pTmr->moduleId    = moduleId;
    pTmr->tmrId       = timerId;
    pTmr->tmrLen      = timerDuration;
    pTmr->nodeId      = nodeId;
    pTmr->runFlag = TIMER_TRUE;
	
    return DRLC_SUCC;
}


/**********************************************************************
Function: drlc_am_stop_reordering 

Description: reorder timer handling when a PDU placed in repection buffer

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
  _NO_INSTRUMENT_   
U16 drlc_am_stop_reordering(TIMER_CONTEXT_S *pTmr)
{ 
    pTmr->runFlag = TIMER_FALSE;
    pTmr->tmrTick10ms = 0;
    return DRLC_SUCC;
}

/**********************************************************************
Function: drlc_am_timer_reorder_expired 

Description: handle reorder timer expired
             Actions when t-Reordering expires
             When expires, receiveing side AM entity shall:
             1. update VR(MS) to the SN of the first PDU with SN >= VR(X) for which not all byte segments
             have been received
             2. if VR(H) > VR(MS):
                start t-reordering
                set VR(X) to VR(H)
Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_timer_reorder_expired(DRLC_AM_ITEM_S* pstDrlcItem)
{ 
    TIMER_CONTEXT_S* pTmr = &(pstDrlcItem->stTimerReorder);

    //u16 usVRR = 0;
	u16 usVRH = 0;
	u16 usVRX = 0;

	DRLC_AM_PDU_LIST_S *pstReorderList = NULL;
	DRLC_AM_PDU_S      *pstCurPdu = NULL;
    u16 usCurVRMS = 0;
	u32 ulPduNum = 0;
	//u16 usRslt = DRLC_SUCC;
	
	
	if (pTmr->runFlag == TIMER_TRUE) 
	{
	   drlc_am_stop_reordering(pTmr);
     
       //usVRR = pstDrlcItem->usVRR;
	   usVRH = pstDrlcItem->usVRH;
	   usVRX = pstDrlcItem->usVRX;
	   pstReorderList = &(pstDrlcItem->stReorderList);
	   ulPduNum = pstReorderList->ulPduNum;

	   /*update to node which is following the node with SN == (usVRX - 1)*/
	   pstCurPdu = pstReorderList->pstHeadPdu;
	   while (NULL != pstCurPdu) 
	   {
          if (ulPduNum == 0)
          {
             pl_log(ERR, "%s: pdu num mismatch", __FUNCTION__);
             return DRLC_ERR_PDU_NUM_MISMATCH;
		  }
		  ulPduNum--;

		  if (L2_DIFF_MOD(usVRX, 1, RLC_BIT_SN_MODULUS) == pstCurPdu->stPduHead.usPduSN)
		  {
		     pstCurPdu = pstCurPdu->pstNextPdu;
			 break;
		  }
		  pstCurPdu = pstCurPdu->pstNextPdu;
	   }

	   /* update VR(MS) to usCurVRMS of the first PDU with usCurVRMS >= VR(X)
	   for which not all byte segments have been received*/
	   usCurVRMS = usVRX;
	   while (NULL != pstCurPdu)
	   {
	       if (0 == ulPduNum)
	       {
	          pl_log(ERR, "drlc_am_timer_reorder_expired: pdu num mismatch");
			  return DRLC_ERR_PDU_NUM_MISMATCH;
	       }
		   ulPduNum--;

		   /*find the first not received pdu*/
		   if (usCurVRMS != pstCurPdu->stPduHead.usPduSN)
		   {
		      break;
		   }
		   usCurVRMS = (usCurVRMS + 1) % RLC_BIT_SN_MODULUS;
		   pstCurPdu = pstCurPdu->pstNextPdu;
	   }

	   pstDrlcItem->usVRMS = usCurVRMS;

	   pl_log(INF, "drlc_am_timer_reorder_expired: usVRMS=%d", usCurVRMS);

	   if (L2_DIFF_MOD(pstDrlcItem->usVRMS, usVRH, RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
	   {
           /*start reordering timer*/
		   drlc_am_start_reordering(THIS_MODULE, 
			                         &(pstDrlcItem->stTimerReorder),
                                     TID_REORDER,
                                     REORDERING_TIMER_DURATION,
                                     pstDrlcItem->SrcIdCurrentHop);  
           pstDrlcItem->usVRX = usVRH;
		    pl_log(INF, "drlc_am_timer_reorder_expired: usVRH=usVRX=%d", usVRH);
			
	   }
	}
	return DRLC_SUCC;
}

/**********************************************************************
Function: drlc_am_tick_timer 

Description: reorder timer handling when a PDU placed in repection buffer

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_tick_timer(DRLC_CONTEXT_S* pRlcContext)
{ 
    /*tick all rlc timer */
    TIMER_CONTEXT_S *pTmr = &(pRlcContext->stDrlcAmItem.stTimerReorder);
    if( pTmr->runFlag == TIMER_TRUE)
    {
        pTmr->tmrTick10ms += RE_ORDER_TIM_INTV;
        if (pTmr->tmrTick10ms >= pTmr->tmrLen)
        {
            drlc_am_timer_reorder_expired(&(pRlcContext->stDrlcAmItem));
        }
    }

    return DRLC_SUCC;
}


/**********************************************************************
Function: drlc_am_reordering_t_proc

Description: if t-reordering is running, if VR(X) = VR(R) or if VR(X) falls outside of 
the receiving window and VR(X) is not equal to VR(MR)
              stop and reset t-reordering
             if t-reordering is not running, 
               if VR(H) > VR(R):
                 start t-reordering
                 set VR(X) to VR(H)

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_reordering_t_proc(DRLC_AM_ITEM_S* pstDrlcItem)
{
    U16                         usVRR = 0;
    U16                         usVRH = 0;
    U16                         usVRX = 0;

    usVRR = pstDrlcItem->usVRR;
    usVRH = pstDrlcItem->usVRH;
    usVRX = pstDrlcItem->usVRX;

    /*- if t-Reordering is running:
         - if VR(X) = VR(R); or
         - if VR(X) falls outside of the receiving window
             and VR(X) is not equal to VR(MR):
         - stop and reset t-Reordering;*/
         /*stTimerReorder is running*/
    if (TIMER_TRUE == pstDrlcItem->stTimerReorder.runFlag)
    {
        if ((usVRX == usVRR)
            || (L2_DIFF_MOD(usVRX, usVRR, RLC_BIT_SN_MODULUS)
        > RLC_BIT_WINDOW_SIZE))
        {
            /*lijoy stop reorder timer to do*/
            //ps_kill_timer(&(pstDrlcItem->stTimerReorder));
            drlc_am_stop_reordering(&(pstDrlcItem->stTimerReorder));
            
            pl_log(TRC, "%s:kill T_Reorder_timer** VR(X)=%d,VR(R)=%d", __FUNCTION__, usVRX, usVRR);
        }
    }

    /*- if t-Reordering is not running (includes the case t-Reordering
        is stopped due to actions above):
        - if VR (H) > VR(R):
        - start t-Reordering;
        - set VR(X) to VR(H).*/
        /*stTimerReorder is not running*/
    if (TIMER_FALSE == pstDrlcItem->stTimerReorder.runFlag)
    {
        if (L2_DIFF_MOD(usVRR, usVRH, RLC_BIT_SN_MODULUS)
                > RLC_BIT_WINDOW_SIZE)
        {
            /*lijoy start reorder timer to do*/
            //ps_set_timer(THIS_MODULE, 
                        //&(pstDrlcItem->stTimerReorder),
                        //TID_REORDER,
                        //pstDrlcItem->usTReordering,
                        //(unsigned long)usRbTblIdx); 

			drlc_am_start_reordering(THIS_MODULE, 
			                         &(pstDrlcItem->stTimerReorder),
                                     TID_REORDER,
                                     REORDERING_TIMER_DURATION,
                                     pstDrlcItem->SrcIdCurrentHop);

			pstDrlcItem->usVRX = usVRH;
            pl_log(TRC, "%s:start T_Reorder_timer** usVRH=usVRX=%d,VR(R)=%d", __FUNCTION__, usVRH, usVRR);
        }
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
U16 drlc_am_var_update(DRLC_AM_PDU_S* pstPdu,
    DRLC_AM_ITEM_S* pstDrlcItem)
{
    U16                         usRslt = DRLC_SUCC;
    U16                         usVRH = 0;
    usVRH = pstDrlcItem->usVRH;

    /*- if x >= VR(H),
        -  update VR(H) to x+ 1;*/
    if ((L2_DIFF_MOD(usVRH, pstPdu->stPduHead.usPduSN, RLC_BIT_SN_MODULUS)
            > RLC_BIT_WINDOW_SIZE)
        || (pstPdu->stPduHead.usPduSN == usVRH))
    {
        usVRH = (pstPdu->stPduHead.usPduSN + 1) % RLC_BIT_SN_MODULUS;
        pstDrlcItem->usVRH = usVRH;
        pl_log(TRC, "%s: updated VRH= %d", __FUNCTION__, usVRH);
    }

    /*- if all byte segments of the AMD PDU with SN = VR(MS) are received:
        - update VR(MS) to the SN of the first AMD PDU with SN > current VR(MS)
            for which not all byte segments have been received;*/
            //更新VRMS
    drlc_am_update_vrms(pstPdu, pstDrlcItem);

    /*- if x = VR(R):
      - if all byte segments of the AMD PDU with SN = VR(R) are received:
         - update VR(R) to the SN of the first AMD PDU with SN > current VR(R)
            for which not all byte segments have been received;
         - update VR(MR) to the updated VR(R) + AM_Window_Size;
      - reassemble RLC SDUs from any byte segments of AMD PDUs with SN that falls
        outside of the receiving window and in-sequence byte segments of the AMD PDU
        with SN = VR(R), remove RLC headers when doing so
        and deliver the reassembled RLC SDUs to upper layer
        in sequence if not delivered before;*/
    drlc_am_update_vrr(pstPdu, pstDrlcItem);

    usRslt = drlc_am_dump_data_to_reassemble(pstDrlcItem);
    if (DRLC_SUCC != usRslt)
    {
        pl_log(ERR, "%s: "
            "pdu reassemble fail, EC[%d]", __FUNCTION__, usRslt);
        //重组失败不应该直接返回失败
        //return usRslt;
    }

    drlc_am_reordering_t_proc(pstDrlcItem);

    return DRLC_SUCC;
}

/**********************************************************************
Function:
    drlc_am_accept_new_pdu
Description:

Input:

Output:
    none
Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_accept_new_pdu(
    DRLC_AM_PDU_S* pstRecvPdu,
    DRLC_AM_ITEM_S* pstDrlcItem)
{
    //DRLC_AM_STATUS_RPT_INFO_S* pstStatusRptInfo = NULL;
    DRLC_AM_PDU_LIST_S* pstPduReorderList = NULL;
    U16 usRslt = DRLC_SUCC;
    DRLC_AM_PDU_S* pstInsertPdu = NULL;
    //U32 ulPduLenInList = 0;
    //U32 ulPduLen = 0;
    //U8  ucPollFlag = 0;
    //U16 usPduSn = 0;
    //pstStatusRptInfo = &pstDrlcItem->stDrlcStatusReportInfo;
    pstPduReorderList = &(pstDrlcItem->stReorderList);
    //ulPduLenInList = pstPduReorderList->ulDataLen;
    //ulPduLen = pstRecvPdu->ulSegsLen;
    //usPduSn = pstRecvPdu->stPduHead.usPduSN;
    if (((0 == pstPduReorderList->ulPduNum)
        && ((NULL != pstPduReorderList->pstTailPdu) || (NULL != pstPduReorderList->pstHeadPdu)))
        || ((0 != pstPduReorderList->ulPduNum)
            && ((NULL == pstPduReorderList->pstTailPdu) || (NULL == pstPduReorderList->pstHeadPdu))))
    {
        drlc_am_pdu_list_exception_handle(pstDrlcItem);
        if (L2_DIFF_MOD(pstRecvPdu->stPduHead.usPduSN, pstDrlcItem->usVRR,
            RLC_BIT_SN_MODULUS) >= RLC_BIT_WINDOW_SIZE)
        {
            pl_log(ERR, "%s,AM recv pdu sn[%d] is duplicated after pdu list exception handling!",
                __FUNCTION__, pstRecvPdu->stPduHead.usPduSN);
            /*PDU在重复窗口内，直接丢弃*/
            // boris: dont flush payload here, flush payload in top caller.
            drlc_am_free_pdu(pstRecvPdu, FALSE);
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
    }
    usRslt = drlc_am_pdu_list_insert_inorder(
        pstPduReorderList,
        pstRecvPdu,
        &pstInsertPdu);
    /*			
    if (0 != (ulPduLen - (pstPduReorderList->ulDataLen - ulPduLenInList)))
    {
    }
    */
    if (DRLC_SUCC != usRslt)
    {
        // boris: zero memory copy, do not flush pdu payload, just hand it over to top caller by returning error status.
        drlc_am_free_pdu(pstRecvPdu, FALSE);
        pl_log(ERR, "%s:pdu pstList insert error, EC[%d]", __FUNCTION__, usRslt);
        if (DRLC_ERR_PDU_NUM_MISMATCH == usRslt)
        {
            drlc_am_pdu_list_exception_handle(pstDrlcItem);
        }
        return usRslt;
    }
    /*********************************************************/
    /******************* function splitting *************************/
    /*********************************************************/

    /*received pdu is placed into the reception buffer(i.e. reordering pstList),
          update DRLC AM Variables*/
    if (NULL != pstInsertPdu)
    {
        pl_log(TRC, "the InsertPdu SN[%d],SegNum[%d],SegsLen[%d]",
            pstInsertPdu->stPduHead.usPduSN, pstInsertPdu->ucSegNum, pstInsertPdu->ulSegsLen);
        usRslt = drlc_am_var_update(pstInsertPdu, pstDrlcItem);
        if (DRLC_SUCC != usRslt)
        {
            // boris: just print out the VAR update result, do not reflect to the top caller.
            pl_log(ERR, "Update variable fail, EC[%d]", usRslt);
            return DRLC_SUCC;
        }

    }  

    /*VR(MS) < VR(R), receiving window is wrong, log out*/
    if (L2_DIFF_MOD(pstDrlcItem->usVRMS, pstDrlcItem->usVRR,
        RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
    {
        pl_log(ERR, "error! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstDrlcItem->usVRR,
            pstDrlcItem->usVRMS,
            pstPduReorderList->ulPduNum);
    }
    if (L2_DIFF_MOD(pstDrlcItem->usVRMS, pstDrlcItem->usVRR,
        RLC_BIT_SN_MODULUS) == RLC_BIT_WINDOW_SIZE)
    {
        pl_log(WARN, "warning! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstDrlcItem->usVRR,
            pstDrlcItem->usVRMS,
            pstPduReorderList->ulPduNum);
    }
    return DRLC_SUCC;
}
/**********************************************************************
Function:
    drlc_am_accept_new_pdu_in_order
Description:

Input:

Output:
    none
Return:
    DRLC_SUCC
Others:
************************************************************************/

U16 drlc_am_accept_new_pdu_in_order(
    PDU_HEAD_S  stPduCommonInfo,
    DRLC_AM_PDU_SEG_HEAD_INFO_S stPduSegInfo,
    U8* pucData,
    DRLC_AM_ITEM_S* pstDrlcItem)
{
    //DRLC_AM_STATUS_RPT_INFO_S* pstStatusRptInfo = NULL;
    DRLC_AM_PDU_LIST_S* pstReorderList = NULL;
    DRLC_AM_PDU_S* pstListHead = NULL;
    //DRLC_AM_PDU_S                   *pstCurPdu = NULL;
    //U16                             usCurSN = 0;

    U16     usVRMS = 0;
    U16     usVRR = 0;
    U16     usVRH = 0;
    //U16     usVRX = 0;
    //U16     usVRMR = 0;

    U16     usRslt = DRLC_SUCC;
    // boris: zero mem copy.
    U16     usPduRslt = DRLC_SUCC;
    //U8      ucPollFlag = 0;
    //U16     usPduSn = 0;
    //U32     ulDiscardLen = 0;

    pstReorderList = &(pstDrlcItem->stReorderList);  
    //pstStatusRptInfo = &(pstDrlcItem->stDrlcStatusReportInfo);
    usVRMS = pstDrlcItem->usVRMS;
    usVRR = pstDrlcItem->usVRR;
    usVRH = pstDrlcItem->usVRH;
    //usVRX = pstDrlcItem->usVRX;
    //usVRMR = pstDrlcItem->usVRMR;
    //usPduSn = stPduCommonInfo.usPduSN;

    /*- if x >= VR(H),由于能进到此函数中来，此处只会出现 x <= VR(H)的情况，所以只判断相等的情况
       update VR(H) to x+ 1;*/
    if (stPduCommonInfo.usPduSN == usVRH)
    {
        usVRH = (stPduCommonInfo.usPduSN + 1) % RLC_BIT_SN_MODULUS;
        pstDrlcItem->usVRH = usVRH;
        pl_log(TRC, "%s: updated VRH= %d", __FUNCTION__, usVRH);
    }

    //这里先更新一次VRR,后面还需要根据链表信息重新更新  
    usVRR = (usVRR + 1) % RLC_BIT_SN_MODULUS;
    pstDrlcItem->usVRR = usVRR;
    pstDrlcItem->usVRMR = (usVRR + RLC_BIT_WINDOW_SIZE) % RLC_BIT_SN_MODULUS;

    //这里先更新一次VRMS,后面还需要根据链表信息重新更新 
    if (stPduCommonInfo.usPduSN == usVRMS)
    {
        usVRMS = (usVRMS + 1) % RLC_BIT_SN_MODULUS;
    }
    pstDrlcItem->usVRMS = usVRMS;

    if (pucData != NULL)
    {
        /*把接收的pdu重组走*/
        usPduRslt = drlc_am_reasmb_sdu(pstDrlcItem,
            (pucData), /* boris: there is no sdu header anymore */
            stPduSegInfo.usSduNum,
            stPduSegInfo.ausSdulen,
            stPduSegInfo.ucSegFI,
            stPduCommonInfo);

        if (DRLC_SUCC != usPduRslt){
            pl_log(ERR, "%s: parts of segments reassemble sdu fail, EC[%d]", __FUNCTION__, usRslt);
        }
/* ------------------------------------------------------------------------------- */
/* ----------------------------- function splitting ----------------------------------- */
/* ----------------------------- func below is maintaining AM logic  -------------------- */
/* ------------------------------------------------------------------------------- */
        /*一个PDU重组完成后，将保存的RLC SDU递交给DPDCP*/
        if (pstDrlcItem->stRlcSduInfo.usRlcSduLen > 0)
        {
            /*send data to des*/
            if(stPduCommonInfo.ucTarNodeId == getSelfNodeId() /*stub CurrentNodeId*/) {
                U16 ret = DRLC_SUCC;
                ret = am_reorder_data_proc(&g_stDmacContext.rlcLastReorderContext[nodeIdToIndex(stPduCommonInfo.ucSourceNodeId)].stAmItem,
                    &stPduCommonInfo,
                    pstDrlcItem->stRlcSduInfo.pucRlcSdu,
                    pstDrlcItem->stRlcSduInfo.usRlcSduLen);
                // boris: zero memory copy feature. need to unify the memory release behavior.
                if(DRLC_SUCC != ret){ 
                    rxMacMemoryRelease(pstDrlcItem->stRlcSduInfo.pucRlcSdu);
                    BOOL dupRel = (pucData == pstDrlcItem->stRlcSduInfo.pucRlcSdu);
                    if(dupRel && (DRLC_SUCC != usPduRslt)){ usPduRslt = DRLC_SUCC; }
                }
            }
            else {
                /*send data to tx*/
                rx_send_data_to_tx(pstDrlcItem->stRlcSduInfo.pucRlcSdu,
                    pstDrlcItem->stRlcSduInfo.usRlcSduLen,
                    &pstDrlcItem->stRlcSduInfo.stPduHead,
                    SDU_TYPE_AM_DATA);
            
            }
            pstDrlcItem->stRlcSduInfo.pucRlcSdu = NULL;
            pstDrlcItem->stRlcSduInfo.usRlcSduLen = 0;
        }
    }
	
    /*check next expect reassemble TSN*/
    if (stPduCommonInfo.usPduSN != pstDrlcItem->usExpectAsmbTSN)
    {
        pstDrlcItem->usReasmbSduLen = 0;
        pl_log(WARN, "%s: "
            "expect_TSN=%d, cur_TSN=%d",
            __FUNCTION__,
            pstDrlcItem->usExpectAsmbTSN,
            stPduCommonInfo.usPduSN);
    }

    //更新下一个期望重组的pdusn
    pstDrlcItem->usExpectAsmbTSN
        = (stPduCommonInfo.usPduSN + 1) % RLC_BIT_SN_MODULUS;

    //根据链表信息进行更新

    if (((0 == pstReorderList->ulPduNum)
        && ((NULL != pstReorderList->pstTailPdu) || (NULL != pstReorderList->pstHeadPdu)))
        || ((0 != pstReorderList->ulPduNum)
            && ((NULL == pstReorderList->pstTailPdu) || (NULL == pstReorderList->pstHeadPdu))))
    {
        pl_log(FATAL, "%s,reorder pdu list head,tail and num mismatch!",
            __FUNCTION__);
        //RxToDo: check whether enhanced check for tailpdu and headpdu needed
        drlc_am_pdu_list_exception_handle(pstDrlcItem);
    }

    pstListHead = pstReorderList->pstHeadPdu;
    if (NULL == pstListHead)
    {
        pl_log(TRC, "%s:updated VR_R=%d VR_MR=%d VR_MS=%d",
            __FUNCTION__, pstDrlcItem->usVRR, pstDrlcItem->usVRMR, pstDrlcItem->usVRMS);
    }
    else
    {
        if (pstListHead->stPduHead.usPduSN != usVRR)  //如果链表中无可以重组的pdu
        {
            if ((L2_DIFF_MOD(pstListHead->stPduHead.usPduSN, usVRR, RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
                || (pstListHead->stPduHead.usPduSN >= RLC_BIT_SN_MODULUS))
            {
                pl_log(FATAL, "%s:error PDU list node sn[%d],VRR[%d]", __FUNCTION__,
                    pstListHead->stPduHead.usPduSN, usVRR);
                drlc_am_pdu_list_exception_handle(pstDrlcItem);
            }
            else
            {
                pl_log(TRC, "%s:updated VR_R=%d VR_MR=%d VR_MS=%d",
                    __FUNCTION__, pstDrlcItem->usVRR, pstDrlcItem->usVRMR, pstDrlcItem->usVRMS);
                /*定时器处理*/
                drlc_am_reordering_t_proc(pstDrlcItem);
            }
        }
        else//链表中有需要重组的pdu
        {
            //pstCurPdu = pstListHead;
            //更新VRR
            drlc_am_update_vrr(pstListHead, pstDrlcItem);
            //更新VRMS
            drlc_am_update_vrms(pstListHead, pstDrlcItem);

            /*把链表内需要重组的pdu给重组走*/
            usRslt = drlc_am_dump_data_to_reassemble(pstDrlcItem);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(ERR, "%s: "
                    "pdu reassemble fail, EC[%d]", __FUNCTION__, usRslt);
            }
            drlc_am_reordering_t_proc(pstDrlcItem);
        }
    }

    /*VR(MR), VR(MS) has updated, so handle poll*/
    /*always return DRLC_SUCC, so do not check return value*/

    /*VR(MS) < VR(R), receiving window is wrong, log out*/
    if (L2_DIFF_MOD(pstDrlcItem->usVRMS, pstDrlcItem->usVRR,
        RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
    {
        pl_log(ERR, "error! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstDrlcItem->usVRR,
            pstDrlcItem->usVRMS,
            pstReorderList->ulPduNum);
    }

    /*VR(MS) - 512 == VR(R), receiving window if full. log out*/
    if (L2_DIFF_MOD(pstDrlcItem->usVRMS, pstDrlcItem->usVRR,
        RLC_BIT_SN_MODULUS) == RLC_BIT_WINDOW_SIZE)
    {
        pl_log(WARN, "warning! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstDrlcItem->usVRR,
            pstDrlcItem->usVRMS,
            pstReorderList->ulPduNum);
    }
    return usPduRslt;
}//lint !e1746


/**********************************************************************
Function:
    drlc_am_data_proc
Description:
    This function is used to handle AM PDU
    and it is called in Drlc.cpp
Input:
    U16 usRbTblIdx: RB context table index
    U8    *pucData: AM PDU data
    U32 ulPduLen: AM PDU data length
Output:
    none
Return:
    DRLC_SUCC
    DRLC_ERR_WRONG_RB_TBL
    DRLC_ERR_PDU_LEN
Others:
************************************************************************/
U16 drlc_am_data_proc(
    DRLC_AM_ITEM_S* pstDrlcItem,
    U8* pucData,
    U32 ulPduLen, 
    tDataSduHeader stDataSduHdr)
{
     PDU_HEAD_S  stPduCommonInfo = { 0 };
     DRLC_AM_PDU_SEG_HEAD_INFO_S     stPduSegInfo = { 0 };
 
     /*local copy of the current handling pdu*/
     DRLC_AM_PDU_S* pstRecvPdu = NULL;
 
     DRLC_AM_PDU_SEG_S* pstRecvSeg = NULL;
     DRLC_AM_PDU_LIST_S* pstPduReorderList = NULL;
     //DRLC_AM_STATUS_RPT_INFO_S* pstStatusRptInfo = NULL;
 
     //U8  ucDC = 0;
     U16 usRslt = DRLC_SUCC;
 
     pstPduReorderList = &(pstDrlcItem->stReorderList);
 
      /*data pdu handling*/
      /*data PDU validity check and return head info*/
     stPduSegInfo.usSduNum = 0;
     stPduSegInfo.ulHeadLen = 0;
 
     usRslt = drlc_am_data_pdu_check_validity(stDataSduHdr, ulPduLen,
         &stPduCommonInfo, &stPduSegInfo);
     if (DRLC_SUCC != usRslt)
     {
         pl_log(ERR, "%s: "
             "check pdu validity fail! EC[%d]", __FUNCTION__, usRslt);
         return usRslt;
     }
 
 
 
     /****************顺序接收*********************/
     if ((pstDrlcItem->usVRR == stPduCommonInfo.usPduSN)
         && ((NULL == pstPduReorderList->pstHeadPdu)
             || ((NULL != pstPduReorderList->pstHeadPdu)
                 && (pstPduReorderList->pstHeadPdu->stPduHead.usPduSN != pstDrlcItem->usVRR)))
         )
     {
         // boris: zero memory copy, in abnormal case, the allocated data will be handled from top caller.
         U16 usPduRslt = DRLC_SUCC;
         usPduRslt = drlc_am_accept_new_pdu_in_order(
             stPduCommonInfo,
             stPduSegInfo,
             pucData,
             pstDrlcItem);
         return usPduRslt;
     }
 
     //pstStatusRptInfo = &(pstDrlcItem->stDrlcStatusReportInfo);
 
     /* a RLC data PDU is received from lower layer*/
     /*whether or not fall in received window*/
     if (L2_DIFF_MOD(stPduCommonInfo.usPduSN, pstDrlcItem->usVRR,
         RLC_BIT_SN_MODULUS) >= RLC_BIT_WINDOW_SIZE)
     {
         /*received pdu sn is outside receive window,
                     consider it is duplicate, so discard it*/
         pstPduReorderList = &(pstDrlcItem->stReorderList);
 
         /*VR(MS) < VR(R), receiving window is wrong, log out*/
         if (L2_DIFF_MOD(pstDrlcItem->usVRMS, pstDrlcItem->usVRR,
             RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
         {
             pl_log(ERR, "error! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
                 __FUNCTION__,
                 pstDrlcItem->usVRR,
                 pstDrlcItem->usVRMS,
                 pstPduReorderList->ulPduNum);
         }
 
         /*VR(MS) - 512 == VR(R), receiving window if full. log out*/
         if (L2_DIFF_MOD(pstDrlcItem->usVRMS, pstDrlcItem->usVRR,
             RLC_BIT_SN_MODULUS) == RLC_BIT_WINDOW_SIZE)
         {
             pl_log(WARN, "warning! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
                 __FUNCTION__,
                 pstDrlcItem->usVRR,
                 pstDrlcItem->usVRMS,
                 pstPduReorderList->ulPduNum);
         }

         pl_log(ERR, "error! %s: usPduSN %d usVRR:%d diffMod %d VR_MS %d, pdu node num[%d] ",
             __FUNCTION__, stPduCommonInfo.usPduSN, pstDrlcItem->usVRR,
             L2_DIFF_MOD(stPduCommonInfo.usPduSN, pstDrlcItem->usVRR, RLC_BIT_SN_MODULUS),
             pstDrlcItem->usVRMS,
             pstPduReorderList->ulPduNum);
         // boris: zero memory copy, in abnormal case, the allocated data will be handled from top caller.
         return DRLC_ERR_DUP_PDU;
     }
 
     /*received pdu sn is inside receive window,          */
     /*create pdu node and insert it into reorder pstList*/
 
     /*malloc memory to save received pdu*/
     // boris: ulPduLen definition is changed from total pdu payload + header to just payload
     usRslt = drlc_am_create_pdu_node(ulPduLen /*ulPduLen*/, &pstRecvPdu);
     if (DRLC_SUCC != usRslt)
     {
         pl_log(ERR, "%s: ERROR "
             "Create pdu node fail! len=%d", __FUNCTION__, ulPduLen);
         return usRslt;
     }
     //save pdu info
     pstRecvPdu->stPduHead.usOrgSN = stPduCommonInfo.usOrgSN;
     pstRecvPdu->stPduHead.usPduSN = stPduCommonInfo.usPduSN;
     pstRecvPdu->stPduHead.ucTarNodeId = stPduCommonInfo.ucTarNodeId;
     pstRecvPdu->stPduHead.ucSourceNodeId = stPduCommonInfo.ucSourceNodeId;

     pstRecvPdu->stPduHead.ucPriority = stPduCommonInfo.ucPriority;
     pstRecvPdu->stPduHead.ucCipherFlag = stPduCommonInfo.ucCipherFlag;
     pstRecvPdu->stPduHead.ucCipherInfo = stPduCommonInfo.ucCipherInfo;

 
     pstRecvPdu->ucSegNum = 1;
     pstRecvPdu->pstNextPdu = NULL;
     pstRecvPdu->ulSegsLen = ulPduLen;
     pstRecvPdu->pstLastAsmbSeg = NULL;
     //save segment info
     pstRecvSeg = pstRecvPdu->pstSeg;
     pstRecvSeg->pstNextSeg = NULL;
     pstRecvSeg->ucAsmbFlag = L2_FLAG_INVALID;
     pstRecvSeg->ulPayloadLen = ulPduLen - stPduSegInfo.ulHeadLen;

     // boris: zero memory copy. just co-ordinate with drlc_am_create_pdu_node.
     #if 0
     //#pragma warning(disable:4127)
     pl_memcpy(pstRecvSeg->pucPayload,
         (pucData + stPduSegInfo.ulHeadLen),
         pstRecvSeg->ulPayloadLen);
     #endif
     if(pstRecvPdu->pstSeg->pucPayload){
         pstRecvPdu->pstSeg->pucPayload = pucData;
     }

     pl_memcpy(&(pstRecvSeg->stSegHead),
         &stPduSegInfo,
         sizeof(DRLC_AM_PDU_SEG_HEAD_INFO_S));
     //#pragma warning(default:4127)
 
     /*插入链表前进行PDU合理性检查，对怀疑的PDU进行特殊处理*/
     /*当前PDU怀疑不合理*/
             /*集齐参考PDU，进行处理*/
 
 
 
     usRslt = drlc_am_accept_new_pdu(pstRecvPdu, pstDrlcItem);
     if (DRLC_SUCC != usRslt)
     {
         pl_log(ERR, "%s: accept new pdu error, EC[%d]", __FUNCTION__, usRslt);
         return usRslt;
     }
 
     return DRLC_SUCC;
}

/**********************************************************************
Function:
		drlc_getArqFeedbackInfo
Description:
		This function is used to provide arq information to mac tx task
	Input:
		u8 : nodeId
		bool* hasArqInfo: flag to indicate any arq feedback in mac rx
		tArqFeedBackSduInfo* pstFeedBackInfo: provide arq info according to mac rx context 
	Output:
		hasArqInfo
		pstFeedBackInfo
	Return:
	    none
	Others:
	************************************************************************/

void drlc_getArqFeedbackInfo(u8 nodeId, BOOL *hasArqInfo, tArqFeedBackSduInfo* pstFeedBackInfo)
{

     u8 index = nodeIdToIndex(nodeId);
     
     DRLC_AM_ITEM_S* pRlcAmItem =  &(g_stDmacContext.rlcRxContext[index].stDrlcAmItem);
     u32 rxToken = g_stDmacContext.rlcRxContext[index].dataToken;

     *hasArqInfo = FALSE;
     u16 usVRR   = pRlcAmItem->usVRR;
     U16 usVRH = pRlcAmItem->usVRH;
     //u16 usVRMS  = pRlcAmItem->usVRMS;
 
     u16 diff_sn = L2_DIFF_MOD(usVRH, usVRR, RLC_BIT_SN_MODULUS);

     if (diff_sn > RLC_BIT_WINDOW_SIZE) {
         pl_log(ERR, "%s: "
            "ARQ FEEDBACK, SN DIFF %d larger than window", __FUNCTION__, diff_sn);
         return;
     }

     if (diff_sn >= 0)
     {
         *hasArqInfo = TRUE;

         pstFeedBackInfo->sendID = nodeId;

         pstFeedBackInfo->receiveID = getSelfNodeId(); 

         //first not correctly received SDU SN
         pstFeedBackInfo->sduSN = usVRR;

         // Hijack receiveWindows and rsv information bits to represent rx arq token.
         // which can be compared with peer side tx token to decide update Am entity ARQ window.
     #if 0
         pstFeedBackInfo->receiveWindows = RLC_BIT_WINDOW_SIZE;
     #else
         pstFeedBackInfo->receiveWindows = genArqTokenReceiveWindows(rxToken);
         pstFeedBackInfo->rsv = genArqTokenRsv(rxToken);
         pstFeedBackInfo->rsv1 = 0;
     #endif

         //one map with 16 bit 
         u8 feedback_num = (diff_sn == 0) ? 0 : ((diff_sn - 1) >> 4);   //0~3
         pstFeedBackInfo->sduFeedBackMapNumIdx = feedback_num;

         //1: nack, not received;   0: ack, received completed
         pl_memset(pstFeedBackInfo->feedBackMap, 0xff, 32 * sizeof(u16));

         DRLC_AM_PDU_LIST_S* pstReorderList = NULL;
         DRLC_AM_PDU_S* pstCurPdu = NULL;
         DRLC_AM_PDU_S* pstListHead = NULL;

         pstReorderList = &(pRlcAmItem->stReorderList);
         pstListHead = pstReorderList->pstHeadPdu;

         pstCurPdu = pstListHead;
         u8 short_pos = 0;
         u8 bit_pos = 0;
         
         while (NULL != pstCurPdu)
         {
             u16 diff_sn = L2_DIFF_MOD(pstCurPdu->stPduHead.usPduSN, usVRR, RLC_BIT_SN_MODULUS);
             if (diff_sn >= TX_AM_ARQ_MAX_WIN_LEN) 
             {
                 // RXMAC_ASSERT(0); 
                 pl_log(WARN, "ARQ FB Check Fail, VR_R=%d VR_H=%d, sduSN=%d", usVRR, usVRH, pstCurPdu->stPduHead.usPduSN);
                 *hasArqInfo = FALSE;
                 return;
             }else if(diff_sn == 0){
                 // race condition of tx task call rx api in different thread. just break.
                 break;
             }
             short_pos = (diff_sn) >> 4;

             bit_pos = 15 - (diff_sn - (short_pos << 4));

             pstFeedBackInfo->feedBackMap[short_pos] &= ~(1 << bit_pos);

             pstCurPdu = pstCurPdu->pstNextPdu;
         }

         if (short_pos == 0 && bit_pos == 0) {
             //empty or all received
             pl_memset(pstFeedBackInfo->feedBackMap, 0x0, 32 * sizeof(u16));
         } else {
             //set the bits on the right of last pos all to zero
             pstFeedBackInfo->feedBackMap[short_pos] &= ~((1 << bit_pos) - 1);
             short_pos++;
             for (; short_pos < 32; short_pos++) {
                 pstFeedBackInfo->feedBackMap[short_pos] = 0;
             }
         }

         pl_log(TRC, "%s: ARQ feedback between VR_R=%d VR_H=%d", __FUNCTION__, usVRR, usVRH);
    }
     
     pl_log(DBG, "%s: ARQ feedback between VR_R=%d VR_H=%d diffSn:%u arqFeedback:%d %d %d %d %d", 
         __FUNCTION__, usVRR, usVRH, diff_sn,
         pstFeedBackInfo->sendID, pstFeedBackInfo->receiveID, pstFeedBackInfo->sduSN, 
         pstFeedBackInfo->receiveWindows,pstFeedBackInfo->rsv);
     
}

/**********************************************************************
Function:
		drlc_am_init_dummy_data_pdu
Description:
		This function is used to initialize dummy data pdu for discard
	Input:
		//tDataSduHeader stDataSduHdr:
        U32 ulPduLen:
        PDU_HEAD_S* pstPduCommonInfo:
        DRLC_AM_PDU_SEG_HEAD_INFO_S* pstSegInfo:
	Output:
	    none
	Return:
	    none
	Others:
************************************************************************/


void drlc_am_init_dummy_data_pdu(tDataSduHeader stDataSduHdr,
    U32 ulPduLen,
    PDU_HEAD_S* pstPduCommonInfo,
    DRLC_AM_PDU_SEG_HEAD_INFO_S* pstSegInfo)
{
    MAC_ASSERT(ulPduLen == RLC_PDU_FIXED_AM_HDR_LEN)

	pl_log(TRC, "%s: create dummy AM data pdu info"
            "AM pdu, pdu len=%d", __FUNCTION__, ulPduLen);
    
    pstPduCommonInfo->ucSourceNodeId = stDataSduHdr.initSrcID;

    pstPduCommonInfo->ucTarNodeId = stDataSduHdr.initDestID;
    pstPduCommonInfo->usOrgSN = stDataSduHdr.initSendSduSN;//lint !e835

    pstPduCommonInfo->usPduSN = stDataSduHdr.sduSendSN;//lint !e835
    pl_memcpy(pstPduCommonInfo->aucDestNodeMacAddr, 
		stDataSduHdr.initDestNodeMacAddr, 
		MAC_ADDRESS_LENGTH);
	pl_memcpy(pstPduCommonInfo->aucSrcNodeMacAddr, 
		stDataSduHdr.initSrcNodeMacAddr, 
		MAC_ADDRESS_LENGTH);
	pstPduCommonInfo->ucRouteHopMax = stDataSduHdr.routeHopMax;
	pstPduCommonInfo->ucRouteHopRemains = stDataSduHdr.routeHopRemains;
    pstPduCommonInfo->ucMacOpt = (U8)(stDataSduHdr.macIdOptFlag);
    pstSegInfo->ucSegFI = (U8)(stDataSduHdr.sduFragTag);

    pstSegInfo->ucLastSegFlag = L2_FLAG_VALID;
    pstSegInfo->usSOStart = RLC_SO_MINIMUM;

    pstSegInfo->usSduNum = 0;

	/*
    if (L2_PARSE_MAC == stDataSduHdr.macIdOptFlag)
    {
            pstSegInfo->ausSdulen[0] = (U16)(ulPduLen - RLC_PDU_FIXED_AM_HDR_LEN - RLC_PDU_FIXED_MAC_LEN);
            pstSegInfo->ulHeadLen = RLC_PDU_FIXED_AM_HDR_LEN + RLC_PDU_FIXED_MAC_LEN;
    }
    else
    {
            pstSegInfo->ausSdulen[0] = (U16)(ulPduLen - RLC_PDU_FIXED_AM_HDR_LEN);
            pstSegInfo->ulHeadLen = RLC_PDU_FIXED_AM_HDR_LEN;
    }
    if (pstSegInfo->ausSdulen[0] > RLC_MAX_SDU_LEN)
    {
        pl_log(ERR, "%s: error sdu length[%d]",
            __FUNCTION__, pstSegInfo->ausSdulen[0]);
        return DRLC_ERR_SDU_LEN_FAIL;
    }
   
    pstSegInfo->usSOEnd = (pstSegInfo->usSOStart)
        + (U16)((ulPduLen - pstSegInfo->ulHeadLen) - 1);

    if (pstSegInfo->usSOEnd > RLC_SO_MAXIMUM)
    {
        pl_log(ERR, "%s: "
            "error so_end[%d]", __FUNCTION__, pstSegInfo->usSOEnd);
        return DRLC_ERR_SO_END;
    }
	*/

}

u16 drlc_am_handle_dummy_data_pdu(u8 sendId, u8 recvId, DRLC_AM_ITEM_S* pRlcAmItem, u16 pduSN) 
{ 
    u32 ulPduLen = RLC_PDU_FIXED_AM_HDR_LEN;

    PDU_HEAD_S  stPduCommonInfo = { 0 };
    DRLC_AM_PDU_SEG_HEAD_INFO_S	 stPduSegInfo = { 0 };

    /*local copy of the current handling pdu*/
    DRLC_AM_PDU_S* pstRecvPdu = NULL;
    DRLC_AM_PDU_SEG_S* pstRecvSeg = NULL;

    DRLC_AM_PDU_LIST_S* pstPduReorderList = NULL;

    u16 usRslt = DRLC_SUCC;

    pstPduReorderList = &(pRlcAmItem->stReorderList);

    /*data pdu handling*/
    stPduSegInfo.usSduNum = 0;
    stPduSegInfo.ulHeadLen = RLC_PDU_FIXED_AM_HDR_LEN;

    tDataSduHeader stDataSduHdr = {0};

    stDataSduHdr.sduSendSN = pduSN;
    stDataSduHdr.sduDataLen = 0;
    //todo, fill sduhdr
    drlc_am_init_dummy_data_pdu(stDataSduHdr, ulPduLen, &stPduCommonInfo, &stPduSegInfo);

    if ((pRlcAmItem->usVRR == stPduCommonInfo.usPduSN)
            && ((NULL == pstPduReorderList->pstHeadPdu)
                || ((NULL != pstPduReorderList->pstHeadPdu)
                && (pstPduReorderList->pstHeadPdu->stPduHead.usPduSN != pRlcAmItem->usVRR)))
        )
    {
        drlc_am_accept_new_pdu_in_order(
            stPduCommonInfo,
            stPduSegInfo,
            NULL,
            pRlcAmItem);
        return DRLC_SUCC;
    }

    /* a RLC data PDU is received from lower layer*/
    /*whether or not fall in received window*/
    if (L2_DIFF_MOD(stPduCommonInfo.usPduSN, pRlcAmItem->usVRR,
        RLC_BIT_SN_MODULUS) >= RLC_BIT_WINDOW_SIZE)
    {
        /*received pdu sn is outside receive window,
        consider it is duplicate, so discard it*/

        pstPduReorderList = &(pRlcAmItem->stReorderList);

        /*VR(MS) < VR(R), receiving window is wrong, log out*/
        if (L2_DIFF_MOD(pRlcAmItem->usVRMS, pRlcAmItem->usVRR,
            RLC_BIT_SN_MODULUS) > RLC_BIT_WINDOW_SIZE)
        {
            pl_log(ERR, "error! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
			 __FUNCTION__,
			 pRlcAmItem->usVRR,
			 pRlcAmItem->usVRMS,
			 pstPduReorderList->ulPduNum);
        }

        /*VR(MS) - 512 == VR(R), receiving window if full. log out*/
        if (L2_DIFF_MOD(pRlcAmItem->usVRMS, pRlcAmItem->usVRR,
            RLC_BIT_SN_MODULUS) == RLC_BIT_WINDOW_SIZE)
        {
            pl_log(WARN, "warning! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
			 __FUNCTION__,
			 pRlcAmItem->usVRR,
			 pRlcAmItem->usVRMS,
			 pstPduReorderList->ulPduNum);
        }

        return DRLC_SUCC;
    }

	 /*received pdu sn is inside receive window,		  */
	 /*create pdu node and insert it into reorder pstList*/

	 /*malloc memory to save received pdu*/
	 usRslt = drlc_am_create_pdu_node(ulPduLen - stPduSegInfo.ulHeadLen /*ulPduLen*/, &pstRecvPdu);
	 if (DRLC_SUCC != usRslt)
	 {
		 pl_log(ERR, "%s: ERROR "
			 "Create pdu node fail! len=%d", __FUNCTION__, ulPduLen);
		 return usRslt;
	 }

	 //save pdu info
	 pstRecvPdu->stPduHead.usOrgSN = stPduCommonInfo.usOrgSN;
	 pstRecvPdu->stPduHead.usPduSN = stPduCommonInfo.usPduSN;
	 pstRecvPdu->stPduHead.ucTarNodeId = stPduCommonInfo.ucTarNodeId;
	 pstRecvPdu->stPduHead.ucSourceNodeId = stPduCommonInfo.ucSourceNodeId;

     pstRecvPdu->stPduHead.ucPriority = stPduCommonInfo.ucPriority;
     pstRecvPdu->stPduHead.ucCipherFlag = stPduCommonInfo.ucCipherFlag;
     pstRecvPdu->stPduHead.ucCipherInfo = stPduCommonInfo.ucCipherInfo;

	 pstRecvPdu->ucSegNum = 1;
	 pstRecvPdu->pstNextPdu = NULL;
	 pstRecvPdu->ulSegsLen = ulPduLen;
	 pstRecvPdu->pstLastAsmbSeg = NULL;
	 //save segment info
	 pstRecvSeg = pstRecvPdu->pstSeg;
	 pstRecvSeg->pstNextSeg = NULL;
	 pstRecvSeg->ucAsmbFlag = L2_FLAG_INVALID;
	 pstRecvSeg->ulPayloadLen = ulPduLen - stPduSegInfo.ulHeadLen;
	 //#pragma warning(disable:4127)
	 /*
	 pl_memcpy(pstRecvSeg->pucPayload,
		 (pucData + stPduSegInfo.ulHeadLen),
		 pstRecvSeg->ulPayloadLen);
	 */
	 pl_memcpy(&(pstRecvSeg->stSegHead),
		 &stPduSegInfo,
		 sizeof(DRLC_AM_PDU_SEG_HEAD_INFO_S));
	  
	 usRslt = drlc_am_accept_new_pdu(pstRecvPdu, pRlcAmItem);
	 if (DRLC_SUCC != usRslt)
	 {
		 pl_log(ERR, "%s: accept new pdu error, EC[%d]", __FUNCTION__, usRslt);
		 return usRslt;
	 }

	 return DRLC_SUCC;
}


/**********************************************************************
Function:
		drlc_handleArqDiscardInfo
Description:
		This function is used to handle arq discard sdu
	Input:
		tArqDiscardSduInfo *pstArqDiscardInfo: handle arq discard info, dummy am pdu to make discarded pdu as received 
	Output:
	    none
	Return:
	    none
	Others:
************************************************************************/

void drlc_handleArqDiscardInfo(tArqDiscardSduInfo *pstArqDiscardInfo)
{
     //get source id
	 u8 index = nodeIdToIndex(pstArqDiscardInfo->sendID);
     
	 DRLC_AM_ITEM_S* pRlcAmItem =  &(g_stDmacContext.rlcRxContext[index].stDrlcAmItem);
     
	 //u16 discardedSn = pstArqDiscardInfo->discardSduSN;
	 u8 word_num = pstArqDiscardInfo->sduDiscardMapNumIdx + 1;

     /*
	 drlc_am_handle_dummy_data_pdu(pstArqDiscardInfo->sendID, 
	 	                           pstArqDiscardInfo->receiveID, 
	 	                           pRlcAmItem, 
	 	                           pstArqDiscardInfo->discardSduSN); 
	 */

     for (u8 i = 0; i < word_num; i++)
     {
         u16 bitmap = pstArqDiscardInfo->discardMap[i];
         for (u8 j = 0; j < 16; j++) 
         {
             if ( bitmap & (1 << (15 - j)) )
             {
		         //extract
                 u16 usDiffSN = (i << 4) + j; 
				 u16 usPduSN = (pstArqDiscardInfo->discardSduSN + usDiffSN) % RLC_BIT_SN_MODULUS;
	             drlc_am_handle_dummy_data_pdu(pstArqDiscardInfo->sendID, 
	 	                                       pstArqDiscardInfo->receiveID, 
	 	                                       pRlcAmItem, 
	 	                                       usPduSN); 			 
             }
         }
     }

}

/**********************************************************************
Function:
    drlc_am_adaptive_free_pdu_node
Description:
    This function is used to flush list
Input:
    DRLC_AM_PDU_LIST_S* pstList
Output:
    none
Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 drlc_am_adaptive_free_pdu_node(DRLC_AM_PDU_S* pstPdu, BOOL upload)
{
    DRLC_AM_PDU_SEG_S* pstNextSeg = NULL;
    DRLC_AM_PDU_SEG_S* pstCurSeg = NULL;
    U8                  ucSegNum = 0;
    if (NULL == pstPdu)
    {
        pl_log(ERR, "drlc am free null pdu node");
        return DRLC_ERR_FREE_NULL_PDU;
    }
    ucSegNum = pstPdu->ucSegNum;
    pstCurSeg = pstPdu->pstSeg;
    while (NULL != pstCurSeg)
    {
        if (0 == ucSegNum)
        {
            pl_log(FATAL, "%s: seg num mismatch", __FUNCTION__);
            pl_l2_free_dl(pstPdu);
            if(pstCurSeg){
                if(pstCurSeg->pucPayload){
                    rxMacMemoryRelease(pstCurSeg->pucPayload);
                }
                pl_l2_free_dl(pstCurSeg);
            }
            return DRLC_ERR_SEG_NUM_MISMATCH;
        }
        ucSegNum--;
        pstNextSeg = pstCurSeg->pstNextSeg;

        /*check whether valid sdu segment*/
        if (pstCurSeg->pucPayload){
            // multiple condition need to be met: payload num > 0, upload is enabled, and the data is not segmented.
            // otherwise, all data payload need to be released.
            if(upload && pstCurSeg->stSegHead.ucSegFI == 0){
                // [boris] construct data and hand over to laster reorder or to tx relay.
                /*send data to des*/
                if(pstPdu->stPduHead.ucTarNodeId == getSelfNodeId() /*stub CurrentNodeId*/) {
                    // boris: zero memory copy. unify memory release behavior in the caller of the am reorder proc.
                    U16 ret = DRLC_SUCC;
                    ret = am_reorder_data_proc(&g_stDmacContext.rlcLastReorderContext[nodeIdToIndex(pstPdu->stPduHead.ucSourceNodeId)].stAmItem,
                        &pstPdu->stPduHead,
                        pstCurSeg->pucPayload,
                        pstCurSeg->ulPayloadLen);
                    if(DRLC_SUCC != ret){ 
                        rxMacMemoryRelease(pstCurSeg->pucPayload);
                    }
                }else {
                    /*send data to tx*/
                    rx_send_data_to_tx(pstCurSeg->pucPayload,
                        (u16)pstCurSeg->ulPayloadLen,
                        &pstPdu->stPduHead,
                        SDU_TYPE_AM_DATA);
                }
            }else{
                rxMacMemoryRelease(pstCurSeg->pucPayload);
            }
        }
        pl_l2_free_dl(pstCurSeg);
        pstCurSeg = pstNextSeg;
    }
    pl_l2_free_dl(pstPdu);
    return DRLC_SUCC;
}

/**********************************************************************
Function:
    drlc_am_pdu_list_flush
Description:
    This function is used to flush list
Input:
    DRLC_AM_PDU_LIST_S* pstList / BOOL upload
Output:
    none
Return:
    DRLC_SUCC
Others:
************************************************************************/
void drlc_am_pdu_list_adaptive_flush(DRLC_AM_PDU_LIST_S* pstList, BOOL upload) {
    DRLC_AM_PDU_S* pstNextNode = NULL;
    DRLC_AM_PDU_S* pstCurNode = NULL;
    U16                usRslt = DRLC_SUCC;
    U32                 ulPduNum = 0;

    if (NULL == pstList)
    {
        pl_log(ERR, "%s: list is null", __FUNCTION__);
        return;
    }

    pstCurNode = pstList->pstHeadPdu;
    ulPduNum = pstList->ulPduNum;
    while (NULL != pstCurNode)
    {
        if (0 == ulPduNum)
        {
            pl_log(ERR, "%s: pdu num mismatch", __FUNCTION__);
            return;
        }
        ulPduNum--;

        pstNextNode = pstCurNode->pstNextPdu;

        usRslt = drlc_am_adaptive_free_pdu_node(pstCurNode, upload);
        if (DRLC_SUCC != usRslt)
        {
            pl_log(FATAL, "%s: "
                "free node fail, EC[%d]", __FUNCTION__, usRslt);
        }

        pstCurNode = pstNextNode;
    }
    return;
}

/**********************************************************************
Function:
    drlc_am_adaptive_reset
Description:
    This function is used to flush drlc am entity data if the in-loop reset condition meet
Input:
    DRLC_CONTEXT_S* pRlcContext / u32 dataToken
Output:
    none
Return:
    DRLC_SUCC
Others:
    Memory management for the data payload
************************************************************************/
void drlc_am_adaptive_reset(DRLC_CONTEXT_S* pRlcContext, u32 dataToken){
    DRLC_AM_ITEM_S* pstDrlcItem = &(pRlcContext->stDrlcAmItem);
    DRLC_AM_PDU_LIST_S* pstReorderList = NULL;
    // install new data Token from received message which is tagged along with 
    pRlcContext->dataToken = dataToken;
    
    // reset all rlc control elements
    pstReorderList = &(pstDrlcItem->stReorderList);
    
    // boris: zero memory copy.
    if(pstDrlcItem->pucReasmbSdu){
        rxMacMemoryRelease(pstDrlcItem->pucReasmbSdu);
        pstDrlcItem->pucReasmbSdu = NULL;
    }
    // flush data stored in rlc am entity. 
    // function can be tuned to either flush data and release memory or upload data to last reorder proc.
    // currently, upload data to last reorder proc is selected.
    drlc_am_pdu_list_adaptive_flush(pstReorderList, TRUE);
    
    // reset(init) all variants in pstDrlcItem
    drlc_am_item_init(pstDrlcItem);
    return;
}



/**********************************************************************
Function: am_timer_reorder_expired 

Description: handle reorder timer expired
             Actions when t-Reordering expires
             When expires, receiveing side AM entity shall:
             1. update VR(MS) to the SN of the first PDU with SN >= VR(X) for which not all byte segments
             have been received
             2. if VR(H) > VR(MS):
                start t-reordering
                set VR(X) to VR(H)
Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
void am_timer_reorder_expired(AM_REORDER_ITEM_S* pstDrlcItem)
{ 
    TIMER_CONTEXT_S* pTmr = &(pstDrlcItem->stTimerReorder);

    //u16 usVRR = 0;
    u16 usVRH = 0;
    u16 usVRX = 0;

    AM_SDU_LIST_S *pstReorderList = NULL;
    AM_SDU_S      *pstCurSdu = NULL;
    u16 usCurVRMS = 0;
    u32 ulSduNum = 0;
    //u16 usRslt = DRLC_SUCC;


    if (pTmr->runFlag == TIMER_TRUE) 
    {
        drlc_am_stop_reordering(pTmr);
     
        //usVRR = pstDrlcItem->usVRR;
        usVRH = pstDrlcItem->usVRH;
        usVRX = pstDrlcItem->usVRX;
        pstReorderList = &(pstDrlcItem->stReorderList);
        ulSduNum = pstReorderList->ulSduNum;

        /*update to node which is following the node with SN == (usVRX - 1)*/
        pstCurSdu = pstReorderList->pstHeadSdu;
        while (NULL != pstCurSdu) 
        {
            if (ulSduNum == 0)
            {
                pl_log(ERR, "%s: pdu num mismatch", __FUNCTION__);
                return;
            }
            ulSduNum--;

            if (L2_DIFF_MOD(usVRX, 1, RLC_BIT_SN_MODULUS) == pstCurSdu->usSduSN)
            {
                pstCurSdu = pstCurSdu->pstNextSdu;
                break;
            }
            pstCurSdu = pstCurSdu->pstNextSdu;
        }

        /* update VR(MS) to usCurVRMS of the first SDU with usCurVRMS >= VR(X)
        for which not all byte segments have been received*/
        usCurVRMS = usVRX;
        while (NULL != pstCurSdu)
        {
            if (0 == ulSduNum)
            {
                pl_log(ERR, "am_timer_reorder_expired: pdu num mismatch");
                return;
            }
            ulSduNum--;

            /*find the first not received sdu*/
            if (usCurVRMS != pstCurSdu->usSduSN)
            {
                break;
            }
            usCurVRMS = (usCurVRMS + 1) % RLC_BIT_SN_MODULUS;
            pstCurSdu = pstCurSdu->pstNextSdu;
        }
        pstDrlcItem->usVRMS = usCurVRMS;
        pl_log(INF, "am_timer_reorder_expired: usVRMS=%d, usVRH=%d", usCurVRMS, usVRH);
        if (L2_DIFF_MOD(pstDrlcItem->usVRMS, usVRH, RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE)
        {
            /*start reordering timer*/
            drlc_am_start_reordering(THIS_MODULE, 
    		                         &(pstDrlcItem->stTimerReorder),
                                     TID_REORDER,
                                     REORDERING_TIMER_DURATION,
                                     pstDrlcItem->ucSourceNodeId);  
            pstDrlcItem->usVRX = usVRH;
            pl_log(INF, "am_timer_reorder_expired: usVRH=usVRX=%d", usVRH);
       }
    }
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
static void am_update_vrr(
    AM_SDU_S* pstBasePdu,
    AM_REORDER_ITEM_S* pstAmItem)
{
    U16                             usVRR = 0;
    U16                             usVRMR = 0;
    AM_SDU_LIST_S* pstReorderList = NULL;
    AM_SDU_S* pstCurSdu = NULL;
    AM_SDU_S* pstListHead = NULL;


    pstReorderList = &(pstAmItem->stReorderList);
    pstListHead = pstReorderList->pstHeadSdu;

    usVRR = pstAmItem->usVRR;

    pstCurSdu = pstListHead;
    if (pstBasePdu->usSduSN == usVRR)
    {
        while (NULL != pstCurSdu)
        {
            if (usVRR != pstCurSdu->usSduSN)
            {
                break;
            }
            usVRR = (usVRR + 1) % RLC_BIT_SN_MODULUS;
            pstCurSdu = pstCurSdu->pstNextSdu;
        }
        pstAmItem->usVRR = usVRR;

        usVRMR = (usVRR + RLC_REORDER_WINDOW_SIZE) % RLC_BIT_SN_MODULUS;
        pstAmItem->usVRMR = usVRMR;
        pl_log(TRC, "%s: updated VR_R=%d VR_MR=%d", __FUNCTION__, usVRR, usVRMR);
    }
}//lint !e818


/**********************************************************************
Function:

Description:

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
static void am_update_vrms(
    AM_SDU_S* pstBaseSdu,
    AM_REORDER_ITEM_S* pstAmItem)
{
    U16                             usVRMS = 0;
    AM_SDU_S* pstCurSdu = NULL;
    U16                             usCurSn = 0;

    usVRMS = pstAmItem->usVRMS;
    //pstCurPdu = pstListHead;                             
    if (pstBaseSdu->usSduSN == usVRMS)
    {
        usCurSn = usVRMS;
        pstCurSdu = pstBaseSdu;
        while (NULL != pstCurSdu)
        {
            if (usCurSn != pstCurSdu->usSduSN)
            {
                break;
            }
            usCurSn = (usCurSn + 1) % RLC_BIT_SN_MODULUS;
            pstCurSdu = pstCurSdu->pstNextSdu;
        }
        usVRMS = usCurSn;
        pstAmItem->usVRMS = usVRMS;

        pl_log(TRC, "%s: updated VR_MS= %d", __FUNCTION__, usVRMS);
    }
}

/**********************************************************************
Function:
    drlc_am_dump_data_to_reassemble
Description:
    This function is used to reassemble RLC SDUs from any byte segments
            of AMD PDUs with SN that falls
        outside of the receiving window and
        in-sequence byte segments of the AMD PDU
        with SN = VR(R), remove RLC headers when doing so
        and deliver the reassembled RLC SDUs to upper layer
        in sequence if not delivered before;
Input:
   U16 usRbTblIdx: RB Table Index
Output:
    none
Return:
    DRLC_SUCC
    DRLC_ERR_PDU_NUM_MISMATCH
    DRLC_ERR_SEG_NUM_MISMATCH
    DRLC_ERR_REASMB_PDU
Others:
************************************************************************/
static U16 am_dump_data_to_reassemble(AM_REORDER_ITEM_S* pstAmItem)
{
    //U16                         usRslt = DRLC_SUCC;
    AM_SDU_LIST_S* pstReorderList = NULL;
    AM_SDU_S* pstCurSdu = NULL;
    AM_SDU_S* pstNextSdu = NULL;
    U32                         ulSduNum = 0;
    U16                         usCurSN = 0;

    pstReorderList = &(pstAmItem->stReorderList);

    pstCurSdu = pstReorderList->pstHeadSdu;
    ulSduNum = pstReorderList->ulSduNum;

    while (NULL != pstCurSdu)
    {
        if (0 == ulSduNum)
        {
            pl_log(FATAL, "%s: pdu num mismatch", __FUNCTION__);
            am_reorder_list_exception_handle(pstAmItem);
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
        ulSduNum--;

        pstNextSdu = pstCurSdu->pstNextSdu;
        usCurSN = pstCurSdu->usSduSN;

        /*SN > VR(R) 处理结束*/
        if ((L2_DIFF_MOD(pstAmItem->usVRR, usCurSN,
            RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE))
        {
            break;
        }

        /*SN大于等于1024*/
        if (usCurSN >= RLC_BIT_SN_MODULUS)
        {
            pl_log(FATAL, "%s:error list node sn[%d],VRR[%d]",
                __FUNCTION__, usCurSN, pstAmItem->usVRR);
            am_reorder_list_exception_handle(pstAmItem);
            return DRLC_ERR_PDU_LIST_EXCEPTION;
        }

        /*SN == VR(R), reassemble RLC SDUs from in-sequence byte segments
        of the AMD PDU with SN = VR(R)*/
        if (pstCurSdu->usSduSN == pstAmItem->usVRR)
        {
            pl_log(FATAL, "%s: "
                "SN=VR_R[%d] is completed received：", __FUNCTION__, pstAmItem->usVRR);

            return DRLC_ERR_REASMB_PDU;
        }

        /*check next expect reassemble TSN*/
        if (usCurSN != pstAmItem->usExpectAsmbTSN)
        {
            pl_log(WARN, "%s: "
                "expect_TSN=%d, cur_TSN=%d",
                __FUNCTION__,
                pstAmItem->usExpectAsmbTSN,
                usCurSN);
        }
        pstAmItem->usExpectAsmbTSN
            = (usCurSN + 1) % RLC_BIT_SN_MODULUS;

        /*reassemble pdu from first segment until last one*/
        pl_log(TRC, "%s: SN=%d", __FUNCTION__, usCurSN);
        
#if !defined(WIN32) && CIPHER_DEBUG
        if(cipherMode != 0)
        {
              addNewSduDataToDecrySduPendingList(pstCurSdu->pucPayload, (U16)pstCurSdu->ulSduLen, pstAmItem->ucSourceNodeId, 
                                                 RLC_AM_MODE, pstCurSdu->ucPriority, usCurSN, pstCurSdu->ucCipherInfo);
        }
        else
#endif
        {
#ifndef PC_TEST
            rx_save_sdu_to_pending_list(pstCurSdu->pucPayload, (U16)pstCurSdu->ulSduLen, pstAmItem->ucSourceNodeId, RLC_AM_MODE, usCurSN);
#else
            rx_send_sdu_to_app(pstCurSdu->pucPayload, (U16)pstCurSdu->ulSduLen, pstAmItem->ucSourceNodeId, RLC_AM_MODE, usCurSN);
#endif
        }

        /*delete reassembled pdu node*/
        pstReorderList->ulSduNum--;
        pstReorderList->ulDataLen -= pstCurSdu->ulSduLen;
        pstReorderList->pstHeadSdu = pstNextSdu;
        if (NULL == pstReorderList->pstHeadSdu)
        {
            //list is null after delete
            pstReorderList->pstTailSdu = NULL;
        }
        // boris: no need to release, the payload ptr is handed over to app, and the ownership is in app side.
        // just set it to NULL.
        #if 0
        pl_l2_free_dl(pstCurSdu->pucPayload);
        #endif
        pstCurSdu->pucPayload = NULL;
        pl_l2_free_dl(pstCurSdu);

        /*update current pdu*/
        pstCurSdu = pstNextSdu;
    }
    return DRLC_SUCC;
}


/**********************************************************************
Function: am_tick_timer 

Description: reorder timer handling when a PDU placed in repection buffer

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
void am_tick_timer(AM_REORDER_ITEM_S* pRlcContext)
{ 
    /*tick all rlc timer */
    TIMER_CONTEXT_S *pTmr = &(pRlcContext->stTimerReorder);
    BOOL timerExpiredReorder = FALSE;

    if( pTmr->runFlag == TIMER_TRUE)
    {
        pTmr->tmrTick10ms += RE_ORDER_TIM_INTV;
        if (pTmr->tmrTick10ms >= pTmr->tmrLen)
        {
            timerExpiredReorder = TRUE;
            am_timer_reorder_expired(pRlcContext);
        }
    }
    if(timerExpiredReorder && (pTmr->runFlag == TIMER_TRUE)){
        
        am_dummy_proc_ctrl_tick(pRlcContext);
    }
    am_dummy_proc_data_tick(pRlcContext);

}

/**********************************************************************
Function: drlc_am_reordering_t_proc

Description: if t-reordering is running, if VR(X) = VR(R) or if VR(X) falls outside of 
the receiving window and VR(X) is not equal to VR(MR)
              stop and reset t-reordering
             if t-reordering is not running, 
               if VR(H) > VR(R):
                 start t-reordering
                 set VR(X) to VR(H)

Input:

Output:

Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 am_reordering_t_proc(AM_REORDER_ITEM_S* pstDrlcItem)
{
    U16                         usVRR = 0;
    U16                         usVRH = 0;
    U16                         usVRX = 0;

    usVRR = pstDrlcItem->usVRR;
    usVRH = pstDrlcItem->usVRH;
    usVRX = pstDrlcItem->usVRX;

    /*- if t-Reordering is running:
         - if VR(X) = VR(R); or
         - if VR(X) falls outside of the receiving window
             and VR(X) is not equal to VR(MR):
         - stop and reset t-Reordering;*/
         /*stTimerReorder is running*/
    if (TIMER_TRUE == pstDrlcItem->stTimerReorder.runFlag)
    {
        if ((usVRX == usVRR)
            || (L2_DIFF_MOD(usVRX, usVRR, RLC_BIT_SN_MODULUS)
        > RLC_REORDER_WINDOW_SIZE))
        {
            /*lijoy stop reorder timer to do*/
            drlc_am_stop_reordering(&(pstDrlcItem->stTimerReorder));
            
            pl_log(TRC, "%s:kill T_Reorder_timer** VR(X)=%d,VR(R)=%d", __FUNCTION__, usVRX, usVRR);
        }
    }

    /*- if t-Reordering is not running (includes the case t-Reordering
        is stopped due to actions above):
        - if VR (H) > VR(R):
        - start t-Reordering;
        - set VR(X) to VR(H).*/
        /*stTimerReorder is not running*/
    if (TIMER_FALSE == pstDrlcItem->stTimerReorder.runFlag)
    {
        if (L2_DIFF_MOD(usVRR, usVRH, RLC_BIT_SN_MODULUS)
                > RLC_REORDER_WINDOW_SIZE)
        {
			drlc_am_start_reordering(THIS_MODULE, 
			                         &(pstDrlcItem->stTimerReorder),
                                     TID_REORDER,
                                     REORDERING_TIMER_DURATION,
                                     pstDrlcItem->ucSourceNodeId);

			pstDrlcItem->usVRX = usVRH;
            pl_log(TRC, "%s:start T_Reorder_timer** usVRH=usVRX=%d,VR(R)=%d", __FUNCTION__, usVRH, usVRR);
        }
    }

    /* stop dummy proc, because one of the following proc is triggered:
	  -  new real data is comming in, and reset the timer
	  -  dummy data is triggered, then VRR inc, which leading to real sdu data upload to app.*/
    if (AM_DUMMY_PROC_TRUE == pstDrlcItem->stDummyProcVar.runFlag){
        pstDrlcItem->stDummyProcVar.runFlag = AM_DUMMY_PROC_FALSE;
        pstDrlcItem->stDummyProcVar.tickCntr = 0;
        pstDrlcItem->stDummyProcVar.tickTh   = 0xFFFFFFFF;
        pl_log(INF, "AM DummyProc OFF, init src id is %d ", pstDrlcItem->ucSourceNodeId);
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
U16 am_var_update(AM_SDU_S* pstSdu,
    AM_REORDER_ITEM_S* pstReorderItem)
{
    U16                         usRslt = DRLC_SUCC;
    U16                         usVRH = 0;
    usVRH = pstReorderItem->usVRH;

    /*- if x >= VR(H),
        -  update VR(H) to x+ 1;*/
    if ((L2_DIFF_MOD(usVRH, pstSdu->usSduSN, RLC_BIT_SN_MODULUS)
            > RLC_REORDER_WINDOW_SIZE)
        || (pstSdu->usSduSN == usVRH))
    {
        usVRH = (pstSdu->usSduSN + 1) % RLC_BIT_SN_MODULUS;
        pstReorderItem->usVRH = usVRH;
        pl_log(TRC, "%s: updated VRH= %d", __FUNCTION__, usVRH);
    }

    /*- if all byte segments of the AMD PDU with SN = VR(MS) are received:
        - update VR(MS) to the SN of the first AMD PDU with SN > current VR(MS)
            for which not all byte segments have been received;*/
            //更新VRMS
    am_update_vrms(pstSdu, pstReorderItem);

    /*- if x = VR(R):
      - if all byte segments of the AMD PDU with SN = VR(R) are received:
         - update VR(R) to the SN of the first AMD PDU with SN > current VR(R)
            for which not all byte segments have been received;
         - update VR(MR) to the updated VR(R) + AM_Window_Size;
      - reassemble RLC SDUs from any byte segments of AMD PDUs with SN that falls
        outside of the receiving window and in-sequence byte segments of the AMD PDU
        with SN = VR(R), remove RLC headers when doing so
        and deliver the reassembled RLC SDUs to upper layer
        in sequence if not delivered before;*/
    am_update_vrr(pstSdu, pstReorderItem);

    usRslt = am_dump_data_to_reassemble(pstReorderItem);
    if (DRLC_SUCC != usRslt)
    {
        pl_log(ERR, "%s: "
            "pdu reassemble fail, EC[%d]", __FUNCTION__, usRslt);
        //重组失败不应该直接返回失败
        //return usRslt;
    }

    am_reordering_t_proc(pstReorderItem);

    return DRLC_SUCC;
}
U16 am_sdu_list_insert_inorder(
    AM_SDU_LIST_S* pstList,
    AM_SDU_S* pstSduNode,
    AM_SDU_S** ppstInsertSdu)
{
    AM_SDU_S* pstCurSdu = NULL;
    AM_SDU_S* pstPreSdu = NULL;
    //U16                 usRslt = DRLC_SUCC;
    U32                 ulSduNum = 0;
    *ppstInsertSdu = NULL;
    if (NULL == pstList->pstHeadSdu)
    {
        pstList->pstHeadSdu = pstSduNode;
        pstList->pstTailSdu = pstSduNode;
        pstList->ulSduNum++;
        pstList->ulDataLen += pstSduNode->ulSduLen;
        pl_log(TRC, "Insert as head: TSN=%d,list_PDUnum=%d, head_TSN = tail_TSN = %d",
            pstSduNode->usSduSN,
            pstList->ulSduNum,
            pstList->pstTailSdu->usSduSN);
        *ppstInsertSdu = pstSduNode;
        return DRLC_SUCC;
    }
    if (L2_DIFF_MOD(pstList->pstTailSdu->usSduSN,
        pstSduNode->usSduSN,
        RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE)
    {
        pstList->pstTailSdu->pstNextSdu = pstSduNode;
        pstList->pstTailSdu = pstSduNode;
        pstList->ulSduNum++;
        pstList->ulDataLen += pstSduNode->ulSduLen;
        pl_log(TRC, "Insert as tail: TSN=%d, list_PDUnum=%d, head_TSN=%d, tail_TSN=%d",
            pstSduNode->usSduSN,
            pstList->ulSduNum,
            pstList->pstHeadSdu->usSduSN,
            pstList->pstTailSdu->usSduSN);
        *ppstInsertSdu = pstSduNode;
        return DRLC_SUCC;
    }
    ulSduNum = pstList->ulSduNum;
    pstCurSdu = pstList->pstHeadSdu;
    while (NULL != pstCurSdu)
    {
        if (0 == ulSduNum)
        {
            pl_log(FATAL, "%s: pdu num mismatch", __FUNCTION__);
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
        ulSduNum--;
        if (L2_DIFF_MOD(pstSduNode->usSduSN, pstCurSdu->usSduSN,
            RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE)
        {
            pstList->ulSduNum++;
            pstList->ulDataLen += pstSduNode->ulSduLen;
            if (NULL == pstPreSdu)
            {
                pstList->pstHeadSdu = pstSduNode;
                pstSduNode->pstNextSdu = pstCurSdu;
                pl_log(TRC, "Insert before head: TSN=%d,list_SDUnum=%d, head_TSN=%d, tail_TSN=%d",
                    pstSduNode->usSduSN,
                    pstList->ulSduNum,
                    pstList->pstHeadSdu->usSduSN,
                    pstList->pstTailSdu->usSduSN);
            }
            else
            {
                pstPreSdu->pstNextSdu = pstSduNode;
                pstSduNode->pstNextSdu = pstCurSdu;
                pl_log(TRC, "Insert in middle: TSN=%d,list_SDUnum=%d, head_TSN=%d, tail_TSN=%d",
                    pstSduNode->usSduSN,
                    pstList->ulSduNum,
                    pstList->pstHeadSdu->usSduSN,
                    pstList->pstTailSdu->usSduSN);
            }
            *ppstInsertSdu = pstSduNode;
            return DRLC_SUCC;
        }
        if (pstSduNode->usSduSN == pstCurSdu->usSduSN)
        {
            pl_log(ERR, "%s: discard duplicated pdu SN[%d]", __FUNCTION__,
                pstSduNode->usSduSN);
            // boris: zero memory copy. duplicated data will be discarded, and data release will be handled in API caller.
            return DRLC_ERR_DUP_PDU;

        }
        pstPreSdu = pstCurSdu;
        pstCurSdu = pstCurSdu->pstNextSdu;
    }
    return DRLC_ERR_LIST_NODE_INFO;
}


void am_reorder_list_exception_handle(AM_REORDER_ITEM_S* pstAmItem)
{
    AM_SDU_LIST_S* pstReorderList = NULL;
    U16                                 usVRH = 0;
    pstReorderList = &(pstAmItem->stReorderList);
    usVRH = pstAmItem->usVRH;
    pstAmItem->usVRR = usVRH;
    pstAmItem->usVRMS = usVRH;
    pstAmItem->usVRX = usVRH;
    pstAmItem->usVRMR = (usVRH + RLC_REORDER_WINDOW_SIZE) % RLC_BIT_SN_MODULUS;
    pstAmItem->usExpectAsmbTSN = usVRH;
    pstAmItem->usCurrSduLen = 0;
    // boris: zero memory copy.
    if(pstAmItem->puCurrSdu){
        #if 0
        pl_l2_free_dl(pstAmItem->puCurrSdu);
        #endif
        rxMacMemoryRelease(pstAmItem->puCurrSdu);
        pstAmItem->puCurrSdu = NULL;
    }
    if (TIMER_TRUE == pstAmItem->stTimerReorder.runFlag)
    {
       drlc_am_stop_reordering(&pstAmItem->stTimerReorder); 
    }
    // TODO: do we need to flush payload and list node to avoid  memory leak? [boris]
    pl_memset(pstReorderList, 0, sizeof(AM_SDU_LIST_S));
}

/**********************************************************************
Function:
    drlc_am_accept_new_pdu
Description:

Input:

Output:
    none
Return:
    DRLC_SUCC
Others:
************************************************************************/
U16 am_reorder_accept_new_pdu(
    AM_SDU_S* pstRecvSdu,
    AM_REORDER_ITEM_S* pstReorderItem)
{
    AM_SDU_LIST_S* pstReorderList = NULL;
    U16 usRslt = DRLC_SUCC;
    AM_SDU_S* pstInsertSdu = NULL;
    U32 ulSduLenInList = 0;
    U32 ulSduLen = 0;
    //U16 usSduSn = 0;
    pstReorderList = &(pstReorderItem->stReorderList);
    ulSduLenInList = pstReorderList->ulDataLen;
    ulSduLen = pstRecvSdu->ulSduLen;
    //usSduSn = pstRecvSdu->usSduSN;
    if (((0 == pstReorderList->ulSduNum)
        && ((NULL != pstReorderList->pstTailSdu) || (NULL != pstReorderList->pstHeadSdu)))
        || ((0 != pstReorderList->ulSduNum)
            && ((NULL == pstReorderList->pstTailSdu) || (NULL == pstReorderList->pstHeadSdu))))
    {
        am_reorder_list_exception_handle(pstReorderItem);
        if (L2_DIFF_MOD(pstRecvSdu->usSduSN, pstReorderItem->usVRR,
            RLC_BIT_SN_MODULUS) >= RLC_REORDER_WINDOW_SIZE)
        {
            pl_log(ERR, "%s,AM recv pdu sn[%d] is duplicated after sdu list exception handling!",
                __FUNCTION__, pstRecvSdu->usSduSN);
            /*PDU在重复窗口内，直接丢弃*/
            // boris: zero memory copy. data need to be handled in API caller
            #if 0
            pl_l2_free_dl(pstRecvSdu->pucPayload);
            #endif
            pl_l2_free_dl(pstRecvSdu);
            return DRLC_ERR_PDU_NUM_MISMATCH;
        }
    }
    usRslt = am_sdu_list_insert_inorder(
        pstReorderList,
        pstRecvSdu,
        &pstInsertSdu);
    if (0 != (ulSduLen - (pstReorderList->ulDataLen - ulSduLenInList)))
    {
        // TODO: check why there is nothing here. [boris]
    }
    if (DRLC_SUCC != usRslt)
    {
        // boris: zero memory copy. data need to be handled in API caller
        #if 0
        pl_l2_free_dl(pstRecvSdu->pucPayload);
        #endif
        pl_l2_free_dl(pstRecvSdu);
        pl_log(ERR, "%s:pdu pstList insert error, EC[%d]", __FUNCTION__, usRslt);
        if (DRLC_ERR_PDU_NUM_MISMATCH == usRslt)
        {
            am_reorder_list_exception_handle(pstReorderItem);
        }
        return usRslt;
    }

    /****************************************************/
    /*************** function spiltting ************************/
    /****************************************************/

    /*received pdu is placed into the reception buffer(i.e. reordering pstList),
          update DRLC AM Variables*/
    if (NULL != pstInsertSdu)
    {
        pl_log(TRC, "the InsertPdu SN[%d]",
            pstInsertSdu->usSduSN);
        usRslt = am_var_update(pstInsertSdu, pstReorderItem);
        if (DRLC_SUCC != usRslt)
        {
            pl_log(ERR, "Update variable fail, EC[%d]", usRslt);
            // boris: here we just print out the result. due to am_var_update 
            //         is the internal operation, the return value only reflect the data
            //         has been taken in or not. so here just return ok.
            return DRLC_SUCC;
        }

    }

    /*VR(MS) < VR(R), receiving window is wrong, log out*/
    if (L2_DIFF_MOD(pstReorderItem->usVRMS, pstReorderItem->usVRR,
        RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE)
    {
        pl_log(ERR, "error! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstReorderItem->usVRR,
            pstReorderItem->usVRMS,
            pstReorderList->ulSduNum);
    }
    if (L2_DIFF_MOD(pstReorderItem->usVRMS, pstReorderItem->usVRR,
        RLC_BIT_SN_MODULUS) == RLC_REORDER_WINDOW_SIZE)
    {
        pl_log(WARN, "warning! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstReorderItem->usVRR,
            pstReorderItem->usVRMS,
            pstReorderList->ulSduNum);
    }
    return DRLC_SUCC;
}
/**********************************************************************
Function:
    drlc_am_accept_new_pdu_in_order
Description:

Input:

Output:
    none
Return:
    DRLC_SUCC
Others:
************************************************************************/

U16 am_pdu_in_order(
    U16 usSn,
    U8* pucData,
    U32 ulDataLen,
    AM_REORDER_ITEM_S* pstAmItem,
    PDU_HEAD_S* pPduHead)
{
    AM_SDU_LIST_S* pstReorderList = NULL;
    AM_SDU_S* pstListHead = NULL;

    U16     usVRMS = 0;
    U16     usVRR = 0;
    U16     usVRH = 0;

    U16     usRslt = DRLC_SUCC;

    pstReorderList = &(pstAmItem->stReorderList);
    usVRMS = pstAmItem->usVRMS;
    usVRR = pstAmItem->usVRR;
    usVRH = pstAmItem->usVRH;
    BOOL dummySdu = (pucData == NULL &&  pPduHead == NULL);
    //usVRX = pstDrlcItem->usVRX;
    //usVRMR = pstDrlcItem->usVRMR;

    /*- if x >= VR(H),由于能进到此函数中来，此处只会出现 x <= VR(H)的情况，所以只判断相等的情况
       update VR(H) to x+ 1;*/
    if (usSn == usVRH)
    {
        usVRH = (usVRR + 1) % RLC_BIT_SN_MODULUS;
        pstAmItem->usVRH = usVRH;
        pl_log(TRC, "%s: updated VRH= %d", __FUNCTION__, usVRH);
    }

    //这里先更新一次VRR,后面还需要根据链表信息重新更新  
    usVRR = (usVRR + 1) % RLC_BIT_SN_MODULUS;
    pstAmItem->usVRR = usVRR;
    pstAmItem->usVRMR = (usVRR + RLC_REORDER_WINDOW_SIZE) % RLC_BIT_SN_MODULUS;

    //这里先更新一次VRMS,后面还需要根据链表信息重新更新 
    if (usSn == usVRMS)
    {
        usVRMS = (usVRMS + 1) % RLC_BIT_SN_MODULUS;
    }
    
    pstAmItem->usVRMS = usVRMS;

    /*把接收的pdu重组走*/
    /*send data to app*/
    if(!dummySdu){
#if !defined(WIN32) && CIPHER_DEBUG
         if(cipherMode != 0)
         {
             addNewSduDataToDecrySduPendingList(pucData, (U16)ulDataLen, pstAmItem->ucSourceNodeId, 
                                                RLC_AM_MODE, pPduHead->ucPriority, usSn, pPduHead->ucCipherInfo);
         }
         else
#endif
         {
#ifndef PC_TEST
              rx_save_sdu_to_pending_list(pucData, (U16)ulDataLen, pstAmItem->ucSourceNodeId, RLC_AM_MODE, usSn);
#else
              rx_send_sdu_to_app(pucData, (U16)ulDataLen, pstAmItem->ucSourceNodeId, RLC_AM_MODE, usSn);
#endif
         }
    }
    /*check next expect reassemble TSN*/
    if (usSn != pstAmItem->usExpectAsmbTSN)
    {
        pl_log(WARN, "%s: expect_TSN=%d, cur_TSN=%d",
            __FUNCTION__,
            pstAmItem->usExpectAsmbTSN, usSn);
    }

    //更新下一个期望重组的pdusn
    pstAmItem->usExpectAsmbTSN
        = (usSn + 1) % RLC_BIT_SN_MODULUS;

    //根据链表信息进行更新

    if (((0 == pstReorderList->ulSduNum)
        && ((NULL != pstReorderList->pstTailSdu) || (NULL != pstReorderList->pstHeadSdu)))
        || ((0 != pstReorderList->ulSduNum)
            && ((NULL == pstReorderList->pstTailSdu) || (NULL == pstReorderList->pstHeadSdu))))
    {
        pl_log(FATAL, "%s,reorder pdu list head,tail and num mismatch!",
            __FUNCTION__);
        am_reorder_list_exception_handle(pstAmItem);
    }

    pstListHead = pstReorderList->pstHeadSdu;
    if (NULL == pstListHead)
    {
        pl_log(TRC, "%s:updated VR_R=%d VR_MR=%d VR_MS=%d",
            __FUNCTION__, pstAmItem->usVRR, pstAmItem->usVRMR, pstAmItem->usVRMS);
    }
    else
    {
        if (pstListHead->usSduSN != usVRR)  //如果链表中无可以重组的pdu
        {
            if ((L2_DIFF_MOD(pstListHead->usSduSN, usVRR, RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE)
                || (pstListHead->usSduSN >= RLC_BIT_SN_MODULUS))
            {
                pl_log(FATAL, "%s:error PDU list node sn[%d],VRR[%d]", __FUNCTION__,
                    pstListHead->usSduSN, usVRR);
                am_reorder_list_exception_handle(pstAmItem);
            }
            else
            {
                pl_log(TRC, "%s:updated VR_R=%d VR_MR=%d VR_MS=%d",
                    __FUNCTION__, pstAmItem->usVRR, pstAmItem->usVRMR, pstAmItem->usVRMS);
                /*定时器处理*/
                // [Boris]
                // dummy data did not help to trigger the arq window low-boundary update case, so need to add condition.
                // the purpose is that to avoid dummy sdu frequently being added into am data proc.
                if(!dummySdu){
                    am_reordering_t_proc(pstAmItem);
                }
            }
        }
        else//链表中有需要重组的pdu
        {
            //更新VRR
            am_update_vrr(pstListHead, pstAmItem);
            //更新VRMS
            am_update_vrms(pstListHead, pstAmItem);

            /*把链表内需要重组的pdu给重组走*/
            usRslt = am_dump_data_to_reassemble(pstAmItem);
            if (DRLC_SUCC != usRslt)
            {
                pl_log(ERR, "%s: "
                    "pdu reassemble fail, EC[%d]", __FUNCTION__, usRslt);
            }
            // [Boris]
            // dummy data (or real data) trigger the arq window low-boundary update case, so t-proc need to start over.
            am_reordering_t_proc(pstAmItem);
        }
    }

    /*VR(MR), VR(MS) has updated, so handle poll*/
    /*always return DRLC_SUCC, so do not check return value*/

    /*VR(MS) < VR(R), receiving window is wrong, log out*/
    if (L2_DIFF_MOD(pstAmItem->usVRMS, pstAmItem->usVRR,
        RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE)
    {
        pl_log(ERR, "error! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstAmItem->usVRR,
            pstAmItem->usVRMS,
            pstReorderList->ulSduNum);
    }

    /*VR(MS) - 512 == VR(R), receiving window if full. log out*/
    if (L2_DIFF_MOD(pstAmItem->usVRMS, pstAmItem->usVRR,
        RLC_BIT_SN_MODULUS) == RLC_REORDER_WINDOW_SIZE)
    {
        pl_log(WARN, "warning! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
            __FUNCTION__,
            pstAmItem->usVRR,
            pstAmItem->usVRMS,
            pstReorderList->ulSduNum);
    }
    return DRLC_SUCC;
}//lint !e1746

U16 am_create_sdu_node(U32 ulPayLoadLen,
    AM_SDU_S** ppstSdu)
{
    *ppstSdu = NULL;
    AM_SDU_S* pstSdu = (AM_SDU_S*)pl_l2_malloc_dl(sizeof(AM_SDU_S));
    if (NULL == pstSdu)
    {
        pl_log(ERR, "%s "
            "malloc AM_SDU_S failure"
            "len=%d", __FUNCTION__, sizeof(AM_SDU_S));
        return DRLC_ERR_MALLOC_FAIL;
    }
    // boris: zero memory copy, no need to have new memory allocated and copied, if payload length > 0
    //          just put a magic number to indicate that we need to hand over memory ptr from rlc-reorder
    //          module to last-reorder module. the ownership is changed, data is still in-place. no memory movement happened.
    #if 0
    pstSdu->pucPayload = (U8*)pl_l2_malloc_dl(ulPayLoadLen);
    if (NULL == pstSdu->pucPayload)
    {
        pl_log(ERR, "%s: malloc data failure "
            "len=%d", __FUNCTION__, ulPayLoadLen);
        pl_l2_free_dl(pstSdu);
        return DRLC_ERR_MALLOC_FAIL;
    }
    #endif
    pstSdu->pucPayload = NULL;
    if(ulPayLoadLen){
        pstSdu->pucPayload = (U8*)(0x1);
    }
    *ppstSdu = pstSdu;
    return DRLC_SUCC;
}

/**********************************************************************
Function:
    drlc_am_data_proc
Description:
    This function is used to handle AM PDU
    and it is called in Drlc.cpp
Input:
    U16 usRbTblIdx: RB context table index
    U8    *pucData: AM PDU data
    U32 ulPduLen: AM PDU data length
Output:
    none
Return:
    DRLC_SUCC
    DRLC_ERR_WRONG_RB_TBL
    DRLC_ERR_PDU_LEN
Others:
************************************************************************/
U16 am_reorder_data_proc(
    AM_REORDER_ITEM_S* pstAmItem,
    PDU_HEAD_S* pPduHead,
    U8* pucData,
    U32 ulDataLen)
{
    /*local copy of the current handling pdu*/
    AM_SDU_S* pstRecvSdu = NULL;
    AM_SDU_LIST_S* pstSduReorderList = NULL;
    U16 usRslt = DRLC_SUCC;
    U16 usSn = 0;

    usSn = pPduHead->usOrgSN;
    
    pstSduReorderList = &(pstAmItem->stReorderList);

    /****************顺序接收*********************/
    if ((pstAmItem->usVRR == usSn)
        && ((NULL == pstSduReorderList->pstHeadSdu)
            || ((NULL != pstSduReorderList->pstHeadSdu)
                && (pstSduReorderList->pstHeadSdu->usSduSN != pstAmItem->usVRR)))
        )
    {
        U16 ret = DRLC_SUCC;
        ret = am_pdu_in_order(usSn, pucData, ulDataLen, pstAmItem, pPduHead);
        return ret;
    }

    /* a RLC data PDU is received from lower layer*/
    /*whether or not fall in received window*/
    if (L2_DIFF_MOD(usSn, pstAmItem->usVRR,
        RLC_BIT_SN_MODULUS) >= RLC_REORDER_WINDOW_SIZE)
    {
        /*received pdu sn is outside receive window,
                    consider it is duplicate, so discard it*/
        AM_SDU_LIST_S* pstSduReorderList = &(pstAmItem->stReorderList);

        /*VR(MS) < VR(R), receiving window is wrong, log out*/
        if (L2_DIFF_MOD(pstAmItem->usVRMS, pstAmItem->usVRR,
            RLC_BIT_SN_MODULUS) > RLC_REORDER_WINDOW_SIZE)
        {
            pl_log(ERR, "error! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
                __FUNCTION__,
                pstAmItem->usVRR,
                pstAmItem->usVRMS,
                pstSduReorderList->ulSduNum);
        }

        /*VR(MS) - 512 == VR(R), receiving window if full. log out*/
        if (L2_DIFF_MOD(pstAmItem->usVRMS, pstAmItem->usVRR,
            RLC_BIT_SN_MODULUS) == RLC_REORDER_WINDOW_SIZE)
        {
            pl_log(WARN, "warning! %s: usVRR:%d VR_MS %d, pdu node num[%d] show list head node:",
                __FUNCTION__,
                pstAmItem->usVRR,
                pstAmItem->usVRMS,
                pstSduReorderList->ulSduNum);
        }

        pl_log(ERR, "error! %s: usPduSN %d usVRR:%d diffMod %d VR_MS %d, pdu node num[%d] ",
            __FUNCTION__, usSn, pstAmItem->usVRR,
            L2_DIFF_MOD(usSn, pstAmItem->usVRR, RLC_BIT_SN_MODULUS),
                pstAmItem->usVRMS,
                pstSduReorderList->ulSduNum);

        // boris: zero memory copy, memory release handled from caller.
        return DRLC_ERR_DUP_PDU;
    }

    /*received pdu sn is inside receive window,          */
    /*create pdu node and insert it into reorder pstList*/

    /*malloc memory to save received pdu*/
    usRslt = am_create_sdu_node(ulDataLen, &pstRecvSdu);
    if (DRLC_SUCC != usRslt)
    {
        pl_log(ERR, "%s: ERROR "
            "Create pdu node fail! len=%d", __FUNCTION__, ulDataLen);
        return usRslt;
    }

    //save pdu info
    pstRecvSdu->usSduSN = usSn;
    pstRecvSdu->pstNextSdu = NULL;
    pstRecvSdu->ulSduLen = ulDataLen;
    pstRecvSdu->ucPriority = pPduHead->ucPriority;
    pstRecvSdu->ucCipherFlag = pPduHead->ucCipherFlag;
    pstRecvSdu->ucCipherInfo = pPduHead->ucCipherInfo;
    //#pragma warning(disable:4127)
    // boris: zero memory copy, refer to am_create_sdu_node, 
    // pstRecvSdu->pucPayload has some hacking for memory ownership transition.
    #if 0
    pl_memcpy(pstRecvSdu->pucPayload, pucData, ulDataLen);
    #endif
    if(pstRecvSdu->pucPayload){
        // boris: payload ptr ownership transition.
        pstRecvSdu->pucPayload = pucData;
    }
    //#pragma warning(default:4127)

    /*插入链表前进行PDU合理性检查，对怀疑的PDU进行特殊处理*/
    /*当前PDU怀疑不合理*/
            /*集齐参考PDU，进行处理*/

    usRslt = am_reorder_accept_new_pdu(pstRecvSdu, pstAmItem);
    if (DRLC_SUCC != usRslt)
    {
        pl_log(ERR, "%s: accept new pdu error, EC[%d]", __FUNCTION__, usRslt);
        return usRslt;
    }

    return DRLC_SUCC;
}

/**********************************************************************
	Function:
		drlc_recv_data_proc
	Description:
	
	Input:
	Output:
		none
	Return:
		DRLC_SUCC
	Others:
************************************************************************/
  _NO_INSTRUMENT_   U16 drlc_recv_set_pdu_info(tMac_Pdu_Header_Info* pPduHeader, DRLC_CONTEXT_S* pRlcContext)
{
    //RxToDo: revise the PDU header information needed
    pRlcContext->stDrlcAmItem.SrcIdCurrentHop = pPduHeader->srcID;
    return DRLC_SUCC;
}

//yangayng_covered
/**********************************************************************
Function:
		drlc_handleArqDiscardInfo
Description:
		This function is used to handle arq discard sdu
	Input:
		tArqDiscardSduInfo *pstArqDiscardInfo: handle arq discard info, dummy am pdu to make discarded pdu as received 
	Output:
	    none
	Return:
	    none
	Others:
************************************************************************/
#if 1
U16 am_reorder_data_proc_dummy_data(AM_REORDER_ITEM_S* pstAmItem)
{
    /*local copy of the current handling pdu*/
    // AM_SDU_S* pstRecvSdu = NULL;
    // AM_SDU_LIST_S* pstSduReorderList = NULL;
    // U16 usRslt = DRLC_SUCC;
    // pstSduReorderList = &(pstAmItem->stReorderList);
    U8* pucData = NULL;
    U32 ulDataLen = 0;
    U16 usSn = pstAmItem->usVRR;
    /****************顺序接收*********************/
    U16 ret = am_pdu_in_order(usSn, pucData, ulDataLen, pstAmItem, NULL);
    return ret;
}

void am_dummy_proc_data_tick(AM_REORDER_ITEM_S* pRlcContext){
    AM_DUMMY_PROC_CNXT_S* dummyProc = &(pRlcContext->stDummyProcVar);
    if (dummyProc->runFlag == AM_DUMMY_PROC_FALSE){
        return;
    }
    dummyProc->tickCntr++;
    if(dummyProc->tickCntr >= dummyProc->tickTh){
        pl_log(ERR, "%s: push dummy sdu to init src id: %d, tickCntr: %d", __FUNCTION__, pRlcContext->ucSourceNodeId, dummyProc->tickCntr);
        am_reorder_data_proc_dummy_data(pRlcContext);
        dummyProc->tickCntr = 0;
    }
    return;
}

void  am_dummy_proc_ctrl_tick(AM_REORDER_ITEM_S* pRlcContext){
    if (pRlcContext->stDummyProcVar.runFlag == AM_DUMMY_PROC_FALSE){
        pRlcContext->stDummyProcVar.runFlag = AM_DUMMY_PROC_TRUE;
        pRlcContext->stDummyProcVar.tickCntr= 0;  // start from 0, inc every tickTh of 10ms-ticks 
        pRlcContext->stDummyProcVar.tickTh  = 2;  // current threshold is 80ms
        pl_log(ERR, "%s: AM DummyProc ON, Init src id: %d", __FUNCTION__, pRlcContext->ucSourceNodeId);
    }
    return;
}
#endif
#ifdef __cplusplus
}
#endif
