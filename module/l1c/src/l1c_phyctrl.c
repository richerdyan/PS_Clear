/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include "psinterface.h"
#include "l1c_common.h"
#include "utilities_def.h"
#include "l1_interface.h"
#include "l1c_phyctrl.h"
#include "l1c_txctrl.h"
#include "l1crx_task.h"
#include "node_infos_base.h"
#include "nw_sf_scheduler.h"
#include "ps_sw_config.h"
#include "intf_param_infos.h"
#ifndef WIN32
#include "hal_misc.h"
#endif

#ifndef WIN32
#include "nvm.h"
#include "dma.h"
#endif

#ifdef PC_TEST
#include   "l1drv.h"
#endif

#undef THIS_MODULE
#define THIS_MODULE               MODULE_L1C

static u8 bw_table[4]={25, 50, 100};/*5M,10M,15M*/

#ifdef ANTI_INTERFERE
u8  useInitMcsTx = 0;
u8  useInitMcsRx = 0;
extern signed short gaus_rssilist[13];
#endif
u32* g_SpecialPschBuffer[2];
#ifndef WIN32
Dma_Transfer g_harqDMAConfigPool = {0};
#endif

psch_rx_prescheinfo g_rxSourceNode[10] = {0};
extern Shared_Pdu_Buffer_Info  g_pdu_shared_ringbuffer[4];
extern Harq_tx_table g_harqinfo[MAX_NODE_NUM];
extern Harq_Feedback g_harqFeedback;
extern RF_Calibration_STRU_t *g_pRfConfig;
extern uint16_t g_rfPlatform;

extern channel_quality_detail g_meas_report_table[MAX_NODE_NUM];
extern pdu_recv g_pdu_recv_stat_table[MAX_NODE_NUM];
extern u8 global_max_mcs_control;
extern u32  getRbgBitmap(u8 bw_index,u8 isPbchSf);
extern u8 getPrbNumRaType0(u32 rbg_bitmap, u8 bw_index);
extern u8 getVrbNumStartRaType2(u16 riv, u8 ul_bw, u8* rb_start);
extern void txMacDataEntryMSg(u16       msgId);

extern unsigned char cipherMode;
/* this buffer is used to fill pdus when no valid harq id
    there are four case
        1, when harq enable, all valid harq id is inuse, choose invalid harq id, and use this buffer
        2, when harq disable, all data use this buffer
        3, beacon and control
        4, special psch
    other case use harq buffer to save pdus
    allocate when init, no need to free, 
    the bufferid is update by l1c every tx occation. no matter last bufferid had real been used
    l1c notice this adress to TX at n-4, and use the pdu data at n-3 */
u8 *g_sharedPduBuffer[4][2];//
extern u8 g_txPduPool[MAX_PDU_SIZE * 8];       ///< byte pool 6  for pdu
Harq_Slice g_harqSliceBuffer[TOTAL_NUM_OF_HARQ_SLICE_BUFF] = {0};
sliceAllocator_t g_harqSliceAllocator = {0};
harqFbWinCtrl_t g_harqFbWinCtrl[MAX_NODE_NUM] = {0};
harqFbWinCtrl_t g_harqFbWinCtrlDefault = {
    .winTxFb = 0x1,
    .winTxRe = 0x0,
    .winLen = 25,
    .fbTxFlg = 0,
    .reTxFlg = 0
};

l1c_phyctrl_t   l1c_phyctrl = {0};

/** tx power ctrl related **/
// target snr is q(16,2)
#define TPC_NODE_CAP_SNR_TARGET_DEFAULT (30<<2)
#define TPC_NODE_CAP_SNR_MAX (32<<2)
s16 g_tpcNodeCapSnr = 0;
l1cTxPwrCtrl_t g_l1cTxPwrCtrl;
l1cTpcManage_t g_l1cTpcMan;
#if L1_CTPC_EN
/* RX-side guard state is private so public TPC structures stay unchanged. */
static u64 g_ctpcLastAcceptedTick[MAX_NODE_NUM] = {0};
static BOOL g_ctpcLastAcceptedValid[MAX_NODE_NUM] = {0};
#endif

l1_mcs_statistic_t       g_l1_mcs_statistic_api[MAX_NODE_NUM] = {0};
l1_mcs_statistic_t       g_l1_mcs_statistic_internal[MAX_NODE_NUM] = {0};
l1_mcs_statistic_ctrl_t g_l1_mcs_statistic_ctrl = {0};
u32 g_l1HarqFbDbgTag[MAX_NODE_NUM] = {0};
extern u32 g_isrLocalTtcSnapShot;  // current subframe isr ttc counter, low 32-bit.

#ifdef COEXIST_OPTI_EN
l1cTickerConfigTimingAdjust_t  g_l1cTickerConfigTimingAdjust = {0};
l1c_coexist_nb_timing_t g_coexist_nb_timing = {0};
#endif
void initHarqFbWinCtrl(){
    for(u8 i = 0; i<MAX_NODE_NUM; i++){
        memcpy(&g_harqFbWinCtrl[i], &g_harqFbWinCtrlDefault, sizeof(harqFbWinCtrl_t));
    }
}

static inline u32 calcWindowMask(u8 winLen) {
    if (winLen == 0) return 0;
    if (winLen >= 32) return 0xFFFFFFFF;
    return (1U << winLen) - 1;
}

static void inline harqFbOpWinCtrlTick() {
    //handle winTxFb
    for (u8 i = 0; i < MAX_NODE_NUM; i++) {
        harqFbWinCtrl_t *pCtrl = &g_harqFbWinCtrl[i];
        if (pCtrl->winTxFb == 0 && !pCtrl->fbTxFlg) continue;
        
        u32 mask = calcWindowMask(pCtrl->winLen);
        pCtrl->winTxFb = (pCtrl->winTxFb << 1) & mask;
        
        if (pCtrl->fbTxFlg) {
            pCtrl->winTxFb |= 0x1;
            pCtrl->fbTxFlg = 0;
        }
    }
    //handle winTxRe
    for (u8 i = 0; i < MAX_NODE_NUM; i++) {
        harqFbWinCtrl_t *pCtrl = &g_harqFbWinCtrl[i];
        if (pCtrl->winTxRe == 0 && !pCtrl->reTxFlg) continue;
        
        u32 mask = calcWindowMask(pCtrl->winLen);
        pCtrl->winTxRe = (pCtrl->winTxRe << 1) & mask;
        
        if (pCtrl->reTxFlg) {
            pCtrl->winTxRe |= 0x1;
            pCtrl->reTxFlg = 0;
        }
    }
}
static BOOL inline harqFbOpWinDue(u8 tgtId){
    u8 index = tgtId-1;
    harqFbWinCtrl_t* pCtrl = &g_harqFbWinCtrl[index];
    return (pCtrl->winTxFb == 0);
}

static inline void setHarqFbWinCtrlTxFlg(u32 fb, u32 re, u8 tgtId, u32 fbMsk) {
    harqFbWinCtrl_t* pCtrl = g_harqFbWinCtrl;
    
    if (tgtId > 0 && tgtId <= MAX_NODE_NUM) {
        u8 index = tgtId - 1;
        pCtrl[index].fbTxFlg = fb;
        pCtrl[index].reTxFlg = re;
    } else {
        for (u8 i = 0; i < MAX_NODE_NUM; i++) {
            if(fbMsk & (1U << i)){
                pCtrl[i].fbTxFlg = fb;
                pCtrl[i].reTxFlg = re;
            }
        }
    }
}

/**
 * @brief Count the number of '1' bits in a 32-bit integer (popcount)
 *
 * @param val Input 32-bit value
 * @return u8 Number of '1' bits (0-32)
 *
 * Algorithm: Divide and conquer
 * Time complexity: O(log2(32)) = 5 operations
 * No branches, suitable for SIMD optimization
 */
u8 popcount(u32 val) {
    // every 2-bit: 00->00, 01->01, 10->01, 11->10
    val = val - ((val >> 1) & 0x55555555);

    // every 4-bit: merge ajacent 2-bit
    val = (val & 0x33333333) + ((val >> 2) & 0x33333333);

    // every 8-bit: merge ajacent 4-bit.
    val = (val + (val >> 4)) & 0x0F0F0F0F;

    // Step 4: Horizontal sum of 4 bytes into single result
    // Multiply by 0x01010101:
    //   byte3 byte2 byte1 byte0
    // X  01    01    01    01
    // accumulated all 8-bit result to the highest 8 of 32 bits.
    val = (val * 0x01010101) >> 24;

    return (u8)val;
}

u8 popcountU32(u32 val){
#ifndef WIN32
        return (__builtin_popcount(val));
#else
        return (popcount(val));
#endif
}

static BOOL inline harqFbDensityDue(u8 tgtId){
    u64* pBase = g_harqFeedback.fb;
    const u32 msk = 0x55555555;
    // fbDenseNorm = m means m%
    const u16 fbDenseNorm = 25;
    u8 index = tgtId-1;
    u32* pFb = (u32*)((u8*)pBase + index * 16); // 2 * u64 for 1 node.
    u16 cnt = 0;
    // check bit-pair that are "11", which means dtx in this context.
    for(u8 i=0; i<4; i++){
        cnt += popcountU32(pFb[i] & (pFb[i] >> 1) & msk);
    }
    // calc non-dtx bit-pair, and valid bit-pairs are MAX_HARQ_PROC_NUM - 1
    // the last bit-pair in first u64 is not use for harq id. 
    const u16 totalPairs = MAX_HARQ_PROC_NUM - 1;
    const u16 nonDtxNum = totalPairs - cnt;
    
    return ((100 * nonDtxNum) >= (totalPairs * fbDenseNorm));
}

static u32 inline fillL1HarqFbDbgTag(u8* ptmp, u8 target_nodeid, u16* pSize){
    u32 dbgTag = 0;
    
    if (target_nodeid > 0 && (target_nodeid - 1) < MAX_NODE_NUM) {
        u32* pDbgTag = &g_l1HarqFbDbgTag[target_nodeid - 1];
        dbgTag = *pDbgTag;
        
        ptmp[0] = (u8)((dbgTag       ) & 0xFF);
        ptmp[1] = (u8)((dbgTag >> 8) & 0xFF);
        ptmp[2] = (u8)((dbgTag >> 16) & 0xFF);
        (*pDbgTag)++;
        dbgTag &= 0xFFFFFF;
    }else{
        ptmp[0] = ptmp[1] = ptmp[2] = 0;
    }
    *pSize += 24;
    return dbgTag;
}


void resetMcsStat(){
    pl_memset(&g_l1_mcs_statistic_ctrl, 0, sizeof(l1_mcs_statistic_ctrl_t));
    pl_memset(g_l1_mcs_statistic_api, 0, MAX_NODE_NUM*sizeof(l1_mcs_statistic_t));
    pl_memset(g_l1_mcs_statistic_internal, 0, MAX_NODE_NUM*sizeof(l1_mcs_statistic_t));
    g_l1_mcs_statistic_ctrl.mcsUlDlStatPeriod = 1000;  // 1s
}

void l1c_updateMcsStatUlDl(){
    g_l1_mcs_statistic_ctrl.mcsUlDlTick++;
    if (g_l1_mcs_statistic_ctrl.mcsUlDlTick == g_l1_mcs_statistic_ctrl.mcsUlDlStatPeriod){
        memcpy(g_l1_mcs_statistic_api, g_l1_mcs_statistic_internal, MAX_NODE_NUM*sizeof(l1_mcs_statistic_t));
        pl_memset(&g_l1_mcs_statistic_ctrl, 0, sizeof(l1_mcs_statistic_ctrl_t));
        g_l1_mcs_statistic_ctrl.mcsUlDlStatPeriod = 1000;  // 1s
    }
}

static void inline updateRxMcsStat(u8 nodeIdx,u8 idx, u8 mcs){
    if(mcs == 0xFF)
        return;
    g_l1_mcs_statistic_ctrl.rx[nodeIdx][idx].mcsSumVal += mcs;
    g_l1_mcs_statistic_ctrl.rx[nodeIdx][idx].mcsSumLen++;
    g_l1_mcs_statistic_internal[nodeIdx].mcsRx[idx] = (u16)(g_l1_mcs_statistic_ctrl.rx[nodeIdx][idx].mcsSumVal / g_l1_mcs_statistic_ctrl.rx[nodeIdx][idx].mcsSumLen);
}

#if L1_CTPC_EN
#define CTPC_S8_MIN_Q2     (-128 * 4)
#define CTPC_S8_MAX_Q2     (127 * 4)
#define CTPC_SNR_MIN_Q2    (0)
#define CTPC_SNR_MAX_Q2    (50 * 4)

static s8 inline q2ToDb(s16 value)
{
    return (s8)((value >= 0) ? ((value + 2) >> 2) : -(((-value) + 2) >> 2));
}

static s8 inline clampS8(s16 value, s8 minVal, s8 maxVal)
{
    if (value < minVal)
        return minVal;
    if (value > maxVal)
        return maxVal;
    return (s8)value;
}

static s16 inline maxS16(s16 a, s16 b)
{
    return (a > b) ? a : b;
}

static BOOL inline tpcFeedbackValueValid(const l1c_tpc_feedback_t* pFeedback)
{
    if (pFeedback == NULL)
        return FALSE;

    if (pFeedback->rssi_dbm == 2 && pFeedback->snr_db == 3
        && pFeedback->rsrp_dbm == 4 && pFeedback->agc == 5){
        plLog(WARN, "Drop filler C-TPC fb rssi:%d snr:%d rsrp:%d agc:%u",
            pFeedback->rssi_dbm, pFeedback->snr_db, pFeedback->rsrp_dbm, pFeedback->agc);
        return FALSE;
    }

    /* RSSI/RSRP are already s8 on the wire; only semantic limits are checked here. */
    if (pFeedback->rssi_dbm > 0
        || pFeedback->snr_db < 0 || pFeedback->snr_db > 50){
        plLog(WARN, "Drop invalid C-TPC fb rssi:%d snr:%d rsrp:%d agc:%u",
            pFeedback->rssi_dbm, pFeedback->snr_db, pFeedback->rsrp_dbm, pFeedback->agc);
        return FALSE;
    }

    return TRUE;
}

static BOOL inline tpcPeriodSupported(u16 periodMs)
{
    return (periodMs == 40 || periodMs == 80 || periodMs == 120
        || periodMs == 160 || periodMs == 240 || periodMs == 320);
}

static void inline resetTpcCfg()
{
    l1c_tpc_cfg_t* pCfg = &g_l1cTpcMan.tpcCfg;
    pCfg->enable = TRUE;
    pCfg->targetSnrDb = 26;
    pCfg->rxNoSaturationMaxDbm = -30;
    pCfg->rssiLimitDbm = -31;
    pCfg->maxStepDb = 3;
    pCfg->deadbandDb = 1;
    pCfg->periodMs = 120;
    pCfg->dynamicGainQ8 = 256;
}

static void inline initTpcCfgIfNeeded()
{
    if (!tpcPeriodSupported(g_l1cTpcMan.tpcCfg.periodMs)
        || g_l1cTpcMan.tpcCfg.maxStepDb == 0
        || g_l1cTpcMan.tpcCfg.deadbandDb > g_l1cTpcMan.tpcCfg.maxStepDb
        || g_l1cTpcMan.tpcCfg.dynamicGainQ8 == 0){
        resetTpcCfg();
    }
}

BOOL l1c_set_tpc_cfg(const l1c_tpc_cfg_t* pCfg)
{
    if (pCfg == NULL)
        return FALSE;
    if (!tpcPeriodSupported(pCfg->periodMs)){
        plLog(WARN, "Invalid C-TPC period %u", pCfg->periodMs);
        return FALSE;
    }
    if (pCfg->targetSnrDb < 0 || pCfg->targetSnrDb > 50
        || pCfg->rssiLimitDbm < -120 || pCfg->rssiLimitDbm > 0
        || pCfg->maxStepDb == 0 || pCfg->maxStepDb > 3
        || pCfg->deadbandDb > pCfg->maxStepDb
        || pCfg->dynamicGainQ8 == 0 || pCfg->dynamicGainQ8 > 32767){
        plLog(WARN, "Invalid C-TPC cfg en:%u snr:%d rssiLimit:%d step:%u deadband:%u gain:%u",
            pCfg->enable, pCfg->targetSnrDb, pCfg->rssiLimitDbm,
            pCfg->maxStepDb, pCfg->deadbandDb, pCfg->dynamicGainQ8);
        return FALSE;
    }

    g_l1cTpcMan.tpcCfg = *pCfg;
    return TRUE;
}

static BOOL inline tpcMeasTickFresh(u64 measTick)
{
    u64 now = g_l1cTpcMan.tpcUlDlSyncTick;

    if (now == L1_INVALID_U64 || measTick == L1_INVALID_U64 || measTick > now)
        return FALSE;
    return ((now - measTick) <= g_l1cTpcMan.tpcCfg.periodMs);
}

static BOOL inline tpcFeedbackPeriodDue(u8 idx)
{
    l1cTpcFeedbackState_t* pState = &g_l1cTpcMan.tpcFeedback[idx];

    if (!g_l1cTpcMan.tpcCfg.enable || g_l1cTpcMan.tpcUlDlSyncTick == L1_INVALID_U64)
        return FALSE;
    if (pState->lastFeedbackTick == L1_INVALID_U64)
        return TRUE;
    return (g_l1cTpcMan.tpcUlDlSyncTick > (pState->lastFeedbackTick + g_l1cTpcMan.tpcCfg.periodMs));
}

static BOOL inline buildTpcFeedback(u8 idx, l1c_tpc_feedback_t* pFeedback)
{
    channel_quality_detail* pMeas = NULL;
    s16 rssiQ2 = 0;
    s16 snrQ2 = 0;
    s16 rsrpQ2 = 0;
    const char* invalidReason = NULL;

    if (idx >= MAX_NODE_NUM || pFeedback == NULL)
        return FALSE;

    pMeas = &g_meas_report_table[idx];
    if (!pMeas->itemBitmap.snr || !pMeas->itemBitmap.rsrp || !pMeas->itemBitmap.rssi)
        return FALSE;
    if (!tpcMeasTickFresh(g_l1cTpcMan.tpcFeedback[idx].lastSnrMeasTick)
        || !tpcMeasTickFresh(g_l1cTpcMan.tpcFeedback[idx].lastRssiMeasTick)
        || !tpcMeasTickFresh(g_l1cTpcMan.tpcFeedback[idx].lastRsrpMeasTick))
        return FALSE;

    rssiQ2 = maxS16(pMeas->rssi0, pMeas->rssi1);
    snrQ2 = maxS16(pMeas->snr0, pMeas->snr1);
    rsrpQ2 = maxS16(pMeas->rsrp0, pMeas->rsrp1);

    if (snrQ2 < CTPC_SNR_MIN_Q2)
        invalidReason = "snr_low";
    else if (snrQ2 > CTPC_SNR_MAX_Q2)
        invalidReason = "snr_high";
    else if (rssiQ2 > 0)
        invalidReason = "rssi_high";
    else if (rssiQ2 < CTPC_S8_MIN_Q2)
        invalidReason = "rssi_unencodable";
    else if (rsrpQ2 < CTPC_S8_MIN_Q2 || rsrpQ2 > CTPC_S8_MAX_Q2)
        invalidReason = "rsrp_unencodable";

    if (invalidReason != NULL){
        plLog(WARN, "cTpcMeasDrop node:%u rssiQ2:%d snrQ2:%d rsrpQ2:%d agc:%u reason:%s",
            idx + 1, rssiQ2, snrQ2, rsrpQ2, pMeas->agc, invalidReason);
        return FALSE;
    }

    pFeedback->rssi_dbm = q2ToDb(rssiQ2);
    pFeedback->snr_db = q2ToDb(snrQ2);
    pFeedback->rsrp_dbm = q2ToDb(rsrpQ2);
    // DSP reports the minimum AGC value across the two RX antennas.
    pFeedback->agc = pMeas->agc;

    return TRUE;
}

static void inline commitTpcFeedback(u8 idx, const l1c_tpc_feedback_t* pFeedback)
{
    if (idx >= MAX_NODE_NUM || pFeedback == NULL)
        return;

    g_l1cTpcMan.tpcFeedback[idx].lastFeedbackTick = g_l1cTpcMan.tpcUlDlSyncTick;
    g_l1cTpcMan.tpcFeedback[idx].lastFeedback = *pFeedback;
    g_l1cTpcMan.tpcFeedback[idx].valid = TRUE;
}

static BOOL inline prepareTpcFeedbackForPack(u8 idx, l1c_tpc_feedback_t* pFeedback, s16* pDeltaSnr, const char** pReason)
{
    s16 deltaSnr = 0;

    if (pReason != NULL)
        *pReason = "ok";
    if (idx >= MAX_NODE_NUM || pFeedback == NULL){
        if (pReason != NULL)
            *pReason = "invalid_node";
        return FALSE;
    }

    if (!tpcFeedbackPeriodDue(idx)){
        if (pReason != NULL)
            *pReason = "not_due";
        return FALSE;
    }
    if (!buildTpcFeedback(idx, pFeedback)){
        if (pReason != NULL)
            *pReason = "stale_meas";
        return FALSE;
    }
    deltaSnr = (s16)g_l1cTpcMan.tpcCfg.targetSnrDb - (s16)pFeedback->snr_db;

    if (pDeltaSnr != NULL)
        *pDeltaSnr = deltaSnr;
    return TRUE;
}

static BOOL inline shouldAppendTpcFeedback(u8 idx, u16 baseSize, const l1c_tpc_feedback_t* pFeedback,
    s16 deltaSnr, u8* pBaseRb, u8* pAppendRb, const char** pReason)
{
    u16 appendSize = (u16)(baseSize + (sizeof(l1c_tpc_feedback_t) << 3));
    u8 baseRb = 0;
    u8 appendRb = 0;
    u8 oldMcs = l1c.mcs[0];

    if (pReason != NULL)
        *pReason = "ok";
    if (idx >= MAX_NODE_NUM || pFeedback == NULL){
        if (pReason != NULL)
            *pReason = "invalid_node";
        return FALSE;
    }
    if (g_l1cTxPwrCtrl.txPwrFixMode == e_TX_PWR_VAL_FIXED){
        if (pReason != NULL)
            *pReason = "fixpower";
        return FALSE;
    }

    baseRb = getSpecialPschRbNum(baseSize, l1c.subframe_structure_n4);
    appendRb = getSpecialPschRbNum(appendSize, l1c.subframe_structure_n4);
    l1c.mcs[0] = oldMcs;
    if (pBaseRb != NULL)
        *pBaseRb = baseRb;
    if (pAppendRb != NULL)
        *pAppendRb = appendRb;

    (void)baseRb;
    (void)appendRb;
    (void)deltaSnr;
    return TRUE;
}

static u16 inline getTpcFeedbackOffsetBits(u8* payload)
{
    u64* pHARQ = (u64*)(payload + sizeof(u32));
    BOOL hasCqiByte = ((*pHARQ) & L1_HARQ_CQI_MSK)>0;
    return (u16)(32 + 2*64 + (hasCqiByte ? 8 : 0));
}

static u16 inline getSpecialPschLenBits(u16 specialPschLen)
{
    if (specialPschLen >= (32 + 2*64))
        return specialPschLen;
    if (specialPschLen <= 2)
        return 0;
    return (u16)((specialPschLen - 2) << 3);
}

BOOL l1c_ctpc_payload_has_feedback(psch_data_head_t* p_header, u8* payload, u16* offsetBits)
{
    u16 feedbackOffsetBits = 0;
    u16 feedbackEndBits = 0;
    u16 specialPschLenBits = 0;
    u32 nodeBitmap = 0;

    if (p_header == NULL || payload == NULL)
        return FALSE;
    specialPschLenBits = getSpecialPschLenBits(p_header->special_psch_len);
    if (specialPschLenBits < (32 + 2*64))
        return FALSE;
    pl_memcpy(&nodeBitmap, payload, sizeof(u32));
    if (popcountU32(nodeBitmap) != 1)
        return FALSE;

    feedbackOffsetBits = getTpcFeedbackOffsetBits(payload);
    feedbackEndBits = feedbackOffsetBits + (u16)(sizeof(l1c_tpc_feedback_t) << 3);
    plLog(INF, "cTpcFbChk len:%u lenBits:%u off:%u end:%u nodeBitmap:0x%x",
        p_header->special_psch_len, specialPschLenBits, feedbackOffsetBits, feedbackEndBits, nodeBitmap);
#if HARQ_FB_DBG_TAG
    if ((specialPschLenBits != feedbackEndBits)
        && (specialPschLenBits != (feedbackEndBits + 24)))
        return FALSE;
#else
    if (specialPschLenBits != feedbackEndBits)
        return FALSE;
#endif

    if (offsetBits != NULL)
        *offsetBits = feedbackOffsetBits;
    return TRUE;
}

