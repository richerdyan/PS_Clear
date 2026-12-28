/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef PSINTERFACE_H
#define PSINTERFACE_H

#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include "data_type_def.h"
#include "utilities_def.h"
#include "tx_api.h"
#include "sysmem.h"
#include "sys_common.h"
#include "pl_log.h"

#ifdef DYNAMIC_SF_ALLOC
#include "nw_resource_grant.h"
#endif // DYNAMIC_SF_ALLOC

#ifdef WIN32
#ifndef PC_TEST
#define PC_TEST
#endif // PC_TEST
#endif //WIN32

typedef enum
{
    BEGIN_MESSAGE = 0x00,/*0*/

    TIMER_EXPIRY_MSG = 0x01, // timer expired, send msg to the module invoke the timer
    SUBFRAME_TIMING_HEARTBEAT = 0x03,   //heartbeat of every subframe 

    APP_L1C_START_REQUEST = 0x10,
    APP_TX_NEW_DATA_TX_REQUEST,
    APP_L1C_PS_DEFAULT_CONFIG,
    APP_TX_DATA_SDU_SEND_REQ,
    APP_NW_NODE_PARAM_CONFIG,
    APP_TX_UM_DATA_AUTOGEN_TIMER,
    APP_TX_AM_DATA_AUTOGEN_TIMER,
    APP_L1C_DSPLOG_CONFIG,
    APP_L1C_DSP_PRIVATE_REG_CONFIG,
    APP_L1C_START_CHANQUALITY_STATISTICS,
    APP_L1C_START_PDU_RECV_STATISTICS,
    APP_L1C_SET_FIX_MCS,
    APP_L1C_SET_FIX_POWER,
    APP_TX_WHITE_BOX_RESET_MAC,
    APP_TXMACDATA_WHITE_BOX_RESET_MAC,


    NW_L1C_NODE_SEARCH_START = 0x20, //start CS, both initial and SPECIFIED CS
    //NW_L1C_RAR_IND,///to do del
    NW_L1C_JOIN_IN_NW_SUCC,//NW notice L1C local node has join in as normal node
    NW_L1C_TA_ADJUST_IND,
    NW_L1C_START_BEACON_TX_IND,
    NW_L1C_SUPERFRAME_NO_UPDATA_REQ,
#ifdef ANTI_INTERFERE    
    NW_L1C_INTERFERENCE_DETECT,
#endif    
    NW_APP_NODE_PARAM_CONFIG_RESULT,  //report config result
    NW_APP_JOIN_IN_NW_SUCC,
    NW_L1C_GET_INTF_DECISION,
#ifdef COEXIST_OPTI_EN
	NW_L1C_SYNC_WITH_ROOT,
#endif    
    TX_NW_DATA_BYTE_DEMAND_REQ = 0x40,   //txMac requests sf resource from nw
    TX_NW_DATA_BYTE_TX_FINISH,  //txmac 
    TX_NW_MTC_NODE_CONGESTIION_IND, //txmac 
    TX_NW_SF_REQ,
    TX_NW_SF_TX_FINISH,


    L1C_APP_DSP_STARTED = 0x60,
    L1C_APP_ERROR_REPORT,
    L1C_NW_NODE_INFO_RECEIVED,//after DSP  get PBCH, report neigbor
    L1C_RX_SF_RX_IND,//L1c get rx data, send PDUs to RXMAC
    L1C_NW_MEASUREMENT_REPORT,//send prsync info to NW
    L1C_NW_RETX_PDU_DEMAND,
    //L1C_NW_PDUNUM_RETX_FINISH, //send msg to notice NW  retx payload. becon,control do not need send,
    L1C_NW_TA_REPORT_IND,//to do : del
    L1C_TX_SF_TX_IND, //L1C send subframe TX indication to notice TXMAC prepare new txdata
    L1C_NW_SYS_POWER_ON,//L1C notice  NW power on after dsp started
    L1C_NW_CHANNEL_QUALITY_REPORT,
    L1C_APP_CHANNEL_QUALITY_REPORT,  //L1C send channel quality report to APP
    L1C_APP_PDU_RECV_STAT_REPORT,    //L1C send pdu recv statistic report to APP
    L1C_TXMAC_TTI_IND,
    L1C_TXMACDATA_SDU_LONG_HDL_IND,
    L1C_TXMACDATA_SDU_SHORT_HDL_IND,
#ifdef DYN_SF_SCHDL
	L1C_MAC_RETX_PDU_DEMAND,
#endif
#ifdef ANTI_INTERFERE
    L1C_NW_INTEFERENCE_DESION_FEEDBACK,
#endif

    RX_NW_BEACON_RX_IND = 0x80,
    RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND,
    RX_NW_JOIN_IN_NW_REQUEST_RX_IND,
    RX_NW_JOIN_IN_NW_CONFIRM_RX_IND,
    RX_NW_BANDWIDTH_GRANT_RX_IND,
    RX_NW_RANDOM_ACCESS_REQUEST_RX_IND,
    RX_NW_BANDWIDTH_REQUEST_RX_IND,
    RX_NW_BANDWIDTH_CONFIRM_RX_IND,
    RX_NW_BANDWIDTH_USED_UPD_RX_IND,
    RX_NW_FATHER_LOST_UPDATE_IND,
    RX_NW_FATHER_LOST_UPDATE_ACK_IND,
    RX_NW_MTC_NET_CONGESTIION_IND,
    RX_NW_MTC_ROUTE_NEGO_MSG,
#ifdef DYNAMIC_SF_ALLOC
    //newly defined frame information message for rx mac to Nw
    RX_NW_BANDWIDTH_FI_RX_IND,
#endif // DYNAMIC_SF_ALLOC

    RX_APP_SDU_RX_IND,
    RX_APP_UM_SDU_RX_IND,
    RX_APP_AM_SDU_RX_IND,
    //newly defined a message from rx mac to tx mac.
    RX_TX_ARQ_FEEDBACK_MSG,
    //newly defined  relay message for rx recieved data sdu to tx in mac
    RX_TX_DATA_RELAY_MSG,
    // 10ms mac internal timer
    MAC_PERIODIC_TIMER_ID,
    // tx mac dma finish message
    MAC_TX_DMA_FIN_EVENT,
    // tx mac dma finish message
    MAC_RX_DMA_FIN_EVENT,
    // tx mac arq report update event
    MAC_TX_ARQ_RPT_UPDATE_EVENT,
    //currently for timer definition. timer define below
    NW_TIMER_ID_START = 0x100,
    //to monitor join network confirmation message from peer node
    NW_W_JOIN_CONF_TIMER_ID,
    //to monitor  node search process from L1C 
    NW_NODE_SEARCH_TIMER_ID,
    //to mointor  beacon recv process from RX_MAC
    NW_RECV_BEACON_TIMER_ID,
    //to moinitor timing that msg1 deliver to TX_MAC.
    NW_W_ACC_TIMING_TIMER_ID,
    //to moinitor central node life cycle
    NW_BEA_MON_TIMER_ID,
    //a node to spend time to get a father 
    NW_FATHER_DECISIVE_TIMER_ID,
    //monitor flash mirror update
    NW_FLASH_MIRROR_MON_TIMER_ID,
    //this timer is used to simulate message from other layers to NW layer.
    NW_SIM_MSG_TIMER_ID,
    NW_TIME_CONSUME_STATS_TIME_ID,

    AT_CMD_ID_START = 0x120,
    AT_CMD_RCV_MSG_IND,

    //AT special command for APP control message --- APP_L1C_START_REQUEST
    AT_CMD_APP_L1C_START_REQUEST,
    //AT special command for APP control message --- APP_L1C_PS_DEFAULT_CONFIG
    AT_CMD_APP_L1C_PS_DEFAULT_CONFIG,
    //AT special command for APP control message --- APP_NW_NODE_PARAM_CONFIG
    AT_CMD_APP_NW_NODE_PARAM_CONFIG,
    //AT special command for APP control message --- APP_TX_NEW_DATA_TX_REQUEST
    AT_CMD_APP_TX_NEW_DATA_TX_REQUEST,
    //at command of starting peak measurement mode
    AT_CMD_START_THROUGHTPUT_MODE,
    //at command of starting sdu receiving statistics
    AT_CMD_START_SDURECV_STATISTICS,  
    //sdu receiving statistic timer expired
    AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED,
    //at command of starting max throughput measurement mode
    AT_CMD_START_THROUGHPUTMODE,
    //at command of SCFG --- AT+SCFG
    AT_CMD_SCFG,
    //at command of starting channel quality statistics
    AT_CMD_START_CHANQUALITY_STATISTICS,
    //at command of starting pdu receiving statistics
    AT_CMD_START_PDU_RECV_STATISTICS,
    //at command of setting fix mcs
    AT_CMD_SET_FIX_MCS,
    AT_CMD_SET_FIX_POWER,

    NVM_MSG_ID_START = 0x140,
    NVM_WRITE_MSG_ID,
    NVM_COPY_MSG_ID,

    /* NW timer: elected root periodically yields for a wide (cs_type=0) listen */
    NW_ROOT_PROBE_TIMER_ID,

    MODULE_MSG_INVALID
}module_messages;

