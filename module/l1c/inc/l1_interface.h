/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef L1_INTERFACE_H_
#define L1_INTERFACE_H_
#include   <os_porting.h>
#include   "tx_api.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "utilities_def.h"
#include "Global_Macro.h"
#include "l1c_common.h"
#include "l1drv.h"

////////////////////////////////////////////////////////////////////////////////////////////////
/*MSG TYPE BETWEEN L1C AND PHY (DSP FPGA)*/
enum l1api_msg_type {
    ENUM_L1API_START_RQUEST = 0x02,//L1C->DSP
    //ENUM_L1API_START_RESPONSE = 0X03,//??
    ENUM_L1API_CONFIG_REQUEST = 0x04,//L1C->DSP
    //ENUM_L1API_CONFIG_RESPONSE = 0X05,
    ENUM_L1API_STOP_REQUEST = 0X08,//L1C->DSP
    //ENUM_L1API_STOP_RESPONSE= 0X09,

    ENUM_L1API_CALI_CMD_RQUEST      = 0x40,
     ENUM_L1API_CALI_CMD_RSP         = 0x41,
    
    ENUM_L1API_SUBFRAME_REQUEST = 0X80,//L1C->FPGA
    //ENUM_L1API_SUBFRAME_RESPONSE = 0X81,
    ENUM_L1API_UE_RX_INDICATION = 0X8A,//DSP->L1C, FPGA->L1C
    ENUM_L1API_PHYINFO_INDICATION = 0X8B,//DSP->L1C,
    ENUM_L1API_NO_INFO = 0XFF
};

////////////////////////////////////////////////////////////////////////////////////////////////
/*ENUM_L1API_CONFIG_REQUEST use TLV send to DSP, TYPE*/
typedef enum {
    // global config
    ENUM_TLV_ZERO,
    ENUM_TLV_CHANNEL_CONTROL,
    ENUM_TLV_NODE_SPECIFIC_CONFIG,
    ENUM_TLV_NODE_SEARCH_CONTROL,   ///ENUM_TLV_CS_RX_CONFIG 
    ENUM_TLV_SSB_TX_CONFIG,         ///PSS/SSS/PBCH TX
    ENUM_TLV_TIME_ADJ_CONFIG,
    ENUM_TLV_DATA_RX_CONFIG,
    ENUM_TLV_PCCH_TX_CONFIG,    // tx config
    ENUM_TLV_SUBFRAME_STRUCTURE,        // indicate DSP subframetype every sf
    ENUM_TLV_LOG_LEVEL,        // dsploglevel    
    ENUM_TLV_TEST_PARAM,        // testparameter
    ENUM_TLV_RF_CONFIG,
    ENUM_TLV_GAIN_TABLE_CONFIG0,
    ENUM_TLV_GAIN_TABLE_CONFIG1,
//#ifdef ANTI_INTERFERE	
    ENUM_TLV_FAST_LOCK_CONFIG,      //14
    ENUM_TLV_INTF_INIT_CONFIG,      //15
    //ENUM_TLV_INTF_DETECT_CONFIG,      //16
    //ENUM_TLV_INTF_DECISION,
    ENUM_TLV_INTF_DECISION,
    ENUM_TLV_TX_POWER_CTRL_CONFIG,
    ENUM_TLV_DSP_RESET_CONFIG,   //18
//#endif
    ENUM_TLV_LAST
}node_tlv_type_t;

////////////////////////////////////////////////////////////////////////////////////////////////
typedef enum { /* this is message type in NODE_RX.indication from DSP*/
    ENUM_IND_START                                   = 0x7F,
    ENUM_IND_START_CONFIRM                           = 0x80,
    ENUM_IND_NODE_INFO                               = 0x81,
    ENUM_IND_SFN_SF_REPORT                           = 0x84,
    ENUM_IND_NODE_SEARCH_STOP_CONFIRM                = 0x85,
    ENUM_IND_MEASUREMENT_REPORT                      = 0x87,    ///report every PSCH RX time
    ENUM_IND_RF_STATUS                               = 0x88,
    ENUM_IND_NODE_SYN_STATUS                         = 0x89,
    ENUM_IND_PHY_ERROR_REPORT                        = 0x8a,
    ENUM_IND_HARQ_ACK_LOST                           = 0x8b,
#ifdef ANTI_INTERFERE	
    ENUM_IND_RESET_READY_INDICATION                  = 0x8c,
    ENUM_IND_INTF_DECISION_FEEDBACK                  = 0x8d,    // init detect feedback 
#endif
#ifdef COEXIST_OPTI_EN
    ENUM_IND_COEXIST_MASTER_TIMING                   = 0x8e,
#endif
    ENUM_RX_LAST
} rx_ind_msg_type_t;

