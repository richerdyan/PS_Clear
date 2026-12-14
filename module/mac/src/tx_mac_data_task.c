#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "psinterface.h"
#include   "tx_mac_task.h"
#include   "pl_log.h"
#include   "mac_common.h"
#include   "mac_rlc_common.h"
#include   "cipher.h"
#include   "cipher_key.h"
#include   "tx_mac_data_task.h"
#include   "rx_mac_task.h"

#undef   THIS_MODULE
#define THIS_MODULE           MODULE_TXMAC


#ifdef PC_TEST
static unsigned int TTC_getSleepTTCCounterValue(void){return 0;}
#endif

cipherRingBuffer_t  g_encryUmSduPendingList[MAX_NODE_NUM][CIPHER_DATA_PRIORITY_LEVEL_MAX] = {0};
cipherRingBuffer_t  g_decryUmSduPendingList[CIPHER_DATA_PRIORITY_LEVEL_MAX] = {0};
//cipherRingBuffer_t  g_decryThenEncryUmSduPendingList = {0};

cipherDataSduInfo_t g_encryUmSduPendingListBuffers[MAX_NODE_NUM][CIPHER_DATA_PRIORITY_LEVEL_MAX][SDU_CIPHER_ENCRY_PENDING_LIST_LEN] = {0};
cipherDataSduInfo_t g_decryUmSduPendingListBuffers[CIPHER_DATA_PRIORITY_LEVEL_MAX][SDU_CIPHER_DECRY_PENDING_LIST_LEN] = {0};
//cipherDataSduInfo_t g_decryThenEncryUmSduPendingListBuffers[SDU_CIPHER_DECRY_PENDING_LIST_LEN] = {0};

cipherRingBuffer_t  g_encryAmSduPendingList[MAX_NODE_NUM][CIPHER_DATA_PRIORITY_LEVEL_MAX];
cipherRingBuffer_t  g_decryAmSduPendingList[CIPHER_DATA_PRIORITY_LEVEL_MAX];
//cipherRingBuffer_t  g_decryThenEncryAmSduPendingList;

cipherDataSduInfo_t g_encryAmSduPendingListBuffers[MAX_NODE_NUM][CIPHER_DATA_PRIORITY_LEVEL_MAX][SDU_CIPHER_ENCRY_PENDING_LIST_LEN] = {0};
cipherDataSduInfo_t g_decryAmSduPendingListBuffers[CIPHER_DATA_PRIORITY_LEVEL_MAX][SDU_CIPHER_DECRY_PENDING_LIST_LEN] = {0};
//cipherDataSduInfo_t g_decryThenEncryAmSduPendingListBuffers[SDU_CIPHER_DECRY_PENDING_LIST_LEN] = {0};

extern dmacContext_t            g_stDmacContext;
extern txMacSduStatistics_t     g_txMacSduStatistics;

cipherEncryRingPollingCtx_t g_cipherEncryRingPollingCtx[CIPHER_DATA_PRIORITY_LEVEL_MAX] = {0};

u32 calcTxMacDataSduCnt()
{
    u32 cipherSduCnt = 0;
    int i = 0;
    int j = 0;

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        for(j = 0; j < CIPHER_DATA_PRIORITY_LEVEL_MAX; j++)
        {
            cipherSduCnt += cipher_ring_buffer_count(&g_encryUmSduPendingList[i][j]);
            cipherSduCnt += cipher_ring_buffer_count(&g_encryAmSduPendingList[i][j]);            
        }
    }

    for(i = 0; i < CIPHER_DATA_PRIORITY_LEVEL_MAX; i++)
    {        
        cipherSduCnt += cipher_ring_buffer_count(&g_decryUmSduPendingList[i]);
        cipherSduCnt += cipher_ring_buffer_count(&g_decryAmSduPendingList[i]);
    }

    plLog(INF, "calcTxMacDataSduCnt occupySduCnt %d\n", cipherSduCnt);

    return cipherSduCnt;
}
int push_elem_to_cipher_ring_buffer(cipherRingBuffer_t *pRingBuffer, cipherDataSduInfo_t *pElemData)
{
    u32 tail = 0;
    cipherDataSduInfo_t *pCipherSduData = NULL;

    if(NULL == pRingBuffer || NULL == pElemData)
    {
        return -1;
    }
    
    tail = pRingBuffer->tail;

    pCipherSduData = &pRingBuffer->elem[tail];
    
    memcpy(pCipherSduData, pElemData, sizeof(cipherDataSduInfo_t));
    
    pRingBuffer->tail = (tail + 1) % pRingBuffer->capacity;
    
    return 0;
    
}


cipherDataSduInfo_t *pop_elem_from_cipher_ring_buffer(cipherRingBuffer_t *pRingBuffer)
{
    cipherDataSduInfo_t  *sduInfo = NULL;
    
    if(cipher_ring_buffer_isEmpty(pRingBuffer))
    {
        return NULL;
    }

    sduInfo = &pRingBuffer->elem[pRingBuffer->head];
    pRingBuffer->head = (pRingBuffer->head + 1) % pRingBuffer->capacity;
    return sduInfo;
}

