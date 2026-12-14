/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef L1C_PHYCTRL_H
#define L1C_PHYCTRL_H
#include "l1c_common.h"
#include "l1_interface.h"
#include "psinterface.h"
#ifndef WIN32
#include "dma.h"
#endif
/* ========================  defines ========================== */
//#define PHY_START_TIMEOUT (70)/* PHY start timeout, >640ms */
//#define PHY_NEIGHBOR_SEARCH_TIMEOUT 700 /* NEIGHBOR NODE SEARCH timeout, >640ms */

// harq slice allocator
#define SLICE_COUNT TOTAL_NUM_OF_HARQ_SLICE_BUFF
#define MAX_BATCH_SIZE MAX_SLICE_NUM_PER_HARQ
#define WORD_SIZE 64
#define WORD_COUNT ((SLICE_COUNT + WORD_SIZE - 1) / WORD_SIZE)
#define SLICE_DEBUG 1

/* ======================= data structure types ========================== */
/* MIB information for one cell*/
typedef struct
{
    u16 sfn;
    u16 bitmap;
}mib_info_t;

/* the next message/data that PHY ctrl is waiting for */
typedef enum {
    PHY_WAIT_NO_MSG,
    PHY_WAIT_START_CFM,
    PHY_WAIT_RF_STATUS_CFM,
#ifdef ANTI_INTERFERE
    PHY_CTRL_DSP_RESET_READY,
    PHY_WAIT_INTF_DECISION,
#endif
    PHY_WAIT_INIT_NODE_INFO,
    PHY_WAIT_NODE_SYNC,//DL_SYNC, received beacon and control info
}phy_next_msg_t;

typedef enum {
    PHY_CTRL_INIT,//init mode 
    PHY_CTRL_DSP_START,//get dsp start comfirm
    PHY_CTRL_SETTING_RF,//set gain1
#ifdef ANTI_INTERFERE
    PHY_CTRL_FAST_LOCK,//fastlock
#endif
    PHY_CTRL_RF_CONFIG_DONE,//get all rf status config comfirm from dsp
#ifdef ANTI_INTERFERE
    PHY_CTRL_INTF_DECISION_DONE,
#endif
    PHY_CTRL_DL_SYNC,
    PHY_CTRL_DL_UL_SYNC /// all msg
}phy_CTRL_mode_t;

typedef enum
{
    TID_PHY_START = 0,//todo
    TID_PHY_NEIGHBOR_SEARCH
    //TID_CONTENTION_RESELOVE
}phy_ctrl_timer_id_t;

typedef enum
{
    NO_REPORT_SYNC = 0,
    REPORT_SYNC = 1
}report_in_sync_status_t;

typedef enum
{
    e_ACK = 0,
    e_NACK = 1
}ACK_NACK_E;

typedef enum
{
    e_TX_PWR_CFG_RANGE = 1<<0,
    e_TX_PWR_CFG_BOOST = 1<<1,
// PS: need to edit this max if more enum is added above.
    e_TX_PWR_CFG_MAX_MSK = 0b11
}TX_PWR_CFG_E;

typedef enum
{
    e_TX_PWR_VAL_DYNAMIC = 0,
    e_TX_PWR_VAL_FIXED = 1,
    e_TX_PWR_3dB_BOOST = 2,
    e_TX_PWR_TLV_INVALID
}TX_PWR_SET_E;
/* This structure includes all the private parameters for phy control*/
typedef struct {
    /* the latest contrl message info, or the action that is currently performed by PHY */
    u8                  phyctrl_mode;//INIT mode, DSP STARTED, NODE SEARCH DONE, BEACON DONE, DL_UL_SYNC, all
    phy_next_msg_t      phy_next_msg;
    u8                  phy_fail_count;//rsv
    u8                  ns_fail_count;//rsv
}l1c_phyctrl_t;

