/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _L1CRX_TASK_H_
#define _L1CRX_TASK_H_

#include "data_type_def.h"

#define L1C_INTF_MEAS_EN
#define MAX_APPLIED_MCS_WIN_LEN 10
#define MAX_L1C_INTF_MEAS_NUM 8
#define L1_INTF_MEAS_LOG_LVL INF
// 20Mhz, mcs26
#define MAX_MCS_SUPPORT_BITS (61664UL)
// change to bytes, 2 data block, with 128 bytes guard
#define MAX_RX_FPGA_WRITE_BYTES ((MAX_MCS_SUPPORT_BITS >> 3)*2 + 128)

typedef enum {
    ADA_BLER_MCS_INIT,
    ADA_BLER_MCS_SNR_MODE,
    ADA_BLER_MCS_BLER_CALC,
    ADA_BLER_MCS_BLER_APPLY,
    ADA_BLER_MCS_END
}AdaBlerMcsStat_e;

typedef enum{
    ADA_MCS_EVNT_NONE,
    ADA_MCS_EVNT_NEW_TX,
    ADA_MCS_EVNT_NEW_MCS_APPLY,
    ADA_MCS_EVNT_RESET
}AdaBlerMcsEvnt_e;

typedef enum{
    ADA_SCHEME_NONE = 0,
    ADA_SCHEME_CONSERVE = 1,
    ADA_SCHEME_BALANCED = 2,
    ADA_SCHEME_AGGRESSIVE = 3,
    ADA_SCHEME_MAX
}AdaBlerMcsScheme_e;

typedef enum{
    L1C_INTF_MEAS_NONE = 0,
    L1C_INTF_MEAS0 = 1,
    L1C_INTF_MEAS1 = 2,
    L1C_INTF_MEAS2 = 3,
    L1C_INTF_MEAS3 = 4,
    L1C_INTF_MEAS_MAX
}L1cIntfMeasEvnt_e;

typedef struct{
    // new tx event is for n-3, 3 is for scheduling time buget in l1c, 
    // considering min rtt, we need 8 more to consider new tx fb is available
    // plus decoding delay, we need extra 3 sf,
    // use signed timer to set -(8+3+3) -> blerCalcTimer to do actual bler calc
    s16 blerCalcTimer;
    // apply timer do not have similar issues as calc timer.
    // if bler apply timer is expired, bler mcs should be invalidate too.
    u16 blerApplyTimer;
    // reset to 255, init from first blerMcsUpdate below.
    u8 currBlerMcs;
    // just for debugging after init target bler is set
    u8 currSnrMcs;
    // handshake between tx and rx when rx bler mcs is updated.
    BOOL newBlerMcs;
    // normally it is a invalid value (255), only updating phase is a valid value.
    u8 blerMcsUpdate;
    // total new tx tb num implied from rx harqfb
    u16 currRxTotTb;
    // total new tx tb nack implied from rx harqfb
    u16 currRxNakTb;
    // total new tx tb ack implied from rx harqfb
    u16 currRxAckTb;
    AdaBlerMcsStat_e adaBlerMcsStat;
    // event from tx task to rx task
    AdaBlerMcsEvnt_e adaBlerMcsEvnt;
}adaBlerMcsCtrl_t;
typedef struct{
    // total new tx tb num implied from rx harqfb
    u8 rxTotTb;
    // total new tx tb nack implied from rx harqfb
    u8 rxNakTb;
    // total ack tx tb
    u8 rxAckTb;
}harqFbStatistics_t;

typedef struct {
    u16 sum;
    u16 cnt;
    u16 win[MAX_APPLIED_MCS_WIN_LEN];
    u16 idx;
    u16 avrgMcs;
} appliedMcsFilter_t;

typedef struct {
    u8 handled_ack;
    u8 handled_nack;
    u8 handled_dtx;
    u8 idxRecord[MAX_HARQ_PROC_NUM];
    u8 rvTxRecord[MAX_HARQ_PROC_NUM];
    u8 recordLen;
} hqFbRptSum_t;

