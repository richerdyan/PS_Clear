/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include "psinterface.h"
#include "l1c_common.h"
#include "l1drv.h"
#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "l1_interface.h"
#include   "pl_log.h"
#include   "utilities_def.h"
#include   "l1crx_task.h"
#include "l1c_phyctrl.h"
#include "node_infos_base.h"

#ifdef PC_TEST
#include "nw_access.h"
#endif

#undef THIS_MODULE
#define THIS_MODULE               MODULE_L1CRX

Harq_tx_table g_harqinfo[MAX_NODE_NUM] = {0}; //index  use nodeid-1

Harq_Feedback g_harqFeedback = {0};

u8* g_ulFpgaRxBaseAddr = TX_NULL; // this buffer is point to the buffer already filled RX data from DMA
u32* g_rxBufferAddr64[4];//point to buffer 64 bit align
u32* g_rxBufferAddrReserve;//point to fixed addr when g_rxBufferAddr64 can not allocate due to MAC free action

channel_quality_detail g_meas_report_table[MAX_NODE_NUM] = {0};
pdu_recv g_pdu_recv_stat_table[MAX_NODE_NUM] = {0};
volatile u32 gulL1cRcvPduToMacBytes = 0;
volatile u32 gulL1cRcvInitSuccPduCnt = 0;
volatile u32 gulL1cRcvInitPduErrCnt = 0;

psch_ctl_reg_t g_pschCtl = {0};

u32 l1cRxCnt = 0;
u8* curr_psch_raw;
psch_data_head_t curr_psch_data_head = {0}; // NODE_RX.indication message from FPGA
extern u8 g_subframe;
extern void hal_DCacheInvalidateRange(void* adr, u32 len);
extern psch_rx_prescheinfo g_rxSourceNode[10];

extern u8 g_l1_ada_mcs_api;
extern u8 global_max_mcs;

#ifdef PC_TEST
u32 g_test_psch_ctrl = 0;
u32 g_test_psch_nodeid = 1;
#endif // !PC_TEST
extern l1c_phyctrl_t l1c_phyctrl;

#define L1_TX_SCHED_TIME_BDGT 3
#define L1_RX_DECOD_TIME_BDGT 3
#define MAC_TX_SCHED_TIME_BDGT 4
#define PHY_TX_TIME_BDGT 1
#define L1_MIN_RTT (L1_RX_DECOD_TIME_BDGT + MAC_TX_SCHED_TIME_BDGT + PHY_TX_TIME_BDGT)
 
// same as initAdaBlerMcsCtrl
adaBlerMcsCtrl_t g_adaBlerMcsCtrl = {
    .blerCalcTimer = L1_INVALID_S16,
    .blerApplyTimer = L1_INVALID_U16,
    .currBlerMcs = L1_INVALID_U8,
    .currSnrMcs = L1_INVALID_U8,
    .newBlerMcs = FALSE,
    .blerMcsUpdate = L1_INVALID_U8,
    .currRxTotTb = 0,
    .currRxNakTb = 0,
    .currRxAckTb = 0,
    .adaBlerMcsStat = ADA_BLER_MCS_INIT,
    .adaBlerMcsEvnt = ADA_MCS_EVNT_NONE
};
appliedMcsFilter_t g_appliedMcsFilter = {
    .sum = 0,
    .cnt = 0,
    .win = {0},
    .idx = 0,
    .avrgMcs = 0
};
adaBlerScheme_t g_adaBlerScheme[] = {
    adaBlerSchemeNone,
    adaBlerSchemeConservative,
    adaBlerSchemeBalanced,
    adaBlerSchemeAggressive
};


harqFbStatistics_t g_adaBlerMcsStstc = {0,0,0};

u16 g_initSnrMcsRatingCoeff[4] = {100, 90, 85, 70};
u16 g_snrMcsEvalCoeff = 0;

#define DISABLE_PTINT_HQ_FB_SUM 0
#define HQ_FB_RPT_SUM_DBG_LVL DBG

hqFbRptSum_t g_hqFbRptSum = {0};

rxSfDecodeStsMan_t g_rxSfDecodeStsMan = {0};
l1cInftEvntMan_t   g_l1cInftEvntMan = {0};

static inline void resetRxSfDecodeStsMan(rxSfDecodeStsMan_t* pRx){
    memset(pRx, 0, sizeof(rxSfDecodeStsMan_t));
}

static inline void resetL1cMeasTasks(l1cInftEvntMan_t* pL1Intf){
    pL1Intf->measPatternSchdTot = 0;
    pL1Intf->measPatternDone = 0;
    pL1Intf->l1cMeasDone = 0;
    pL1Intf->rxSfTotPlanned = 0;
    pL1Intf->maxPttrn = 2;
    for(u8 k=0; k<8; k++){
        pL1Intf->measPttrn[k].checked = 1;
        pL1Intf->measPttrn[k].sf = L1_INVALID_U8;
        pL1Intf->measPttrn[k].fr = L1_INVALID_U8;
    }
}

static inline void resetL1cInftEvntMan(l1cInftEvntMan_t* pL1cIntf){
    pL1cIntf->slowMeas = FALSE;
    pL1cIntf->intfSfRes[0] = L1_INVALID_U8;
    pL1cIntf->intfSfRes[1] = L1_INVALID_U8;
    pL1cIntf->intfFrRes[0] = L1_INVALID_U8;
    pL1cIntf->intfFrRes[1] = L1_INVALID_U8;
}

static inline void resetSfFastMeasScheduler(l1cInftEvntMan_t* pL1Intf){
    pL1Intf->fastMeasEvntTot = 0;
    pL1Intf->fastMeasFrElapseMap = 0;
    pL1Intf->fastMeasSfResMap = 0;
    pL1Intf->fastMeasEvntMax = 0;
    if(pL1Intf->measPatternSchdTot <= pL1Intf->maxPttrn){
        pL1Intf->fastMeasEvntMax = pL1Intf->maxPttrn - pL1Intf->measPatternSchdTot;
    }
    memset(pL1Intf->intfFast2SlowFrRes, L1_INVALID_U8, sizeof(pL1Intf->intfFast2SlowFrRes));
    memset(pL1Intf->intfFast2SlowSfRes, L1_INVALID_U8, sizeof(pL1Intf->intfFast2SlowSfRes));
    memset(pL1Intf->fastMeasSf, 0, sizeof(pL1Intf->fastMeasSf));
    for(u8 i = 0; i < 10; i++){
        pL1Intf->fastMeasSf[i].firstErrFr = L1_INVALID_U8;
    }
}


void initL1cMeas(){
    rxSfDecodeStsMan_t* pL1Dec = &g_rxSfDecodeStsMan;
    l1cInftEvntMan_t* pL1Intf = &g_l1cInftEvntMan;
    resetRxSfDecodeStsMan(pL1Dec);
    resetL1cMeasTasks(pL1Intf);
    resetL1cInftEvntMan(pL1Intf);
    resetSfFastMeasScheduler(pL1Intf);
}

static inline u8 getOnePosLsb(u32 val) {
    // keep the lsb 1
    // get val's two's complement 
    val = val & (~val + 1);
    
    // LUT for De Bruijn
    static const u8 table[32] = {
        0, 1, 28, 2, 29, 14, 24, 3,
        30, 22, 20, 15, 25, 17, 4, 8,
        31, 27, 13, 23, 21, 19, 16, 7,
        26, 12, 18, 6, 11, 5, 10, 9
    };
    
    // Use De Bruijn Seq to check
    static const u32 deBruijn = 0x077CB531U;
    u32 idx = (val * deBruijn) >> 27;
    return table[idx];
}

// make sure val is non-zero
u8 getOnePosLsbU32(u32 val){
#ifdef WIN32
    return getOnePosLsb(val);
#else
    return __builtin_ctz(val);
#endif
}
static inline void l1cIntfCalcSfByRxDec(rxSfDecodeStsMan_t* pRx, u8* out){
    const u16 oneScaledInU16 = 0xFFFF;
    const u16 sanityThScaledInU16 = (0xFFFF / 100) * 50;  // 50%
    const u16 corrThScaledInU16Unit = 0xFFFF / 100;  // 1%
    u16 corrThScaledInU16 = 0;
    u8 frErrTh = 0;
    switch(g_l1_ada_mcs_api){
        case ADA_SCHEME_NONE:
            corrThScaledInU16 = corrThScaledInU16Unit * 15;  // 15% bler
            frErrTh = 3;
            break;
        case ADA_SCHEME_CONSERVE:
            corrThScaledInU16 = corrThScaledInU16Unit * 20;  // 20% bler
            frErrTh = 4;
            break;
        case ADA_SCHEME_BALANCED:
            corrThScaledInU16 = corrThScaledInU16Unit * 30;  // 30% bler
            frErrTh = 4;
            break;
        case ADA_SCHEME_AGGRESSIVE:
            corrThScaledInU16 = corrThScaledInU16Unit * 40;  // 40% bler
            frErrTh = 4;
            break;
        default:
            corrThScaledInU16 = corrThScaledInU16Unit * 20;  // 20% bler
            frErrTh = 4; 
            break;
    }

    u16 res[10] = {0};
    u8 maxPos[2] = {0};
    u32 resSum = 0;
    u8 noRxCnt = 0;
    // u32 resSumAvg = 0;
    out[0] = L1_INVALID_U8;
    out[1] = L1_INVALID_U8;
    
    for(u8 i = 0; i<10; i++){
        u16 rxTot = pRx->sf[i].dataTot + pRx->sf[i].speTot;
        if(rxTot == 0){
            noRxCnt++;
            res[i] = 0;
            continue;
        }
        u16 errTot = pRx->sf[i].crcSpeErrCnt + pRx->sf[i].crcDataErrCnt;
        u16 resTmp = oneScaledInU16 / rxTot;
        resTmp *= errTot;
        resSum += (u32)resTmp;
        res[i] = resTmp;
    }
    u8 rxCnt = 10 - noRxCnt;
    u8 resCnt = 0;
    u8 rxCntOthers = 0;
    if(res[0] > res[1]){
        maxPos[0] = 0;
        maxPos[1] = 1;
    }else{
        maxPos[1] = 0;
        maxPos[0] = 1;
    }
    for(u8 i = 2; i < 10; i++){
        if(res[i] > res[maxPos[0]]){
            maxPos[1] = maxPos[0];
            maxPos[0] = i;
        }else if(res[i] > res[maxPos[1]]){
            maxPos[1] = i;
        }
    }
    if(rxCnt > 1){
        resSum -=res[maxPos[0]];
        resSum -=res[maxPos[1]];
        rxCntOthers = rxCnt - 2; // if only 2 sf has data, it will degrade to abs percentage judgement
        resCnt = 2;
    }else if(rxCnt){
        resSum -=res[maxPos[0]];
        resCnt = 1;
        rxCntOthers = 0; // if only 1 sf has data, it will degrade to abs percentage judgement
    }else{
        resCnt = 0;
    }
    // resSumAvg = resSum / 8;
    for (u8 i = 0; i < resCnt; i++){
        if((((u32)res[maxPos[i]] * rxCntOthers >= resSum * 3) && (res[maxPos[i]] > corrThScaledInU16)) ||
            (res[maxPos[i]] >= sanityThScaledInU16)){
            if(pRx->sf[maxPos[i]].frErr >= frErrTh)
                out[i] = maxPos[i];
        }
    }
    return;
}
/* 
 * Frame Selection Priority Algorithm:
 * 
 * Priority 1: Frames where BOTH candidate subframes have CRC errors 
 *            in BOTH data AND special channels (highest confidence)
 * Priority 2: Frames where BOTH candidate subframes have CRC errors
 *            in EITHER data OR special channel
 * Priority 3: Frames with errors in one subframe's AND/OR combinations
 * Priority 4: Fallback - any frame with errors
 * 
 * Returns up to 2 frame indices with the highest confidence
 */