typedef enum {
    NO_TB_FOR_DCIR,
    TB0_FOR_DCIR,
    TB1_FOR_DCIR,
    TWO_TB_FOR_DCIR
}TB_MASK_FOR_DCI_R;

#define MEAS_REPORT_BUFF_SIZE    3

/*this struct is for message L1C_APP_ERROR_REPORT*/
typedef struct
{
    u8  errorCode;
    u8  reserve[3];
}L1C_APP_ERROR_REPORT_MSG_S;

/*this struct is for message L1C_NW_RAR_IND
typedef struct
{
    u8      zczc;
    u8      msg_frame:5;
    u8      msg_subframe : 4;
    u8      temp_nodeid : 6;
    u8      msg3_tx_powver:4;
    u8      mcs : 4;
    u16     timeAdjust:12;
    u8      backoff_ind:4;
}L1C_NW_RAR_IND_MSG_S;*/

/*this struct is for message APP_NW_START_JOIN_IN_NW
typedef struct
{
    u8  networkId;
    u8  txPower;
    u8  frequency;
    u8  reserve;
}APP_NW_START_JOIN_IN_NW_MSG_S;*/

/*this struct is for message APP_L1C_PS_DEFAULT_CONFIG, to be update*/
typedef struct
{
    u8  bw_index;
    u8  node_id;
    u8  rx_ante_bitmap;
    u8  tx_ante_bitmap;
}APP_L1C_PS_DEFAULT_CONFIG_MSG_S;

/*this struct is for message APP_L1C_DSPLOG_CONFIG, to be update*/
typedef struct
{
    u8  dspLogLevel[DSP_MODULE_LAST];
}APP_L1C_DSPLOG_CONFIG_MSG_S;

/*this struct is for message APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S, to be update*/
typedef struct
{
    u32  dspPrivateReg[8];
}APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S;

/*this struct is for message APP_L1C_START_CHANQUALITY_STATISTICS*/
typedef struct
{
    u32  NodeIdMap;        //bitmap of source node id to statistic,0:close 1:open
    u16  minStatisticInterval; //min interval between continuous statistics,unit:ms
}APP_L1C_START_CHANQUALITY_STATISTICS_MSG_S;

/*this struct is for message APP_L1C_START_PDU_RECV_STATISTICS*/
typedef struct
{
    u32  NodeIdMap;            //bitmap of source node id to statistic,0:close 1:open
    u16  minStatisticInterval; //min interval between continuous statistics,unit:ms
}APP_L1C_START_PDU_RECV_STATISTICS_MSG_S;