int cipher_ring_buffer_init(cipherRingBuffer_t *pRingBuffer, u16 capacity, cipherDataSduInfo_t *pCipherSduInfo)
{
    if(NULL == pRingBuffer || NULL == pCipherSduInfo)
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

    pRingBuffer->mask = capacity - 1;
    
    pRingBuffer->elem = pCipherSduInfo;

    return 0;
}
#if 0
int addSduToDecryThenEncryRingBuffer(u32 sduType, u32 encryNodeId, u32 decryNodeId, tDataSduInfo *SduData)
{
    cipherRingBuffer_t  *decryThenEncrySduPendingList = NULL;
    cipherDataSduInfo_t *cipherDataSduInfo = NULL;
    u32 tail = 0;

    if(NULL == SduData)
    {
        return -1;
    }

    if(SDU_TYPE_UM_DATA == sduType)
    {
        decryThenEncrySduPendingList = &g_decryThenEncryUmSduPendingList;    
    }
    else
    {
        decryThenEncrySduPendingList = &g_decryThenEncryAmSduPendingList;            
    }
    
    if(cipher_ring_buffer_isFull(decryThenEncrySduPendingList))
    {
        return -1;
    }

    tail = decryThenEncrySduPendingList->tail;

    cipherDataSduInfo = &decryThenEncrySduPendingList->elem[tail];

    cipherDataSduInfo->sduType = sduType;
    cipherDataSduInfo->sduCipherType = SDU_CIPHER_TYPE_DECRY_THEN_ENCRY;
    cipherDataSduInfo->encryNodeId = encryNodeId;
    cipherDataSduInfo->encryCipherInfo = SDU_CIPHER_INFO_TEST;
    cipherDataSduInfo->decryNodeId = decryNodeId;
    cipherDataSduInfo->decryCipherInfo = SDU_CIPHER_INFO_TEST;
    
    memcpy(&cipherDataSduInfo->sduDataInfo, SduData, sizeof(tDataSduInfo));

    plLog(DBG, "addSduToEncryRingBuffer sduType %d tail %d decryNodeId %d encryNodeId %d srcId %d, dstId %d", 
        sduType, decryThenEncrySduPendingList->tail, decryNodeId, encryNodeId,
        cipherDataSduInfo->sduDataInfo.initSrcID, cipherDataSduInfo->sduDataInfo.initDestID);

    decryThenEncrySduPendingList->tail = (tail + 1) % decryThenEncrySduPendingList->capacity;

    return 0;
}
#endif

u32 sdu_data_encry(u32 sduType, u32 sduPriorityLevel, cipherRingBuffer_t *cipherRingBuffer, u32 maxEncrySduCnt)
{
    u32 i = 0;
    u32 actEncrySduCnt = 0;
    cipherDataSduInfo_t *cipherSduData = NULL;    
    u8 dstNodeId = 0;
#ifndef WIN32    
    u8 *pCipherKey = NULL;
    u32 cipherCount;
    CipherCommand cipherCmd;    
    u16 entryBaseValue = 0;
#endif

    for(i = 0; i < maxEncrySduCnt; i++)
    {
        if(cipher_ring_buffer_isEmpty(cipherRingBuffer))
        {
            break;
        }
    
        cipherSduData = &cipherRingBuffer->elem[cipherRingBuffer->head];

        dstNodeId = cipherSduData->sduDataInfo.initDestID;

        if(fixSduPriorityRxRingBuffiIsFull(sduType, dstNodeId, sduPriorityLevel))
        {
            break;
        }

#ifndef WIN32
#if CIPHER_DEBUG
        pCipherKey = (u8*) get_cipher_key((unsigned char)cipherSduData->encryNodeId);

        entryBaseValue = cipher_generate_base(
                            (cipherSduData->sduDataInfo.initSrcID << 8  | cipherSduData->sduDataInfo.initDestID),
                            (cipherSduData->sduDataInfo.initDestID << 8 | cipherSduData->sduDataInfo.initSrcID)
                            );
        
        cipherCount = cipher_complex_convert(entryBaseValue, cipherSduData->encryCipherInfo);
        
        SetKey(AES, 3, (unsigned char*)pCipherKey, 16);
        
        crypto_cfg(&cipherCmd, 
                  (unsigned int *)cipherSduData->sduDataInfo.pucPayload, (unsigned int *)cipherSduData->sduDataInfo.pucPayload,
                  cipherSduData->sduDataInfo.payloadLen,AES, 0,3,
                  cipherSduData->encryNodeId,cipherCount);
        
        CipherDecipherEEA2_HW(&cipherCmd,1);
#endif
#endif
#if TX_MAC_DEBUG
        plLog(INF, "sdu_data_encry cipher sduType %d sduPriorityLevel %d nodeId %d entryBaseValue %d cipherInfo %d cipherCount %d pSDU %p payloadLen %d", 
            sduType, sduPriorityLevel, cipherSduData->encryNodeId, entryBaseValue, cipherSduData->encryCipherInfo, cipherCount, 
            cipherSduData->sduDataInfo.pucPayload, cipherSduData->sduDataInfo.payloadLen);
#endif

#if TX_MAC_HIGH_DEBUG
        if(sduPriorityLevel == DATA_PRIORITY_LEVEL_0)
        {
            plLog(INF, "sdu_data_encry cipher sduType %d sduPriorityLevel %d nodeId %d cipherInfo %d cipherCount %d pSDU %p payloadLen %d", 
                sduType, sduPriorityLevel, cipherSduData->encryNodeId, cipherSduData->encryCipherInfo, cipherCount, 
                cipherSduData->sduDataInfo.pucPayload, cipherSduData->sduDataInfo.payloadLen);
        }
#endif
    
        if(0 != addEncrySduDataToSduPendingList(dstNodeId, sduType, sduPriorityLevel, &cipherSduData->sduDataInfo))
        {        
            break;
        }
        
        cipherRingBuffer->head = (cipherRingBuffer->head + 1) % cipherRingBuffer->capacity;

#if TX_MAC_DEBUG
        plLog(INF, "sdu_data_encry cipherringbuffer head %d  ", cipherRingBuffer->head);
#endif
        
        actEncrySduCnt++;
    }

    plLog(DBG, "sdu_data_encry actEncrySduCnt %d ", actEncrySduCnt);
    
    return actEncrySduCnt;
}