typedef struct {
    const unsigned char type;       /*TLV type*/
    const unsigned char tag;        /*TLV tag*/
    const unsigned short length;    /*TLV length*/
    unsigned char flag;             /*Need config flag*/
    void* data;                     /*Pointer to Data Structure*/
}node_sys_param_t;

////////////////////////////////////////////////////////////////////////////////////////////////
/*following struct used by L1C to send config to dsp*/
typedef struct {
    unsigned char mode_control; // Mode Control 0: DETACHED , 1: DL_SYNCHRONIZED  2:DL_UL_SYNCHRONIZED. 4: TBD. 7:invalid
    unsigned char detach_cause; // notify the cause for putting DSP into DETACH mode. 0:NO_REASON(no need to reset Tx FPGA)  1:UMAC_RA_FAILURE(need to reset Tx FPGA)
    unsigned char HARQ_monitor; // bit[5:0]:HARQ maximum process number 0~63 (0x3F) bit[7]:HARQ Flag  0:disable  1:enable (0/1)
    unsigned char nw_type;
}channel_control_tlv_t;

typedef struct {
    unsigned char node_category;       // UE category 1,2,3,4,5
    unsigned char ante_bitmap_rx:2;   // Rx antennas 00b,01b,10b,11b.
    unsigned char ante_bitmap_tx:2;   // Tx antennas 00b,01b,10b,11b.
    unsigned char reserve:4;
    unsigned char tx_bw;              // enum{25prb,50prb,100prb}
    unsigned char nodeid;              // same as pci
    
    unsigned char agc_ref;             // for at debug
    unsigned char networkId;     
    unsigned short tx_power;        // init txpower
    
    unsigned int  afc_calibration;   // for dsp configs

    unsigned char ctrl_bw;      // enum{5Mhz,10Mhz,20Mhz}    
    unsigned char reserved[3];
}node_specific_config_tlv_t;


#ifdef ANTI_INTERFERE	
typedef struct {
    unsigned char   ns_flag;    // 0: NODE_SEARCH_START 1: NODE_SEARCH_STOP
    unsigned char   ns_type;    // 0: NS_INIT_SEARCH, 1: NS_SPECIFIED_DETECTION. 2: NS_SPECIFIED_SEARCH, 3: NS_DETECTION
    unsigned char   carr_freq_idx;
    unsigned char   node_num;//todo ????
    unsigned char   phy_nodeid[32];//todo ????
}node_search_control_tlv_t;

typedef struct {
    unsigned char  ssb_flag;
    unsigned char  tx_bw;
    unsigned char  node_type;
    unsigned char  nodeid;
    
    unsigned char  carr_freq_idx;
    unsigned char  target_frame;
    unsigned char  target_subframe;
#ifdef COEXIST_OPTI_EN
	unsigned char sync_state; // 0: not sync 1:sync
#else
    unsigned char  reserved;
#endif
}ssb_tx_config_tlv_t;///???
#else
typedef struct {
    unsigned char   ns_flag;    // 0: NODE_SEARCH_START 1: NODE_SEARCH_STOP
    unsigned char   ns_type;    // 0: NS_INIT_SEARCH, 1: NS_SPECIFIED_DETECTION. 2: NS_SPECIFIED_SEARCH, 3: NS_DETECTION
    unsigned char   reserved0[2];

    unsigned int    carr_freq; //  Khz
    
    unsigned char   node_num;//todo ????
    unsigned char   reserved[3];
    
    unsigned char   phy_nodeid[32];//todo ????
}node_search_control_tlv_t;