static inline void l1cIntfCalcFrByRxDec(rxSfDecodeStsMan_t* pRx, l1cInftEvntMan_t* pL1cIntf){
    u8* pSf = pL1cIntf->intfSfRes;
    u8* pFr = pL1cIntf->intfFrRes;
    u32 dataErrMap = 0;
    u32 speErrMap = 0;
    u32 pos0ErrOrMap = 0;
    u32 pos1ErrOrMap = 0;
    u32 pos0ErrAndMap = 0;
    u32 pos1ErrAndMap = 0;
    u32 maskP1 = 0;
    u32 maskP2 = 0;
    BOOL doneP1 = FALSE;
    u32 bitmap = 0;
    u8 resCnt = 0;
    pFr[0] = L1_INVALID_U8;
    pFr[1] = L1_INVALID_U8;

    if((pSf[0] != L1_INVALID_U8) && (pSf[1] != L1_INVALID_U8)){
        dataErrMap = pRx->sf[pSf[0]].crcDataErrMap & pRx->sf[pSf[1]].crcDataErrMap;
        speErrMap = pRx->sf[pSf[0]].crcSpeErrMap & pRx->sf[pSf[1]].crcSpeErrMap;
        pos0ErrOrMap = pRx->sf[pSf[0]].crcDataErrMap | pRx->sf[pSf[0]].crcSpeErrMap;
        pos1ErrOrMap = pRx->sf[pSf[1]].crcDataErrMap | pRx->sf[pSf[1]].crcSpeErrMap;
        pos0ErrAndMap = pRx->sf[pSf[0]].crcDataErrMap & pRx->sf[pSf[0]].crcSpeErrMap;
        pos1ErrAndMap = pRx->sf[pSf[1]].crcDataErrMap & pRx->sf[pSf[1]].crcSpeErrMap;
        u8 fullMskCntPrio1 = popcountU32(dataErrMap & speErrMap);
        u8 fullMskCntPrio2 = popcountU32(pos0ErrOrMap & pos1ErrOrMap);

/*------------------------ Prio-1 & 2 priority ------------------------*/
        if(fullMskCntPrio1 > 1){
            // get more than 1 occasion.
            maskP1 = dataErrMap & speErrMap;
            pFr[0]= getOnePosLsbU32(maskP1);
            pFr[1]= getOnePosLsbU32(maskP1 & (~(1UL << pFr[0])));
            return;
        }else if(fullMskCntPrio1 > 0){
            // get 1 occasion.
            // do not return.
            maskP1 = dataErrMap & speErrMap;
            pFr[resCnt++]= getOnePosLsbU32(maskP1);
            doneP1 = TRUE;
        }else if(fullMskCntPrio2 > 1){
            // get more than 1 occasion.
            maskP2 = pos0ErrOrMap & pos1ErrOrMap;
            pFr[0]= getOnePosLsbU32(maskP2);
            pFr[1]= getOnePosLsbU32(maskP2 & (~(1UL << pFr[0])));
            return;
        }else if(fullMskCntPrio2 > 0){
            // get 1 occasion.
            // do not return.
            maskP2 = pos0ErrOrMap & pos1ErrOrMap;
            pFr[resCnt++]= getOnePosLsbU32(maskP2);
        }
/*------------------------ Prio-2 priority ------------------------*/
        if(doneP1 && fullMskCntPrio2){
            maskP2 = pos0ErrOrMap & pos1ErrOrMap & (~(1UL << pFr[0]));
            if(maskP2){
                pFr[resCnt++]= getOnePosLsbU32(maskP2);
                return;
            }
        }
        // check if there is any occasion.
        // select 1 result different from stored res,
        if(resCnt == 1){
/*------------------------ Prio-3 priority ------------------------*/
            u32 maskRes0 = (~(1UL << pFr[0]));
            u32 mapPrio[6] = {
                pos0ErrAndMap & maskRes0,
                pos1ErrAndMap & maskRes0,
                pRx->sf[pSf[0]].crcSpeErrMap & maskRes0,
                pRx->sf[pSf[0]].crcDataErrMap & maskRes0,
                pRx->sf[pSf[1]].crcSpeErrMap & maskRes0,
                pRx->sf[pSf[1]].crcDataErrMap & maskRes0,
            };
            for(u8 i = 0; i <6; i++ ){
                if(mapPrio[i]){
                    pFr[resCnt++]= getOnePosLsbU32(mapPrio[i]);
                    return;
                }
            }
        }else{
/*------------------------ Prio-3 priority ------------------------*/
            u32 mskPos1 = ~(0UL);
            if(pos0ErrAndMap){
                pFr[resCnt++]= getOnePosLsbU32(pos0ErrAndMap);
            }else if(pos1ErrAndMap){
                pFr[resCnt++]= getOnePosLsbU32(pos1ErrAndMap);
                mskPos1 = 0;
            }
/*------------------------ Prio-3 & 4 priority ------------------------*/
            if(resCnt == 1){
                u32 maskRes0 = (~(1UL << pFr[0]));
                u32 mapPrio[5] = {
                    mskPos1 & pos1ErrAndMap & maskRes0,
                    pRx->sf[pSf[0]].crcSpeErrMap & maskRes0,
                    pRx->sf[pSf[0]].crcDataErrMap & maskRes0,
                    pRx->sf[pSf[1]].crcSpeErrMap & maskRes0,
                    pRx->sf[pSf[1]].crcDataErrMap & maskRes0,
                };
                for(u8 i = 0; i <5; i++ ){
                    if(mapPrio[i]){
                        pFr[resCnt++]= getOnePosLsbU32(mapPrio[i]);
                        return;
                    }
                }
            }else{
/*------------------------ get first res ------------------------*/
                if((bitmap = pRx->sf[pSf[0]].crcSpeErrMap)){
                    pFr[resCnt++]= getOnePosLsbU32(bitmap);
                }else if((bitmap = pRx->sf[pSf[0]].crcDataErrMap)){
                    pFr[resCnt++]= getOnePosLsbU32(bitmap);
                }else if((bitmap = pRx->sf[pSf[1]].crcSpeErrMap)){
                    pFr[resCnt++]= getOnePosLsbU32(bitmap);
                }else if((bitmap = pRx->sf[pSf[1]].crcDataErrMap)){
                    pFr[resCnt++]= getOnePosLsbU32(bitmap);
                }else{
                    return;
                }
/*------------------------ get 2nd res ------------------------*/
                if((bitmap = pRx->sf[pSf[1]].crcSpeErrMap & (~(1UL << pFr[0])))){
                    pFr[resCnt++]= getOnePosLsbU32(bitmap);
                }else if((bitmap = pRx->sf[pSf[1]].crcDataErrMap & (~(1UL << pFr[0])))){
                    pFr[resCnt++]= getOnePosLsbU32(bitmap);
                }else{
                    return;
                }
            }
        }
    }else if(pSf[0] != L1_INVALID_U8){
        pos0ErrAndMap = pRx->sf[pSf[0]].crcDataErrMap & pRx->sf[pSf[0]].crcSpeErrMap;
        u8 mskCntPrio1 = popcountU32(pos0ErrAndMap);
        u8 mskCntSpe = popcountU32(pRx->sf[pSf[0]].crcSpeErrMap);
        u8 mskCntData = popcountU32(pRx->sf[pSf[0]].crcDataErrMap);
        doneP1 = FALSE;
        if(mskCntPrio1 > 1){
            pFr[0]= getOnePosLsbU32(pos0ErrAndMap);
            pFr[1]= getOnePosLsbU32(pos0ErrAndMap & (~(1UL << pFr[0])));
            return;
        }else if(mskCntPrio1){
            // get 1 occasion.
            // do not return.
            pFr[resCnt++]= getOnePosLsbU32(pos0ErrAndMap);
            doneP1 = TRUE;
        }else if(mskCntSpe > 1){
            pFr[0]= getOnePosLsbU32(pRx->sf[pSf[0]].crcSpeErrMap);
            pFr[1]= getOnePosLsbU32(pRx->sf[pSf[0]].crcSpeErrMap & (~(1UL << pFr[0])));
            return;
        }else if(mskCntSpe){
            pFr[resCnt++]= getOnePosLsbU32(pRx->sf[pSf[0]].crcSpeErrMap);
        }
        if(doneP1 && mskCntSpe){
            u32 maskSpe = pRx->sf[pSf[0]].crcSpeErrMap & (~(1UL << pFr[0]));
            if(maskSpe){
                pFr[resCnt++]= getOnePosLsbU32(maskSpe);
                return;
            }
        }
        if(resCnt == 1){
            u32 maskRes0 = (~(1UL << pFr[0]));
            u32 mapPrio[2] = {
                pRx->sf[pSf[0]].crcSpeErrMap & maskRes0,
                pRx->sf[pSf[0]].crcDataErrMap & maskRes0,
            };
            for(u8 i = 0; i <2; i++ ){
                if(mapPrio[i]){
                    pFr[resCnt++]= getOnePosLsbU32(mapPrio[i]);
                    return;
                }
            }
        }else{
            if(mskCntData > 1){
                pFr[0]= getOnePosLsbU32(pRx->sf[pSf[0]].crcDataErrMap);
                pFr[1]= getOnePosLsbU32(pRx->sf[pSf[0]].crcDataErrMap & (~(1UL << pFr[0])));
            }else if(mskCntData){
                pFr[0]= getOnePosLsbU32(pRx->sf[pSf[0]].crcDataErrMap);
            }
        }
    }
}
static inline void calcInterfereByRxSfDec(rxSfDecodeStsMan_t* pRx, l1cInftEvntMan_t* pL1cIntf){
    if(pL1cIntf->slowMeas){
        plLog(WARN, "L1c Interference Result is not consumed yet current time (%d %d)", l1c.frame, l1c.subframe);
    }
    l1cIntfCalcSfByRxDec(pRx, pL1cIntf->intfSfRes);
    // get at least 1 of the top2 result to check if there is any suspicious interference sf
    if(pL1cIntf->intfSfRes[0] != L1_INVALID_U8){
        l1cIntfCalcFrByRxDec(pRx, pL1cIntf);
        pL1cIntf->slowMeas = TRUE;
    }
    return;
}
static inline u32 genPatternMsk32(u8 fr, u8 numBits){
    if(numBits>31 || numBits <2 || fr > 31){  // this func is used to gen continuous 2bits to 31bits.
        return 0;
    }
    
    if(fr >= (numBits-1)){
        u8 shiftL = fr + 1 - numBits;
        return (((1UL << numBits) - 1) << shiftL);
    }else{
        u8 shiftN = numBits - 1 -fr;
        u8 shiftL = 32 - (numBits - 1 -fr);
        return ((((1UL << shiftN) - 1) << shiftL) | ((1UL << (1 + fr)) - 1));
    }
    return 0;
}
static inline void setRxSfDecodeStsMan(rxSfDecodeStsMan_t* pRx, psch_ctl_reg_t dec, u8 fr, u8 sf){
    u8 err = 0;
    if(dec.special_psch_valid || dec.tb1_valid || dec.tb2_valid)
    {
        pRx->sf[sf].rxSfValidTot += 1;
        if(dec.special_psch_valid){
            pRx->sf[sf].speTot += 1 ;
            if(dec.special_psch_crc){
                pRx->sf[sf].crcSpeErrCnt += 1;
                pRx->sf[sf].crcSpeErrMap |= (1 << fr);
                err = 1;
            }
        }
        if(dec.tb1_valid){
            pRx->sf[sf].dataTot += 1;
            if(dec.tb1_crc){
                pRx->sf[sf].crcDataErrCnt += 1;
                pRx->sf[sf].crcDataErrMap |= (1 << fr);
                err = 1;
            }
        }     
        if(dec.tb2_valid){
            pRx->sf[sf].dataTot += 1;
            if(dec.tb2_crc){
                pRx->sf[sf].crcDataErrCnt += 1;
                pRx->sf[sf].crcDataErrMap |= (1 << fr);
                err = 1;
            }
        }
        pRx->sf[sf].frErr += err;
    }else{
        pRx->sf[sf].rxSfInvldTot += 1;
    }    
    pRx->rxIntCnt++;
    return;
}
static inline void rxSfFastMeasScheduler(psch_ctl_reg_t dec, u8 fr, u8 sf){
    l1cInftEvntMan_t* pL1Intf = &g_l1cInftEvntMan;
    if(dec.special_psch_valid || dec.tb1_valid || dec.tb2_valid)
    {
        u8 accFactor = 0;
        u8 accTh = 0xFF;
        pL1Intf->fastMeasSf[sf].unhandledRxValidFr++;
        if((dec.special_psch_valid && dec.special_psch_crc) || (dec.tb1_valid && dec.tb1_crc) || (dec.tb2_valid && dec.tb2_crc)){
            accFactor = 1;
            if(pL1Intf->fastMeasSf[sf].unhandledErrFr == 0){
                pL1Intf->fastMeasSf[sf].firstErrFr = fr;
            }
        }else{
            pL1Intf->fastMeasSf[sf].firstErrFr = L1_INVALID_U8;
        }
        pL1Intf->fastMeasSf[sf].unhandledErrFr = (pL1Intf->fastMeasSf[sf].unhandledErrFr+1) * accFactor;
        if(pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_3 == 0){
            accTh = 4;
        }else if((pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_2 == 0) && (pL1Intf->fastMeasSf[sf].nContinuRxFrErrDone_3)){
            accTh = 3;
        }else if((pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_1 == 0) && (pL1Intf->fastMeasSf[sf].nContinuRxFrErrDone_2)){
            accTh = 2;
        }
        
        if(pL1Intf->fastMeasSf[sf].unhandledErrFr >= accTh){
            pL1Intf->fastMeasSfResMap |= (1U << sf);
            pL1Intf->fastMeasSf[sf].unhandledErrFr = 0;
            if(accTh == 3){
                pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_3 = 1;
            }else if(accTh == 2){
                pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_2 = 1;
            }else if(accTh == 1){
                pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_1 = 1;
            }
            if((pL1Intf->intfFast2SlowSfRes[0] == L1_INVALID_U8) &&(pL1Intf->intfFast2SlowFrRes[0] == L1_INVALID_U8)){
                pL1Intf->intfFast2SlowSfRes[0] = sf;
                pL1Intf->intfFast2SlowFrRes[0] = pL1Intf->fastMeasSf[sf].firstErrFr;
            }else if((pL1Intf->intfFast2SlowSfRes[1] == L1_INVALID_U8) &&(pL1Intf->intfFast2SlowFrRes[1] == L1_INVALID_U8)){
                pL1Intf->intfFast2SlowSfRes[1] = sf;
                pL1Intf->intfFast2SlowFrRes[1] = pL1Intf->fastMeasSf[sf].firstErrFr;
            }
            pL1Intf->fastMeasSf[sf].firstErrFr = L1_INVALID_U8;
        }
        plLog(L1_INTF_MEAS_LOG_LVL, "L1 Intf Fast Meas Debug: SF-%u Info: E3(%u %u) E2(%u %u) E1(%u %u), accTh %u, fastMeasSfResMap %04x, F2S-0 (%u %u) F2S-1 (%u %u)",
              sf,
              pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_3, pL1Intf->fastMeasSf[sf].nContinuRxFrErrDone_3,
              pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_2, pL1Intf->fastMeasSf[sf].nContinuRxFrErrDone_2,
              pL1Intf->fastMeasSf[sf].nContinuRxFrErrEvnt_1, pL1Intf->fastMeasSf[sf].nContinuRxFrErrDone_1,
              accTh,
              pL1Intf->fastMeasSfResMap,
              pL1Intf->intfFast2SlowFrRes[0], pL1Intf->intfFast2SlowSfRes[0],
              pL1Intf->intfFast2SlowFrRes[1], pL1Intf->intfFast2SlowSfRes[1]
        );
    }
}
static u8 inline updatePatternMaxNum(l1cInftEvntMan_t* pL1Intf){
    u8 maxPttrn = 0;
    l1c_t* pL1 = &l1c;
    // all threshold need to be tuned.
    switch(pL1->bw_index){
        case 0:    // bw = 5mhz.
            if(pL1Intf->rxSfTotPlanned <= 25){
                maxPttrn = 2;
            }else if(pL1Intf->rxSfTotPlanned <= 45){
                maxPttrn = 2;
            }else if(pL1Intf->rxSfTotPlanned <= 80){
                maxPttrn = 4;
            }else if(pL1Intf->rxSfTotPlanned <= 110){
                maxPttrn = 5;
            }else if(pL1Intf->rxSfTotPlanned <= 160){
                maxPttrn = 6;
            }else if(pL1Intf->rxSfTotPlanned <= 200){
                maxPttrn = 7;
            }else{
                maxPttrn = 8;
            }
            break;
        case 1:    // bw = 10mhz.
            if(pL1Intf->rxSfTotPlanned <= 25){
                maxPttrn = 1;
            }else if(pL1Intf->rxSfTotPlanned <= 45){
                maxPttrn = 2;
            }else if(pL1Intf->rxSfTotPlanned <= 80){
                maxPttrn = 4;
            }else if(pL1Intf->rxSfTotPlanned <= 110){
                maxPttrn = 5;
            }else if(pL1Intf->rxSfTotPlanned <= 160){
                maxPttrn = 6;
            }else if(pL1Intf->rxSfTotPlanned <= 200){
                maxPttrn = 7;
            }else{
                maxPttrn = 8;
            }
            break;
        case 2:    // bw = 20mhz.
            if(pL1Intf->rxSfTotPlanned <= 25){
                maxPttrn = 1;
            }else if(pL1Intf->rxSfTotPlanned <= 45){
                maxPttrn = 2;
            }else if(pL1Intf->rxSfTotPlanned <= 80){
                maxPttrn = 4;
            }else if(pL1Intf->rxSfTotPlanned <= 110){
                maxPttrn = 5;
            }else if(pL1Intf->rxSfTotPlanned <= 160){
                maxPttrn = 6;
            }else if(pL1Intf->rxSfTotPlanned <= 200){
                maxPttrn = 7;
            }else{
                maxPttrn = 8;
            }
            break;
        default:
            maxPttrn = 4;
            break;
    }

    return maxPttrn;
}
static inline void genMeasPattern(l1cInftEvntMan_t* pL1Intf){
    pL1Intf->measPatternSchdTot = 0;
    pL1Intf->measPatternDone = 0;
    // global counter that will last across the super frame. 
    // pL1Intf->l1cMeasDone = 0;
    u8 maxNum = updatePatternMaxNum(pL1Intf);
    pL1Intf->maxPttrn = maxNum;
    pL1Intf->rxSfTotPlanned = 0;
    for(u8 k=0; k<8; k++){
        pL1Intf->measPttrn[k].checked = 1;
        pL1Intf->measPttrn[k].sf = L1_INVALID_U8;
        pL1Intf->measPttrn[k].fr = L1_INVALID_U8;
    }
    if(pL1Intf->slowMeas){
        pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].sf = pL1Intf->intfSfRes[0];
        pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].fr = pL1Intf->intfFrRes[0];
        pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].checked = 0;
        pL1Intf->measPatternSchdTot++;
        if(pL1Intf->intfSfRes[1] != L1_INVALID_U8){
            pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].sf = pL1Intf->intfSfRes[1];
            pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].fr = pL1Intf->intfFrRes[0];
            pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].checked = 0;
            pL1Intf->measPatternSchdTot++;
            if(pL1Intf->intfFrRes[1] != L1_INVALID_U8){
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].sf = pL1Intf->intfSfRes[0];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].fr = pL1Intf->intfFrRes[1];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].checked = 0;
                pL1Intf->measPatternSchdTot++;
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].sf = pL1Intf->intfSfRes[1];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].fr = pL1Intf->intfFrRes[1];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].checked = 0;
                pL1Intf->measPatternSchdTot++;
            }
        }else if(pL1Intf->intfFrRes[1] != L1_INVALID_U8){
            pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].sf = pL1Intf->intfSfRes[0];
            pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].fr = pL1Intf->intfFrRes[1];
            pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].checked = 0;
            pL1Intf->measPatternSchdTot++;
        }
    }

    // reset index from maxNum ~ 8, just leave 0~maxNum-1
    for(u8 k = maxNum; k<8; k++){
        pL1Intf->measPttrn[k].sf = L1_INVALID_U8;
        pL1Intf->measPttrn[k].fr = L1_INVALID_U8;
        pL1Intf->measPttrn[k].checked = 1;
    }
    // update pattern number.
    pL1Intf->measPatternSchdTot = pL1Intf->measPatternSchdTot >= maxNum ? maxNum : pL1Intf->measPatternSchdTot;
    // leave 1 chance for fast2slow
    u8 f2sPick = 0;
    if(pL1Intf->measPatternSchdTot < maxNum){
        if((pL1Intf->intfFast2SlowSfRes[0] != L1_INVALID_U8) && (pL1Intf->intfFast2SlowFrRes[0] != L1_INVALID_U8)){
            BOOL keep = TRUE;
            for(u8 k=0; k<pL1Intf->measPatternSchdTot; k++){
                BOOL sfSame = (pL1Intf->measPttrn[k].sf == pL1Intf->intfFast2SlowSfRes[0]);
                BOOL frSame = (pL1Intf->measPttrn[k].fr == pL1Intf->intfFast2SlowFrRes[0]);
                if(sfSame && frSame){
                    keep = FALSE;
                    break;
                }
            }
            if(keep){
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].sf = pL1Intf->intfFast2SlowSfRes[0];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].fr = pL1Intf->intfFast2SlowFrRes[0];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].checked = 0;
                pL1Intf->measPatternSchdTot++;
                f2sPick = 1;
            }
        }
    }
    // leave 1 chance for fast only
    if(pL1Intf->measPatternSchdTot < (maxNum-f2sPick)){
        if((pL1Intf->intfFast2SlowSfRes[1] != L1_INVALID_U8) && (pL1Intf->intfFast2SlowFrRes[1] != L1_INVALID_U8)){
            BOOL keep = TRUE;
            for(u8 k=0; k<pL1Intf->measPatternSchdTot; k++){
                BOOL sfSame = (pL1Intf->measPttrn[k].sf == pL1Intf->intfFast2SlowSfRes[1]);
                BOOL frSame = (pL1Intf->measPttrn[k].fr == pL1Intf->intfFast2SlowFrRes[1]);
                if(sfSame && frSame){
                    keep = FALSE;
                    break;
                }
            }
            if(keep){
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].sf = pL1Intf->intfFast2SlowSfRes[1];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].fr = pL1Intf->intfFast2SlowFrRes[1];
                pL1Intf->measPttrn[pL1Intf->measPatternSchdTot].checked = 0;
                pL1Intf->measPatternSchdTot++;
            }
        }
    }
    pL1Intf->slowMeas = (pL1Intf->measPatternSchdTot > 0);
    plLog(L1_INTF_MEAS_LOG_LVL, "L1 Intf Slow Meas rxActTotPerSupf %u maxPttrn %u currPttrn %u Pattern: (%02u,%02u) (%02u,%02u) (%02u,%02u) (%02u,%02u) | Fast2Slow: (%02u,%02u) (%02u,%02u)", 
              pL1Intf->rxSfTotPlanned, pL1Intf->maxPttrn, pL1Intf->measPatternSchdTot,
              pL1Intf->measPttrn[0].fr, pL1Intf->measPttrn[0].sf,
              pL1Intf->measPttrn[1].fr, pL1Intf->measPttrn[1].sf,
              pL1Intf->measPttrn[2].fr, pL1Intf->measPttrn[2].sf,
              pL1Intf->measPttrn[3].fr, pL1Intf->measPttrn[3].sf,
              pL1Intf->intfFast2SlowFrRes[0], pL1Intf->intfFast2SlowSfRes[0],
              pL1Intf->intfFast2SlowFrRes[1], pL1Intf->intfFast2SlowSfRes[1]
              );
}