u32 sdu_data_decry(cipherRingBuffer_t *cipherRingBuffer, u32 maxDecrySduCnt)
{
    u32 i = 0;
    u32 actEncrySduCnt = 0;
    cipherDataSduInfo_t *cipherSduData = NULL;

    u16  myNodeId = (u16)get_own_node_id();
#ifndef WIN32     
    u8 *pCipherKey;
    u32 cipherCount;
    CipherCommand cipherCmd;
    u16 detryBaseValue = 0;
#endif
    for(i = 0; i < maxDecrySduCnt; i++)
    {
        if(cipher_ring_buffer_isEmpty(cipherRingBuffer))
        {
            break;
        }
        
        cipherSduData = &cipherRingBuffer->elem[cipherRingBuffer->head];
        
#ifndef WIN32  
        pCipherKey = get_cipher_key((unsigned char)myNodeId);

        detryBaseValue = cipher_generate_base(((cipherSduData->decrySdudataInfo.srcNodeId << 8) | myNodeId), ((myNodeId << 8) | cipherSduData->decrySdudataInfo.srcNodeId));
        

        cipherCount =  cipher_complex_convert(detryBaseValue, cipherSduData->decryCipherInfo);
        
        SetKey(AES, 4, (unsigned char*)pCipherKey, 16);
        
        crypto_cfg(&cipherCmd, (unsigned int *)cipherSduData->decrySdudataInfo.pucPayload, (unsigned int *)cipherSduData->decrySdudataInfo.pucPayload,cipherSduData->decrySdudataInfo.payloadLen,AES, 1,4,myNodeId,cipherCount);


        CipherDecipherEEA2_HW(&cipherCmd,1);
        
        hal_DCacheInvalidateRange((void *)cipherSduData->decrySdudataInfo.pucPayload, (u32)cipherSduData->decrySdudataInfo.payloadLen);

        //rx_send_sdu_to_app(cipherSduData->decrySdudataInfo.pucPayload, cipherSduData->decrySdudataInfo.payloadLen, cipherSduData->decrySdudataInfo.srcNodeId, cipherSduData->sduType, cipherSduData->decrySdudataInfo.srcSn);
        rx_save_sdu_to_pending_list(cipherSduData->decrySdudataInfo.pucPayload, cipherSduData->decrySdudataInfo.payloadLen, cipherSduData->decrySdudataInfo.srcNodeId, cipherSduData->sduType, cipherSduData->decrySdudataInfo.srcSn);

#endif     
        plLog(DBG,"sdu_data_decry: srcNodeId %d dstNodeId %d sduType %d srcSn %d", 
            cipherSduData->decrySdudataInfo.srcNodeId, myNodeId, cipherSduData->sduType, cipherSduData->decrySdudataInfo.srcSn);

        cipherRingBuffer->head = (cipherRingBuffer->head + 1) % cipherRingBuffer->capacity;

        actEncrySduCnt++;
    }
    
    if(0 != g_stDmacContext.pendingSduToApp[nodeIdToIndex(cipherSduData->decrySdudataInfo.srcNodeId)].sduNum){
        rx_send_pending_sdu_to_app(cipherSduData->decrySdudataInfo.srcNodeId);
    }

    return actEncrySduCnt;
}