/*this struct is for message APP_L1C_SET_FIX_MCS*/
typedef struct
{
    u8  fixMcsEnable : 1;   //0:disable 1:enable
    u8  fixMcsVal    : 5;   //fix mcs value
    u8  reserved     : 2;
}APP_L1C_SET_FIX_MCS_MSG_S;

/*this struct is for message APP_L1C_SET_FIX_POWER*/
typedef struct
{
    u8  fixPowerEnable;     //0:disable 1:enable
    u8  fixPowerVal;        //fix power value
    u8  reserved[2];
}APP_L1C_SET_FIX_POWER_MSG_S;


/*this struct is for message APP_NW_NODE_PARAM_CONFIG*/
typedef struct
{
    u32 nodeIdBit : 1;
    u32 nwTypeBit : 1;
    u32 nwIdBit : 1;
    u32 freqBandBit : 1;
    u32 bandwidthBit : 1;
    u32 txPowerBit : 1;
    u32 gapTypeBit : 1;
    u32 taSyncPerdBit : 1;
    u32 categoryBit : 1;
    u32 tx_ante_bit : 1;
    u32 rx_ante_bit : 1;    
    u32 reserved : 21;
    u32 freqBand;     //operation frequency band
    u16 txPower;      //tx power, in dbm
    u16 taSyncPerd;   //  
    u8  nodeId;       //local node id
    u8  nwType;       //Pdu header: nwtype
    u8  nwId;         //network id
    u8  bw;         //bandwidth: 5M, 10M, 20M
    u8  gapType;      //gap type, 1->1 gap ofdm sym; 2->2 gap ofdm syms; 3->6 gap ofdm syms    
    u8  category;
    u8  tx_ante_bitmap;
    u8  rx_ante_bitmap; 
}APP_NW_NODE_PARAM_CONFIG_MSG_S;

/*this struct is for message AT_CMD_APP_TX_NEW_DATA_TX_REQUEST*/
typedef struct
{
    u8  sduType : 2;  //0:TM  1:UM  2:AM  3:UM and AM
    u8  dataGenMethod : 3; //0: all zeros  1: all ones  2: incremented integers 3:PRB16
    u8  firstReserved : 3;
    u8  dstNodeId;
    u8  amUmRatio;    //ratio of AM and UM packet
    u8  packetNumPerSend; //sdu packet number to send in one sending period
    u16 sduLength;    //length of sdu packet, unit:byte
    u16 sendPeriod;   //interval time between continuous sending
    u16 sendNum;      //sdu packet number to send     
}AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S;


/*this struct is for message AT_CMD_START_SDURECV_STATISTICS*/
typedef struct
{
    u8  sduType : 2;  //0:TM  1:UM  2:AM  3:UM and AM
    u8  dataGenMethod : 3; //0: all zeros  1: all ones  2: incremented integers 3:PRB16
    u8  firsstReserved : 3;
    u8  srcNodeId;
    u16 sduLength;    //length of sdu packet, unit:byte
    u16 sendPeriod;   //interval time between continuous sending,unit：tick
    u16 statisticSduNum;      //sdu packet number to statistic     
}AT_CMD_START_SDURECV_STATISTICS_MSG_S;

/*this struct is for message AT_CMD_START_THROUGHPUTMODE*/
typedef struct
{
    u8  txOrRx : 1;  //0:tx  1:rx
    u8  startOrEnd: 1; //0:start 1:end
    u8  reserved: 6;
}AT_CMD_START_THROUGHPUTMODE_MSG_S;

/*this struct is for message AT_CMD_START_CHANQUALITY_STATISTICS*/
typedef struct
{
    u32  NodeIdMap;        //bitmap of source node id to statistic,0:close 1:open
    u16  minStatisticInterval; //min interval between continuous statistics,unit:ms
}AT_CMD_START_CHANQUALITY_STATISTICS_MSG_S;


/*this struct is for message AT_CMD_START_PDU_RECV_STATISTICS*/
typedef struct
{
    u32  NodeIdMap;            //bitmap of source node id to statistic,0:close 1:open
    u16  minStatisticInterval; //min interval between continuous statistics,unit:ms
}AT_CMD_START_PDU_RECV_STATISTICS_MSG_S;

/*this struct is for message AT_CMD_SET_FIX_MCS*/
typedef struct
{
    u8  fixMcsEnable : 1;   //0:disable 1:enable
    u8  fixMcsVal    : 5;   //fix mcs value
    u8  reserved     : 2;
}AT_CMD_SET_FIX_MCS_MSG_S;


/*this struct is for message APP_NW_NODE_PARAM_CONFIG*/
typedef struct
{
    u32 status;
}NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S;


/*this struct is for message NW_L1C_NODE_SEARCH_START*/
typedef struct
{
    u8  nodeSearchType;
    u8  networkId;
    u8  cause;//0: NORMAL RESET   1: ALL_NODES_LOST
    u8  reserve;
#ifndef ANTI_INTERFERE  
    u32  frequency;//kHz
#else
    u8  channo;
    u8  rsv[3];
#endif
}NW_L1C_NODE_SEARCH_START_MSG_S;

typedef struct
{
    u16 oldSupframe;
    u16 newSupframe;
    u32 oldRadioframe : 5;
    u32 newRadioframe : 5;
    u32 reason : 22;
}NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S;


/*this struct is for message L1C_NW_NODE_INFO_RECEIVED*/
typedef struct
{
    u8  bandwidth;
    u8  sfn_nodeid;//from pci
    u8  nodeType;
    u8  reserve;
    u8  rssi;
    u8  noise;
    s32 rxWinStart;
}NODE_INFO;

/*this struct is for message L1C_NW_NODE_INFO_MSG_S*/
typedef struct
{
    u8  nodenum;
    u8  cs_type; //0: CS_INIT_SEARCH , 1:CS_SPECIFIED_MEAS 2:CS_SPECIFIED_SEARCH, 3:CS_NEIGHBOR_SEARCH
#ifndef COEXIST_OPTI_EN
    u8  reserve[2];
#else
	s8  rootsfn;
	u8  rsv;
	s32 roottiming;
#endif
    NODE_INFO node[MAX_NODE_INFO_NUM];
}L1C_NW_NODE_INFO_MSG_S;