void rxSfDecodeStsManTick(psch_ctl_reg_t dec){
    l1c_phyctrl_t* pL1Sts = &l1c_phyctrl;
    if (pL1Sts->phyctrl_mode !=  PHY_CTRL_DL_UL_SYNC)
        return;
    rxSfDecodeStsMan_t* pRx = &g_rxSfDecodeStsMan;
    l1cInftEvntMan_t* pL1Intf = &g_l1cInftEvntMan;
    l1c_t* pL1 = &l1c;

    u8 sfRx = (pL1->subframe + 10 -3)%10;
    u8 frRx =  (sfRx > pL1->subframe) ? ((pL1->frame + 32 - 1) % 32) : pL1->frame;
    if(pRx->rxIntCnt < 320){
        setRxSfDecodeStsMan(pRx, dec, frRx, sfRx);
        rxSfFastMeasScheduler(dec, frRx, sfRx);
    }
    if(pRx->rxIntCnt == 320){
        calcInterfereByRxSfDec(pRx, pL1Intf);
        genMeasPattern(pL1Intf);
        resetRxSfDecodeStsMan(pRx);
        resetSfFastMeasScheduler(pL1Intf);
    }
}

/*
#ifdef COEXIST_OPTI_EN
void updateL1cFrameTick(){
	if(g_l1cTickerConfigTimingAdjust.updateSwitch == 1 && l1c.subframe == 5)
	{
		if(g_l1cTickerConfigTimingAdjust.frame_offset != 0)
		{
			u8 tmpFrame = l1c.frame;
    		l1c.frame = (tmpFrame + g_l1cTickerConfigTimingAdjust.frame_offset + 32) & 0x1f;
    		plLog(INF, "Update frame only once when sync with root,%u+%d->%u,l1c sf:%u",
    		tmpFrame, g_l1cTickerConfigTimingAdjust.frame_offset, l1c.frame, l1c.subframe);
		}
		g_l1cTickerConfigTimingAdjust.updateSwitch = 0;
	}
}
#endif
*/

// API for system tick to schedule
L1cIntfMeasEvnt_e updateL1cMeasInfo(u8 tgtFr, u8 tgtSf, u8 action){
    BOOL hasNwMeas = (action == SF_INTF_MEAS0) || 
                                   (action == SF_INTF_MEAS1) ||
                                   (action == SF_INTF_MEAS2) ||
                                   (action == SF_INTF_MEAS3);
#if defined(ANTI_INTERFERE) && defined(L1C_INTF_MEAS_EN)
    BOOL isMeasAllowed = (hasNwMeas || (action == SF_RX_DATA) || (action == SF_RX_NO_ACTION));
#else
    BOOL isMeasAllowed = FALSE;
#endif
    if(!isMeasAllowed){
        return L1C_INTF_MEAS_NONE;
    }
    l1c_t* pL1 = &l1c;
    l1cInftEvntMan_t* pL1Intf = &g_l1cInftEvntMan;
    L1cIntfMeasEvnt_e ret = L1C_INTF_MEAS_NONE;
    BOOL hasSlowMeas = FALSE;
    u8 l1cMeas = 0;
    for(u8 i = 0; i < pL1Intf->measPatternSchdTot; i++){
        if(!pL1Intf->slowMeas){
            break;
        }else{
            if(pL1Intf->measPttrn[i].checked > 0){
                // currently do nothing.
            }else if((pL1Intf->measPttrn[i].fr == tgtFr) && (pL1Intf->measPttrn[i].sf == tgtSf)){
                pL1Intf->measPttrn[i].checked = L1_INVALID_U8;
                hasSlowMeas = TRUE;
                pL1Intf->measPatternDone++;
                pL1Intf->slowMeas = (pL1Intf->measPatternDone < pL1Intf->measPatternSchdTot);
                break;
            }
        }
    }
    BOOL hasFastMeas = ((pL1Intf->fastMeasSfResMap & (1U << tgtSf)) > 0);
    /*** prioritize nw, fast, slow meas : nw > slow > fast ***/
    if(hasNwMeas){
        if(hasSlowMeas){
            if(hasFastMeas){
                pL1Intf->fastMeasEvntMax++; // due to slow meas opportunity is the same as nw, so fast event could have 1 more chance to meas.
                if(pL1Intf->fastMeasEvntMax > MAX_L1C_INTF_MEAS_NUM){
                    pL1Intf->fastMeasEvntMax = MAX_L1C_INTF_MEAS_NUM;
                }
                pL1Intf->fastMeasSfResMap &= ~(1U << tgtSf);  // cancel this fast meas.
            }else{
                // do nothing for NwMeas + SlowMeas + No Fast
            }
        }else{
            if(hasFastMeas){
                pL1Intf->fastMeasSfResMap &= ~(1U << tgtSf);  // cancel this fast meas.
            }else{
               // do nothing for NwMeas + No Slow + No Fast
            }
        }
        ret = L1C_INTF_MEAS_NONE;
    }else{
        if(hasSlowMeas){
            if(hasFastMeas){
                pL1Intf->fastMeasSfResMap &= ~(1U << tgtSf);  // cancel fast meas.
            }else{
                // do nothing for No Nw + Slow + No Fast
            }
            l1cMeas = 1;
        }else{
            if(hasFastMeas){
                pL1Intf->fastMeasSfResMap &= ~(1U << tgtSf);  // cancel fast meas.
                if(pL1Intf->fastMeasEvntTot < pL1Intf->fastMeasEvntMax){
                    l1cMeas = 1;
                    pL1Intf->fastMeasEvntTot++;
                }
            }else{
                // do nothing for No Nw + No Slow + No Fast.
            }
        }
    }
    if(hasFastMeas){
        // sync event status, if event set to 1, then done flag to 1. if event is 0, then done flag is 0.
        // so simplified code is just set nContinunContinuEvnt to nContinuRxFrErrDone
        pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrDone_3 = pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrEvnt_3;
        pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrDone_2 = pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrEvnt_2;
        pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrDone_1 = pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrEvnt_1;
    }

    if(l1cMeas){
        if(pL1->bw_index == 2){
            ret = L1C_INTF_MEAS0;
        }else if(pL1->bw_index == 1){
            ret = L1C_INTF_MEAS0 + (pL1Intf->l1cMeasDone & 0b01);  // mod2
        }else{
            ret = L1C_INTF_MEAS0 + (pL1Intf->l1cMeasDone & 0b11); // mod4
        }
    }
    if(hasNwMeas||hasSlowMeas||hasFastMeas){
        plLog(L1_INTF_MEAS_LOG_LVL, "L1cMeasInfoAPI | target (%u, %u), act %u, nwMeas:%u slowMeas:%u fastMeas:%u, PatternTot:%u PatternDone:%u, FastMax:%u FastDone:%u, E3(%u %u) E2(%u %u) E1(%u %u), L1MeasCurr %u ret %u",
            tgtFr, tgtSf, action,
            hasNwMeas, hasSlowMeas, hasFastMeas,
            pL1Intf->measPatternSchdTot, pL1Intf->measPatternDone,
            pL1Intf->fastMeasEvntMax, pL1Intf->fastMeasEvntTot,
            pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrEvnt_3, pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrDone_3,
            pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrEvnt_2, pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrDone_2,
            pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrEvnt_1, pL1Intf->fastMeasSf[tgtSf].nContinuRxFrErrDone_1,
            pL1Intf->l1cMeasDone, ret
        );
    }

    pL1Intf->l1cMeasDone += l1cMeas;
    return ret;
}
void incL1cMeasRxSf(u8 num){
    l1cInftEvntMan_t* pL1Intf = &g_l1cInftEvntMan;
    pL1Intf->rxSfTotPlanned +=num;
}

static inline void resetHqFbRptSum(){
    hqFbRptSum_t* p = &g_hqFbRptSum;
    p->handled_ack = 0;
    p->handled_nack= 0;
    p->handled_dtx = 0;
    p->recordLen = 0;
}


static inline u16 getInitCoeff(u8 snrMcs){
    u16 defaultVal = 80;
    if (snrMcs > 22){
        return g_initSnrMcsRatingCoeff[3];
    }else if(snrMcs > 15){
        return g_initSnrMcsRatingCoeff[2];
    }else if(snrMcs > 7){
        return g_initSnrMcsRatingCoeff[1];
    }else{
        return g_initSnrMcsRatingCoeff[0];
    }
    return defaultVal;
}

static inline void checkSnrMcsRatingCoeff(u8 snrMcsCurr, u8 snrMcsRecord){
    if(snrMcsCurr != snrMcsRecord){
        g_snrMcsEvalCoeff = getInitCoeff(snrMcsCurr);
        g_snrMcsEvalCoeff <<= 8;  // scale to 256
        g_snrMcsEvalCoeff /=100;   // rating scope is 0~100;
    }
}

static inline void updateSnrMcsRatingCoeff(u8 ackN, u8 nackN){
    if(nackN && ackN){
        if(nackN >= ackN)
            g_snrMcsEvalCoeff -= 25;  // approximately reduce 10% trust.
        else
            g_snrMcsEvalCoeff -= 10;  // approximately reduce 4% trust.
    }else if(ackN){
        g_snrMcsEvalCoeff += 15;  // approximately reduce 6% trust.
    }
}

static inline u8 getEvalSnrMcs(u8 snrMcs){
    if (snrMcs!=L1_INVALID_U8){
        return (u8)((((u16)snrMcs) * g_snrMcsEvalCoeff)>>8);
    }
    return snrMcs;
}

void initAdaBlerMcsCtrl(){
    g_adaBlerMcsCtrl.blerCalcTimer = L1_INVALID_S16;
    g_adaBlerMcsCtrl.blerApplyTimer = L1_INVALID_U16;
    g_adaBlerMcsCtrl.currBlerMcs = L1_INVALID_U8;
    g_adaBlerMcsCtrl.currSnrMcs  = L1_INVALID_U8;
    g_adaBlerMcsCtrl.newBlerMcs = FALSE;
    g_adaBlerMcsCtrl.blerMcsUpdate = L1_INVALID_U8;
    g_adaBlerMcsCtrl.currRxTotTb = 0;
    g_adaBlerMcsCtrl.currRxNakTb = 0;
    g_adaBlerMcsCtrl.currRxAckTb = 0;
    g_adaBlerMcsCtrl.adaBlerMcsStat = ADA_BLER_MCS_INIT;
    g_adaBlerMcsCtrl.adaBlerMcsEvnt = ADA_MCS_EVNT_NONE;
}
BOOL adaBlerMcsIncPass(){
    appliedMcsFilter_t* pApplied = &g_appliedMcsFilter;
    adaBlerMcsCtrl_t* pAda = &g_adaBlerMcsCtrl;
    if(pApplied->cnt){
        if(pAda->currSnrMcs != L1_INVALID_U8){
            if((pApplied->avrgMcs+2) >= pAda->currSnrMcs){
                if(pAda->currBlerMcs != L1_INVALID_U8){
                    return ((pApplied->avrgMcs+2) >= pAda->currBlerMcs);
                }else{
                    return TRUE;
                }
            }
        }else if(pAda->currBlerMcs != L1_INVALID_U8){
            return ((pApplied->avrgMcs+2) >= pAda->currBlerMcs);
        }
    }
    return FALSE;
}

