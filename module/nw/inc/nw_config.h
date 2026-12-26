/**
 ****************************************************************************************
 *
 * @file nw_config.h
 *
 * @brief  Definitions of network configuration paramter.
 *
 * Copyright (C) inspur. 2024
 *
 ****************************************************************************************
 */

#ifndef _NW_CONFIG_H_
#define _NW_CONFIG_H_

#define  CONFIG_MAX_NODE_NUM     (32)
#define  NW_HARQ_ENABLE
//#define  WHITE_LIST_ENABLE     

/* Maximum clock layer in a mesh (root=1).  A node at this layer does not admit
 * children.  Default follows the node-id space. */
#ifndef NW_MESH_MAX_LAYER
#define NW_MESH_MAX_LAYER        (CONFIG_MAX_NODE_NUM)
#endif

#define RAND_M_SF_ALLOC

//#define DYN_SF_SCHDL

typedef enum
{
    NW_NON                = 0x00,
    NW_D2D                = 0x01,
    NW_STAR               = 0x02,
    NW_CHAIN              = 0x03,
    NW_MESH               = 0x04,
    NW_MESH_D2D           = 0x05,
    NW_TYPE_MAX           = 0x06
}nw_type_t; 

#ifndef WIN32
#ifndef ANTI_INTERFERE
#ifndef DEFAULT_NW_TYPE
#define DEFAULT_NW_TYPE      (NW_MESH)
#endif
#else
#ifdef DYN_SF_SCHDL
#define DEFAULT_NW_TYPE      (NW_STAR) 
#else
#define DEFAULT_NW_TYPE      (NW_D2D)    //default type is configured by AT cmd, here use default value NW_D2D under anti_interfere feature.
#endif
#endif
#else
#define DEFAULT_NW_TYPE      (NW_MESH)  
#endif
#define DEFAULT_D2D_SF_CONFIG   (D2D_CONFIG_0)
#define DEFAULT_STAR_SF_CONFIG  (STAR_CONFIG_0)

typedef enum
{
    D2D_CONFIG_0          = 0x00,    //cent:sub = 1:1
	D2D_CONFIG_1          = 0x01,    //2:1
    D2D_CONFIG_2          = 0x02,    //4:1
    D2D_CONFIG_3          = 0x03,    //8:1
    D2D_CONFIG_4          = 0x04,    //10:1
    D2D_CONFIG_5          = 0x05,    //1:2
    D2D_CONFIG_6          = 0x06,    //1:4
    D2D_CONFIG_7          = 0x07,    //1:8
    D2D_CONFIG_8          = 0x08,     //1:10
    D2D_CONFIG_9          = 0x09,      //1:16
    D2D_CONFIG_10         = 0x0a,       //1:20
    D2D_CONFIG_11         = 0x0b       //16:1
}nw_d2d_sf_config_t; 
	

typedef enum
{
    STAR_CONFIG_0          = 0x00,    //cent:sub = 1:1
	STAR_CONFIG_1          = 0x01,    //2:1
    STAR_CONFIG_2          = 0x02,    //1:2
    STAR_CONFIG_3          = 0x03,    //1:4
    STAR_CONFIG_4          = 0x04    //1:8
}nw_star_sf_config_t; 



/*
 * CONSTANT DEFINITIONS
 ****************************************************************************************
 */
typedef enum
{
    CENTRA_NODE                = 0x00,
    PROXY_NODE                 = 0x01,
    LEAF_NODE                  = 0x02,
    GATEWAY_NODE               = 0x03,
    INVALID_NODE_TYPE          = 0x04
}nw_node_role_t;


typedef enum
{
    RA_PERIOD_CONFIG_0 = 0x00,    ///< in every superframes
    RA_PERIOD_CONFIG_1 = 0x01,    ///< in every 2 superframes
    RA_PERIOD_CONFIG_2 = 0x02,    ///< in every 4 superframes
    RA_PERIOD_CONFIG_3 = 0x03,
    RA_PERIOD_CONFIG_4 = 0x04,
    RA_PERIOD_CONFIG_5 = 0x05,     ///< invalid config
    RA_PERIOD_CONFIG_6 = 0x06,
    RA_PERIOD_CONFIG_7 = 0x07,
    RA_PERIOD_CONFIG_MAX = 0x08
}ra_period_config_t;