typedef struct {
    unsigned char   ssb_flag;
    unsigned char   tx_bw;
    unsigned char   node_type;
    unsigned char   nodeid;
    
    unsigned int  carr_freq;
    
    unsigned char  target_frame;
    unsigned char   target_subframe;
#ifdef COEXIST_OPTI_EN
	unsigned char sync_state;// 0: not sync 1:sync
	unsigned char reserved0;
#else
	unsigned char reserved[2];
#endif


}ssb_tx_config_tlv_t;///???
#endif

#ifndef COEXIST_OPTI_EN
typedef struct{    
    short ta;     //-30720:30720, Positive means Postpone, Negative means advance,     
    unsigned char flag; // 0: disable  // 1: enable   
    unsigned char reserved;
} timing_adj_config_tlv_t;
#else
typedef struct
{
    int ta;
    unsigned char flag;
    unsigned char type;
	signed   char sfn;
    unsigned char rsv;
} timing_adj_config_tlv_t;
#endif

typedef struct
{
    unsigned char target_fn;    //0...31
    unsigned char target_sfn;   //0...9
    unsigned char subframe_data_type;   //0:NW subframe with PBCH 1:control subframe 2:data subframe 3: sf0 with msg3
    //unsigned char frame_structure_type; //0...7 255:invalid_value
    unsigned char source_node_id;           //the source node ID of data
    
    short rx_window_ta;         //dsp rx window calc by nw
    unsigned char pa;               // P_A  {dB-6, dB-4dot77, dB-3, dB-1dot77, dB0, dB1, dB2, dB3 } default:4
    unsigned char pb;               // P_B : 0..3
}data_rx_config_tlv_t;

typedef struct
{
    unsigned char frame;    //0...31
    unsigned char subframe;   //0...9
    unsigned char reserved[2];
}reset_sfn_tlv_t;

typedef enum {
    DETACH_CAUSE_NO_REASON = 0,    //no need to reset Tx FPGA
    DETACH_CAUSE_UMAC_RA_FAILURE,  //need to reset Tx FPGA
}HL_DETACH_CAUSE_ENUM;


/* typedef enum{
    ONE_GP_WITH_AGC = 0,
    ONE_GP_WITHOUT_AGC = 1,
    TWO_GP_WITH_AGC = 2,
    TWO_GP_WITHOUT_AGC = 3,
    SIX_GP_WITH_AGC = 4,
    SIX_GP_WITHOUT_AGC = 5,
    ZERO_GP_WITH_AGC = 6,
    ZERO_GP_WITHOUT_AGC = 7
} SfStructureType;*/
typedef struct {
    unsigned char subframe_structure_type; //0...7   255:invalid_value
    unsigned char subframe_tr_type;   // 0: NO tx/rx   1: RX   2: TX   3:MEASMENT
    unsigned char target_frame;         // 0...31
    unsigned char target_subframe;    // 0...9
    unsigned short target_supframe;
    unsigned char  rsv0[2];
#ifdef ANTI_INTERFERE
    unsigned char carr_freq_idx;
    unsigned char meas_subframe_idx;  
    unsigned char meas_type; // 0: nw scheduled, 1: l1 scheduled  
    unsigned char rsv1;
#endif
}subframe_structure_type_tlv_t;//n-4 in l1c

typedef struct{
    unsigned char DCIType; // DCI Type: 0-DCIR1(for ctrl); 1-DCIR2(for data); 2-DCISpec(for harq)
    unsigned char RAHeader; //: 0-type0; 1-type2 (only valid for dci-R, DCIS always use type2)
    unsigned char VRBFlag; // 0-Localized and 1-Distributed (only valid for ra type2)
    unsigned char NgapInd; // 0-gap1 and 1-gap2(only valid for ra type2)
    
    unsigned int RbBitMap; // for type0(only valid for ra type0)
    
    unsigned short RbStart; // for type2(only valid for ra type2)
    unsigned short RbLen; // for type2(only valid for ra type2)
    
    unsigned char DAI; // Downlink Assignment Index
    unsigned char HARQID; // harq proc id (when dci-r2 with 2 tb valid, 2 harqid is HARQID & HARQID+1)
    unsigned char MCSTB0; // MCS indicator for TB0
    unsigned char MCSTB1; // MCS indicator for TB1 (only valid for dci-R2)
    unsigned char NDITB0; // New data indicator for TB0 (only valid for dci-R)
    unsigned char NDITB1; // New data indicator for TB1 (only valid for dci-R2)
    unsigned char RVTB0; // Redundancy version for TB0 (only valid for dci-R)
    unsigned char RVTB1; // Redundancy version for TB1 (only valid for dci-R2)
} dci_para_tlv_t;

