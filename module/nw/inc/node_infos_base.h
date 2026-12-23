/**
 ****************************************************************************************
 *
 * @file nodeInfosBase.h
 *
 * @brief The informations of Node, including Neighbor List, Scheduling, Time adjust, .etc.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */

#ifndef _NODE_INFOS_BASE_H_
#define _NODE_INFOS_BASE_H_

#include "data_type_def.h"
#include "nw_config.h"
#ifndef WIN32
#include "global_types.h"
#endif
#include "utilities_def.h"
#include "psinterface.h"



#pragma pack(1)



/*!
 *    The element is for recording demand of data sf of local node. 
 *    Total dataSfDemand is for the total demand of data sf including all granded and required.
 *    grantedDataSfNum is for having been granted but not to use.
 *    waitingForGrantDataSfNum is for having txed bandwith requiremnt and waiting for granting.
 */
typedef struct
{
    //u8   dstNodeId;
    u32   demandSfNum;                                ///< it is a temporary value for conviently schedule in every schedule period.
    u32   has_retx_cnt;                               ///< there exists demand for retxed sdus, has been retxed has_retx_cnt times.
    u32   has_txed_sf_cnt;                            ///< has been allocated sf number in current super frame.  clear 0 in (rf,sf)=(0,0)?
    u32  tatalDemandDataByteNum;                     ///< total num of demanded data Sf of local node
    u32  grantedDataByteNum;                         ///< Num of data sf that have been granted, but Still not to be used.
    u32  waitingForGrantDataByteNum;                 ///< Num of Data sf that have been required and waiting for grant from dst Node.
#ifdef DYNAMIC_SF_ALLOC
    u8   dstNodeId;
    u8   totalDemandDataSfNum;                       ///< total num of demanded data Sf of local node
    u8   grantedDataSfNum;                           ///< Num of data sf that have been granted, but Still not to be used.
    u8   waitingForGrantDataSfNum;                  ///< Num of Data sf that have been required and waiting for grant from dst Node. 
    u32  tatalArqDemandByteNum;                     ///< pending ARQ feedback bytes (control plane, not converted to data RU)
    u16  amWinUsed;                                 ///< AM TX window occupancy reported by MAC (SDUs)
    u8   amActive;                                  ///< 1: this link has AM traffic and needs ARQ feedback opportunities
    u8   fbHoldCnt;                                 ///< keep the feedback opportunity alive for this many periods
    u8   amGuardCnt;                                ///< keep this link out of fast-lane surplus reclaim while ARQ/AM is recent
    u16  demandAge;                                 ///< allocation periods this link has continuously had pending data demand
    u8   fbRuNeed;                                  ///< feedback-only RUs needed this period after control cells
    u8   fbCurFix;                                  ///< additional RUs the current placement still needs for the feedback target
    u8   peerFbRuNeed;                              ///< extra feedback RUs the peer (our AM receiver) needs; protects its TX grid
    u64  fbRuMask;                                  ///< RUs currently carrying this link's ARQ feedback; excluded from fair release
    u16  ruUsedInPeriod;                             ///< data RU transmissions observed in the last FI period
    u32  ruUsedBytesInPeriod;                        ///< data bytes carried by those transmissions
    u64  ruUsedMaskInPeriod;                         ///< bit i: data RU i was actually transmitted this period
    u64  ruGrantedMaskSnapshot;                      ///< confirmed grant mask at period start
    u64  ruIdleMaskLast;                             ///< previous period's granted-but-unused RU mask
    u8   ruGrantedSnapshot;                          ///< confirmed grants at the start of the measured period
    u8   ruUtilLast;                                 ///< previous period used/granted, percent (0..100)
    u8   ruUtilAvg;                                  ///< EWMA of RU utilization, percent (0..100)
    u8   ruUtilValid;                                ///< 1: ruUtilAvg has at least one sample
    u8   reservedDemand[1];
#endif
}bandDemandInfos_t; 

typedef struct
{
	u8 pduNum;
	u8 sfNum;   //2sfs
}harqRetxDemand_t;

typedef struct
{
    u8  action;      ///< 0: no action; 1: rx data; 2: tx data; 3: search beacon(detect pss) 4: tx beacon with pss(sf0); 5: otx beacon(sf1); 6: rx beacon; 7: tx ctrl data;
    u8  nodeId;      ///< when rx, nodeId is rxed; when tx, nodeId is destination node Id. 0x3f is broadcast Id.
    u8  sfType;      ///< which subframe type 0~7
    u8  mcs;         ///< when tx, tx mcs
    u8  fixFlag;
    u8  ctrlKind;    ///< DYNAMIC_SF_ALLOC: 0 none, 1 FI cell, 2 ARQ-feedback cell, 3 spare ARQ-only role
}sf_schdl_t;