// strategy for update bler mcs when there is a conidtion triggered.
static inline void adaBlerMcsUpdateBlerMcs(s8 step){
    adaBlerMcsCtrl_t* pAda = &g_adaBlerMcsCtrl;
    appliedMcsFilter_t* pApplied = &g_appliedMcsFilter;
    u8 MCS_LIMIT = (global_max_mcs >= 27) ? 27 : global_max_mcs; // mcs need to less than 27.
    plLog(INF, "AdaMcs Adjust %d, Avrg %u, (%u, %u)", step, pApplied->avrgMcs, pAda->currBlerMcs, pAda->currSnrMcs);
    if(step > 0){
        if(pAda->currBlerMcs == L1_INVALID_U8){
            if(pAda->currSnrMcs != L1_INVALID_U8){
                if(pAda->currSnrMcs < MCS_LIMIT){
                    // seems no harm to +1
                    pAda->blerMcsUpdate = pAda->currSnrMcs + 1;
                    pAda->newBlerMcs = TRUE;
                }
            }
        }else{
            if(adaBlerMcsIncPass()&&(pAda->currBlerMcs < MCS_LIMIT)){
                // need to check if filtered applied mcs is in a reasonable range.
                pAda->blerMcsUpdate = pAda->currBlerMcs + 1;
                pAda->newBlerMcs = TRUE;
            }
        }
    }else if (step == 0){
        if(pAda->currBlerMcs == L1_INVALID_U8){
            if(pAda->currSnrMcs != L1_INVALID_U8){
                pAda->currBlerMcs = pAda->currSnrMcs;
            }
        }else{
            if(pAda->currSnrMcs != L1_INVALID_U8 && pAda->currSnrMcs > pAda->currBlerMcs){
                pAda->blerMcsUpdate = pAda->currSnrMcs;
                pAda->newBlerMcs = TRUE;            
            }
        }
    }else if (step >= -1){
        if(pAda->currBlerMcs == L1_INVALID_U8){
            if(pAda->currSnrMcs != L1_INVALID_U8){
                if(pAda->currSnrMcs > 0){
                    pAda->blerMcsUpdate = pAda->currSnrMcs - 1;
                    pAda->newBlerMcs = TRUE;
                }
            }
        }else{
            if(pAda->currBlerMcs > 0){
                pAda->blerMcsUpdate = pAda->currBlerMcs - 1;
                pAda->newBlerMcs = TRUE;
            }
        }
    }else{  // fast fall back to snr that close to snr based mcs, exponential speed
        if(pAda->currBlerMcs == L1_INVALID_U8){
            if(pAda->currSnrMcs != L1_INVALID_U8){
                if(pAda->currSnrMcs > 0){
                    pAda->blerMcsUpdate = pAda->currSnrMcs - 1;
                    pAda->newBlerMcs = TRUE;
                }
            }
        }else{
            // here, currSnrMcs do not need to check valid status, because invalid value
            // of currSnrMcs is 255, definitly larger than currBlerMcs
            if(pAda->currBlerMcs > 0 && pAda->currBlerMcs > pAda->currSnrMcs){
                pAda->blerMcsUpdate = (pAda->currBlerMcs + pAda->currSnrMcs) >> 1;
                pAda->newBlerMcs = TRUE;
            }
        }        
    }
}
#if 1
static inline void adaBlerMcsCalcTimerRst(){
    adaBlerMcsCtrl_t* pAda = &g_adaBlerMcsCtrl;
    pAda->blerCalcTimer = 0;
    if(pAda->currBlerMcs != L1_INVALID_U8){
	if(pAda->currSnrMcs != L1_INVALID_U8 && pAda->currBlerMcs >= pAda->currSnrMcs){
           u16 mcs = (((u16)pAda->currBlerMcs)*95 + ((u16)pAda->currSnrMcs)*5)/100;
           pAda->currBlerMcs = (u8)mcs; 
       }else if(pAda->currBlerMcs > 0){
           pAda->currBlerMcs--;
       }else{
           pAda->currBlerMcs = L1_INVALID_U8;
       }
    }
    // pAda->currBlerMcs = L1_INVALID_U8;
    // pAda->currSnrMcs = L1_INVALID_U8;
    pAda->currRxNakTb = 0;
    pAda->currRxTotTb = 0;
    pAda->currRxAckTb = 0;
}
#else
static inline void adaBlerMcsCalcTimerRst(){
    adaBlerMcsCtrl_t* pAda = &g_adaBlerMcsCtrl;
    pAda->blerCalcTimer = 0;
    pAda->currBlerMcs = L1_INVALID_U8;
    pAda->currSnrMcs = L1_INVALID_U8;
    pAda->currRxNakTb = 0;
    pAda->currRxTotTb = 0;
    pAda->currRxAckTb = 0;
}
#endif
static inline void adaBlerMcsApplyTimerRst(){
    adaBlerMcsCtrl_t* pAda = &g_adaBlerMcsCtrl;
    pAda->blerApplyTimer = 0;
    pAda->newBlerMcs = FALSE;
    pAda->blerMcsUpdate = L1_INVALID_U8;
}
static inline void adaBlerMcsStatisticsUpdate(){
    adaBlerMcsCtrl_t* pAda = &g_adaBlerMcsCtrl;
    harqFbStatistics_t* pStstc = &g_adaBlerMcsStstc;
    ValueChangeTracker* tracker;
    PREP_TRACKER_U32(6, tracker);
    BOOL display = tracker->pTracker(tracker, 
                                  _ARG_U32(pAda->currRxAckTb), 
                                  _ARG_U32(pAda->currRxNakTb), 
                                  _ARG_U32(pAda->currRxTotTb),
                                  _ARG_U32(pStstc->rxAckTb),
                                  _ARG_U32(pStstc->rxNakTb),
                                  _ARG_U32(pStstc->rxTotTb));
    if(display){
        plLog(INF, "AdaMcs Ststc(A/N/T): Sum %u, %u, %u, Cur %u, %u, %u",
            pAda->currRxAckTb, pAda->currRxNakTb, pAda->currRxTotTb,
            pStstc->rxAckTb, pStstc->rxNakTb, pStstc->rxTotTb);
    }
    // update tb numbers statistics.
    pAda->currRxAckTb += pStstc->rxAckTb;
    pAda->currRxNakTb += pStstc->rxNakTb;
    // pAda->currRxTotTb += pStstc->rxTotTb;
    pAda->currRxTotTb += (pStstc->rxAckTb + pStstc->rxNakTb);
    // clean after use.
    memset(pStstc, 0, sizeof(harqFbStatistics_t));
}
static inline void appliedMcsFilterRst(){
    memset(&g_appliedMcsFilter, 0, sizeof(appliedMcsFilter_t));
};
#define MAX_ADA_BLER_STR_LEN 20
const char strFuncAdaBlerStmn[8][MAX_ADA_BLER_STR_LEN] = { 
        "INIT", 
        "SNR_MODE", 
        "BLER_CALC", 
        "BLER_APPLY", 
        "END",
        "NaN0",
        "NaN1",
        "NaN2",
};
const char strFuncAdaBlerEvnt[4][MAX_ADA_BLER_STR_LEN] = { 
        "NONE", 
        "NEW_TX", 
        "MCS_APPLY", 
        "RESET", 
};
BOOL adaBlerSchemeNone(adaBlerMcsCtrl_t* pAda){
    BOOL timerRst = FALSE;
    if(pAda->currRxTotTb >= 100){
        adaBlerMcsUpdateBlerMcs(0);
        timerRst = TRUE;
        plLog(INF, "adaBlerSchemeSnr: Tot %u Nack %u Ack %u", pAda->currRxTotTb, pAda->currRxNakTb, pAda->currRxAckTb);
    }
    return timerRst;
}


// up to 2% of  the target bler torlerance
BOOL adaBlerSchemeConservative(adaBlerMcsCtrl_t* pAda){
    BOOL timerRst = FALSE;
    if(pAda->currRxTotTb >= 50){
        if(pAda->currRxNakTb > 1){
            adaBlerMcsUpdateBlerMcs(-1);
            timerRst = TRUE;
        }else if(pAda->currRxNakTb){
            adaBlerMcsUpdateBlerMcs(0);
            timerRst = TRUE;
        }else{
            adaBlerMcsUpdateBlerMcs(1);
            timerRst = TRUE;
        }
    }else{
        if(pAda->currRxTotTb < 20 && pAda->currRxNakTb){
            adaBlerMcsUpdateBlerMcs(-1);
            timerRst = TRUE;
        }else if(pAda->currRxTotTb >= 20 && pAda->currRxNakTb > 1){
            adaBlerMcsUpdateBlerMcs(-1);
            timerRst = TRUE;
        }
    }
    return timerRst;
}

// up to 7% of  the target bler torlerance
BOOL adaBlerSchemeBalanced(adaBlerMcsCtrl_t* pAda){
    BOOL timerRst = FALSE;
    if(pAda->currRxTotTb >= 100){
        if(pAda->currRxNakTb*100 > pAda->currRxTotTb*7){   // 7
            // bler >7% -> fall back mcs
            adaBlerMcsUpdateBlerMcs(-1);
            timerRst = TRUE;
        }else if(pAda->currRxNakTb*100 >= pAda->currRxTotTb*3){  // 3
            // bler >=3% <=7% -> keep mcs
            adaBlerMcsUpdateBlerMcs(0);
            timerRst = TRUE;
        }else{
            // bler < 3% -> increase mcs
            adaBlerMcsUpdateBlerMcs(1);
            timerRst = TRUE;
        }
    }else{
        if(pAda->currRxNakTb > 7){  // 7
            // anytime currRxNakTb>7 when currRxTotTb < 100, fallback
            adaBlerMcsUpdateBlerMcs(-1);
            timerRst = TRUE;
        }else if(pAda->currRxTotTb > 11){  //11
            if(pAda->currRxNakTb*100 > pAda->currRxTotTb*40){ //40
                // bler > 40%  -> fast fall back mcs
                adaBlerMcsUpdateBlerMcs(-2);
                timerRst = TRUE;
            }
        }else if(pAda->currRxTotTb > 5){  //5
            if(pAda->currRxNakTb*100 > pAda->currRxTotTb*60){  //60
                // bler > 60%  -> fast fall back mcs
                adaBlerMcsUpdateBlerMcs(-2);                           
                timerRst = TRUE;
            }
        }
    }
    return timerRst;
}

// up to 13% of  the target bler torlerance
BOOL adaBlerSchemeAggressive(adaBlerMcsCtrl_t* pAda){
    BOOL timerRst = FALSE;
    if(pAda->currRxTotTb >= 100){
        if(pAda->currRxNakTb*100 > pAda->currRxTotTb*13){   // 13
            // bler >13% -> fall back mcs
            adaBlerMcsUpdateBlerMcs(-1);
            timerRst = TRUE;
        }else if(pAda->currRxNakTb*100 >= pAda->currRxTotTb*7){  //7
            // bler >=7% <=13% -> keep mcs
            adaBlerMcsUpdateBlerMcs(0);
            timerRst = TRUE;
        }else{
            // bler < 7% -> increase mcs
            adaBlerMcsUpdateBlerMcs(1);
            timerRst = TRUE;
        }
    }else{
        if(pAda->currRxNakTb > 13){  // 13
            // anytime currRxNakTb>13 when currRxTotTb < 100, fallback
            adaBlerMcsUpdateBlerMcs(-1);
            timerRst = TRUE;
        }else if(pAda->currRxTotTb > 20){  //20
            if(pAda->currRxNakTb*100 > pAda->currRxTotTb*45){ //45
                // bler > 45%  -> fast fall back mcs
                adaBlerMcsUpdateBlerMcs(-2);
                timerRst = TRUE;
            }
        }else if(pAda->currRxTotTb > 10){  //10
            if(pAda->currRxNakTb*100 > pAda->currRxTotTb*70){  //70
                // bler > 70%  -> fast fall back mcs
                adaBlerMcsUpdateBlerMcs(-2);                           
                timerRst = TRUE;
            }
        }
    }
    return timerRst;
}
void adaBlerMcsRxTick(){
    static BOOL s_resetEvnt = FALSE;
    adaBlerMcsCtrl_t* pAda = &g_adaBlerMcsCtrl;
    u8 schemeIdx = g_l1_ada_mcs_api; // use configured value;
    schemeIdx = (schemeIdx >= ADA_SCHEME_MAX)?ADA_SCHEME_CONSERVE : schemeIdx;
    adaBlerScheme_t scheme = g_adaBlerScheme[schemeIdx];
    BOOL timerRst = FALSE;
    if (l1c_phyctrl.phyctrl_mode > PHY_CTRL_DL_SYNC){
        ValueChangeTracker* tracker;
        PREP_TRACKER_U32(5, tracker);
        BOOL display = tracker->pTracker(tracker, 
                                  _ARG_U32(pAda->adaBlerMcsStat), 
                                  _ARG_U32(pAda->adaBlerMcsEvnt), 
                                  _ARG_U32(pAda->currBlerMcs),
                                  _ARG_U32(pAda->currSnrMcs),
                                  _ARG_U32(g_l1_ada_mcs_api));
        BOOL validSts = !((pAda->adaBlerMcsEvnt == ADA_MCS_EVNT_NONE) && (pAda->currBlerMcs == L1_INVALID_U8));
        if(display && validSts){
            plLog(INF, "AdaMcs RxTick: Stmn:%s Evnt:EVNT_%s McsB:%u McsS:%u Rule:%u",
                strFuncAdaBlerStmn[pAda->adaBlerMcsStat & 0x7], 
                strFuncAdaBlerEvnt[pAda->adaBlerMcsEvnt & 0x3], 
                pAda->currBlerMcs, pAda->currSnrMcs, g_l1_ada_mcs_api);
        }
    }
    // check the highest priority event from anywhere.
    if(pAda->adaBlerMcsEvnt == ADA_MCS_EVNT_RESET){
        initAdaBlerMcsCtrl();
        // after init, everything is back to init status
        s_resetEvnt = TRUE;
    }
    switch(pAda->adaBlerMcsStat){
        case ADA_BLER_MCS_INIT:{
            // external reset is triggerred from event, internal reset is triggered from s_resetEvnt
            if(s_resetEvnt){
                pAda->adaBlerMcsStat = ADA_BLER_MCS_SNR_MODE;
                pAda->currSnrMcs = L1_INVALID_U8; 
                s_resetEvnt = FALSE;
            }
        }break;
        case ADA_BLER_MCS_SNR_MODE:{
            if(pAda->adaBlerMcsEvnt == ADA_MCS_EVNT_NEW_TX){
                // prepare everything that is used for bler calculating:
                // tx data is schedule from n-3, event ADA_BLER_MCS_SNR_MODE is triggered, 
                // and after 14ms minimum, first feedback is available.
                // so least 14 sf need to be buffered. which in this period, all ack/nack statistics do not count.
                pAda->blerCalcTimer = -((s16)(L1_TX_SCHED_TIME_BDGT+L1_MIN_RTT+L1_RX_DECOD_TIME_BDGT));
                // currSnrMcs is updated very time from ADA_MCS_EVNT_NEW_TX
                // into next state
                pAda->adaBlerMcsStat = ADA_BLER_MCS_BLER_CALC;
                appliedMcsFilterRst();
            }else if(pAda->adaBlerMcsEvnt > ADA_MCS_EVNT_NONE){
                // wrong event, and reset everything.
                plLog(WARN, "L1cAdaBlerInvldEvnt: %u %u",ADA_BLER_MCS_SNR_MODE, pAda->adaBlerMcsEvnt);
                initAdaBlerMcsCtrl();
                s_resetEvnt = TRUE;
            }
        }break;
        case ADA_BLER_MCS_BLER_CALC:{
            if(pAda->blerCalcTimer != L1_INVALID_S16){
                if(pAda->blerCalcTimer >= 320){
                    adaBlerMcsCalcTimerRst();
                    appliedMcsFilterRst();
                }
                if(pAda->blerCalcTimer >= 0){
                    // update currRxTotTb, currRxNakTb
                    adaBlerMcsStatisticsUpdate();
                    timerRst = scheme(pAda);
                }
                if(!(pAda->newBlerMcs || timerRst)){
                    pAda->blerCalcTimer++;
                }else{
                    if(pAda->newBlerMcs){
                        pAda->adaBlerMcsStat = ADA_BLER_MCS_BLER_APPLY;
                        pAda->blerApplyTimer = 0;
                    }
                    // keep history value of mcs that we could use it asap from tx.
                    // just clean the timer and staticstics
                    pAda->blerCalcTimer = 0;
                    pAda->currRxNakTb = 0;
                    pAda->currRxTotTb = 0;
                    pAda->currRxAckTb = 0;
                }
            }
        }break;
        case ADA_BLER_MCS_BLER_APPLY:{
            if(pAda->blerApplyTimer != L1_INVALID_U16){
                if(pAda->blerApplyTimer >= 320){
                    adaBlerMcsApplyTimerRst();
                    pAda->adaBlerMcsStat = ADA_BLER_MCS_SNR_MODE;  // statistics start with first new tx.
                }else{
                    if(pAda->adaBlerMcsEvnt == ADA_MCS_EVNT_NEW_MCS_APPLY){
                        pAda->currBlerMcs = pAda->blerMcsUpdate; // keep updated bler based mcs
                        adaBlerMcsApplyTimerRst();
                        pAda->adaBlerMcsStat = ADA_BLER_MCS_BLER_CALC;
                        pAda->blerCalcTimer = -((s16)(L1_TX_SCHED_TIME_BDGT+L1_MIN_RTT+L1_RX_DECOD_TIME_BDGT));
                        appliedMcsFilterRst();
                    }else{
                        pAda->blerApplyTimer++;
                    }
                }
            }
        }break;
        default:
            break;
    }
    // clean event anyway.
    pAda->adaBlerMcsEvnt = ADA_MCS_EVNT_NONE;
}

