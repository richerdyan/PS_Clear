/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef L1C_COMMON_H
#define L1C_COMMON_H

#ifdef WIN32
#define PC_TEST
#endif

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <pl_log.h>
#include "data_type_def.h"
#include "sys_common.h"
#include "l1drv.h"
#include "nw_nvm_struc.h"

#define MAX_PHY_FAIL 3
#define MAX_NEIGHBOR_SEARCH_FAIL 3
#define MAX_MISMATCH_SF_NUM 100/* Maximum number of missing sf that can be handled by L1C */

#define MAX_TX_BUFFER 4
#define HARQ_FB_DBG_TAG 0
#define RETX_WITH_FB_EN 1
#ifndef L1_CTPC_EN
#define L1_CTPC_EN 0/* CTPC OFF */
#endif
#define L1_OTPC_EN 0
#define TX_PWR_FIXED 1

typedef enum
{
    NO_TX_RX = 0,
    RX,
#ifdef ANTI_INTERFERE
    TX,
    MEASMENT
#else
    TX
#endif
}tx_rx_mode;

typedef enum
{
    DETACHED_MODE = 0,
    DL_SYNCHRONIZED_MODE = 1,
    DL_UL_SYNCHRONIZED_MODE = 2,
    IDLE_MODE = 3
}channel_mode_ctrl_t;

typedef enum
{
    IN_SYNC_STATUS = 0,
    OUT_OF_SYNC_STATUS = 1
}link_quality_status_t;

typedef enum
{
    NO_REASON = 0,
    RA_FAILURE
}detach_cause;

typedef enum
{
    SEM_STOP,
    SEM_START
}SEM_STATE_E;

typedef enum
{
    HARQ_DATA_MV_OUT = 0,
    HARQ_DATA_MV_IN = 1,
    HARQ_DATA_MV_MAX = 2
}HARQ_DATA_MV_E;
/*sharing buffer status*/

//typedef struct
//{
//    unsigned char pid; /*mudule ID*/
//    unsigned char sid; /*session ID*/
//}SId;

//typedef struct
//{
//    unsigned short msgId;
//    SId dst;
//    SId src;
 //   unsigned short length; /**/
//    unsigned char* content; /**/
//    unsigned long tick;
//}Message;

typedef struct {
    u8  start_req : 1;
    u8  config_req : 1;
    u8  stop_req : 1;
    u8  reserved : 5;
}dsp_tx_bitmap_t;

typedef struct {
    u16 start_confirm : 1;
    u16 node_info : 1;
    u16 sfn_sf_report : 1;
    u16 nodesearch_stop : 1;
    u16 meas_report : 2;
    u16 rf_status : 1;
    u16 node_sync_stat : 1;
    u16 phy_err_report : 1;
    u16 harq_ack_lost : 1;
#ifdef ANTI_INTERFERE
#ifndef COEXIST_OPTI_EN
    u16 intf_decision_fb : 1;
	u16 dsp_reset_ready : 1;
    u16 reserve : 4;
#else
    u16 dsp_reset_ready : 1;
    u16 intf_decision_fb : 1;
    u16 coexist_nb_timing : 1;
    u16 reserve : 3;
#endif
#else
#ifndef COEXIST_OPTI_EN
    u16 dsp_reset_ready : 1;
    u16 reserved : 5;
#else
    u16 dsp_reset_ready : 1;
    u16 coexist_nb_timing : 1;
    u16 reserved : 4;
#endif

#endif	

}dsp_rx_bitmap_t;


/*this structure is for L1C RX to get the rs psch info reg*/
typedef union{
    unsigned int psch_ctl;
    struct 
    {
        /*3RD 4TH BYTE*/
        unsigned short msg_size : 15;
        unsigned short harqIdExt : 1;

        /*2nd byte*/
        unsigned char special_psch_crc : 1;
        unsigned char isRetx : 1;
        unsigned char tb1_crc : 2;
        unsigned char tb2_crc : 2;
        unsigned char tb1_discard : 1;
        unsigned char tb2_discard : 1;

        /*1st byte*/
        unsigned char special_psch_valid : 1;
        unsigned char tb1_valid : 1;        
        unsigned char tb2_valid : 1;       
        unsigned char harqid : 5;
    };
}psch_ctl_reg_t;

typedef struct {
    unsigned mcsSumLen;
    unsigned long mcsSumVal;
}l1_mcs_statistic_impl_t;

typedef struct {
    u16 mcsUlDlTick;
    u16 mcsUlDlStatPeriod;
    l1_mcs_statistic_impl_t tx[MAX_NODE_NUM][2];
    l1_mcs_statistic_impl_t rx[MAX_NODE_NUM][2];
}l1_mcs_statistic_ctrl_t;