/*! using to mark the sf purpose*/
typedef  u8     sfIndMap_t[4][10];                 ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is target and 0 is free.

typedef  u8     macAddr_t[6];


typedef struct
{
    u8            next1HopMainNodeId;
    u8            next1Hop2ndNodeId;
    
}routePara_t;


/*!<  scheduling informations for given node  */
typedef struct
{
    u16                nextCompeteSfIndx : 12;        ///< after n sfs(only includeing ctrl sf), node start to compete for ctrl sf 
    u16                minIntvBetween2CtrlSf: 4;   ///< min interval between 2 successful ctrl sf tx   
}scheduleInfos_t;



/*! 
 * Informations of 1 hop neighbor node 
*/
typedef struct//todo update
{
    u16               heartBeatTim;             ///< superF+RF index when rxed pdu from this neighbor node, 0~3 sf, 4~8 rfn, 9~15 superf
    //macAddr_t         mac;                     ///record in topo
    //u8                fatherNodeId;
    //u8                layer;
    s8                rssiN2L;                   ///< the signal strength that is evaluated by rxing from 1 hop neighbor node to local node.
    s16               snrN2L;   
    s8                rssiL2N;                 ///< the signal strength, from local node to 1 hop neighbor node, that is informed in beacon frame. 
    s8                snrL2N;  
    s16               delayN2L;                  ///< Propagation delay, evaluated by local node from DSP, and based on signals from 1hop neighbor node to local node
    s16               delayL2N;                  ///< Propagation delay, evaluated by neighbor node, and got from beacon frame or other nw sdu, need not to keep.
    s16               txTaAdj;                   ///< evulated and cumulated tx timing adjustment by neighbor based centra node.
    //u16             txTaAdjL2N;                ///< evulated and cumulated tx timing adjustment by local node based centra node.
    s16               xN2L;                      ///< calculated by local node based delayN2L and delayL2N, updated when rxed delayL2N from neighbor node.
    s16               xL2N;                        ///< calculated by neighbor node based delayN2L and delayL2N, updated when rxed from neighbor node.
    s16               rxWinStart;                ///< last timing of rx window corresponding to neighbor node. 
    s16               rxWinAdj;                  ///< adjusting time of rx window in next rxing from neighbor node. 
    //u8                payloadLvl;                ///< indicates that the payload level for 1 hop neighbor node only is used when node doesn't join in nw and hasn't nodeId
    u8                cqiN2L;                       ///< link quality between 1hop neighbor node and local, maping cqi,  only is used when node doesn't join in nw and hasn't nodeId
    u8                riN2L;
    //u8                cqiL2N;
    u8                reqDataSfNum;              ///< Total number of data sf that is required by nNodeId in this scheduling period. When rxed bandreq, updated by peer node. 
    sfIndMap_t        dataSfUsedMap;             ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is occupied and 0 is free, including ctrl sf and data sf. 
    sfIndMap_t        dataSfFreeMap;             ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is free and 0 is occupied by other node.
    scheduleInfos_t   schdlInfos;                ///< scheduling infos for every of 1 hop neighbor node, 
}nNodefor1Hop_t;



/*!< Informations of 2 hop neighbor node */
typedef struct
{
    //u8                nNodeId;
    sfIndMap_t        dataSfUsedMap;               ///< [i][j]: i is for 4 region, one bit is for sf in jth byte, 1 is occupied and 0 is free. Updated when rxed bandOccupiedUpg
    scheduleInfos_t   schdlInfos;                  ///< scheduling informations for 2 hop neighbor node.
}nNodefor2Hop_t;

/*!< rb resource allocation */
typedef struct
{
    u8 rbTypeHasHarq;                          ///< rb allocation type of data frame with harq feedback
    u8 rbStartIdxOfHarq;                       ///< start index of rb allocated for harq feedback
    u8 rbLenOfHarq;                            ///< length of rb allocated for harq feedback
    u8 rbStartIdxOfDataHasHarq;                ///< start index of rb allocated for data frame with harq feedback
    u8 rbLenOfDataHasHarq;                     ///< length of rb allocated for data frame with harq feedback
    u8 rbTypeNoHarq;                           ///< rb allocation type of data frame without harq feedback    
    union {
        u32 rbgBitMap;                         ///< bit0 is for rgb0, bit1 is for rgb1,......, bit31 is for rgb31. used in type0 mode       
        struct {
            u8 rbStartIdxOfDataNoHarq;         ///< start index of rb allocated for data frame without harq feedback
            u8 rbLenOfDataNoHarq;              ///< length of rb allocated for data frame without harq feedback
            u8 reserved[2];
        }rbType2Alloc;
    }rbAllocOfDataNoHarq;
}rbResourceAlloc_t;