/*PCCH/PSCH tx config*/
typedef struct{
    unsigned char target_sfn; // 0...31
    unsigned char target_subf; // 0...9
    unsigned char dci_num; // most 2 dci
    unsigned char rsv;
    
    unsigned int pschtx_power;//to do
    
    dci_para_tlv_t dci_para[2];
} pcch_tx_config_tlv_t;


typedef struct{    
    unsigned char GLMOD_level;    
    unsigned char DLMOD_level;    
    unsigned char HLMOD_level;    
    unsigned char ULMOD_level;    
    unsigned char CSMOD_level;    
    unsigned char MEAMOD_level;    
    unsigned char RFMOD_level;    
    unsigned char TESTMOD_level;
} dsp_log_cfg_tlv_t;

typedef struct{    
    unsigned int parameter[10];
} dsp_testpara_tlv_t;


typedef struct{    
    unsigned short u16RFPlatform;    //0:ultra 1:7100 7035-1B 2t2r 2: 7100-2Band 3:7035-gain block 2t2r 4:7035-gain block 1t2r
    unsigned short u16CalibrationFlag;        
    
    unsigned short u16AfcSlop;    
    unsigned short u16AfcInitCtrlWord;    
    
    rx_gainOffset_t stRxGainOffset;    
    RF_IQAJUST_STRU astIQAjustConfig[MAX_TX_ANT_NUM];    
    RF_POWERADJUST_STRU stPowerAjustConfig;    
}
dsp_rf_cfg_tlv_t;


typedef struct
{
    RF_Gain_SubTable stGainSubTable[RF_FULL_GAIN_TABLE];
}dsp_gain_tbl_tlv_t;

// #ifdef ANTI_INTERFERE	
typedef struct
{
    unsigned int initChanFreq;   // uint:KHz

    unsigned char chanNum;      // 128/96/64/32/16/1
    unsigned char chanInterval; // 0:180KHz, 1:360KHz, 2:900KHz, 3:1.8MHz
    unsigned char maxDataBW;    // 0:5M 1:10M 2:20M
    unsigned char hopBW;        // 0:5M 1:10M 2:20M

    unsigned char chanMask[16]; // the highest bit of the first bit corresponds to channel 0
                                // the second highest bit corresponds to channel 1,and so on
                                // for each bit, 1:valid, 0:invalid

} fast_lock_tlv_t;

typedef struct
{
    unsigned char intfDetMode;       // 0: Master initial detection, 1: Slave initial detection, >=2: Traffic detection
    unsigned char detProcMode;       // 0: max-hold, 1: average, 2: latest
    unsigned char detCycNum;         // =2^( dectCycNum) interference detect times
    unsigned char rsv;// one frequency = one time

    unsigned char hop_freq[8];      // hop frequency for MIB & beacon
} intf_init_cfg_tlv_t;
// new add for interf
/*typedef struct
{
    unsigned char target_sfn;       // 0...31
    unsigned char target_subf;      // 0...9   //n+2
    unsigned char detPriodIdx;      // this is the period number in 2^( dectCycNum)
    unsigned char measSubfIdxInOnePeriod;      // one period meas may need some meas subframes(freqnum/6 20M: 1subf 10M:2subfs 5M:4subfs)
                                    // measSubfIdx = current subframe is the N'th subfram in one period(in 1/2/4 )
                                    // value 0/0~1/0~3

    unsigned char freq_num;         // current intf detect freq num 0-6
    unsigned char rsv;
    unsigned char freq_list[6];     // freq index in RF calibration TLV or freq(KHz)

} intf_detect_cfg_tlv_t;*/
// new add for interf
typedef struct{
    unsigned char intf_dec_fb;      // 0: nothing 1:need decion feedback
    unsigned char chansel_threshold;// channel select threshold default:4->2dB  0:0dB;1:0.5dB;2:1dB;3:1.5dB;4:2dB
    unsigned char rsv[2];
} intf_get_intf_dec_tlv_t;