typedef struct
{ 
    u8 node_index:5;  //source node ID -1
    u8 isDataSf:1;       //0:beacon/control subframe 1:data subframe
    u8 isRx:1;             //todo del
    u8 reserve:1;
}psch_rx_prescheinfo;

// harq slice allocator
typedef struct {
    // LIFO
    u16 free_slices[SLICE_COUNT];  // free slices
    // corner case: if all slices just are used up, stack_top could be -1.
    s16 stack_top;                  // stack top for allocation. 
    // debug option.
#if SLICE_DEBUG
    // bitmap for checking and debugging
    u64 slice_bitmap[WORD_COUNT];   // bitmap for check resouce alloation status.
    u32 allocations_total;           // total allocation
    u32 free_total;                      // total free
    u32 allocations_failed;         // allocation fails
    u32 double_free_errors;      // free errors for repeated free.
    u32 invalid_free_errors;      // free errors for invalid free.
    u32 stack_overflow_errors; // stack overflow error.
#endif
} sliceAllocator_t;

// harq feedback window ctrl
typedef struct {
    u32 winTxFb;  // 32-bit window bitmap to record fb op
    u32 winTxRe;  // 32-bit window bitmap to record fb op
    u32 winLen;   // win-length, 0~32
    u32 fbTxFlg;  //  record current tx op has fb or not.
    u32 reTxFlg;  // record current tx op for data.
} harqFbWinCtrl_t;

// this structure is for open loop tx pwr ctrl
// commanding node itself to do tx pwr adjust
typedef struct
{ 
    BOOL enable;      // enable for slave tx open-loop pwr adjust
    s16 targetRsrp;   // target rsrp to help adjust pwr
    s16 maxStep;      // only adjust tx pwr upwards for now
    s16 measRsrpVal;  // latest rsrp from dsp
    u16 tpcMinCmdPeriod;
}l1cTpcLocalManage_t;

// peer TPC compatibility state; closed-loop adjustment now comes from 4-byte measurement feedback.
typedef struct
{
    BOOL enable;
    u16 tpcMinCmdPeriod;   // unit: 1ms
    s16 targetSnrSetpoint;
    s16 targetSnrSigma;
    s16 maxStepUp;
    s16 maxStepDw;
    s16 measSnrVal;        // latest snr value from dsp
    u64 tpcGenTick;
    u64 tpcCmdLastRpt;
    s8   tpcCmdVal;
    BOOL valid;
    // PS: this valid need to be manipulated in the same context, or in a prioritized task, otherwise it will be a racing condition.
}l1cTpcPeerManage_t;

typedef struct
{
    BOOL enable;
    s8 targetSnrDb;
    s8 rxNoSaturationMaxDbm;
    // RSSImax=-30 dBm with a linear 0.8 ratio is about -31 dBm.
    s8 rssiLimitDbm;
    u8 maxStepDb;
    u8 deadbandDb;
    u16 periodMs;
    u16 dynamicGainQ8;
}l1c_tpc_cfg_t;

typedef struct
{
    s8 rssi_dbm;
    s8 snr_db;
    s8 rsrp_dbm;
    u8 agc;
}l1c_tpc_feedback_t;
typedef char l1c_tpc_feedback_size_check[(sizeof(l1c_tpc_feedback_t) == 4) ? 1 : -1];

// keep record of close loop information from peer node and open loop information from itself
// both timestamp and value.
typedef struct
{
    s8 openLoopVal;
    s8 closeLoopVal;
    u64 openLoopEvntTick;
    u64 closeLoopEvntTick;
}l1cTpcRes_t;

typedef struct
{
    l1c_tpc_feedback_t lastFeedback;
    u64 lastFeedbackTick;
    u64 lastApplyTick;
    u64 lastSnrMeasTick;
    u64 lastRssiMeasTick;
    u64 lastRsrpMeasTick;
    s8 adjustDb;
    BOOL valid;
    BOOL pending;
}l1cTpcFeedbackState_t;