typedef struct {
    unsigned char  type;     // 0: INIT_SEARCH, 1: SPECIFIED_MEAS
    signed   char  rootsfn;  // -31~31 only init search result valid
    unsigned char  rsv[2];

    s32          roottiming;// -307200:307200

}coexist_nb_timing_t;


/*this struct is for message L1C_NW_MEASUREMENT_REPORT_S*/
typedef struct
{
    u8      nodeId;
    measure_bitmap_t      itemBitmap;
    u8      cqi;
    u8      ri;    
    s16      snr;
    s16     rsrp;
    s16      rssi;
    s16     rxWinAdj;
#ifdef COEXIST_OPTI_EN
	coexist_nb_timing_t sync_elem;
#endif
}L1C_NW_MEASUREMENT_REPORT_S;

typedef struct
{
    measure_bitmap_t     itemBitmap;
    u8      cqi;    
    u8      ri;    
    s16     snr;//Q(16.2)    
    s16     rsrp;//Q(16.2)    
    s16     rssi;//Q(16.2)
}channel_quality;

typedef struct
{
    measure_bitmap_t     itemBitmap;
    u8      cqi;    
    u8      ri;    
    s16     snr;//Q(16.2)    
    s16     rsrp;//Q(16.2)    
    s16     rssi;//Q(16.2)
    // for statistics
    short               snr0;//Q(16.2)    
    short               snr1;//Q(16.2)
    short               rsrp0;//Q(16.2)    
    short               rsrp1;//Q(16.2)    
    short               rssi0;//Q(16.2)    
    short               rssi1;//Q(16.2)
    u8                  agc; // min AGC value across two RX antennas
}channel_quality_detail;

typedef struct
{
    u32 nodeid_bitmap;
    channel_quality quality[MAX_NODE_NUM];
}L1C_APP_CHANNEL_QUALITY_REPORT_MSG_S;

typedef struct
{
    u32 nodeid_bitmap;
    s16 snr[MAX_NODE_NUM];
}L1C_NW_CHANNEL_QUALITY_REPORT_MSG_S;

/*this struct is for message L1C_NW_PDUNUM_RETX_FINISH*/
typedef struct
{
        u8    nodeId;           ///< destination node Id
        u8    rf;               //radio frame idx
        u8    sf;               //subframe idx
        u8   pduNum;          ///< number of pdu
}L1C_NW_PDUNUM_RETX_FINISH_MSG_S;

typedef struct
{
    u8 reasonCode;         ///< feedback code, 0: success, >=1:error
    u8 feedbackType;       ///< feedback type. 0:initial feedback of master node
                           ///<                1:initial feedback of slave node
                           //                  2: feedback in syn status
    u8 dwellChanOrder[8];  ///< dwell order of hop chans
    u8 chanSelected;       ///< selected chan
    u8 bwSelected;         ///< selected bw
    u8 prbMask[7];         ///< selected prb mask
    u8 mcs;                ///< selected initial mcs
}L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S;


typedef struct
{
    u16   initBler;  //Q(16.8)
    u16   retxBler; //Q(16.8)
    u32   throughput;//kbps
}pdu_recv_stat;

typedef struct
{
    u32 nodeid_bitmap;
    pdu_recv_stat stat[MAX_NODE_NUM];
}L1C_APP_PDU_RECV_STAT_REPORT_MSG_S;

/*this struct is for message TX_NW_DATA_BYTE_TX_FINISH*/
typedef struct
{
        u8    nodeId : 6;           ///< destination node Id
        u8    dataType : 2;      //0, data sdu; 1: signalling sdu 
        u8    rf;               //radio frame idx
        u8    sf;               //subframe idx
        u16   byteNum;          ///< number of byte (whole PDU)
        u16   dataByteNum;      ///< data SDU bytes in this PDU, ARQ feedback excluded
        u8    dataByteValid;    ///< 1: dataByteNum is valid (MAC filled it); 0: use byteNum
}TX_NW_DATA_BYTE_TX_FINISH_MSG_S;
#if 0
/*this struct is for message L1C_RX_SF_RX_IND*/
typedef struct
{
    u8  frame; //PHY DID NOT FILL THIS!!!!
    u8  subframe;
    u8  tb_num;  //this tb num is for data tb, special psch tb notcounter 
    u8  harqid;    // harq is handleed by L1C, no need to send to MAC, to del ?????
    u16  lengthTB1;
    u16  lengthTB2;
    u32* pPayloadTB1;
    u32* pPayloadTB2;
    u8* dmac_l1c_buffer_p;//only used for free 
}L1C_RX_SF_RX_IND_MSG_S;
#else
typedef struct
{
    u8  frame; //PHY DID NOT FILL THIS!!!!
    u8  subframe;
    u8  tb_num;  //this tb num is for data tb, special psch tb notcounter 
    u8  harqid;    // harq is handleed by L1C, no need to send to MAC, to del ?????
    u16  lengthTB1;
    u16  lengthTB2;
    u16  discardTB1;
    u16  discardTB2;    
    u32* pPayloadTB1;
    u32* pPayloadTB2;
    u8* dmac_l1c_buffer_p;//only used for free 
}L1C_RX_SF_RX_IND_MSG_S;
#endif
/*this struct is for message RX_NW_BEACON_RX_IND*/
typedef struct
{
    u8  nodeId;
    u8  reserve;
    u16  length;
    u32* pBeacon;
}RX_NW_BEACON_RX_IND_MSG_S;

typedef  struct meas_item
{
    s8 rssi;
    s8 snr;
    u8 cqi;
}meas_item_t;

typedef struct node_meas
{
    u8 node_id;
    meas_item_t item;
}node_meas_t;