/*!<  for conveniently management */
typedef struct 
{
    u8                 nListUpgIdx;
    u32                nListFor1HopMap;         ///< map for 1 hop neighbor node,  bit0 is for nodeId=1, bit1 is for nodeId=2, ......, bit1=1 indicate that node 2 is 1 hop neighbor node.
    u32                nListFor2HopMap;         ///< map for 2 hop neighbor node,  bit0 is for nodeId=1, bit1 is for nodeId=2, ......, bit1=1 indicate that node 2 is 2 hop neighbor node.
    u32                flagDelayN2L;            ///< new or old flag for delayN2L, 1 is new, 0 is old
    u32                flagXN2L;                ///< new or old flag for xN2L, 1 is new, 0 is old      
    nNodefor1Hop_t     node1Hop[MAX_NODE_NUM];            ///< i is for node informations of 1 hop nodeId (i+1), if biti=1 in nListFor1HopMap.
    nNodefor2Hop_t     node2Hop[MAX_NODE_NUM];          ///< i is for node informations of 2 hop nodeId (i+1), if biti=1 in nListFor2HopMap.
}neighborList_t;


/*!<  for conveniently management */
typedef struct
{
    u8                ver;                   ///< PDU
    u8                netType;               ///< PDU: field of pdu header, 0: Mesh; 1: star; 2: chain
    u8                gapType;               ///< number of gap ofdm: 1->1 gap ofdm sym; 2->2 gap ofdm syms; 3->6 gap ofdm syms;
    u8                bw;                    ///2: < bandwidth: enum{25prb,50prb,100prb}

    u8                node_category;    // UE category 1,2,3,4,5
    u8                nodeId;
    u8                layer;
    u8                role;
    
    u8                fatherNodeId;           ///< the father proxy node
    u8                networkId;              ///< PDU: 
    macAddr_t         mac;

    u8                ctrlSfConf;             ///< 0: Only 2nd sf is ctrl sf in every rf. 1: 2nd and 3rd sf are both ctrl sf. 2: 2nd\3rd\4th sf are ctrl sf. 3:2\3\4\5 are ctrt sf.
    u8                 reserve;
    u16                txPower;     

    u16                taSyncPeriod;             ///< rxed the period of tx ta adjust.
    //u8                raPeriod;               ///< random access period, explain in nwConfigAndManagement sdu
    //u8                raRfIndx;               ///< Radio frame No., where node can tx and rx ra preamble.             
    //u8                raSfIndx;               ///< subframe No., where node can tx and rx ra preamble. 
    //u8                raFreqIndx;             ///< frequent resource, 6 Prb and index from 0~16, where node can tx and rx ra preamble. 
    u32                freqBand;

    u16               superFrame:12;             ///< management based on tree topology  
    u16               reserve1:4;             ///< management based on tree topology  

    u8                radioFrame;
    u8                subframe;
    
    u8                nodeIdOfNextSf;         ///< indicates which node occupied  (subframe+3)
    u8                targetSfStructure:4;    ///< indicates subframe structure of (subframe+3)
    u8                istargetSfMsg3:4;        ///< indicates (subframe+3) is for msg3.both RX&TX
    s16               txTaAdj;                ///< recorded the ta for tx adjustment, recorded the delay from father to local, or centra to local
    
    BOOL             updateRefClkEn;         ///< indicates that current frame will update reference clock
    u8                 rx_ante_bitmap:2;        // Rx antennas 00b,01b,10b,11b.
    u8                 tx_ante_bitmap:2;        // Tx antennas 00b,01b,10b,11b.
    u8                 agcRefLevel:2;           // agc reference level: 0~3
    u8                 reserve0:2;
    u8                 tm;
    u8                 harqProcessNum;          ///< harq process number supported

    scheduleInfos_t   schdlInfos;            ///< scheduling informations for local node
    bandDemandInfos_t dataSfDemand[MAX_NODE_NUM];      ///< data sf demand for local node
    /*!< Updated when rxed bandConfirm or bandOccupiedUpg from 1 hop neighbor node, or After having txed bandConfirm.   */
    sfIndMap_t        dataSfFreeMap;          ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is free and 0 is occupied by other node.     
    sfIndMap_t        allocatedSfMap;        ///< indicate which sf, including ctrl sf and data sf, is allocated to self. Updated ctrl sf when meshelection is suc. 
    sf_schdl_t        sfAssignMap[32][10];    ///< decide usage of a sf, 4 radio frames in advance. every element indicates a subframe used ,rx or tx, by which node.
    u32               ctrlDataTxByte;         ///< Byte demand of ctrl data;
    u32               ctrlDataClear;          ///< ctrl data has been schdled to tx
    u32               ctrlSfReqNum;
    u32               beaconRxSfIdx;
	u32               beaconTxSfIdx;
    rbResourceAlloc_t rbResourceAlloc;               ///< rb resource allocation
    harqRetxDemand_t  harqRetxDemand[32];	
}localNodeInfos_t;