static BOOL inline decodeTpcFeedback(psch_data_head_t* p_header, u8* payload, l1c_tpc_feedback_t* pFeedback)
{
    u16 offsetBits = 0;
    u8* pTpcByte = NULL;

    if (!l1c_ctpc_payload_has_feedback(p_header, payload, &offsetBits))
        return FALSE;

    pTpcByte = payload + (offsetBits >> 3);
    pl_memcpy(pFeedback, pTpcByte, sizeof(l1c_tpc_feedback_t));
    return TRUE;
}

static BOOL inline tpcRxFeedbackPeriodDue(u8 idx)
{
    u64 now = g_l1cTpcMan.tpcUlDlSyncTick;
    u64 elapsed = 0;
    u16 periodMs = g_l1cTpcMan.tpcCfg.periodMs;

    if (idx >= MAX_NODE_NUM || !g_l1cTpcMan.tpcCfg.enable
        || now == L1_INVALID_U64 || !tpcPeriodSupported(periodMs))
        return FALSE;
    if (!g_ctpcLastAcceptedValid[idx])
        return TRUE;
    if (g_ctpcLastAcceptedTick[idx] > now){
        g_ctpcLastAcceptedValid[idx] = FALSE;
        return TRUE;
    }

    elapsed = now - g_ctpcLastAcceptedTick[idx];
    if (elapsed < periodMs){
        plLog(DBG, "cTpcListenSkip reason:period peerIdx:%u rxTick:%llu lastTick:%llu elapsed:%llu period:%u",
            idx, now, g_ctpcLastAcceptedTick[idx], elapsed, periodMs);
        return FALSE;
    }
    return TRUE;
}

static void inline commitTpcRxFeedback(u8 idx)
{
    if (idx >= MAX_NODE_NUM)
        return;
    g_ctpcLastAcceptedTick[idx] = g_l1cTpcMan.tpcUlDlSyncTick;
    g_ctpcLastAcceptedValid[idx] = TRUE;
}

static BOOL inline getCtpcFeedbackPeerIdx(u8* pPeerIdx, u8* pSchedRxSubFr)
{
    u8 schedRxSubFr = (l1c.subframe + 5) % 10;
    u8 peerIdx = g_rxSourceNode[schedRxSubFr].node_index;

    if (pSchedRxSubFr != NULL)
        *pSchedRxSubFr = schedRxSubFr;
    if (peerIdx >= MAX_NODE_NUM || peerIdx == (l1c.node_id - 1)
        || !g_rxSourceNode[schedRxSubFr].isRx || !g_rxSourceNode[schedRxSubFr].isDataSf){
        plLog(WARN, "cTpcListenSkip reason:bad_peer schedSf:%u peerIdx:%u self:%u isRx:%u isDataSf:%u",
            schedRxSubFr, peerIdx, l1c.node_id,
            g_rxSourceNode[schedRxSubFr].isRx, g_rxSourceNode[schedRxSubFr].isDataSf);
        return FALSE;
    }

    if (pPeerIdx != NULL)
        *pPeerIdx = peerIdx;
    return TRUE;
}

static void inline updateCtpcFeedbackEvent(const l1c_tpc_feedback_t* pFeedback, u8 idx)
{
    l1cTpcFeedbackState_t* pState = NULL;
    l1c_tpc_cfg_t* pCfg = &g_l1cTpcMan.tpcCfg;
    s16 deltaSnr = 0;
    s16 adjust = 0;
    s16 rawAdjust = 0;
    s8 maxStep = 0;
    const char* reason = "apply";

    if (idx >= MAX_NODE_NUM || !pCfg->enable || g_l1cTpcMan.tpcUlDlSyncTick == L1_INVALID_U64)
        return;

    pState = &g_l1cTpcMan.tpcFeedback[idx];
    deltaSnr = (s16)pCfg->targetSnrDb - (s16)pFeedback->snr_db;
    maxStep = (s8)pCfg->maxStepDb;
    if (deltaSnr <= (s16)pCfg->deadbandDb && deltaSnr >= -(s16)pCfg->deadbandDb){
        rawAdjust = 0;
        adjust = 0;
        reason = "deadband";
    }else{
        rawAdjust = (s16)((deltaSnr * (s16)pCfg->dynamicGainQ8) >> 8);
        adjust = rawAdjust;
        adjust = clampS8(adjust, (s8)(-maxStep), maxStep);
    }

    if ((s16)pFeedback->rssi_dbm > (s16)pCfg->rssiLimitDbm && adjust > 0){
        adjust = 0;
        reason = "rssi_limit";
    }

    pState->lastFeedback = *pFeedback;
    pState->adjustDb = (s8)adjust;
    pState->valid = TRUE;
    pState->pending = (adjust != 0);
    if (pState->pending){
        g_l1cTpcMan.tpcRes[idx].closeLoopEvntTick = g_l1cTpcMan.tpcUlDlSyncTick;
        g_l1cTpcMan.tpcRes[idx].closeLoopVal = pState->adjustDb;
    }else{
        g_l1cTpcMan.tpcRes[idx].closeLoopVal = 0;
    }
    plLog(INF, "Rx C-TPC fb nodeIdx %u rssi %d snr %d rsrp %d agc %u delta %d deadband %u gainQ8 %u rawAdjust %d maxStep %u adj %d reason:%s",
        idx, pFeedback->rssi_dbm, pFeedback->snr_db, pFeedback->rsrp_dbm, pFeedback->agc,
        deltaSnr, pCfg->deadbandDb, pCfg->dynamicGainQ8, rawAdjust, pCfg->maxStepDb,
        pState->adjustDb, reason);
}

static s16 inline getNodeCapabilitySnr(){
    return (g_tpcNodeCapSnr > 0) ? g_tpcNodeCapSnr : TPC_NODE_CAP_SNR_TARGET_DEFAULT;
}
static void inline setNodeCapabilitySnr(s16 capSnr){
    if (capSnr > 0){
        g_tpcNodeCapSnr = capSnr;
    }
    if (g_tpcNodeCapSnr >= TPC_NODE_CAP_SNR_MAX){
        g_tpcNodeCapSnr = TPC_NODE_CAP_SNR_MAX;
    }
}
void resetL1cTpcPeerMan(){
    l1cTpcPeerManage_t*  peerTpcMan = &g_l1cTpcMan.peerTpcMan[0];
    u8 i = 0;
    initTpcCfgIfNeeded();
    pl_memset(g_ctpcLastAcceptedTick, 0, sizeof(g_ctpcLastAcceptedTick));
    pl_memset(g_ctpcLastAcceptedValid, 0, sizeof(g_ctpcLastAcceptedValid));
    for(i=0; i<MAX_NODE_NUM; i++, peerTpcMan++){
        peerTpcMan->enable = FALSE;
        peerTpcMan->tpcMinCmdPeriod = g_l1cTpcMan.tpcCfg.periodMs;
        peerTpcMan->targetSnrSetpoint = g_l1cTpcMan.tpcCfg.targetSnrDb << 2;
        peerTpcMan->targetSnrSigma = 0;
        peerTpcMan->maxStepUp = g_l1cTpcMan.tpcCfg.maxStepDb << 2;
        peerTpcMan->maxStepDw = g_l1cTpcMan.tpcCfg.maxStepDb << 2;
        peerTpcMan->measSnrVal = g_l1cTpcMan.tpcCfg.targetSnrDb << 2;
        peerTpcMan->tpcGenTick = L1_INVALID_U64;
        peerTpcMan->tpcCmdLastRpt = 0;
        peerTpcMan->tpcCmdVal = 0;
        peerTpcMan->valid = FALSE;
        g_l1cTpcMan.tpcFeedback[i].lastFeedbackTick = L1_INVALID_U64;
        g_l1cTpcMan.tpcFeedback[i].lastApplyTick = L1_INVALID_U64;
        g_l1cTpcMan.tpcFeedback[i].lastSnrMeasTick = L1_INVALID_U64;
        g_l1cTpcMan.tpcFeedback[i].lastRssiMeasTick = L1_INVALID_U64;
        g_l1cTpcMan.tpcFeedback[i].lastRsrpMeasTick = L1_INVALID_U64;
        g_l1cTpcMan.tpcFeedback[i].adjustDb = 0;
        g_l1cTpcMan.tpcFeedback[i].valid = FALSE;
        g_l1cTpcMan.tpcFeedback[i].pending = FALSE;
    }
}

void checkAndSetTpcPeerMan(u8 index){
    l1cTpcPeerManage_t*  peerTpcMan = &g_l1cTpcMan.peerTpcMan[0];
    peerTpcMan = peerTpcMan+index;

    if(peerTpcMan->enable){
        return;
    }else{
        if(g_l1cTpcMan.tpcUlDlSyncTick != L1_INVALID_U64){
            peerTpcMan->enable = TRUE;
        }
    }        
}

void closeLoopTpcListening(psch_data_head_t* p_header, u8* pSpecialPschPayload)
{
    l1c_tpc_feedback_t feedback = {0};
    u8 schedRxSubFr = 0;
    u8 peerIdx = 0;

    if (p_header == NULL || pSpecialPschPayload == NULL)
        return;
    if (!(p_header->fn > 2 && p_header->fn < 10))
        return;
    /* decodeTpcFeedback() is the single length/offset validation entry. */
    if (!decodeTpcFeedback(p_header, pSpecialPschPayload, &feedback))
        return;
    if (!getCtpcFeedbackPeerIdx(&peerIdx, &schedRxSubFr))
        return;
    if (!tpcFeedbackValueValid(&feedback))
        return;
    if (!tpcRxFeedbackPeriodDue(peerIdx))
        return;

    commitTpcRxFeedback(peerIdx);
    plLog(INF, "cTpcListenApply fn:%u schedSf:%u peerIdx:%u self:%u",
        p_header->fn, schedRxSubFr, peerIdx, l1c.node_id);
    updateCtpcFeedbackEvent(&feedback, peerIdx);
}
#endif

#if L1_OTPC_EN
void resetL1cTpcLocalMan(){
    l1cTpcLocalManage_t* localTpcMan = &g_l1cTpcMan.localTpcMan[0];
    u8 i = 0;
    for(i=0; i<32; i++, localTpcMan++){
        localTpcMan->enable = FALSE;
        localTpcMan->targetRsrp = (-90)<<2;  // -90 dBm
        localTpcMan->maxStep   = 3<<2;
        localTpcMan->measRsrpVal = (-90)<<2;;  // latest rsrp from dsp
        localTpcMan->tpcMinCmdPeriod = 200;     // minimum interval for open loop tx power ctrl.
    }
}
void checkAndSetTpcLocalMan(u8 index){
    l1cTpcLocalManage_t*  localTpcMan = &g_l1cTpcMan.localTpcMan[0];
    localTpcMan = localTpcMan + index;

    if(localTpcMan->enable){
        return;
    }else{
        if(g_l1cTpcMan.tpcUlDlSyncTick != L1_INVALID_U64){
            localTpcMan->enable = TRUE;
        }
    }        
}
void updateRsrpOpenLoopTpcMan(s16 rsrp, u8 idx){
    l1cTpcLocalManage_t* pMan = NULL;
    pMan = &g_l1cTpcMan.localTpcMan[idx];
    if(!pMan->enable)
        return;
    // keep the latest value of reported rsrp
    pMan->measRsrpVal = rsrp;
}

void updateOtpcEvent(s8 tpcCmd, u8 idx){
    l1cTpcRes_t* pManRes = NULL;
    l1cTpcLocalManage_t* pMan = NULL;

    pMan = &g_l1cTpcMan.localTpcMan[idx];
    pManRes = &g_l1cTpcMan.tpcRes[idx];
    if(!pMan->enable)
        return;
    // keep the latest value of reported snr
    if(tpcCmd != 0){
        pManRes->openLoopEvntTick = g_l1cTpcMan.tpcUlDlSyncTick;
        pManRes->openLoopVal = tpcCmd;
    }
}

s8 getOtpcValOpenLoopTpcMan(u8 idx){
    l1cTpcLocalManage_t* pMan = NULL;
    l1cTpcRes_t* pManRes = NULL;
    pMan = &g_l1cTpcMan.localTpcMan[idx];
    pManRes = &g_l1cTpcMan.tpcRes[idx];

    if(!pMan->enable)
        return 0;
    // if closeLoop event happened lately, just return.
    if( g_l1cTpcMan.tpcUlDlSyncTick < pManRes->closeLoopEvntTick + pMan->tpcMinCmdPeriod){
        return 0;
    }
    // if openLoop event happened lately, just return.
    if( g_l1cTpcMan.tpcUlDlSyncTick < pManRes->openLoopEvntTick + pMan->tpcMinCmdPeriod){
        return 0;
    }
    s16 delta = pMan->targetRsrp - pMan->measRsrpVal;

    // just reset the value to default. so that if there is no rsrp report after this adjust, no pwr ctrl changed.
    pMan->measRsrpVal = pMan->targetRsrp;

    // if current meas is smaller than target rsrp 1dB+, adjust openloop
    // limitting adjust step to maxstep
    if ((delta >> 2) > pMan->maxStep)
        return (s8)pMan->maxStep;
    if ((delta >> 2) > 0){
        return (s8)(delta >> 2);
    }
    return 0;
}
#endif

void reClockingL1cTpcMan(){
    g_l1cTpcMan.tpcUlDlSyncTick = L1_INVALID_U64;
    pl_memset(&g_l1cTpcMan.tpcRes[0], 0, MAX_NODE_NUM * sizeof(l1cTpcRes_t));
#if L1_CTPC_EN
    {
        u8 i = 0;
        pl_memset(g_ctpcLastAcceptedTick, 0, sizeof(g_ctpcLastAcceptedTick));
        pl_memset(g_ctpcLastAcceptedValid, 0, sizeof(g_ctpcLastAcceptedValid));
        pl_memset(&g_l1cTpcMan.tpcFeedback[0], 0, MAX_NODE_NUM * sizeof(l1cTpcFeedbackState_t));
        for (i = 0; i < MAX_NODE_NUM; i++){
            g_l1cTpcMan.tpcFeedback[i].lastFeedbackTick = L1_INVALID_U64;
            g_l1cTpcMan.tpcFeedback[i].lastApplyTick = L1_INVALID_U64;
            g_l1cTpcMan.tpcFeedback[i].lastSnrMeasTick = L1_INVALID_U64;
            g_l1cTpcMan.tpcFeedback[i].lastRssiMeasTick = L1_INVALID_U64;
            g_l1cTpcMan.tpcFeedback[i].lastRsrpMeasTick = L1_INVALID_U64;
        }
    }
#endif
}

static inline u8 downgradeSfMcs(u8 currSf, u8 tgtSf, u8 currMcs, u8 deltaMcs){
    if(((currSf+4)%10) == tgtSf){
        return (currMcs >= deltaMcs) ? (currMcs - deltaMcs) : 0;
    }
    return currMcs;
}
void set_tx_pwr_ctrl_config_tlv(s8 value, u8 mode, u8 type)
{
    tx_power_ctrl_tlv_t tx_power_ctrl = {0};
    tx_power_ctrl.adjust_txPwr_dB = value;
    tx_power_ctrl.ctrl_type = mode;
    if(mode == e_TX_PWR_3dB_BOOST){
        tx_power_ctrl.boostFlag = type;
        tx_power_ctrl.rsv = 0xE;  // just for debugging the tx pwr ctrl type, oloop or cloop
    }else{
        tx_power_ctrl.boostFlag = 0; // set to default
        tx_power_ctrl.rsv = type;  // just for debugging the tx pwr ctrl type, oloop or cloop
    }
    l1i_set_sys_param(ENUM_TLV_TX_POWER_CTRL_CONFIG, &tx_power_ctrl, 1);
    l1c.dsp_command.config_req = 1;
    // debug log for tx pwr ctrl, later will set to trc level.
    plLog(INF, "set_tx_pwr_ctrl_config_tlv v:%d, m:%u, t:%u",value,mode,type);
}

void tx_adaptive_pwr_ctrl(u8 idx){
    if (g_l1cTxPwrCtrl.txPwrCfgValid || g_l1cTxPwrCtrl.txPwrFixMode == e_TX_PWR_VAL_FIXED){
        // fix power tx or configuration is on-going.
        plLog(INF, "cTpcPwrSkip idx:%u cfgValid:0x%x fixMode:%u",
            idx, g_l1cTxPwrCtrl.txPwrCfgValid, g_l1cTxPwrCtrl.txPwrFixMode);
        return;
    }
    if(idx >= MAX_NODE_NUM){
        // only adjust in Data SF, not Broadcast SF.
        return;
    }
    l1cTpcRes_t* pManRes = NULL;
    pManRes = &g_l1cTpcMan.tpcRes[idx];
    plLog(INF, "cTpcPwrApply targetIdx:%u nodeid_n3:%u self:%u closeLoopVal:%d",
        idx, l1c.nodeid_n3, l1c.node_id, pManRes->closeLoopVal);
    if(pManRes->closeLoopVal !=0){
        set_tx_pwr_ctrl_config_tlv(pManRes->closeLoopVal, e_TX_PWR_VAL_DYNAMIC, 0xA);
#if L1_CTPC_EN
        g_l1cTpcMan.tpcFeedback[idx].lastApplyTick = g_l1cTpcMan.tpcUlDlSyncTick;
        g_l1cTpcMan.tpcFeedback[idx].pending = FALSE;
#endif
        pManRes->closeLoopVal = 0;
    }else if(pManRes->openLoopVal !=0){
        set_tx_pwr_ctrl_config_tlv(pManRes->openLoopVal, e_TX_PWR_VAL_DYNAMIC, 0xB);
        pManRes->openLoopVal = 0;
    }
    return;
}

void tx_abs_pwr_set(){
    l1cTxPwrCtrl_t* pCtrl = &g_l1cTxPwrCtrl;
    u8 cfg = 0;
    u8 absTxPwrAttenuation =0;
    if((pCtrl->txPwrCfgValid & e_TX_PWR_CFG_MAX_MSK) == 0 ){
        if(pCtrl->txPwrCfgValid != 0) {
            plLog(WARN, "Invalid TX power config flags: 0x%02X", pCtrl->txPwrCfgValid);
            pCtrl->txPwrCfgValid = 0;
        }
        return;
    }
    cfg = (pCtrl->txPwrCfgValid & e_TX_PWR_CFG_BOOST);
    if(cfg){
        set_tx_pwr_ctrl_config_tlv(0, e_TX_PWR_3dB_BOOST, pCtrl->txPwrBoostFlg);
        pCtrl->txPwrCfgValid &= ~e_TX_PWR_CFG_BOOST;  // clear boost flag
        plLog(INF, "tx_abs_pwr_set boost %u",pCtrl->txPwrBoostFlg);
        return;
    }
    cfg = (pCtrl->txPwrCfgValid & e_TX_PWR_CFG_RANGE);
    if(cfg){
        absTxPwrAttenuation = (pCtrl->txPwrValMax >= pCtrl->txPwrVal) ? (pCtrl->txPwrValMax-pCtrl->txPwrVal) : 0;
        if (absTxPwrAttenuation < pCtrl->txPwrMinAttenuation)
            absTxPwrAttenuation = pCtrl->txPwrMinAttenuation;
        if (absTxPwrAttenuation > pCtrl->txPwrMaxAttenuation)
            absTxPwrAttenuation = pCtrl->txPwrMaxAttenuation;
        // set_tx_pwr_ctrl_config_tlv((s8)absTxPwrAttenuation, e_TX_PWR_VAL_FIXED, 0xC);
        if(pCtrl->txPwrFixMode)
            set_tx_pwr_ctrl_config_tlv((s8)absTxPwrAttenuation, e_TX_PWR_VAL_FIXED, 0xC);        
        else
            set_tx_pwr_ctrl_config_tlv(0, e_TX_PWR_VAL_FIXED, 0xD); // reset fix mode to dynamic in l1c, and l1c reset max pwr to dsp
        pCtrl->txPwrCfgValid &= ~e_TX_PWR_CFG_RANGE;  // clear range flag
        plLog(INF, "tx_abs_pwr_set absAtten %u",absTxPwrAttenuation);
    }
    return;
}

void initL1cTxPwrCfg(){
    g_l1cTxPwrCtrl.txPwrFixMode = e_TX_PWR_VAL_FIXED;            // adaptive mode off in default
#if (L1_CTPC_EN || L1_OTPC_EN)
    g_l1cTxPwrCtrl.txPwrFixMode = e_TX_PWR_VAL_DYNAMIC;       // adaptive mode on in default
#endif
    g_l1cTxPwrCtrl.txPwrValMax = 27;            // max 27dB tx pwr
    g_l1cTxPwrCtrl.txPwrMaxAttenuation = 89;   // 89 dB Maximum Attenuation for All;
    g_l1cTxPwrCtrl.txPwrMinAttenuation = 0;     // 0 dB Minimum Attenuation for All;
#ifdef ZYNQ7S
#ifndef ZYNQ7035
    g_l1cTxPwrCtrl.txPwrMinAttenuation = 30; // 30 dB Minimum Attenuation for 7100
#endif
#endif
    g_l1cTxPwrCtrl.txPwrVal = 0;
    g_l1cTxPwrCtrl.txPwrCfgValid = FALSE;
    g_l1cTxPwrCtrl.txPwrCfgCnt = 0;
    g_l1cTxPwrCtrl.txPwrBoostFlg = 0;
}
/*
u8 getmaxRbNum()
{
    return bw_table[l1c.bw_index];
}
*/
u8 getmaxRbNum(u8 bwIdx)
{
    return bw_table[bwIdx];
}

#ifndef WIN32
int HarqSliceDmaCbEntryIn(void* context)
{
    plLog(TRC, "HarqDataCacheIn Done");
    return 0;
}
int HarqSliceDmaCbEntryOut(void* context)
{
    plLog(TRC, "HarqDataCacheOut Done");
    return 0;
}
void dma_config(u8* pdst, u8* src, u16 size, Dma_Transfer* dmaData)
{
    dmaData->SrcData[dmaData->SrcNum].Addr = (u32)src;
    dmaData->SrcData[dmaData->SrcNum].Size = (u32)size;
    dmaData->DstData[dmaData->DstNum].Addr = (u32)pdst;
    dmaData->DstData[dmaData->DstNum].Size = (u32)size;
    dmaData->SrcNum++;
    dmaData->DstNum++;
}

void dma_config_init(Dma_Transfer* dmaData)
{
    // just reset teh src and dst number.
    dmaData->SrcNum = 0;
    dmaData->DstNum = 0;
}

void dma_trigger_transfer(u8 instIdx, Dma_Transfer* dmaData, const char *func, u32 line){
    if (dmaData->SrcNum > 0)
    {
        s32 ret = Dma_Data_Transfer(l1c.dmaInstId[instIdx], dmaData);
        BOOL statusOK = (ret==XST_SUCCESS);
        if(!statusOK)
            plLog(ERR, "HARQ DMA Fail %u, %u, %s, line-%u", ret, l1c.dmaInstId[instIdx], func, line);
    }
    return;
}
#endif

 /* l1c_phyctrl_init: phy ctrl initialization.*/
void l1c_phyctrl_init(void)
{
    u8 i;
    pl_memset(&l1c_phyctrl, 0, sizeof(l1c_phyctrl_t));
    l1c_phyctrl.phy_fail_count = 0;
    l1c_phyctrl.ns_fail_count = 0;

    l1c_phyctrl.phy_next_msg = PHY_WAIT_NO_MSG;
    l1c_phyctrl.phyctrl_mode = PHY_CTRL_INIT;
    
    /*using 4 ring buffers for disable-harq process. 
    the buffer address will send to TX MAC and fill the packed pdus
    the pdu buffer will free when no data fill by TX or after pdu send to DMA*/
    for (i = 0; i < 4; i++)
    {
        g_sharedPduBuffer[i][0] = &(g_txPduPool[(i<<1)*MAX_PDU_SIZE]);
        g_sharedPduBuffer[i][1] = &(g_txPduPool[((i<<1)+1)*MAX_PDU_SIZE]);
        plLog(INF,"init pdu buffer 0x%x,0x%x",g_sharedPduBuffer[i][0],g_sharedPduBuffer[i][1]);
    }
#ifndef WIN32
    // create 2 different ID for l1c different usage. 1 for harq data cache in, 1 for harq data cache out.
    Dma_Instance_Create(1, HarqSliceDmaCbEntryIn, &(l1c.dmaInstId[HARQ_DATA_MV_IN]));
    Dma_Instance_Create(1, HarqSliceDmaCbEntryOut, &(l1c.dmaInstId[HARQ_DATA_MV_OUT]));
#endif
    initHarqFbWinCtrl();
    initL1cTxPwrCfg();
    initL1cMeas();
}

u8 get_phyctrlMode()
{
    return l1c_phyctrl.phyctrl_mode;
}

//return data type used in MAC, action is from NW,
u8 get_subframe_datatype(u8 action)
{
    if ((action == SF_TX_BEACON_SF1) || (action == SF_TX_BEACON_SF0) || (action == SF_RX_BEACON))
    {   
        return BEACON_SUBFRAME;
    }
    else if (action == SF_TX_CTRL_DATA) 
    {
        return CONTROL_SUBFRAME;
    }
    else if ((action == SF_RX_DATA) || (action == SF_TX_DATA))
    {
         return DATA_SUBFRAME;
    }
    else //SF_ACTION_MAX, SF_NO_ACTION, SF_DETECT_PSS
    {
        return SUBFRAME_WITHOUT_DATA;
    }
}