/*this struct is for message TX_NW_NODE_CONGESTIION_IND*/
typedef struct
{
    u8    txSfNum;    
    u8    totalSfNum;
}TX_NW_NODE_CONGESTION_IND_MSG_S;


#define MAC_ADDR_LEN (6)

#pragma warning(push)
#pragma warning(disable:4200)

/*this struct is for message RX_NW_JOIN_IN_NW_REQUEST_RX_IND*/
typedef struct NW_JOIN_IN_NW_REQUEST_MSG_S {
    u32          tempfatherNodeId : 6;
    u32          temp_id : 6;
    u32          relay_father_node_id : 6;
    u32          acc_seq : 4;
#ifdef ANTI_INTERFERE
	u32 		 network_id : 8;	
	u32 		 reserved : 2;
#else
    u32          reserved : 10;
#endif
    u8          acc_node_addr[MAC_ADDR_LEN];
	u8          reserve[2];
	u32 	   rand_value;
#ifdef COEXIST_OPTI_EN
	u32         valid:1;
	u32         fram_offset:6;
    u32         offset_in_frame:20;
	u32         reserve2:5;
#endif	
#ifndef ANTI_INTERFERE  
    u8          onehop_bitmap[4];
    u8          neighbor_num;
    u8          reserved2[3];
    node_meas_t meas[0];
#else   
    u8 chan;    //channel number in cental freq.
    u8 bw;      // MAX frequency bandwidth. 0:5M 1:10M 2:20M
    u8 rsv[2];
    u8 prbMask[7];   //valid PRB pairs . 0: invalid 1:valid
    u8 mcs;
#endif
}NW_JOIN_IN_NW_REQUEST_MSG_S;

#pragma warning(pop)

/*this struct is for message RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND*/
typedef struct
{
    u8     fatherNodeId;
    u8     reserve;
    u8     nexthopid;
    u16    length;
    u32* pRAR;
}RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S;

/*this struct is for message NW_L1C_TA_ADJUST_IND*/
typedef struct//todo super frame?
{
    s16     timeAdjust;
    u8       targetFrame;
    u8       targetSubframe;
}NW_L1C_TA_ADJUST_IND_MSG_S;

#ifdef COEXIST_OPTI_EN
typedef struct
{
	s8 fram_offset;
	u8 reserved[3];
	s32 offset_in_frame;
}NW_L1C_SYNC_TO_ROOT_S;
#endif

/*this struct is for message NW_L1C_RAR_IND*/
typedef struct
{
    u8      zczc;
    u16     timeAdjust;
    u8      temp_nodeid;
    u8      rar_souceId;
    u8      msg3_tx_powver;
    u8      msg3_frame;
    u8      msg_subframe;
    u8      mcs;
    u8      backoff_ind;
}NW_L1C_RAR_IND_MSG_S;//todo del

/*this struct is for message NW_L1C_JOIN_IN_NW_SUCC*/
typedef struct
{
    u8      nodeid;
    u8      reserve;
    u8      acc_node_addr[MAC_ADDR_LEN];
    u32     ta;
}NW_L1C_JOIN_IN_NW_SUCC_MSG_S;

/*this struct is for message NW_L1C_START_BEACON_TX*/
typedef struct
{
    u8      nodeid;
    u8      frame;
    u8      mcs;
    u8      txpower;
}NW_L1C_START_BEACON_TX_MSG_S;

/*this struct is for message L1C_TX_SF_TX_IND*/
typedef struct
{
    u8    targetFrame;
    u8    targetSubframe;
    u8    targetNodeId;
    u8    pschDataType:2;//DATA/BEACON/CONTROL
    u8    tbBitmap :2;//indicate which tb can fill for new tx. 01:new tx fill to tb0, 10:new tx fill to tb1,11:new tx fill to tb1&tb0
    u8    pduBufferid:2;//indicte the buffer in ring buffer
    u8    reserve:2;//indicte the buffer in ring buffer 
    u8    reserve1[2];
    u16   maxTbSize;//indicate max tb size for one tb,currently 2 data tb have same 
    u8*   pduBuffer[2];//buffer adress to fill pdus of  tb0 & tb1
    u32  ttcNxtSfBorder;
    u8    dataOff;

}L1C_TX_SF_TX_IND_MSG_S;

/*this struct is for message RX_NW_JOIN_IN_NW_CONFIRM_RX_IND*/
typedef struct
{
    u8      nodeid;
    u8      relay_father_id:6;
    u8      reserve1:2;
#ifdef ANTI_INTERFERE
	u8		networkId;
	u8		reserve;  
#else
    u8      reserve[2];
#endif
    u8      acc_node_addr[MAC_ADDR_LEN];
    s16     ta;
    s16     father_ta_adj;      /* multi-hop sync: father's cumulated TA to centra */
    u8      father_clock_rank;  /* multi-hop sync: father's hop count to root */
    u8      reserve2;
	u32     rand_value;
	u32     master_clk;
	u32     offset;
}RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S;

typedef struct node_acc_info
{

	u8	acc_node_addr[MAC_ADDR_LEN];
	s16 ta;  //TA of target slave.
	u8  relay_father_id:6;
	u8  reserve2:2;
	u8  nodeid;   //appoint a nodeid to slave
	u8  reserve[2];
	u32 rand_value;
	s16 father_ta_adj;      /* multi-hop sync: father's cumulated TA to centra */
	u8  father_clock_rank;  /* multi-hop sync: father's layer (root=1, +1 per hop) */
	u8  reserve3;
}node_acc_info_t;
#pragma warning(push)
#pragma warning(disable:4200)
/*this struct is for message RX_NW_JOIN_IN_NW_CONFIRM_RX_IND*/
typedef struct
{
#ifdef ANTI_INTERFERE
	u8		networkId;
#else
    u8      reserve;
#endif
	u8      reserve2;
	u32     master_clk;
	u32     offset;
	u8      node_num;
	node_acc_info_t  acc_info[0];	
}RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_V2_S;
#pragma warning(pop)