typedef struct {
    u8         node_id;            ///< local node id
    /************************* for l1 interface **************************/ 
    dsp_tx_bitmap_t dsp_command;
    dsp_rx_bitmap_t dsp_rx_cmd;

    /************************* scheduling info ,update every subframe **************************/ 
    u8             frame;
    u8             subframe;
    u16           superframe;
    /****************for UL/DL SCHEDULE****************/
    u8            subframe_tr_type:2; ///this flag is set on n-3, used to set subframe structure tlv
    u8            subframe_structure_n3:3; ///sf structure of 3 subframe later
    u8            subframe_structure_n4:3; ///sf structure of 4 subframe later
    
    u8            action_n3:4;   ///if dsp will the rx on n, set source id when n-3 but send dsp ENUM_TLV_DATA_RX_CONFIG when n-2
    u8            action_n4:4;   ///set on n-4 preschedule, and used on start of n-3
    u8            subframe_datatype_n2:2; ///datatype of 3 subframe later
    u8            subframe_datatype_n3:2; ///datatype of 3 subframe later
    u8            subframe_datatype_n4:2; ///datatype of 4 subframe later
    u8            phy_rx_flag:1; ///this flag is set on n-3, need to send dsp ENUM_TLV_DATA_RX_CONFIG on n-2 if set
    u8            phy_tx_flag:1; ///this flag is set on n-4, indicate that n-3 could send dsp PCCH_TX_CONFIG,
    /************************* for l1c control  **************************/ 
    u8            phy_node_serach_flag:1; ///this flag is set on n-3, need to send dsp ENUM_TLV_DATA_RX_CONFIG on n-2 if set
    u8            txFpgaFlag:1;//set on n-4 preschedule, and used on start of n-3
    u8            tx_buffer_id:2;//set on n-4 preschedule, and used on start of n-3
    u8            raTypeSupport:1; //todo
    u8            isDistribute:1; //for ratype2 both DCI-S and DCI-R use ratype2 should have same Distribute config
    u8            is_first_dlsync_sfn:1;
    u8            isRaType2DciR:1; //set on n-4 preschedule, and used on start of n-3
    u8            nodeid_n2;//for ratppe 0, 1tb, or 2 tb has same  capability 
    
    u8            nodeid_n3;
    u8            nodeid_n4;//set on n-4 preschedule, and used on start of n-3,
    u8             fixedMcsVal;
    u8             mcs[2]; //<<<n-3>>> mcs for 2 tb
    u8            tx_harq_id[2]; //set on n-4 preschedule, and used on start of n-3 harq id for two tb
    
    u8*          txbuffer[2];//set on n-4 preschedule, and used on start of n-3, record buffer adress that fill pdus, when retx buffer only one tb ,use txbuffer0 
    u8            mcsAdaDataTx;

    /***************RB allocation config, set on n-4, and used on start of n-3***************/    
    u8             rbStartDciS;// special psch only use ratppe 2
    u8             numRbDciS;//
    u16           dmaInstId[HARQ_DATA_MV_MAX];

    u32           rbgBitmap; // set on n-4, and used on start of n-3
    
    u8             rbStartDciR;// for DciR usr ratppe 2
    u8             numRbDciR;// set on n-4, and used on start of n-3
    u8             numRbRa0;// for DciR usr ratppe 0
    /******************************************************************************/    
    u8             tm;  //transmission mode: 0: TM0(single ante port), 1: TM1(diversity), 2: TM2(spatial multiplexing)

    /************************* node coniguratuon ,fixed value **************************/ 
    u32           carrier_freq; /* carrier frequency for current sib1/sibx reception */
    u8             networkId;
    u8             fathernode;
    u8             bw_index:3;    //index of ul_bw: ?0->25, 1->50, 2->100
    u8             has_special_psch:1;//n-4 need to send harq feedback
    u8             isReTxSf:1;
    u8             node_category:3;
    u8             rx_ante_bitmap:2; // Rx antennas 00b,01b,10b,11b.
    u8             tx_ante_bitmap:2; // Tx antennas 00b,01b,10b,11b.
    u8             ndi0:1;
    u8             ndi1:1; //if more than one RA types are supported, deside which type to use on start of n-3 when TX get payload 
    u8             harq_enable:1; //todo del
    u8             fixMcsTest:1;

    u16           freeSliceNum;
    u16           max_harq_tx;    /* maxHARQ-Tx */ 
    u16           harq_process_num:7;    /* HARQ-process num, set to 0 when harq disable*/ 
    u16           max_valid_harq_id:7;    /* HARQ id start from 0, == harq_process_num-1 or 0(harq disable)*/ 
#ifdef ANTI_INTERFERE
    u16           freqSwitchMode:1;
    u16           meas_flag:1;
#endif

    u8             measL1_n3;
    u8             measL1_n4;
    u32           tbs_size[2];///<<<n-3>>>

    u8             rv[2]; //rv for two tb
    u8             ta_frame;
    u8             ta_subframe;
    u8             ctrl_bw_index;
    /********************************* AT CONFIG **********************************/
    u32           measmentReportBitmap;//update by at
    u32           pduStatBitmap;//update by at

    u16           measRptInterval;
    u16           pduStatInterval;

    u8             next_report_subframe; //update after measreport send
    u8             next_report_frame; //update after measreport send
    u16           next_report_superframe; //update after measreport send

    //todo stat report by dsp
    u8             next_stat_subframe; //update after measreport send
    u8             next_stat_frame; //update after measreport send
    u16           next_stat_superframe; //update after measreport send

    s16           pschPwr;
    u16           TaVal;

    u8            singleNode_special_psch_nodeIdx;
    afcConfig_t afc_config;
    IF_PUSCH_CFG_S stIFPUSCHCfg;//PEND 1MSfor write fpga
    u8            ctrl_kind_n4;   ///< control-cell kind for n-4 (1=FI, 2=normal control, 3=ARQ-only)
}l1c_t;

extern l1c_t l1c;

#endif