// all these functions will be called from system task
// so in order to us these function efficiently, 
// these functions will be move to tx side and keep them all inline.

void updatedSnrMcs2AdaBlerMcs(u8 mcs){
    // g_adaBlerMcsCtrl.adaBlerMcsEvnt = ADA_MCS_EVNT_NEW_MCS_APPLY;
    g_adaBlerMcsCtrl.currSnrMcs = mcs;
}
// ada bler mcs will be a reference together with SNR based mcs, and hope ada bler mcs will be
// helpful to the last mcs decision.
u8 getAdaBlerMcs(){
    if(g_adaBlerMcsCtrl.newBlerMcs && g_adaBlerMcsCtrl.blerMcsUpdate != L1_INVALID_U8)
        return g_adaBlerMcsCtrl.blerMcsUpdate;
    else if (g_adaBlerMcsCtrl.currBlerMcs != L1_INVALID_U8)
        return g_adaBlerMcsCtrl.currBlerMcs;
    else
        return 0;
}
// update new event from other modules to rxtask.
void postAdaBlerMcsEvnt(AdaBlerMcsEvnt_e e){
    g_adaBlerMcsCtrl.adaBlerMcsEvnt = e;
}

// get updatedBlerMcs status.

BOOL isAdaBlerMcsUpdated(){
    return g_adaBlerMcsCtrl.newBlerMcs;
}

// update final applied mcs with sliding window filter
void updateTxAppliedMcs(u8 appliedMcs){
    appliedMcsFilter_t* f = &g_appliedMcsFilter;
    const u16 c_SLIDE_WIN = 10;
    if(f->cnt < c_SLIDE_WIN) {
        // less then sliding window
        f->win[f->cnt] = appliedMcs;
        f->sum += appliedMcs;
        f->cnt++;
    } else {
        // recent c_SLIDE_WIN samples
        // minus oldest value.
        f->sum -= f->win[f->idx];
        // add new value
        f->sum += appliedMcs;
        // update new value into history buffer.
        f->win[f->idx] = appliedMcs;
        // idx++
        f->idx = (f->idx + 1) % c_SLIDE_WIN;
    }
    // avrg value calc
    if(f->cnt > 0) {
        // rounding: (sum+cnt/2)/cnt
        f->avrgMcs = (f->sum + (f->cnt>>1)) / f->cnt;
    } else {
        // keep the single value.
        f->avrgMcs = appliedMcs; 
    }
    return;
}

  _NO_INSTRUMENT_  
u32 l1drv_read_psch_nodeid(void)
{
#ifndef PC_TEST
    return l1drv_reg_read(RX_FPGA_PHICH_REG);
#else
    return g_test_psch_nodeid;
#endif // PC_TEST
}


u32 l1drv_read_psch_ctrl(void)
{
#ifndef PC_TEST
    return l1drv_reg_read(RX_FPGA_PDSCH_REG);
#else
    return g_test_psch_ctrl;
#endif //PC_TEST
}

#ifdef PC_TEST
  _NO_INSTRUMENT_  
void l1drv_set_psch_ctrl(u32 psch_ctl)
{
     g_test_psch_ctrl = psch_ctl;
}

/*
fpga_api_msg_header_t    ----- api_msg_header_t.length count from next field
psch_data_head_t    ----- offset 0 is after psch_data_head_t.sfn
special_psch_pdu     -----  special_psch_offset is start of special_psch_pdu to offset 0
tb1_pdu                  -----  tb1_offset is start of tb1_pdu to offset 0
tb2_pdu                  -----  tb2_offset is start of tb2_pdu to offset 0
*/
u8 set_mac_pdu = 0;
void stub_rxind_from_fpga()
{
    u8* temp_ptr = OSAL_NULL;
    fpga_api_msg_header_t api_msg_head = { 0 };
    psch_data_head_t psch_data_head = { 0 };
    psch_ctl_reg_t  psch_ctrl = { 0 };
    static u8 flag = 3;


    if (set_mac_pdu == 1)
    {   
        psch_ctrl.tb1_valid = 1;
        psch_ctrl.tb1_crc = 0;
        psch_ctrl.msg_size = 256 ;  //plus mac pdu size.
        psch_ctrl.harqid = INVALID_HARQ_ID;
 
        //data is only txed for 3 times 
        if (flag > 0)
        {
            l1drv_set_psch_ctrl(0);
            flag--;
        }
        api_msg_head.length = psch_ctrl.msg_size - sizeof(fpga_api_msg_header_t);
        api_msg_head.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
        api_msg_head.reserved = 0;

        psch_data_head.fn = ((g_testsfn /10) % 32);
        psch_data_head.sfn = (g_testsfn % 10);
        psch_data_head.sub_msg_type = 0;
        psch_data_head.tb1_len = psch_ctrl.msg_size - sizeof(fpga_api_msg_header_t) - sizeof(psch_data_head_t);
        psch_data_head.tb1_off = PSCH_PAYLOAD_START;
        plLog(INF, "test stub fpga fill rx buffer,g_testsfn:%u",g_testsfn);

        g_ulFpgaRxBaseAddr = (u8*)g_rxBufferAddr64[0];
        pl_memset((u8*)g_ulFpgaRxBaseAddr, 0xcd, 2560);//less than RXFPGA_RX_DMA_BUFF_SIZE

        //point to header
        temp_ptr = (u8*)g_ulFpgaRxBaseAddr;
        //fill api header
        pl_memcpy(temp_ptr, &api_msg_head, sizeof(fpga_api_msg_header_t));

        //call mac api to load mac pdu.
        extern u32 get_nw_ra_state(void);
        u32 nw_stat = get_nw_ra_state();
        //firstly check whether it is in waiting join confirm message ,then call stub 
        //to simulate join_in_nw_cnf message from MAC inside.
        if (nw_stat == NW_W_JOIN_IN_NW_CNF) //NW_W_JOIN_IN_NW_CNF
        {
            psch_data_head.tb1_len = 22;//fill real tb size
            temp_ptr += sizeof(fpga_api_msg_header_t);    //skip api header
            pl_memcpy(temp_ptr, &psch_data_head, sizeof(psch_data_head_t));
            temp_ptr += sizeof(psch_data_head_t); //skip data header

            extern void dumpMsg_RX_NW_JOIN_IN_NW_CONFIRM(u8 * dataEntry);
            dumpMsg_RX_NW_JOIN_IN_NW_CONFIRM(temp_ptr);
            plLog(INF, "test dumpMsg_RX_NW_JOIN_IN_NW_CONFIRM");
            l1drv_set_psch_ctrl(psch_ctrl.psch_ctl);
        }
        //secondly check whether it is in NW_BE_RUNNING ,then call stub 
        //to simulate a data receving from air and disposed in MAC inside.
        else if (nw_stat == NW_BE_RUNNING) //NW_BE_RUNNING
        {
            psch_data_head.tb1_len = 91;//fill real tb size
            temp_ptr += sizeof(fpga_api_msg_header_t);//skip api header
            pl_memcpy(temp_ptr, &psch_data_head, sizeof(psch_data_head_t));
            temp_ptr += sizeof(psch_data_head_t);//skip data header

            extern void dumpMsg_RX_UM_MAC_PDU(u8 * dataEntry);
            dumpMsg_RX_UM_MAC_PDU(temp_ptr);

            set_mac_pdu = 0; //reset the mark 
            plLog(INF, "test dumpMsg_RX_UM_MAC_PDU");
            l1drv_set_psch_ctrl(psch_ctrl.psch_ctl);
        }
        else
        {
            plLog(INF, "status wrong  %u", nw_stat);   // not in correct NW state.
        }
    }    
}
#endif //PC_TEST


static inline u32 harqDbgTagDec(psch_data_head_t* p_header, u8* payload){
    if (p_header == NULL || payload == NULL || p_header->special_psch_len < (32 + 2*64 + 24)){
        return 0;
    }
    u64* pHARQ   = (u64*)(payload+sizeof(u32));
    u8* pCtrlByte = payload+sizeof(u32)+2*sizeof(u64);
    BOOL hasCqiByte = ((*pHARQ) & L1_HARQ_CQI_MSK)>0;
    u8* pTagByte = hasCqiByte ? pCtrlByte + 1 : pCtrlByte;
    u16 tagOffsetBits = (u16)(32 + 2*64 + (hasCqiByte ? 8 : 0));
#if L1_CTPC_EN
    if (l1c_ctpc_payload_has_feedback(p_header, payload, NULL)){
        tagOffsetBits += 32;
        pTagByte += 4;  // skip optional 4-byte TPC feedback
    }
#endif
    if (p_header->special_psch_len < (tagOffsetBits + 24)){
        return 0;
    }
    u32 dbgTag = (0x000000FF & ((u32)(pTagByte[0]))) 
		         | ((0x000000FF & ((u32)(pTagByte[1])))<<8) 
		         | ((0x000000FF & ((u32)(pTagByte[2])))<<16);
    // plLog(INF, "harqDbgTagDec v:%u",dbgTag);
    return dbgTag;
}

static inline void harqDbgTagCheck(psch_data_head_t* p_header, u8* pSpecialPschPayload){
    if(p_header->fn > 2 && p_header->fn < 10){ // 0,1,2 for broadcasting information. do not use any of those for tpc func
        u8 schedRxSubFr = (l1c.subframe + 5) % 10;
        u8 peerIdx = g_rxSourceNode[schedRxSubFr].node_index;
        u32 tag = harqDbgTagDec(p_header, pSpecialPschPayload);
        plLog(INF, "Rx harqDbgTag %d peerIdx %d subFr %d", tag, peerIdx, p_header->fn);
    }
}

#ifndef PC_TEST
/*
    this function switch pingpong buffer and DAC put new rxfpgaRxSegXAddr for next sf
    g_ulFpgaRxBaseAddr is address current rx ind use
*/
u8 g_offset_rxctrl_buf_switch = 0;
u8 l1c_rxctrl_buf_switch(void)
{
    u32 status = 0;
    u8 nextBufIdToFpga = 0;
    u8* offset = &g_offset_rxctrl_buf_switch;
    u8 read_bufferid = 0;

    //check whether has rx data,g_ulFpgaRxBaseAddr will send to dmac and get new sdr for the lrc read buffer
    if ((g_pschCtl.special_psch_valid && (g_pschCtl.special_psch_crc == 0))
        || (g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc == 0))
        || (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc == 0)))//current tti has rx data, need allocate new buffer for next rx, this buffer will be released by DMAC
    {
        read_bufferid = ((g_subframe + *offset) & 0x3);//READ the adr config in currBuffId-2
        //send old address to dmac,and read buffer should update

        g_ulFpgaRxBaseAddr = (u8*)g_rxBufferAddr64[read_bufferid];
        // hal_DCacheInvalidateRange(g_ulFpgaRxBaseAddr, g_pschCtl.msg_size);
        if(g_ulFpgaRxBaseAddr){
            hal_DCacheInvalidateRange(g_ulFpgaRxBaseAddr, MAX_RX_FPGA_WRITE_BYTES);
        }
        plLog(TRC, "sf:%u, ctrl:0x%x, read_bufferid:%u, g_ulFpgaRxBaseAddr:%x, adrjustwritetofpga:%x \r\n ",
                g_subframe, g_pschCtl.psch_ctl, read_bufferid, g_ulFpgaRxBaseAddr, l1drv_private.rxForfpgaWriteAddr);
        plLog(TRC,"g_rxBufferAddr64:[0]:%p, [1]:%p, [2]:%p, [3]:%p \n",
                g_rxBufferAddr64[0], g_rxBufferAddr64[1], g_rxBufferAddr64[2], g_rxBufferAddr64[3]);

        /*get new adress to fpga*/
        status = osalBlockGetAlign(&pduRxPool, (void **)&g_rxBufferAddr64[read_bufferid]);
        if (status != TX_SUCCESS)
        {    //err handle
            plLog(ERR, "addr alloc error :%u \n", status);
            g_rxBufferAddr64[read_bufferid] = g_rxBufferAddrReserve;
            //return;
        }
        //plLog(TRC, "newBuff sfn:%u.%u, bufferId:%d, addr:0x%x \n", l1c.frame, l1c.subframe, read_bufferid,g_rxBufferAddr64[read_bufferid]);
    }
    else //if current tti no rx data, use same Rx buffer for next tti no need to alloc new
    {
        //rxForfpgaWriteAddr no need new allocate, keep use last buffer give to FPGA
        g_ulFpgaRxBaseAddr = TX_NULL;
    }
    //sfn 0-9 + pingpong offset(0 /10), that is 0-20 mapping to buffer 0/1/2/3
    nextBufIdToFpga = ((g_subframe + *offset) & 0x3);
    //UPDATE OFFSET ON SF9,FOR NEXT TTI
    *offset = ((g_subframe == 9) ? ((0 == *offset) ? 10:0) : *offset);
    //update rxForfpgaWriteAddr to new allocate / last unoccupied buffer
    l1drv_private.rxForfpgaWriteAddr = g_rxBufferAddr64[nextBufIdToFpga];
    
    plLog(TRC, "newBuff:sfn:%u.%u,bufId:%d,adr:%x,nBufId:%d,fpgaAd:%x,ulAd:%x \n", 
               l1c.frame, l1c.subframe, read_bufferid, g_rxBufferAddr64[read_bufferid], nextBufIdToFpga, l1drv_private.rxForfpgaWriteAddr, g_ulFpgaRxBaseAddr);
    return ((g_ulFpgaRxBaseAddr == (u8*)g_rxBufferAddrReserve)? 0 : 1);
}
#endif // !PC_TEST