// get rx window ta
  _NO_INSTRUMENT_   
s16 getRxWindowSize(u8 nodeid)
{    
    nNodefor1Hop_t* nNodeInfosPtr = get_1_hop_neighbour_infos(nodeid);
    return nNodeInfosPtr->rxWinStart;
}

 //to do 
   _NO_INSTRUMENT_   
 u8 getPa()
{
    if(l1c.tx_ante_bitmap == 3)
    {
        return 2;
    }
    else
    {
        return 4;
    }
}
 
 //to do 
  _NO_INSTRUMENT_   
u8 getPb()
{
    if(l1c.tx_ante_bitmap == 3)
    {
        return 1;
    }
    else
    {
        return 0;
    }
}
 
//<<<n-2>>> This function indicate dsp to rx on N
void set_data_rx_config_tlv()
{
    static u16 rcTag = 0;
    data_rx_config_tlv_t data_rx_config = {0};
    data_rx_config.target_fn = (l1c.frame + ((l1c.subframe + 2) / 10)) & 0x1f;
    data_rx_config.target_sfn = (l1c.subframe +2) % 10;
    data_rx_config.subframe_data_type = (u8)l1c.subframe_datatype_n2;
    data_rx_config.source_node_id = (u8)l1c.nodeid_n2;
    data_rx_config.rx_window_ta = -getRxWindowSize(l1c.nodeid_n2);
    data_rx_config.pa = getPa();
    data_rx_config.pb = getPb();   
    l1i_set_sys_param(ENUM_TLV_DATA_RX_CONFIG, &data_rx_config, 1);
    l1c.dsp_command.config_req = 1; 

    plLog(TRC, "set data rx tlv at %u.%u target %u.%u,type:%u,node:%u,tA:%u rcTag %u",l1c.frame,l1c.subframe,
            data_rx_config.target_fn,data_rx_config.target_sfn,
            data_rx_config.subframe_data_type,data_rx_config.source_node_id,
            data_rx_config.rx_window_ta, rcTag);
    rcTag++;
}
const char g_strSubFrStrucTlv[][16] = { 
    "NO_ACTION", 
    "RX_DATA", 
    "TX_DATA", 
    "DETECT_PSS", 
    "TX_BEACON0", 
    "TX_BEACON1",
    "RX_BEACON",
    "TX_CTRL",
    "AGC_DMRS_TX",
    "INTF_MEAS0",
    "INTF_MEAS1",
    "INTF_MEAS2",
    "INTF_MEAS3",
    "RX_NO_ACT",
    "ACTION_MAX",
    "NaN0"
};

void set_subframe_structure_type_tlv(u8 channel, u8 target_frame,u8 target_subframe, u16 target_supframe)
{
    subframe_structure_type_tlv_t subframe_structure_type = {0};
    subframe_structure_type.target_frame = target_frame;//frame_n3;
    subframe_structure_type.target_subframe = target_subframe;//subframe_n3;
    subframe_structure_type.target_supframe = target_supframe;//subframe_n3;
    static u16 stTag = 0;

    if ((l1c.subframe_tr_type == NO_TX_RX) &&
        ((SF_AGC_DMRS_TX == l1c.action_n3) || (SF_TX_DATA == l1c.action_n3) 
        || (SF_TX_BEACON_SF1 == l1c.action_n3) || (SF_TX_BEACON_SF0 == l1c.action_n3) 
        || (SF_TX_CTRL_DATA == l1c.action_n3)))
    {  //NW no sdu data buffered but it should be TX occation
        subframe_structure_type.subframe_tr_type = TX;
        subframe_structure_type.subframe_structure_type = l1c.subframe_structure_n3;
        plLog(TRC,"TX occa:sfn:%u,%u, act:%u\r\n", l1c.frame, l1c.subframe, l1c.action_n3);
    }
    else
    {
        subframe_structure_type.subframe_tr_type = l1c.subframe_tr_type;
        subframe_structure_type.subframe_structure_type = l1c.subframe_structure_n3;
    }

#ifdef ANTI_INTERFERE
    if(l1c.subframe_tr_type == MEASMENT)
    {
        subframe_structure_type.meas_subframe_idx = channel;
        subframe_structure_type.meas_type = l1c.measL1_n3;
    }
    else
    {
        subframe_structure_type.carr_freq_idx = channel;  
    }
#endif
    l1i_set_sys_param(ENUM_TLV_SUBFRAME_STRUCTURE, &subframe_structure_type, 1);
    l1c.dsp_command.config_req = 1; 
#ifdef ANTI_INTERFERE
    if(l1c.subframe_tr_type != MEASMENT){
        plLog(TRC,"TRX:cur:%u,%u, struc %u action %s stTag %u chan %u ",l1c.frame,l1c.subframe, 
    		l1c.subframe_structure_n3,
    		g_strSubFrStrucTlv[l1c.action_n3 & 0x0F], stTag,channel);
    }else{
        plLog(INF,"L1 meas debug: subframe_structure_type: sf_struc %u sf_tr %u tgt_fr %u tgt_sf %u carr_freq %u meas_sf_idx %u meas_type %u", 
            subframe_structure_type.subframe_structure_type,
            subframe_structure_type.subframe_tr_type,
            subframe_structure_type.target_frame,
            subframe_structure_type.target_subframe,
            subframe_structure_type.carr_freq_idx,
            subframe_structure_type.meas_subframe_idx,
            subframe_structure_type.meas_type);
    }
#else
    plLog(TRC,"TRX:cur:%u,%u, struc %u action %s stTag %u chan %u ",l1c.frame,l1c.subframe, 
    	l1c.subframe_structure_n3,
    	g_strSubFrStrucTlv[l1c.action_n3 & 0x0F], stTag,channel);	
#endif
    stTag++;
}

#ifdef ANTI_INTERFERE

#ifdef DYN_SF_SCHDL
u8 get_target_sf_channel(u8 supframe, u8 frame, u8 subframe , u8 act)
{
    if(l1c.subframe_tr_type != MEASMENT)
    {
        intfDecRlt_t pIntfDecRlt = {0};
        BOOL masterFlag = ((((frame >= 0) && (frame <= 3)) || ((frame >= 16) && (frame <= 19))) && ((subframe == 0) || (subframe == 1)));
        BOOL slaveFlag = FALSE;

        if(default_nw_type == NW_D2D)
        {
            slaveFlag = (((frame == 4) && (subframe == 0)) || ((frame == 20) && (subframe == 1)));
        }
        else if(default_nw_type == NW_STAR)
        {
            slaveFlag = ((frame >= 4) && (frame <= 15) 
                      && ((((frame  - 2) <= max_node_cnt) && (subframe == 0)) 
                        || (((frame + 10 )<= max_node_cnt) && (subframe == 1))));

            slaveFlag = slaveFlag || ((frame >= 20) && (frame <= 31) 
                      && ((((frame  - 6) <= max_node_cnt) && (subframe == 0)) 
                        || (((frame - 18 )<= max_node_cnt) && (subframe == 1))));
        }
        else
        {
            slaveFlag = FALSE;
        }

        if(    (masterFlag || slaveFlag) 
            && ((act == SF_TX_CTRL_DATA) || (act == SF_RX_BEACON) || (act == SF_TX_BEACON_SF1) || (act == SF_TX_BEACON_SF0)))
        {
            if(l1c.subframe_tr_type == TX)
            {
                get_txIntfDecOfBeacon_for_l1c(supframe, frame,(intfDecRlt_t*)&pIntfDecRlt);
            }
            
            if(l1c.subframe_tr_type == RX)
            {
                get_rxIntfDecOfBeacon_for_l1c(supframe, frame,(intfDecRlt_t*)&pIntfDecRlt);
            }       
        }
        else
        {
            if(l1c.subframe_tr_type == TX)
            {
                get_txIntfDecOfData_for_l1c(frame, l1c.nodeid_n3, (intfDecRlt_t*)&pIntfDecRlt, (u8*)&useInitMcsTx); 
            }
            
            if(l1c.subframe_tr_type == RX)
            {
                get_rxIntfDecOfData_for_l1c(frame, (intfDecRlt_t*)&pIntfDecRlt, (u8*)&useInitMcsRx);                           
            }
            if(fixFreqSetFlag == 1)     
            {
                if(!hasUptFixFreq) 
                {
                    if((fixFreqStartSupf == supframe) && (subframe == 0) && (frame == 0))
                    {
                        pIntfDecRlt.chan = fixedFreqChan; 
                        hasUptFixFreq = 1;
                    }
                }
                else
                {
                    pIntfDecRlt.chan = fixedFreqChan; 
                }
            }
        }
        return pIntfDecRlt.chan;    
    }
    else
    {
        plLog(DBG, "MEASMENT :%u,target sfn:%u.%u", l1c.action_n3, frame, subframe);
        return (l1c.action_n3 - SF_INTF_MEAS0);
    }
}

#else
u8 get_target_sf_channel(u8 supframe, u8 frame, u8 subframe , u8 act)
{
    if(l1c.subframe_tr_type != MEASMENT)
    {
        intfDecRlt_t pIntfDecRlt = {0};
		u8 flag = 0;

        if((default_nw_type == NW_D2D) && (((frame & 1) == 0) || (frame == 1)))
        {
           flag = 1; 
        }
		else if((default_nw_type == NW_STAR) && (((frame & 1) == 0) || (frame < (2  * (max_node_cnt-1)))))
		{
           flag = 1;
		}
		else
		{           
		}
        if(    ((subframe == 0) || ((subframe == 1) 
			      && ((act == SF_TX_CTRL_DATA) || (act == SF_RX_BEACON) || (act == SF_TX_BEACON_SF1) || (act == SF_TX_BEACON_SF0))))
			&& flag )
        {
            if(l1c.subframe_tr_type == TX)
            {
                get_txIntfDecOfBeacon_for_l1c(supframe, frame,(intfDecRlt_t*)&pIntfDecRlt);
            }
            
            if(l1c.subframe_tr_type == RX)
            {
                get_rxIntfDecOfBeacon_for_l1c(supframe, frame,(intfDecRlt_t*)&pIntfDecRlt);
            }       
        }
        else
        {
            if(l1c.subframe_tr_type == TX)
            {
                get_txIntfDecOfData_for_l1c(frame, l1c.nodeid_n3, (intfDecRlt_t*)&pIntfDecRlt, (u8*)&useInitMcsTx); 
            }
            
            if(l1c.subframe_tr_type == RX)
            {
                get_rxIntfDecOfData_for_l1c(frame, (intfDecRlt_t*)&pIntfDecRlt, (u8*)&useInitMcsRx);                           
            }
            if(fixFreqSetFlag == 1)     
            {
                if(!hasUptFixFreq) 
                {
                    if((fixFreqStartSupf == supframe) && (subframe == 0) && (frame == 0))
                    {
                        pIntfDecRlt.chan = fixedFreqChan; 
                        hasUptFixFreq = 1;
                    }
                }
                else
                {
                    pIntfDecRlt.chan = fixedFreqChan; 
                }
            }
        }
        return pIntfDecRlt.chan;    
    }
    else
    {
        plLog(DBG, "MEASMENT :%u,target sfn:%u.%u", l1c.action_n3, frame, subframe);
        return (l1c.action_n3 - SF_INTF_MEAS0);
    }
}
#endif
#endif


/* <<<N-3>>> This function set subframe structure type  and schedule info every tti */
void update_subframe_structure()
{    
    u8 select_chan = 0;
    //send ul psch data at start of subframe boundary
    if (l1c.phy_tx_flag == 1) //phy_tx_flag
    {   
#if 0
        Shared_Pdu_Buffer_Info *pMacDataSts = &g_pdu_shared_ringbuffer[l1c.tx_buffer_id];// shared pdu info for tx
        BOOL macData = (pMacDataSts->status == PDU_SETED && (pMacDataSts->pdu_size[0] || pMacDataSts->pdu_size[1] ));
        if( macData || l1c.has_special_psch || l1c.isReTxSf){
            l1c.subframe_tr_type = TX;
        }else{
            l1c.subframe_tr_type = NO_TX_RX;
        }
        plLog(DBG, "L1_NO_TX_RX in tx Occa : %u %u %u", macData, l1c.has_special_psch, l1c.isReTxSf);
#else
        l1c.subframe_tr_type = TX;
#endif
        l1c.phy_tx_flag = 0;//clear the tx flag after tv, phy_tx_flag is set every n-4 at presch, clear ar sch
    }    
    else if ((SF_RX_DATA == l1c.action_n3) || (SF_RX_BEACON == l1c.action_n3) || (SF_DETECT_PSS == l1c.action_n3))
    {
        l1c.subframe_tr_type = RX;
        if ((l1c.nodeid_n3 == INVALID_NODE_ID) || (l1c.nodeid_n3 > MAX_NODE_ID))
        {
            plLog(ERR, "RX with invalid nodeid :%u", l1c.nodeid_n3);
            l1c.subframe_tr_type = NO_TX_RX;
        }
    }
#ifdef ANTI_INTERFERE
    else if ((SF_INTF_MEAS0 == l1c.action_n3) || (SF_INTF_MEAS1 == l1c.action_n3) 
        || (SF_INTF_MEAS2 == l1c.action_n3) || (SF_INTF_MEAS3 == l1c.action_n3))
    {
            l1c.subframe_tr_type = MEASMENT;
    }
#endif  
    else
    {
        l1c.subframe_tr_type = NO_TX_RX;
    }
    
    u8  target_frame = (l1c.frame + ((l1c.subframe + 3) / 10)) & 0x1f; //frame_n3;
    u8  target_subframe =  (l1c.subframe + 3) % 10; //subframe_n3;
    u16  target_superframe = (target_frame < l1c.frame) ? (l1c.superframe + 1) : l1c.superframe;
#ifdef ANTI_INTERFERE
    // u16  target_superframe = (target_frame < l1c.frame) ? (l1c.superframe + 1) : l1c.superframe;
    select_chan = get_target_sf_channel(target_superframe, target_frame, target_subframe, l1c.action_n3);
#endif
    set_subframe_structure_type_tlv(select_chan, target_frame, target_subframe, target_superframe); 
}

