/**
 ****************************************************************************************
 *
 * @file node_infos_base.c
 *
 * @brief The definitions of api functions that handles variables in node_infos_base.h .
 *
 * Copyright (C) Inspur Group. 2024
 *
 ****************************************************************************************
 */

/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include "node_infos_base.h"
#include "ps_sw_config.h"
#include "nw_access.h"







/*
 * DEFINES
 ****************************************************************************************
 */







 /*
 * VARIABLE DEFINITIONS
 *****************************************************************************************
 */
localNodeInfos_t      localNodeInfos = { 0 };     ///< infos for local node
neighborList_t        nList = { 0 };              ///< list of 1 hop and 2 hop neighbor node
routTable_t           routeTable = { 0 };         ///< routeTable: index is for destion node, value is for next hop node
topo_t                topo = { 0 };
u8                    max_node_cnt = MAX_NODE_NUM;  //6;   //MAX_NODE_NUM;
u8                    default_nw_type = DEFAULT_NW_TYPE;  //NW_D2D:0x01,NW_STAR:0x02,NW_CHAIN:0x03,NW_MESH:0x04
u8                    g_nw_sched_reinit_req = 0;
u8                    default_d2d_sf_config = DEFAULT_D2D_SF_CONFIG;
u8                    default_star_sf_config = DEFAULT_STAR_SF_CONFIG;

u8                    fixFreqSetFlag = 0;   
u8                    fixedFreqChan = 0; 
u16                   fixFreqStartSupf = 0;
u8                    hasUptFixFreq = 0;

nodeInfosBase_t nodeInfosBase = { 0 };

const unsigned char own_mac_address[] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06 };

u8 g_psTestRealNodeInfo = 0;

u8  whiteList[MAX_NODE_NUM][MAC_ADDR_LEN] = {0}; 


/*
 * CONSTANTS DEFINITION
 *****************************************************************************************
 */







/*
 * LOCAL FUNCTIONS DEFINITION
 ****************************************************************************************
 */










/*
 * EXPORTED FUNCTION DEFINITIONS
 ****************************************************************************************
 */

/**
 ****************************************************************************************
 * @brief To get the pointer of global variable, topo, from node infos base.
 *
 * @param[in]
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
  _NO_INSTRUMENT_   u8 get_networkId(void)
{
    return localNodeInfos.networkId;
}

  _NO_INSTRUMENT_   topo_t* get_topology(void)
{
    return &topo;
}

u8  check_node_is_exist(u8 nodeId)
{
    if(nodeId == UNASSIGNED_NODE_ID  || nodeId >= MAX_NODE_NUM)
    {
        return 0;
    }

    return (topo.heartbeat & (1 << (nodeId -1)));
}
  _NO_INSTRUMENT_   routTable_t* get_route(void)
{
    return &routeTable;
}

  _NO_INSTRUMENT_   neighborList_t* get_neighbour_list(void)
{
    return &nList;
}

  _NO_INSTRUMENT_   localNodeInfos_t* get_local_node_infos(void)
{
    return &localNodeInfos;
}


  _NO_INSTRUMENT_   nNodefor1Hop_t* get_1_hop_neighbour_infos(u8 nodeId)
{
    return &(nList.node1Hop[nodeId - 1]);
}

  _NO_INSTRUMENT_   nNodefor2Hop_t* get_2_hop_neighbour_infos(u8 nodeId)
{
    return &(nList.node2Hop[nodeId - 1]);
}

u8 check_is_1hop_nbr(u8 nodeId)
{
    if(nodeId == UNASSIGNED_NODE_ID  || nodeId >= MAX_NODE_NUM)
    {
        return 0;
    }

    return nList.nListFor1HopMap & (1 << (nodeId -1));
}

u32 query_1hop_neighbor_map(void)
{
     return nList.nListFor1HopMap;
}

  _NO_INSTRUMENT_   u8 get_own_node_id(void)
{
      //return (localNodeInfos.nodeId);
#ifdef PS_TEST
    if(g_psTestRealNodeInfo)
    {
        return (localNodeInfos.nodeId);        
    }
    else
    {
        return 0x0a;        
    }
#else
    return (localNodeInfos.nodeId);
#endif
}


  _NO_INSTRUMENT_   void set_own_node_id(u8 nodeId)
{
    localNodeInfos.nodeId = nodeId;
}

  _NO_INSTRUMENT_   u8* get_own_mac_address(void)
{
    return (u8*)(&(localNodeInfos.mac));
}

  _NO_INSTRUMENT_   void set_own_mac_address(u8* addr)
{
    u8* localMac = get_own_mac_address();

    memcpy(localMac, addr, 6);
}

  _NO_INSTRUMENT_   u8 get_own_node_role(void)
{
    return (localNodeInfos.role);
}

  _NO_INSTRUMENT_   void set_own_node_role(u8 role)
{
    u8 myNodeId = get_own_node_id();

    localNodeInfos.role = role;
    if ((myNodeId >= 1) && (myNodeId <= MAX_NODE_NUM))
    {
        /* Beacons advertise the topology self record, so keep it in sync. */
        get_topology()->role[myNodeId - 1] = role;
    }
}


  _NO_INSTRUMENT_   u8 get_own_father_node(void)
{
    return (localNodeInfos.fatherNodeId);
}
  _NO_INSTRUMENT_   void set_own_father_node(u8 fatherNodeId)
{
    u8 myNodeId = get_own_node_id();

    localNodeInfos.fatherNodeId = fatherNodeId;
    if ((myNodeId >= 1) && (myNodeId <= MAX_NODE_NUM))
    {
        /* Rank selection walks topology.fatherNodeId[], not localNodeInfos. */
        get_topology()->fatherNodeId[myNodeId - 1] = fatherNodeId;
    }
}
void centra_node_init(void)
{
    localNodeInfos_t* ptr = get_local_node_infos();
    topo_t* topoPtr = get_topology();  
    u8 nodeId = ptr->nodeId;   //if nodeId hasn't been configured, set 1.

    
    //ptr->nodeId = nodeId;    //set nodeId
    ptr->fatherNodeId = 0;    //no father node
    ptr->layer = 1;
    ptr->role = CENTRA_NODE;    //set role
    ptr->txTaAdj = 0;          //a (re)elected root starts a new clock reference
    ptr->updateRefClkEn = 0;
    ptr->schdlInfos.minIntvBetween2CtrlSf = MIN_INTV_BETWEEN_TWO_CTRLSF;

    topoPtr->fatherNodeId[nodeId-1] = 0;
    topoPtr->taBaseCentra[nodeId-1] = 0;
    topoPtr->role[nodeId-1] = ptr->role;       //set own role in topo
    topoPtr->heartbeat |= (1L<<(nodeId-1));    //set heart beat 
    memcpy(&topoPtr->mac[nodeId-1], get_own_mac_address(), 6);   //set mac address
}