/*!  Because of the directionality, the table is defined.   */
typedef struct
{

    s16               snr;                 ///< signal strength from neighbor node to local node 
    s16               delayRx;              ///< propagation delay from neighbor node to local node 
}topo_matrix_ele_t;


typedef struct
{
    u8                    topoUpgIdx;                             ///< marked the topo flag version
    u8                    updateFlag;                             ///< indicate if topo has been updated. 1: done. 0: non. 
    u16                   heartBeatTim[MAX_NODE_NUM];             ///< mark the heartbeat time of node active,  only record by it's neighbor node, 0~3 sf, 4~8 rfn, 9~15 superf
    u32                   heartbeat;                              ///< heartbeat for every node. bit0:node1, ... , bit31:node32
    u8                    fatherNodeId[MAX_NODE_NUM];             ///< index is on behalf of nodeId, value is for fatherId.
    macAddr_t             mac[MAX_NODE_NUM];                      ///< index is for nodeId, u8[6] is for mac address.
    u8                    payloadLvl[MAX_NODE_NUM];               ///< payload level per node.     
    u8                    role[MAX_NODE_NUM];  
    s16                   taBaseCentra[MAX_NODE_NUM];             ///< timing adjust based on timing of centra node
    u32                   connectMap[MAX_NODE_NUM];               ///< index is for node Id,  value is the map between this nodeId and other node. bits0 is for node 1, bit31 is for node 32, bitValue=1 indicated where exits connection.  
#if 0
    topo_matrix_ele_t     topoEle[MAX_NODE_NUM];                  ///< if it is channel reciprocity.  Only uses linear array.
#else
    topo_matrix_ele_t     topoEle[MAX_NODE_NUM][MAX_NODE_NUM];    ///< [i][j]: i is for active node Id, j is neighbor node id.
#endif
}topo_t;


typedef struct
{
    routePara_t       next1Hop[MAX_NODE_NUM];      ///< index is for NodeId of destination node, value is for main and 2nd nodeId of next 1 hop to this destination node.           
}routTable_t;




/*!<  The tatol node information Base. */
typedef  struct
{
    localNodeInfos_t      localNodeInfos;     ///< infos for local node
    neighborList_t        nList;              ///< list of 1 hop and 2 hop neighbor node
    routTable_t           routeTable;         ///< routeTable: index is for destion node, value is for next hop node
    topo_t                topo; 
}nodeInfosBase_t;

#pragma pack()
extern nodeInfosBase_t nodeInfosBase;


extern localNodeInfos_t      localNodeInfos;     ///< infos for local node
extern neighborList_t        nList;              ///< list of 1 hop and 2 hop neighbor node
extern routTable_t           routeTable;         ///< routeTable: index is for destion node, value is for next hop node
extern topo_t                topo;
extern u8                    max_node_cnt;       ///< maximum number of nodes supported, set by central node  
extern u8                    g_nw_sched_reinit_req; ///< set when max_node_cnt changed via AT; NW task rebuilds schedule
extern u8                    default_nw_type;
extern u8                    default_d2d_sf_config;
extern u8                    default_star_sf_config;

extern u8                    fixFreqSetFlag;  //1: fix freq seted, 0: clear fix freq using
extern u8                    fixedFreqChan;
extern u16                    fixFreqStartSupf;
extern u8                    hasUptFixFreq;

extern u8                    whiteList[MAX_NODE_NUM][MAC_ADDR_LEN];
/*
 * FUNCTIONS DECLARATION
 ****************************************************************************************
 */
u8 get_networkId(void);

topo_t* get_topology(void);

routTable_t* get_route(void);

neighborList_t* get_neighbour_list(void);

localNodeInfos_t* get_local_node_infos(void);

nNodefor1Hop_t* get_1_hop_neighbour_infos(u8 nodeId);

nNodefor2Hop_t* get_2_hop_neighbour_infos(u8 nodeId);

u8 get_own_node_id(void);

void set_own_node_id(u8 nodeId);

void set_own_mac_address(u8* addr);

u8* get_own_mac_address(void);

u8 get_own_node_role(void);
void set_own_node_role(u8 role);
u8 get_own_father_node(void);
void set_own_father_node(u8 fatherNodeId);

u8 check_is_1hop_nbr(u8 nodeId);

u32 query_1hop_neighbor_map(void);

void centra_node_init(void);

void nw_node_Infos_base_Init(void);

/*! For conveniently using sf and sfn. */
u8 get_radio_frame_sn(void);
u8 get_subframe_sn(void);
u16 get_superframe_sn(void);
void nw_node_param_config(void * msgBody);
void nw_LoadParaCfg();

u32 get_own_connectMap(u32 ownNodeId);
u8  check_node_is_exist(u8 nodeId);
void setLockFreqPara(u8 enable,u32 freq);


#endif