//should check the harq process is valid(0~62) and in use outside
BOOL updateHarqInfoByFeedBack(Harq_tx_info* harq_info, u8 acknack, u8 idx)
{
    BOOL needretx = TX_FALSE;
    u16 currentXsfn = (((l1c.superframe & 0x7) << 5) + l1c.frame) * 10 + l1c.subframe;
    u16 rttTimer = 0;
    hqFbRptSum_t* pSum = &g_hqFbRptSum;
    u8 tx_num_before = harq_info->tx_num;
    u8 rv_before = harq_info->rv_index;
    u8 next_op_before = harq_info->next_operation;
    rttTimer = ((currentXsfn >= harq_info->lastTxXfn) ? 
                        (currentXsfn - harq_info->lastTxXfn) :
                        (MAX_XFN_COUNT_FOR_HARQ + currentXsfn - harq_info->lastTxXfn));
    BOOL sanity = ((rttTimer > MIN_RTT_TIMER) && (idx <= (MAX_HARQ_PROC_NUM-2)));
    if(!sanity){
        if((acknack == ACK) || (acknack == NACK_SOFTBIT_SAVE) ||(acknack == NACK_NO_SOFTBIT_SAVE)){
            plLog(WARN, "HARQ Timeline Corruption Detected,proc-Idx %u curr-RTT %u rv-Idx %u tx-Num %u", 
                       idx, rttTimer, harq_info->rv_index, harq_info->tx_num);
        }
        return needretx;
    }

    switch (acknack)
    {
        case ACK: //ack, release harq process
            releaseHarqProcess(harq_info);
            pSum->handled_ack++;
            break;
            
        case NACK_SOFTBIT_SAVE: //nack, update rv,
            if (harq_info->tx_num >= l1c.max_harq_tx)
            {
                //if re tx time rach max,release harq process
                releaseHarqProcess(harq_info);
                pSum->handled_nack++;
                pSum->idxRecord[pSum->recordLen] = idx;
                pSum->rvTxRecord[pSum->recordLen++] = (harq_info->rv_index & 0x0F) | (harq_info->tx_num << 4);
#if DISABLE_PTINT_HQ_FB_SUM
                plLog(DBG, "releaseHarqProcess rv index:%u txnum:%u\r\n", harq_info->rv_index, harq_info->tx_num);
#endif
            }
            else
            {   
                if (harq_info->next_operation == WAIT_FEEDBACK)//last retx has sendout, update rx
                {
                    harq_info->rv_index = ((harq_info->rv_index+1) & 0x03);
                    harq_info->next_operation = WAIT_RETX;
                    pSum->handled_nack++;
                    pSum->idxRecord[pSum->recordLen] = idx;
                    pSum->rvTxRecord[pSum->recordLen++] = (harq_info->rv_index & 0x0F) | (harq_info->tx_num << 4);
                }//else last retx has not sendout, use last rv
#if DISABLE_PTINT_HQ_FB_SUM
                plLog(DBG, "FeedBack NACK_SOFTBIT_SAVE rv:%u\r\n", harq_info->rv_index);
#endif
                needretx = TX_TRUE;
            }
            break;
            
        case NACK_NO_SOFTBIT_SAVE: // no fb, use rv 0 
            if (harq_info->tx_num >= l1c.max_harq_tx)
            {
                //if re tx time rach max,release harq process
                releaseHarqProcess(harq_info);
                pSum->handled_nack++;
                pSum->idxRecord[pSum->recordLen] = idx;
                pSum->rvTxRecord[pSum->recordLen++] = (harq_info->rv_index & 0x0F) | (harq_info->tx_num << 4);
#if DISABLE_PTINT_HQ_FB_SUM
                plLog(DBG, "releaseHarqProcess rv index:%u txnum:%u\r\n", harq_info->rv_index, harq_info->tx_num);
#endif
            }
            else
            {
                if (harq_info->next_operation == WAIT_FEEDBACK)//last retx has sendout, update rx
                {
                    // rv 0 softbit is mandatory, so when rv 0 lost, still send 0, else send next rv*/
                    harq_info->rv_index = (harq_info->rv_index == 0) ? 0 : ((harq_info->rv_index+1) & 0x03);             
                    harq_info->next_operation = WAIT_RETX;
                    pSum->handled_nack++;
                    pSum->idxRecord[pSum->recordLen] = idx;
                    pSum->rvTxRecord[pSum->recordLen++] = (harq_info->rv_index & 0x0F) | (harq_info->tx_num << 4);
                }//else last retx has not sendout, use last rv
#if DISABLE_PTINT_HQ_FB_SUM
                plLog(DBG, "FeedBack NACK_NO_SOFTBIT_SAVE rv:%u\r\n", harq_info->rv_index);
#endif
                needretx = TX_TRUE;
            }
            break;
            
        case DTX: //dtx or no buffer to allocate in dsp,  do as nack softbit not saved for harq proc inuse and last >minrtttime
            {
                if (harq_info->tx_num >= l1c.max_harq_tx)
                {
                    //if re tx time rach max,release harq process, recollect harq id and harq mem
                    releaseHarqProcess(harq_info);
                    pSum->handled_dtx++;
                    pSum->idxRecord[pSum->recordLen] = idx;
                    pSum->rvTxRecord[pSum->recordLen++] = (harq_info->rv_index & 0x0F) | (harq_info->tx_num << 4);
#if DISABLE_PTINT_HQ_FB_SUM
                    plLog(DBG, "releaseHarqProcess rv index:%u txnum:%u\r\n", harq_info->rv_index, harq_info->tx_num);
#endif
                }else{
                    if (harq_info->next_operation == WAIT_FEEDBACK)//last retx has sendout, update rx
                    {
                        // rv 0 softbit is mandatory, so when rv 0 lost, still send 0, else send next rv
                        // harq_info->rv_index = (harq_info->rv_index == 0) ? 0 : ((harq_info->rv_index+1) & 0x03);           
                        harq_info->rv_index = (harq_info->rv_index == 0) ? 0 : ((harq_info->rv_index) & 0x03);           
                        harq_info->next_operation = WAIT_RETX;
                        needretx = TX_TRUE;
                        pSum->handled_dtx++;
                        pSum->idxRecord[pSum->recordLen] = idx;
                        pSum->rvTxRecord[pSum->recordLen++] = (harq_info->rv_index & 0x0F) | (harq_info->tx_num << 4);
                    }//else last retx has not sendout, use last rv
#if DISABLE_PTINT_HQ_FB_SUM
                    plLog(DBG, "FeedBack DTX rv:%u,xfn:%u,%u\r\n", harq_info->rv_index, currentXsfn, harq_info->lastTxXfn);
#endif
                }
            }
            break;
        default: //err
            plLog(ERR, "acknack:%u\r\n",acknack);
            break;
    }    
    plLog(DBG, "HARQ_FB_DECISION harqId:%u acknack:%u tx_num:%u rv:%u nextOp:%u tx_num_after:%u rv_after:%u nextOp_after:%u needRetx:%u",
        idx, acknack, tx_num_before, rv_before, next_op_before,
        harq_info->tx_num, harq_info->rv_index,
        harq_info->next_operation, needretx);
    return needretx;
}

static inline u8 decimalToBCD(u8 decimal){
    if(decimal>99) return 0xFF;
    u8 tens = decimal/10;
    u8 units = decimal - tens*10;
    return ((tens<<4) | units);
}

void printLength1(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx",idx[0]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx",res[0]);
}
void printLength2(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx 0x%016llx",
        idx[0],idx[1]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx 0x%016llx",
        res[0],res[1]);
}
void printLength3(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx 0x%016llx 0x%016llx",
        idx[0],idx[1],idx[2]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx 0x%016llx 0x%016llx",
        res[0],res[1],res[2]);
}
void printLength4(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        idx[0],idx[1],idx[2],idx[3]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        res[0],res[1],res[2],res[3]);
}
void printLength5(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        idx[0],idx[1],idx[2],idx[3],idx[4]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        res[0],res[1],res[2],res[3],res[4]);
}
void printLength6(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        idx[0],idx[1],idx[2],idx[3],idx[4],idx[5]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        res[0],res[1],res[2],res[3],res[4],res[5]);
}
void printLength7(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        idx[0],idx[1],idx[2],idx[3],idx[4],idx[5], idx[6]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        res[0],res[1],res[2],res[3],res[4],res[5],res[6]);
}
void printLength8(u64* idx, u64* res){
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB w/i BCD enc)    0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        idx[0],idx[1],idx[2],idx[3],idx[4],idx[5], idx[6], idx[7]);
    plLog(HQ_FB_RPT_SUM_DBG_LVL, "HqFbHandleIdx(MSB 8bits rv|tx enc) 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx 0x%016llx",
        res[0],res[1],res[2],res[3],res[4],res[5],res[6],res[7]);
}
// handle var-print
static PrintFuncVlen_t g_printFuncsVlen[9] = {
    NULL,
    printLength1,
    printLength2,
    printLength3,
    printLength4,
    printLength5,
    printLength6,
    printLength7,
    printLength8
};

// pack from i*8-th to i*8+7-th element in r->idxRecord[] and r->rvTxRecord[] into idx[i] and res[i]
// idxRecord need to bcd encoded.
static inline void packResHqFbRptSum64(u64* idx, u64* res, u8 i, hqFbRptSum_t* r){
    u8 startIdx = i*8;
    u8 shift = 64-8; // L-shift to the highest byte first
    // MSB-packed
    for(u8 k=startIdx; k<(startIdx+8); k++, shift -= 8){
        u64 tmp = (u64)decimalToBCD(r->idxRecord[k]);
        idx[i] |= tmp<<shift;
        tmp = (u64)(r->rvTxRecord[k]);
        res[i] |= tmp<<shift;
    }
}
// pack last num elements in r->idxRecord[] and r->rvTxRecord[] into *idx and *res
// idxRecord need to bcd encoded.
static inline void packResHqFbRptSumResidue(u64* idx, u64* res, u8 num, hqFbRptSum_t* r){
    u8 startIdx = r->recordLen-num;
    u8 shift = 64-8; // L-shift to the highest byte first
    // MSB-packed
    for(u8 k=startIdx; k<r->recordLen; k++, shift -= 8){
        u64 tmp = (u64)decimalToBCD(r->idxRecord[k]);
        (*idx) |= tmp<<shift;
        tmp = (u64)(r->rvTxRecord[k]);
        (*res) |= tmp<<shift;
    }
}
void printHqFbRptSum(){
    hqFbRptSum_t* r = &g_hqFbRptSum;
    PrintFuncVlen_t* pF = g_printFuncsVlen;
    u8 i = 0;
    if (r->recordLen == 0){
        return;
    }else{
        u64 idx[8] = {0};
        u64 res[8] = {0};
        u8 fullBlocks = r->recordLen >> 3;
        u8 remainder = r->recordLen & 0x07;
	 // pack first n-1 u64
	 for(i = 0; i < fullBlocks; i++){
            packResHqFbRptSum64(idx, res, i, r);
        }
        if(remainder){
            packResHqFbRptSumResidue(
                &idx[fullBlocks], 
                &res[fullBlocks], 
                remainder,
                r);
        }
        pF[(r->recordLen+7) >> 3](idx, res);
    }
}

u8 updateHarqTableByFeedBack(u8 index, u64* harqMask) //index is nodeid-1
{
    u8 harqfb = 0;
    u8 reTxPduNum = 0;
    Harq_tx_info* harq_info = TX_NULL;
    u8 maxHarqIdValid = MAX_HARQ_PROC_NUM-2;
    u8 halfRng = maxHarqIdValid >> 1; // half=31 for 62 maxHarqIdValid
    u8 isExt = 0;
    u8 rshPos = 0;
    u64 bitmapTxLocked = 0;

    harqFbStatistics_t* pStatistic = &g_adaBlerMcsStstc;
    
    for (u8 i = 0; i <= l1c.max_valid_harq_id; i++) // harq id 63(for two 64-bit word,  31 for one 64-bit word) is for no need harq
    {
        harq_info = &g_harqinfo[index].harq_tx_info[i];
        if (harq_info->inUse)
        {
#if 1  // when max harq proc is 64
            isExt = (i >= halfRng) ? 1:0;
#endif
            rshPos = i - isExt * halfRng;
            harqfb = (harqMask[isExt] >>(rshPos<<1)) & 0x03;
            plLog(DBG, "HARQ_FB_APPLY nodeIdx:%u harqId:%u fbVal:%u fbWord:%llx tx_num:%u rv:%u nextOp:%u txLocked:%u retxBefore:%u",
                index, i, harqfb, harqMask[isExt], harq_info->tx_num,
                harq_info->rv_index, harq_info->next_operation,
                harq_info->txLocked, reTxPduNum);
#if DISABLE_PTINT_HQ_FB_SUM
            plLog(DBG, "inuse harqid:%u nextopt:%u, feedback %x for node:%u+1\r\n",
                i,harq_info->next_operation,harqfb, index);
#endif
            if(harq_info->tx_num == 1){
                // counting new tx number from fb
                pStatistic->rxTotTb++;
                if(harqfb == ACK){
                    pStatistic->rxAckTb++;
                }else if(harqfb != DTX){
                    pStatistic->rxNakTb++;
                }
            }
            if(!harq_info->txLocked){ // if this harq proc is locked by tx task, then, this result will not be handled.
                reTxPduNum += updateHarqInfoByFeedBack(harq_info, harqfb, i);
            }else{
                bitmapTxLocked |= (0x1ULL)<<i;
            }
        }
    }
    printHqFbRptSum();
    if(bitmapTxLocked){
        plLog(DBG, "HARQ Locked Id is hit: 0x%016llX", bitmapTxLocked);
    }
    return reTxPduNum;
}

/* SPECIAL PSCH decode by L1C no need send to RX, harq feedback update to TX MAC shared buffer*/
void decode_feedback_and_update_harq_process(u8* pPayloadSpecialPsch)
{ 
    u32 nodebitmap = 0;
    memcpy(&nodebitmap, pPayloadSpecialPsch, sizeof(u32));
    u8* ptmp = pPayloadSpecialPsch + sizeof(u32);//move to 1st ue with harq Feedback
    u64 ptmptable[2] = {0};
    //u8 hasCqi = FALSE;
    //u8 ensbleCQI = (0 != (nodebitmap & 0x80000000));
    L1C_NW_RETX_PDU_DEMAND_MSG_S *reTxByteDemand = TX_NULL; 
    u8 retxPduNum = 0;
    
    if(TX_SUCCESS != osalBlockGetApi((void**)&reTxByteDemand, MSG_BLOCK, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S), 0, __func__, __LINE__))
    {
        return;
    }
    pl_memset(reTxByteDemand, 0, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S));

    //fb source is data target
    u8 fbSourceNodeIndex = g_rxSourceNode[(l1c.subframe + 5) % 10].node_index;
    //less than self_nodeid mask at (l1c.node_id-1), elsemask at (l1c.node_id-2)
    // Explain:
    // src node --> dst node.  use 31 bits to encode peer id, not 32. 
    // for example: if source node id(aka. fbSourceNodeIndex) is 10.  dst node id (aka. l1c.node_id) is 9 or 11
    // if dst node id is 9, then we need to find bit(9-1) = bit(8)
    // if dst node id is 11, then we need to find bit((11-1)[start from 0] -1[source id 10 is digged-off from all bitmap]) = bit(9)
    u8 index = (fbSourceNodeIndex > (l1c.node_id -1)) ? (l1c.node_id - 1):(l1c.node_id - 2);
    
    // with CQI, 1bit for CQI,62 bit for CRC,1bit reserve
    if ((nodebitmap & (1 << index)) != 0) //get feedback for local node
    {
        u8 numFbTot = popcountU32(nodebitmap);
        u32 mskFb = (index == 0) ? 0 : ((0x00000001 << index) - 1);
        u8 numFbOff = popcountU32(nodebitmap &  mskFb);
        // 2 64-bit words for 1 node feedback information.
        memcpy((void*)ptmptable, ptmp + numFbOff*sizeof(u64)*2, sizeof(u64)*2);
        plLog(DBG, "HARQ_FB_DECODE nodeBitmap:0x%x fbSourceNode:%u localNode:%u localBitIdx:%u hit:%u numFbTot:%u numFbOff:%u fb0:%llx fb1:%llx",
            nodebitmap, fbSourceNodeIndex, l1c.node_id, index, 1,
            numFbTot, numFbOff, ptmptable[0], ptmptable[1]);

        if(numFbTot > 1){
            plLog(DBG, "MultiFbHit nodemap %x ptmpadr %x numFbTot %u numFbOff %u tmpharqtable:0x%llx 0x%llx",
                   nodebitmap,ptmp,numFbTot, numFbOff, ptmptable[0], ptmptable[1]);
        }

        //handle harq feedback and update harq shared buffer
        retxPduNum = updateHarqTableByFeedBack(fbSourceNodeIndex, ptmptable);
        if (retxPduNum > 0)  //calc the payload harq retx pdu needed and NW
        {                
            reTxByteDemand->byteReqPtr[reTxByteDemand->nodeNum].target_node_id = fbSourceNodeIndex + 1;
            reTxByteDemand->byteReqPtr[reTxByteDemand->nodeNum].pduNum = retxPduNum;
            reTxByteDemand->nodeNum++;
        }//else no retx to target node i+1
    }
    else
    {
        plLog(DBG, "HARQ_FB_DECODE nodeBitmap:0x%x fbSourceNode:%u localNode:%u localBitIdx:%u hit:%u numFbTot:%u numFbOff:%u fb0:%llx fb1:%llx",
            nodebitmap, fbSourceNodeIndex, l1c.node_id, index, 0,
            popcountU32(nodebitmap), 0, ptmptable[0], ptmptable[1]);
        plLog(DBG, "FbBitMapNotHit bitmap:%x,index:%u", nodebitmap,index);
    }
    // todo decode CQI

    if (reTxByteDemand->nodeNum > 0)  // Indicate NW to request TX occation
    {
        ps_SendMsg(L1C_TASK_ID, L1C_NW_RETX_PDU_DEMAND, NW_TASK_ID, (u32 *)reTxByteDemand, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S));
        plLog(DBG, "send retx pdu demand for nack:%u,pdunum:%u,node:%u",reTxByteDemand->nodeNum,
            reTxByteDemand->byteReqPtr[0].pduNum,
            reTxByteDemand->byteReqPtr[0].target_node_id);
    }
    else
    {
        osalBlockPutApi(reTxByteDemand, __func__, __LINE__);
        //plLog(DBG, "decode_and_update_harq_feedback");
    }
    return;
}