// #endif
typedef struct{    
    unsigned char ctrl_type;        // 0:adjust snr     1:set tx attenuation absolute value  2: power boost    
    char adjust_txPwr_dB;    
    unsigned char boostFlag;       // 0:normal     1:boost    
    unsigned char rsv;
} tx_power_ctrl_tlv_t;

////////////////////////////////////////////////////////////////////////////////////////////////
/*this struct is Data PDU subheader send to FPGA, refer to <son encoding>, this struct must 64 byte align*/
typedef struct {
    ///0
    unsigned short seg_cd_blk_b4_tb_enc;//Segmented code block size (unit: bits) before Turbo encoding
    unsigned char nb_dmy_bits;//Number of dummy bits padded in sub-block interleaving
    unsigned char nb_code_blks;//Number of code blocks segmented in this PUSCH transmission
    ///1
    unsigned short param2_tb_cd_int_il;//(2 * f2) mod K
    unsigned short param1_tb_cd_int_il;//(f1 + f2) mod K
    ///2
    unsigned int push_e_bitmap;//code block's index map of E. 0: E0, 1: E1
    ///3
    unsigned int push_e0e1;//E0 = NL * Qm * floor(G' / C);E1 = NL * Qm * ceil(G' / C)
    ///4
    unsigned char mod_scheme;//Modulation scheme
    unsigned char num_sym;//not used
    unsigned short rt_mat_st_position;//The starting position in circular buffer for bit selection.
    ///5
    unsigned int prb_bitmap0;// bitmap 0,1,2,3 is for slot 0.
    ///6
    unsigned int prb_bitmap1;
    ///7
    unsigned int size_of_tb;//The size of TB (unit Byte)
    ///8
    unsigned short ncb0;//soft_buffer_size_cb0
    unsigned short ncb1;//soft_buffer_size_cb1
    ///9
    unsigned int prb_bitmap2;
    ///10
    unsigned int prb_bitmap3;//the hign 4 prb of slot 0
    ///11     bitmap 4,5,6,7 for slot1
    unsigned int prb_bitmap4;
    ///12
    unsigned int prb_bitmap5;
    ///13
    unsigned int prb_bitmap6;
    ///14
    unsigned int prb_bitmap7;//the hign 4 prb of slot 1
    ///15
    unsigned char reserved_5[4];
}subframe_config_t;

//DSP api header
typedef struct {
    unsigned char msg_type_id;
    unsigned char reserved;
    unsigned short length;//include sub_msg_header_t, not include api_msg_header_t
}api_msg_header_t;

typedef struct {
    unsigned char sub_msgtype;
    unsigned char sf;
    unsigned short sfn;
}sub_msg_header_t;

typedef struct {
    unsigned short length;//not include fpga_api_msg_header_t length
    unsigned char reserved;
    unsigned char msg_type_id;
}fpga_api_msg_header_t;

typedef enum {
    TRACE_CHENNEL_TO_UART     = 0,
    TRACE_CHANNEL_TO_PS       = 1,
    TRACE_CHANNEL_TO_UART_PS  = 2,
    TRACE_CHANNEL_INVALID
}TRACE_CHANNEL_TYPE_ENUM;

typedef struct
{
    unsigned char logChannelType;   //TRACE_CHANNEL_TYPE_ENUM
    unsigned char bandwidth;        //: 5M, 10M, 20M
    char rsv[2];
} l1c_request_msg_start_t;


/************* following struct is NODE_RX.indication message content from DSP **************/
typedef struct {
    unsigned char node_category;
    unsigned char reserved;
    unsigned short version_number[5];
}rxind_start_confirm_t;