typedef enum
{
    RA_FREQ_INDEX_0 = 0x00,
    RA_FREQ_INDEX_1 = 0x01,
    RA_FREQ_INDEX_2 = 0x02,
    RA_FREQ_INDEX_3 = 0x03,
    RA_FREQ_INDEX_4 = 0x04,
    RA_FREQ_INDEX_5 = 0x05,
    RA_FREQ_INDEX_6 = 0x06,
    RA_FREQ_INDEX_7 = 0x07,
    RA_FREQ_INDEX_8 = 0x08,
    RA_FREQ_INDEX_9 = 0x09,
    RA_FREQ_INDEX_10 = 0x0a,
    RA_FREQ_INDEX_11 = 0x0b,
    RA_FREQ_INDEX_12 = 0x0c,
    RA_FREQ_INDEX_13 = 0x0d,
    RA_FREQ_INDEX_14 = 0x0e,
    RA_FREQ_INDEX_15 = 0x0f,
    RA_FREQ_INDEX_INVALID = 0x10,
}ra_freq_index_t;

/* 0: no action; 1: rx data; 2: tx data; 3: search beacon(detect pss) 4 : tx beacon with pss(sf0)  ? 5  otx beacon(sf1); 6: rx beacon; */
typedef enum
{
    SF_NO_ACTION         = 0x00,
    SF_RX_DATA           = 0x01,
    SF_TX_DATA           = 0x02,
    SF_DETECT_PSS        = 0x03,
    SF_TX_BEACON_SF0     = 0x04,
    SF_TX_BEACON_SF1     = 0x05,
    SF_RX_BEACON         = 0x06,
    SF_TX_CTRL_DATA      = 0x07,
    SF_AGC_DMRS_TX       = 0x08,//NO MAC PDU
    SF_INTF_MEAS0        = 0x09, //First inteference measurement subframe
    SF_INTF_MEAS1        = 0x0A, //Second inteference measurement subframe
    SF_INTF_MEAS2        = 0x0B, //Third inteference measurement subframe
    SF_INTF_MEAS3        = 0x0C, //Fourth inteference measurement subframe
    SF_RX_NO_ACTION      = 0x0D, //no tx and rx, when others is doing interferment measurement or tx data.
    SF_ACTION_MAX        = 0x0E
}sf_usage_action_t;

/*
 * CONSTANT DEFINITIONS
 ****************************************************************************************
 */

#define GAP_TYPE                                  (1)     //2 gap ofdm syms

#define MAX_TRANS_POWER                          (66) //(23)

#define MIN_INTV_BETWEEN_TWO_CTRLSF               (6)

#define SOFT_VER                                  (1)

#define DEFAULT_CTRL_SF_CONFIG_1                  (0)    //0: one control sf, 1: two control sfs, 2: three control sfs, 3: four control sfs

#define TA_SYNC_PERIOD_CONFIG_4                   (4)    //10 superframes

#define DEFAULT_TX_POWER_2                        (MAX_TRANS_POWER)

#define DEFAULT_FREQ_BAND                         (9)

#define RANDOM_ACCESS_SF_9                        (0)

#define RANDOM_ACCESS_SF_8                        (1)

#define RANDOM_ACCESS_PERIOD_CONFIG               (0)

#define DEFAULT_NETWORK_ID                        (1)   //pdu

#define MESH_NETWORK_TYPE                         (0)   //pdu: mesh



#define STATIC_SF_ALLOC 

#define DYNAMIC_SF_ALLOC    //Dynamic RU allocation with topology-aware exposed-node reuse
// #define DYNAMIC_SF_ALLOC_MFTDMA    //MFTDMA negotiation and direction-aware RU reuse

/* Keep the existing FI/MAC integration under the common dynamic-allocation guard. */
#if defined(DYNAMIC_SF_ALLOC_MFTDMA) && !defined(DYNAMIC_SF_ALLOC)
#define DYNAMIC_SF_ALLOC
#endif


#endif