typedef struct{
    // used for subframe data rating
    u8 crcDataErrCnt;
    u8 crcSpeErrCnt;
    u8 dataTot;
    u8 speTot;
    // used for pinpoint radio frame
    u32 crcDataErrMap;
    u32 crcSpeErrMap;
    // used for subframe pdcch rating
    u8 rxSfValidTot; 
    u8 rxSfInvldTot;
    u8 frErr;
}rxSfDecodeSts_t;

typedef struct{
    u8 nContinuRxFrErrEvnt_1;
    u8 nContinuRxFrErrEvnt_2;
    u8 nContinuRxFrErrEvnt_3;

    u8 nContinuRxFrErrDone_1;
    u8 nContinuRxFrErrDone_2;
    u8 nContinuRxFrErrDone_3;

    // u32 unhandledErrFrMap;
    // u32 unhandledRxValidFrMap;
    u8 unhandledErrFr;
    u8 unhandledRxValidFr;
    u8 firstErrFr;
}l1cInftFastSchd_t;

typedef struct{
    // total 10 subframe
    rxSfDecodeSts_t sf[10];
    // total rx interrupt count.
    u16 rxIntCnt;
}rxSfDecodeStsMan_t;

typedef struct{
    u8 fr;
    u8 sf;
    u8 checked;
}l1cInftMeasPattern_t;

// maximum 6 times meas except regular meas.
typedef struct{
/******** slow meas ctrl start *********/
    BOOL slowMeas;
    // top 2 result for subframe slow meas candidate
    u8 intfSfRes[2];
    // top 2 result for radio frame slow meas candidate
    u8 intfFrRes[2];
/******** slow meas ctrl end *********/

/******** fast meas ctrl start *********/
    u8   fastMeasEvntTot;   // total fast event in this super frame.
    u8   fastMeasEvntMax;  // max fast meas event allowed 
    u16 fastMeasSfResMap;    // if there is any pending fast meas task there.
    u32 fastMeasFrElapseMap; // frame elapse in this super frame. Every-10 subframe is a frame. Not actual in order from 0 to 9
    l1cInftFastSchd_t fastMeasSf[10];
    // fast2slow meas res
    u8 intfFast2SlowSfRes[2];
    u8 intfFast2SlowFrRes[2];
/******** fast meas ctrl end *********/

/***** permuted meas task start *****/
    l1cInftMeasPattern_t measPttrn[8];
    u8 measPatternSchdTot;
    u8 measPatternDone;
    u8 l1cMeasDone; // for calc different phase of meas in small bandwidth configuration, e.g. 5mhz, 10mhz.
    u16 rxSfTotPlanned;
    u8 maxPttrn;
/***** permuted meas end start *****/
}l1cInftEvntMan_t;

typedef void (*PrintFuncVlen_t)(u64*, u64*);

typedef BOOL (*adaBlerScheme_t)(adaBlerMcsCtrl_t*);

void updatedSnrMcs2AdaBlerMcs(u8 mcs);
// ada bler mcs will be a reference together with SNR based mcs, and hope ada bler mcs will be
// helpful to the last mcs decision.
u8 getAdaBlerMcs();
// for this function, only reset and newTx event will be used.
void postAdaBlerMcsEvnt(AdaBlerMcsEvnt_e e);
// update new event from other modules to rxtask.
BOOL isAdaBlerMcsUpdated();
// update the real applied mcs in tx task in n-3 to sanitize the bler mcs incremental logic.
void updateTxAppliedMcs(u8 appliedMcs);
void    l1cRxTaskEntry(ul32 taskInPara);
BOOL adaBlerSchemeNone(adaBlerMcsCtrl_t* pAda);
BOOL adaBlerSchemeConservative(adaBlerMcsCtrl_t* pAda);
BOOL adaBlerSchemeBalanced(adaBlerMcsCtrl_t* pAda);
BOOL adaBlerSchemeAggressive(adaBlerMcsCtrl_t* pAda);
void initL1cMeas();
L1cIntfMeasEvnt_e updateL1cMeasInfo(u8 tgtFr, u8 tgtSf, u8 action);
void incL1cMeasRxSf(u8 num);
#endif