typedef struct 
{
    //pbch mib 20bits start
    unsigned int bandwidth:2;//bandwidth: enum(5M,100M,20M)
    unsigned int sfn:5;//0~31
    unsigned int nodetype:3;//enum('centralNode', 'normalNode', 'relayNode', 'flexNode',...)
    unsigned int networkid:8;
	unsigned int syncState: 1;  //0: not sync   1:sync
    unsigned int mibrsv:1;
    //pbch mib 20bits end
    unsigned int rsv:12;
}son_mib_field_t;

typedef struct {
    unsigned short pci;//node id info
    short freqoffset;//hz
    int   celltiming;//Ts  //rxWinStart

    unsigned char  pbch_crc;     // NOT CHECK NOW 1:CRC_SUCCESS, 0:CRC_FAILURE 
    unsigned char  ant_num;
    unsigned char  norm_rssi;
    unsigned char  norm_noise;

    son_mib_field_t mib_field;
}node_info_t;

typedef struct {
    u8 node_num;//dsp will reprot 0 if no valid SSB decoded
    unsigned char  cs_type; //0: CS_INIT_SEARCH , 1:CS_SPECIFIED_MEAS 2:CS_SPECIFIED_SEARCH, 3:CS_NEIGHBOR_SEARCH
    unsigned char rsv[2];
    node_info_t nodeinfo[MAX_NODE_INFO_NUM];
}rxind_nodeinfo_t;


//DSP REPORT SUPERFN FN & SFN EVERY SFN AFTER DL SYNC
typedef struct {
    unsigned char frame;
    unsigned char subframe;
    unsigned short superframe;
}rxind_sfn_sf_report_t;

typedef struct {
    unsigned char result;
    unsigned char reserved[3];
}rxind_nodesearch_stop_confirm_t;

typedef struct {    
    unsigned char      nodeId;   
    unsigned char      frame;    
    unsigned char      subframe;    
    measure_bitmap_t      itemBitmap;    
    unsigned char      cqi;    
    unsigned char      ri;
/*
    short     snr;//Q(16.2)
    short     rsrp;//Q(16.2)
    short     rssi;//Q(16.2)
*/
    short     snr;//Q(16.2)
    short     snr0;//Q(16.2)
    short     snr1;//Q(16.2)

    short     rsrp;//Q(16.2)
    short     rsrp0;//Q(16.2)
    short     rsrp1;//Q(16.2)

    short     rssi0;//Q(16.2)
    short     rssi1;//Q(16.2)

    short              rxWinAdj;
    unsigned char  mcs_tb1;
    unsigned char  mcs_tb2;
    unsigned char  agc;        // min AGC value across two RX antennas
    unsigned char  rsv1;
}rxind_meas_report_t;

typedef enum {
    RF_CLODED = 0,
    RF_OPENED = 1,
    RF_CONFIG= 2,
    RF_CONFIG_GAIN = 3,
}rf_config_result;

typedef enum{
    RF_PLATFORM_ZYNQ_ULTRA = 0,
    RF_PLATFORM_ZYNQ_7100_2_Band = 1,  // 7100 green
    RF_PLATFORM_ZYNQ_7100_1_Band = 2,  // 7100 black default 
    RF_PLATFORM_ZYNQ_7035_GAINBLOCK_1_Band = 3,  // 7035
    RF_PLATFORM_ZYNQ_7035_1T2R_GAINBLOCK_1_Band = 4,
    RF_PLATFORM_ZYNQ_MAX,  // maxed-out
    RF_PLATFORM_INVALID = 0xFF
} RF_PLATFORM_ENUM;

typedef struct {
    unsigned char rf_state_check_confirm; //
#ifdef ANTI_INTERFERE
    unsigned char fast_lock_done;
    unsigned char reserved[2];
#else
    unsigned char reserved[3];
#endif
}rxind_rf_state_check_confirm_t;

typedef struct {
    unsigned char result;  ///0:sync.1:out of sync,
    unsigned char node_id;
    unsigned char sfn;
    unsigned char sf;
}rxind_node_syn_status_t;

typedef struct {
    unsigned char sfn;
    unsigned char sf;
    unsigned char reason_code;
    unsigned char tlv_tag; // The TLV tag number that causes configuration error. 
}rxind_phy_error_report_t;

typedef struct {
    unsigned char node_id; ///source nodeid
    unsigned char harqid0;
    unsigned char harqid1;
    unsigned char reserved;
}rxind_harq_ack_lost_t;