// tx power control mode and parameter setting.
typedef struct
{
    u8 txPwrFixMode;
    u8 txPwrBoostFlg;
    u8 txPwrValMax;
    u8 txPwrMinAttenuation;
    u8 txPwrMaxAttenuation;
    u8 txPwrVal;
    u8 txPwrCfgValid; // TX_PWR_CFG_E: indicate it conains which kind of config
    u8 txPwrCfgCnt;
}l1cTxPwrCtrl_t;

// tpc manager for tpc function.
// 1, encode/decode 4-byte close-loop measurement feedback for peer node.
// 2, generating open loop command for itself.
// 3, compute local tx power adjustment from peer measurement feedback.
// 4, combine open loop and close loop information to do tx pwr ctrl.
// 5, C-TPC is applied per peer; master and slave use the same TX power adjustment path.
// 6, node do tx pwr adjust when node goes into the DL-UL Sync State in L1C.
// 7, re-clocking (resetting) global tick in tpc manager when L1C re-enters DL-UL Sync State
typedef struct
{
    u64 tpcUlDlSyncTick;      // tpc global tick for every tti when dl-ul-sync state in. unit: 1ms (better started after receiving something from slave.)
    l1c_tpc_cfg_t tpcCfg;
    l1cTpcLocalManage_t localTpcMan[MAX_NODE_NUM];
    l1cTpcPeerManage_t  peerTpcMan[MAX_NODE_NUM];  // 32 node id.
    l1cTpcRes_t  tpcRes[MAX_NODE_NUM];  // 32 node id.
    l1cTpcFeedbackState_t tpcFeedback[MAX_NODE_NUM];
}l1cTpcManage_t;

#ifdef COEXIST_OPTI_EN
typedef struct
{
    u8 commandSwitch;
    timing_adj_config_tlv_t timing_adj_config;
    u8 targetFrame;
    u8 targetSubframe;
}l1cTickerConfigTimingAdjust_t;
extern l1cTickerConfigTimingAdjust_t  g_l1cTickerConfigTimingAdjust;
typedef struct
{
    u8 commandSwitch;
    rxind_coexist_nb_timing_t coexist_nb_timing;
}l1c_coexist_nb_timing_t;
extern l1c_coexist_nb_timing_t g_coexist_nb_timing;
#endif
/* ==================================internal APIs ========================================*/
void l1c_msgctrl_phy_start_hdl(void);
void l1c_msgctrl_ps_default_config_hdl(APP_L1C_PS_DEFAULT_CONFIG_MSG_S* msg);
void l1c_msgctrl_start_search_node_hdl(NW_L1C_NODE_SEARCH_START_MSG_S* msg);
void l1c_msgctrl_join_network_succ_hdl(NW_L1C_JOIN_IN_NW_SUCC_MSG_S* msg);                
void l1c_msgctrl_time_adjust_hdl(NW_L1C_TA_ADJUST_IND_MSG_S* msg);
void l1c_msgctrl_start_beacon_tx_hdl(NW_L1C_START_BEACON_TX_MSG_S* msg);          
void l1c_msgctrl_superframe_update_hdl(NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S* msg);
#ifdef ANTI_INTERFERE	
void l1c_msgctrl_interfrrence_detect_hdl(NW_L1C_INTERFERENCE_DETECT_S* msg);
void l1c_msgctrl_get_intf_decision_hdl();
void l1c_set_dsp_reset();
#endif
void l1c_rlf_clear(u32 node_list);
void l1c_msgctrl_dsp_log_config_hdl(APP_L1C_DSPLOG_CONFIG_MSG_S* msg);                
void l1c_msgctrl_dsp_para_config_hdl(APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S* msg);
void l1c_msgctrl_quality_stat_config_hdl(APP_L1C_START_CHANQUALITY_STATISTICS_MSG_S* msg);
void l1c_msgctrl_pdu_stat_config_hdl(APP_L1C_START_PDU_RECV_STATISTICS_MSG_S* msg);
void l1c_msgctrl_fix_mcs_config_hdl(APP_L1C_SET_FIX_MCS_MSG_S* msg);
void l1c_msgctrl_fix_pwr_config_hdl(APP_L1C_SET_FIX_POWER_MSG_S* msg);