/*this struct is for message NW_APP_JOIN_IN_NW_SUCC*/
typedef struct
{
    u8    nodeID : 6;
    u8    result : 2;
    u8    reserve;
}NW_APP_JOIN_IN_NW_SUCC_MSG_S;

/*this struct is for message NW_FATHER_LOST_UPDATE*/
typedef struct
{
    u8    clock_rank;
    u8    fatherid;
    u8    reserve[2];
    u32   idlist;
}NW_FATHER_LOST_UPDATE_S;

/*this struct is for message NW_FATHER_LOST_UPDATE_ACK*/
typedef struct 
{
    u8    clock_rank;
    u8    fatherid;
    u8    reserve[2];
}NW_FATHER_LOST_UPDATE_ACK_S;

typedef struct
{
    u8  nodeId;
    u16 nodeMtcSeq;
    u8  nodeCongSts;
}nwMtcNodeCongSts_t;

typedef struct
{
    u32  nodeNum;
    nwMtcNodeCongSts_t  nodeCongSts[MAX_NODE_NUM];
}nwMtcNetNodeCongStsMsg_t;

typedef struct
{
    u8  dstNodeId;
    u8  nextNodeId;
    u8  hops;
    u8  status;
    u32 pathBitMap;
}nwMtcRouteNegoInfo_t;

typedef struct
{
    u16 mtcSeq;
    u8  nodeId;
    u8  num;           
}nwMtcRouteNegoInfoHead_t;

typedef struct
{
    u16 routeNegoReqNodeNum;
    u16 routeNegoRespNodeNum;
}nwMtcRouteNegoMsgHead_t;

/*this struct is for message RX_NW_BANDWIDTH_REQUEST_RX_IND*/
typedef struct
{
    u16    length;
    u16    reserve;
    u32* pBandwidthRequest;
}RX_NW_BANDWIDTH_REQUEST_RX_IND_MSG_S;

/*this struct is for message RX_NW_BANDWIDTH_GRANT_RX_IND*/
typedef struct
{
    u16     length;
    u16     reserve;
    u32* pBandwidthGrant;
}RX_NW_BANDWIDTH_GRANT_RX_IND_MSG_S;

/*this struct is for message RX_NW_BANDWIDTH_CONFIRM_RX_IND*/
typedef struct
{
    u16     length;
    u16     reserve;
    u32* pBandwidthConfirm;
}RX_NW_BANDWIDTH_CONFIRM_RX_IND_MSG_S;

#ifdef DYNAMIC_SF_ALLOC
typedef struct
{
    frameResourceInfos_t frameResourceInfos;
}RX_NW_BANDWIDTH_FI_RX_IND_MSG_S;
#endif //DYNAMIC_SF_ALLOC

/*this struct is for message L1C_APP_DSP_STARTED*/
typedef struct
{
    u8 node_category;    // UE category 1,2,3,4,5
    u8     reserve[3];
}L1C_APP_DSP_STARTED_IND_MSG_S;

/*this struct is for message L1C_NW_SYS_POWER_ON*/
typedef struct
{
    u8 node_category;    // UE category 1,2,3,4,5
    u8 reserve[3];
}L1C_NW_SYS_POWER_ON_MSG_S;

typedef struct
{
    u32         totalRxByte;         //total Rx Data Byte in one stat interval
    u16         newTxPduRcv;     //new recv pdu num in one interval
    u16         reTxPduRcv;        //re recv pdu num in one interval
    u16         newTxCrcErrPdu; //new tx pdu num in one interval
    u16         reTxCrcErrPdu;    //one interval
}pdu_recv;

typedef struct 
{
    u8    target_node_id;  ///< destination node Id   
    u8    pduNum;  ///< number of pdu need retx
   // u16   reserve;//byteNum;            ///< number of byte
}retx_byte_request_t;

#ifndef DYN_SF_SCHDL
/* this struct is for message L1C_NW_RETX_RESOURCE_REQ*/
typedef struct
{
    u8   nodeNum;    ///< number of destination node
    retx_byte_request_t byteReqPtr[MAX_NODE_NUM-1];
}L1C_NW_RETX_PDU_DEMAND_MSG_S;

#else

/* this struct is for message L1C_NW_RETX_RESOURCE_REQ*/
typedef struct
{
    u8   nodeNum;    ///< number of destination node
    retx_byte_request_t byteReqPtr[MAX_NODE_NUM-1];
}L1C_MAC_RETX_PDU_DEMAND_MSG_S,L1C_NW_RETX_PDU_DEMAND_MSG_S;

#endif 


/*this struct is for message L1C_NW_TA_REPORT_IND*/
typedef struct
{
    u8 node_id;
    u16 ta;
    u8 resrved;
}L1C_NW_TA_REPORT_IND_MSG_S;

typedef struct
{
    u16     length;
    u16     sourceNodeId : 6;
    u16     reserve : 10;
    u32* pAmSduPayload;
}RX_APP_AM_SDU_RX_IND_MSG_S;
/*this struct is for message RX_APP_UM_SDU_RX_IND*/
typedef struct
{
    u16     length;
    u16     sourceNodeId : 6;
    u16     reserve : 10;
    u32* pUmSduPayload;
}RX_APP_UM_SDU_RX_IND_MSG_S;

typedef enum {
    DATA_PRIORITY_LEVEL_0,
    DATA_PRIORITY_LEVEL_1,
    DATA_PRIORITY_LEVEL_2,         /*LOWEST*/
    DATA_PRIORITY_RELAY_LEVEL_0,
    DATA_PRIORITY_RELAY_LEVEL_1,
    DATA_PRIORITY_RELAY_LEVEL_2,
    DATA_PRIORITY_LEVEL_MAX,
}APP_DATA_PRIORITY_LEVEL_E;

typedef enum {
    DATA_TYPE_BCH    = 1,
    DATA_TYPE_MCH    = 2,
    DATA_TYPE_DCH    = 3,
}APP_DATA_TYPE_E;