u32 sdu_data_decryThenEncry(cipherRingBuffer_t *cipherRingBuffer, u32 maxDecryThenEncrySduCnt)
{
    u32 i = 0;
    u32 actEncrySduCnt = 0;
    cipherDataSduInfo_t *cipherSduData = NULL;    
#ifndef WIN32
    CipherCommand cipherCmd;
    u8 *pCipherKey = NULL;
    u32 cipherCount;
#endif
//    u8 dstNodeId = 0;

    if(cipher_ring_buffer_isEmpty(cipherRingBuffer))
    {
        return 0;
    }

    for(i = 0; i < maxDecryThenEncrySduCnt; i++)
    {
        cipherSduData = &cipherRingBuffer->elem[cipherRingBuffer->head];

#ifndef WIN32

        pCipherKey = (u8*) get_cipher_key((unsigned char)cipherSduData->decryNodeId);
        cipherCount = (((u32)(cipherSduData->decryCipherInfo))<<20) | (((u32)(cipherSduData->decryCipherInfo))<<10) | (((u32)(cipherSduData->decryCipherInfo)));
        
        SetKey(AES, 4, (unsigned char*)pCipherKey, 16);
        crypto_cfg(&cipherCmd, 
                   (unsigned int *)cipherSduData->sduDataInfo.pucPayload, (unsigned int *)cipherSduData->sduDataInfo.pucPayload,
                   cipherSduData->sduDataInfo.payloadLen,AES, 0,4,
                   cipherSduData->decryNodeId,cipherCount);
        CipherDecipherEEA2_HW(&cipherCmd,1);
        
        pCipherKey = (u8*) get_cipher_key((unsigned char)cipherSduData->encryNodeId);
        cipherCount = (((u32)(cipherSduData->encryCipherInfo))<<20) | (((u32)(cipherSduData->encryCipherInfo))<<10) | (((u32)(cipherSduData->encryCipherInfo)));

        SetKey(AES, 3, (unsigned char*)pCipherKey, 16);
        crypto_cfg(&cipherCmd, 
                  (unsigned int *)cipherSduData->sduDataInfo.pucPayload, (unsigned int *)cipherSduData->sduDataInfo.pucPayload,
                  cipherSduData->sduDataInfo.payloadLen,AES, 0,3,
                  cipherSduData->encryNodeId,cipherCount);
        CipherDecipherEEA2_HW(&cipherCmd,1); 
#endif

//        osalBytePut(cipherSduData->sduDataInfo.pucPayload);
        
        cipherRingBuffer->head = (cipherRingBuffer->head + 1) % cipherRingBuffer->capacity;

        actEncrySduCnt++;

    }

    return actEncrySduCnt;
}

void cipher_encry_sdu_pri_data_hdl(u32 sduDataPri, u32 maxCipherCount, u32 *cipherUmSduCnt, u32 *cipherAmSduCnt)
{
    u8  nodeIdx  = 0;
    int startNodeIdx = g_cipherEncryRingPollingCtx[sduDataPri].curNodeIdx;
    
    for (int i = 0; i < MAX_NODE_NUM; i++)
    {
        nodeIdx = (startNodeIdx + i) % MAX_NODE_NUM;

        if(g_cipherEncryRingPollingCtx[sduDataPri].totalRingPriSduCnt[nodeIdx].pushSduCnt > 
           g_cipherEncryRingPollingCtx[sduDataPri].totalRingPriSduCnt[nodeIdx].popSduCnt)
        {
            if(!cipher_ring_buffer_isEmpty(&g_encryUmSduPendingList[nodeIdx][sduDataPri]))
            {
                *cipherUmSduCnt += sdu_data_encry(SDU_TYPE_UM_DATA, sduDataPri, &g_encryUmSduPendingList[nodeIdx][sduDataPri], maxCipherCount);
                g_cipherEncryRingPollingCtx[sduDataPri].totalRingPriSduCnt[nodeIdx].popSduCnt += (*cipherUmSduCnt);

            }

            if(!cipher_ring_buffer_isEmpty(&g_encryAmSduPendingList[nodeIdx][sduDataPri]))
            {
                *cipherAmSduCnt += sdu_data_encry(SDU_TYPE_AM_DATA, sduDataPri, &g_encryAmSduPendingList[nodeIdx][sduDataPri], maxCipherCount);
                g_cipherEncryRingPollingCtx[sduDataPri].totalRingPriSduCnt[nodeIdx].popSduCnt += (*cipherAmSduCnt);
            }

            g_cipherEncryRingPollingCtx[sduDataPri].curNodeIdx = (nodeIdx + 1) % MAX_NODE_NUM;
            
            break;
        }
    }

    return;
}