void set_channel_control_tlv(u8 mode_control, u8 detach_cause)
{
    //send channel control tlv to dsp dlsync
    channel_control_tlv_t channel_control = {0};
    channel_control.mode_control = mode_control;
    channel_control.detach_cause = detach_cause;
    channel_control.nw_type = default_nw_type;
    l1i_set_sys_param(ENUM_TLV_CHANNEL_CONTROL, &channel_control, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(INF, "set_channel_control_tlv %u.%u (sfn %u.%u)",mode_control, detach_cause,l1c.frame,l1c.subframe);
}


void set_node_specific_config_tlv()
{
    localNodeInfos_t * pLocalNodeInfo = get_local_node_infos();

    node_specific_config_tlv_t node_specific_config = {0};
    node_specific_config.ante_bitmap_rx = (u8)l1c.rx_ante_bitmap;
    node_specific_config.ante_bitmap_tx = (u8)l1c.tx_ante_bitmap;

    node_specific_config.node_category = (u8)l1c.node_category;
    node_specific_config.tx_bw = l1c.bw_index;
    node_specific_config.ctrl_bw = l1c.ctrl_bw_index;
    node_specific_config.nodeid = l1c.node_id;//should set by app when l1c init
    node_specific_config.agc_ref = pLocalNodeInfo->agcRefLevel;
    node_specific_config.tx_power = pLocalNodeInfo->txPower;
    node_specific_config.afc_calibration = l1c.afc_config.afc_calibration;//pLocalNodeInfo->afcCalibration;
    node_specific_config.networkId = pLocalNodeInfo->networkId;
    
    l1i_set_sys_param(ENUM_TLV_NODE_SPECIFIC_CONFIG, &node_specific_config, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(INF, "node specific cfg %u:%u, BW:%u %u, ID:%u:sf(%u.%u) AGC:%u.%u",
        l1c.rx_ante_bitmap, l1c.tx_ante_bitmap, l1c.bw_index, l1c.ctrl_bw_index, l1c.node_id, 
        l1c.frame, l1c.subframe, pLocalNodeInfo->agcRefLevel, l1c.afc_config.afc_calibration);
}


void set_rf_config_tlv()
{
#ifndef WIN32
    if (TX_NULL== g_pRfConfig)
    {
        plLog(ERR, "start confirm when NO rf configinfo,next:%u, mode:%u", 
            l1c_phyctrl.phy_next_msg, l1c_phyctrl.phyctrl_mode);
        return;
    }
    dsp_rf_cfg_tlv_t dsp_rf_cfg = {0};
    dsp_rf_cfg.u16RFPlatform = g_rfPlatform;
    dsp_rf_cfg.u16CalibrationFlag = g_pRfConfig->u16CalibrationFlag;
    dsp_rf_cfg.u16AfcSlop = g_pRfConfig->u16AfcSlop;
    dsp_rf_cfg.u16AfcInitCtrlWord = g_pRfConfig->u16AfcInitCtrlWord;

    memcpy(&dsp_rf_cfg.stRxGainOffset, &g_pRfConfig->stRxGainOffset, sizeof(rx_gainOffset_t));
    memcpy(&dsp_rf_cfg.astIQAjustConfig[0], &g_pRfConfig->astIQAjustConfig[0], MAX_TX_ANT_NUM * sizeof(RF_IQAJUST_STRU));
    memcpy(&dsp_rf_cfg.stPowerAjustConfig, &g_pRfConfig->stPowerAjustConfig, sizeof(RF_POWERADJUST_STRU));
    
    l1i_set_sys_param(ENUM_TLV_RF_CONFIG, &dsp_rf_cfg, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(INF, "set rf cfg AFC=0x%x",dsp_rf_cfg.u16AfcInitCtrlWord);    
#endif
}

//g_pRfConfig
void set_gain_table0_tlv()
{
    if (TX_NULL== g_pRfConfig)
    {
        plLog(ERR, "set_gain_table0_tlv when NO rf configinfo,next:%u, mode:%u", 
            l1c_phyctrl.phy_next_msg, l1c_phyctrl.phyctrl_mode);
        return;
    }
    dsp_gain_tbl_tlv_t dsp_gain_tbl = {0};
    //memcpy(&dsp_gain_tbl.stGainSubTable, &g_pRfConfig->stGainTable[0], sizeof(dsp_gain_tbl_tlv_t));
    l1i_set_sys_param(ENUM_TLV_GAIN_TABLE_CONFIG0, &dsp_gain_tbl, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(INF, "set gain table 0");    
}

void set_gain_table1_tlv()
{
    if (TX_NULL== g_pRfConfig)
    {
        plLog(ERR, "set_gain_table1_tlv when NO rf configinfo,next:%u, mode:%u", 
            l1c_phyctrl.phy_next_msg, l1c_phyctrl.phyctrl_mode);
        return;
    }
    dsp_gain_tbl_tlv_t dsp_gain_tbl = {0};
    //memcpy(&dsp_gain_tbl.stGainSubTable, &g_pRfConfig->stGainTable[1], sizeof(dsp_gain_tbl_tlv_t));
    l1i_set_sys_param(ENUM_TLV_GAIN_TABLE_CONFIG1, &dsp_gain_tbl, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(INF, "set gain table");    
}

void set_node_search_control_tlv(u8 search_flag, u8 search_type)
{
    node_search_control_tlv_t node_search_control = {0};
#ifdef ANTI_INTERFERE	
    node_search_control.carr_freq_idx = l1c.carrier_freq;
#else
    node_search_control.carr_freq = l1c.carrier_freq;
#endif
    node_search_control.ns_flag = search_flag;
    node_search_control.ns_type = search_type;
    l1i_set_sys_param(ENUM_TLV_NODE_SEARCH_CONTROL, &node_search_control, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(TRC, "set_node_search_control_tlv %u, %u, %u",search_flag,search_type, l1c.carrier_freq);
}


#ifdef ANTI_INTERFERE
void set_fast_lock_tlv()
{
    fast_lock_tlv_t fast_lock = {0};
    intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();

    fast_lock.initChanFreq = pIntfParamInfos->initChanFreq;
    fast_lock.chanNum = pIntfParamInfos->chanNum;
    fast_lock.chanInterval = pIntfParamInfos->chanInterval;
    fast_lock.maxDataBW = pIntfParamInfos->maxDataBw;
    fast_lock.hopBW = pIntfParamInfos->hopBw;
    memcpy(fast_lock.chanMask, pIntfParamInfos->chanMask,16 * sizeof(u8));
    l1i_set_sys_param(ENUM_TLV_FAST_LOCK_CONFIG, &fast_lock, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(INF, "set_fast_lock_tlv %u, %u, %u,%u",fast_lock.initChanFreq,fast_lock.chanNum,fast_lock.chanInterval,fast_lock.maxDataBW);
}

u8 channelNumPerMeas[3][4] = {{25,12,5,2},{50,25,10,5},{100,50,20,10}};
//FLOOR (25,50,100 /1,2,5,10)

void set_init_interference_tlv(u8 intfDetMode, u8 detCycNum, u8 detProcMode)
{
    intf_init_cfg_tlv_t inin_intf_cfg = {0};
    intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();

    inin_intf_cfg.intfDetMode = intfDetMode;
    inin_intf_cfg.detProcMode = detProcMode;
    inin_intf_cfg.detCycNum = detCycNum;
    //to do freqSwitchMode
    memcpy(inin_intf_cfg.hop_freq, pIntfParamInfos->hopChan, 8 * sizeof(u8));
    l1i_set_sys_param(ENUM_TLV_INTF_INIT_CONFIG, &inin_intf_cfg, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(TRC, "set_init_interference_tlv %u, %u, %u", inin_intf_cfg.intfDetMode, inin_intf_cfg.detProcMode, inin_intf_cfg.detCycNum);
}

//void set_interference_detect_tlv()
//{
//    intf_detect_cfg_tlv_t intf_cfg = {0};
//    l1i_set_sys_param(ENUM_TLV_INTF_DETECT_CONFIG, &intf_cfg, 1);
//    l1c.dsp_command.config_req = 1; 
//    plLog(DBG, "set_interference_detect_tlv %u \r\n", intf_cfg.target_sfn);
//}

void set_get_intf_dec_tlv()
{
    intf_get_intf_dec_tlv_t intf_res = {0};
    intf_res.intf_dec_fb = 1;  // 1: need res, 0: do nothing
    intf_res.chansel_threshold = 1;

    l1i_set_sys_param(ENUM_TLV_INTF_DECISION, &intf_res, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(DBG, "intf_get_intf_dec_tlv %u",intf_res.intf_dec_fb);
}
void set_dsp_reset_tlv()
{
    l1i_set_sys_param(ENUM_TLV_DSP_RESET_CONFIG, TX_NULL, 1);
    l1c.dsp_command.config_req = 1; 
    plLog(DBG, "set_dsp_reset_tlv. \n");
}
#endif

//<<<n-4>>> copy pdu slice from harq slice buffer to tx buffer when retx
#ifndef WIN32
void copyHarqSliceToTxBuffer(u8 *txbuffer, Harq_tx_info *harqInfo, Dma_Transfer* pDma)
#else
void copyHarqSliceToTxBuffer(u8* txbuffer, Harq_tx_info* harqInfo)
#endif
{
    if (TX_NULL == txbuffer)
    {
        plLog(ERR, "allocatedSliceBuffer null txbuffer");
        return;
    }
    
    u8* ptmp = txbuffer + sizeof(subframe_config_t);//
    u16 sliceid = 0;

    for (u8 i = 0; i < harqInfo->dataBuffer.buffernum; i++)
    {
        sliceid = harqInfo->dataBuffer.sliceId[i];
        if ((sliceid< TOTAL_NUM_OF_HARQ_SLICE_BUFF) && (g_harqSliceBuffer[sliceid].inuse != 0))
        {            
            plLog(TRC, "sliceid:%u,copy 0x%x to 0x%x", sliceid, g_harqSliceBuffer[sliceid].buffer, ptmp);
#ifdef WIN32            
            pl_memcpy(ptmp, g_harqSliceBuffer[sliceid].buffer, MAX_PDU_SLICE_SIZE);//save data to harq slice
#else
            dma_config(ptmp, g_harqSliceBuffer[sliceid].buffer, MAX_PDU_SLICE_SIZE, pDma);
#endif
            //prepare for next silce
            ptmp += MAX_PDU_SLICE_SIZE;
       }
       else
       {
            plLog(ERR, "sliceid:%u", sliceid);
       }
    }
    return;
}

//allocate pdu slice buffers for harq, save buffer addr in g_harqSliceBuffer
void allocate_harq_slice_buffers(void)
{
    u8* pSliceData  = TX_NULL;
    for (u16 i = 0; i < TOTAL_NUM_OF_HARQ_SLICE_BUFF; i++)
    {
        //get harq buffer
        if(TX_SUCCESS == osalBlockGet(&harqPool, pSliceData))
        {
            g_harqSliceBuffer[i].buffer = pSliceData;
        }
        else
        {
            plLog(FATAL, "allocate buffer %u fail",i);
        }
    }
    return;
}

/* this function reset harq feedback buffer & harq slice buffer & harq schedule info*/
void reset_all_harq_process()
{
    //reset harq buffer
    if (l1c.harq_process_num != 0)
    {
        // memset(&g_harqFeedback, 0, sizeof(g_harqFeedback));
        g_harqFeedback.new_fb_mask = 0;
        for (int i = 0; i < MAX_NODE_NUM; i++)
        {
            g_harqFeedback.fb[2*i] = 0x3fffffffffffffff;     //default all dtx, todo cqi
            g_harqFeedback.fb[2*i+1] = 0xffffffffffffffff;//default all dtx, todo cqi
        }
        memset(&g_harqinfo, 0, MAX_NODE_NUM * sizeof(Harq_tx_table));
        for (int  i = 0; i < TOTAL_NUM_OF_HARQ_SLICE_BUFF; i++)
        {
            g_harqSliceBuffer[i].inuse = 0;
        }
        l1c.freeSliceNum = TOTAL_NUM_OF_HARQ_SLICE_BUFF;
        // reset harq slice allocator.
        sliceAllocator_init(&g_harqSliceAllocator);
    }
    return;
}

/* this function release one harq process*/
void releaseHarqProcess(Harq_tx_info* harqInfo)
{
    u8 i = 0;
    u16 sliceId = TOTAL_NUM_OF_HARQ_SLICE_BUFF;
    u8 ndi = harqInfo->ndi;//save ndi
    sliceAllocator_t* pAlloc = &g_harqSliceAllocator;
    u16 sliceArr[MAX_BATCH_SIZE] = {0};
    u16 sliceNum = 0;
    //release buffer slices !!!reset g_harqinfo;
    for (i = 0; i < harqInfo->dataBuffer.buffernum; i++)
    {
        sliceId = harqInfo->dataBuffer.sliceId[i];
        if (sliceId < TOTAL_NUM_OF_HARQ_SLICE_BUFF)
        {
            g_harqSliceBuffer[sliceId].inuse = 0;
            // recycle harq slice to free list.
            // slice_free(pAlloc, sliceId);
            sliceArr[sliceNum++] = sliceId;
            //pl_memset(g_harqSliceBuffer[i].buffer, 0, MAX_PDU_SLICE_SIZE);
            l1c.freeSliceNum++;
            plLog(TRC, "FREE harq slice:%u\r\n",sliceId);
        }
        else
        {
            plLog(ERR, "sliceId :%u err,i:%u,buffernum:%u", sliceId, i, harqInfo->dataBuffer.buffernum);
        }
    }
#ifndef WIN32
    slice_free_batch(pAlloc, sliceNum, sliceArr);
#endif
    //inUse = 0; tx_num = 0; payload_size = 0; buffernum = 0;
    pl_memset(harqInfo, 0, sizeof(Harq_tx_info));
    harqInfo->ndi = ndi;//NOT CLEAR NDI
    return;
}

//<<<n-4>>> check and release the timeout process of target node,
//input target_node_id :ensure target_node_id valid outside
u8 checkTimeoutHarqProcess(u8 target_node_id)
{
    Harq_tx_info* harq_tx_info = g_harqinfo[target_node_id - 1].harq_tx_info;
    u16 cur_Xfn = (((l1c.superframe & 0x7) << 5) + l1c.frame) * 10 + l1c.subframe;
    u16 lastXfn = 0;
    u16 diff_frame = 0;
    u8 retxPduNum = 0; //the payload need NW sch for timeout caused retx
    L1C_NW_RETX_PDU_DEMAND_MSG_S *reTxPduDemand = TX_NULL; 

    // loop all HARQ ID from 0~30 to check if HARQ timeout and update HARQ info accordingly
    for (u8 harqIdx = 0; harqIdx <=  l1c.max_valid_harq_id; harqIdx++)
    {
        if (harq_tx_info[harqIdx].inUse == 1)
        {
            lastXfn = harq_tx_info[harqIdx].lastTxXfn;
            diff_frame = (cur_Xfn < lastXfn) ? (MAX_XFN_COUNT_FOR_HARQ + cur_Xfn - lastXfn) : (cur_Xfn - lastXfn);
            plLog(TRC, "checkto node %u harqid %u in use xfn:%u,%u", target_node_id, harqIdx, cur_Xfn, lastXfn);

            // Check if this HARQ process timeout.update HarqInfo
            if (diff_frame >= HARQ_TIMEOUT_SUBFRAME)
            {
                Harq_tx_info* harq_info = &g_harqinfo[target_node_id -1].harq_tx_info[harqIdx];
                u8 tx_num_before = harq_info->tx_num;
                u8 rv_before = harq_info->rv_index;
                u8 next_op_before = harq_info->next_operation;
                u8 timeout_before = harq_info->timeoutflag;
                u8 has_req_before = harq_info->hasPduReqSent;
                plLog(DBG, "node %u harqid %u timeout xfn:%u,%u,tx num%u",
                    target_node_id, harqIdx, cur_Xfn, lastXfn, harq_info->tx_num);
                plLog(DBG, "HARQ_TIMEOUT_DETAIL node:%u harqId:%u curXfn:%u lastXfn:%u diff:%u tx_num:%u rv:%u nextOp:%u timeoutflag:%u hasReq:%u maxTx:%u retxBefore:%u",
                    target_node_id, harqIdx, cur_Xfn, lastXfn, diff_frame,
                    tx_num_before, rv_before, next_op_before, timeout_before,
                    has_req_before, l1c.max_harq_tx, retxPduNum);
                if (harq_info->tx_num < l1c.max_harq_tx)
                { 
                    if (harq_tx_info[harqIdx].next_operation == WAIT_FEEDBACK)//last tx data has sendout, but no fb, fb may lost, treate as dtx
                    {
                        harq_info->next_operation = WAIT_RETX;
                        // rv 0 softbit is mandatory, so when rv 0 lost, still send 0, else send next rv
                        harq_info->rv_index = (harq_info->rv_index == 0) ? 0 : ((harq_info->rv_index+1) & 0x03);
                        retxPduNum++;
                        harq_info->hasPduReqSent = 1;
                    }
                    else //(next_operation == WAIT_RETX) last retx data did not sendout
                    {
                        if (!harq_info->hasPduReqSent)
                        {
                            retxPduNum++;
                            harq_info->hasPduReqSent = 1;
                            plLog(WARN, "nodeid:%u,harqid:%u,last:%u,tx_num:%u\r\n",target_node_id,harqIdx,harq_info->lastTxXfn,harq_info->tx_num);
                        }
                        //harq_info->timeoutflag = 1;
                        // time out again not request new retxPduNum, still use last rv_index, wait schedule
                        if ((diff_frame + harq_info->tx_num * HARQ_TIMEOUT_SUBFRAME) > HARQ_TIMEOUT_MAX)
                        {   //timeout rach max, release harq process
                             releaseHarqProcess(harq_info);
                        }                       
                    }                        
                    harq_info->timeoutflag = 1;
                    plLog(INF, "nodeid:%u,harqid:%u timeout,tx:%u,rv:%u,freeSliceNum%u\r\n", target_node_id, harqIdx, harq_info->tx_num,harq_info->rv_index,l1c.freeSliceNum);
                    plLog(DBG, "HARQ_TIMEOUT_RESULT node:%u harqId:%u tx_num:%u rv:%u nextOp:%u timeoutflag:%u hasReq:%u retxAfter:%u freeSliceNum:%u",
                        target_node_id, harqIdx, harq_info->tx_num,
                        harq_info->rv_index, harq_info->next_operation,
                        harq_info->timeoutflag, harq_info->hasPduReqSent,
                        retxPduNum, l1c.freeSliceNum);
                }
                else
                { //if re tx time rach max,release harq process
                    plLog(DBG, "HARQ_TIMEOUT_RELEASE node:%u harqId:%u tx_num:%u rv:%u nextOp:%u diff:%u maxTx:%u",
                        target_node_id, harqIdx, harq_info->tx_num,
                        harq_info->rv_index, harq_info->next_operation,
                        diff_frame, l1c.max_harq_tx);
                    releaseHarqProcess(harq_info);
                }
            }
        }
    }
    // timeout retx pduNum should notice NW
    if((retxPduNum > 0) && (TX_SUCCESS == osalBlockGetApi((void**)&reTxPduDemand, MSG_BLOCK, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S), 0, __func__, __LINE__))) 
    {
        plLog(INF, "timeout retx,L1C_NW_RETX_PDU_DEMAND_MSG_S %u",retxPduNum);
        pl_memset(reTxPduDemand, 0, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S));
        reTxPduDemand->nodeNum = 1;
        reTxPduDemand->byteReqPtr[0].pduNum = retxPduNum;
        reTxPduDemand->byteReqPtr[0].target_node_id = target_node_id;
#ifndef DYN_SF_SCHDL		
        ps_SendMsg(L1C_TASK_ID, L1C_NW_RETX_PDU_DEMAND, NW_TASK_ID, (u32 *)reTxPduDemand, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S));
#else
		ps_SendMsg(L1C_TASK_ID, L1C_MAC_RETX_PDU_DEMAND, MAC_TX_TASK_ID, (u32 *)reTxPduDemand, sizeof(L1C_MAC_RETX_PDU_DEMAND_MSG_S));
#endif		
    }
    return retxPduNum;
}
#if 0
u32 reTxWeightCalc(u32 age, u32 txTimes, u32 timeout){
    const u32 timeout_TH = HARQ_TIMEOUT_SUBFRAME;
    const u32 alpha = 1000;
    const u32 W_tx = 5;
    const u32 W_age = 8;
    const u32 W_kLive = 12;
    u32 timeoutFac = (timeout > 0) ? (age - timeout_TH) : 0;
    txTimes = (txTimes == 0) ? 1 : txTimes;
    txTimes = (txTimes >= (MAX_HARQ_RETX_NUM-1) ) ? (MAX_HARQ_RETX_NUM-1) : txTimes;
    age = (timeout > 0) ? timeout_TH : age;
    return alpha * timeoutFac + W_tx * txTimes + W_age * age + W_kLive/(MAX_HARQ_RETX_NUM - txTimes);
}
#else
u32 reTxWeightCalc(u32 age, u32 txTimes, u32 timeout) {
    // ====== const and threshold ========
    const u32 timeout_TH = HARQ_TIMEOUT_SUBFRAME;    // timeout
    const u32 AGE_TH = 45;                                                 // age threshold
    const u32 MAX_RETX = MAX_HARQ_RETX_NUM;           //  max transmission times.
    
    // ====== dynamic weight ===========
    // calibrated weight, satisfiy the devidiing point weight(44,3) ~~ weight(46,2) 
    u32 W_tx, W_age;
    if (age > AGE_TH) {
        // stage 2: age > 45
        // (W_age : W_tx) = 6 : 4 = 1.5 : 1
        W_tx = 4;
        W_age = 6;
    } else {
        // stage 1: age <= 45
        // (W_tx : W_age) = 7 : 6 = 1.17 : 1
        W_tx = 7;
        W_age = 6;
    }
    
    // timeout factor
    const u32 alpha = 1000;
    // keeping-alive factor
    const u32 W_kLive = 8;
    
    // ===== input param handling =======
    // 3.1 timeout check
    u32 timeoutFac = (timeout > 0) ? (age - timeout_TH) : 0;
    // 3.2 tx times handling
    if (txTimes == 0) {
        txTimes = 1;  // base weight, could be uesless, but here, we just handling it as it is.
    }
    if (txTimes > (MAX_RETX - 1)) {
        txTimes = MAX_RETX - 1; // zero deviding protection
    }
    // 3.3 age protection for timeout
    u32 age_for_weight = (timeout > 0) ? timeout_TH : age;
    
    // ==================== 4. weight calc====================
    // weight = timeout + retx + age  + keep-alive
    u32 total_weight = (alpha * timeoutFac)
                     + (W_tx * txTimes)
                     + (W_age * age_for_weight)
                     + (W_kLive / (MAX_RETX - txTimes));
    
    return total_weight;
}
#endif
//<<<n-4>>>
// Determine available retx HARQ ID(pair)
// Input:
// 1. target_node_id:   target node id
// 2. allowed_tbBitmap: the maximum allowed tbBitmap, 1 or 3
// 3. maxTbSize: the tb size limitation for retx(for one tb)
// Output:
// 1. l1c.tx_harq_id[], the allocated HARQ process ID(PAIR), when both tx_harq_id[0]&[1] valid
//      it is a harq id pair, if only one harq process use tx_harq_id[0] 
// return:
// valid harq process number for Retx
// u8 selectRetxHarqId(u8 target_node_id, u8 allowed_tbBitmap, u16 maxTbSize)
#ifndef WIN32
Dma_Transfer g_HarqDmaDataMvOut = {0};
#endif
u8 selectRetxHarqId(u8 target_node_id, u8 allowed_tbBitmap, u16 allowedMaxTb)
{
    BOOL hasRetx = TX_FALSE;
    u8 harqIdx = 0;
    Harq_tx_info* harq_tx_info = g_harqinfo[target_node_id - 1].harq_tx_info;
    // u8 maxTxNum = 0;
    u8 candHarqId = INVALID_HARQ_ID; //set default not use harq
    u16 cur_Xfn = (((l1c.superframe & 0x7) << 5) + l1c.frame) * 10 + l1c.subframe;
    u32 maxW = 0;
#ifndef WIN32
    Dma_Transfer* pDma = &g_HarqDmaDataMvOut;
    dma_config_init(pDma);
#endif

    //l1c.tx_harq_id[0][1] init to INVALID_HARQ_ID in resetPreScheduleParameter already
    // loop all valid HARQ ID to select Retx HARQ process
    for (harqIdx = 0;  harqIdx <=  l1c.max_valid_harq_id; harqIdx++)
    {
        //if ((harq_tx_info[harqIdx].next_operation == WAIT_RETX) && (harq_tx_info[harqIdx].payload_size <= maxTbSize))
#if RETX_WITH_FB_EN
        BOOL oversizedRv0 = ((harq_tx_info[harqIdx].rv_index == 0) && (harq_tx_info[harqIdx].payload_size > allowedMaxTb));
#else
        BOOL oversizedRv0 = FALSE;
#endif
        BOOL waitReTx = (harq_tx_info[harqIdx].inUse == 1) && (harq_tx_info[harqIdx].next_operation == WAIT_RETX);
        if (waitReTx && (!oversizedRv0)) // do not consider harq-retx tbs fitting
        {
#if 0
            if(harq_tx_info[harqIdx].timeoutflag == 1)
            {
                hasRetx = TX_TRUE;
                candHarqId = harqIdx;
                harq_tx_info[harqIdx].timeoutflag = 0;
                plLog(DBG, "select retx harq %u txnum:%u(+1) for retx timeout first",candHarqId,harq_tx_info[harqIdx].tx_num);
                break;
            }
            // HARQ process with maximum tx_num has higher priority
            if (harq_tx_info[harqIdx].tx_num > maxTxNum)
            {
                // A free HARQ process is found
                hasRetx = TX_TRUE;
                maxTxNum = harq_tx_info[harqIdx].tx_num;
                candHarqId = harqIdx;
                plLog(DBG, "select retx harq %u txnum:%u(+1)",candHarqId,harq_tx_info[harqIdx].tx_num);
            }
#endif
            u16 lastXfn = harq_tx_info[harqIdx].lastTxXfn;
            u32 age = (cur_Xfn < lastXfn) ? (MAX_XFN_COUNT_FOR_HARQ + cur_Xfn - lastXfn) : (cur_Xfn - lastXfn);
            u32 currW = reTxWeightCalc(age, harq_tx_info[harqIdx].tx_num, harq_tx_info[harqIdx].timeoutflag);
            if(currW > maxW){
                hasRetx = TX_TRUE;
                candHarqId = harqIdx;
                maxW = currW;
            }
        }else if(waitReTx){
         plLog(DBG, "Retx only: harq %u is oversized %u > %u", harqIdx, harq_tx_info[harqIdx].payload_size, allowedMaxTb);
     
        }

			
    }

    //find valid harq need retx, check whether can send 2 retx tb in this subframe
    //only when pair processes both wait retx and has same ratype and tb size can send in one SF
    if (hasRetx)
    {
        plLog(DBG, "HARQ_RETX_SELECT_DETAIL node:%u mode:retx_only candHarq:%u allowedBitmap:%u allowedTb:%u weight:%u tx_num:%u rv:%u timeoutflag:%u payload:%u nextOp:%u",
            target_node_id, candHarqId, allowed_tbBitmap, allowedMaxTb, maxW,
            harq_tx_info[candHarqId].tx_num, harq_tx_info[candHarqId].rv_index,
            harq_tx_info[candHarqId].timeoutflag, harq_tx_info[candHarqId].payload_size,
            harq_tx_info[candHarqId].next_operation);
        harq_tx_info[candHarqId].timeoutflag = 0;
        harq_tx_info[candHarqId].txLocked = TRUE;
        l1c.tx_harq_id[0] = candHarqId;//if no harq id pair, set harq_id[0] first, then check if can allocate harq pair
        // For allowed_tbBitmap=3, try to allocate as much TB for retx as possible
        if ((allowed_tbBitmap == 3) && (candHarqId < 62)) //harqid 30 do not have pair
        {
            if (0 == (candHarqId & 0x1) )
            {  //only both harq process valid,  tbsize same and use raType 0 support 2tb retx 
               // delete cond: (harq_tx_info[candHarqId+1].payload_size <= maxTbSize) &&
                if ((harq_tx_info[candHarqId+1].inUse == 1) &&
                    (harq_tx_info[candHarqId+1].next_operation == WAIT_RETX) &&
                    (harq_tx_info[candHarqId+1].raType == harq_tx_info[candHarqId].raType) &&
                    (harq_tx_info[candHarqId+1].mcs == harq_tx_info[candHarqId].mcs))
                {
                    l1c.tx_harq_id[0] = candHarqId;
                    l1c.tx_harq_id[1] = candHarqId+1;
                   harq_tx_info[candHarqId].txLocked = TRUE;
                   harq_tx_info[candHarqId+1].txLocked = TRUE;
#ifndef WIN32
                    //two tb to retx, copy slice buffer to txbuffers
                    copyHarqSliceToTxBuffer(l1c.txbuffer[0], &(harq_tx_info[l1c.tx_harq_id[0]]), pDma);
                    copyHarqSliceToTxBuffer(l1c.txbuffer[1], &(harq_tx_info[l1c.tx_harq_id[1]]), pDma);
                    harq_tx_info[candHarqId+1].timeoutflag = 0;
                    dma_trigger_transfer(HARQ_DATA_MV_OUT, pDma, __func__, __LINE__);
#else
                    //two tb to retx, copy slice buffer to txbuffers
                    copyHarqSliceToTxBuffer(l1c.txbuffer[0], &(harq_tx_info[l1c.tx_harq_id[0]]));
                    copyHarqSliceToTxBuffer(l1c.txbuffer[1], &(harq_tx_info[l1c.tx_harq_id[1]]));
                    harq_tx_info[candHarqId + 1].timeoutflag = 0;
#endif
                    plLog(DBG, "Retx harq(%u,%u)", l1c.tx_harq_id[0],l1c.tx_harq_id[1]);
                    plLog(DBG, "HARQ_RETX_SELECT_PAIR node:%u harq0:%u harq1:%u tx0:%u rv0:%u tx1:%u rv1:%u",
                        target_node_id, l1c.tx_harq_id[0], l1c.tx_harq_id[1],
                        harq_tx_info[l1c.tx_harq_id[0]].tx_num,
                        harq_tx_info[l1c.tx_harq_id[0]].rv_index,
                        harq_tx_info[l1c.tx_harq_id[1]].tx_num,
                        harq_tx_info[l1c.tx_harq_id[1]].rv_index);
                    return 2;
                }
            }
            else
            {  //only both harq process valid, tbsize same and use raType 0 support 2tb retx 
                //delete cond: (harq_tx_info[candHarqId-1].payload_size <= maxTbSize) &&
                if ((harq_tx_info[candHarqId-1].inUse == 1) &&
                    (harq_tx_info[candHarqId-1].next_operation == WAIT_RETX) &&
                    (harq_tx_info[candHarqId-1].raType == harq_tx_info[candHarqId].raType) &&
                    (harq_tx_info[candHarqId-1].mcs == harq_tx_info[candHarqId].mcs))
                {
                    l1c.tx_harq_id[0] = candHarqId-1;
                    l1c.tx_harq_id[1] = candHarqId;
                   harq_tx_info[candHarqId-1].txLocked = TRUE;
                   harq_tx_info[candHarqId].txLocked = TRUE;
#ifndef WIN32
                    //two tb to retx, copy slice buffer to txbuffers
                    copyHarqSliceToTxBuffer(l1c.txbuffer[0], &(harq_tx_info[l1c.tx_harq_id[0]]), pDma);
                    copyHarqSliceToTxBuffer(l1c.txbuffer[1], &(harq_tx_info[l1c.tx_harq_id[1]]), pDma);
                    harq_tx_info[candHarqId-1].timeoutflag = 0;
                    dma_trigger_transfer(HARQ_DATA_MV_OUT, pDma, __func__, __LINE__);
#else
                    //two tb to retx, copy slice buffer to txbuffers
                    copyHarqSliceToTxBuffer(l1c.txbuffer[0], &(harq_tx_info[l1c.tx_harq_id[0]]));
                    copyHarqSliceToTxBuffer(l1c.txbuffer[1], &(harq_tx_info[l1c.tx_harq_id[1]]));
                    harq_tx_info[candHarqId - 1].timeoutflag = 0;
#endif
                    plLog(DBG, "Retx harq(%u-%u)", l1c.tx_harq_id[0],l1c.tx_harq_id[1]);
                    plLog(DBG, "HARQ_RETX_SELECT_PAIR node:%u harq0:%u harq1:%u tx0:%u rv0:%u tx1:%u rv1:%u",
                        target_node_id, l1c.tx_harq_id[0], l1c.tx_harq_id[1],
                        harq_tx_info[l1c.tx_harq_id[0]].tx_num,
                        harq_tx_info[l1c.tx_harq_id[0]].rv_index,
                        harq_tx_info[l1c.tx_harq_id[1]].tx_num,
                        harq_tx_info[l1c.tx_harq_id[1]].rv_index);
                    return 2;
                }
            }
        }
#ifndef WIN32
        //else one tb to retx, copy slice buffer to txbuffer0
        copyHarqSliceToTxBuffer(l1c.txbuffer[0], &(harq_tx_info[l1c.tx_harq_id[0]]), pDma);
        dma_trigger_transfer(HARQ_DATA_MV_OUT, pDma, __func__, __LINE__);
#else
        //else one tb to retx, copy slice buffer to txbuffer0
        copyHarqSliceToTxBuffer(l1c.txbuffer[0], &(harq_tx_info[l1c.tx_harq_id[0]]));
#endif
        plLog(DBG, "Retx harq(%u)", l1c.tx_harq_id[0]);
        plLog(DBG, "HARQ_RETX_SELECT_SINGLE node:%u harq:%u tx:%u rv:%u timeoutflag:%u payload:%u",
            target_node_id, l1c.tx_harq_id[0],
            harq_tx_info[l1c.tx_harq_id[0]].tx_num,
            harq_tx_info[l1c.tx_harq_id[0]].rv_index,
            harq_tx_info[l1c.tx_harq_id[0]].timeoutflag,
            harq_tx_info[l1c.tx_harq_id[0]].payload_size);
        return 1;
    }
    return 0;
}

u8 selectRetxHarqIdWithFb(u8 target_node_id, u16 allowedMaxTb)
{
    BOOL hasRetx = TX_FALSE;
    u8 harqIdx = 0;
    Harq_tx_info* harq_tx_info = g_harqinfo[target_node_id - 1].harq_tx_info;
    // u8 maxTxNum = 0;
    u8 candHarqId = INVALID_HARQ_ID; //set default not use harq
    u16 cur_Xfn = (((l1c.superframe & 0x7) << 5) + l1c.frame) * 10 + l1c.subframe;
    u32 maxW = 0;
#ifndef WIN32
    Dma_Transfer* pDma = &g_HarqDmaDataMvOut;
    dma_config_init(pDma);
#endif

    //l1c.tx_harq_id[0][1] init to INVALID_HARQ_ID in resetPreScheduleParameter already
    // loop all valid HARQ ID to select Retx HARQ process
    for (harqIdx = 0;  harqIdx <=  l1c.max_valid_harq_id; harqIdx++)
    {
        //if ((harq_tx_info[harqIdx].next_operation == WAIT_RETX) && (harq_tx_info[harqIdx].payload_size <= maxTbSize))
#if RETX_WITH_FB_EN
        BOOL oversizedRv0 = ((harq_tx_info[harqIdx].rv_index == 0) && (harq_tx_info[harqIdx].payload_size > allowedMaxTb));
#else
        BOOL oversizedRv0 = FALSE;
#endif
        BOOL waitReTx = (harq_tx_info[harqIdx].inUse == 1) && (harq_tx_info[harqIdx].next_operation == WAIT_RETX);
        if ( waitReTx && (!oversizedRv0)) // do not consider harq-retx tbs fitting
        {
            u16 lastXfn = harq_tx_info[harqIdx].lastTxXfn;
            u32 age = (cur_Xfn < lastXfn) ? (MAX_XFN_COUNT_FOR_HARQ + cur_Xfn - lastXfn) : (cur_Xfn - lastXfn);
            u32 currW = reTxWeightCalc(age, harq_tx_info[harqIdx].tx_num, harq_tx_info[harqIdx].timeoutflag);
            if(currW > maxW){
                hasRetx = TX_TRUE;
                candHarqId = harqIdx;
                maxW = currW;
            }
        }else if(waitReTx){
            plLog(DBG, "Retx with Fb: harq %u is oversized %u > %u", harqIdx, harq_tx_info[harqIdx].payload_size, allowedMaxTb);
        }
    }
    if (hasRetx) 
    {    
        harq_tx_info[candHarqId].timeoutflag = 0;
        harq_tx_info[candHarqId].txLocked= TRUE;
        // only 1 harq proc need to be handled in this case, because the other one is occupied with fb
        // and use id[1] to contain this info.
        l1c.tx_harq_id[1] = candHarqId;
#ifndef WIN32
        copyHarqSliceToTxBuffer(l1c.txbuffer[1], &(harq_tx_info[l1c.tx_harq_id[1]]), pDma);
        dma_trigger_transfer(HARQ_DATA_MV_OUT, pDma, __func__, __LINE__);
#else
        copyHarqSliceToTxBuffer(l1c.txbuffer[1], &(harq_tx_info[l1c.tx_harq_id[1]]));
#endif
        plLog(DBG, "Retx harq(%u)", l1c.tx_harq_id[1]);
        return 1;
    }
    return 0;
}

//<<<n-4>>>preschedule tx time, indicate TX_MAC to fill TX pdu if any 
void send_subframe_tx_ind(u8 frame, u8 subframe,u8 vaildTbBimap,u16 max_tb_size)
{
    //send msg to indicate TX MAC prepare pdu ON n-4 
    L1C_TX_SF_TX_IND_MSG_S *msgbody = TX_NULL;
    if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(L1C_TX_SF_TX_IND_MSG_S), 0, __func__, __LINE__))   
    {
        msgbody->targetFrame = frame;
        msgbody->targetSubframe = subframe;
        msgbody->targetNodeId = l1c.nodeid_n4;
        msgbody->pschDataType = l1c.subframe_datatype_n4;
        msgbody->reserve = l1c.ctrl_kind_n4;
        msgbody->tbBitmap = vaildTbBimap;
        //TX do not use pduBufferid, it just fill the buffer id into Shared Pdu buffer info let L1C check 
        msgbody->pduBufferid = l1c.tx_buffer_id;
        msgbody->pduBuffer[0] = l1c.txbuffer[0] + sizeof(subframe_config_t);
        msgbody->pduBuffer[1] = l1c.txbuffer[1] + sizeof(subframe_config_t);
        
        msgbody->maxTbSize =  max_tb_size; //unit byte
#ifndef WIN32
        msgbody->ttcNxtSfBorder = g_isrLocalTtcSnapShot + TTC_counterPerMs(); // this is for tx mac to calc time budget of how many SDUs being packed into 1 tti
#else
        msgbody->ttcNxtSfBorder = 0;
#endif
#ifdef COEXIST_OPTI_EN
        if (g_l1cTickerConfigTimingAdjust.commandSwitch == 1 && g_l1cTickerConfigTimingAdjust.timing_adj_config.sfn != 0)
        {
            msgbody->dataOff = 1;
        }
        else
        {
            msgbody->dataOff = 0;
        }
#else
        msgbody->dataOff = 0;
#endif
        plLog(TRC,"send_subframe_tx_ind :%u.%u, targetId:%u, bufferid:%u,%u-%u,tbsize:%u\r\n",
            msgbody->targetFrame, msgbody->targetSubframe,
            msgbody->targetNodeId, msgbody->pduBufferid,
            msgbody->pschDataType, msgbody->tbBitmap, msgbody->maxTbSize);

        Shared_Pdu_Buffer_Info *current_pdu_info = &g_pdu_shared_ringbuffer[l1c.tx_buffer_id];
        current_pdu_info->status = PDU_CLEAR;
        current_pdu_info->type = PDU_EMPTY;
        current_pdu_info->numTbDciR = 0;
        current_pdu_info->tbMaskforDciR = 0;
        current_pdu_info->pdu_size[0] = 0;
        current_pdu_info->pdu_size[1] = 0;
        int status = ps_SendMsg(L1C_TASK_ID, L1C_TX_SF_TX_IND, MAC_TX_TASK_ID, (u32 *)msgbody, sizeof(L1C_TX_SF_TX_IND_MSG_S));
        if(status != TX_SUCCESS)
        {
            plLog(ERR, "Fail to send L1C_TX_SF_TX_IND ! \n");
        }
    }
}

//this func fill feedback to one node(p2p, Data subframe) to SpecialPschBuffer, and refresh feedback table
u16 fillHarqFeedBackSingleNode(u8 target_nodeid, u8* specialPschPdu)
{// ensure target_nodeid value outside
    u8* ptmp = 0;
    u16 specialPschSize = 0;
    u8 hasCQI = TX_FALSE;
    u8 oneCqiSize = 8;// a cqi using 5bit, 8bit align
    u32 mask = 0;
    u8 index = target_nodeid - 1;
#if L1_CTPC_EN
    l1c_tpc_feedback_t tpcFeedback = {0};
    u8 ctpcAppended = TX_FALSE;
#endif
    if (g_harqFeedback.new_fb_mask & (1 << (target_nodeid - 1)))//has fb for target node 
    {  
        l1c.has_special_psch = 1;
        //point to start of specialPsch Pdu
        ptmp = specialPschPdu;
        mask = (target_nodeid < l1c.node_id) ? (1 << index) : (1 << (index - 1));
        plLog(TRC,"copy:%x,to adr:%x",mask,ptmp);
        pl_memcpy(ptmp, &mask, sizeof(u32));
        ptmp += sizeof(u32);//move point to fb
        plLog(TRC,"copy:%llx,to adr:%x",g_harqFeedback.fb[index],ptmp);
        pl_memcpy(ptmp, &g_harqFeedback.fb[index*2], 2*sizeof(u64));
        ptmp += 2*sizeof(u64);//move to cqi
        hasCQI = ((g_harqFeedback.fb[index*2] & L1_HARQ_CQI_MSK) != 0);  //CQI at 2nd highest bit
        plLog(TRC,"fillHarqFeedBackSingleNode:%u,new_fb_mask:%x",target_nodeid,g_harqFeedback.new_fb_mask);
    }
    else
    {
        l1c.has_special_psch = 0;
        return 0;
    }

    if (hasCQI)
    {
        //pl_memcpy(ptmp, &cqiValue, sizeof(u8)); //todo copy CQI, one CQI align to 8bit
        // TBD: debug msg here till cqi feature implemented.
        *ptmp = 0xA6;  // just tag a special value here for debug, use 1byte for cqi now  for d2d scenario
        specialPschSize =  (32 + 2*64 + oneCqiSize);//32 bit new_fb_mask, 2*64 bit fb, 
        ptmp++;          // point to next byte. 
        plLog(DBG, "CQI VALID\r\n");
    }
    else
    {
        specialPschSize = (32 + 2*64);
    }
    plLog(DBG, "fillHarqFeedBackSingleNode: Node %u node_mask %u fb_mask 0x%x fb(%llx %llx) specialPschSize %u",
        target_nodeid,
        mask,
        g_harqFeedback.new_fb_mask,
        g_harqFeedback.fb[2*index],
        g_harqFeedback.fb[2*index+1],
        specialPschSize);

#if L1_CTPC_EN
    // Append optional 4-byte TPC measurement feedback after HARQ/CQI.
    {
        const char* ctpcReason = "none";
        s16 ctpcDeltaSnr = 0;
        u8 ctpcBaseRb = 0;
        u8 ctpcAppendRb = 0;

        if (g_l1cTxPwrCtrl.txPwrFixMode == e_TX_PWR_VAL_FIXED){
            ctpcReason = "fixpower";
            plLog(INF, "cTpcFbSkip node:%u reason:%s baseSize:%u appendSize:%u baseRb:%u appendRb:%u delta:%d",
                target_nodeid, ctpcReason, specialPschSize,
                (u16)(specialPschSize + (sizeof(l1c_tpc_feedback_t) << 3)),
                ctpcBaseRb, ctpcAppendRb, ctpcDeltaSnr);
        }else if (prepareTpcFeedbackForPack(target_nodeid - 1, &tpcFeedback, &ctpcDeltaSnr, &ctpcReason)
            && shouldAppendTpcFeedback(target_nodeid - 1, specialPschSize, &tpcFeedback,
                ctpcDeltaSnr, &ctpcBaseRb, &ctpcAppendRb, &ctpcReason)){
            pl_memcpy(ptmp, &tpcFeedback, sizeof(l1c_tpc_feedback_t));
            specialPschSize += (u16)(sizeof(l1c_tpc_feedback_t) << 3);
            ptmp += sizeof(l1c_tpc_feedback_t);
            ctpcAppended = TX_TRUE;
            commitTpcFeedback(target_nodeid - 1, &tpcFeedback);
            plLog(INF, "cTpcFbEnc node:%u rssi:%d snr:%d rsrp:%d agc:%u size:%u delta:%d baseRb:%u appendRb:%u reason:%s",
                target_nodeid, tpcFeedback.rssi_dbm, tpcFeedback.snr_db,
                tpcFeedback.rsrp_dbm, tpcFeedback.agc, specialPschSize,
                ctpcDeltaSnr, ctpcBaseRb, ctpcAppendRb, ctpcReason);
        }else{
            plLog(INF, "cTpcFbSkip node:%u reason:%s baseSize:%u appendSize:%u baseRb:%u appendRb:%u delta:%d",
                target_nodeid, ctpcReason, specialPschSize,
                (u16)(specialPschSize + (sizeof(l1c_tpc_feedback_t) << 3)),
                ctpcBaseRb, ctpcAppendRb, ctpcDeltaSnr);
        }
    }
    l1c.singleNode_special_psch_nodeIdx = target_nodeid-1;
    plLog(INF, "HARQ_FB_PACK_CTPC targetNode:%u ctpcAppended:%u size_after_ctpc:%u rssi:%d snr:%d rsrp:%d agc:%u",
        target_nodeid, ctpcAppended, specialPschSize,
        tpcFeedback.rssi_dbm, tpcFeedback.snr_db,
        tpcFeedback.rsrp_dbm, tpcFeedback.agc);
    plLog(INF, "cTpcFbPayload nodeIdx:%d size:%d", (target_nodeid - 1), specialPschSize);
#endif

#if HARQ_FB_DBG_TAG
    // fill harq debug byte, init debug field
    u32 dbgTag = fillL1HarqFbDbgTag(ptmp, target_nodeid, &specialPschSize);
    plLog(INF, "HarqFbDbgTag:%d %d %d", dbgTag, target_nodeid, specialPschSize);  // debug info
    ptmp = ptmp + 3;               // point to next byte.
#endif

    //clear 1 harq fb for target nodeid
    g_harqFeedback.new_fb_mask ^= (1 << (index));
    g_harqFeedback.fb[2*index] = 0x3fffffffffffffff; //default all fb is DTX, todo cqi
    g_harqFeedback.fb[2*index + 1] = 0xffffffffffffffff; //default all fb is DTX, todo cqi
    return specialPschSize;
}

//this func fill all nodes feedback(broadcast subframe) to SpecialPschBuffer, and clear feedback table
u16 fillHarqFeedBackBroadcast(u8* specialPschPdu)
{
    u8 fb_node_num = 0;
    u8* ptmp = 0;
    u8 i = 0;
    u8 hasCQI = 0;
    u32 CQI = 0;
    u8 cqinum = 0;
    u32 mask = 0;    

    if (g_harqFeedback.new_fb_mask == 0)
    {
        l1c.has_special_psch = 0;
        return 0;
    }
    else
    {
        l1c.has_special_psch = 1;
        ptmp = specialPschPdu;
        //local node do not havefeedback,bit 0~30 for feedback node mask and bit31 for cqienable
        //source nodeid < l1c.node_id, use bit nodeid-1, nodeid > l1c.node_id, use bit nodeid-2
        mask = ((g_harqFeedback.new_fb_mask >> l1c.node_id) << (l1c.node_id-1));
        mask |= (g_harqFeedback.new_fb_mask & ((1<<(l1c.node_id-1)) - 1));
        pl_memcpy(ptmp, &mask, sizeof(u32));
        plLog(TRC,"fillHarqFeedBackBroadcast Copy:%x,to adr:%x,mask:%x,*ptmp", mask,ptmp, g_harqFeedback.new_fb_mask);
        ptmp += sizeof(u32);//move point to 1st fb
    }

    //if target nodeid is broadcast, all feedback should sent
    for (i = 0; i < MAX_NODE_ID; i++)
    {
        if ((g_harqFeedback.new_fb_mask & (1 << i)) != 0) //node has Feedback
        {
            if (i == (l1c.node_id-1))
            {
                plLog(ERR, "local node :%u g_harqFeedback.new_fb_mask 0x%x",l1c.node_id,g_harqFeedback.new_fb_mask);
                continue;
            }

            pl_memcpy((void*)ptmp, &g_harqFeedback.fb[2*i], 2*sizeof(u64));
            plLog(DBG, "fillHarqFeedBackBroadcast specialpsch i:%u, *(%x) %llx %llx",i, ptmp, g_harqFeedback.fb[2*i], g_harqFeedback.fb[2*i+1]);

            ptmp += 2*sizeof(u64); //point to harqFeedback
            fb_node_num++;
            if ((g_harqFeedback.fb[2*i] & L1_HARQ_CQI_MSK) != 0) //CQI at 2nd highest bit
            {
                hasCQI = 1;
                //CQI |= (1<<(5*cqinum)); //todo set cqi
                cqinum++;
            }
            g_harqFeedback.fb[2*i] = 0x3fffffffffffffff; //clear fb, default all fb is DTX
            g_harqFeedback.fb[2*i + 1] = 0xffffffffffffffff; //clear fb, default all fb is DTX
        } //else continte
    }
    plLog(DBG, "mask %u,new_fb_mask 0x%x,fb_node_num:%u",mask,g_harqFeedback.new_fb_mask,fb_node_num);

    g_harqFeedback.new_fb_mask = 0;//clear fb mask
    l1c.singleNode_special_psch_nodeIdx = 0xFF;
    if(hasCQI)
    {
        //todo fill cqi to special psch payload
        pl_memcpy(ptmp, &CQI, sizeof(u32));
        return  (32 + fb_node_num * 64 * 2 + 32) ;
    }
    else
    {
        return (32 + fb_node_num * 64 * 2);//bit  
    }          
}

//<<<n-4 >>> reset l1c parameter every tx preschule occation
void resetPreScheduleParameter()
{
        l1c.phy_tx_flag = 1; // tx time
        l1c.tx_buffer_id = ((l1c.tx_buffer_id + 1) & 0x3);//select next tx buffer ID
        l1c.subframe_datatype_n4 =  get_subframe_datatype(l1c.action_n4);
        l1c.isReTxSf = 0;//clear retx flag at start of preschedule 
        l1c.has_special_psch = 0;//clear feedback flag at start of preschedule 
        l1c.tx_harq_id[0] = INVALID_HARQ_ID;
        l1c.tx_harq_id[1] = INVALID_HARQ_ID;
        l1c.txbuffer[0] = g_sharedPduBuffer[l1c.tx_buffer_id][0] ;
        l1c.txbuffer[1] = g_sharedPduBuffer[l1c.tx_buffer_id][1] ;
        l1c.rbgBitmap = 0;
        l1c.numRbDciR = 0;
        l1c.numRbDciS = 0;
        l1c.mcsAdaDataTx = 0;
}

/* <<<n-4 >>> 
    this function deside what type tx pdu (reTx, netx and W/O harq feedback) to send next
    if reTx will deside  retx harq id and copy data from harq slice buffer to txbuffer
    if with harq feedback will fill Harq Feedback to l1c txbuffer[0], 
    update l1c.preSchTbBimap
prority: Retx Data > Harq Feedback > newtx 

Output:

return:
    specialPschSize size of harqfeedback
*/
u16 pschSchedTypeCalc(u32* bitmap)
{
    u16 specialPschSize = 0; // special pschsize in bit
    u8 allowed_tbBitmap = 0;
    u16 maxTbSize = 0;
    u8 mcs = 0;
    u8 retxNumTo = 0;
    u8 numReTxHarq = 0;
    u8 rbWoDciS = 0;
    u8 mcsAdaBler = 0;
    BOOL fbOpWinDue = FALSE;
#if RETX_WITH_FB_EN
    BOOL fbDensityDue = FALSE;
#endif
    switch (l1c.action_n4)
    {
        case SF_TX_DATA:  //only data subframe may have retx,
            if ((l1c.nodeid_n4 == 0) || (l1c.nodeid_n4 > MAX_NODE_ID) || (l1c.nodeid_n4 == l1c.node_id))
            {
                plLog(ERR, "SF_TX_DATA have err nodeid:%u sf:%u.%u", l1c.nodeid_n4, l1c.frame, l1c.subframe);
                break;
            }
            retxNumTo = checkTimeoutHarqProcess(l1c.nodeid_n4);
            numReTxHarq = 0;
            rbWoDciS = bw_table[l1c.bw_index];
            fbOpWinDue = harqFbOpWinDue(l1c.nodeid_n4);
            // first check any retx needed, 
            allowed_tbBitmap = ((l1c.tx_ante_bitmap == 3) && (l1c.tm == 2)) ? 3:1;
            mcs = getMaxMcsSnr(TX_TRUE, l1c.nodeid_n4);
            // combine adaBlerMcs into consideration.
            updatedSnrMcs2AdaBlerMcs(mcs);  // just based on snr
            mcsAdaBler = getAdaBlerMcs();
            mcs = mcs > mcsAdaBler ? mcs : mcsAdaBler;
            // currently sf1's demod performance is lower than other sf.
            mcs = downgradeSfMcs(l1c.subframe, 1, mcs, 3);
            l1c.mcsAdaDataTx = mcs;
#if RETX_WITH_FB_EN
            fbDensityDue = harqFbDensityDue(l1c.nodeid_n4);
            // maxTbSize = getMaxTbsize(rbWoDciS, l1c.subframe_structure_n4, mcs, bw_table[l1c.bw_index]);
            //check any pdu need retx in harq buffer, select harqid(s)
            // if (selectRetxHarqId(l1c.nodeid_n4, allowed_tbBitmap, maxTbSize) > 0)
            if(fbOpWinDue || fbDensityDue){
                specialPschSize = fillHarqFeedBackSingleNode(l1c.nodeid_n4, l1c.txbuffer[0] + sizeof(subframe_config_t));
                // feedback is required to send because current fb sending-rate is calculated, so fb is not sent as much as possible now.
                // so when there is a fb need to send, we need to choose just 1 tb when there is a 2-tb scenario.
                if(specialPschSize){
                    rbWoDciS -= getSpecialPschRbNum(specialPschSize,l1c.subframe_structure_n4);
                    maxTbSize = getMaxTbsize(rbWoDciS, l1c.subframe_structure_n4, mcs, bw_table[l1c.bw_index]);
                    numReTxHarq = selectRetxHarqIdWithFb(l1c.nodeid_n4, maxTbSize);
                }
            }
            if(specialPschSize == 0){
                maxTbSize = getMaxTbsize(rbWoDciS, l1c.subframe_structure_n4, mcs, bw_table[l1c.bw_index]);
                numReTxHarq = selectRetxHarqId(l1c.nodeid_n4, allowed_tbBitmap, maxTbSize);
            }
            if((specialPschSize)||(numReTxHarq)){
                plLog(DBG, "TimeoutReTx %u SelectRetx %u fbDense|fbOpDue %08x rbWoDciS %u maxTbSize %u", 
                    retxNumTo, numReTxHarq, 
                    ((u32)fbDensityDue)<<16 | fbOpWinDue, 
                    rbWoDciS, maxTbSize);
            }
#else
            maxTbSize = getMaxTbsize(rbWoDciS, l1c.subframe_structure_n4, mcs, bw_table[l1c.bw_index]);
            //check any pdu need retx in harq buffer, select harqid(s)
            // if (selectRetxHarqId(l1c.nodeid_n4, allowed_tbBitmap, maxTbSize) > 0)
            if(fbOpWinDue){
                specialPschSize = fillHarqFeedBackSingleNode(l1c.nodeid_n4, l1c.txbuffer[0] + sizeof(subframe_config_t));
            }
            if(specialPschSize == 0){
                numReTxHarq = selectRetxHarqId(l1c.nodeid_n4, allowed_tbBitmap, maxTbSize);
            }
            plLog(DBG, "L1cTimeoutReTx %u L1selectRetx %u L1FbOpWinDue %u", retxNumTo, numReTxHarq, fbOpWinDue);

#endif
#if RETX_WITH_FB_EN
            if (numReTxHarq > 0)
            {
                l1c.isReTxSf = 1;
                plLog(DBG, "retx sf:%u.%u,%u,maxtbsize:%u", l1c.frame, l1c.subframe, allowed_tbBitmap,maxTbSize);
            }
#else
            if (numReTxHarq > 0)
            {
                l1c.isReTxSf = 1;
                plLog(DBG, "retx sf:%u.%u,%u,maxtbsize:%u", l1c.frame, l1c.subframe, allowed_tbBitmap,maxTbSize);

                /*todo when retx sf, whether can send feedback need to check if still have RB resource, 
                    in phase 1, REtx using 2tb,  HARQ FB won't sent with RETX */
                specialPschSize = 0;
            }
            else //no retx, if have Harq Feedback, fill Harq Feedback to txbuffer0
            {   //single harqfb is awalys enough to fill, the target ptr for special psch start should consider the subheader of data pdu
                // in this case, fbOpWinDue is not due yet, while we could do newTx with fb.
                if(!fbOpWinDue)
                    specialPschSize = fillHarqFeedBackSingleNode(l1c.nodeid_n4, l1c.txbuffer[0] + sizeof(subframe_config_t));
            }
#endif
            if(specialPschSize){
                *bitmap = (1U << (l1c.nodeid_n4-1));
            }
            break;
            
        case SF_TX_BEACON_SF1: // all broadcast sf no retx, can have harq feedback
        case SF_TX_CTRL_DATA:
            // in anti-intf mode, we dont expect harq feedback piggyback on this type of sf.
#ifndef ANTI_INTERFERE
            //get resource needed for special psch and rest resouse is for tb1
            if (l1c.nodeid_n4 < BROADCAST_NODE_ID)
            {
                plLog(ERR, "action %u have err nodeid:%u sf:%u.%u",l1c.action_n4, l1c.nodeid_n4, l1c.frame, l1c.subframe);
            }
            else
            {
                //control or beacon, if have Harq Feedback, fill Harq Feedback to txbuffer0
                //currently just asume specialPsch enough in one sf, todo ,limit it by mcs and bandwidth
                *bitmap = g_harqFeedback.new_fb_mask; // save new fb before handling all fb in broadcast.
                specialPschSize = fillHarqFeedBackBroadcast(l1c.txbuffer[0] + sizeof(subframe_config_t));
                if(specialPschSize == 0){
                    *bitmap = 0;
                }
            }
#endif
            break;
            
        case SF_TX_BEACON_SF0:  //no retx, no feedback
            break;
            
        default:  //err
            plLog(ERR, "action %u nodeid:%u sf:%u.%u",l1c.action_n4, l1c.nodeid_n4, l1c.frame, l1c.subframe);
            break;
    }
    return specialPschSize;
}


/*<<<n-4 >>> when n is TX subframe, deside tx data type(retx/harqfeedback/newtx/newtx_w_HB)
deside ra type and vrb allocate. fill harq feedback to tb0*/
void l1c_tx_preschedule_process()
{
    u8 frame_n4 = (l1c.frame + ((l1c.subframe + 4) / 10)) & 0x1f;
    u8 subframe_n4 = (l1c.subframe + 4) % 10;
	
    topo_t* topoPtr = get_topology();

    l1c.txbuffer[0] = TX_NULL; //clear tx buffer at start of preschedule
    l1c.txbuffer[1] = TX_NULL;
    u16 specialPschSize = 0; // special pschsize in bit
    u8 allowed_tbBitmap_newtx = 0;
    u16 max_tb_size = 0; //only for newtx
    Harq_tx_info* harq_info = TX_NULL;
    u8 mcs = 0;
    u8 mcsAdaBler = 0;
    localNodeInfos_t * pLocalNodeInfo = get_local_node_infos();
    rbResourceAlloc_t *rbRscAlloc = &(pLocalNodeInfo->rbResourceAlloc);
    int txBuffChkInd = 0; // by default, l1c tick tx-mac to check data buffer in per 1ms in dl-ul sync status.
    u32 nodeId = get_own_node_id();
    //check if n+4 is tx time for local node
    if ((SF_TX_BEACON_SF0 == l1c.action_n4) || (SF_TX_BEACON_SF1 == l1c.action_n4)
        ||(SF_TX_CTRL_DATA == l1c.action_n4) || ((SF_TX_DATA == l1c.action_n4)      
//for bug#3533, check the connection is valid or not
        && (topoPtr->connectMap[nodeId -1] & (1L << (l1c.nodeid_n4 - 1)))
        
        ))
    {
        //clear preschedule para
        resetPreScheduleParameter(); 
        //deside what type tx pdu (reTx, netx and W/O harq feedback) to send this SF
        if (l1c.harq_process_num != 0)
        {
            u32 fbMsk = 0;
            specialPschSize = pschSchedTypeCalc(&fbMsk);
            setHarqFbWinCtrlTxFlg((specialPschSize > 0), l1c.isReTxSf, l1c.nodeid_n4, fbMsk);
        }
        if (l1c.isReTxSf)  {
#if !(RETX_WITH_FB_EN)
            // phase1, retx has don't send with harqfeed back, specialPschSize==0
			// disable retx with harq feedback.
            l1c.has_special_psch = 0; 
            specialPschSize = 0;
#endif
            //retx always use same ratype with newtx,  get from harq, the info in harq table was filled in newtx n-3
            harq_info = g_harqinfo[l1c.nodeid_n4 - 1].harq_tx_info;
            if(specialPschSize){
                //phase1, retx has don't send with harqfeed back, specialPschSize==0
                l1c.has_special_psch = 1; 
                l1c.rbStartDciS = rbRscAlloc->rbStartIdxOfHarq;
                l1c.numRbDciS = getSpecialPschRbNum(specialPschSize,l1c.subframe_structure_n4);  //tb0 for special psch, deside by harqfeedback size
                l1c.rbStartDciR = l1c.rbStartDciS + l1c.numRbDciS;

                //retx always use same ratype with newtx,  get from harq, the info in harq table was filled in newtx n-3
                l1c.isRaType2DciR = 1;
                //fill RAtype para, copy from one haerid, for 2tb for one DCI have same rb num, so it can use same config
                l1c.rbgBitmap = 0;
                // re-calc numRbDciR, because in this feature, prb for retx is changed and it will affect rate matching func.
                l1c.numRbDciR = rbRscAlloc->rbStartIdxOfDataHasHarq + rbRscAlloc->rbLenOfDataHasHarq - l1c.rbStartDciR;
                // l1c.numRbRa0 = getPrbNumRaType0(l1c.rbgBitmap, l1c.bw_index);
            }else{
                //retx always use same ratype with newtx,  get from harq, the info in harq table was filled in newtx n-3
                l1c.isRaType2DciR = (u8)harq_info[l1c.tx_harq_id[0]].raType;
#if 0
                //fill RAtype para, copy from one haerid, for 2tb for one DCI have same rb num, so it can use same config
                l1c.rbgBitmap = harq_info[l1c.tx_harq_id[0]].RbBitMap;
                l1c.numRbDciR = harq_info[l1c.tx_harq_id[0]].RbLen; //tb0 for special psch, deside by harqfeedback size
                l1c.rbStartDciR = harq_info[l1c.tx_harq_id[0]].RbStart; //todo at
                l1c.numRbRa0 = getPrbNumRaType0(l1c.rbgBitmap, l1c.bw_index);
#else
                BOOL enRaType2DciR = ((rbRscAlloc->rbTypeNoHarq > 2) && (DATA_SUBFRAME == l1c.subframe_datatype_n4));
                if (l1c.isRaType2DciR){
                    if(enRaType2DciR){
                        l1c.rbStartDciS = rbRscAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbStartIdxOfDataNoHarq;
                        l1c.numRbDciS = 0;
                        l1c.rbStartDciR = l1c.rbStartDciS;
                        l1c.numRbDciR = rbRscAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbLenOfDataNoHarq;
                    }else{
                        l1c.rbStartDciS = 0;
                        l1c.numRbDciS = 0;
                        l1c.rbStartDciR = 0;
                        l1c.numRbDciR = bw_table[l1c.bw_index];
                    }
                }else{
                    if (rbRscAlloc->rbTypeNoHarq > 2){
                        //config type 2 but phase1 beacon subframe use full band type 0
                        l1c.rbgBitmap = getRbgBitmap(l1c.bw_index, (SF_TX_BEACON_SF0 == l1c.action_n4));
                    }else{
                        l1c.rbgBitmap = (rbRscAlloc->rbAllocOfDataNoHarq.rbgBitMap & getRbgBitmap(l1c.bw_index, (SF_TX_BEACON_SF0 == l1c.action_n4)));
                    }
                    l1c.numRbRa0 = getPrbNumRaType0(l1c.rbgBitmap, l1c.bw_index);
                }
#endif
            }
            plLog(DBG, "ReTx, SpSize %d, DciS %u %u,DciR %u %u, RaTypeInfo %u %u %x %u", specialPschSize,
                    l1c.rbStartDciS, l1c.numRbDciS, l1c.rbStartDciR, l1c.numRbDciR, 
                    l1c.isRaType2DciR, rbRscAlloc->rbTypeNoHarq, l1c.rbgBitmap, l1c.numRbRa0);
        } 
        else//newtx
        {
            // combine adaBlerMcs into consideration.
            mcs = getMaxMcsSnr(DATA_SUBFRAME == l1c.subframe_datatype_n4, l1c.nodeid_n4);
            if(DATA_SUBFRAME == l1c.subframe_datatype_n4){
                updatedSnrMcs2AdaBlerMcs(mcs);
                mcsAdaBler = getAdaBlerMcs();
                mcs = mcs > mcsAdaBler ? mcs : mcsAdaBler;
                // currently sf1's demod performance is lower than other sf.
                mcs = downgradeSfMcs(l1c.subframe, 1, mcs, 3);
                l1c.mcsAdaDataTx = mcs;
            }
            if (specialPschSize > 0)//Harq Feedback has been set in txbuffer0, 
            {   //only newtx have special psch
                l1c.has_special_psch = 1;
                /* special psch, only support resource allocation type 2 */
                allowed_tbBitmap_newtx = 0b10;//has harqfeedback, regular PSCH use tb1
                l1c.isRaType2DciR = 1;

                l1c.rbStartDciS = rbRscAlloc->rbStartIdxOfHarq;
                //if (l1c.fixMcsTest)
                //{
                //    l1c.numRbDciS = rbRscAlloc->rbLenOfHarq;
                //    l1c.rbStartDciR = rbRscAlloc->rbStartIdxOfDataHasHarq;
                //    l1c.numRbDciR = rbRscAlloc->rbLenOfDataHasHarq;
                //}
                //else
                //{  //check harqfeedback size and deside rb for DCIS                   
                l1c.numRbDciS = getSpecialPschRbNum(specialPschSize,l1c.subframe_structure_n4);  //tb0 for special psch, deside by harqfeedback size
                l1c.rbStartDciR = l1c.rbStartDciS + l1c.numRbDciS;
                //calc how many rb left for regular psch
                l1c.numRbDciR = rbRscAlloc->rbStartIdxOfDataHasHarq + rbRscAlloc->rbLenOfDataHasHarq - l1c.rbStartDciR;  //rb for regular psch
                //}
                l1c.rbgBitmap = 0; //clear type 0 config
                max_tb_size = getMaxTbsize(l1c.numRbDciR, l1c.subframe_structure_n4, mcs, bw_table[l1c.bw_index]);//max tb for regular PSCH
                plLog(DBG, "with FB, RIV:(%u.%u)(%u.%u),mcs:%u,bitmap:%u,TB:%u",
                    l1c.rbStartDciS, l1c.numRbDciS, l1c.rbStartDciR, l1c.numRbDciR, mcs, allowed_tbBitmap_newtx,max_tb_size);
                //will save rb num in harq later after new tx harq id select
            }
            else //no harq feedback to send on this slot, support type2 and type0
            {
                l1c.has_special_psch = 0; 
                //when no harqfeedback; 2ant, data sf can use tb0 & tb1, MIMO. control/beacon/msg1 sf only use tb0
                allowed_tbBitmap_newtx = 
                    ((DATA_SUBFRAME == l1c.subframe_datatype_n4) && (l1c.tx_ante_bitmap == 3) && (l1c.tm == 2)) ? 3 : 1;
                l1c.isRaType2DciR = ((rbRscAlloc->rbTypeNoHarq > 2) && (DATA_SUBFRAME == l1c.subframe_datatype_n4)) ? 1:0;
                if (l1c.isRaType2DciR)
                {
                    l1c.rbStartDciS = rbRscAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbStartIdxOfDataNoHarq;
                    l1c.numRbDciS = 0;
                    l1c.rbStartDciR = l1c.rbStartDciS;
                    l1c.numRbDciR = rbRscAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbLenOfDataNoHarq;  
                    max_tb_size = getMaxTbsize(l1c.numRbDciR, l1c.subframe_structure_n4, mcs, l1c.numRbDciR);
                    plLog(INF, "NoFB RIV:%u.%u; %u.%u,mcs:%u,bitmap:%u, maxtb:%u", l1c.numRbDciS, l1c.rbStartDciS, 
                        l1c.rbStartDciR, l1c.numRbDciR,mcs, allowed_tbBitmap_newtx, max_tb_size);
                }
                else
                {
                    u32 rbgBitmap = getRbgBitmap(l1c.bw_index, FALSE);
                    u8 numRbRa0Bw = l1c.bw_index;
                    if(SF_TX_BEACON_SF0 == l1c.action_n4){
                        rbgBitmap = getRbgBitmap(l1c.ctrl_bw_index, TRUE);
                        numRbRa0Bw = l1c.ctrl_bw_index;
                    }else if(SF_TX_CTRL_DATA == l1c.action_n4){
                        rbgBitmap = getRbgBitmap(l1c.ctrl_bw_index, FALSE);
                        numRbRa0Bw = l1c.ctrl_bw_index;
                    }

                    if (rbRscAlloc->rbTypeNoHarq > 2) //config type 2 but phase1 beacon subframe use full band type 0
                    {
                        // l1c.rbgBitmap = getRbgBitmap(l1c.bw_index, (SF_TX_BEACON_SF0 == l1c.action_n4));
                        l1c.rbgBitmap = rbgBitmap;
                    }
                    else
                    {
                        // l1c.rbgBitmap = (rbRscAlloc->rbAllocOfDataNoHarq.rbgBitMap & getRbgBitmap(l1c.bw_index, (SF_TX_BEACON_SF0 == l1c.action_n4)));
                        l1c.rbgBitmap = (rbRscAlloc->rbAllocOfDataNoHarq.rbgBitMap & rbgBitmap);
                    }
                    l1c.numRbRa0 = getPrbNumRaType0(l1c.rbgBitmap, numRbRa0Bw);
                    max_tb_size = getMaxTbsize(l1c.numRbRa0,  l1c.subframe_structure_n4, mcs, l1c.numRbRa0);
                    plLog(INF, "NoFB rbg:0x%x,%x numrb:%u, max tb:%u, mcs:%u, bitmap:%u, maxtb:%u", 
                        l1c.rbgBitmap, rbRscAlloc->rbAllocOfDataNoHarq.rbgBitMap, l1c.numRbRa0,
                        max_tb_size, mcs, allowed_tbBitmap_newtx, max_tb_size);
                }
            }
            send_subframe_tx_ind(frame_n4, subframe_n4, allowed_tbBitmap_newtx, max_tb_size);
            txBuffChkInd = 1;
        }
    }
    else if ((l1c.harq_process_num != 0) 
        && (INVALID_NODE_ID == l1c.nodeid_n4)
        && ((SF_NO_ACTION == l1c.action_n4) ||(SF_AGC_DMRS_TX == l1c.action_n4)))
        
    {
        resetPreScheduleParameter();
        u32 fbMsk = g_harqFeedback.new_fb_mask; //save fb mask before handling all fb in broadcast.
        specialPschSize = fillHarqFeedBackBroadcast(l1c.txbuffer[0] + sizeof(subframe_config_t));
        if (specialPschSize)
        {
            setHarqFbWinCtrlTxFlg(1, 0, INVALID_NODE_ID, fbMsk);
            /* special psch, only support resource allocation type 2 */
            l1c.isRaType2DciR = 1;
            l1c.rbStartDciS = rbRscAlloc->rbStartIdxOfHarq;
            //if (l1c.fixMcsTest)
            //{
            //    l1c.numRbDciS = rbRscAlloc->rbLenOfHarq;
            //    l1c.rbStartDciR = rbRscAlloc->rbStartIdxOfDataHasHarq;
            //    l1c.numRbDciR = rbRscAlloc->rbLenOfDataHasHarq;
            //}
            //else
            //{  //check harqfeedback size and deside rb for DCIS                   
            l1c.numRbDciS = getSpecialPschRbNum(specialPschSize,l1c.subframe_structure_n4);  //tb0 for special psch, deside by harqfeedback size
            l1c.rbStartDciR = l1c.rbStartDciS + l1c.numRbDciS;
            //calc how many rb left for regular psch
            l1c.numRbDciR = rbRscAlloc->rbStartIdxOfDataHasHarq + rbRscAlloc->rbLenOfDataHasHarq - l1c.rbStartDciR;  //rb for regular psch
            //}
            l1c.rbgBitmap = 0; //clear type 0 config
            plLog(DBG, "only FB, RIV:(%u.%u)(%u.%u),sfn:%u.%u,specialPschSize:%u,l1c.mcs:%u",
                l1c.rbStartDciS, l1c.numRbDciS, l1c.rbStartDciR, l1c.numRbDciR, l1c.frame, l1c.subframe,specialPschSize,l1c.mcs[0]);
            //will save rb num in harq later after new tx harq id select
        }           
    }
    if(!txBuffChkInd)
    {
        if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR) || (default_nw_type == NW_MESH_D2D))
        {
            if(get_own_node_id() == 1)
            {
                ps_SendMsg(L1C_TASK_ID, L1C_TXMAC_TTI_IND, MAC_TX_TASK_ID, NULL, 0);
            }
        }
        else
        {
            ps_SendMsg(L1C_TASK_ID, L1C_TXMAC_TTI_IND, MAC_TX_TASK_ID, NULL, 0);
        }
        txMacDataEntryMSg(L1C_TXMACDATA_SDU_LONG_HDL_IND);
    }
    else
    {
        txMacDataEntryMSg(L1C_TXMACDATA_SDU_SHORT_HDL_IND);
    }
    // every tick need to be update, no matter it is a tx, rx or other type.
    harqFbOpWinCtrlTick();
}

/* <<<N-3>>> This function prepare RX and node search */
void l1c_rx_preschedule_process()
{
    if (SF_DETECT_PSS == l1c.action_n3)
    {
        l1c.phy_node_serach_flag = 1;
    }
    
    //else if (RX == l1c.subframe_tr_type) // SF_DETECT_PSS tr type is rx but not send psch
    if (RX == l1c.subframe_tr_type) // SF_DETECT_PSS tr type is rx but not send psch
    {
        //check if n is Rx time for local node at n-3, set phy_rx_flag
        l1c.phy_rx_flag = 1;//set at n-3,will use at n-2
        l1c.nodeid_n2 = l1c.nodeid_n3;
        l1c.subframe_datatype_n2 = l1c.subframe_datatype_n3;
    }
#ifdef ANTI_INTERFERE   
    else if (MEASMENT == l1c.subframe_tr_type)
    {
        l1c.meas_flag = 1;
    }
#endif    
    return;
}

/* <<<N-2>>> This function config RX and node search */
  _NO_INSTRUMENT_   
void l1c_set_rx_config()
{
    //phy_rx_flag check and send TLV on n-2(set flag on n-3), do not change the order 
    if (l1c.phy_rx_flag == 1) 
    {
        set_data_rx_config_tlv();
        g_rxSourceNode[l1c.subframe].node_index = l1c.nodeid_n2 - 1;
        g_rxSourceNode[l1c.subframe].isRx = 1;
        g_rxSourceNode[l1c.subframe].isDataSf = (DATA_SUBFRAME == l1c.subframe_datatype_n2);
        l1c.phy_rx_flag = 0; //clear the l1c flag after set rx tlv
        l1c.nodeid_n2 = 0;
        l1c.subframe_datatype_n2 = 0;
        //plLog(INF, "SET RX CONFIG TLV ON %u.%u",l1c.frame,l1c.subframe);
    }
    else
    {
        g_rxSourceNode[l1c.subframe].node_index = 31;
        g_rxSourceNode[l1c.subframe].isRx = 0;
        g_rxSourceNode[l1c.subframe].isDataSf = 0;
    }
#ifdef ANTI_INTERFERE
    if (l1c.meas_flag == 1) 
    {//TO DO
        plLog(DBG, "MEASMENT:%u.%u,TODO...", l1c.frame, l1c.subframe);
        //set_interference_detect_tlv(0,u8 firstFreqCurSf,6,u8 chanInterval)

    }
#endif        
    //whether need to search PSS/SSS/PBCH
    if (l1c.phy_node_serach_flag == 1)
    {
        set_node_search_control_tlv(NODE_SEARCH_START,NS_DETECTION);
        l1c.phy_node_serach_flag = 0;
    }
}


/*this function handles APP_L1C_START_REQUEST message*/
void l1c_msgctrl_phy_start_hdl(void)
{
    localNodeInfos_t * pLocalNodeInfo = get_local_node_infos();
    sliceAllocator_t* pSliceAlloc = &g_harqSliceAllocator;
#ifdef ANTI_INTERFERE
    intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();
#endif
    u8 inUse = 0;//init is free buffer

    /* enable the PHY_start bit in l1c.dsp_command */
    pl_memset(&l1c_phyctrl, 0, sizeof(l1c_phyctrl_t));
    l1c_phyctrl.phy_next_msg = PHY_WAIT_START_CFM;
    l1c.dsp_command.start_req = 1;
    //after app send l1c start, l1c can read local node info
    if ((pLocalNodeInfo->nodeId < MIN_NODE_ID) || (pLocalNodeInfo->nodeId > MAX_NODE_ID))
    {
        plLog(FATAL,"INVALID nodeId %u", pLocalNodeInfo->nodeId);
        return;
    }
    l1c.node_id = pLocalNodeInfo->nodeId;
    l1c.bw_index = pLocalNodeInfo->bw;
    l1c.ctrl_bw_index = pLocalNodeInfo->bw;
#ifdef ANTI_INTERFERE
    l1c.ctrl_bw_index = pIntfParamInfos->hopBw;
#endif
    l1c.node_category = pLocalNodeInfo->node_category;
#if 1
    l1c.harq_process_num = pLocalNodeInfo->harqProcessNum; 
#else
    l1c.harq_process_num =  MAX_HARQ_PROC_NUM;
#endif
    if (0 == l1c.harq_process_num)//if harq disable
    {
        inUse = 1;
        l1c.freeSliceNum = 0;
        l1c.max_valid_harq_id = 0;
        plLog(DBG,"disable HARQ");
    }
    else if (MAX_HARQ_PROC_NUM <= l1c.harq_process_num)
    {
        //in 32 case: harq enable 0~30 valid harq id 31 invalid harqid
        //in 64 case: harq enable 0~62 valid harq id 63 invalid harqid
        inUse = 0;
        l1c.freeSliceNum = TOTAL_NUM_OF_HARQ_SLICE_BUFF;  
        l1c.max_valid_harq_id = MAX_HARQ_PROC_NUM-2;
        plLog(DBG,"enable HARQ slice:%u,maxvalidharqid:%u,harq num:%u",
            l1c.freeSliceNum,l1c.max_valid_harq_id,l1c.harq_process_num);
    }
    else
    {//harq enable 0~l1c.harq_process_num-1 valid harq id 31 invalid harqid
        inUse = 0;
        l1c.freeSliceNum = TOTAL_NUM_OF_HARQ_SLICE_BUFF;  
        l1c.max_valid_harq_id = l1c.harq_process_num - 1;
        plLog(DBG,"enable HARQ Slice:%u,maxvalidharqid:%u,harq num:%u \n", l1c.freeSliceNum,l1c.max_valid_harq_id,l1c.harq_process_num);
    }
    //enable or disable harq slice buffer
    for (u16 i = 0; i < TOTAL_NUM_OF_HARQ_SLICE_BUFF; i++)
    {
        //get harq buffer
        g_harqSliceBuffer[i].inuse = inUse;
    }
    if(inUse == 1){
        sliceAllocator_disable(pSliceAlloc);
    }else{
        sliceAllocator_init(pSliceAlloc);
    }

#ifdef PC_TEST    
    l1c.rx_ante_bitmap = 3;
    l1c.tx_ante_bitmap = 3;
#else
    l1c.rx_ante_bitmap = pLocalNodeInfo->rx_ante_bitmap;
    l1c.tx_ante_bitmap = pLocalNodeInfo->tx_ante_bitmap;
    // hijacking rf tx mode and antenna parameters according to the g_rfPlatform
    if(g_rfPlatform == RF_PLATFORM_ZYNQ_7035_1T2R_GAINBLOCK_1_Band){
        l1c.tx_ante_bitmap = 0x01;
        l1c.tm = 0;
    }
#endif
    return;
}


/*this function handles APP_L1C_PS_DEFAULT_CONFIG message*/
void l1c_msgctrl_ps_default_config_hdl(APP_L1C_PS_DEFAULT_CONFIG_MSG_S* msg)
{
    l1c.node_id = msg->node_id;
    l1c.bw_index = msg->bw_index;
    l1c.rx_ante_bitmap = msg->rx_ante_bitmap;
    l1c.tx_ante_bitmap = msg->tx_ante_bitmap;

    set_node_specific_config_tlv();//config node specific config to dsp
    return;
}


void  l1c_msgctrl_start_search_node_hdl(NW_L1C_NODE_SEARCH_START_MSG_S* msg)
{
    if (msg->cause == ALL_NODES_LOST)
    {  
#ifdef ANTI_INTERFERE
        if(l1c_phyctrl.phyctrl_mode < PHY_CTRL_INTF_DECISION_DONE)
        {
            plLog(ERR, "ALL_NODE_LOST reset on mode %u", l1c_phyctrl.phyctrl_mode);
            return;
        }
#endif
        plLog(INF, "ALL_NODE_LOST reset on mode %u and search node", l1c_phyctrl.phyctrl_mode);
        //reset and start init nodesearch
#ifdef ANTI_INTERFERE
        l1c_phyctrl.phyctrl_mode = PHY_CTRL_INTF_DECISION_DONE;
#else
        l1c_phyctrl.phyctrl_mode = PHY_CTRL_RF_CONFIG_DONE;
#endif
        l1c_phyctrl.phy_next_msg = PHY_WAIT_INIT_NODE_INFO;
#ifndef ANTI_INTERFERE
        l1c.carrier_freq = msg->frequency;
#else
        l1c.carrier_freq = msg->channo;
#endif
        l1c.networkId = msg->networkId;
        l1c.is_first_dlsync_sfn = TX_FALSE;
        set_channel_control_tlv(DETACHED_MODE, NO_REASON);
        
        set_node_search_control_tlv(NODE_SEARCH_START, msg->nodeSearchType);
        reset_all_harq_process();
        //todo notice MAC
        
        return;
    }

    if((PHY_WAIT_NO_MSG == l1c_phyctrl.phy_next_msg) || (PHY_WAIT_INIT_NODE_INFO == l1c_phyctrl.phy_next_msg))
    {
#ifdef ANTI_INTERFERE
        if (PHY_CTRL_INTF_DECISION_DONE > l1c_phyctrl.phyctrl_mode)
        {
            plLog(WARN, "start search node before init desition done:%u",l1c_phyctrl.phyctrl_mode);
        }
        else
        {
            //init nodesearch, to do check msg->nodeSearchType
            l1c_phyctrl.phyctrl_mode = PHY_CTRL_INTF_DECISION_DONE;
            l1c_phyctrl.phy_next_msg = PHY_WAIT_INIT_NODE_INFO;

            l1c.carrier_freq = msg->channo;
            l1c.networkId = msg->networkId;
            l1c.is_first_dlsync_sfn = TX_FALSE;
            set_node_search_control_tlv(NODE_SEARCH_START, msg->nodeSearchType);
            plLog(INF, "START search node ON %u MODE, channo %u",l1c_phyctrl.phyctrl_mode, msg->channo);
        }
#else
        if (PHY_CTRL_RF_CONFIG_DONE > l1c_phyctrl.phyctrl_mode)
        {
            plLog(WARN, "start search node before RF done:%u",l1c_phyctrl.phyctrl_mode);
        }
        else
        {
            //init nodesearch, to do check msg->nodeSearchType
            l1c_phyctrl.phyctrl_mode = PHY_CTRL_RF_CONFIG_DONE;
            l1c_phyctrl.phy_next_msg = PHY_WAIT_INIT_NODE_INFO;
            l1c.carrier_freq = msg->frequency;
            l1c.networkId = msg->networkId;
            l1c.is_first_dlsync_sfn = TX_FALSE;
            set_node_search_control_tlv(NODE_SEARCH_START, msg->nodeSearchType);
            plLog(INF, "START search node ON %u MODE",l1c_phyctrl.phyctrl_mode);
        }
#endif

    }
    else
    {
        plLog(WARN, "phy_next_msg:%u when start search node", l1c_phyctrl.phy_next_msg);
    }
    return;
}


  _NO_INSTRUMENT_   
void l1c_msgctrl_join_network_succ_hdl(NW_L1C_JOIN_IN_NW_SUCC_MSG_S* msg)
{
    plLog(INF, "RESET TEMP NODEID %u TO MSG4 nodeid:(%u)", l1c.node_id, msg->nodeid);
}

  _NO_INSTRUMENT_   
void l1c_msgctrl_time_adjust_hdl(NW_L1C_TA_ADJUST_IND_MSG_S* msg)
{
    timing_adj_config_tlv_t timing_adj_config = {0};
    timing_adj_config.flag = TX_TRUE;
    timing_adj_config.ta = msg->timeAdjust;
#ifdef COEXIST_OPTI_EN
    timing_adj_config.type = 0;
	timing_adj_config.sfn = 0;
#endif
    l1i_set_sys_param(ENUM_TLV_TIME_ADJ_CONFIG, &timing_adj_config, 1);
    l1c.dsp_command.config_req = 1; 
#ifdef COEXIST_OPTI_EN
    plLog(INF, "set_ta_config_tlv %d, %u, %u,%u, l1c sf:%u,%u",
        timing_adj_config.ta, timing_adj_config.type, msg->targetFrame, msg->targetSubframe, l1c.frame, l1c.subframe);
#else
    plLog(INF, "set_ta_config_tlv %u, %u,%u, l1c sf:%u,%u",
        timing_adj_config.ta, msg->targetFrame, msg->targetSubframe, l1c.frame, l1c.subframe);
#endif
}

void l1c_msgctrl_start_beacon_tx_hdl(NW_L1C_START_BEACON_TX_MSG_S* msg)
{  //master only when d2d
    //must after dsp started and config done
#ifdef ANTI_INTERFERE
    if (l1c_phyctrl.phyctrl_mode < PHY_CTRL_INTF_DECISION_DONE)
#else
    if (l1c_phyctrl.phyctrl_mode < PHY_CTRL_RF_CONFIG_DONE)
#endif
    {
        plLog(ERR, "get start beacon tx as center node %u", l1c_phyctrl.phy_next_msg);
        return;
    }
    
    //if set as a new net after dl sync, nosie may exceed design
    if (l1c_phyctrl.phyctrl_mode >= PHY_CTRL_DL_SYNC)
    {
        plLog(WARN, "get start beacon tx as center node when MODE %u", l1c_phyctrl.phyctrl_mode);
        return;
    }

    //initialize all l1c
    l1c_phyctrl.phy_next_msg = PHY_WAIT_NO_MSG;
    l1c_phyctrl.phyctrl_mode = PHY_CTRL_DL_UL_SYNC;
    l1c_phyctrl.phy_fail_count = 0;
    l1c_phyctrl.ns_fail_count = 0;

    l1c.node_id = msg->nodeid;//
    if (msg->frame !=( msg->nodeid -1))
    {
        plLog(WARN, "nodeid not match frame:%u,%u", msg->nodeid,msg->frame);
    }

    global_max_mcs_control = msg->mcs;
    l1c.pschPwr = msg->txpower;
    
    set_channel_control_tlv(DL_UL_SYNCHRONIZED_MODE, NO_REASON);
    l1c.is_first_dlsync_sfn = TX_FALSE;//skip dl_sync

    // tpc restart in dl-ul-state transition.
    plLog(INF, "DLUL_SYNC in start_beacon_tx");
    reClockingL1cTpcMan();
#if L1_CTPC_EN
    // before dl_ul_sync, reset l1c tpc management.
    resetL1cTpcPeerMan(); 
#endif
#if L1_OTPC_EN
    // before dl_ul_sync, reset l1c tpc management.
    resetL1cTpcLocalMan(); 
#endif

    resetMcsStat();
    postAdaBlerMcsEvnt(ADA_MCS_EVNT_RESET);
    initL1cMeas();
    return;
}

  _NO_INSTRUMENT_   
void l1c_msgctrl_superframe_update_hdl(NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S* msg)
{
    plLog(WARN, "superframe_update:%u.%u->%u.%u, l1c (%u,%u,%u)", 
        msg->oldSupframe,msg->oldRadioframe, msg->newSupframe,msg->newRadioframe,
        l1c.superframe, l1c.frame, l1c.subframe);
    l1c.superframe = msg->newSupframe;
    //todo
    return;
}

#ifdef ANTI_INTERFERE    
void l1c_msgctrl_interfrrence_detect_hdl(NW_L1C_INTERFERENCE_DETECT_S* msg)
{
    if(l1c_phyctrl.phyctrl_mode != PHY_CTRL_RF_CONFIG_DONE)
    {
        plLog(ERR,"Config interfer, but RF config hasn't finished! \n");
        return;
    }
    //init dsp start
    l1c.freqSwitchMode = msg->freqSwitchMode;
    set_init_interference_tlv(msg->intfDetMode, msg->dectCycNum,msg->dectProcMode);
    l1c_phyctrl.phy_next_msg = PHY_WAIT_INTF_DECISION;
    return;
}

void l1c_msgctrl_get_intf_decision_hdl()
{
    if (l1c_phyctrl.phy_next_msg != PHY_WAIT_NO_MSG){
        plLog(WARN,"GetIntfDec unhandled. L1 Next expected Msg %d", l1c_phyctrl.phy_next_msg);
        return;
    }else{
        plLog(INF,"GetIntfDec Msg. L1 Next expected Msg %d", l1c_phyctrl.phy_next_msg);
	}
    set_get_intf_dec_tlv();
    l1c_phyctrl.phy_next_msg = PHY_WAIT_INTF_DECISION;
    
}

void l1c_set_dsp_reset(void)
{
    set_dsp_reset_tlv();
    l1c_phyctrl.phyctrl_mode = PHY_CTRL_INIT;
    l1c_phyctrl.phy_next_msg = PHY_CTRL_DSP_RESET_READY;
}

#endif
#ifdef COEXIST_OPTI_EN
void l1c_msgctrl_sync_with_root_hdl(NW_L1C_SYNC_TO_ROOT_S* msg)
{
    g_l1cTickerConfigTimingAdjust.commandSwitch = 1;
    g_l1cTickerConfigTimingAdjust.timing_adj_config.flag = TX_TRUE;
    g_l1cTickerConfigTimingAdjust.timing_adj_config.ta = msg->offset_in_frame;
    g_l1cTickerConfigTimingAdjust.timing_adj_config.type = 1;
	g_l1cTickerConfigTimingAdjust.timing_adj_config.sfn = msg->fram_offset;
    g_l1cTickerConfigTimingAdjust.targetFrame = 31;
    g_l1cTickerConfigTimingAdjust.targetSubframe = 8;
    plLog(INF, "sync_with_root_config %d,%d,%d,l1c sf:%u,%u",
        g_l1cTickerConfigTimingAdjust.timing_adj_config.type, g_l1cTickerConfigTimingAdjust.timing_adj_config.sfn, g_l1cTickerConfigTimingAdjust.timing_adj_config.ta, l1c.frame, l1c.subframe);
}
#endif
//clear context about nodes in node_list
void l1c_rlf_clear(u32 node_list)
{
#ifdef ANTI_INTERFERE

    u32 l1c_node_list = node_list & 0x3U;

    if (l1c_node_list == 0U)
    {
        return;
    }
    for (u8 node_index = 0; node_index < 2U; node_index++)
    {
        u32 node_mask = 1U << node_index;

        if ((l1c_node_list & node_mask) == 0U)
        {
            continue;
        }

        /* Release HARQ retransmissions */
        for (u8 harq_index = 0; harq_index < MAX_HARQ_PROC_NUM; harq_index++)
        {
            Harq_tx_info *harq_info = &g_harqinfo[node_index].harq_tx_info[harq_index];

            if (harq_info->inUse != 0U)
            {
                releaseHarqProcess(harq_info);
            }
        }

        /* releaseHarqProcess preserves NDI, so clear the complete HARQ context */
        memset(&g_harqinfo[node_index], 0, sizeof(Harq_tx_table));

        /* Clear pending feedback from the old link and restore the default window */
        g_harqFeedback.new_fb_mask &= ~node_mask;
        g_harqFeedback.fb[2U * node_index] = 0x3fffffffffffffff;
        g_harqFeedback.fb[2U * node_index + 1U] = 0xffffffffffffffff;
        memcpy(&g_harqFbWinCtrl[node_index],
               &g_harqFbWinCtrlDefault,
               sizeof(harqFbWinCtrl_t));
    }
#else
    /* Non-anti-interference cleanup is outside the scope of this change. */
    (void)node_list;
#endif
}
//AT set dsp log level
void l1c_msgctrl_dsp_log_config_hdl(APP_L1C_DSPLOG_CONFIG_MSG_S* msg)
{
    plLog(INF, "set dsp log level:%u,%u,%u,%u,%u,%u,%u,%u", 
        msg->dspLogLevel[0], msg->dspLogLevel[1], msg->dspLogLevel[2], msg->dspLogLevel[3],
        msg->dspLogLevel[4], msg->dspLogLevel[5], msg->dspLogLevel[6], msg->dspLogLevel[7]);
    dsp_log_cfg_tlv_t log_config = {0};
    log_config.GLMOD_level = msg->dspLogLevel[0];
    log_config.DLMOD_level = msg->dspLogLevel[1];
    log_config.HLMOD_level = msg->dspLogLevel[2];
    log_config.ULMOD_level = msg->dspLogLevel[3];
    log_config.CSMOD_level = msg->dspLogLevel[4];
    log_config.MEAMOD_level = msg->dspLogLevel[5];
    log_config.RFMOD_level = msg->dspLogLevel[6];
    log_config.TESTMOD_level = msg->dspLogLevel[7];
    l1i_set_sys_param(ENUM_TLV_LOG_LEVEL, &log_config, 1);
    l1c.dsp_command.config_req = 1; 
    return;
}

//AT set dsp parameter
void l1c_msgctrl_dsp_para_config_hdl(APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S* msg)
{
    plLog(INF, "set dsp Reg:%u,%u,%u,%u,%u,%u,%u,%u", 
        msg->dspPrivateReg[0], msg->dspPrivateReg[1], msg->dspPrivateReg[2], msg->dspPrivateReg[3],
        msg->dspPrivateReg[4], msg->dspPrivateReg[5], msg->dspPrivateReg[6], msg->dspPrivateReg[7]);
    dsp_testpara_tlv_t dsp_para = {0};
    dsp_para.parameter[0] = msg->dspPrivateReg[0];
    dsp_para.parameter[1] = msg->dspPrivateReg[1];
    dsp_para.parameter[2] = msg->dspPrivateReg[2];
    dsp_para.parameter[3] = msg->dspPrivateReg[3];
    dsp_para.parameter[4] = msg->dspPrivateReg[4];
    dsp_para.parameter[5] = msg->dspPrivateReg[5];
    dsp_para.parameter[6] = msg->dspPrivateReg[6];
    dsp_para.parameter[7] = msg->dspPrivateReg[7];
    l1i_set_sys_param(ENUM_TLV_TEST_PARAM, &dsp_para, 1);
    l1c.dsp_command.config_req = 1; 
    return;
}

//AT set measment report parameter
void l1c_msgctrl_quality_stat_config_hdl(APP_L1C_START_CHANQUALITY_STATISTICS_MSG_S* msg)
{
    l1c.measRptInterval = msg->minStatisticInterval;
    l1c.measmentReportBitmap = msg->NodeIdMap;
    if (l1c.measmentReportBitmap != 0)
    {
        u32 nextReportXfn = ((l1c.superframe<<5) + l1c.frame) * 10 + l1c.subframe + 1;//send nextxfn
        u32 tmp = nextReportXfn /10;
        l1c.next_report_subframe = (nextReportXfn) % 10;
        l1c.next_report_frame = tmp & 0x1f;
        l1c.next_report_superframe = tmp >> 5;
    }
    else
    {
        l1c.next_report_subframe = 16;//>10 will not report then
    }
    plLog(INF, "set meas report interval:%u, bitmap:%x,nextReportXfn %u,%u,%u", 
        msg->minStatisticInterval, msg->NodeIdMap, 
        l1c.next_report_superframe, l1c.next_report_frame, l1c.next_report_subframe);
    return;
}

//AT set pdu stat parameter
void l1c_msgctrl_pdu_stat_config_hdl(APP_L1C_START_PDU_RECV_STATISTICS_MSG_S* msg)
{
    l1c.pduStatInterval = msg->minStatisticInterval;
    l1c.pduStatBitmap = msg->NodeIdMap;
    if (l1c.pduStatBitmap != 0)
    {
        u32 nextReportXfn = ((l1c.superframe<<5) + l1c.frame) * 10 + l1c.subframe + 1;//send nextxfn
        u32 tmp = nextReportXfn /10;
        l1c.next_stat_subframe = (nextReportXfn) % 10;
        l1c.next_stat_frame = tmp & 0x1f;
        l1c.next_stat_superframe = tmp >> 5;
    }
    else
    {
        l1c.next_stat_subframe = 16;//set to invalid value
    }
    plLog(INF, "set pdu stat interval:%u, bitmap:%x", msg->minStatisticInterval,  msg->NodeIdMap);
    return;
}

//AT set fix MCS test mode
void l1c_msgctrl_fix_mcs_config_hdl(APP_L1C_SET_FIX_MCS_MSG_S* msg)
{
    if ((1 == msg->fixMcsEnable) && (msg->fixMcsVal <= 28))
    {
        l1c.fixMcsTest = 1;
        l1c.fixedMcsVal = msg->fixMcsVal;
        plLog(INF, "set fix MCS:%u", msg->fixMcsVal);
    }
    else
    {
        l1c.fixMcsTest = 0;
        plLog(INF, "disable fix MCS");
    }
    return;
}

//AT set fix tx power test mode
void l1c_msgctrl_fix_pwr_config_hdl(APP_L1C_SET_FIX_POWER_MSG_S* msg)
{
#if (TX_PWR_FIXED || L1_CTPC_EN || L1_OTPC_EN)
    g_l1cTxPwrCtrl.txPwrCfgValid |= e_TX_PWR_CFG_RANGE;
    g_l1cTxPwrCtrl.txPwrFixMode = msg->fixPowerEnable;  // 1 for fix power, 0 for adaptive.
#endif
    g_l1cTxPwrCtrl.txPwrVal = msg->fixPowerVal;
    plLog(INF, "[l1c] fix_pwr_config: fixMode %u, val %u", msg->fixPowerEnable, msg->fixPowerVal);
    return;
}

/**********************handle rx indication**************************/
void l1c_phyctrl_start_cfm_hdl(rxind_start_confirm_t* p_start_confirm)
{
    if (l1c_phyctrl.phy_next_msg != PHY_WAIT_START_CFM)
    {
        plLog(ERR, "do not expect start confirm when phy_next_msg:%u, phyctrl_mode:%u", 
            l1c_phyctrl.phy_next_msg, l1c_phyctrl.phyctrl_mode);
        return;
    }

    l1c.node_category = p_start_confirm->node_category;  //TO DO l1c_phyctrl_ue_capability_hdl();

    set_rf_config_tlv();
    set_node_specific_config_tlv();//config node specific config to dsp
    set_channel_control_tlv(DETACHED_MODE, NO_REASON);
      
    l1c_phyctrl.phy_next_msg = PHY_WAIT_RF_STATUS_CFM;
    l1c_phyctrl.phyctrl_mode = PHY_CTRL_DSP_START;
    return;
}


/**********************handle rx indication**************************/
void l1c_phyctrl_nodeinfo_hdl(rxind_nodeinfo_t* p_node_info)
{
    u32 i = 0;
    L1C_NW_NODE_INFO_MSG_S* node_info = TX_NULL;

    if (p_node_info->node_num > MAX_NODE_INFO_NUM)
    {
        plLog(ERR, "node number :%u", p_node_info->node_num);
        return;
    }
    else if (0 == p_node_info->node_num
        && p_node_info->cs_type != 0)
    {
        plLog(TRC, "neighbor nodenum is 0");
        return;
    }
    //if prepare msgbody succeed, must send msg or deallocate
    if(TX_SUCCESS == osalBlockGetApi((void**)&node_info, MSG_BLOCK, sizeof(L1C_NW_NODE_INFO_MSG_S), 0, __func__, __LINE__))
    {
        memset(node_info, 0, sizeof(L1C_NW_NODE_INFO_MSG_S));//add by dengyiyun for test data compare
        node_info->nodenum = p_node_info->node_num;
        node_info->cs_type = p_node_info->cs_type;
        for(i = 0; i < p_node_info->node_num; i++)
        {
            node_info->node[i].rssi = p_node_info->nodeinfo[i].norm_rssi;
            node_info->node[i].noise = p_node_info->nodeinfo[i].norm_noise;
            node_info->node[i].bandwidth = p_node_info->nodeinfo[i].mib_field.bandwidth;
            node_info->node[i].sfn_nodeid = (u8)p_node_info->nodeinfo[i].pci;
            node_info->node[i].nodeType = p_node_info->nodeinfo[i].mib_field.nodetype;
            node_info->node[i].rxWinStart = p_node_info->nodeinfo[i].celltiming;
            plLog(INF, "find node %u, rxWinStart(celltiming) %d\r\n",node_info->node[i].sfn_nodeid, node_info->node[i].rxWinStart);
        }
#ifdef COEXIST_OPTI_EN
        if(g_coexist_nb_timing.commandSwitch == 1)
        {
            if(g_coexist_nb_timing.coexist_nb_timing.type == 0)
            {
                node_info->rootsfn = g_coexist_nb_timing.coexist_nb_timing.rootsfn;
    	        node_info->roottiming = g_coexist_nb_timing.coexist_nb_timing.roottiming;
                g_coexist_nb_timing.commandSwitch = 0;
            }
        }
#endif
        ps_SendMsg(L1C_TASK_ID, L1C_NW_NODE_INFO_RECEIVED, NW_TASK_ID, (u32 *)node_info, sizeof(L1C_NW_NODE_INFO_MSG_S));
    }
    else
    {
        plLog(ERR, "%s >>>>>>>>>>>>>>>>>prepare_ps_msgbody error",__func__);
        return;
    }
    
    if (PHY_WAIT_INIT_NODE_INFO == l1c_phyctrl.phy_next_msg)
    {
        l1c_phyctrl.phy_next_msg = PHY_WAIT_NODE_SYNC;
    }
    //else not init search
    return;
}


void l1c_send_meas_report(rxind_meas_report_t *p_meas_report)
{
    L1C_NW_MEASUREMENT_REPORT_S *msgbody= TX_NULL;
    //send to nw update neighbor node ta to presync info
    if(TX_SUCCESS == osalBlockGetApi((void **)&msgbody, MSG_BLOCK, sizeof(L1C_NW_MEASUREMENT_REPORT_S), 0, __func__, __LINE__))
    {
        msgbody->nodeId = p_meas_report->nodeId;
        msgbody->cqi = p_meas_report->cqi;
        msgbody->ri = p_meas_report->ri;
        msgbody->snr = p_meas_report->snr;
        msgbody->rsrp = p_meas_report->rsrp;
        msgbody->rssi = p_meas_report->rssi0 > p_meas_report->rssi1 ? p_meas_report->rssi0 : p_meas_report->rssi1;
        msgbody->rxWinAdj = p_meas_report->rxWinAdj;
        msgbody->itemBitmap.measBitmap = p_meas_report->itemBitmap.measBitmap;
#ifdef COEXIST_OPTI_EN
        if(g_coexist_nb_timing.commandSwitch == 1)
        {
            if(g_coexist_nb_timing.coexist_nb_timing.type == 1)
            {
                msgbody->sync_elem.type = 1;
                msgbody->sync_elem.rootsfn = g_coexist_nb_timing.coexist_nb_timing.rootsfn;
    	        msgbody->sync_elem.roottiming = g_coexist_nb_timing.coexist_nb_timing.roottiming;
                g_coexist_nb_timing.commandSwitch = 0;
            }
            else
            {
                msgbody->sync_elem.type = 0;
                msgbody->sync_elem.rootsfn = 0;
    	        msgbody->sync_elem.roottiming = 0;
            }
        }
        else
        {
            msgbody->sync_elem.type = 0;
            msgbody->sync_elem.rootsfn = 0;
            msgbody->sync_elem.roottiming = 0;
        }
        ps_SendMsg(L1C_TASK_ID, L1C_NW_MEASUREMENT_REPORT, NW_TASK_ID, (u32 *)msgbody, sizeof(L1C_NW_MEASUREMENT_REPORT_S));
        plLog(INF, "L1_NW_REPORT :%u,%x,%d,%u,%d,%d", p_meas_report->nodeId,p_meas_report->itemBitmap.measBitmap,msgbody->rxWinAdj, msgbody->sync_elem.type, msgbody->sync_elem.rootsfn, msgbody->sync_elem.roottiming);
#else
        ps_SendMsg(L1C_TASK_ID, L1C_NW_MEASUREMENT_REPORT, NW_TASK_ID, (u32 *)msgbody, sizeof(L1C_NW_MEASUREMENT_REPORT_S));
        plLog(INF, "L1_NW_REPORT :%u,%x,%d", p_meas_report->nodeId,p_meas_report->itemBitmap.measBitmap,msgbody->rxWinAdj);
#endif
    }
    return;
}

#ifndef WIN32
extern void updateMeasureNewBitmap(int index,int bitValue);
#else
void updateMeasureNewBitmap(int index,int bitValue) {};
#endif

void l1c_phyctrl_meas_report_hdl(rxind_meas_report_t *p_meas_report)
{
    //save measurement report to table
    if ((p_meas_report->nodeId > MAX_NODE_ID) 
        ||(p_meas_report->nodeId < MIN_NODE_ID) 
        ||(p_meas_report->nodeId == l1c.node_id))
    {
        plLog(ERR, "meas node :%u,%x", p_meas_report->nodeId,p_meas_report->itemBitmap.measBitmap);
        return;
    }
    s16 traceTpcSnr = L1_INVALID_S16;
    s16 traceTpcRsrp = L1_INVALID_S16;
    u8 index = p_meas_report->nodeId -1;
    //update local record if new measurement reported
    g_meas_report_table[index].itemBitmap.measBitmap |= p_meas_report->itemBitmap.measBitmap;
    if (g_meas_report_table[index].itemBitmap.cqi_ri)
    {
        g_meas_report_table[index].cqi = p_meas_report->cqi;
        g_meas_report_table[index].ri = p_meas_report->ri;
    }
    if (g_meas_report_table[index].itemBitmap.snr)
    {
        g_meas_report_table[index].snr = p_meas_report->snr;
        g_meas_report_table[index].snr0 = p_meas_report->snr0;
        g_meas_report_table[index].snr1 = p_meas_report->snr1;
        updateMeasureNewBitmap(index,0);
#if L1_CTPC_EN
        checkAndSetTpcPeerMan(index);
        g_l1cTpcMan.tpcFeedback[index].lastSnrMeasTick = g_l1cTpcMan.tpcUlDlSyncTick;
#endif
        traceTpcSnr = p_meas_report->snr;
    }
    if (g_meas_report_table[index].itemBitmap.rssi)
    {
        g_meas_report_table[index].rssi0 = p_meas_report->rssi0;
        g_meas_report_table[index].rssi1 = p_meas_report->rssi1;
        g_meas_report_table[index].rssi = g_meas_report_table[index].rssi0 > g_meas_report_table[index].rssi1 ? \
			                                       g_meas_report_table[index].rssi0 : g_meas_report_table[index].rssi1;

        g_meas_report_table[index].agc = p_meas_report->agc;
#if L1_CTPC_EN
        g_l1cTpcMan.tpcFeedback[index].lastRssiMeasTick = g_l1cTpcMan.tpcUlDlSyncTick;
#endif

        updateMeasureNewBitmap(index,1);
    }
    if (g_meas_report_table[index].itemBitmap.rsrp)
    {
        g_meas_report_table[index].rsrp = p_meas_report->rsrp;
        g_meas_report_table[index].rsrp0 = p_meas_report->rsrp0;
        g_meas_report_table[index].rsrp1 = p_meas_report->rsrp1;
        updateMeasureNewBitmap(index,2);
#if L1_CTPC_EN
        g_l1cTpcMan.tpcFeedback[index].lastRsrpMeasTick = g_l1cTpcMan.tpcUlDlSyncTick;
#endif
#if L1_OTPC_EN
        updateRsrpOpenLoopTpcMan(p_meas_report->rsrp, index);
#endif
        traceTpcRsrp = p_meas_report->rsrp;
    }
    if ((g_meas_report_table[index].itemBitmap.rxWinAdj) || (g_meas_report_table[index].itemBitmap.snr))
    {  //if presync info match, send presync to nw
        l1c_send_meas_report(p_meas_report);
    }
    if(g_meas_report_table[index].itemBitmap.mcs){
        updateRxMcsStat(index, 0, p_meas_report->mcs_tb1);
        updateRxMcsStat(index, 1, p_meas_report->mcs_tb2);
    }
    plLog(TRC, "L1cTpcTrace: %d, %d, node-%u", traceTpcSnr, traceTpcRsrp, index);
    return;
}


  _NO_INSTRUMENT_   
void l1c_phyctrl_nodeserach_stop_confirm_hdl(rxind_nodesearch_stop_confirm_t* p_nodeserach_stop_confirm)
{
    //todo report result to APP
    //printf("l1c_phyctrl_nodeserach_stop_confirm_hdl\r\n"); //to do 0711
    return;
}

  _NO_INSTRUMENT_   
void l1c_phyctrl_rf_status_check_confirm_hdl(rxind_rf_state_check_confirm_t* p_rf_status_check_confirm)
{
    L1C_APP_DSP_STARTED_IND_MSG_S *phy_cfm_msg = TX_NULL;
    L1C_NW_SYS_POWER_ON_MSG_S *power_on_msg = TX_NULL;

    if (l1c_phyctrl.phy_next_msg != PHY_WAIT_RF_STATUS_CFM)
    {
        plLog(ERR, "get rf status when(next msg:%u)", l1c_phyctrl.phy_next_msg);
        return;
    }
#ifdef ANTI_INTERFERE
    plLog(DBG, "get rf status %u %u", p_rf_status_check_confirm->rf_state_check_confirm, p_rf_status_check_confirm->fast_lock_done);
#endif

    if (p_rf_status_check_confirm->rf_state_check_confirm == RF_OPENED)
    {
#ifdef ANTI_INTERFERE
        if (p_rf_status_check_confirm->fast_lock_done)
#endif
        {
#ifdef ANTI_INTERFERE
            if (l1c_phyctrl.phyctrl_mode != PHY_CTRL_FAST_LOCK)
            {
                plLog(ERR, "get fast_lock_done when %u", l1c_phyctrl.phyctrl_mode);
                return;
            }
#endif
            plLog(INF, "get rf comfirm");
            /* DSP has finished RF configration*/
            l1c_phyctrl.phy_next_msg = PHY_WAIT_NO_MSG;
            l1c_phyctrl.phyctrl_mode = PHY_CTRL_RF_CONFIG_DONE;
            
            /*After Physical start success and DSP config done, L1C send UE capability to APP with phy start confirm*/
            if(TX_SUCCESS == osalBlockGetApi((void **)&phy_cfm_msg, MSG_BLOCK, sizeof(L1C_APP_DSP_STARTED_IND_MSG_S), 0, __func__, __LINE__))
            {
                memset(phy_cfm_msg, 0, sizeof(L1C_APP_DSP_STARTED_IND_MSG_S));
                phy_cfm_msg->node_category = (u8)l1c.node_category;
                ps_SendMsg(L1C_TASK_ID, L1C_APP_DSP_STARTED, APP_TASK_ID, (u32 *)phy_cfm_msg, sizeof(L1C_APP_DSP_STARTED_IND_MSG_S));
            }
            /* Physical start and DSP config success, L1C notice  NW power on*/
            if(TX_SUCCESS == osalBlockGetApi((void **)&power_on_msg, MSG_BLOCK, sizeof(L1C_NW_SYS_POWER_ON_MSG_S), 0, __func__, __LINE__))
            {
                memset(power_on_msg, 0, sizeof(L1C_NW_SYS_POWER_ON_MSG_S));
                power_on_msg->node_category = (u8)l1c.node_category;
                ps_SendMsg(L1C_TASK_ID, L1C_NW_SYS_POWER_ON, NW_TASK_ID, (u32 *)power_on_msg, sizeof(L1C_NW_SYS_POWER_ON_MSG_S));
            }
        }
#ifdef ANTI_INTERFERE       
        else
        {
            //l1c_phyctrl.phy_next_msg = PHY_WAIT_RF_STATUS_CFM;
            l1c_phyctrl.phyctrl_mode = PHY_CTRL_FAST_LOCK;
            set_fast_lock_tlv();
        }
#endif
    }
    else if(p_rf_status_check_confirm->rf_state_check_confirm == RF_CONFIG)
    {
        if (l1c_phyctrl.phyctrl_mode == PHY_CTRL_DSP_START)
        {
#ifndef WIN32
            set_gain_table0_tlv();
#endif
            l1c_phyctrl.phyctrl_mode = PHY_CTRL_SETTING_RF;
            //l1c_phyctrl.phy_next_msg = PHY_WAIT_RF_STATUS_CFM;
        }
        else
        {
            plLog(ERR, "RF_CONFIG at mode:%u",l1c_phyctrl.phyctrl_mode);
        }
    }
    else if(p_rf_status_check_confirm->rf_state_check_confirm == RF_CONFIG_GAIN)
    {
         if (l1c_phyctrl.phyctrl_mode == PHY_CTRL_SETTING_RF)
        {
#ifndef WIN32
            set_gain_table1_tlv();
#endif
            //l1c_phyctrl.phyctrl_mode = PHY_CTRL_SETTING_RF;
            //l1c_phyctrl.phy_next_msg = PHY_WAIT_RF_STATUS_CFM;
        }
        else
        {
            plLog(ERR, "RF_CONFIG at mode:%u",l1c_phyctrl.phyctrl_mode);
        }
    }
    else
    {
        plLog(ERR, "rf status wrong on l1c %u mode", l1c_phyctrl.phyctrl_mode);
        l1c_phyctrl.phy_next_msg = PHY_WAIT_NO_MSG;
        l1c_phyctrl.phyctrl_mode = PHY_CTRL_DSP_START;
        //restart rf config
        set_rf_config_tlv();
        set_channel_control_tlv(DETACHED_MODE, NO_REASON);

        //reset status and send rfconfig again todo
    }
    return;
}

#ifdef ANTI_INTERFERE    
void l1c_phyctrl_dsp_reset_ready_hdl(void)
{
    if (l1c_phyctrl.phy_next_msg != PHY_CTRL_DSP_RESET_READY)
    {
        plLog(ERR, "Waiting for dsp reset ready, when(next msg:%u)", l1c_phyctrl.phy_next_msg);
        return;
    }
    
    set_rf_config_tlv();
    set_node_specific_config_tlv();//config node specific config to dsp
    set_channel_control_tlv(DETACHED_MODE, NO_REASON);
      
    l1c_phyctrl.phy_next_msg = PHY_WAIT_RF_STATUS_CFM;
    l1c_phyctrl.phyctrl_mode = PHY_CTRL_DSP_START;
    return;
}

void l1c_phyctrl_intf_decision_fb_hdl(rxind_intf_decision_feedback_t* p_decision_done)
{
    if (l1c_phyctrl.phy_next_msg != PHY_WAIT_INTF_DECISION)
    {
        plLog(ERR, "get DESION when(next msg:%u)", l1c_phyctrl.phy_next_msg);
        return;
    }
    
    L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S* intf_decision_msg = TX_NULL;
    //send L1C_NW_INTEFERENCE_DESION_FEEDBACK
    if(TX_SUCCESS == osalBlockGetApi((void **)&intf_decision_msg, MSG_BLOCK, sizeof(L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S), 0, __func__, __LINE__))
    {
        //memset(intf_decision_msg, 0, sizeof(L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S));
        intf_decision_msg->reasonCode = p_decision_done->reasonCode;
        intf_decision_msg->feedbackType = p_decision_done->feedbackType;
        memcpy(intf_decision_msg->dwellChanOrder, p_decision_done->dwellChanOrder, 8*sizeof(u8));
        intf_decision_msg->chanSelected = p_decision_done->channelSelected;
        intf_decision_msg->bwSelected = p_decision_done->bwSelected;
        memcpy(intf_decision_msg->prbMask, p_decision_done->prbMask, 7*sizeof(u8));
        intf_decision_msg->mcs = p_decision_done->mcs;
        ps_SendMsg(L1C_TASK_ID, L1C_NW_INTEFERENCE_DESION_FEEDBACK, NW_TASK_ID, (u32 *)intf_decision_msg, sizeof(L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S));
        plLog(INF, "reason:%u,type:%u,chan:%u,bw:%u,mcs:%u",intf_decision_msg->reasonCode,intf_decision_msg->feedbackType,intf_decision_msg->chanSelected,
            intf_decision_msg->bwSelected, intf_decision_msg->mcs);
    }
    pl_memcpy(gaus_rssilist, p_decision_done->rssilist, sizeof(gaus_rssilist));
    signed short* pSrc = p_decision_done->rssilist;
    signed short* pDst = gaus_rssilist;
    int cmpFlg = memcmp(pDst, pSrc, sizeof(gaus_rssilist));
    plLog(TRC, "intf_decision_fb Src %d %d %d %d %d %d %d %d %d %d %d %d %d", pSrc[0], pSrc[1], pSrc[2], pSrc[3], pSrc[4], pSrc[5], pSrc[6], pSrc[7], pSrc[8], pSrc[9], pSrc[10], pSrc[11], pSrc[12]);
    plLog(TRC, "intf_decision_fb Dst %d %d %d %d %d %d %d %d %d %d %d %d %d", pDst[0], pDst[1], pDst[2], pDst[3], pDst[4], pDst[5], pDst[6], pDst[7], pDst[8], pDst[9], pDst[10], pDst[11], pDst[12]);
    if(cmpFlg)
        plLog(ERR, "intf_decision_fb Unsafe Copy %d", cmpFlg);

    /* DSP has finished intf desition*/
    l1c_phyctrl.phy_next_msg = PHY_WAIT_NO_MSG;
    if(l1c_phyctrl.phyctrl_mode < PHY_CTRL_INTF_DECISION_DONE)
        l1c_phyctrl.phyctrl_mode = PHY_CTRL_INTF_DECISION_DONE;
    else{
        plLog(INF, "Decision reported from DSP, L1 State: %d", l1c_phyctrl.phyctrl_mode);
    }
}
#endif

void l1c_phyctrl_node_syn_status_hdl(rxind_node_syn_status_t* p_node_syn_status)
{
    if(l1c_phyctrl.phy_next_msg != PHY_WAIT_NODE_SYNC)
    {
        plLog(ERR, "dl sync sfn %u.%u,(next msg:%u)",l1c.frame,l1c.subframe,l1c_phyctrl.phy_next_msg);
        return;
    }

    if(p_node_syn_status->result == IN_SYNC_STATUS)
    {
#ifdef WIN32
        g_testsfn = 30;//reset test sfn, for NW stutas judge like: if((SUB_FRAME_4 == sf) && (rf == ((myNodeId +32 - 2)%32)))
#endif
        plLog(INF, "set dl sync at sfn %u.%u,(%u,%u)",p_node_syn_status->sfn,p_node_syn_status->sf,l1c.frame,l1c.subframe);
        /* before initial node(s) info received, the sfn is a local system value,after get node(s) info
            sfn from dsp is a net value from MIB, so just set the report one*/
        if ((p_node_syn_status->sfn< MAX_FRAME_NUM) && (p_node_syn_status->sf < MAX_SUBFRAME_NUM))
        {
                l1c.frame = p_node_syn_status->sfn;
                l1c.subframe = p_node_syn_status->sf;
                l1c.is_first_dlsync_sfn = TX_TRUE;
        }
        //update sfn fn and send DSP dl_sync
        l1c_phyctrl.phyctrl_mode = PHY_CTRL_DL_SYNC;
        l1c_phyctrl.phy_next_msg = PHY_WAIT_NO_MSG;
        // 
        // resetMcsStat();
    }
    else
    {
        plLog(ERR, "l1c_phyctrl_node_syn_status_hdl:%u,%u,%u,%u",
            p_node_syn_status->result,
            p_node_syn_status->node_id,
            p_node_syn_status->sf,
            p_node_syn_status->sfn);
    }
    return;
}


  _NO_INSTRUMENT_   
void l1c_phyctrl_phy_err_report_hdl(rxind_phy_error_report_t* p_phy_err_report)
{
    //printf("l1c_phyctrl_phy_err_report_hdl\r\n"); //to do 0711
    return;
}

//when harq ack lost, DSP need notice L1C, mark ACK to harq Feedback table
void l1c_phyctrl_harq_ack_lost_hdl(rxind_harq_ack_lost_t* p_harq_ack_lost)
{
    u8 index = 0;
    u32 mask = 0;
    u64 fbmask = 0;
    u8 maxHarqIdValid = MAX_HARQ_PROC_NUM-2;
    u8 halfRng = maxHarqIdValid >> 1; // half=31 for 62 maxHarqIdValid
    u8 isExt = 0;
    u8 lshPos = 0;
    plLog(INF, "harq_ack_lost:%u,%u-%u", p_harq_ack_lost->node_id, p_harq_ack_lost->harqid0, p_harq_ack_lost->harqid1);

    if ((p_harq_ack_lost->node_id > MAX_NODE_ID) || (p_harq_ack_lost->node_id < MIN_NODE_ID) 
        || (p_harq_ack_lost->node_id == l1c.node_id))
    {
        plLog(ERR,"harq_ack_lost node: %u", p_harq_ack_lost->node_id);
        return;
    }

    // mark node has new feed back received
    index = p_harq_ack_lost->node_id - 1;
    mask = 1 << index;

    if (p_harq_ack_lost->harqid0 <= l1c.max_valid_harq_id)
    {
        g_harqFeedback.new_fb_mask |= mask;
#if 1  // when max harq proc is 64
        isExt = (p_harq_ack_lost->harqid0 >= halfRng) ? 1:0;
#endif
        lshPos = p_harq_ack_lost->harqid0 - isExt * halfRng;
        fbmask = ((u64)0x3 << (lshPos << 1)); //0b11 << (harqId*2)
        // for ack crc is 0, just clear harq bit to 0 will send ack
        g_harqFeedback.fb[2*index + isExt] &= (~fbmask);

        if (p_harq_ack_lost->harqid1 <= l1c.max_valid_harq_id)
        {
#if 1    // when max harq proc is 64
            isExt = (p_harq_ack_lost->harqid1 >= halfRng) ? 1:0;
#endif
            lshPos = p_harq_ack_lost->harqid1 - isExt * halfRng;
            fbmask = ((u64)0x3 << (lshPos << 1)); //0b11 << (harqId*2)
            // for ack crc is 0, just clear harq bit to 0 will send ack
            g_harqFeedback.fb[2*index + isExt] &= (~fbmask);
        }
        plLog(DBG, "harqFeedback:%llx", g_harqFeedback.fb[2*index]);
    }
    return;
}

#ifdef COEXIST_OPTI_EN
void l1c_phyctrl_coexist_nb_timing_hdl(rxind_coexist_nb_timing_t* curr_coexist_nb_timing)
{
    g_coexist_nb_timing.commandSwitch = 1;
    g_coexist_nb_timing.coexist_nb_timing.type = curr_coexist_nb_timing->type;
    g_coexist_nb_timing.coexist_nb_timing.rootsfn = curr_coexist_nb_timing->rootsfn;
    g_coexist_nb_timing.coexist_nb_timing.roottiming = curr_coexist_nb_timing->roottiming;
	plLog(INF, "coexist_nb_timing:%u,%d,%d", g_coexist_nb_timing.coexist_nb_timing.type, g_coexist_nb_timing.coexist_nb_timing.rootsfn, g_coexist_nb_timing.coexist_nb_timing.roottiming);
}
#endif

/* Identify NODE_RX.indication from DSP and call corresponding function */
void l1c_phyctrl_rxind_dsp_hdl(dsp_rx_bitmap_t* bitmap, sidb_t* sidb)
{
    if (bitmap->start_confirm)//only on dsp start
        l1c_phyctrl_start_cfm_hdl(sidb->l1_param.curr_start_confirm);
    if (bitmap->rf_status)//only when rf config
        l1c_phyctrl_rf_status_check_confirm_hdl(sidb->l1_param.curr_rf_status_check_confirm);
    if (bitmap->node_sync_stat)//only before node dl sync
        l1c_phyctrl_node_syn_status_hdl(sidb->l1_param.curr_node_syn_status);
#ifdef COEXIST_OPTI_EN
    if (bitmap->coexist_nb_timing)
        l1c_phyctrl_coexist_nb_timing_hdl(sidb->l1_param.curr_coexist_nb_timing);
#endif	
    if (bitmap->node_info)
        l1c_phyctrl_nodeinfo_hdl(sidb->l1_param.curr_node_info);
    if (bitmap->nodesearch_stop)//todo
        l1c_phyctrl_nodeserach_stop_confirm_hdl(sidb->l1_param.curr_nodeserach_stop_confirm);
    if (bitmap->meas_report == 1)
    {
        l1c_phyctrl_meas_report_hdl(sidb->l1_param.curr_meas_report[0]);
    }
    else if (bitmap->meas_report == 2)
    {
        l1c_phyctrl_meas_report_hdl(sidb->l1_param.curr_meas_report[0]);
        l1c_phyctrl_meas_report_hdl(sidb->l1_param.curr_meas_report[1]);
    }//else do nothing
    if (bitmap->phy_err_report)
        l1c_phyctrl_phy_err_report_hdl(sidb->l1_param.curr_phy_err_report);
    if (bitmap->harq_ack_lost)
        l1c_phyctrl_harq_ack_lost_hdl(sidb->l1_param.curr_harq_ack_lost);
#ifdef ANTI_INTERFERE
    if (bitmap->intf_decision_fb)//only when init intf decision
        l1c_phyctrl_intf_decision_fb_hdl(sidb->l1_param.curr_intf_decision_feedback);
    if(bitmap->dsp_reset_ready)
        l1c_phyctrl_dsp_reset_ready_hdl();
#endif  
}

#if SLICE_DEBUG
void sliceAllocator_disable(sliceAllocator_t* alloc) {
    const s16 c_STACK_BOTTOM = -1;
    alloc->stack_top = c_STACK_BOTTOM;
    pl_memset(alloc->slice_bitmap, 0, sizeof(alloc->slice_bitmap));
    return;
}

void sliceAllocator_init(sliceAllocator_t* alloc) {
    // init stack 0, 1, 2, ..., SLICE_COUNT-1
    for (u16 i = 0; i < SLICE_COUNT; i++) {
        alloc->free_slices[i] = i;
    }
    alloc->stack_top = SLICE_COUNT - 1;  // sp: init as the last one.
    
    // clean the bitmap
    pl_memset(alloc->slice_bitmap, 0, sizeof(alloc->slice_bitmap));
    
    alloc->allocations_total = 0;
    alloc->free_total = 0;
    alloc->allocations_failed = 0;
    alloc->double_free_errors = 0;
    alloc->invalid_free_errors = 0;
}

// slice batch allocation 
u16 slice_alloc_batch(sliceAllocator_t* alloc, u16 count, u16* result_slices) {
    const u64 c_BIT = 1ULL;
    // sanity check
    if (count > MAX_BATCH_SIZE) {
        alloc->allocations_failed++;
        return 0;
    }

    // sp top check, if the number 
    if (alloc->stack_top + 1 < count) {
        alloc->allocations_failed++;
        return 0;  // no allocation if not enough slices.
    }
    
    // get {count} slices from sp
    u16 start_idx = alloc->stack_top - count + 1;
    for (u16 i = 0; i < count; i++) {
        u16 slice = alloc->free_slices[start_idx + i];
        result_slices[i] = slice;
        // update bitmap for checking.
        // WORD_SIZE = 64
        // u16 word_idx = slice / WORD_SIZE; 
        // could be optimized as follows:
        u16 word_idx = slice >> 6;
        // u16 bit_idx = slice % WORD_SIZE;
        // could be optimized as follows:
        u16 bit_idx = slice & 0x3F;
        alloc->slice_bitmap[word_idx] |= (c_BIT << bit_idx);
    }
    
    // update sp to latest.
    alloc->stack_top -= count;
    alloc->allocations_total += count;
    
    return count;
}

// slice release for one resource
void slice_free(sliceAllocator_t* alloc, u16 slice) {
    const u64 c_BIT = 1ULL;
    // range checking
    if (slice >= SLICE_COUNT) {
        alloc->invalid_free_errors++;
        return;
    }
    // WORD_SIZE = 64
    // u16 word_idx = slice / WORD_SIZE; 
    // could be optimized as follows:
    u16 word_idx = slice >> 6;
    // u16 bit_idx = slice % WORD_SIZE;
    // could be optimized as follows:
    u16 bit_idx = slice & 0x3F;

    u64 bit_mask = c_BIT << bit_idx;
    // bit-map checking
    if (!(alloc->slice_bitmap[word_idx] & bit_mask)) {
        alloc->double_free_errors++;
        return;
    }
    alloc->slice_bitmap[word_idx] &= ~bit_mask;
    // overflow check.
    if (alloc->stack_top + 1 >= SLICE_COUNT) {
        alloc->stack_overflow_errors++;
        return;
    }
    // after checking, just return resource to sp.
    if (alloc->stack_top + 1 < SLICE_COUNT) {
        alloc->free_slices[++alloc->stack_top] = slice;
        alloc->free_total++;
    }
}
// free slice in batch
void slice_free_batch(sliceAllocator_t* alloc, u16 count, const u16* slices) {
    // input check
    if (count == 0 || slices == NULL) {
        return;
    }
    
    // max check
    if (count > MAX_BATCH_SIZE) {
        return;
    }
    
    // stack check
    if (alloc->stack_top + count >= SLICE_COUNT) {
        alloc->stack_overflow_errors += count; // stack overflow error check.
        return;
    }
    
    // for each resource in the input
    for (u16 i = 0; i < count; i++) {
        u16 slice = slices[i];
        // range check
        if (slice >= SLICE_COUNT) {
            alloc->invalid_free_errors++;
            continue; // skip invalid resource
        }
        // bit map update
        u16 word_idx = slice >> 6;
        u16 bit_idx = slice & 0x3F;
        u64 bit_mask = 1ULL << bit_idx;
        
        // double free check.
        if (!(alloc->slice_bitmap[word_idx] & bit_mask)) {
            alloc->double_free_errors++;
            continue; // skip double free
        }
        // clean up bitmap
        alloc->slice_bitmap[word_idx] &= ~bit_mask;
        // put it back to free slices array.
        alloc->free_slices[++alloc->stack_top] = slice;
        alloc->free_total++;
    }
}
#else
void sliceAllocator_disable(sliceAllocator_t* alloc) {
    const s16 c_STACK_BOTTOM = -1;
    alloc->stack_top = c_STACK_BOTTOM;
    return;
}

void sliceAllocator_init(sliceAllocator_t* alloc) {
    // init stack 0, 1, 2, ..., SLICE_COUNT-1
    for (u16 i = 0; i < SLICE_COUNT; i++) {
        alloc->free_slices[i] = i;
    }
    alloc->stack_top = SLICE_COUNT - 1;  // sp: init as the last one.
}

// slice batch allocation 
u16 slice_alloc_batch(sliceAllocator_t* alloc, u16 count, u16* result_slices) {
    // sanity check
    if (count > MAX_BATCH_SIZE) {
        return 0;
    }

    // sp top check, if the number 
    if (alloc->stack_top + 1 < count) {
        return 0;  // no allocation if not enough slices.
    }
    
    // get {count} slices from sp
    u16 start_idx = alloc->stack_top - count + 1;
    for (u16 i = 0; i < count; i++) {
        u16 slice = alloc->free_slices[start_idx + i];
        result_slices[i] = slice;
    }
    
    // update sp to latest.
    alloc->stack_top -= count;
    return count;
}

// slice release for one resource
void slice_free(sliceAllocator_t* alloc, u16 slice) {
    // range checking
    if (slice >= SLICE_COUNT) {
        return;
    }
    // stack check
    if (alloc->stack_top + 1 >= SLICE_COUNT) {
        return;
    }
    // after checking, just return resource to sp.
    if (alloc->stack_top + 1 < SLICE_COUNT) {
        alloc->free_slices[++alloc->stack_top] = slice;
    }
}

// free slice in batch
void slice_free_batch(sliceAllocator_t* alloc, u16 count, const u16* slices) {
    // input check
    if (count == 0 || slices == NULL) {
        return;
    }
    
    // max check
    if (count > MAX_BATCH_SIZE) {
        return;
    }
    
    // stack check
    if (alloc->stack_top + count >= SLICE_COUNT) {
        return;
    }
    
    // for each resource in the input
    for (u16 i = 0; i < count; i++) {
        u16 slice = slices[i];
        
        // range check
        if (slice >= SLICE_COUNT) {
            continue; // skip invalid resource
        }       
        // put it back to free slices array.
        alloc->free_slices[++alloc->stack_top] = slice;
    }
}
#endif