void nw_node_Infos_base_Init(void)
{
    u8 i = 0;
    localNodeInfos_t* ptr = get_local_node_infos();
    memset(&localNodeInfos, 0, sizeof(localNodeInfos_t));
    memset(&nList, 0, sizeof(neighborList_t));
    memset(&routeTable, 0, sizeof(routTable_t));
    memset(&topo, 0, sizeof(topo_t));
    /* Topology roles: INVALID_NODE_TYPE (not CENTRA_NODE==0) marks an unknown/
     * cleared role, otherwise zero-initialized topology looks like a valid root. */
    for (i = 0; i < MAX_NODE_NUM; i++)
        topo.role[i] = INVALID_NODE_TYPE;

    memset(&topo.heartBeatTim[0], 0xff, MAX_NODE_NUM * 2);  ///< for use 0xffff to indicate it is empty and invalid.

    for (i = 0;i < MAX_NODE_NUM; i++)
    {
        nList.node1Hop[i].heartBeatTim = 0xffff;
    }
    
    set_own_mac_address((u8*)&own_mac_address);

    ptr->ver = SOFT_VER;  //soft version
    ptr->ctrlSfConf = DEFAULT_CTRL_SF_CONFIG_1;  //

    ptr->taSyncPeriod = TA_SYNC_PERIOD_CONFIG_4;  //
    ptr->txPower = DEFAULT_TX_POWER_2;    //
    ptr->freqBand = DEFAULT_FREQ_BAND;    //
    ptr->networkId = DEFAULT_NETWORK_ID;   //
    ptr->netType = MESH_NETWORK_TYPE;   //mesh

    //
    //ptr->harqProcessNum = 0;   //disable harq
    //
    ptr->rbResourceAlloc.rbTypeHasHarq = 5; //type2,localize,20M
    ptr->rbResourceAlloc.rbStartIdxOfHarq = 0;
    ptr->rbResourceAlloc.rbLenOfHarq = 50;
    ptr->rbResourceAlloc.rbStartIdxOfDataHasHarq = 50;
    ptr->rbResourceAlloc.rbLenOfDataHasHarq = 50;

    ptr->rbResourceAlloc.rbTypeNoHarq = 2;  //type0,20M
    ptr->rbResourceAlloc.rbAllocOfDataNoHarq.rbgBitMap = 0xFFFFFFFF;

    #ifndef WIN32
    nw_LoadParaCfg();
    #endif
    
}

  _NO_INSTRUMENT_  