void cipher_encry_sdu_data_hdl(u32 maxCipherSduNum)
{
    u32 cipherUmSduCnt = 0;
    u32 cipherAmSduCnt = 0;

	//unsigned int ttc = TTC_getSleepTTCCounterValue();

    for(int i = 0; i < CIPHER_DATA_PRIORITY_LEVEL_MAX; i++)
    {
        cipherUmSduCnt = 0;
        cipherAmSduCnt = 0;
        
        cipher_encry_sdu_pri_data_hdl(i, maxCipherSduNum, &cipherUmSduCnt, &cipherAmSduCnt);

        if(cipherUmSduCnt || cipherAmSduCnt){
            g_txMacSduStatistics.cipherCnt.encryCnt[0] += cipherUmSduCnt;
            g_txMacSduStatistics.cipherCnt.encryCnt[1] += cipherAmSduCnt;
        }

    }

/*
	unsigned int ttc_1 = TTC_getSleepTTCCounterValue();
    unsigned int delta_ttc1 = 0;
    
    if(ttc_1 >= ttc)
    {
        delta_ttc1 = ttc_1 - ttc;
    }
    else
    {
    
        delta_ttc1 = 0xFFFFFFFF - ttc + ttc_1;
    }

    if(cipherUmSduCnt || cipherAmSduCnt)
    {
        plLog(INF, "%s delta_ttc_is: ttc1 %d  cipherUmSduCnt %d cipherAmSduCnt %d\n", __func__, delta_ttc1, cipherUmSduCnt,cipherAmSduCnt );
    }

    //plLog(INF, "sdu_data_cipher_hdl ####2222 g_entrySduCnt %d cipherSduCnt %d", g_entrySduCnt, cipherSduCnt);
*/
    

    
    return;

}

void cipher_decry_sdu_data_hdl(u32 maxCipherSduNum)
{
    u32 cipherUmSduCnt = 0;
    u32 cipherAmSduCnt = 0;
    int i = 0;

    for(i = 0; i < CIPHER_DATA_PRIORITY_LEVEL_MAX; i++)
    {
        if(!cipher_ring_buffer_isEmpty(&g_decryUmSduPendingList[i]))
        {
            cipherUmSduCnt += sdu_data_decry( &g_decryUmSduPendingList[i], maxCipherSduNum);
        }
        
        if(!cipher_ring_buffer_isEmpty(&g_decryAmSduPendingList[i]))
        {
            cipherAmSduCnt += sdu_data_decry( &g_decryAmSduPendingList[i], maxCipherSduNum);
        }
    }
    
    if(cipherUmSduCnt || cipherAmSduCnt){
        g_txMacSduStatistics.cipherCnt.decryCnt[0] += cipherUmSduCnt;
        g_txMacSduStatistics.cipherCnt.decryCnt[1] += cipherAmSduCnt;
    }
    //plLog(INF, "sdu_data_cipher_decry_hdl_new: cipherUmSduCnt %d cipherAmSduCnt %d\n", cipherUmSduCnt,cipherAmSduCnt );


    return;

}

void txMacDataTaskInit()
{
    int i = 0;
    int j = 0;
    memset(&g_encryUmSduPendingListBuffers, 0, sizeof(g_encryUmSduPendingListBuffers));
    memset(&g_decryUmSduPendingListBuffers, 0, sizeof(g_decryUmSduPendingListBuffers));
//    memset(&g_decryThenEncryUmSduPendingListBuffers, 0, sizeof(g_decryThenEncryUmSduPendingListBuffers));

    memset(&g_encryAmSduPendingListBuffers, 0, sizeof(g_encryAmSduPendingListBuffers));
    memset(&g_decryAmSduPendingListBuffers, 0, sizeof(g_decryAmSduPendingListBuffers));
//    memset(&g_decryThenEncryAmSduPendingListBuffers, 0, sizeof(g_decryThenEncryAmSduPendingListBuffers));

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        for(j = 0; j < CIPHER_DATA_PRIORITY_LEVEL_MAX; j++)
        {
            cipher_ring_buffer_init(&g_encryUmSduPendingList[i][j], SDU_CIPHER_ENCRY_PENDING_LIST_LEN, &g_encryUmSduPendingListBuffers[i][j][0]);
            cipher_ring_buffer_init(&g_encryAmSduPendingList[i][j], SDU_CIPHER_ENCRY_PENDING_LIST_LEN, &g_encryAmSduPendingListBuffers[i][j][0]);
        }          
    }

    for(i = 0; i < CIPHER_DATA_PRIORITY_LEVEL_MAX; i++)
    {
        cipher_ring_buffer_init(&g_decryUmSduPendingList[i], SDU_CIPHER_DECRY_PENDING_LIST_LEN, &g_decryUmSduPendingListBuffers[i][0]);
        cipher_ring_buffer_init(&g_decryAmSduPendingList[i], SDU_CIPHER_DECRY_PENDING_LIST_LEN, &g_decryAmSduPendingListBuffers[i][0]);
    }    

    memset(g_cipherEncryRingPollingCtx, 0, sizeof(g_cipherEncryRingPollingCtx));
    
    return;
}