/* if harq feedback tb is crc wrong, we treat it as dtx*/
void update_harq_process_dtx()
{ 
    L1C_NW_RETX_PDU_DEMAND_MSG_S *reTxByteDemand = TX_NULL; 
    u8 retxPduNum = 0;
    
    if(TX_SUCCESS != osalBlockGetApi((void**)&reTxByteDemand, MSG_BLOCK, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S), 0, __func__, __LINE__))
    {
        return;
    }
    pl_memset(reTxByteDemand, 0, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S));

    //fb source is data target
    u8 fbSourceNodeIndex = g_rxSourceNode[(l1c.subframe + 5) % 10].node_index;
    u64 ptmptable[] = {0x3FFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF};
    plLog(WARN, "HARQ_FB_DTX_PATH fbSourceNode:%u sfn:%u.%u special_valid:%u special_crc:%u",
        fbSourceNodeIndex, l1c.frame, l1c.subframe,
        g_pschCtl.special_psch_valid, g_pschCtl.special_psch_crc);

    //handle harq feedback and update harq shared buffer
    retxPduNum = updateHarqTableByFeedBack(fbSourceNodeIndex, ptmptable);
    if (retxPduNum > 0)  //calc the payload harq retx pdu needed and NW
    {                
            reTxByteDemand->byteReqPtr[reTxByteDemand->nodeNum].target_node_id = fbSourceNodeIndex + 1;
            reTxByteDemand->byteReqPtr[reTxByteDemand->nodeNum].pduNum = retxPduNum;
            reTxByteDemand->nodeNum++;
    }

    if (reTxByteDemand->nodeNum > 0)  // Indicate NW to request TX occation
    {
        ps_SendMsg(L1C_TASK_ID, L1C_NW_RETX_PDU_DEMAND, NW_TASK_ID, (u32 *)reTxByteDemand, sizeof(L1C_NW_RETX_PDU_DEMAND_MSG_S));
        plLog(DBG, "send retx pdu demand for nack:%u,pdunum:%u,node:%u",reTxByteDemand->nodeNum,
            reTxByteDemand->byteReqPtr[0].pduNum,
            reTxByteDemand->byteReqPtr[0].target_node_id);
    }
    else
    {
        osalBlockPutApi(reTxByteDemand, __func__, __LINE__);
        //plLog(DBG, "decode_and_update_harq_feedback");
    }
    return;
}

//handle harq feedback of local node TXed PDU
void l1c_rxctrl_specialpsch_hdl(psch_data_head_t* p_header, u8* p_payload)
{
    if ((g_pschCtl.special_psch_valid) && (g_pschCtl.special_psch_crc == 0))
    {
        if (p_header->special_psch_len != 0)
        {
            /* check offset value valid*/
            if (p_header->special_psch_offset < PSCH_PAYLOAD_START)
            {
                plLog(ERR, "special_psch_offset %d less than PAYLOAD_START, set to %d",
                    p_header->special_psch_offset, PSCH_PAYLOAD_START);
                p_header->special_psch_offset = PSCH_PAYLOAD_START;
            }
            u8* pSpecialPschPayload = p_payload +  p_header->special_psch_offset - PSCH_PAYLOAD_START;
            u64 fbDbg[4];
            u32 nodeBitmap = 0;
            memcpy(&nodeBitmap, pSpecialPschPayload, sizeof(u32));
            memcpy(fbDbg, pSpecialPschPayload + sizeof(u32), sizeof(fbDbg));
            /* SPECIAL PSCH decode by L1C no need send to RX, harq feedback update to TX MAC shared buffer*/
            plLog(DBG, "SpecialDbg: sfn%u.%u subMsgT %u | special:%u.%u | tb1:%u.%u | tb2:%u.%u | payload addr 0x%08x node-bitmap 0x%08x | fb-dbg %llx,%llx,%llx,%llx",
                p_header->sfn, p_header->fn, p_header->sub_msg_type, 
                p_header->special_psch_offset, p_header->special_psch_len, 
                p_header->tb1_off, p_header->tb1_len, 
                p_header->tb2_off, p_header->tb2_len,
                p_payload, nodeBitmap, fbDbg[0],fbDbg[1],fbDbg[2],fbDbg[3]);
            plLog(DBG, "HARQ_FB_RX_SPECIAL sfn:%u.%u offset:%u len:%u special_crc:%u nodeBitmap:0x%x fb0:%llx fb1:%llx",
                p_header->sfn, p_header->fn, p_header->special_psch_offset,
                p_header->special_psch_len, g_pschCtl.special_psch_crc,
                nodeBitmap, fbDbg[0], fbDbg[1]);
            
            decode_feedback_and_update_harq_process(pSpecialPschPayload);
#if L1_CTPC_EN
            // coordinate DSP with tx pwr ctrl config TLV which will be sent.
            closeLoopTpcListening(p_header, pSpecialPschPayload);
#endif
#if HARQ_FB_DBG_TAG
            harqDbgTagCheck(p_header, pSpecialPschPayload);
#endif
        }
        else
        {
            plLog(ERR, " p_header->special_psch_len is 0, when CRC valid");
        }
    }
    return;
}

extern u16 get_l1c_sfn();
/*This function handles UE_RX.indication from FPGA*/
u8 l1c_rxctrl_rxind_fpga_hdl(psch_data_head_t* p_header, u8* p_payload)
{
    u8 rx_flag = 0;
    u8* p_dst;
    u16 offset;
    int status = 0;
    L1C_RX_SF_RX_IND_MSG_S *msgPtr = TX_NULL;

    if(TX_SUCCESS != osalBlockGetApi((void**)&msgPtr, MSG_BLOCK, sizeof(L1C_RX_SF_RX_IND_MSG_S), 0, __func__, __LINE__))    
    {
        plLog(ERR,"To get L1C_RX_SF_RX_IND_MSG_S msg is error! \n");
        return 0;
    }
    pl_memset(msgPtr, 0, sizeof(L1C_RX_SF_RX_IND_MSG_S));
    /* msgPtr alloced!!!! make sure to dealloc or send out before return!!!!!!!!!!!!!!!!!!!*/

    msgPtr->frame = (p_header->fn == 0)? get_l1c_sfn() : (u8)p_header->sfn;
    msgPtr->subframe = p_header->fn;

    if ((g_pschCtl.tb1_valid) && (g_pschCtl.tb1_crc == 0))
    {
        if (p_header->tb1_len != 0)
        {
                if (p_header->tb1_off < PSCH_PAYLOAD_START)
                {
                    plLog(ERR, "tb1_off %d less than PAYLOAD_START, set to %d", p_header->tb1_off, PSCH_PAYLOAD_START);
                    p_header->tb1_off = PSCH_PAYLOAD_START;
                }
                offset = p_header->tb1_off - PSCH_PAYLOAD_START;
                p_dst = p_payload + offset;
                /* prepare message to be sent */
                msgPtr->lengthTB1 = p_header->tb1_len;
                msgPtr->discardTB1 = g_pschCtl.tb1_discard;
                msgPtr->pPayloadTB1 = (u32*)p_dst;
                msgPtr->tb_num++;
                rx_flag = 1;
        }
        else
        {
            plLog(INF, " p_header->tb1_len is 0");
        }
    }

    if ((g_pschCtl.tb2_valid) && (g_pschCtl.tb2_crc == 0))
    {
        /* both TB1 and TB2 need to be transfer */
        if (p_header->tb2_len != 0)
        {
            if (p_header->tb2_off < PSCH_PAYLOAD_START)
            {
                plLog(WARN, "tb2_off %d less than PAYLOAD_START, set to %d", p_header->tb2_off, PSCH_PAYLOAD_START);
                p_header->tb2_off = PSCH_PAYLOAD_START;
            }
            offset = p_header->tb2_off - PSCH_PAYLOAD_START;
            p_dst = p_payload + offset;
            /* prepare message to be sent */
            msgPtr->lengthTB2= p_header->tb2_len;
            msgPtr->discardTB2 = g_pschCtl.tb2_discard;
            msgPtr->pPayloadTB2 = (u32*)p_dst;
            msgPtr->tb_num++;
            rx_flag = 1;
        }
        else
        {
            plLog(INF, " p_header->tb2_len is 0");
        }
    }

    if (rx_flag == 1)
    {
        u8 index = g_rxSourceNode[(l1c.subframe+5)%10].node_index;
#if L1_CTPC_EN
        checkAndSetTpcPeerMan(index);
#endif

#if L1_OTPC_EN
        checkAndSetTpcLocalMan(index);
#endif
        g_pdu_recv_stat_table[index].totalRxByte += (msgPtr->lengthTB1 + msgPtr->lengthTB2);

        gulL1cRcvPduToMacBytes += (msgPtr->lengthTB1 + msgPtr->lengthTB2);
        
        if (g_ulFpgaRxBaseAddr == (u8*)g_rxBufferAddrReserve)
        {
            msgPtr->dmac_l1c_buffer_p = TX_NULL;
            plLog(WARN, "send L1C_RX_SF_RX_IND without buffer to free");
        }
        else
        {
            msgPtr->dmac_l1c_buffer_p = g_ulFpgaRxBaseAddr;
        }
        status = ps_SendMsg(L1CRX_TASK_ID, L1C_RX_SF_RX_IND, MAC_RX_TASK_ID, (u32*)msgPtr, sizeof(L1C_RX_SF_RX_IND_MSG_S));
        if (status != TX_SUCCESS)
        {
            plLog(ERR, "send L1C_RX_SF_RX_IND fail,%x", g_ulFpgaRxBaseAddr);
            if (g_ulFpgaRxBaseAddr != TX_NULL)
            {
                if(msgPtr->dmac_l1c_buffer_p != TX_NULL)
                {
				    osalBlockPutAlign(g_ulFpgaRxBaseAddr);
                }
                 g_ulFpgaRxBaseAddr = TX_NULL;
            }
            return 0;
        }
        return 1;
    }
    else
    {
        //dealloc if no need send to RX
        plLog(WARN, "no R1/R2 pdu");
        osalBlockPutApi((void*)msgPtr, __func__, __LINE__);
    }
    return 0;
}


int l1c_rxctrl_fpga_dma_start(void)
{
    u32 ulFpgaDataSize = 0;
    u8* msg_data = TX_NULL;
    u8 preschSf = (l1c.subframe + 5) % 10;

    ulFpgaDataSize = g_pschCtl.msg_size;
    u8 harqId = g_pschCtl.harqid;
    u16 harqIdExt = g_pschCtl.harqIdExt;
    harqId |= (((u8)harqIdExt) << 5);
    
    plLog(TRC, "rx fpga msg_size:%u harqid:%u,%x,node:%u+1(pre sf:%u),isdata:%u,isretx:%u", 
        ulFpgaDataSize, harqId, g_pschCtl.psch_ctl,
        g_rxSourceNode[preschSf].node_index, preschSf, g_rxSourceNode[preschSf].isDataSf,
        g_rxSourceNode[preschSf].isRx);
    //check dma data 4 byte align and data size over limit
    if ((ulFpgaDataSize > (RXFPGA_RX_DMA_BUFF_SIZE - 4)) || (0 != (ulFpgaDataSize % 4)))
    {
        plLog(ERR, "Err: rxfpga read size err = 0x%x\n", ulFpgaDataSize);
        ulFpgaDataSize = 0;
        return 1;
    }

    if (TX_NULL == g_ulFpgaRxBaseAddr)
    {
        plLog(FATAL, "null addr pschctl:%u", g_pschCtl.psch_ctl);
        return 1;
    }

    fpga_api_msg_header_t* general_head = (fpga_api_msg_header_t*)g_ulFpgaRxBaseAddr;
    if (general_head->msg_type_id == ENUM_L1API_UE_RX_INDICATION)
    {
        msg_data = (u8*)general_head + sizeof(fpga_api_msg_header_t);
        pl_memcpy(&curr_psch_data_head, msg_data, sizeof(psch_data_head_t));
        curr_psch_raw = msg_data + sizeof(psch_data_head_t);//point to payload
    }
    else
    {
        plLog(FATAL, "Msg ID is %d ", general_head->msg_type_id);
        return 1;
    }
    return 0;
}


/*input para should be checked outside the func */
void update_harq_feedback(u8 index, u8 crc, u8 harqId)
{
    if ((index > 31) || (harqId >= 31) || (crc > 3))//todo  del, checked outside
    {
        plLog(ERR,"update_harq_feedback: %u,%u", index, harqId);
        return;
    }
    // mark node has new feed back received
    g_harqFeedback.new_fb_mask |= (u32) (1<< index);
    u64 mask = ((u64)0x3 << (harqId<<1)); //0b11 << (harqId*2)
    // first clear harq bit
    g_harqFeedback.fb[index] &= (~mask);
    // then set harq feedback table
    g_harqFeedback.fb[index] |= ((u64)crc <<(harqId << 1)); // 2bit crc << (harqId*2)
    return;
}

/*input para should be checked outside the func */
void update_harq_feedback_ext(u8 index, u8 crc, u8 harqId)
{
    u8 maxHarqIdValid = MAX_HARQ_PROC_NUM-2;
    u8 halfRng = maxHarqIdValid >> 1; // half=31 for 62 maxHarqIdValid
    u8 isExt = 0;
    u8 lshPos = 0;

    isExt = (harqId >= halfRng) ? 1:0;
    lshPos = harqId - isExt * halfRng;
    if ((index > 31) || (harqId >= 63) || (crc > 3))
    {
        plLog(ERR,"update_harq_feedback_ext: %u,%u", index, harqId);
        return;
    }
    // mark node has new feed back received
    g_harqFeedback.new_fb_mask |= (u32) (1<< index);
    u64 mask = ((u64)0x3 << (lshPos<<1)); //0b11 << (harqId*2)
    u64 fb_before = g_harqFeedback.fb[2*index + isExt];
    // first clear harq bit
    g_harqFeedback.fb[2*index + isExt] &= (~mask);
    // then set harq feedback table
    g_harqFeedback.fb[2*index + isExt] |= ((u64)crc <<(lshPos << 1)); // 2bit crc << (harqId*2)
    plLog(DBG, "HARQ_FB_UPDATE nodeIdx:%u crc:%u harqId:%u isExt:%u lshPos:%u fb_before:%llx fb_after:%llx new_fb_mask:0x%x",
        index, crc, harqId, isExt, lshPos, fb_before,
        g_harqFeedback.fb[2*index + isExt], g_harqFeedback.new_fb_mask);
    return;
}

