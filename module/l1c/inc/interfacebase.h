/**************************************************************************/
/*                                                                                                                        */
/*                              Copyright (c) Inspur. All rights reserved.                                   */
/*                                                                                                                        */
/**************************************************************************/
#if 0
#ifndef NODEINFOSBASE_H
#define NODEINFOSBASE_H
#include "son_common.h"
/*!
 *    The element is for recording demand of data sf of local node.
 *    Total dataSfDemand is for the total demand of data sf including all granded and required.
 *    grantedDataSfNum is for having been granted but not to use.
 *    waitingForGrantDataSfNum is for having txed bandwith requiremnt and waiting for granting.
 */
typedef struct
{
    u16 tatalDataSfNum;
    u8  grantedDataSfNum;
    u8  waitingForGrantDataSfNum;
}bandReqInfos_t;


/*! using to mark the sf purpose*/
typedef u8   sfIndMap_t[4][10];                 ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is target and 0 is free.
typedef  u8     routeTable_t[32];
typedef  u8     macAddr_t[6];
/*!<  scheduling informations for given node  */
typedef struct
{
    u16                nextCompeteSfIndx;       ///< after n sfs(only includeing ctrl sf), node start to compete for ctrl sf 
    u16                minIntvBetween2CtrlSf;   ///< min interval between 2 successful ctrl sf tx   
}scheduleInfos_t;


/*!
 * Informations of 1 hop neighbor node
*/
typedef struct
{
    u8                nNodeId;
    macAddr_t         mac;
    u8                fatherId;
    u8                layer;
    u8                rssi;                      ///< the signal strength between 1 hop neighbor node and local node
    u8                payloadLvl;                ///< indicates that the payload level for 1 hop neighbor node
    u16               taAdj;                     ///< Propagation delay from 1hop neighbor node to local node  
    u8                mcs;                       ///< link quality between 1hop neighbor node and local, maping cqi
    u8                reqDataSfNum;              ///< Total number of data sf that is required by nNodeId in this scheduling period.
    sfIndMap_t        dataSfUsedMap;             ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is occupied and 0 is free. Updated when rxed bandconfirm
    sfIndMap_t        dataSfFreeMap;             ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is free and 0 is occupied by other node. Updated when rxed bandreq from this node.
    scheduleInfos_t   schdlInfos;                ///< scheduling infos for every of 1 hop neighbor node       
}nNodefor1Hop_t;


/*!< Informations of 2 hop neighbor node */
typedef struct
{
    u8                nNodeId;
    sfIndMap_t        dataSfUsedMap;               ///< [i][j]: i is for 4 region, one bit is for sf in jth byte, 1 is occupied and 0 is free. Updated when rxed bandOccupiedUpg
    scheduleInfos_t   schdlInfos;                  ///< scheduling informations for 2 hop neighbor node.
}nNodefor2Hop_t;



/*!<  for conveniently management */
typedef struct
{
    u8                 nListUpgIdx;
    u32                nListFor1HopMap;         ///< map for 1 hop neighbor node,  bit0 is for nodeId=1, bit1 is for nodeId=2,  bit1=1 indicate that node 2 is 1 hop neighbor node.
    u32                nListFor2HopMap;         ///< map for 2 hop neighbor node,  bit0 is for nodeId=1, bit1 is for nodeId=2,  bit1=1 indicate that node 2 is 2 hop neighbor node.
    nNodefor1Hop_t     node1Hop[32];            ///< i is for node informations of 1 hop nodeId (i+1), if biti=1 in nListFor1HopMap.
    nNodefor2Hop_t     node2Hop[32];            ///< i is for node informations of 2 hop nodeId (i+1), if biti=1 in nListFor2HopMap.
}neighborList_t;
/*!<  for conveniently management */
typedef struct
{
    u8                ver;
    u8                nodeId;
    u8                layer;
    u8                role;
    u8                fatherNodeId;           ///< the father proxy node
    u8                networkId;
    macAddr_t         mac;
    u8                taSyncPeriod;           ///< rxed the period of tx ta adjust.
    u8                txPower;
    u8                freqBand;
    u8                radioFrame;
    u8                subframe;
    u16               txTa;                   ///< recorded the ta for tx adjustment
    scheduleInfos_t   schdlInfos;             ///< scheduling informations for local node
    bandReqInfos_t    dataSfDemand;           ///< data sf demand for loca node
    /*!< Updated when rxed bandConfirm or bandOccupiedUpg from 1 hop neighbor node, or After having txed bandConfirm.   */
    sfIndMap_t        dataSfFreeMap;          ///< [i][j]: i is for 4 region, one bit is for one sf in jth byte, 1 is free and 0 is occupied by other node.     
    sfIndMap_t        allocatedSfMap;         ///< indicate which sf, including ctrl sf and data sf, is allocated to self. Updated ctrl sf when meshelection is suc. Updated when bandconfirm has been txed.
}localNodeInfos_t;





typedef struct
{
    u8           fatherNodeId[32];             ///< index is on behalf of nodeId, value is for fatherId.
    macAddr_t    mac[32];                      ///< index is for nodeId€€ u8[6] is for mac address.
    u32          connectMap[32];               ///< index is for node Id,  value is the map between this nodeId and other node. bits0 is for node 1, bit31 is for node 32, bitValue=1 indicated where exits connection. 
}topo_t;


/*!<  The tatol node information Base. */
typedef  struct
{
    localNodeInfos_t      localNodeInfos;     ///< infos for local node
    neighborList_t        nList;              ///< list of 1 hop and 2 hop neighbor node
    routTable_t           routeTable;         ///< routeTable: index is for destion node, value is for next hop node
    topo_t                topo;
}nodeInfosBase_t;
#endif
#endif