void rlsPayloadInCipherRingBuffer(cipherRingBuffer_t *pRingBuffer)
{   
    u16 index = pRingBuffer->head;

    while(index != pRingBuffer->tail)
    {
        if(pRingBuffer->elem[index].sduDataInfo.pucPayload)
        {
            osalBlockPutApi((void*)pRingBuffer->elem[index].sduDataInfo.pucPayload, __func__,__LINE__);
            pRingBuffer->elem[index].sduDataInfo.pucPayload = NULL;
        }

        index = (index + 1) % pRingBuffer->capacity;
    }
    
    if(pRingBuffer->elem[pRingBuffer->tail].sduDataInfo.pucPayload)
    {
        osalBlockPutApi((void*)pRingBuffer->elem[pRingBuffer->tail].sduDataInfo.pucPayload, __func__,__LINE__);
        pRingBuffer->elem[pRingBuffer->tail].sduDataInfo.pucPayload = NULL;
    }
    
    return;
    
}

void whiteBoxTestInitDataTask(void)
{
    u16 i = 0;
    u16 j = 0;

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        for(j = 0; j < CIPHER_DATA_PRIORITY_LEVEL_MAX; j++)
        {
            rlsPayloadInCipherRingBuffer(&g_encryUmSduPendingList[i][j]);
            
            rlsPayloadInCipherRingBuffer(&g_encryAmSduPendingList[i][j]);

        }
    }
   
    memset(&g_encryUmSduPendingListBuffers, 0, sizeof(g_encryUmSduPendingListBuffers));
    memset(&g_encryAmSduPendingListBuffers, 0, sizeof(g_encryAmSduPendingListBuffers));

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        for(j = 0; j < CIPHER_DATA_PRIORITY_LEVEL_MAX; j++)
        {
            cipher_ring_buffer_init(&g_encryUmSduPendingList[i][j], SDU_CIPHER_ENCRY_PENDING_LIST_LEN, &g_encryUmSduPendingListBuffers[i][j][0]);
            cipher_ring_buffer_init(&g_encryAmSduPendingList[i][j], SDU_CIPHER_ENCRY_PENDING_LIST_LEN, &g_encryAmSduPendingListBuffers[i][j][0]);
        }
    }

    memset(&g_cipherEncryRingPollingCtx, 0, sizeof(g_cipherEncryRingPollingCtx));
    
    plLog(INF,"whiteBoxTestInitDataTask");

    return;
}

void nbrNodeOfflineRstCipher(u8 nodeId)
{
    /*
     * @note Current limitation of cipher list implementation:
     *       The encry/decry list is not partitioned by nodeID, which results in the inability to 
     *       specifically clear the cipher list entries corresponding to an offline neighbor node.
     */

	/* NOTE: has encryed mac sdu but never been sent to peer, sill could be sent again  after mac layer has reestablished with peer
	 * so no need to delete the cached encryed sdu buffer.
	 * TO the mac sdu that has been decryted, it should directly deliver to upper layer. */
	
    u8 j = 0,idx ;
	if(nodeId == 0)
		return;
#ifdef WIN32
	idx = getNodeIdx(nodeId);
#else
	idx = getNodeIdx(nodeId, __func__, __LINE__);
#endif

    for(j = 0; j < CIPHER_DATA_PRIORITY_LEVEL_MAX; j++)
    {
        rlsPayloadInCipherRingBuffer(&g_encryUmSduPendingList[idx][j]);
        
        rlsPayloadInCipherRingBuffer(&g_encryAmSduPendingList[idx][j]);

    }
    return;
}

int cipherRingBuffiIsNull(SDU_TYPE_E sduType, u8 dstNodeId, u32 sduDataPriority)
{
    cipherRingBuffer_t  *encrySduPendingList = NULL;

#ifdef WIN32
    u8 nextHopNodeId = dstNodeId;
    u8 nextHopNodeIdx = getNodeIdx(nextHopNodeId);
#else
    u8 nextHopNodeId = getNextHopNodeId(dstNodeId);
    u8 nextHopNodeIdx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

    if(sduType == SDU_TYPE_UM_DATA)
    {
        encrySduPendingList = &g_encryUmSduPendingList[nextHopNodeIdx][sduDataPriority];
    }
    else
    {
        encrySduPendingList = &g_encryUmSduPendingList[nextHopNodeIdx][sduDataPriority];
    }

    return  cipher_ring_buffer_isFull(encrySduPendingList);
    
}