void fill_harq_feedback_table()
{
    u8 harq_id = 0;
    u8 preschSf = (l1c.subframe + 5) % 10;
    u8 harqIdPschCtl = g_pschCtl.harqid;
    u16 harqIdPschCtlExt = g_pschCtl.harqIdExt;
    harqIdPschCtl |= (((u8)harqIdPschCtlExt) << 5);

    if (0 == (g_pschCtl.tb1_valid | g_pschCtl.tb2_valid) 
        || (0 == g_rxSourceNode[preschSf].isDataSf) 
        || (0 == g_rxSourceNode[preschSf].isRx))
    {
        return;//no rx data no need update harq feedback
    }
    
    u8 index = g_rxSourceNode[preschSf].node_index;
    plLog(DBG, "HARQ_FB_GEN preSf:%u nodeIdx:%u harqCtl:%u tb1_valid:%u tb1_crc:%u tb2_valid:%u tb2_crc:%u isDataSf:%u isRx:%u new_fb_mask:0x%x",
        preschSf, index, harqIdPschCtl,
        g_pschCtl.tb1_valid, g_pschCtl.tb1_crc,
        g_pschCtl.tb2_valid, g_pschCtl.tb2_crc,
        g_rxSourceNode[preschSf].isDataSf, g_rxSourceNode[preschSf].isRx,
        g_harqFeedback.new_fb_mask);

    if (INVALID_HARQ_ID != harqIdPschCtl) //get a valid harq is from reg
    {
        if (g_pschCtl.tb1_valid)
        {
            if ((harqIdPschCtl & 0x1) == 0)//if harq id is even, can be 1tb(harqid) or 2tb(harqid,harqid+1)
            {
                harq_id = harqIdPschCtl;
                update_harq_feedback_ext(index, g_pschCtl.tb1_crc, harq_id); // 1st tb
                if (g_pschCtl.tb2_valid && (harqIdPschCtl != 62))// 2 tb, harq id 30 for 1tb only,it is ok for harq process <31 case, for 64-procs, it is changed from 30 to 62
                {
                    harq_id = (harqIdPschCtl + 1);//harq id pair for two tb is 2n & 2n+1,
                    update_harq_feedback_ext(index, g_pschCtl.tb2_crc, harq_id);
                }
                plLog(DBG,"update_harq_feedback:index:%u,msk:%x,fb:%llx,crc:(%u)%u,(%u)%u,harqid:%u",
                    index,g_harqFeedback.new_fb_mask, g_harqFeedback.fb[2*index], 
                    g_pschCtl.tb1_valid, g_pschCtl.tb1_crc, g_pschCtl.tb2_valid, g_pschCtl.tb2_crc,harq_id);
            }
            else//if harq id is odd, only 1tb(harqid)
            {
                harq_id = harqIdPschCtl;
                update_harq_feedback_ext(index, g_pschCtl.tb1_crc, harq_id); // 1st tb
                if(g_pschCtl.tb2_valid)
                {
                    plLog(ERR, "odd harq %u for index %u, tb2 must invalid",harqIdPschCtl, index);
                }
                plLog(DBG,"update_harq_feedback:index:%u,msk:%x,fb:%llx,crc:(%u)%u,harqid:%u",
                    index,g_harqFeedback.new_fb_mask, g_harqFeedback.fb[2*index], 
                    g_pschCtl.tb1_valid, g_pschCtl.tb1_crc,harq_id);

            }
        }
        else // only tb1 valid/tb1 tb2 all invalid
        {
            plLog(ERR,"index :%u,harq:%u TB1 invalid TB2:%u \n", index, harqIdPschCtl, g_pschCtl.tb2_valid);
        }
    }
    else//invalid harqid means not use harq this subframe, can be control or no free harq id  in source node
    {
        plLog(TRC,"data subframe but invalid harq no need to send harq feed back\n");
    }
    return;
}
#ifndef PC_TEST
void debugSpecialDecodeFpgaApi(psch_ctl_reg_t pschCtl){
    BOOL spePass = pschCtl.special_psch_valid && (pschCtl.special_psch_crc == 0);
    BOOL tbErr = (pschCtl.tb1_valid && pschCtl.tb1_crc)  || (pschCtl.tb2_valid && pschCtl.tb2_crc );
    if(!(tbErr && spePass)){
        return;
    }

    u8 offset = g_offset_rxctrl_buf_switch;
    u8 read_bufferid = ((g_subframe + offset) & 0x3);
    u8* pApi = (u8*)g_rxBufferAddr64[read_bufferid];
    if (!pApi) {
        plLog(ERR, "debugSpecialDecodeFpgaApi: pApi is NULL");
        return;
    }

    u8* pPayload0 = pApi + sizeof(fpga_api_msg_header_t) + sizeof(psch_data_head_t);
    u8* pPayload1 = pApi + sizeof(fpga_api_msg_header_t) + sizeof(psch_data_head_t) + sizeof(u32);
    u64   msgDump[8] = {0};
    u32   speNodeMapDump = 0;
    u64   speNodeFbDump[4] = {0};
    memcpy((void*)msgDump, pApi, 64);
    memcpy((void*)(&speNodeMapDump), pPayload0, 4);
    memcpy((void*)speNodeFbDump, pPayload1, 32);
    plLog(ERR, "FPGA Data Entry: %p, Api Full Header Dump: %016llx %016llx %016llx %016llx %016llx %016llx %016llx %016llx",
    pApi,
    msgDump[0], msgDump[1], msgDump[2], msgDump[3],
    msgDump[4], msgDump[5], msgDump[6], msgDump[7]);
    
    plLog(ERR, "Special Addr: %p, Full Special Dump: %08x %016llx %016llx %016llx %016llx",
    pPayload0, speNodeMapDump,
    speNodeFbDump[0], speNodeFbDump[1], speNodeFbDump[2], speNodeFbDump[3]);  
}
void initMemDebugPattern(u8* addr, u8 idx){
    static const u16 pattern[32] = {
        0xdead, 0xbeef, 0xcafe, 0xbabe,
        0xfeed, 0xface, 0xbaad, 0xf00d,
        0xc0de, 0xdeed, 0xbead, 0xce11,
        0xabcd, 0x1234, 0xffff, 0x0000,
        
        0xdead, 0xbeef, 0xcafe, 0xbabe, 
        0x5a5a, 0xa5a5, 0x3c3c, 0xc3c3,
        0x1111, 0x2222, 0x4444, 0x8888,
        0x00ff, 0xff00, 0x0ff0, 0xf00f
    };
    static const u32 headMark[8] = {
        0xa1a1a1a1, 0xb2b2b2b2, 
        0xc3c3c3c3, 0xd4d4d4d4,
        0xe5e5e5e5, 0xf6f6f6f6,
        0x70707070, 0x98989898
    };
    u8* pPayload0 = addr + sizeof(fpga_api_msg_header_t) + sizeof(psch_data_head_t);
    memcpy(addr, pattern, 64);
    memcpy(pPayload0, &(headMark[idx & 0b111]), sizeof(u32));
    return;
}
#endif
void l1c_pdsch_interrupt_hdl()
{
    u8 sendToDmacFlag = 0;
    u8 rslt = 1;
    // reset adaBlerMcsStstc every sf.
    memset(&g_adaBlerMcsStstc, 0, sizeof(harqFbStatistics_t));
    resetHqFbRptSum();

    g_pschCtl.psch_ctl = l1drv_read_psch_ctrl();/*read psch info RXed in last tti*/

#ifndef PC_TEST    
    if (g_pschCtl.tb1_valid || g_pschCtl.tb2_valid || g_pschCtl.special_psch_valid)
    {
        u8 preschSf = (l1c.subframe + 5) % 10;
        u8 harqIdPschCtl = g_pschCtl.harqid;
        u8 harqIdPschCtlExt = g_pschCtl.harqIdExt;
        harqIdPschCtl |= (harqIdPschCtlExt << 5);
        plLog(DBG, 
            "rx fpga isData:%u,isRetx:%u, node:%u, preSf:%u,sfn %u.%u psch:%x, val(%u,%u,%u)crc(%u,%u,%u) harq:%u,msgsize:%u",
            g_rxSourceNode[preschSf].isDataSf, g_pschCtl.isRetx,
            g_rxSourceNode[preschSf].node_index, preschSf,
            l1c.frame, l1c.subframe, g_pschCtl.psch_ctl, 
            g_pschCtl.tb1_valid, g_pschCtl.tb2_valid, g_pschCtl.special_psch_valid,
            g_pschCtl.tb1_crc, g_pschCtl.tb2_crc, g_pschCtl.special_psch_crc,
            harqIdPschCtl, g_pschCtl.msg_size);
#if 0
        debugSpecialDecodeFpgaApi(g_pschCtl);
#endif
    }
#endif

#ifdef PC_TEST
    plLog(TRC,"psch_ctrl = %u--%u\n",g_pschCtl.psch_ctl,g_testsfn);
    //l1crx ut, suppose fpga send rxind at 0
    // extern l1c_phyctrl_t l1c_phyctrl;
   
    if (l1c_phyctrl.phyctrl_mode >= PHY_CTRL_DL_SYNC)
    {
        stub_rxind_from_fpga();
    }
#else
    //switch pingpong buffer at start of psch ready interrupt
    rslt = l1c_rxctrl_buf_switch();
#endif // PC_TEST

    if (0 != l1c.harq_process_num)  //check harq enable
    {   //update harq feed back to feedback table of local node RX PDU
        fill_harq_feedback_table();
        if (g_pschCtl.special_psch_valid && (g_pschCtl.special_psch_crc == 1))
        {
            //harq feed back crc error, report err, do nothing when lost harq feedback ????
            //nack lost will retx when timeout, ack lost will will retx when timeout
            plLog(ERR, "special_psch crc err:%x \n",g_pschCtl.psch_ctl);
        }
    }

    //check whether need to decode psch
    if ((g_pschCtl.special_psch_valid && (g_pschCtl.special_psch_crc == 0))
        || (g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc == 0))
        || (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc == 0)))
    {
        //get dl psch data from fpga
        int ret = l1c_rxctrl_fpga_dma_start();// fill curr_psch_data_head & curr_psch_raw

        /*  Execute the operation after receiving the DMA transfer from FPGA completed interrupt*/
        if (0 ==  ret) //check no msg_type_id error
        {
            if (0 != l1c.harq_process_num)    //check harq enable
            {              
               //handle harq feedback of local node TXed PDU
                l1c_rxctrl_specialpsch_hdl(&curr_psch_data_head, curr_psch_raw);
            }
            if(0 == rslt)  //to avoid mac and rtl operating on the same buffer simultaneously.
            {
                plLog(WARN,"All of pdu Buffers has been exhausted. \n");
                return;
            }
            if ((g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc == 0))
                || (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc == 0)))
            {
                sendToDmacFlag = l1c_rxctrl_rxind_fpga_hdl(&curr_psch_data_head, curr_psch_raw);
            }
#ifdef PC_TEST
            l1drv_set_psch_ctrl(0);
#endif// PC_TEST
        }

        //if no data need send to dmac, need free g_ulFpgaRxBaseAddr which allocate 
         if (0 == sendToDmacFlag)
        {
            if (TX_NULL != g_ulFpgaRxBaseAddr)
            {
                if((u32*)g_ulFpgaRxBaseAddr != g_rxBufferAddrReserve)
                {
                    osalBlockPutAlign((void *)g_ulFpgaRxBaseAddr);
                }
                g_ulFpgaRxBaseAddr = TX_NULL;
            }
        }
    }
    u8 preschSf = (l1c.subframe + 5) % 10;
#if 1  // crc fail as dtx
// if((g_pschCtl.special_psch_valid) && (g_pschCtl.special_psch_crc != 0)&&(g_rxSourceNode[preschSf].isDataSf)){
    if((g_pschCtl.special_psch_valid) && (g_pschCtl.special_psch_crc != 0)){
        // harq feedback is crc wrong, need to treat it as dtx
        // NW_D2D NW_STAR NW_MESH_D2D, only in d2d mode
        // BOOL dtxTopo = ((default_nw_type == NW_D2D)||(default_nw_type == NW_MESH_D2D));
        // if((dtxTopo) && (0 != l1c.harq_process_num))
        if(0 != l1c.harq_process_num)
        {              
            //handle harq feedback crc fail
            plLog(TRC, "L1cSpeTbCrcFail: Fb-Dtx");
            update_harq_process_dtx();
        }
    }
#endif    
    if (g_rxSourceNode[preschSf].isDataSf)
    {    
        u8 index = g_rxSourceNode[preschSf].node_index;
        if (g_pschCtl.isRetx)
        {
            g_pdu_recv_stat_table[index].reTxPduRcv += 
                ((g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc == 0)) + (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc == 0)));
            g_pdu_recv_stat_table[index].reTxCrcErrPdu += 
                ((g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc != 0)) + (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc != 0)));
            plLog(TRC,"retx psch ctl %x,%u,%u",g_pschCtl.psch_ctl,
                g_pdu_recv_stat_table[index].reTxPduRcv,
                g_pdu_recv_stat_table[index].reTxCrcErrPdu);
        }
        else
        {
            g_pdu_recv_stat_table[index].newTxPduRcv += 
                ((g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc == 0)) + (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc == 0)));

            gulL1cRcvInitSuccPduCnt += ((g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc == 0)) + (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc == 0)));   
            
            g_pdu_recv_stat_table[index].newTxCrcErrPdu += 
                ((g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc != 0)) + (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc != 0)));

            gulL1cRcvInitPduErrCnt += ((g_pschCtl.tb1_valid && (g_pschCtl.tb1_crc != 0)) + (g_pschCtl.tb2_valid && (g_pschCtl.tb2_crc != 0)));
        }
        g_rxSourceNode[preschSf].isDataSf =  0;//clear rx preschdule record
    }
#if L1_OTPC_EN
    s8 oTpc = getOtpcValOpenLoopTpcMan(g_rxSourceNode[preschSf].node_index);
    updateOtpcEvent(oTpc, g_rxSourceNode[preschSf].node_index);
#endif
#ifndef PC_TEST
    /* adaptive mcs algo */
    adaBlerMcsRxTick();
    /* l1c interference detect algo */
    rxSfDecodeStsManTick(g_pschCtl);
/*
#ifdef COEXIST_OPTI_EN
    updateL1cFrameTick();
#endif
*/
#endif
    return;
}

  _NO_INSTRUMENT_  
void l1cRxTaskEntry(ul32 taskInPara)
{
   THREAD_STATS_INIT;
   u32    status = 0;

    /*init rxForfpgaWriteAddr*/
    for(int i = 0; i < 4; i++)
    {
        status = osalBlockGetAlign(&pduRxPool, (void **)&g_rxBufferAddr64[i]);
        if(status != TX_SUCCESS)
        {
            printf("l1cRxTaskEntry addr alloc error");
            return;
        }
        printf("osalBlockGetAlign [%u] \n", i);
    }
    status =  osalBlockGetAlign(&pduRxPool, (void **)&g_rxBufferAddrReserve);
    if(status != TX_SUCCESS)
    {
        printf("l1cRxTaskEntry addr alloc g_rxBufferAddrReserve error");
        return;
    }

     /* l1crxtask */
    while (1)
    {
        //plLog(TRC,"L1cRx task: %d \r\n", l1cRxCnt++);
        /*Wait for display to be available, then lock it*/
		extern BOOL g_L1cRxTaskOn;
		g_L1cRxTaskOn = TRUE;
        status = osalSemPend(&psch_rx_sem);
        if (status != TX_SUCCESS)
        {
            plLog(FATAL,"Task %d: get l1_sem status:= %d \r\n", taskInPara, status);
            return;
        }
        THREAD_STATS_ENTER(taskInPara-1);
        l1c_pdsch_interrupt_hdl();
        THREAD_STATS_EXIT(taskInPara-1);
    }//while(1)
}