#ifdef ANTI_INTERFERE	
typedef struct {
    unsigned char reasonCode;   // interference effective code  0: effective  >=1 error
    unsigned char feedbackType; // 0: Master initial detection, 1: Slave initial detection, >=2: Traffic detection
    unsigned char channelSelected; // effective channel index   0<= channelSelected <= chanNum
    unsigned char bwSelected;       // 0:5M  1:10M  2:20M   effective value:bwSelected <=maxDataBW

    unsigned char prbMask[7];       // effective prb  0:invalid 1:valid   1bit=1RB
    unsigned char mcs;  // init mcs

    unsigned char dwellChanOrder[8]; //The flag for sorting the dwelled channels only for normal node
    signed short rssilist[13];
    unsigned char rsv;
}rxind_intf_decision_feedback_t;
#endif
#ifdef COEXIST_OPTI_EN
typedef struct {
    unsigned char  type;     // 0: INIT_SEARCH, 1: SPECIFIED_MEAS
    signed   char  rootsfn;  // -31~31 only init search result valid
    unsigned char  rsv[2];
    s32          roottiming;// -307200:307200
}rxind_coexist_nb_timing_t;
#endif
///////////////////////////////////////////////////////////////////////////////////////////////
/*this structure refer to <<TX DSP CONFIG REG>>*/
typedef struct {
    // 1
    unsigned short sfn;
    unsigned char fn;
    unsigned char sub_msg_type; // set to 00
    // 2
    unsigned short special_psch_offset;
    unsigned short special_psch_len;
    // 3,4,5
    unsigned char reserve[12];
    // 6
    unsigned short tb1_off;
    unsigned short tb1_len;
    // 7
    unsigned short tb2_off;
    unsigned short tb2_len;
    // 8~15
    unsigned char reserve1[32];
}psch_data_head_t;//node_rx.ind from fpga

typedef struct {
    unsigned short tlvNum;
    unsigned char tlvType[TLV_CFG_MAX_NUM];
}tlv_cfg_record_t;

////////////////////////////////////////////////////////////////////////////////////////////////

typedef struct {
    node_sys_param_t* curr_sys_config;
    rxind_start_confirm_t* curr_start_confirm;
    rxind_nodeinfo_t* curr_node_info;
    rxind_sfn_sf_report_t* curr_sf_report;
    rxind_nodesearch_stop_confirm_t* curr_nodeserach_stop_confirm;
    rxind_meas_report_t* curr_meas_report[2];
    rxind_rf_state_check_confirm_t* curr_rf_status_check_confirm;
    rxind_node_syn_status_t* curr_node_syn_status;
    rxind_phy_error_report_t* curr_phy_err_report;
    rxind_harq_ack_lost_t* curr_harq_ack_lost;
    subframe_config_t* curr_subframe_config[2]; // L1c send config and data to FPGA
#ifdef ANTI_INTERFERE
    rxind_intf_decision_feedback_t* curr_intf_decision_feedback;
#endif
#ifdef COEXIST_OPTI_EN
    rxind_coexist_nb_timing_t* curr_coexist_nb_timing;
#endif
}l1_param_t;

typedef struct {
    unsigned short mcsTx[2];
    unsigned short mcsRx[2];
}l1_mcs_statistic_t;

/* SIDB definition */
typedef struct {
    l1_param_t l1_param;
}sidb_t;

l1_param_t* get_l1_param(void);
sidb_t* get_sidb(void);
void checkMemConsistency(void* pSrc, u8 checkPointNo);
void checkMemConsistencyL12Dsp(void* pSrc, u8 checkPointNo);
int l1i_set_sys_param(node_tlv_type_t type, void* value, int flag);
//int l1i_get_sys_param2(node_tlv_type_t type, unsigned char** value);//get tlv config with out copy
int l1api_request_create(enum l1api_msg_type type, BUF_UNIT_S* buf_unit, int user_data_len);

extern node_sys_param_t node_config_tlv[];
extern tlv_cfg_record_t tlv_cfg_record;

#endif /* _L1_INTERFACE_H_ */