int addNewSduDataToEncrySduPendingList(u8 dstNodeId, SDU_TYPE_E sduType, u8 dataType, u8 sduDataPriority, u16 length, u8* pSDU)
{
    cipherRingBuffer_t  *encrySduPendingList = NULL;
    cipherDataSduInfo_t newCipherSduInfo = {0};
    u8 myNodeId = get_own_node_id();
    u8 encryCipherInfo = 0;

#ifdef WIN32
    u8 nextHopNodeId = dstNodeId;
    u8 dstNodeIdx = getNodeIdx(nextHopNodeId);
#else
    u8 nextHopNodeId = getNextHopNodeId(dstNodeId);
    u8 dstNodeIdx = getNodeIdx(nextHopNodeId, __func__, __LINE__);
#endif

    if(0 == nextHopNodeId)
    {
        plLog(INF, "[%s:%d] oneHopMap:%lx; connectMap[%d]:%lx; initTargetNodeId:%d; nextHopNodeId:%d \n",
                   __func__, __LINE__, get_neighbour_list()->nListFor1HopMap, myNodeId, 
                   get_topology()->connectMap[myNodeId - 1], dstNodeId, nextHopNodeId);     
        return -1;
    }

    if(SDU_TYPE_UM_DATA == sduType)
    {
        encrySduPendingList = &g_encryUmSduPendingList[dstNodeIdx][sduDataPriority];
    }
    else if(SDU_TYPE_AM_DATA == sduType)
    {
        encrySduPendingList = &g_encryAmSduPendingList[dstNodeIdx][sduDataPriority];            
    }
    else
    {
        plLog(ERR, "add cipher encry sdu err (dstNodeId %d sduType %d sduPriority %d)", dstNodeId, sduType, sduDataPriority);    
        return -1;
    }
    
    if (cipher_ring_buffer_isFull(encrySduPendingList))
    {
        plLog(DBG, "add cipher encry sdu ring buff (dstNodeId %d sduType %d sduPriority %d head %d tail %d ) is full", 
            dstNodeId, sduType, sduDataPriority, encrySduPendingList->head, encrySduPendingList->tail);    
        return -1;
    }
    
    memset(&newCipherSduInfo, 0, sizeof(cipherDataSduInfo_t));
    
    encryCipherInfo = rand() & 0xFF;

    newCipherSduInfo.sduType = sduType;
    newCipherSduInfo.sduCipherType = SDU_CIPHER_TYPE_ENCRY;
    newCipherSduInfo.encryNodeId = dstNodeId;
    newCipherSduInfo.encryCipherInfo = encryCipherInfo;
#ifdef PC_TEST
    newCipherSduInfo.sduDataInfo.macIdOptFlag = 1;
#else
    newCipherSduInfo.sduDataInfo.macIdOptFlag = 0;
#endif
    newCipherSduInfo.sduDataInfo.initDestID = dstNodeId;
    newCipherSduInfo.sduDataInfo.initSrcID = get_own_node_id();
    newCipherSduInfo.sduDataInfo.routeHopMax = 0;
    newCipherSduInfo.sduDataInfo.routeHopRemains = 0;
    newCipherSduInfo.sduDataInfo.priority = sduDataPriority;
    newCipherSduInfo.sduDataInfo.cipherFlag = 1;
    newCipherSduInfo.sduDataInfo.cipherInfo = encryCipherInfo;
    newCipherSduInfo.sduDataInfo.payloadLen = length;
    newCipherSduInfo.sduDataInfo.pucPayload = pSDU;
    newCipherSduInfo.sduDataInfo.dataType = dataType;

#if TX_MAC_DEBUG
    plLog(INF, "new sdu to cipher ring buffer dstNodeId %d sduType %d sduPriority %d encryCipherInfo %d pSDU %p payloadLen %d", 
        dstNodeId, sduType, sduDataPriority, newCipherSduInfo.encryCipherInfo, pSDU, length);
#endif

#if TX_MAC_HIGH_DEBUG
    if(sduDataPriority == DATA_PRIORITY_LEVEL_0)
    {
        plLog(INF, "new sdu to cipher ring buffer dstNodeId %d sduType %d sduPriority %d encryCipherInfo %d pSDU %p payloadLen %d", 
            dstNodeId, sduType, sduDataPriority, newCipherSduInfo.encryCipherInfo, pSDU, length);
    }
#endif

    if(0 != push_elem_to_cipher_ring_buffer(encrySduPendingList, &newCipherSduInfo))
    {
        return -1;
    }

#if TX_MAC_DEBUG
    plLog(INF,"add new sduData to cipherRingBuffer: initSrcID %d initDestID %d sduType %d sduPriority %d sduLen %d tail %d",
                get_own_node_id(), dstNodeId, sduType, sduDataPriority, length, encrySduPendingList->tail);
#endif

#if TX_MAC_HIGH_DEBUG
    if(sduDataPriority == DATA_PRIORITY_LEVEL_0)
    {
        plLog(INF,"add new sduData to cipherRingBuffer: initSrcID %d initDestID %d sduType %d sduPriority %d sduLen %d tail %d",
                    get_own_node_id(), dstNodeId, sduType, sduDataPriority, length, encrySduPendingList->tail);
    }
#endif

    g_cipherEncryRingPollingCtx[sduDataPriority].totalRingPriSduCnt[dstNodeIdx].pushSduCnt++;


    return 0;
}