void l1c_phyctrl_init(void);
void allocate_harq_slice_buffers(void);
//void l1c_phyctrl_timer_expire(unsigned long TimerNo);
void l1c_phyctrl_rxind_dsp_hdl(dsp_rx_bitmap_t* bitmap, sidb_t* sidb);
//void l1c_phyctrl_sfn_report_hdl(rxind_sfn_sf_report_t* rxind);
void l1c_rx_preschedule_process();
void l1c_tx_preschedule_process();
void l1c_set_rx_config();
void l1c_timing_adjuest();
void releaseHarqProcess(Harq_tx_info* harqInfo);

void set_gain_table0_tlv();
void set_gain_table1_tlv();
void set_subframe_structure_type_tlv(u8 channel, u8 target_frame,u8 target_subframe, u16 target_supframe);

u8 get_subframe_datatype(u8 action);
// u8 getmaxRbNum();
u8 getmaxRbNum(u8 bwIdx);
void l1c_updateMcsStatUlDl();
void resetMcsStat();
u8 get_phyctrlMode();

void sliceAllocator_disable(sliceAllocator_t* alloc);
void sliceAllocator_init(sliceAllocator_t* alloc) ;
u16 slice_alloc_batch(sliceAllocator_t* alloc, u16 count, u16* result_slices);
void slice_free(sliceAllocator_t* alloc, u16 slice) ;
void slice_free_batch(sliceAllocator_t* alloc, u16 count, const u16* slices);

#if L1_CTPC_EN
void resetL1cTpcPeerMan();
void checkAndSetTpcPeerMan(u8 index);
BOOL l1c_set_tpc_cfg(const l1c_tpc_cfg_t* pCfg);
BOOL l1c_ctpc_payload_has_feedback(psch_data_head_t* p_header, u8* payload, u16* offsetBits);
void closeLoopTpcListening(psch_data_head_t* p_header, u8* pSpecialPschPayload);
#else
static inline void resetL1cTpcPeerMan(void)
{
}

static inline void checkAndSetTpcPeerMan(u8 index)
{
    (void)index;
}

static inline BOOL l1c_set_tpc_cfg(const l1c_tpc_cfg_t* pCfg)
{
    (void)pCfg;
    return FALSE;
}

static inline BOOL l1c_ctpc_payload_has_feedback(psch_data_head_t* p_header, u8* payload, u16* offsetBits)
{
    (void)p_header;
    (void)payload;
    (void)offsetBits;
    return FALSE;
}

static inline void closeLoopTpcListening(psch_data_head_t* p_header, u8* pSpecialPschPayload)
{
    (void)p_header;
    (void)pSpecialPschPayload;
}
#endif
#if L1_OTPC_EN
void resetL1cTpcLocalMan();
void checkAndSetTpcLocalMan(u8 index);
void updateOtpcEvent(s8 tpcCmd, u8 idx);
s8 getOtpcValOpenLoopTpcMan(u8 idx);
#endif
void reClockingL1cTpcMan();
void tx_adaptive_pwr_ctrl(u8 idx);
void tx_abs_pwr_set();

#ifndef WIN32
void dma_config(u8* pdst, u8* src, u16 size, Dma_Transfer* dmaData);
void dma_config_init(Dma_Transfer* dmaData);
void dma_trigger_transfer(u8 instIdx, Dma_Transfer* dmaData, const char *func, u32 line);
#endif

#ifdef  COEXIST_OPTI_EN
void l1c_msgctrl_sync_with_root_hdl(NW_L1C_SYNC_TO_ROOT_S* msg);
#endif
u8 popcountU32(u32 val);
void initHarqFbWinCtrl();
#endif