u8 get_radio_frame_sn(void)
{
    return localNodeInfos.radioFrame;
}

  _NO_INSTRUMENT_  
u8 get_subframe_sn(void)
{
    return localNodeInfos.subframe;
}

  _NO_INSTRUMENT_  
u16 get_superframe_sn(void)
{
    return localNodeInfos.superFrame;
}

_NO_INSTRUMENT_ 
u32 get_own_connectMap(u32 ownNodeId)
{
    return topo.connectMap[ownNodeId-1];
}

void nw_node_param_config(void * msgBody)
{
    APP_NW_NODE_PARAM_CONFIG_MSG_S* cfPtr = (APP_NW_NODE_PARAM_CONFIG_MSG_S*)msgBody;
    localNodeInfos_t* ptr = get_local_node_infos();

    /*! Config local node id */
    if (cfPtr->nodeIdBit)
    {
        ptr->nodeId = cfPtr->nodeId;  //
    }

    /*! Config network type, such as mesh, star, chain, .etc.*/
    if (cfPtr->nwTypeBit)
    {
        ptr->netType = cfPtr->nwType;  //
    }

    /*! Config network Id */
    if (cfPtr->nwIdBit)
    {
        ptr->networkId = cfPtr->nwId;   //
    }

    /*! Config operation frequency band */
    if (cfPtr->freqBandBit)
    {
        ptr->freqBand = cfPtr->freqBand; //
    }

    /*! Config physical bandwidth */
    if (cfPtr->bandwidthBit)
    {
        ptr->bw = cfPtr->bw; //
        switch (ptr->bw)
        {
            case 0: // 5M
                ptr->rbResourceAlloc.rbTypeHasHarq = 3; //type0,localize,5M
                ptr->rbResourceAlloc.rbStartIdxOfHarq = 0;
                ptr->rbResourceAlloc.rbLenOfHarq = 10;
                ptr->rbResourceAlloc.rbStartIdxOfDataHasHarq = 10;
                ptr->rbResourceAlloc.rbLenOfDataHasHarq = 15;
                ptr->rbResourceAlloc.rbTypeNoHarq = 2; //type0
                break;
            case 1: // 10M
                ptr->rbResourceAlloc.rbTypeHasHarq = 4; //type0,localize,10M
                ptr->rbResourceAlloc.rbStartIdxOfHarq = 0;
                ptr->rbResourceAlloc.rbLenOfHarq = 15;
                ptr->rbResourceAlloc.rbStartIdxOfDataHasHarq = 15;
                ptr->rbResourceAlloc.rbLenOfDataHasHarq = 35;
                ptr->rbResourceAlloc.rbTypeNoHarq = 2; //type0
                break;
            default: // 20M
                ptr->rbResourceAlloc.rbTypeHasHarq = 5; //type2,localize,20M
                ptr->rbResourceAlloc.rbStartIdxOfHarq = 0;
                ptr->rbResourceAlloc.rbLenOfHarq = 50;
                ptr->rbResourceAlloc.rbStartIdxOfDataHasHarq = 50;
                ptr->rbResourceAlloc.rbLenOfDataHasHarq = 50;
                ptr->rbResourceAlloc.rbTypeNoHarq = 2;  //type0,20M
                break;                                 
        }
    }

    /*! Config tx power in dbm*/
    if (cfPtr->txPowerBit)
    {
        ptr->txPower = cfPtr->txPower;  //
    }

    /* Config number of gap ofdm of physical frame, 1,2, 6 */
    if (cfPtr->gapTypeBit)
    {
        ptr->gapType = cfPtr->gapType;  //
    }

    /*! Config ta adjustment period of the whole net */
    if (cfPtr->taSyncPerdBit)
    {
        ptr->taSyncPeriod = cfPtr->taSyncPerd;  //
    }

    /*! Config ta adjustment period of the whole net */
    if (cfPtr->categoryBit)
    {
        ptr->node_category = cfPtr->category;  //
    }

    /*! Config ta adjustment period of the whole net */
    if (cfPtr->tx_ante_bit)
    {
        ptr->tx_ante_bitmap = cfPtr->tx_ante_bitmap;  //
    }

    /*! Config ta adjustment period of the whole net */
    if (cfPtr->rx_ante_bit)
    {
        ptr->rx_ante_bitmap = cfPtr->rx_ante_bitmap;  //
    }

}

void setLockFreqPara(u8 enable,u32 freq)
{
    fixFreqSetFlag = enable;
    
    //ÐèÒª×ª»»£¿£¿
    fixedFreqChan = (u8)freq;
}