#define APP_DATA_PRIORITY_LEVEL_MAX     (DATA_PRIORITY_LEVEL_2 + 1)

/*this struct is for message APP_TX_NEW_DATA_TX_REQUEST*/
typedef struct
{
    u8 targetNodeId; // 8bit destination node ID
    u8 sduType;      // SDU type, TM/UM/AM
    u16 SDU_SN;      // SDU SN
    u16 length;      // SDU length
    u8  priority;     //APP_DATA_PRIORITY_LEVEL_E
    u8  macIdOptFlag;
    u8  cipherFlag;
    u8  cipherInfo;
    u8  dataType;     //APP_DATA_TYPE_E
    u32* pSDU;       // SDU data pointer for one SDU
}APP_TX_NEW_DATA_TX_REQUEST_MSG_S;

/*this struct is for message MAC_ARQ_FEEDBACK_MSG_S*/
typedef struct
{
    u8 sendID;                  // send id
    u8 receiveID;               // receive id
    u16 sduSN;                  // smallest sn
    u8 sduFeedBackMapNumIdx;    // bitmap number idx
    u16 receiveWindows;         // window length
    u8 rsv;                     // rsv
    u16 feedBackMap[32];        // max array 4

}RX_TX_ARQ_FEEDBACK_MSG_S;

/*this struct is for message RX_TX_DATA_RELAY_MSG*/
typedef struct
{
// keep alignment with the data structure of tDataSduInfo, except:
// 1, sdu splitting flag. all splitted am data should be assembled in this stage
// 2, sdu send sn. send sn should be re-assigned in tx stage. so rx send sn is meaningless in tx.
// add new control element:
// 1, sdu type into this message.
    u8 sduType;        // align with enum: SDU_TYPE_E
    u8 initSrcID;
    u8 initDestID;
    u16 initSendSduSN;
    u8 routeHopMax;
    u8 routeHopRemains;
    
    // u8 sduFragTag;
    // u16 sduSendSN;
    u8 macIdOptFlag;
    u8 priority;
    u8 cipherFlag; 
    u8 cipherInfo;  

    // if mac address is needed.
    u8 initSrcNodeMacAddr[6];  // should be align with MAC_ADDRESS_LENGTH
    u8 initDestNodeMacAddr[6]; // should be align with MAC_ADDRESS_LENGTH
    
    u8* pucPayload;
    u16 payloadLen;
}RX_TX_DATA_RELAY_MSG_S;

typedef struct
{
    unsigned char   pid;            /* MODULE number*/
    unsigned char   sid;            /* MODULE number*/
    unsigned char   timerId;        /* TimerMessage Number*/
    unsigned char   cyc;            /* TimerMessage parameter 1*/
    unsigned long   dwPara;         /* TimerMessage parameter*/
}TIMER_MSG_S;

typedef struct
{
    u8    dstNodeId;              ///< destination node Id
    u8    type;                   ///< 0: incremental ; 1: total, indicate that previous request should be discarded. 
    u16   retxNum;                ///< number of retrans
    u32   byteNum;                ///< data bytes (AM new/retx + UM), ARQ feedback excluded
    u16   arqByteNum;             ///< pending ARQ feedback bytes (control-plane demand)
    u8    amWinUsed;              ///< AM TX window occupancy in SDUs (0 if no AM link)
    u8    reserved;               ///< keep 4-byte alignment
    u32   pendingDataBytes;       ///< current unsent data bytes (AM/UM pending lists), for demand resync
}byte_request_t;

typedef struct
{
    u8    dstNodeNum;    ///< number of destination node
    //byte_request_t byteReqPtr[MAX_NODE_INFO_NUM];
    byte_request_t byteReqPtr[MAX_NODE_NUM];
}TX_NW_DATA_BYTE_DEMAND_MSG_S;


typedef struct
{
    u8    dstNodeId;              ///< destination node Id
    u8    prioMap;                 //bit2~0, data priority, 
    u8   retxNum[3];                ///< number of retrans
    u8   reqSfNum[3];                ///< number of byte
}sf_request_t;

typedef struct
{
    u8    dstNodeNum;    ///< number of destination node
    //byte_request_t byteReqPtr[MAX_NODE_INFO_NUM];
    sf_request_t sfReqEle[MAX_NODE_NUM];
}TX_NW_SF_REQ_MSG_S;

/*this struct is for message TX_NW_DATA_BYTE_TX_FINISH*/
typedef struct
{
        u8    nodeId;           ///< destination node Id
        u8    prioMap;       	//bit3:contrl, bit2~0, data priority, 
        u8    rf;               //radio frame idx
        u8    sf;               //subframe idx
        u16   sfNum[4];         ///< number of byte
        
}TX_NW_SF_TX_FINISH_MSG_S;



//this buffer is shared between TX MAC and TX L1C,
typedef struct
{    
    /******************************** TX & l1c share *******************************/
    u8     status;//protect read and write between TX and l1c
    /******************************** TX mac fill *******************************/
    u8     numTbDciR:2;
    u8     tbMaskforDciR:2;//00:no tb for DCI-R; 01:tb0 for DCI-R; 10:tb1 for DCI-R; 11:tb0&tb1 for DCI-R
    u8     type:2;//buffer type, 0 for no data need to send,indicate the pdus contains BEACON/DATA/CONTROL
    u8     bufferId:2;//buffer id FROM L1C only valid when harq disable
    u16   pdu_size[2];
}Shared_Pdu_Buffer_Info;//todo rename

#define MAX_XFN_COUNT_FOR_HARQ 2560
#define MIN_RTT_TIMER 13

typedef enum {
    WAIT_FEEDBACK,
    WAIT_RETX
}Next_Operation;

