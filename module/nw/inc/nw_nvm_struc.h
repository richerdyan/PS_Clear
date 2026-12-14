
/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _NW_NVM_STRUCT_H_
#define _NW_NVM_STRUCT_H_

#ifdef __cplusplus
extern "C" {
#endif
#include "psinterface.h"
#include "global_macro.h"
#ifndef WIN32
#include "nvm.h"
#endif
#include <stdint.h>
#include "ps_sw_config.h"

/*
1、宏定义都需要在此文件中有定义
2、结构体都需要 typedef struct xxxx{}xxxx;才可以
3、必须使用uint32_t uint16_t uint8_t int8_t 等这些类型
*/

#define RF_FULL_GAIN_TABLE 91
#define RF_BAND_NUM 2

#define NV_ANT_NUM (2)
#define BOARD_SN_LEN        16
#define HARD_WARE_VER_LEN   32
#define MAX_UART_CHNNEL_COUNT   (2)
#define MAX_SBUS_CHNNEL_COUNT   (2)


/*this struct is for message APP_NW_NODE_PARAM_CONFIG*/
typedef struct node_config_info
{
    uint8_t mac_addr[6];
    uint8_t nodeId;      //1 or 2
    uint8_t nwType;       //Pdu header: nwtype

    uint8_t nwId;
    uint8_t  bw;         //bandwidth: 5M, 10M, 20M
    uint8_t  gapType;      //gap type, 1->1 gap ofdm sym; 2->2 gap ofdm syms; 3->6 gap ofdm syms    
    uint8_t  category;
    
    uint32_t freqBand;     //operation frequency band
    
    uint16_t txPower;      //tx power, in dbm
    uint16_t taSyncPerd;   //  

    uint8_t  tx_ante_bitmap;
    uint8_t  rx_ante_bitmap;
    uint8_t  trace_port; // 4bytes align
    uint8_t  tddRatio;

    //扩展该结构体，占用nvm_node_basic_conf_t中的security的32个字节 20260306
    uint32_t ipAddr;        //big-endian
    uint8_t  rsv[28];
}node_config_info_t;
/*
//security elememts for nodes
typedef struct sec_elem {
    uint8_t ie_key[16];   //integrity key
    uint8_t en_key[16];   // encryption key
}sec_elem_t;
*/

//router foundamental configur
typedef struct router_conf {
    uint8_t  sta_alo;   // static alogrithm :01:floyid support, 02:dijkstra support
    uint8_t  dyn_alo;// to be defined.
    uint8_t  backup_router_num;   // 0:no backup router, 1:1 or more backup routers node supports.
    uint8_t  ip_ver;              //0: ipv4  1:ipv6  
    int8_t cqi_threshold;      // above CQI threshhold which to be taken  as a valid connection between 2 nodes
    int8_t rssi_threshold;     // above RRSI threshhold which to be taken  as a valid connection between 2 nodes 
    uint8_t  protol_family;    //support IP protocol:  bit0:TCP/IP bit1:UDP 
    uint8_t rsv[1];
}router_conf_t;

//the table definition into flash
// @CONFIG_STRUCT: id="NODE_BASIC_CONFIG", name="nvm_node_basic_conf_t"
typedef struct nvm_node_basic_conf
{
    node_config_info_t nodeConfigInfo;
    //sec_elem_t security;      //delete 20260306
    router_conf_t router;
}nvm_node_basic_conf_t;

typedef struct macNvmConfigStub
{
    uint32_t para1;
    uint32_t para2;
    char name[16];
}macNvmConfigStub_t;

typedef struct nvmAfcConfig
{
    uint32_t afc_calibration;
} afcConfig_t;


    
typedef struct RF_Gain_SubTable
{
    uint8_t  u8GainTableIndex; //reg 0x130
    uint8_t  u8LNA;            //reg 0x131
    uint8_t  u8TIAandLPF;      //reg 0x132
    uint8_t  u8DCandDig;       //reg 0x133
}RF_Gain_SubTable;

typedef struct RF_Gain_Table
{
    RF_Gain_SubTable stGainSubTable[RF_FULL_GAIN_TABLE];
}RF_Gain_Table;


typedef struct rx_gainOffset_t
{
    int16_t high;
    int16_t middle;
    int16_t low;
    int16_t rsv;
}rx_gainOffset_t;

typedef struct
{
    uint16_t u16AfcSlop;
    uint16_t u16AfcInitCtrlWord;
}afc_info_t;



typedef struct band_RF_IQAJUST_STRU
{
    uint16_t u16LeakageI;
    uint16_t u16LeakageQ;
    uint16_t u16ImageI;
    uint16_t u16ImageQ;
}RF_IQAJUST_STRU;


typedef struct RF_POWERADJUST_STRU
{
    int16_t u16Highgain;
    int16_t u16Midgain;
    int16_t u16Lowgain;
    int16_t reserve; // 4bytes align
}RF_POWERADJUST_STRU;


// @CONFIG_STRUCT: id="RF_CALIBRATION_INFO", name="RF_Calibration_STRU_t"
typedef struct RF_Calibration
{
    uint16_t u16RFPlatform; //RF_PLATFORM_ENUM 0:ultra 1:7100 7035-1B 2t2r 2: 7100-2Band 3:7035-gain block 2t2r 4:7035-gain block 1t2r
    uint16_t u16CalibrationFlag;
    
    uint16_t u16AfcSlop;
    uint16_t u16AfcInitCtrlWord;
    
    rx_gainOffset_t stRxGainOffset;
    
    RF_IQAJUST_STRU astIQAjustConfig[NV_ANT_NUM];    
    RF_POWERADJUST_STRU stPowerAjustConfig;
    
}RF_Calibration_STRU_t;



// @CONFIG_STRUCT: id="BOARD_CONFIG_INFO", name="board_config_info_t"
typedef struct board_config_info
{
    //basic config begin
    char board_sn[BOARD_SN_LEN];
    char hardwareVer[HARD_WARE_VER_LEN];

    uint32_t  freqBegin;
    uint32_t  freqEnd;
    
    uint8_t   maxPower;
    uint8_t   maxTxTput;
    uint8_t   maxRxTput;
    uint8_t   interfaceType;
        
    //sysPara config begin
    uint32_t baudrate;   
    uint32_t lockFreq;
    
    uint8_t  uartType;
    uint8_t  gpioMode;
    uint8_t  fixTxPower;
    uint8_t  fixMcs;
    
    uint8_t  confgBitMap; //bit0:freq lock bit1:McsFix bit2:txPower fix
    uint8_t  autoStart;
    uint8_t tm;
	uint8_t networkSize;
    
    uint8_t dspLogChannel;
    
    //当 ENABLE_MESH_DATA_PROCESS_FULL_IP_BASED 时，下面部分 -uartMode > sbusTx可变成rsv[16]
    uint8_t  uartMode; // 0: TTL, 1: RS232, 2: RS422
    uint16_t uartPort;  // UDP/TCP port    
    uint32_t uart1Baudrate; // Baudrate
    uint16_t uart1Port;
    uint16_t sbusPort;
    uint8_t  uart1Type;
    uint8_t  sbusType; // 0 : UDP, 1: TCP
    uint8_t  uartTx; // 0: output through UDP/TCP, 1: output through UART
    uint8_t  uart1Tx;
    uint8_t  sbusTx;
    
    uint8_t  harqNumCfg;
    uint8_t  sdLogCtrlBitMap;
    uint8_t layerMsgLogSwitch;

    uint32_t chanMask[4];
    
    uint8_t  idxOfIntfAdj;
    uint8_t  numOfDectPerSupFrm;
    uint8_t  chanNum;
    uint8_t  chanInterval;
    
    uint8_t  hopBw;
    uint8_t  mcsAdaMode;
    uint8_t  power3db;
    uint8_t rsv[45];
}board_config_info_t;


typedef struct uart_dataTransConfig_t
{
    uint32_t destIpAddr;     // big-endian    
    uint32_t baudRate;
    
    uint16_t networkPort;
    uint8_t  busMode;         // 0: TTL, 1: RS232, 2: RS422
    uint8_t  workMode;        // 0-udp  1-tcp_server 2-tcp_client 3 udp-igmp

}uart_dataTransConfig_t;

typedef struct sbus_dataTransConfig_t
{    
    uint32_t destIpAddr;     // big-endian

    uint16_t networkPort;
    uint8_t  workMode;        // udp  tcp_server tcp_client
    uint8_t  rsv[1];

}sbus_dataTransConfig_t;


// @CONFIG_STRUCT: id="SERIAL_DEVICE_CONFIG", name="serial_device_config_t"
typedef struct serial_device_config
{
    uart_dataTransConfig_t ast_uartDataTransConfig[MAX_UART_CHNNEL_COUNT];
    sbus_dataTransConfig_t ast_sbusDataTransConfig[MAX_SBUS_CHNNEL_COUNT];    
}serial_device_config_t;

typedef struct
{    
    u8  serialBusType;   // uart or sbus
    u8  busChannel;      // uart0 uart1 or sbus0 sbus1
    u8  busMode;         // 0: TTL, 1: RS232, 2: RS422
    u8  workMode;        // udp  tcp_server tcp_client
    
    u32 baudRate;
    u16 networkPort;
    
    u32 destIpAddr;     // big-endian
}serial_config_cmd_t;


// @CONFIG_STRUCT: id="SBUS_MODE_CONFIG", name="nvmSbus_t"
typedef struct nvmSbus
{
	int32_t mode;
}nvmSbus_t;

#ifndef WIN32
    int8_t nw_write_data2flash(void);
#endif
#ifndef WIN32
    //to define the mirror memmory
    extern nvm_node_basic_conf_t gst_nw_flash_mirror;
#endif
#ifdef __cplusplus
}
#endif
#endif