void addNewSduDataToDecrySduPendingList(U8* pucPayload, U16 usSdulen, U8 ucSourceNodeId, U8 ucDataType, u8 ucPriority, u16 srcSn, u8 decryInfo)
{
    cipherRingBuffer_t  *decrySduPendingList = NULL;
    cipherDataSduInfo_t  newCipherSduInfo    = {0};
    
    if(RLC_UM_MODE == ucDataType)
    {
        decrySduPendingList = &g_decryUmSduPendingList[ucPriority];
    }
    else if(RLC_AM_MODE == ucDataType)
    {
        decrySduPendingList = &g_decryAmSduPendingList[ucPriority];
    }
    else
    {
        rxMacMemoryRelease(pucPayload);
        
        plLog(ERR, "add cipher decry sdu err (sourceNodeId %d sduType %d srcSn %d)", ucSourceNodeId, ucDataType, srcSn);    

        return;
            
    }
    
    if (cipher_ring_buffer_isFull(decrySduPendingList))
    {
        rxMacMemoryRelease(pucPayload);
        
        plLog(ERR, "add cipher dncry sdu ring buff (sourceNodeId %d sduType %d srcSn %d head %d tail %d capacity %d) is full", 
            ucSourceNodeId, ucDataType, srcSn, decrySduPendingList->head, decrySduPendingList->tail, decrySduPendingList->capacity);    
        return;
    }

    newCipherSduInfo.sduType         = ucDataType;
    newCipherSduInfo.sduCipherType   = SDU_CIPHER_TYPE_DECRY;
    newCipherSduInfo.decryCipherInfo = decryInfo;

    newCipherSduInfo.decrySdudataInfo.srcNodeId  = ucSourceNodeId;
    newCipherSduInfo.decrySdudataInfo.srcSn      = srcSn;
    newCipherSduInfo.decrySdudataInfo.pucPayload = pucPayload;
    newCipherSduInfo.decrySdudataInfo.payloadLen = usSdulen;

    
    if(0 != push_elem_to_cipher_ring_buffer(decrySduPendingList, &newCipherSduInfo))
    {
        rxMacMemoryRelease(pucPayload);
        
        plLog(ERR, "push elem to_cipher ring_buffer err (sourceNodeId %d sduType %d srcSn %d)", ucSourceNodeId, ucDataType, srcSn);
        
        return;
    }

    
    plLog(DBG,"add new sduData to detry cipherRingBuffer: sourceNodeId %d sduType %d srcSn %d head %d tail %d ",
        ucSourceNodeId, ucDataType, srcSn, decrySduPendingList->head, decrySduPendingList->tail);

    return;
}

void txMacDataEntryMSg(u16       msgId)
{
    if(!cipherMode)
    {
        return;
    }
    
    if(txMacDataQ.tx_queue_enqueued >= 2)
    {
        return;
    }
    
    ps_SendMsg(L1C_TASK_ID, msgId, MAC_TX_DATA_TASK_ID, NULL, 0);

    return;
}


VOID txMacDataTaskEntry(ul32 taskInPara)
{
    THREAD_STATS_INIT;
    u32 status;
    msg_head_struct_t msg = { 0 };

    txMacDataTaskInit();

    /* txMactask */
    while (1)
    {
        extern BOOL g_TxMacDataTaskOn;
	    g_TxMacDataTaskOn = TRUE;
        status = osalQueuePend(&txMacDataQ, &msg);
		THREAD_STATS_ENTER(taskInPara-1);
        //plLog(INF,"Task %d: eveFlag status:= %d \n", taskInPara, status);
        if (status == TX_SUCCESS)
        {
            if (msg.dstId == taskInPara)
            {
                switch (msg.msgId)
                {
                    case L1C_TXMACDATA_SDU_LONG_HDL_IND:
                        //plLog(ERR, "LONG g_sduCipherRunStatus %d! ", g_sduCipherRunStatus);                        
                        cipher_encry_sdu_data_hdl(MAX_SINGLE_SDU_DATA_CIPHER_NUM);
                        cipher_decry_sdu_data_hdl(MAX_SINGLE_SDU_DATA_CIPHER_NUM);
                        break;
                    case L1C_TXMACDATA_SDU_SHORT_HDL_IND:
                        //plLog(ERR, "SHORT g_sduCipherRunStatus %d! ", g_sduCipherRunStatus);                        
                        cipher_encry_sdu_data_hdl(MAX_SINGLE_SDU_DATA_CIPHER_NUM>>1);
                        cipher_decry_sdu_data_hdl(MAX_SINGLE_SDU_DATA_CIPHER_NUM>>1);
                        break;
                    case APP_TXMACDATA_WHITE_BOX_RESET_MAC:
                        whiteBoxTestInitDataTask();
                        break;
                    default:
                        break;
                }
                /*Receiver needs to free the msgBody block into block pool.  */
                if (msg.msgBody)
                {
                    status = osalBlockPutApi((void *)msg.msgBody, __func__, __LINE__);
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