typedef struct
{
    u8 buffernum;//less than MAX_SLICE_NUM_PER_HARQ
    u16 sliceId[MAX_SLICE_NUM_PER_HARQ];
}Harq_buffer_list;
#if 0
typedef struct
{
    u8     tx_num:3;  //newtx:1;1< retx <max retx time update after preschedule
    u8     inUse:1; //0: free, 1: in use
    u8     next_operation:1;//0:wait feedback,1:wait retx, UPDATE WHEN FB receive & timeout & TX sent
    u8     rv_index:2;//this rv is rv index, UPDATE WHEN FB receive & timeout count like 0 1 2 3
    u8     ndi:1;
    
    u8     mcs:5;//
    u8     raType:1; //: 0-type0; 1-type2
    u8     isDistributed:1; // valid when type2, 0-Localized and 1-Distributed
    u8     timeoutflag:1;//timeout need retx

    u16    dai:2;// todo
    u16    nGapInd:1; // valid when type2,  0-gap1 and 1-gap2
    u16    hasPduReqSent:1;//pdu request has sent for this harq process since last tx/timeout
    //lastTxXfn update when TX prescheduling n-3
    u16    lastTxXfn:12;//used for judge timeout == ((spfr % 8)*32+fr)10+sf; less tan MAX_XFN_COUNT_FOR_HARQ

    u32 RbBitMap; // for type0
    
    u8   RbStart; // for type2
    u8   RbLen; // for type2
    u16  payload_size;
    
    Harq_buffer_list    dataBuffer;// pdu slice buffer info for this harq process
}Harq_tx_info; 
#else
typedef struct
{
    u8     tx_num;  //newtx:1;1< retx <max retx time update after preschedule
    u8     inUse; //0: free, 1: in use
    u8     next_operation;//0:wait feedback,1:wait retx, UPDATE WHEN FB receive & timeout & TX sent
    u8     rv_index;//this rv is rv index, UPDATE WHEN FB receive & timeout count like 0 1 2 3
    u8     ndi;
    
    u8     mcs;//
    u8     raType; //: 0-type0; 1-type2
    u8     isDistributed; // valid when type2, 0-Localized and 1-Distributed
    u8     timeoutflag;//timeout need retx

    u8    dai;// todo
    u8    nGapInd; // valid when type2,  0-gap1 and 1-gap2
    u8    hasPduReqSent;//pdu request has sent for this harq process since last tx/timeout
    //lastTxXfn update when TX prescheduling n-3
    u16    lastTxXfn;//used for judge timeout == ((spfr % 8)*32+fr)10+sf; less tan MAX_XFN_COUNT_FOR_HARQ

    u32 RbBitMap; // for type0
    
    u8   RbStart; // for type2
    u8   RbLen; // for type2
    u16  payload_size;
    
    Harq_buffer_list    dataBuffer;// pdu slice buffer info for this harq process
    BOOL txLocked;
}Harq_tx_info; 
#endif

typedef struct
{
    u8 inuse;//less than MAX_SLICE_NUM_PER_HARQ
    u8* buffer;
}Harq_Slice;

typedef struct
{
    Harq_tx_info harq_tx_info[MAX_HARQ_PROC_NUM];
}Harq_tx_table;

typedef struct
{
    u32 new_fb_mask; // set when new feed back received, clear when this feed back send out
    u64 fb[2 * MAX_NODE_NUM];  // fb array extended from 64 to 128, so each node need 2 u64 to contain all harq feedback.
}Harq_Feedback;

typedef enum {
    DATA_CHANNEL_MAC_ETH    = 1,
    DATA_CHANNEL_UART0      = 2,
    DATA_CHANNEL_UART1      = 3,
    DATA_CHANNEL_SBUS       = 4,
    DATA_CHANNEL_REPORT     = 5,
    DATA_CHANNEL_SBUS_RX    = 6,
	DATA_CHANNEL_UART0_RX   = 7,
	DATA_CHANNEL_UART1_RX   = 8,
}APP_DATA_CHENNEL_E;

typedef struct
{
    u8 channelType;
    u8 dataType;
    u16 magicNum; //0x3a5a
}app_data_header_t;

#define MESH_MAGIC_NUM  (0X55AA)
#define NODE_ID_MULTICAST_VALUE (0X80)
#define NODE_ID_BROADCAST_VALUE (0X81)

#define MESH_PACKET_HOP_CNT     (4)

typedef struct
{
    u8 srcId;
    u8 destId;  //0x1~0x20 unicaset 0x80 MULTICAST 0x81 BROADCAST
    u8 hop;
    u8 type:4;
    u8 subType:4;
    
    u16 seqNum;
    u16 magicNum;    
}mesh_header_t;


#ifdef ANTI_INTERFERE
typedef struct
{
    u8 intfDetMode:3;      //0:central_node interfere dectect 1: non_central_node interfere detect 2:traffic channel interfere detect(signal)
    u8 freqSwitchMode:1;   //0：frequency first Cycles last 1：cycles first frequency last   only intfDetMode=0/1 
    u8 dectCycNum:2;       //cycles number = (2^dectCycNum)
    u8 dectProcMode:2;     // 0:peak value 1:latest value 2: average value   only take effect under intfDetMode=0/1
    u8 rsv[3];
}NW_L1C_INTERFERENCE_DETECT_S;

#endif

typedef struct
{
    u8 ucSourceNodeId;
    u16 ulReqDataLen;
    u16 srcSn; // add src sn as requirement for um and am
    u8* pData;
}RX_APP_DATA_SEND_IND_MSG_S;


/* ==================================internal APIs ========================================*/
#if 0
int prepare_ps_msgbody(void **ppmsgbody, unsigned int msgsize);
int dealloc_ps_msgbody(void** ppmsgbody);
#endif

//void pl_SetTimer(char* name, TX_TIMER* th, unsigned long TimerNo, unsigned long duration);
//void pl_KillTimer(TX_TIMER* th);

int ps_SendMsg(u16 src, u16 msgID, u16 dst, u32* msgBodyPtr, u16 len);
BOOL generic_u32_tracker(ValueChangeTracker* vct, ...);
#endif
