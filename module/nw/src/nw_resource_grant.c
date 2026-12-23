/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include <assert.h>
#include <string.h>
#include "node_infos_base.h"
#include "nw_resource_grant.h"
#include "nw_access.h"
#include "routing.h"
#include "nw_sf_scheduler.h"
#include "mac_common.h"
#include "psinterface.h"
#include "ps_sw_config.h"

extern u8 txMacUrgentActiveTo(u8 dstNodeId);


#ifdef __cplusplus
extern "C" {
#endif

#if defined(DYNAMIC_SF_ALLOC) && !defined(DYNAMIC_SF_ALLOC_MFTDMA)

//#define SUPPORT_PTP_OPTIMIZE
/*
 * constant,macro and global variable definition
 ****************************************************************************************
 */

#undef  THIS_MODULE
#define THIS_MODULE MODULE_NW

#define MAX_SF0_NUM                        (2)   
#define MAX_CONTROLFRAME_NUM               (6)
#define ALLOCATION_FRAME_PERIOD            (8)
/* moved to nw_resource_grant.h */
/* Worst-case ARQ feedback SDU in one FI control cell for the current
 * TX AM window: 6 B fixed + 8 x u16 bitmap words (128-SDU window),
 * plus the MAC SDU subheader and alignment margin. */
#define NW_RG_ARQ_FB_MAX_BYTES   (ARQ_FEEDBACK_SDU_INFO_FIX_PART_LEN + \
                                  (((TX_AM_ARQ_MAX_WIN_LEN + 15U) / 16U) * 2U))
#define NW_RG_ARQ_FB_ALLOWANCE   (NW_RG_ARQ_FB_MAX_BYTES + MAC_HEADER_SDU_OVERHEAD_LEN + 4U)


/* hysteresis to suppress demand jitter: only change allocation when demand
 * differs from current allocation by more than this margin, and limit the
 * change per FI period to avoid frequent RU pre-emption/release. */
#define DEMAND_JITTER_HYSTERESIS           (1)
#define DEMAND_JITTER_MAX_STEP             (1)

/* backlog-aware acceleration: when demand exceeds current allocation by
 * more than this threshold, bypass normal hysteresis and increase faster
 * to clear accumulated data in MAC buffer. */
#define DEMAND_JITTER_BACKLOG_THRESH       (2)
#define DEMAND_JITTER_BACKLOG_MAX_STEP     (2)

/* FIDBG test knob (AM window/RTT experiment):
 * force the slave (node2) to keep at least this many TX RUs toward node1,
 * and cap node1's downlink allocation so those RUs stay free.  The node2
 * RUs are selected with a stride coprime to resourceUnitNum (32) so they
 * are spread across the 80ms period instead of clustering at one frame.
 * Set FIDBG_NODE2_MIN_TX_RU to 0 to disable the test. */
#define FIDBG_NODE2_MIN_TX_RU              (4)
#define FIDBG_NODE2_TX_STRIDE              (9)
#define FIDBG_NODE2_TX_BASE                (9)   /* (2*17 + 1*7) % 32 */

/* The adaptive policy below replaces the fixed "give node2 4 RUs" knob with
   demand/feedback-driven placement.  Keep the knob only as the fallback. */
#if NW_RG_AM_UM_ADAPT
#undef  FIDBG_NODE2_MIN_TX_RU
#define FIDBG_NODE2_MIN_TX_RU              (0)
#endif

static void release_resource_with_jitter(u8 dstNodeId, u8 number);
static void schedule_fi_control_sf(void);

/* FIDBG: dump the per-RU state once per 80 ms allocation period.
 * FIDBG_RU_DUMP_ALL = 1 prints all resourceUnitNum RUs; set to 0 to print
 * only RUs with a non-free FI or a non-zero allocate-table entry. */
#define FIDBG_RU_DUMP       1
#define FIDBG_RU_DUMP_ALL   1
#if FIDBG_RU_DUMP
static void fidbg_dump_ru_status(void);
#endif


/*! PHY FRAME TYPE */
typedef enum
{
    PHY_SF_TYPE_1 = 0, //OneGPWithAGC
    PHY_SF_TYPE_2 = 1, //OneGPWithOutAGC
    PHY_SF_TYPE_3 = 2, //TwoGPWithAGC
    PHY_SF_TYPE_4 = 3, //TwoGPWithOutAGC
    PHY_SF_TYPE_5 = 4, //SixGPWithAGC
    PHY_SF_TYPE_6 = 5, //SixGPWithOutAGC
    PHY_SF_TYPE_7 = 6, //ZeroGPWithAGC
    PHY_SF_TYPE_8 = 7, //ZeroGPWithOutAGC
    PHY_SF_TYPE_MAX = 9
}phy_sf_type_t;

/*! constant*/
u8 PHY_SF_TYPE_OF_FIRST;
u8 PHY_SF_TYPE_OF_LAST;
u8 PHY_SF_TYPE_OF_MIDDLE;
u8 PHY_SF_TYPE_OF_SINGLE;

resourceAllocateStatus_t resourceAllocateTable[MAX_RESOURCE_UNIT_NUM];   //resource allocation table 

frameResourceInfos_t     frameResourceInfos;                             //FI information
bandAllocateInfos_t      bandInfosOfLocalNode;                           //band allocation infomation

u8 resourceUnitNum;     //number of resource unit based on special frame configration
resourceUnitMapTable_t resourceUnitMapTable;    //translation table between resource unit number and frame/subframe number

static resourceUnitStatus_t resourceLinkReports[MAX_NODE_NUM][MAX_RESOURCE_UNIT_NUM];
static nwNeighborDemandInfo_t s_neighborDemandInfo[MAX_NODE_NUM];
static u16 s_fiDemandSeq = 0;
/* FI-level minimal release/claim handshake state, indexed by peer node - 1.
 * The FI message carries a bounded table of active peers; local state can
 * still remember per-neighbour TTLs independently. */
static u64 s_localOfferMask[MAX_NODE_NUM];
static u16 s_localOfferSeq[MAX_NODE_NUM];
static u8  s_localOfferAge[MAX_NODE_NUM];
static u64 s_peerOfferMask[MAX_NODE_NUM];
static u16 s_peerOfferSeq[MAX_NODE_NUM];
/* RUs offered by a neighbour to some other node: reserve them locally so a
 * non-target neighbour cannot consume the offered set before the target
 * claims it. */
static u64 s_remoteOfferReserve[MAX_NODE_NUM];
static u64 s_localCommitMask[MAX_NODE_NUM];
static u16 s_localCommitSeq[MAX_NODE_NUM];
static u8  s_localCommitAge[MAX_NODE_NUM];

#if NW_RG_CENTRAL_SCHED
static u64 s_centralApplied[NW_RG_CENTRAL_MAX_NODES][NW_RG_CENTRAL_MAX_NODES];
static u64 s_centralPending[NW_RG_CENTRAL_MAX_NODES][NW_RG_CENTRAL_MAX_NODES];
static u16 s_centralAppliedEpoch;
static u16 s_centralPendingEpoch;
static u16 s_centralEpochSeq;
static u8  s_centralPendingValid;
static u8  s_centralAppliedValid;
static u8  s_centralPendingHold;
static u8  s_centralCooldown;
static u8  s_centralTakeoverHold;
static u16 s_centralLoggedEpoch;
static u8  s_centralCoordinatorId;
static u8  s_centralMasterSeen;
static u16 s_centralMasterLastRxPeriod;
static volatile u8 s_centralMasterRxActivity;
static u16 s_centralPeriodCounter;
static u8  s_neighborParent[MAX_NODE_NUM];
static u8  s_neighborFiSeen[MAX_NODE_NUM];
static u16 s_neighborLastFiPeriod[MAX_NODE_NUM];
static u32 s_centralDescendantMap;

extern u8 find_nexthop(u8 dest);

static BOOL rg_central_active(void)
{
#if NW_RG_CENTRAL_SCHED
    u8 myId = get_own_node_id();
    /* The scheduler mode is selected at build time by NW_RG_NETWORK_MAX_NODES.
     * Keep the node-count guard as a safety check against a mismatched build;
     * a >8-node deployment must be built with the distributed scheduler. */
    return (myId != 0) &&
           (myId <= NW_RG_CENTRAL_MAX_NODES) &&
           (max_node_cnt <= NW_RG_CENTRAL_MAX_NODES);
#else
    return FALSE;
#endif
}

static u8 rg_central_parent_node(void)
{
    u8 myId = get_own_node_id();
    u8 parent;

    if(myId == s_centralCoordinatorId)
    {
        return 0;
    }
    parent = find_nexthop(s_centralCoordinatorId);
    if((parent == 0) || (parent == myId) ||
       (parent > NW_RG_CENTRAL_MAX_NODES))
    {
        parent = get_local_node_infos()->fatherNodeId;
    }
    if((parent == 0) || (parent == myId) ||
       (parent > NW_RG_CENTRAL_MAX_NODES))
    {
        parent = 0;
    }
    return parent;
}

static u8 rg_central_tree_max_depth(void)
{
    u8 myId = get_own_node_id();
    u8 maxDepth = 0;
    u8 i;

    for(i = 1; (i <= NW_RG_CENTRAL_MAX_NODES) && (i <= max_node_cnt); i++)
    {
        RoutingTableEntry *pEntry;
        if(i == myId)
        {
            continue;
        }
        pEntry = find_route_entry((u8)(i - 1U));
        if((pEntry != NULL) && (pEntry->hopCount > maxDepth) &&
           (pEntry->hopCount < 0xFEU))
        {
            maxDepth = pEntry->hopCount;
        }
    }
    if(maxDepth == 0)
    {
        maxDepth = (max_node_cnt > 1U) ? (u8)(max_node_cnt - 1U) : 1U;
    }
    return maxDepth;
}

static void rg_central_rebuild_descendants(void)
{
    u8 i;
    u8 myId = get_own_node_id();
    s_centralDescendantMap = 0;
    for(i = 0; i < NW_RG_CENTRAL_MAX_NODES; i++)
    {
        if((i != (u8)(myId - 1U)) && (s_neighborParent[i] == myId))
        {
            s_centralDescendantMap |= (1UL << i);
        }
    }
}

/* A takeover must never reuse an epoch that the old coordinator may still be
 * issuing.  Jump beyond the highest locally known applied/pending epoch plus
 * a guard that covers the master-timeout window. */
static void rg_central_epoch_jump_for_takeover(void)
{
    u16 baseEpoch = 0;

    if(s_centralAppliedValid)
    {
        baseEpoch = s_centralAppliedEpoch;
    }
    if(s_centralPendingValid &&
       ((s16)(s_centralPendingEpoch - baseEpoch) > 0))
    {
        baseEpoch = s_centralPendingEpoch;
    }
    if((s16)(s_centralEpochSeq - baseEpoch) <
       (s16)NW_RG_CENTRAL_TAKEOVER_EPOCH_GUARD)
    {
        s_centralEpochSeq =
            (u16)(baseEpoch + (u16)NW_RG_CENTRAL_TAKEOVER_EPOCH_GUARD);
    }
}

static void rg_central_take_coordinator(u8 failedParent, const char *pReason)
{
    u8 myId = get_own_node_id();
    if((myId == 0) || (myId > NW_RG_CENTRAL_MAX_NODES))
    {
        return;
    }
    if((failedParent >= 1U) && (failedParent <= MAX_NODE_NUM))
    {
        memset(&s_neighborDemandInfo[failedParent - 1U], 0,
               sizeof(s_neighborDemandInfo[failedParent - 1U]));
        s_centralDescendantMap &= ~(1UL << (failedParent - 1U));
    }
    s_centralCoordinatorId = myId;
    rg_central_epoch_jump_for_takeover();
    s_centralTakeoverHold = (s_centralAppliedValid && (s_centralDescendantMap != 0)) ?
        (u8)NW_RG_CENTRAL_TAKEOVER_HOLD_EPOCHS : 0;
    s_centralPendingValid = 0;
    s_centralCooldown = 0;
    s_centralMasterSeen = 1;
    s_centralMasterLastRxPeriod = s_centralPeriodCounter;
    plLog(INF, "FIDBG central coordinator: node=%u take over (%s, failedParent=%u)\r\n",
        (unsigned int)myId, (pReason != NULL) ? pReason : "tree",
        (unsigned int)failedParent);
}

static u8 rg_central_link_id(u8 src, u8 dst)
{
    return (u8)(((src - 1U) * NW_RG_CENTRAL_MAX_NODES) + (dst - 1U));
}

static void rg_central_link_decode(u8 linkId, u8 *pSrc, u8 *pDst)
{
    *pSrc = (u8)((linkId / NW_RG_CENTRAL_MAX_NODES) + 1U);
    *pDst = (u8)((linkId % NW_RG_CENTRAL_MAX_NODES) + 1U);
}

static u8 rg_central_fb_pack(u8 ownFb, u8 peerFb)
{
    if(ownFb > 15U)
    {
        ownFb = 15U;
    }
    if(peerFb > 15U)
    {
        peerFb = 15U;
    }
    return (u8)((ownFb & 0x0FU) | ((peerFb & 0x0FU) << 4));
}

static u8 rg_central_pack_grant(frameResourceInfos_t *pFi,
                                const u64 pMasks[NW_RG_CENTRAL_MAX_NODES][NW_RG_CENTRAL_MAX_NODES],
                                u8 useFilter, u32 filterMap)
{
    u8 tx;
    u8 dst;
    u8 count = 0;

    memset(pFi->centralGrantLinkId, 0, sizeof(pFi->centralGrantLinkId));
    memset(pFi->centralGrantLinkMask, 0, sizeof(pFi->centralGrantLinkMask));
    for(tx = 0; tx < NW_RG_CENTRAL_MAX_NODES; tx++)
    {
        if(useFilter && ((filterMap & (1UL << tx)) == 0))
        {
            continue;
        }
        for(dst = 0; dst < NW_RG_CENTRAL_MAX_NODES; dst++)
        {
            if((tx == dst) || (pMasks[tx][dst] == 0))
            {
                continue;
            }
            if(count >= NW_RG_CENTRAL_MAX_LINKS)
            {
                break;
            }
            pFi->centralGrantLinkId[count] =
                rg_central_link_id((u8)(tx + 1U), (u8)(dst + 1U));
            pFi->centralGrantLinkMask[count] = pMasks[tx][dst];
            count++;
        }
    }
    pFi->centralGrantLinkCount = count;
    return count;
}

static void rg_central_unpack_grant(const frameResourceInfos_t *pMsg,
                                    u64 pMasks[NW_RG_CENTRAL_MAX_NODES][NW_RG_CENTRAL_MAX_NODES])
{
    u8 i;
    u8 count = pMsg->centralGrantLinkCount;

    memset(pMasks, 0,
           sizeof(u64) * NW_RG_CENTRAL_MAX_NODES * NW_RG_CENTRAL_MAX_NODES);
    if(count > NW_RG_CENTRAL_MAX_LINKS)
    {
        count = NW_RG_CENTRAL_MAX_LINKS;
    }
    for(i = 0; i < count; i++)
    {
        u8 src;
        u8 dst;
        rg_central_link_decode(pMsg->centralGrantLinkId[i], &src, &dst);
        if((src == 0) || (src > NW_RG_CENTRAL_MAX_NODES) ||
           (dst == 0) || (dst > NW_RG_CENTRAL_MAX_NODES) ||
           (src == dst))
        {
            continue;
        }
        pMasks[src - 1U][dst - 1U] = pMsg->centralGrantLinkMask[i];
    }
}

static void rg_central_apply_pending(void);
static void rg_central_compute_pending(void);
static void rg_central_rx_grant(const frameResourceInfos_t* pMsg);
static void nw_resource_grant_central_periodic_update(void);
#endif

static u64 rg_local_offer_all_mask(void)
{
    u64 mask = 0;
    u8 i;
    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        mask |= s_localOfferMask[i];
    }
    return mask;
}

static u64 rg_peer_offer_all_mask(void)
{
    u64 mask = 0;
    u8 i;
    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        mask |= s_peerOfferMask[i];
    }
    return mask;
}

static u64 rg_remote_offer_all_mask(void)
{
    u64 mask = 0;
    u8 i;
    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        mask |= s_remoteOfferReserve[i];
    }
    return mask;
}

/* Nodes we have actually heard FI from are directly visible even if the
 * beacon-derived one-hop list has not caught up yet.  The two-hop bitmap in a
 * full mesh also echoes those direct neighbours, so it must not block their
 * allocations. */
static u32 rg_direct_known_map(void)
{
    u32 map = get_neighbour_list()->nListFor1HopMap;
    u8 i;
    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        if(s_neighborDemandInfo[i].valid)
        {
            map |= (1UL << i);
        }
    }
    return map;
}

static BOOL isExposedResourceReusable(u8 resourceIdx, u8 dstNodeId);
static u8 getLocalTxDstNode(u8 resourceIdx);

#if NW_RG_AM_UM_ADAPT
/* Set while the feedback pass is allocating its own feedback RUs: those
 * allocations must be allowed to use the peer-feedback reserve slots. */
static u8 rg_alloc_for_feedback = 0;
/* Set for this 80 ms period if any local link is an AM sender, i.e. it needs
 * the peer to transmit ARQ feedback at the configured target. */
static u8 rg_peer_fb_reserve_active = 0;
/* Exact RU mask reserved for the peer's extra feedback opportunities.  With
 * max_node_cnt=2 the peer's 10 ms grid midpoints are exactly this node's own
 * 20 ms SF1 grid positions, so we can reserve 4 RUs instead of the fallback
 * 8-position stride mask.  Zero means use the stride fallback. */
static u64 rg_peer_fb_exact_mask = 0;
#endif

/**
  ****************************************************************************************
  * @brief initialize sf type constant 
  *        
  * @param[in] u8  gapNum             gap number,only support 1,2,6.
  *
  * @return void
  * 
  * @note   called in network layer initialization
  ****************************************************************************************
  */

void init_sfType_constant(u8 gapNum)
{
    //assert((gapNum == 1) || (gapNum == 2) || (gapNum == 6));
    if(gapNum != 1 && gapNum!= 2 && gapNum!= 6){
        plLog(ERR,"%s,%s:gapNum(%d) is not support",__FILE__,__FUNCTION__,(unsigned int)gapNum);
    }
    
    PHY_SF_TYPE_OF_FIRST  = PHY_SF_TYPE_7;
    PHY_SF_TYPE_OF_MIDDLE = PHY_SF_TYPE_8;
    switch(gapNum){
        case 1:
            PHY_SF_TYPE_OF_LAST   = PHY_SF_TYPE_2;
            PHY_SF_TYPE_OF_SINGLE = PHY_SF_TYPE_1;
        break;
        case 2:
            PHY_SF_TYPE_OF_LAST   = PHY_SF_TYPE_4;
            PHY_SF_TYPE_OF_SINGLE = PHY_SF_TYPE_3;
        break;
        case 6:
            PHY_SF_TYPE_OF_LAST   = PHY_SF_TYPE_6;
            PHY_SF_TYPE_OF_SINGLE = PHY_SF_TYPE_5;
        break;
        default:
            PHY_SF_TYPE_OF_LAST   = PHY_SF_TYPE_2;
            PHY_SF_TYPE_OF_SINGLE = PHY_SF_TYPE_1;
        break;
    }
}
/**
  ****************************************************************************************
  * @brief establish map table between resource unit number and frame/subframe number
  *        based on special frame configration 
  *        
  * @param[in] u8  sf0Num              sf0 number in current frame configration.
  * @param[in] u8  controlSubFrameNum  control subframe number in current frame configration
  *
  * @return void
  * 
  * @note   called in network layer initialization
  ****************************************************************************************
  */

void generate_resourceUnitMapTable(u8 sf0Num, u8 controlSubFrameNum)
{
    
    u8 numResourceUnitPerFrame;
    u8 i;
    u8 frameIdx = 0;
    u8 resourceUnitIdx = 0;
    u8 subFrameIdx = sf0Num + controlSubFrameNum - 1;
    //sf0Num must not be bigger than MAX_SF0_NUM
    //assert((sf0Num > 0) && (sf0Num <= MAX_SF0_NUM));
    if(sf0Num > MAX_SF0_NUM || sf0Num == 0){
        plLog(ERR,"%s,%s:sf0Num(%d) is not support",__FILE__,__FUNCTION__,(unsigned int)sf0Num);
    }

    //controlSumFrameNum must not be bigger than MAX_CONTROLFRAME_NUM
    //assert((controlSubFrameNum >= 0) && (controlSubFrameNum <= MAX_CONTROLFRAME_NUM));
    if(controlSubFrameNum > MAX_CONTROLFRAME_NUM){
        plLog(ERR,"%s,%s:controlSubFrameNum(%d) is not support",__FILE__,__FUNCTION__,controlSubFrameNum); 
    }

    //number of resource unit per frame
    numResourceUnitPerFrame = (u8)((10 - sf0Num - controlSubFrameNum)/NUMBER_SUBFRAME_PER_RESOURCEUNIT);

    //total number of resource units In one allocation period
    resourceUnitNum = numResourceUnitPerFrame * ALLOCATION_FRAME_PERIOD;
    //assert(resourceUnitNum <= MAX_RESOURCE_UNIT_NUM);
    if(resourceUnitNum > MAX_RESOURCE_UNIT_NUM){
        plLog(ERR,"%s,%s:resourceUnitNum(%d) is biger than MAX_RESOURCE_UNIT_NUM(%d)",__FILE__,__FUNCTION__,(unsigned int)resourceUnitNum,MAX_RESOURCE_UNIT_NUM);
    }
    
    //generate resource unit map table
    memset(&resourceUnitMapTable,0,sizeof(resourceUnitMapTable_t));
    resourceUnitMapTable.numOfResourceUnit = resourceUnitNum;

    while(frameIdx < ALLOCATION_FRAME_PERIOD){
        subFrameIdx = sf0Num + controlSubFrameNum;
        for(i = 0; i < numResourceUnitPerFrame; i++){
            resourceUnitMapTable.resourceUnitPos[resourceUnitIdx].frameNum      = frameIdx;
            resourceUnitMapTable.resourceUnitPos[resourceUnitIdx].firstSubFrame = subFrameIdx;
            if(i == numResourceUnitPerFrame - 1){       //the last resource unit of one frame
                resourceUnitMapTable.resourceUnitPos[resourceUnitIdx].numOfSubFrame = 10 - subFrameIdx;                
            }else{
                resourceUnitMapTable.resourceUnitPos[resourceUnitIdx].numOfSubFrame = NUMBER_SUBFRAME_PER_RESOURCEUNIT;    
                subFrameIdx += NUMBER_SUBFRAME_PER_RESOURCEUNIT;
            }
            resourceUnitIdx += 1;
        }
        frameIdx += 1;
    }
    //assert((resourceUnitIdx == resourceUnitNum)); 
    if(resourceUnitIdx != resourceUnitNum){
        plLog(ERR,"%s,%s:resourceUnitIdx(%d) is not equal to resourceUnitNum(%d)",__FILE__,__FUNCTION__,(unsigned int)resourceUnitIdx,(unsigned int)resourceUnitNum); 
    }   
}

/**
  ****************************************************************************************
  * @brief initilize frame infomation structure of local node  
  *        
  * @param[in] void.
  *
  * @return void
  * 
  * @note   called immediately after last FI has been send
  ****************************************************************************************
  */
  void init_frameInformation()
  {
    int i,j;
    u32 ptpLinkValidMap;
    u64 resourceOfUsedMap;
    u64 resourceOfWaitUsedMap;
    u8  resourceCnt;
    u8  preResourceCnt;  
    u8  myNodeId = get_own_node_id();
    resourceUnitStatus_t* pResourceUnitStatus;
    bandInfosOfLink_t*    pBandInfosOfLink;
    //clear frame information
    frameResourceInfos.resourceNum = resourceUnitNum;
    frameResourceInfos.nodeIdOfFI  = myNodeId;
    for(i = 0; i < resourceUnitNum; i++){
        pResourceUnitStatus = &frameResourceInfos.resourceUnitStatus[i];
        pResourceUnitStatus->busy    = 0;
        pResourceUnitStatus->ptpFlag = 0;
        pResourceUnitStatus->srcNodeId = 0;
        pResourceUnitStatus->dstNodeId = 0;
    }

    //set parameters of resource unit which has allocated to local node
    ptpLinkValidMap = bandInfosOfLocalNode.ptpLinkValidMap;
    for(i = 0; i < MAX_NODE_NUM; i++){
        //judge whether ptp link exit
        if((i != (myNodeId - 1)) && ((ptpLinkValidMap & (1UL << i)) != 0)){
            pBandInfosOfLink  = &bandInfosOfLocalNode.bandInfosOfLink[i];
            resourceOfUsedMap = pBandInfosOfLink->resourceOfUsedMap;
            resourceOfWaitUsedMap = pBandInfosOfLink->resourceOfWaitUsedMap;
            
            resourceCnt = 0;
            preResourceCnt = 0;
            for(j = 0; j < resourceUnitNum; j++){
                //judge whether resource unit has been allocated to local node
                if((resourceOfUsedMap & (1ULL << j)) != 0) {
                    resourceCnt += 1;

                    //update FI
                    pResourceUnitStatus = &frameResourceInfos.resourceUnitStatus[j];

                    //assert(pResourceUnitStatus->busy == 0);     //different ptp links of local node mustn't occupy the same resource
                    if(pResourceUnitStatus->busy != 0){
                        plLog(ERR,"%s,%s:resourceUnitStatus[%d].busy(%d) is not equal to 0",__FILE__,__FUNCTION__,j,pResourceUnitStatus->busy); 
                    }
                    
                    pResourceUnitStatus->busy    = 2;
                    pResourceUnitStatus->ptpFlag = 0;
                    pResourceUnitStatus->srcNodeId = myNodeId;
                    pResourceUnitStatus->dstNodeId = pBandInfosOfLink->dstNodeId;
                }

                //judge whether resource unit has been pre-allocated to local node
                if((resourceOfWaitUsedMap & (1ULL << j)) != 0) {
                    preResourceCnt += 1;

                    //update FI
                    pResourceUnitStatus = &frameResourceInfos.resourceUnitStatus[j];                   
                    pResourceUnitStatus->busy    = 1;
                    pResourceUnitStatus->ptpFlag = 0;
                    pResourceUnitStatus->srcNodeId = myNodeId;
                    pResourceUnitStatus->dstNodeId = pBandInfosOfLink->dstNodeId;
                }
            }

            //number of allocated and pre-allocated resouces must be equal to grantedResourceUnitNum and waitingForGrantResourceUnitNum
            //assert(resourceCnt == pBandInfosOfLink->grantedResourceUnitNum);
            if(resourceCnt!= pBandInfosOfLink->grantedResourceUnitNum){
                plLog(ERR,"%s,%s:resourceCnt(%d) is not equal to pBandInfosOfLink->grantedResourceUnitNum(%d)",__FILE__,__FUNCTION__,resourceCnt,(unsigned int)(pBandInfosOfLink->grantedResourceUnitNum));
            }
            //assert(preResourceCnt == pBandInfosOfLink->waitingForGrantResourceUnitNum);
            if(preResourceCnt!= pBandInfosOfLink->waitingForGrantResourceUnitNum){
                plLog(ERR,"%s,%s:preResourceCnt(%d) is not equal to pBandInfosOfLink->waitingForGrantResourceUnitNum(%d)",__FILE__,__FUNCTION__,preResourceCnt,(unsigned int)(pBandInfosOfLink->waitingForGrantResourceUnitNum));
            }
        }
    }

  }

/**
  ****************************************************************************************
  * @brief update frame infomation structure of local node  
  *        
  * @param[in] void *pMsg:  pointer of trigger message
  * @param[in] u8   condition:  trigger condition
  *                 condition = 0: trigger frame information updation when receive FI form neighbor node
  *                 condition = 1: trigger frame information updation when next FI sending moment is arriving
  *
  * @return void
  * 
  * @note   
  ****************************************************************************************
  */

void update_frameInformation(void *pMsg, u8 condition)
{
    switch(condition){
        case 0:
            update_frameInformation_rcvFI((frameResourceInfos_t*)pMsg);
            break;
        case 1:
            update_frameInformation_befSendFI();
            break;
        default:
            break;
    }

}

static BOOL isInterferenceNeighbor(u8 nodeId, u8 otherNodeId)
{
    u32 neighborMap;
    u8 myNodeId = get_own_node_id();

    if((nodeId == 0) || (nodeId > MAX_NODE_NUM) ||
       (otherNodeId == 0) || (otherNodeId > MAX_NODE_NUM)){
        return TRUE;
    }
    if(nodeId == otherNodeId){
        return TRUE;
    }

    if(nodeId == myNodeId){
        neighborMap = get_neighbour_list()->nListFor1HopMap;
    }else{
        neighborMap = get_topology()->connectMap[nodeId - 1];
    }
    if(neighborMap == 0){
        return TRUE;
    }

    return (neighborMap & (1UL << (otherNodeId - 1))) != 0;
}

static u8 getLocalTxDstNode(u8 resourceIdx)
{
    u8 i;

    for(i = 0; i < MAX_NODE_NUM; i++){
        bandInfosOfLink_t *pLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
        if(((pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap) & (1ULL << resourceIdx)) != 0){
            return pLink->dstNodeId;
        }
    }

    return 0;
}

static BOOL isExposedResourceReusable(u8 resourceIdx, u8 dstNodeId)
{
    resourceAllocateStatus_t *pResource;
    u8 myNodeId = get_own_node_id();
    u8 reporterIdx;
    u8 localTxDst;
    u32 knownReporterMap = 0;
    BOOL hasExternalLink = FALSE;

    if((resourceIdx >= resourceUnitNum) ||
       (dstNodeId == 0) || (dstNodeId > MAX_NODE_NUM)){
        return FALSE;
    }

    localTxDst = getLocalTxDstNode(resourceIdx);
    if((localTxDst != 0) && (localTxDst != dstNodeId)){
        return FALSE;
    }
    if((frameResourceInfos.resourceUnitStatus[resourceIdx].busy > 0) &&
       (frameResourceInfos.resourceUnitStatus[resourceIdx].dstNodeId == myNodeId) &&
       (frameResourceInfos.resourceUnitStatus[resourceIdx].srcNodeId != myNodeId)){
        return FALSE;
    }

    pResource = &resourceAllocateTable[resourceIdx];
    if((pResource->busy == 0) && (pResource->twoHopNodeMap == 0)){
        return TRUE;
    }

    for(reporterIdx = 0; reporterIdx < MAX_NODE_NUM; reporterIdx++){
        resourceUnitStatus_t *pLink = &resourceLinkReports[reporterIdx][resourceIdx];

        if(pLink->busy == 0){
            continue;
        }
        if((pLink->srcNodeId == 0) || (pLink->srcNodeId > MAX_NODE_NUM) ||
           (pLink->dstNodeId == 0) || (pLink->dstNodeId > MAX_NODE_NUM)){
            return FALSE;
        }
        if((pLink->srcNodeId == myNodeId) && (pLink->dstNodeId == dstNodeId)){
            continue;
        }

        hasExternalLink = TRUE;
        knownReporterMap |= (1UL << reporterIdx);

        if(isInterferenceNeighbor(myNodeId,pLink->dstNodeId) ||
           isInterferenceNeighbor(dstNodeId,pLink->srcNodeId)){
            return FALSE;
        }
    }

    if(!hasExternalLink){
        return (pResource->nodeId == myNodeId) && (pResource->twoHopNodeMap == 0);
    }
    if((pResource->twoHopNodeMap & ~knownReporterMap) != 0){
        return FALSE;
    }

    return TRUE;
}


/**
  ****************************************************************************************
  * @brief update frame infomation structure of local node when receive FI from neighbor node
  *        
  * @param[in] frameResourceInfo_t *pMsg:  pointer of FI from neighbor node
  *
  * @return void
  * 
  * @note   subfuncion called by update_frameInfomation
  ****************************************************************************************
  */

#if NW_RG_AM_UM_ADAPT
/*
 * ---- feedback opportunity grid (AM links) -------------------------------
 *
 * For an AM link the receiver of the data owes ARQ feedback, and that feedback
 * can ride on:
 *   - any of the node's own SF1 control cells (control PDU carries feedback
 *     for every peer), and
 *   - any data RU granted toward that same peer (a data PDU packs the ARQ
 *     feedback SDU first).
 *
 * The grid is expressed in "RU slots" on the 80 ms ring (32 slots, 2.5 ms
 * each) so that both kinds of opportunities can be reasoned about together.
 * What matters for AM throughput is the MAXIMUM gap, not the average: the
 * TX window (64 SDU) keeps filling during the longest hole.
 */
static u64 rg_link_ru_mask(u8 dstNodeId)
{
    bandInfosOfLink_t *pLink;

    if((dstNodeId == 0) || (dstNodeId > MAX_NODE_NUM)){
        return 0;
    }
    pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    return (pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap);
}

/* Can this control cell also carry an ARQ feedback SDU next to the FI?
 * At 25 PRB the FI is close to the control TBS, so the FI cell may be unable
 * to co-pack feedback; a dedicated cell (no FI) always can. */
static BOOL rg_ctrl_cell_has_arq_room(u8 ctrlKind)
{
    u32 ctrlTbs;
    u32 need;

    if(ctrlKind == 2){
        return TRUE;
    }
    ctrlTbs = nw_sf_get_ctrl_tb_bytes(6);
    if(ctrlTbs == 0){
        ctrlTbs = nw_sf_get_byte_num_of_2sfs(6) / 2U;
    }
    /* FI payload + ctrl/MAC headers + ARQ feedback SDU + subheader */
    need = (u32)sizeof(frameResourceInfos_t) + 16U + NW_RG_ARQ_FB_ALLOWANCE;
    return (ctrlTbs >= need);
}

static BOOL rg_is_own_ctrl_candidate(sf_schdl_t *p)
{
    if((p->action == SF_TX_DATA) && (p->nodeId == 0xff)){
        return TRUE;
    }
    if((p->action == SF_TX_CTRL_DATA) && (p->ctrlKind != 0)){
        return TRUE;
    }
    return FALSE;
}

static u64 rg_ctrl_cell_mask(void)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 curRf = get_local_node_infos()->radioFrame;
    u64 mask = 0;
    u8 k;
    u8 ownIdx = 0;
    u8 fiFrame = 0xFF;

    if(resourceUnitNum == 0){
        return 0;
    }
    /* The FI carrier is the armed ctrlKind=1 cell (or, before the period is
     * armed, the first normal own SF1 cell).  Spare ARQ-only cells have
     * ctrlKind=3 and are never FI candidates. */
    for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++){
        u8 rf = (u8)((curRf + k) % 32);
        sf_schdl_t *p = &sfSchdlPtr[rf][NW_MESH_SF0_NUM];
        if(rg_is_own_ctrl_candidate(p) && (p->ctrlKind == 1)){
            fiFrame = rf;
            break;
        }
    }
    if(fiFrame == 0xFF){
        for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++){
            u8 rf = (u8)((curRf + k) % 32);
            sf_schdl_t *p = &sfSchdlPtr[rf][NW_MESH_SF0_NUM];
            if(rg_is_own_ctrl_candidate(p) && (p->ctrlKind == 0)){
                fiFrame = rf;
                break;
            }
        }
    }
    if(fiFrame == 0xFF){
        for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++){
            u8 rf = (u8)((curRf + k) % 32);
            sf_schdl_t *p = &sfSchdlPtr[rf][NW_MESH_SF0_NUM];
            if(rg_is_own_ctrl_candidate(p) && (p->ctrlKind != 3)){
                fiFrame = rf;
                break;
            }
        }
    }

    /* The own control cells that schedule_fi_control_sf() can arm in this
     * 8-frame period are the FI cell plus every other own SF1 cell (normal or
     * spare ARQ-only).  The FI cell only counts if its TBS can co-pack an ARQ
     * SDU; ARQ-only cells always count. */
    for(k = 0; (k < NW_RG_ALLOC_PERIOD_FRAMES) &&
                (ownIdx < (u8)NW_RG_FB_CTRL_CELLS); k++){
        u8 rf = (u8)((curRf + k) % 32);
        sf_schdl_t *p = &sfSchdlPtr[rf][NW_MESH_SF0_NUM];
        u8 kind;

        if(!rg_is_own_ctrl_candidate(p)){
            continue;
        }
        kind = 2;
        if((p->ctrlKind != 3) && (rf == fiFrame)){
            kind = 1;
        }
        if((kind == 2) || rg_ctrl_cell_has_arq_room(kind)){
            u8 slot = (u8)((((u16)rf * 10U) + 1U) * resourceUnitNum / 80U);
            mask |= (1ULL << (slot % resourceUnitNum));
        }
        ownIdx++;
    }
    return mask;
}

static u8 rg_max_gap_slots(u64 mask)
{
    u8 n = resourceUnitNum;
    u8 i;
    u8 run = 0;
    u8 maxRun = 0;

    if(mask == 0){
        return n;
    }
    for(i = 0; i < n; i++){
        if(mask & (1ULL << i)){
            if(run > maxRun) maxRun = run;
            run = 0;
        }else{
            run++;
        }
    }
    /* close the ring: wrap into the leading zeros */
    for(i = 0; i < n; i++){
        if(mask & (1ULL << i)){
            break;
        }
        run++;
    }
    if(run > maxRun) maxRun = run;
    return (maxRun > n) ? n : maxRun;
}

/* Circular distance from idx to the nearest already-occupied slot.  Used as
 * the tie-breaker when adding a feedback opportunity: with several equally
 * large holes, rg_max_gap_slots() is equal for every candidate hole, so the
 * scan-order tie-break otherwise picks a cluster near baseIdx instead of the
 * midpoints of all holes. */
static u8 rg_near_dist_slots(u64 mask, u8 idx)
{
    u8 n = resourceUnitNum;
    u8 i;
    u8 best = n;
    u8 half = (u8)(n / 2U);

    for(i = 0; i < n; i++){
        if(mask & (1ULL << i)){
            u8 d = (idx >= i) ? (u8)(idx - i) : (u8)(i - idx);
            if(d > half){
                d = (u8)(n - d);
            }
            if(d < best){
                best = d;
            }
        }
    }
    return best;
}

/* How many extra opportunities are needed so that the max gap is <= target?
 * Greedy: put each virtual opportunity in the middle of the largest hole.
 * Returns the count and updates *grid (used for tie-breaking/logging). */
static u8 rg_plan_feedback_extra(u64 *grid, u8 targetSlots)
{
    u8 extra = 0;
    u8 n = resourceUnitNum;

    while((rg_max_gap_slots(*grid) > targetSlots) && (extra < 16)){
        u8 i;
        u8 run = 0;
        u8 start = 0;
        u8 bestRun = 0;
        u8 bestMid = 0;
        u64 g = *grid;

        for(i = 0; i < (u8)(2 * n); i++){
            u8 idx = (u8)(i % n);
            if(g & (1ULL << idx)){
                if(run > bestRun){
                    bestRun = run;
                    bestMid = (u8)((start + (run / 2)) % n);
                }
                run = 0;
            }else{
                if(run == 0) start = idx;
                run++;
            }
        }
        if(run > bestRun){
            bestRun = run;
            bestMid = (u8)((start + (run / 2)) % n);
        }
        if(bestRun == 0){
            break;
        }
        *grid |= (1ULL << bestMid);
        extra++;
    }
    return extra;
}

static u8 rg_feedback_target_slots(u8 tight)
{
    u8 targetMs = tight ? NW_RG_FB_TIGHT_MS : NW_RG_FB_TARGET_MS;
    return (u8)(((u16)targetMs * resourceUnitNum) / 80U);
}

/* Slots kept free for the peer's feedback grid.  With 32 RUs and 8 reserve
 * slots these are 0,4,8,...,28, which contain every 20 ms midpoint of a
 * 40 ms (4-frame) control-cell grid, independent of the control-cell phase. */
static BOOL rg_is_peer_fb_reserved_ru(u8 resourceIdx)
{
    u8 n = resourceUnitNum;
    u8 slots = (u8)NW_RG_PEER_FB_RESERVE_SLOTS;
    u8 stride;

    if(rg_peer_fb_reserve_active && rg_peer_fb_exact_mask)
    {
        return ((rg_peer_fb_exact_mask & (1ULL << resourceIdx)) != 0);
    }
    if((slots == 0) || (n < slots))
    {
        return FALSE;
    }
    stride = (u8)(n / slots);
    if(stride == 0)
    {
        return FALSE;
    }
    return ((resourceIdx % stride) == 0);
}

static u64 rg_peer_fb_reserve_mask(void)
{
    u64 mask = 0;
    u8 n = resourceUnitNum;
    u8 i;

    if(rg_peer_fb_reserve_active && rg_peer_fb_exact_mask)
    {
        return rg_peer_fb_exact_mask;
    }
    for(i = 0; i < n; i++)
    {
        if(rg_is_peer_fb_reserved_ru(i))
        {
            mask |= (1ULL << i);
        }
    }
    return mask;
}

static BOOL rg_ru_is_available(u8 resourceIdx, u8 dstNodeId)
{
    resourceAllocateStatus_t *p = &resourceAllocateTable[resourceIdx];

    if(resourceIdx >= resourceUnitNum){
        return FALSE;
    }
    if((rg_local_offer_all_mask() & (1ULL << resourceIdx)) != 0){
        /* Reserve released RUs while they are being offered to a neighbour;
           otherwise this node could immediately re-allocate its own offer. */
        return FALSE;
    }
    if((rg_remote_offer_all_mask() & (1ULL << resourceIdx)) != 0){
        /* Another neighbour is offering this RU to its target; do not steal
           the target's chance to claim it. */
        return FALSE;
    }
    if(rg_peer_fb_reserve_active && (!rg_alloc_for_feedback) &&
       rg_is_peer_fb_reserved_ru(resourceIdx)){
        return FALSE;
    }
    /* never re-select an RU already granted/pre-granted to myself */
    if((p->busy > 0) && (p->nodeId == get_own_node_id())){
        return FALSE;
    }
    if(rg_link_ru_mask(dstNodeId) & (1ULL << resourceIdx)){
        return FALSE;
    }
    if((p->busy == 0) &&
       ((p->twoHopNodeMap & (~rg_direct_known_map())) == 0)){
        return TRUE;
    }
    return isExposedResourceReusable(resourceIdx, dstNodeId);
}

static void rg_reserve_ru(u8 resourceIdx, u8 dstNodeId)
{
    resourceAllocateStatus_t *p = &resourceAllocateTable[resourceIdx];

    frameResourceInfos.resourceUnitStatus[resourceIdx].busy = 1;
    frameResourceInfos.resourceUnitStatus[resourceIdx].ptpFlag = 0;
    frameResourceInfos.resourceUnitStatus[resourceIdx].srcNodeId = get_own_node_id();
    frameResourceInfos.resourceUnitStatus[resourceIdx].dstNodeId = dstNodeId;

    p->busy = 1;
    p->newFlag = 1;
    p->nodeId = get_own_node_id();
    p->ptpNodeMap = 0;
    p->nodeIdFromDstFi = 0;
    p->reportFiNodeMap |= (1UL << (get_own_node_id() - 1));
}

/* Allocate "number" RUs for dstNodeId while keeping the feedback grid as even
 * as possible: each pick minimises the resulting max gap.  Hash order is only
 * the deterministic tie-breaker (and the anti-collision starting point). */
static u8 search_available_resource_gap(u8 dstNodeId, u8 number)
{
    u8 allocated = 0;
    u8 n = resourceUnitNum;
    u8 baseIdx = (u8)((get_own_node_id() * 17U + dstNodeId * 7U) % n);
    u64 grid = rg_ctrl_cell_mask() | rg_link_ru_mask(dstNodeId);
    u64 resourceMap = 0;
    u8 pass;
    u64 peerOfferAll = rg_peer_offer_all_mask();
    u8 maxPasses = (peerOfferAll != 0) ? 2 : 1;
    bandInfosOfLink_t *pBandInfosOfLink;

    while(allocated < number){
        u8 best = 0xFF;
        u8 bestGap = 0xFF;
        u8 bestDist = 0;
        u8 k;

        for(pass = 0; (pass < maxPasses) && (best == 0xFF); pass++){
            bestGap = 0xFF;
            bestDist = 0;
            for(k = 0; k < n; k++){
                u8 idx = (u8)(((u16)baseIdx + k) % n);
                u8 gap;
                u8 dist;

                if((pass == 0) && (peerOfferAll != 0) &&
                   ((peerOfferAll & (1ULL << idx)) == 0)){
                    continue;
                }
                if(!rg_ru_is_available(idx, dstNodeId)){
                    continue;
                }
                gap = rg_max_gap_slots(grid | (1ULL << idx));
                dist = rg_near_dist_slots(grid, idx);
                if((gap < bestGap) || ((gap == bestGap) && (dist > bestDist))){
                    bestGap = gap;
                    bestDist = dist;
                    best = idx;
                }
            }
        }
        if(best == 0xFF){
            break;
        }
        rg_reserve_ru(best, dstNodeId);
        grid |= (1ULL << best);
        resourceMap |= (1ULL << best);
        allocated++;
    }

    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    pBandInfosOfLink->waitingForGrantResourceUnitNum += allocated;
    pBandInfosOfLink->resourceOfWaitUsedMap |= resourceMap;

    if((pBandInfosOfLink->waitingForGrantResourceUnitNum > 0) ||
       (pBandInfosOfLink->grantedResourceUnitNum > 0)){
        bandInfosOfLocalNode.ptpLinkValidMap |= (1UL << (dstNodeId - 1));
    }else{
        bandInfosOfLocalNode.ptpLinkValidMap &= (~(1UL << (dstNodeId - 1)));
    }

    plLog(INF, "FIDBG gapalloc: dst=%u want=%u got=%u map=0x%llx maxgap=%u\r\n",
        dstNodeId, number, allocated, resourceMap, rg_max_gap_slots(grid));
    return allocated;
}

static BOOL rg_any_feedback_active(void)
{
    u8 i;
    u8 myNodeId = get_own_node_id();
    /* Use the 1-hop map, not bandInfosOfLocalNode.ptpLinkValidMap:
     * detect_resource_conflict()/confirm_preAllocate_resource() run before
     * send_frameInformation() and clear ptpLinkValidMap for a link that has
     * neither granted nor waiting data RUs.  An AM receiver with feedback
     * carried only by control cells has exactly that state (fbActive=1,
     * fbRu=0, granted=0), so gating here on ptpLinkValidMap silently skipped
     * the second control cell and reduced the feedback cadence to 80 ms.
     */
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap & (~(1UL << (myNodeId - 1)));

    for(i = 0; i < MAX_NODE_NUM; i++){
        bandDemandInfos_t *pDemand = &get_local_node_infos()->dataSfDemand[i];
        if((oneHopMap & (1UL << i)) == 0){
            continue;
        }
        if((pDemand->amActive) || (pDemand->fbHoldCnt > 0)){
            return TRUE;
        }
    }
    return FALSE;
}

/* Recompute this link's feedback RU need for the current period.
 *
 * Returns the minimum total number of RUs the link must hold so that
 * control-cells + those RUs meet the target cadence (placement-independent).
 * *curFix returns how many *additional* RUs the CURRENT placement still
 * needs; if it is > 0 the existing grid is too sparse and the caller should
 * not release below allocated + *curFix until it is repaired. */
static u8 rg_update_fb_need(u8 dstNodeId, u8 tight, u8 *curFix)
{
    bandDemandInfos_t *pDemand = &get_local_node_infos()->dataSfDemand[dstNodeId - 1];
    bandInfosOfLink_t *pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    u64 ctrlGrid;
    u64 curGrid;
    u8 target;

    *curFix = 0;
    if(!pDemand->amActive){
        return 0;
    }
    target = rg_feedback_target_slots(tight);
    ctrlGrid = rg_ctrl_cell_mask();
    curGrid = ctrlGrid | pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap;

    /* minimum total from a clean (control-only) grid */
    {
        u64 plan = ctrlGrid;
        u8 minTotal = rg_plan_feedback_extra(&plan, target);
        /* how many more RUs the current placement needs */
        u64 planCur = curGrid;
        *curFix = rg_plan_feedback_extra(&planCur, target);
        return minTotal;
    }
}

/* Extra data RUs a receiver needs for the target cadence, computed from the
 * local control-cell grid.  Used by an AM sender as a proxy for how many data
 * RUs its peer must be able to place; the sender only needs to know whether
 * the target is tighter than the control-cell-only cadence. */
static u8 rg_feedback_extra_need(u8 tight)
{
    u8 target = rg_feedback_target_slots(tight);
    u64 plan = rg_ctrl_cell_mask();
    return rg_plan_feedback_extra(&plan, target);
}
#endif /* NW_RG_AM_UM_ADAPT */

void update_frameInformation_rcvFI(frameResourceInfos_t* pMsg)
{
    u8  nodeIdOfFI;
    u8  myNodeId = get_own_node_id();

    int i;
    u8  resourceNum;
    resourceUnitStatus_t* pResourceUnitStatus;
    resourceUnitStatus_t* pResourceUnitStatusLocal;

    nodeIdOfFI  = pMsg->nodeIdOfFI;
    resourceNum = pMsg->resourceNum;
    plLog(INF, "FIDBG: FI-RX from node%d resourceNum=%d\r\n", nodeIdOfFI, resourceNum);
    if(resourceNum > MAX_RESOURCE_UNIT_NUM){
        resourceNum = MAX_RESOURCE_UNIT_NUM;
    }

    for(i = 0; i < resourceNum; i++){

        pResourceUnitStatus = &pMsg->resourceUnitStatus[i];
        //only process resource unit allocated or pre-allocated to node who sends this FI
        if((pResourceUnitStatus->busy > 0) && (pResourceUnitStatus->srcNodeId == nodeIdOfFI)){
            u8 localTxDst;

            pResourceUnitStatusLocal = &frameResourceInfos.resourceUnitStatus[i];
            localTxDst = getLocalTxDstNode(i);

            if((localTxDst != 0) && isExposedResourceReusable(i,localTxDst)){
                continue;
            }
            if((pResourceUnitStatusLocal->dstNodeId == myNodeId) &&
               (pResourceUnitStatus->dstNodeId != myNodeId)){
                continue;
            }

            if((pResourceUnitStatus->busy == 2) || (pResourceUnitStatusLocal->busy == 0)){
                pResourceUnitStatusLocal->busy = pResourceUnitStatus->busy;
                pResourceUnitStatusLocal->srcNodeId = pResourceUnitStatus->srcNodeId;
                pResourceUnitStatusLocal->dstNodeId = pResourceUnitStatus->dstNodeId;
                pResourceUnitStatusLocal->ptpFlag = (pResourceUnitStatus->dstNodeId == myNodeId) ? 1 : 0;
            }
        }

    }
}

/**
  ****************************************************************************************
  * @brief update frame infomation structure of local node when next FI sending moment is arriving
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   subfuncion called by update_frameInfomation
  ****************************************************************************************
  */
void update_frameInformation_befSendFI()
{
    //step 1: detect allocated resources conflict
    detect_resource_conflict();

    //step 2: confirm pre-allocated resource 
    confirm_preAllocate_resource();

    //step 3: pre-allocated new resource for each ptp link based on band demand 
    //        reported from MAC layer
    preAllocate_new_resource();
}


/* A confirmed (busy=2) local RU has priority over neighbours' busy=1
 * pre-allocations.  Otherwise every period a neighbour's speculative
 * pre-allocation strips our already-confirmed grant via
 * isExposedResourceReusable(), and no node can keep a stable allocation.
 * Only a conflicting confirmed owner with a lower node ID wins; busy=1
 * pre-allocations yield in confirm_preAllocate_resource(). */
static BOOL rg_confirmed_owner_conflict(u8 resourceIdx, u8 dstNodeId)
{
    resourceUnitStatus_t *pLink;
    u8 myNodeId = get_own_node_id();
    int reporter;

    for(reporter = 0; reporter < MAX_NODE_NUM; reporter++)
    {
        pLink = &resourceLinkReports[reporter][resourceIdx];
        if(pLink->busy != 2)
        {
            continue;
        }
        if((pLink->srcNodeId == 0) ||
           (pLink->srcNodeId == myNodeId))
        {
            continue;
        }
        if(pLink->srcNodeId >= myNodeId)
        {
            /* The higher-ID confirmed owner will yield on its own side. */
            continue;
        }
        if(isInterferenceNeighbor(myNodeId, pLink->dstNodeId) ||
           isInterferenceNeighbor(dstNodeId, pLink->srcNodeId) ||
           isInterferenceNeighbor(myNodeId, pLink->srcNodeId))
        {
            return TRUE;
        }
    }
    return FALSE;
}

/**
  ****************************************************************************************
  * @brief detect resource allocation conflict
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   called when FI will be send immediately
  ****************************************************************************************
  */
void detect_resource_conflict()
{
    int i,j;
    u32 ptpLinkValidMap;
    u64 resourceOfUsedMap;
#ifdef SUPPORT_PTP_OPTIMIZE
    resourceAllocateStatus_t * pResourceAllocateStatus;
#endif
    bandInfosOfLink_t *        pBandInfosOfLink;
    BOOL  isConflict;
    int   resourceCnt;
    u8 myNodeId = get_own_node_id();
    u8 dstNodeId;            
    //detect resource conflict of every ptp link
    ptpLinkValidMap = bandInfosOfLocalNode.ptpLinkValidMap;
    for(i = 0; i < MAX_NODE_NUM; i++){
        //judge whether ptp link exit
        if((i != (myNodeId - 1)) && ((ptpLinkValidMap & (1UL << i)) != 0)){
            pBandInfosOfLink  = &bandInfosOfLocalNode.bandInfosOfLink[i];
            resourceOfUsedMap = pBandInfosOfLink->resourceOfUsedMap;
            dstNodeId = pBandInfosOfLink->dstNodeId;
            
            resourceCnt = 0;
            for(j = 0; j < resourceUnitNum; j++){
                //judge whether resource unit has allocated to local node
                if((resourceOfUsedMap & (1ULL << j)) != 0) {
                    resourceCnt += 1;

#ifdef SUPPORT_PTP_OPTIMIZE
                    //get resource allocation information from resourceAllocateTable which
                    //contains all one-hop FI
                    pResourceAllocateStatus = &resourceAllocateTable[j];
#endif

#ifdef SUPPORT_PTP_OPTIMIZE   //support ptp resource allocation opimization                    
                    ifConflict = ((!((pResourceAllocateStatus->busy == 2) && (pResourceAllocateStatus->ptpNodeMap & (~(1UL << (dstNodeId-1)))))) ...
                                 && (!((pResourceAllocateStatus->busy == 2) && (pResourceAllocateStatus->nodeIdFromDstFi != myNodeId))));
#else
                    if(resourceAllocateTable[j].busy == 2)
                    {
                        isConflict = rg_confirmed_owner_conflict(j,dstNodeId);
                    }
                    else
                    {
                        isConflict = !isExposedResourceReusable(j,dstNodeId);
                    }
#endif 
                    //
                 if(isConflict){   //resource conflict happened

                        //delete conflicting resource from resource allocation table of local node
                        pBandInfosOfLink->grantedResourceUnitNum -= 1;
                        //assert(pBandInfosOfLink->grantedResourceUnitNum >= 0);
                        if(pBandInfosOfLink->grantedResourceUnitNum < 0){
                            plLog(ERR,"%s,%s:pBandInfosOfLink->grantedResourceUnitNum(%d) is less than 0",__FILE__,__FUNCTION__,(unsigned int)(pBandInfosOfLink->grantedResourceUnitNum)); 
                        }

                        pBandInfosOfLink->resourceOfUsedMap &= (~(1ULL << j));

                        //update FI resource status
                        if(frameResourceInfos.resourceUnitStatus[j].srcNodeId == myNodeId){
                            frameResourceInfos.resourceUnitStatus[j].busy = 0;
                            frameResourceInfos.resourceUnitStatus[j].ptpFlag = 0;
                            frameResourceInfos.resourceUnitStatus[j].srcNodeId = 0;
                            frameResourceInfos.resourceUnitStatus[j].dstNodeId = 0;
                        }
                    }

                }
            }

            //update ptp link validation
            if(pBandInfosOfLink->waitingForGrantResourceUnitNum > 0 || pBandInfosOfLink->grantedResourceUnitNum > 0){
                bandInfosOfLocalNode.ptpLinkValidMap |= (1UL << (dstNodeId-1));
            }else{
                bandInfosOfLocalNode.ptpLinkValidMap &= (~(1UL << (dstNodeId-1)));
            }
        }
    }

}


/**
  ****************************************************************************************
  * @brief confirm pre-allocated resource
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   called when FI will be send immediately
  ****************************************************************************************
  */
void confirm_preAllocate_resource()
{
    int i,j;
    u32 ptpLinkValidMap;
    u64 resourceOfWaitUsedMap;
    resourceAllocateStatus_t * pResourceAllocateStatus;
    bandInfosOfLink_t *        pBandInfosOfLink;
    BOOL  isSuccess;
    int   resourceCnt;
    u8 myNodeId = get_own_node_id();
    u8 waitCnt = 0;
    u8 okCnt = 0;
    u8 failExtCnt = 0;
    u8 failBusy1Cnt = 0;
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u32 directKnownMap;
    u8 k;
    BOOL twoHopExternal;
    u8 dstNodeId;           
    //confirm preallocated resource of every ptp link
    ptpLinkValidMap = bandInfosOfLocalNode.ptpLinkValidMap;
    /* A node whose FI we receive is directly visible even if the beacon-derived
     * one-hop list has not caught up yet.  Treat it as a one-hop node when
     * deciding whether an occupancy report is a true hidden-node conflict. */
    directKnownMap = oneHopMap;
    for(k = 0; k < MAX_NODE_NUM; k++)
    {
        if(s_neighborDemandInfo[k].valid)
        {
            directKnownMap |= (1UL << k);
        }
    }
    for(i = 0; i < MAX_NODE_NUM; i++){
        //judge whether ptp link exit
        if((i != (myNodeId - 1)) && ((ptpLinkValidMap & (1UL << i)) != 0)){
            pBandInfosOfLink      = &bandInfosOfLocalNode.bandInfosOfLink[i];
            resourceOfWaitUsedMap = pBandInfosOfLink->resourceOfWaitUsedMap;
            dstNodeId = pBandInfosOfLink->dstNodeId;
            
            resourceCnt = 0;
            for(j = 0; j < resourceUnitNum; j++){
                //judge whether resource unit has pre-allocated to local node
                if((resourceOfWaitUsedMap & (1ULL << j)) != 0) {
                    resourceCnt += 1;

                    //get resource allocation information from resourceAllocateTable which
                    //contains all one-hop FI
                    pResourceAllocateStatus = &resourceAllocateTable[j];
                    

#ifdef SUPPORT_PTP_OPTIMIZE   //support ptp resource allocation opimization                    
                    isSuccess = ((!((pResourceAllocateStatus->busy > 0) && (pResourceAllocateStatus->ptpNodeMap & (~(1UL << (dstNodeId-1)))))) ...
                                 && (!((pResourceAllocateStatus->busy > 2) && (pResourceAllocateStatus->nodeIdFromDstFi != myNodeId))));
#else
                    /* In a fully visible mesh the two-hop occupancy bitmap can
                     * contain other one-hop nodes because every neighbour
                     * rebroadcasts the reporters it heard.  Those nodes are
                     * already covered by the one-hop FI/claim path; only
                     * occupancy from nodes outside the one-hop set is a true
                     * hidden-node conflict here. */
                    twoHopExternal = ((pResourceAllocateStatus->twoHopNodeMap &
                                       (~directKnownMap)) != 0);
                    isSuccess = ((pResourceAllocateStatus->nodeId == myNodeId) &&
                                 (!twoHopExternal)) ||
                                isExposedResourceReusable(j,dstNodeId);
                    /* Two neighbours may pre-allocate the same free RU in the
                     * same FI period.  Their FI snapshots then each overwrite
                     * the other's owner and both pre-allocations fail, so all
                     * nodes lose the RU.  Resolve a simultaneous pre-allocation
                     * deterministically by lower node ID: the lower-ID owner
                     * confirms and broadcasts busy=2, and the higher-ID owner
                     * backs off next period. */
                    if((!isSuccess) &&
                       (pResourceAllocateStatus->busy == 1) &&
                       (!twoHopExternal) &&
                       (pResourceAllocateStatus->nodeId != 0) &&
                       (pResourceAllocateStatus->nodeId != myNodeId) &&
                       (myNodeId < pResourceAllocateStatus->nodeId))
                    {
                        isSuccess = TRUE;
                    }
#endif 
                    if(isSuccess)
                    {
                        okCnt++;
                    }
                    else
                    {
                        waitCnt++;
                        if(twoHopExternal)
                        {
                            failExtCnt++;
                        }
                        else if(pResourceAllocateStatus->busy == 1)
                        {
                            failBusy1Cnt++;
                        }
                    }
                    //
                    if(isSuccess){   //confirm pre-allocate resource

                        //add confirmed pre-allocated resource to allocated resource table
                        pBandInfosOfLink->grantedResourceUnitNum += 1;

                        //assert((pBandInfosOfLink->resourceOfUsedMap & (1ULL << j)) == 0); //pre-allocated resource mustn't be allocated before
                        if((pBandInfosOfLink->resourceOfUsedMap & (1ULL << j)) != 0){
                            plLog(ERR,"%s,%s:pBandInfosOfLink->resourceOfUsedMap[%d bit] is not equal to 0",__FILE__,__FUNCTION__,j); 
                        }
                        pBandInfosOfLink->resourceOfUsedMap |= ((1ULL << j));

                        //update FI resource status 
                        frameResourceInfos.resourceUnitStatus[j].busy = 2;
                        frameResourceInfos.resourceUnitStatus[j].ptpFlag = 0;
                        frameResourceInfos.resourceUnitStatus[j].srcNodeId = myNodeId;
                        frameResourceInfos.resourceUnitStatus[j].dstNodeId = dstNodeId;

                    }else{           //pre-allocated resource conflict
                        frameResourceInfos.resourceUnitStatus[j].busy = 0;
                        frameResourceInfos.resourceUnitStatus[j].ptpFlag = 0;
                        frameResourceInfos.resourceUnitStatus[j].srcNodeId = 0;
                        frameResourceInfos.resourceUnitStatus[j].dstNodeId = 0;
                    }

                }
            }
            //number of allocated resouce must be equal to grantedResourceUnitNum
            //assert(resourceCnt == pBandInfosOfLink->waitingForGrantResourceUnitNum);
            if(resourceCnt!= pBandInfosOfLink->waitingForGrantResourceUnitNum){
                plLog(ERR,"%s,%s:resourceCnt(%d) is not equal to pBandInfosOfLink->waitingForGrantResourceUnitNum(%d)",__FILE__,__FUNCTION__,resourceCnt,(unsigned int)(pBandInfosOfLink->waitingForGrantResourceUnitNum)); 
            }

            //clear pre-allocated resource information after confirming
            pBandInfosOfLink->waitingForGrantResourceUnitNum = 0;
            pBandInfosOfLink->resourceOfWaitUsedMap = 0;

            //update ptp link validation
            if(pBandInfosOfLink->waitingForGrantResourceUnitNum > 0 || pBandInfosOfLink-> grantedResourceUnitNum > 0){
                bandInfosOfLocalNode.ptpLinkValidMap |= (1UL << (dstNodeId-1));
            }else{
                bandInfosOfLocalNode.ptpLinkValidMap &= (~(1UL << (dstNodeId-1)));
            }
        }
    }
    if(waitCnt != 0)
    {
        plLog(INF, "FIDBG confirm: node=%u ok=%u wait=%u failBusy1=%u failExt=%u oneHop=0x%x direct=0x%x\r\n",
            (unsigned int)myNodeId, (unsigned int)okCnt, (unsigned int)waitCnt,
            (unsigned int)failBusy1Cnt, (unsigned int)failExtCnt,
            (unsigned int)oneHopMap, (unsigned int)directKnownMap);
    }
}

/**
  ****************************************************************************************
  * @brief pre-allocate resource to local node when demand larger than allocated
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   called when FI will be send immediately,but must run detect_resource_conflict()
  *         confirm_preAllocate_resource() firstly
  ****************************************************************************************
  */
/* Dispatch a demand increase to the AM-aware (max-gap) or UM (spread) picker.
 * AM RUs must keep the feedback grid even; UM has no feedback and only needs
 * the RUs spread so that a burst does not wait for one contiguous block. */
static u8 rg_alloc_new(u8 dstNodeId, u8 number, u8 amActive)
{
    if(number == 0){
        return 0;
    }
#if NW_RG_AM_UM_ADAPT
    if(amActive){
        return search_available_resource_gap(dstNodeId, number);
    }
    return search_available_resource(dstNodeId, 0, number, NW_RG_UM_SPREAD_STRIDE);
#else
    (void)amActive;
    return search_available_resource(dstNodeId, 0, number, 1);
#endif
}

#if NW_RG_AM_UM_ADAPT
/* Minimum number of RUs a link must keep.  A link that owes ARQ feedback
 * must keep at least its feedback grid size; otherwise a data link may take
 * those RUs while it is busy. */
static u8 rg_link_keep_ru(u8 linkId)
{
    bandDemandInfos_t *pDemand = &get_local_node_infos()->dataSfDemand[linkId];
    u8 keep = 0;

    if(pDemand->totalDemandDataSfNum > 0)
    {
        keep = (u8)NW_RG_MIN_RU_PER_LINK;
    }
    if(pDemand->amActive && (pDemand->fbRuNeed > keep))
    {
        keep = pDemand->fbRuNeed;
    }
    return keep;
}

/* Fast-lane links keep one confirmable base RU.  The same eligibility rules
 * are used for creating that base and for reclaiming surplus above it. */
#if (NW_RG_FAST_LANE_RU > 0)
static BOOL rg_fast_lane_eligible(u8 linkId)
{
    bandDemandInfos_t *pDemand = &get_local_node_infos()->dataSfDemand[linkId];

    if(max_node_cnt > (u8)NW_RG_FAST_LANE_MAX_NODES)
    {
        return FALSE;
    }
    if((pDemand->amActive != 0) || (pDemand->amGuardCnt != 0) ||
       (pDemand->fbHoldCnt != 0) || (pDemand->tatalArqDemandByteNum != 0))
    {
        return FALSE;
    }
    if((pDemand->fbRuNeed != 0) || (pDemand->peerFbRuNeed != 0) ||
       (pDemand->amWinUsed != 0) || (pDemand->has_retx_cnt != 0))
    {
        return FALSE;
    }
    return TRUE;
}

/* Lite alpha-fair / age priority for the main allocation pass.  Lower current
 * service receives a higher score, older unsatisfied demand receives a boost,
 * and larger demand gets proportionally more weight.  The fairness-floor pass
 * and the feedback-reserve pass run before this ordering. */
static u32 rg_link_priority_score(u8 linkId)
{
    bandDemandInfos_t *pDemand = &get_local_node_infos()->dataSfDemand[linkId];
    bandInfosOfLink_t *pLink = &bandInfosOfLocalNode.bandInfosOfLink[linkId];
    u32 demand;
    u32 service;
    u32 age;

    demand = (u32)pDemand->totalDemandDataSfNum;
    if(demand == 0)
    {
        return 0;
    }
    age = (u32)pDemand->demandAge + 1U;
    if(age > 1023U)
    {
        age = 1023U;
    }
    service = (u32)pLink->grantedResourceUnitNum +
              (u32)pLink->waitingForGrantResourceUnitNum + 1U;
    return (age * (demand + 1U) * 256U) / service;
}

/* Highest one-hop demand snapshot reported in the neighbours' most recent FI.
 * This is a pressure hint for reclaiming our own idle surplus, not a direct
 * grant to another node. */
static u8 rg_neighbor_demand_pressure(u8 *pOutNodeId)
{
    neighborList_t *pNbr = get_neighbour_list();
    u32 oneHopMap = pNbr->nListFor1HopMap;
    u8 myNodeId = get_own_node_id();
    u8 maxRu = 0;
    u8 maxNodeId = 0;
    u32 bestScore = 0;
    u32 score;
    u8 i;
    u8 j;

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        nwNeighborDemandInfo_t *pInfo;
        if((i == (u8)(myNodeId - 1)) || ((oneHopMap & (1UL << i)) == 0))
        {
            continue;
        }
        pInfo = &s_neighborDemandInfo[i];
        if(!pInfo->valid)
        {
            continue;
        }
        for(j = 0; j < MAX_NODE_NUM; j++)
        {
            if(pInfo->reportMap & (1UL << j))
            {
                if(pInfo->ru[j] > maxRu)
                {
                    maxRu = pInfo->ru[j];
                }
                score = (u32)pInfo->ru[j] * ((u32)pInfo->age[j] + 1U);
                if(score > bestScore)
                {
                    bestScore = score;
                    maxNodeId = (u8)(i + 1);
                }
            }
        }
    }
    if(pOutNodeId != TX_NULL)
    {
        *pOutNodeId = maxNodeId;
    }
    return maxRu;
}
#endif

/* Number of neighbour TX RUs currently advertised to this node. */
static u8 rg_peer_grant_count(u8 peerNodeId)
{
    u8 myId = get_own_node_id();
    u8 i;
    u8 cnt = 0;

    if((peerNodeId == 0) || (peerNodeId > MAX_NODE_NUM) || (myId == 0))
    {
        return 0;
    }
    for(i = 0; i < resourceUnitNum; i++)
    {
        resourceUnitStatus_t *p = &resourceLinkReports[peerNodeId - 1][i];
        if((p->busy > 0) && (p->srcNodeId == peerNodeId) &&
           (p->dstNodeId == myId))
        {
            cnt++;
        }
    }
    return cnt;
}

/* Data-RU capacity.  SF1 control cells are separate from the data grid; the
 * logs confirm all resourceUnitNum data RUs can be granted while 4 control
 * cells are armed.  The control-cell mask is used only for AM gap planning. */
static u8 rg_data_ru_capacity(void)
{
    return resourceUnitNum;
}

/* Count active one-hop flows in both directions (local TX + neighbour TX to
 * us).  Under equal priority this is the number of shares in the data pool. */
static u8 rg_active_link_count(void)
{
    neighborList_t *pNbr = get_neighbour_list();
    localNodeInfos_t *pLocal = get_local_node_infos();
    u32 oneHopMap = pNbr->nListFor1HopMap;
    u8 myId = get_own_node_id();
    u8 i;
    u8 cnt = 0;

    if(myId == 0)
    {
        return 1;
    }
    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        if((i == (u8)(myId - 1)) || ((oneHopMap & (1UL << i)) == 0))
        {
            continue;
        }
        if(pLocal->dataSfDemand[i].tatalDemandDataByteNum >= NW_RG_FAIR_MIN_FLOW_BYTES)
        {
            cnt++;
        }
        if(s_neighborDemandInfo[i].valid)
        {
            u8 j;
            for(j = 0; j < MAX_NODE_NUM; j++)
            {
                if(((s_neighborDemandInfo[i].reportMap & (1UL << j)) != 0) &&
                   (s_neighborDemandInfo[i].bytes[j] >= NW_RG_FAIR_MIN_FLOW_BYTES))
                {
                    cnt++;
                }
            }
        }
    }
    return (cnt == 0) ? 1 : cnt;
}

/* Pick a donor with the largest allocatable surplus.  Prefer links that do
 * not owe ARQ feedback so taking RUs cannot damage another feedback grid. */
static u8 rg_find_data_donor(u8 dstLinkId, u8 *outSurplus)
{
    localNodeInfos_t *pLocal = get_local_node_infos();
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 myLid = (u8)(get_own_node_id() - 1);
    u8 bestLid = 0xFF;
    u8 bestSurplus = 0;
    u8 pass;
    u8 i;

    for(pass = 0; pass < 2; pass++)
    {
        for(i = 0; i < MAX_NODE_NUM; i++)
        {
            bandDemandInfos_t *pDemand;
            bandInfosOfLink_t *pLink;
            u8 alloc;
            u8 keep;
            u8 surplus;

            if((i == myLid) || (i == dstLinkId) ||
               ((oneHopMap & (1UL << i)) == 0))
            {
                continue;
            }
            pDemand = &pLocal->dataSfDemand[i];
            if((pass == 0) && pDemand->amActive)
            {
                continue;
            }
            pLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
            alloc = (u8)(pLink->grantedResourceUnitNum +
                         pLink->waitingForGrantResourceUnitNum);
            keep = rg_link_keep_ru(i);
            if(alloc <= keep)
            {
                continue;
            }
            surplus = (u8)(alloc - keep);
            if(surplus > bestSurplus)
            {
                bestSurplus = surplus;
                bestLid = i;
            }
        }
        if(bestLid != 0xFF)
        {
            break;
        }
    }

    if(outSurplus != TX_NULL)
    {
        *outSurplus = bestSurplus;
    }
    return bestLid;
}

/* Allocate feedback RUs.  Free RUs are used first; if the pool is full the
 * required amount is taken from the link with the largest data surplus. */
static void rg_note_feedback_alloc(u8 dstNodeId, u64 beforeMask)
{
    bandInfosOfLink_t *pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    bandDemandInfos_t *pDemand = &get_local_node_infos()->dataSfDemand[dstNodeId - 1];
    u64 nowMask = pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap;

    pDemand->fbRuMask |= (nowMask & (~beforeMask));
}

static u8 rg_alloc_feedback_ru(u8 dstNodeId, u8 need)
{
    u8 got;
    u8 remaining;
    u8 donorSurplus;
    u8 donorLid;
    u8 gotNow;
    bandInfosOfLink_t *pLink;
    u64 beforeMask;

    if(need == 0)
    {
        return 0;
    }
    pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    beforeMask = pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap;
    rg_alloc_for_feedback = 1;
    got = rg_alloc_new(dstNodeId, need, TRUE);
    rg_alloc_for_feedback = 0;
    rg_note_feedback_alloc(dstNodeId, beforeMask);
    remaining = (u8)(need - got);
    while(remaining > 0)
    {
        donorLid = rg_find_data_donor((u8)(dstNodeId - 1), &donorSurplus);
        if((donorLid == 0xFF) || (donorSurplus == 0))
        {
            break;
        }
        if(donorSurplus > remaining)
        {
            donorSurplus = remaining;
        }
        plLog(INF,"FIDBG fb reserve: node%u need=%u preempt=%u from node%u\r\n",
            dstNodeId, need, donorSurplus, (unsigned int)(donorLid + 1));
        release_resource_with_jitter((u8)(donorLid + 1), donorSurplus);
        update_bandDemand_localNodeBase((u8)(donorLid + 1));
        pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
        beforeMask = pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap;
        rg_alloc_for_feedback = 1;
        gotNow = rg_alloc_new(dstNodeId, donorSurplus, TRUE);
        rg_alloc_for_feedback = 0;
        rg_note_feedback_alloc(dstNodeId, beforeMask);
        got = (u8)(got + gotNow);
        if(gotNow == 0)
        {
            break;
        }
        remaining = (u8)(need - got);
    }
    return got;
}

/* Make the feedback grid of AM links real before the data pass competes for
 * the remaining RUs.  A pure feedback link (no data demand and no TX AM
 * window) is rebuilt to exactly fbRuNeed RUs so releasing a previous test's
 * data RUs does not leave the 20 ms grid on arbitrary positions. */
static void rg_feedback_reserve_pass(void)
{
    localNodeInfos_t *pLocal = get_local_node_infos();
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 myNodeId = get_own_node_id();
    u8 myLid;
    u8 i;

    if(myNodeId == 0)
    {
        return;
    }
    myLid = (u8)(myNodeId - 1);

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        bandDemandInfos_t *pDemand;
        bandInfosOfLink_t *pLink;
        u8 alloc;
        u8 target;

        if((i == myLid) || ((oneHopMap & (1UL << i)) == 0))
        {
            continue;
        }
        pDemand = &pLocal->dataSfDemand[i];
        if(!pDemand->amActive)
        {
            continue;
        }
        pLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
        alloc = (u8)(pLink->grantedResourceUnitNum +
                     pLink->waitingForGrantResourceUnitNum);
        target = pDemand->fbRuNeed;

        if((pDemand->tatalDemandDataByteNum == 0) &&
           (pDemand->amWinUsed == 0))
        {
            /* Pure feedback link: nobody needs these RUs for data.  If the
               current placement is already off-grid, rebuild all of them even
               when alloc<target; only adding the deficit would keep the old
               clustered RUs forever. */
            if((alloc > target) ||
               ((target > 0) && (pDemand->fbCurFix > 0)))
            {
                plLog(INF,"FIDBG fb rebuild: node%u oldAlloc=%u target=%u curFix=%u\r\n",
                    (unsigned int)(i + 1), alloc, target, pDemand->fbCurFix);
                if(alloc > 0)
                {
                    release_resource_with_jitter((u8)(i + 1), alloc);
                    update_bandDemand_localNodeBase((u8)(i + 1));
                }
                if(target > 0)
                {
                    rg_alloc_feedback_ru((u8)(i + 1), target);
                }
            }
            else if(alloc < target)
            {
                rg_alloc_feedback_ru((u8)(i + 1), (u8)(target - alloc));
            }
            pDemand->totalDemandDataSfNum = target;
            pDemand->fbCurFix = 0;
            update_bandDemand_localNodeBase((u8)(i + 1));
        }
        else
        {
            /* This link also carries data (or has an AM TX window), so its
               data RUs are useful.  Only guarantee the feedback floor; the
               main pass repairs placement using fbCurFix. */
            if(alloc < target)
            {
                rg_alloc_feedback_ru((u8)(i + 1), (u8)(target - alloc));
                update_bandDemand_localNodeBase((u8)(i + 1));
            }
        }
    }
}

/* Release one specific RU from a local link.  release_resource_with_jitter()
 * always takes the lowest indices, which can leave a peer-feedback RU pinned. */
static BOOL rg_release_ru_at(u8 dstNodeId, u8 resourceIdx)
{
    bandInfosOfLink_t *pLink;
    resourceAllocateStatus_t *p;
    bandDemandInfos_t *pDemand;
    u64 bit;

    if((dstNodeId == 0) || (dstNodeId > MAX_NODE_NUM) ||
       (resourceIdx >= resourceUnitNum))
    {
        return FALSE;
    }
    pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    pDemand = &get_local_node_infos()->dataSfDemand[dstNodeId - 1];
    bit = (1ULL << resourceIdx);
    if((pLink->resourceOfWaitUsedMap & bit) != 0)
    {
        pLink->resourceOfWaitUsedMap &= (~bit);
        pLink->waitingForGrantResourceUnitNum -= 1;
    }
    else if((pLink->resourceOfUsedMap & bit) != 0)
    {
        pLink->resourceOfUsedMap &= (~bit);
        pLink->grantedResourceUnitNum -= 1;
    }
    else
    {
        return FALSE;
    }

    pDemand->fbRuMask &= (~bit);
    frameResourceInfos.resourceUnitStatus[resourceIdx].busy    = 0;
    frameResourceInfos.resourceUnitStatus[resourceIdx].ptpFlag = 0;
    frameResourceInfos.resourceUnitStatus[resourceIdx].srcNodeId = 0;
    frameResourceInfos.resourceUnitStatus[resourceIdx].dstNodeId = 0;

    p = &resourceAllocateTable[resourceIdx];
    p->busy = 0;
    p->newFlag = 0;
    p->nodeId = 0;
    p->ptpNodeMap = 0;
    p->nodeIdFromDstFi = 0;
    p->reportFiNodeMap = 0;

    if((pLink->waitingForGrantResourceUnitNum > 0) ||
       (pLink->grantedResourceUnitNum > 0))
    {
        bandInfosOfLocalNode.ptpLinkValidMap |= (1UL << (dstNodeId - 1));
    }
    else
    {
        bandInfosOfLocalNode.ptpLinkValidMap &= (~(1UL << (dstNodeId - 1)));
    }
    return TRUE;
}

/* The local node must not keep RUs inside the peer-feedback reserve slots:
 * the peer needs those exact positions to form a 20 ms grid.  Release the
 * reserve positions from links that are not using them for their own ARQ
 * feedback before the data allocation pass; they will keep their non-reserved
 * RUs and will not re-take them while the reserve is active. */
static void rg_release_peer_reserved_rus(void)
{
    localNodeInfos_t *pLocal = get_local_node_infos();
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 myLid = (u8)(get_own_node_id() - 1);
    u64 reservedMask;
    u8 i;

    if(!rg_peer_fb_reserve_active)
    {
        return;
    }
    reservedMask = rg_peer_fb_reserve_mask();
    if(reservedMask == 0)
    {
        return;
    }

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        bandDemandInfos_t *pDemand;
        bandInfosOfLink_t *pLink;
        u64 held;
        u8 r;

        if((i == myLid) || ((oneHopMap & (1UL << i)) == 0))
        {
            continue;
        }
        pDemand = &pLocal->dataSfDemand[i];
        if(pDemand->amActive)
        {
            continue;
        }
        pLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
        held = (pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap) &
               reservedMask;
        if(held == 0)
        {
            continue;
        }
        for(r = 0; r < resourceUnitNum; r++)
        {
            if((held & (1ULL << r)) != 0)
            {
                rg_release_ru_at((u8)(i + 1), r);
            }
        }
        update_bandDemand_localNodeBase((u8)(i + 1));
        plLog(INF,"FIDBG peer fb release: node%u freedMask=0x%llx\r\n",
            (unsigned int)(i + 1), held);
    }
}
#endif

/* Release RUs that the previous period's per-RU utilization mask marked as
 * granted-but-unused.  Any remaining amount falls back to the generic
 * jitter release (e.g. when the grant set changed too recently). */
static u8 rg_release_idle_surplus(u8 dstNodeId, u64 idleMask, u8 number)
{
    u8 released = 0;
    int i;

    for(i = 0; (i < resourceUnitNum) && (released < number); i++)
    {
        if((idleMask & (1ULL << i)) != 0)
        {
            if(rg_release_ru_at(dstNodeId, (u8)i))
            {
                released++;
            }
        }
    }
    return released;
}

/* Fair release must not tear down the exact ARQ feedback RUs or the peer's
 * reserved feedback slots.  Release waiting data RUs first, then granted data
 * RUs, and stop when the requested count or the feedback-safe set is exhausted. */
static u8 rg_release_fair_surplus(u8 dstNodeId, u8 number)
{
    bandInfosOfLink_t *pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    bandDemandInfos_t *pDemand = &get_local_node_infos()->dataSfDemand[dstNodeId - 1];
    u8 released = 0;
    int i;

    for(i = 0; (i < resourceUnitNum) && (released < number); i++)
    {
        u64 bit = (1ULL << i);
        if((pDemand->fbRuMask & bit) != 0)
        {
            continue;
        }
#if NW_RG_AM_UM_ADAPT
        if(rg_is_peer_fb_reserved_ru((u8)i))
        {
            continue;
        }
#endif
        if((pLink->resourceOfWaitUsedMap & bit) != 0)
        {
            if(rg_release_ru_at(dstNodeId, (u8)i))
            {
                released++;
            }
        }
    }
    for(i = 0; (i < resourceUnitNum) && (released < number); i++)
    {
        u64 bit = (1ULL << i);
        if((pDemand->fbRuMask & bit) != 0)
        {
            continue;
        }
#if NW_RG_AM_UM_ADAPT
        if(rg_is_peer_fb_reserved_ru((u8)i))
        {
            continue;
        }
#endif
        if((pLink->resourceOfUsedMap & bit) != 0)
        {
            if(rg_release_ru_at(dstNodeId, (u8)i))
            {
                released++;
            }
        }
    }
    return released;
}

void preAllocate_new_resource()
{
    int i;
    bandInfosOfLink_t *        pBandInfosOfLink;
    localNodeInfos_t *         pLocalNodeInfo;
    bandDemandInfos_t*         pBandDemandInfos;
    u8 myNodeId = get_own_node_id();
    u8 linkId;
    u8 startLink;
    u8 totalDemandNum;
    u8 grantedNum;
    u8 waitingNum;
    u8 allocatedTotal;
    u8 maxStep;
    s16 demandDiff;
    u8 number;
    u8 neighborRu;
    u8 neighborNode;
    u8 releaseStep;
    u8 idleReleased;
    u64 beforeReleaseMask;
    u64 afterReleaseMask;
    u64 releasedMask;
    BOOL fairRebalance;
    u8 fairTarget;
    u8 activeLinks;
    u8 dataRu;
    u8 peerGrant;
    u8 peerDemand;
    u8 ownDemand;
    const nwNeighborDemandInfo_t* pPeerDemand;
    u8 linkOrder[MAX_NODE_NUM];
    u32 linkOrderScore[MAX_NODE_NUM];
    u8 linkOrderCnt;
    u8 scanLid;
    u8 tmpLink;
    u8 a;
    u8 b;
    u32 tmpScore;
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;

    pLocalNodeInfo = get_local_node_infos();

    /* Rotate the first served link so that, when the RU pool runs dry, no
       fixed node-id order can starve the higher-numbered neighbours. */
#if NW_RG_LINK_ROTATION
    {
        static u8 s_linkStart = 0;
        linkId = s_linkStart;
        s_linkStart = (u8)((s_linkStart + 1) % MAX_NODE_NUM);
    }
#else
    linkId = 0;
#endif
    startLink = linkId;

#if NW_RG_AM_UM_ADAPT
    /* A pure AM sender may already hold the slots that the peer now needs for
       its 20 ms feedback grid.  Free those exact positions before allocation. */
    rg_release_peer_reserved_rus();
    {
        static u8 s_lastPeerFbReserve = 0;
        static u8 s_lastPeerFbSlots = 0;
        u8 slots = 0;

        if(rg_peer_fb_reserve_active)
        {
            u64 mask = rg_peer_fb_reserve_mask();
            u8 b;
            for(b = 0; b < resourceUnitNum; b++)
            {
                if(mask & (1ULL << b))
                {
                    slots++;
                }
            }
        }
        if((s_lastPeerFbReserve != rg_peer_fb_reserve_active) ||
           (s_lastPeerFbSlots != slots))
        {
            s_lastPeerFbReserve = rg_peer_fb_reserve_active;
            s_lastPeerFbSlots = slots;
            plLog(INF,"FIDBG peer fb reserve: active=%u slots=%u\r\n",
                rg_peer_fb_reserve_active,
                (unsigned int)slots);
        }
    }
#endif

#if NW_RG_AM_UM_ADAPT && (NW_RG_MIN_RU_PER_LINK > 0)
    /* Fairness floor: every backlogged link gets the minimum grant before any
       link takes its second RU, so a busy high-demand link cannot starve a
       low-rate neighbour when the pool runs dry.  Free-only; no preemption. */
    for(i = 0; i < MAX_NODE_NUM; i++){
        u8 lid = (u8)((startLink + i) % MAX_NODE_NUM);
        u8 alloc;
        u8 floorNum;

        if((lid == (myNodeId - 1)) || ((oneHopMap & (1UL << lid)) == 0)){
            continue;
        }
        pBandDemandInfos = &pLocalNodeInfo->dataSfDemand[lid];
        pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[lid];
        if(pBandDemandInfos->totalDemandDataSfNum == 0){
            continue;
        }
        alloc = (u8)(pBandInfosOfLink->grantedResourceUnitNum +
                     pBandInfosOfLink->waitingForGrantResourceUnitNum);
        floorNum = (pBandDemandInfos->totalDemandDataSfNum < NW_RG_MIN_RU_PER_LINK) ?
                   pBandDemandInfos->totalDemandDataSfNum : (u8)NW_RG_MIN_RU_PER_LINK;
        if(alloc < floorNum){
            rg_alloc_new((u8)(lid + 1), (u8)(floorNum - alloc),
                         pBandDemandInfos->amActive);
            update_bandDemand_localNodeBase((u8)(lid + 1));
        }
    }
#endif

    /* Control cells alone are 40 ms apart.  For a 20 ms target the AM
     * receiver needs extra data RUs that actually carry ARQ feedback.  Reserve
     * them before the data links are allowed to consume the whole pool. */
#if NW_RG_AM_UM_ADAPT
    rg_feedback_reserve_pass();
#endif

    /* the main pass starts at the same rotated link; the floor pass above may
       already have given some links their first RU */
    linkId = startLink;

    /* Build a priority order for the main pass: older unsatisfied demand and
     * lower current service first, with the rotating link order as tie-break. */
    linkOrderCnt = 0;
    for(scanLid = 0; scanLid < MAX_NODE_NUM; scanLid++)
    {
        if((scanLid != (u8)(myNodeId - 1)) &&
           ((oneHopMap & (1UL << scanLid)) != 0))
        {
            linkOrder[linkOrderCnt] = scanLid;
            linkOrderScore[linkOrderCnt] = rg_link_priority_score(scanLid);
            linkOrderCnt++;
        }
    }
    for(a = 0; a < linkOrderCnt; a++)
    {
        for(b = (u8)(a + 1); b < linkOrderCnt; b++)
        {
            u32 distA = (u32)((linkOrder[a] + MAX_NODE_NUM - startLink) % MAX_NODE_NUM);
            u32 distB = (u32)((linkOrder[b] + MAX_NODE_NUM - startLink) % MAX_NODE_NUM);
            if((linkOrderScore[b] > linkOrderScore[a]) ||
               ((linkOrderScore[b] == linkOrderScore[a]) && (distB < distA)))
            {
                tmpLink = linkOrder[a];
                linkOrder[a] = linkOrder[b];
                linkOrder[b] = tmpLink;
                tmpScore = linkOrderScore[a];
                linkOrderScore[a] = linkOrderScore[b];
                linkOrderScore[b] = tmpScore;
            }
        }
    }
    for(i = 0; i < linkOrderCnt; i++){
        linkId = linkOrder[i];
        
        if(linkId != (myNodeId - 1)){   //valid linkId
            /* Mesh: only allocate/release resources toward one-hop neighbors. */
            if((oneHopMap & (1UL << linkId)) != 0)
            {
                pBandDemandInfos = &pLocalNodeInfo->dataSfDemand[linkId];  //band demand information
                pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[linkId]; //actual band allocation information

                totalDemandNum =  pBandDemandInfos->totalDemandDataSfNum;
                grantedNum     =  pBandInfosOfLink->grantedResourceUnitNum;
                waitingNum     =  pBandInfosOfLink->waitingForGrantResourceUnitNum;
                allocatedTotal =  grantedNum + waitingNum;

#if (FIDBG_NODE2_MIN_TX_RU > 0)
                /* slave's link to node1: keep a minimum TX allocation for
                   uplink data + ARQ feedback (test knob) */
                if((myNodeId == 2) && (linkId == 0) &&
                   (totalDemandNum < FIDBG_NODE2_MIN_TX_RU)){
                    totalDemandNum = FIDBG_NODE2_MIN_TX_RU;
                }
                /* master: leave room for the slave's forced TX RUs */
                if(myNodeId == 1){
                    u8 cap = (resourceUnitNum > FIDBG_NODE2_MIN_TX_RU) ?
                             (u8)(resourceUnitNum - FIDBG_NODE2_MIN_TX_RU) : 0;
                    if(totalDemandNum > cap){
                        totalDemandNum = cap;
                    }
                }
#endif

#if (NW_RG_FAST_LANE_RU > 0)
                /* Fast lane for sparse/short bursts (e.g. ping).  Once this
                   min grant is confirmed it stays in the FI-visible schedule,
                   so a new burst does not have to wait for a fresh
                   pre-allocate/confirm/schedule pipeline.  Only enable on the
                   small-network test case and do not disturb AM links that
                   need the feedback grid / window. */
                if((totalDemandNum < (u8)NW_RG_FAST_LANE_RU) &&
                   rg_fast_lane_eligible(linkId))
                {
                    totalDemandNum = (u8)NW_RG_FAST_LANE_RU;
                }
#endif

                /* While a link has recent AM/ARQ/feedback activity, its grant
                 * may carry feedback RUs that data-RU utilization does not
                 * reflect.  Do not let demand hysteresis tear that grant down;
                 * new data demand above the existing grant still allocates. */
                if((pBandDemandInfos->amGuardCnt != 0) &&
                   (totalDemandNum < allocatedTotal))
                {
                    totalDemandNum = allocatedTotal;
                }

                fairRebalance = FALSE;
#if NW_RG_FAIR_REBALANCE_ENABLE
                pPeerDemand = nw_resource_grant_get_neighbor_demand((u8)(linkId + 1));
                if((pBandDemandInfos->tatalDemandDataByteNum >= NW_RG_FAIR_MIN_FLOW_BYTES) &&
                   (allocatedTotal > 0) &&
                   (pPeerDemand != TX_NULL) && pPeerDemand->valid &&
                   ((pPeerDemand->reportMap & (1UL << (myNodeId - 1))) != 0) &&
                   (pPeerDemand->bytes[myNodeId - 1] >= NW_RG_FAIR_MIN_FLOW_BYTES))
                {
                    peerGrant = rg_peer_grant_count((u8)(linkId + 1));
                    peerDemand = pPeerDemand->ru[myNodeId - 1];
                    ownDemand = totalDemandNum;
                    activeLinks = rg_active_link_count();
                    dataRu = rg_data_ru_capacity();
                    if(activeLinks <= 1)
                    {
                        fairTarget = dataRu;
                    }
                    else if((activeLinks == 2) && (peerDemand < (u8)(dataRu / 2)))
                    {
                        /* Water-filling: a small reverse flow gets room for its
                           data/feedback need, the rest stays available to us. */
                        fairTarget = (u8)(dataRu - peerDemand);
                    }
                    else
                    {
                        fairTarget = (u8)(dataRu / activeLinks);
                    }
                    if(fairTarget > ownDemand)
                    {
                        fairTarget = ownDemand;
                    }
                    if(fairTarget < (u8)(pBandDemandInfos->fbRuNeed + NW_RG_FAST_LANE_RU))
                    {
                        fairTarget = (u8)(pBandDemandInfos->fbRuNeed + NW_RG_FAST_LANE_RU);
                    }
                    if((allocatedTotal > (u8)(fairTarget + NW_RG_FAIR_HYSTERESIS_RU)) &&
                       (totalDemandNum > fairTarget))
                    {
                        plLog(INF, "FIDBG fair: link=%u own=%u peerGrant=%u peerDemand=%u active=%u dataRu=%u target=%u demand=%u\r\n",
                              (unsigned int)(linkId + 1), (unsigned int)allocatedTotal,
                              (unsigned int)peerGrant, (unsigned int)peerDemand,
                              (unsigned int)activeLinks, (unsigned int)dataRu,
                              (unsigned int)fairTarget, (unsigned int)totalDemandNum);
                        totalDemandNum = fairTarget;
                        fairRebalance = TRUE;
                    }
                }
#endif
                demandDiff = (s16)totalDemandNum - (s16)allocatedTotal;

#if NW_RG_AM_UM_ADAPT
                /* UM has no ARQ to hide a slow ramp: a burst may take several
                   RUs at once.  AM stays at the conservative step because the
                   window, not the grant, is usually the limit. */
                maxStep = pBandDemandInfos->amActive ? NW_RG_AM_RAMP_STEP : NW_RG_UM_RAMP_STEP;
#else
                maxStep = DEMAND_JITTER_BACKLOG_MAX_STEP;
#endif

                // FIDBG: per-link alloc decision snapshot
                if (totalDemandNum != 0 || allocatedTotal != 0)
                {
                    plLog(INF, "FIDBG preAlloc: link node%d demand=%u alloc=%u diff=%d\r\n",
                        linkId+1, totalDemandNum, allocatedTotal, demandDiff);
                }

#if (FIDBG_NODE2_MIN_TX_RU > 0)
                if((myNodeId == 2) && (linkId == 0) &&
                   (allocatedTotal < FIDBG_NODE2_MIN_TX_RU)){
                    /* add the missing slave TX RUs immediately instead of the
                       1/2-RU demand-jitter ramp */
                    number = (u8)(FIDBG_NODE2_MIN_TX_RU - allocatedTotal);
                    plLog(INF, "FIDBG node2 min TX: alloc=%u add=%u\r\n",
                          allocatedTotal, number);
                    search_available_resource(linkId+1, 0, number,
                                              FIDBG_NODE2_TX_STRIDE);
                }else
#endif
#if (NW_RG_FAST_LANE_RU > 0)
                if((totalDemandNum > 0) &&
                   (totalDemandNum <= (u8)NW_RG_FAST_LANE_RU) &&
                   (allocatedTotal > (u8)NW_RG_FAST_LANE_RU) &&
                   rg_fast_lane_eligible(linkId) &&
                   pBandDemandInfos->ruUtilValid &&
                   (pBandDemandInfos->ruUtilAvg <= (u8)NW_RG_SURPLUS_UTIL_LOW_PCT))
                {
                    number = (u8)(allocatedTotal - (u8)NW_RG_FAST_LANE_RU);
                    neighborRu = rg_neighbor_demand_pressure(&neighborNode);
                    releaseStep = (u8)NW_RG_SURPLUS_RELEASE_STEP;
                    if(neighborRu >= (u8)NW_RG_NEIGHBOR_PRESSURE_RU)
                    {
                        releaseStep = (u8)NW_RG_NEIGHBOR_RELEASE_STEP;
                    }
                    if(number > releaseStep)
                    {
                        number = releaseStep;
                    }
                    beforeReleaseMask = pBandInfosOfLink->resourceOfUsedMap |
                                        pBandInfosOfLink->resourceOfWaitUsedMap;
                    idleReleased = rg_release_idle_surplus(linkId+1,
                                                          pBandDemandInfos->ruIdleMaskLast,
                                                          number);
                    if(idleReleased < number)
                    {
                        release_resource_with_jitter(linkId+1, (u8)(number - idleReleased));
                    }
                    afterReleaseMask = pBandInfosOfLink->resourceOfUsedMap |
                                       pBandInfosOfLink->resourceOfWaitUsedMap;
                    releasedMask = beforeReleaseMask & (~afterReleaseMask);
                    if((releasedMask != 0) && (neighborNode != 0))
                    {
                        u8 offerPeer = (u8)(neighborNode - 1);
                        if(s_localOfferMask[offerPeer] == 0)
                        {
                            s_localOfferSeq[offerPeer]++;
                        }
                        s_localOfferMask[offerPeer] |= releasedMask;
                        s_localOfferAge[offerPeer] = 0;
                        plLog(INF, "FIDBG xfer offer: from=%u to=%u mask=0x%llx seq=%u\r\n",
                            (unsigned int)get_own_node_id(), (unsigned int)neighborNode,
                            (unsigned long long)releasedMask,
                            (unsigned int)s_localOfferSeq[offerPeer]);
                    }
                    plLog(INF, "FIDBG surplus release: node%d target=%u alloc=%u avg=%u%% neighbor=%u idle=%u release=%u\r\n",
                        linkId + 1, (unsigned int)totalDemandNum,
                        (unsigned int)allocatedTotal,
                        (unsigned int)pBandDemandInfos->ruUtilAvg,
                        (unsigned int)neighborRu, (unsigned int)idleReleased,
                        (unsigned int)number);
                }else
#endif
                if((totalDemandNum > 0) && (allocatedTotal == 0)){
                    number = totalDemandNum;
                    if(number > maxStep){
                        number = maxStep;
                    }
                    rg_alloc_new(linkId+1, number, pBandDemandInfos->amActive);
                }else if((totalDemandNum == 0) && (allocatedTotal > 0)){
                    number = allocatedTotal;
#if NW_RG_AM_UM_ADAPT
                    /* A large grant is reclaimed at once (fast re-use by
                       another link); only a small tail is released gradually
                       so a short gap in the offered load does not tear down a
                       burst grant completely. */
                    if((number > NW_RG_RELEASE_STEP) && (number <= 4)){
                        number = NW_RG_RELEASE_STEP;
                    }
#endif
                    release_resource_with_jitter(linkId+1, number);
                }else if(demandDiff > DEMAND_JITTER_BACKLOG_THRESH){
                    //backlog mode: demand significantly exceeds current allocation,
                    //increase faster to clear accumulated data in MAC buffer
                    number = (u8)demandDiff;
                    if(number > maxStep){
                        number = maxStep;
                    }
                    rg_alloc_new(linkId+1, number, pBandDemandInfos->amActive);
                }else if((demandDiff > DEMAND_JITTER_HYSTERESIS)
#if NW_RG_AM_UM_ADAPT
                         || (pBandDemandInfos->amActive &&
                             (demandDiff > 0) &&
                             (pBandDemandInfos->fbCurFix > 0))
#endif
                        ){
                    //normal hysteresis mode: demand slightly exceeds current allocation,
                    //increase slowly to keep allocation stable
                    number = (u8)(demandDiff - DEMAND_JITTER_HYSTERESIS);
#if NW_RG_AM_UM_ADAPT
                    /* Do not let the 1-RU hysteresis drop the last gap-repair
                       RU of an AM feedback grid. */
                    if((number == 0) && pBandDemandInfos->amActive &&
                       (demandDiff > 0) && (pBandDemandInfos->fbCurFix > 0))
                    {
                        number = 1;
                    }
#endif
                    if(number > DEMAND_JITTER_MAX_STEP){
                        number = DEMAND_JITTER_MAX_STEP;
                    }
                    rg_alloc_new(linkId+1, number, pBandDemandInfos->amActive);
                }else if((demandDiff < -DEMAND_JITTER_HYSTERESIS) ||
                         (fairRebalance && (demandDiff < 0))){
                    if(fairRebalance)
                    {
                        //release only the over-share above the equal RU share
                        number = (u8)(allocatedTotal - totalDemandNum);
                        if(number > (u8)NW_RG_FAIR_REBALANCE_STEP)
                        {
                            number = (u8)NW_RG_FAIR_REBALANCE_STEP;
                        }
                        beforeReleaseMask = pBandInfosOfLink->resourceOfUsedMap |
                                            pBandInfosOfLink->resourceOfWaitUsedMap;
                    }
                    else
                    {
                        //demand is smaller than current allocation, release resource
                        number = (u8)(-demandDiff - DEMAND_JITTER_HYSTERESIS);
                        if(number > DEMAND_JITTER_MAX_STEP){
                            number = DEMAND_JITTER_MAX_STEP;
                        }
                    }
                    if(fairRebalance)
                    {
                        number = rg_release_fair_surplus(linkId + 1, number);
                    }
                    else
                    {
                        release_resource_with_jitter(linkId+1, number);
                    }
                    if(fairRebalance)
                    {
                        afterReleaseMask = pBandInfosOfLink->resourceOfUsedMap |
                                           pBandInfosOfLink->resourceOfWaitUsedMap;
                        releasedMask = beforeReleaseMask & (~afterReleaseMask);
                        if(releasedMask != 0)
                        {
                            neighborNode = (u8)(linkId + 1);
                            if(s_localOfferMask[linkId] == 0)
                            {
                                s_localOfferSeq[linkId]++;
                            }
                            s_localOfferMask[linkId] |= releasedMask;
                            s_localOfferAge[linkId] = 0;
                            plLog(INF, "FIDBG xfer offer: from=%u to=%u mask=0x%llx seq=%u\r\n",
                                (unsigned int)get_own_node_id(), (unsigned int)neighborNode,
                                (unsigned long long)releasedMask,
                                (unsigned int)s_localOfferSeq[linkId]);
                            plLog(INF, "FIDBG fair release: link=%u own=%u peer=%u target=%u demand=%u release=%u mask=0x%llx\r\n",
                                (unsigned int)(linkId + 1), (unsigned int)allocatedTotal,
                                (unsigned int)peerGrant, (unsigned int)fairTarget,
                                (unsigned int)totalDemandNum, (unsigned int)number,
                                (unsigned long long)releasedMask);
                        }
                    }
                }
                //else: demand is within hysteresis margin, keep current allocation stable

                update_bandDemand_localNodeBase(linkId+1);
            }
        }
    }

}

#if (FIDBG_NODE2_MIN_TX_RU > 0)
/* The RUs reserved for the slave's uplink/feedback.  Node1 skips them when it
 * builds its own allocation, so they stay free for node2; the base/stride
 * match node2's search order and spread the RUs across the 80ms period. */
static BOOL fidbg_is_node2_reserved_ru(u8 resourceIdx)
{
    u8 k;
    for(k = 0; k < FIDBG_NODE2_MIN_TX_RU; k++){
        u8 ru = (u8)((FIDBG_NODE2_TX_BASE + (u16)k * FIDBG_NODE2_TX_STRIDE) % resourceUnitNum);
        if(resourceIdx == ru){
            return TRUE;
        }
    }
    return FALSE;
}
#endif

/**
  ****************************************************************************************
  * @brief search new available resource 
  *        
  * @param[in] u8 startPos:  the first resource begin to search
  * @param[in] u8 number:    the number of resource need to search
  * @param[in] u8 dstNodeId: the destination Ndoe id of point to point link
  * @param[in] u32 * resourceMap:  resource Map which indicate 
  *
  * @return u8:  the number of actual allocated resource
  * 
  * @note   called when FI will be send immediately,but must run detect_resource_conflict()
  *         confirm_preAllocate_resource() firstly
  ****************************************************************************************
  */
u8 search_available_resource(u8 dstNodeId, u8 startPos, u8 number, u8 stride)
{
    u8 preAllocatedNum;
    int i;
    resourceAllocateStatus_t * pResourceAllocateStatus;
    bandInfosOfLink_t        * pBandInfosOfLink;
    u8  resourceIdx;
    u8  baseIdx;
    BOOL isAvailable;
    u8  myNodeId;
    u64 resourceMap;
    u64 peerOfferAll = rg_peer_offer_all_mask();
    u64 localOfferAll = rg_local_offer_all_mask();
    u64 remoteOfferAll = rg_remote_offer_all_mask();
    u32 directKnownMap = rg_direct_known_map();
    u8  pass;
    u8  passCount;

    //assert((startPos < resourceUnitNum) && (number > 0));
    if((startPos >= resourceUnitNum) || (number == 0)){
        plLog(ERR,"%s,%s:startPos(%d) >= resourceUnitNum(%d) || number(%d) == 0",__FILE__,__FUNCTION__,(unsigned int)startPos,(unsigned int)resourceUnitNum,(unsigned int)number); 
    }

    //initiliazation
    preAllocatedNum = 0;
    resourceMap     = 0;
    myNodeId        = get_own_node_id();

    //spread search start position across RUs based on source/destination node ids
    //to avoid all nodes scanning from RU 0 and clustering on the same resources
    baseIdx = (u8)((myNodeId * 17U + dstNodeId * 7U) % (u8)resourceUnitNum);
    if(stride == 0){
        stride = 1;
    }
    passCount = (peerOfferAll != 0) ? 2 : 1;

    //search each resource unit and judge whether it's available for local node
    for(pass = 0; pass < passCount; pass++){
    for(i = 0; i < resourceUnitNum; i++){
        resourceIdx = (u8)(((u16)baseIdx + (u16)i * stride) % resourceUnitNum);
        if((pass == 0) && (peerOfferAll != 0) &&
           ((peerOfferAll & (1ULL << resourceIdx)) == 0)){
            continue;
        }
        if((localOfferAll & (1ULL << resourceIdx)) != 0){
            continue;
        }
        if((remoteOfferAll & (1ULL << resourceIdx)) != 0){
            continue;
        }
        pResourceAllocateStatus = &resourceAllocateTable[resourceIdx];

        /* never re-select an RU already granted/pre-granted to myself: it is
        already counted in the link's allocatedTotal, and re-selecting it
        would double-count the grant and demote busy 2->1 */
        if((pResourceAllocateStatus->busy > 0) &&
           (pResourceAllocateStatus->nodeId == myNodeId)){
            isAvailable = FALSE;
        }
        else
        //judge whether the resource is available
#ifdef SUPPORT_PTP_OPTIMIZE   //support ptp resource allocation opimization
        isAvailable = (pResourceAllocateStatus->ptpNodeMap == 0) && ...  //condition 1: all 1hop not receive information on this resource
                      ((pResourceAllocateStatus->reportFiNodeMap & (1UL << (dstNodeId-1))) == 0); //condition 2: all 1hop neighbor of detination node not occupy this resoruce
        //free resource is also available 
        isAvailable = isAvailable || (pResourceAllocateStatus->busy == 0);
#else
        isAvailable = ((pResourceAllocateStatus->busy == 0) &&
                       ((pResourceAllocateStatus->twoHopNodeMap &
                         (~directKnownMap)) == 0)) ||
                      isExposedResourceReusable(resourceIdx,dstNodeId);
#endif  
#if NW_RG_AM_UM_ADAPT
        /* The normal (non-gap) allocation path must honor the same peer
           feedback reserve as rg_ru_is_available().  Otherwise a sender with
           an AM window allocates its own data RUs on the four slots reserved
           for the receiver's feedback, and the receiver can never place its
           extra feedback opportunities at the planned grid positions. */
        if(rg_peer_fb_reserve_active && (!rg_alloc_for_feedback) &&
           rg_is_peer_fb_reserved_ru(resourceIdx)){
            isAvailable = FALSE;
        }
#endif
#if (FIDBG_NODE2_MIN_TX_RU > 0)
        /* master: leave the slave's reserved TX RUs free */
        if((myNodeId == 1) && (dstNodeId == 2) &&
           fidbg_is_node2_reserved_ru(resourceIdx)){
            isAvailable = FALSE;
        }
#endif
        if(isAvailable){
            resourceMap = resourceMap | (1ULL << resourceIdx);

            //update FI resource status
            frameResourceInfos.resourceUnitStatus[resourceIdx].busy    = 1;
            frameResourceInfos.resourceUnitStatus[resourceIdx].ptpFlag = 0;
            frameResourceInfos.resourceUnitStatus[resourceIdx].srcNodeId = myNodeId;
            frameResourceInfos.resourceUnitStatus[resourceIdx].dstNodeId = dstNodeId;

            //update resource allocate table
            pResourceAllocateStatus->busy = 1;
            pResourceAllocateStatus->newFlag = 1;
            pResourceAllocateStatus->nodeId  = myNodeId;
            pResourceAllocateStatus->ptpNodeMap = 0;
            pResourceAllocateStatus->nodeIdFromDstFi = 0;
            pResourceAllocateStatus->reportFiNodeMap |= (1UL << (myNodeId - 1));

            preAllocatedNum = preAllocatedNum + 1;
            if(preAllocatedNum == number){
                break;
            }
        }

    }
    if(preAllocatedNum == number){
        break;
    }
    }

    //update band alloation information of local node
    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId-1];
    pBandInfosOfLink->waitingForGrantResourceUnitNum += preAllocatedNum;
    pBandInfosOfLink->resourceOfWaitUsedMap          |= resourceMap;

    plLog(INF, "FIDBG search: dst=%d want=%d got=%d map=0x%llx peer=0x%llx local=0x%llx remote=0x%llx direct=0x%x\r\n",
        dstNodeId, number, preAllocatedNum, resourceMap,
        peerOfferAll, localOfferAll, remoteOfferAll, directKnownMap);

    if(pBandInfosOfLink->waitingForGrantResourceUnitNum > 0 || pBandInfosOfLink-> grantedResourceUnitNum > 0){
        bandInfosOfLocalNode.ptpLinkValidMap |= (1UL << (dstNodeId-1));
    }else{
        bandInfosOfLocalNode.ptpLinkValidMap &= (~(1UL << (dstNodeId-1)));
    }

    return preAllocatedNum;

}

/**
  ****************************************************************************************
  * @brief release resource with jitter suppression.
  *        Try to cancel waiting (pre-allocated) resources first, then release granted ones.
  *        
  * @param[in] u8 number:    the number of resource need to release,must be large than 0
  * @param[in] u8 dstNodeId: the destination Ndoe id of point to point link
  *
  * @return void
  * 
  * @note   called only by preAllocate_new_resource() to enforce demand jitter hysteresis
  ****************************************************************************************
  */
static void release_resource_with_jitter(u8 dstNodeId, u8 number)
{
    int i;
    u8 releasedNum;
    bandInfosOfLink_t *        pBandInfosOfLink;
    resourceAllocateStatus_t * pResourceAllocateStatus;
    bandDemandInfos_t *        pBandDemandInfos;
    u64 *                      pResourceMap;

    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId-1];
    pBandDemandInfos = &get_local_node_infos()->dataSfDemand[dstNodeId - 1];
    releasedNum = 0;

    //step 1: cancel waiting (pre-allocated) resources first
    pResourceMap = &pBandInfosOfLink->resourceOfWaitUsedMap;
    for(i = 0; (i < resourceUnitNum) && (releasedNum < number); i++){
        if((*pResourceMap & (1ULL << i)) > 0){
            pResourceAllocateStatus = &resourceAllocateTable[i];

            //clear from waiting map
            *pResourceMap &= ~(1ULL << i);
            pBandInfosOfLink->waitingForGrantResourceUnitNum -= 1;
            pBandDemandInfos->fbRuMask &= ~(1ULL << i);

            //update FI resource status
            frameResourceInfos.resourceUnitStatus[i].busy    = 0;
            frameResourceInfos.resourceUnitStatus[i].ptpFlag = 0;
            frameResourceInfos.resourceUnitStatus[i].srcNodeId = 0;
            frameResourceInfos.resourceUnitStatus[i].dstNodeId = 0;

            //update resource allocate table
            pResourceAllocateStatus->busy = 0;
            pResourceAllocateStatus->newFlag = 0;
            pResourceAllocateStatus->nodeId  = 0;
            pResourceAllocateStatus->ptpNodeMap = 0;
            pResourceAllocateStatus->nodeIdFromDstFi = 0;
            pResourceAllocateStatus->reportFiNodeMap = 0;
            pResourceAllocateStatus->twoHopNodeMap = 0;

            releasedNum += 1;
        }
    }

    //step 2: if still need release, release granted resources
    if(releasedNum < number){
        release_granted_resource(dstNodeId, number - releasedNum);
    }
}

/**
  ****************************************************************************************
  * @brief release granted resource 
  *        
  * @param[in] u8 number:    the number of resource need to release,must be large than 0
  * @param[in] u8 dstNodeId: the destination Ndoe id of point to point link
  *
  * @return void
  * 
  * @note   
  *         
  ****************************************************************************************
  */
void release_granted_resource(u8 dstNodeId,u8 number)
{
    int i;
    int hasDeletedNum;
    bandInfosOfLink_t        * pBandInfosOfLink;
    resourceAllocateStatus_t * pResourceAllocateStatus;
    bandDemandInfos_t        * pBandDemandInfos;
    u64  resourceOfUsedMap;     
    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId-1]; 
    pBandDemandInfos = &get_local_node_infos()->dataSfDemand[dstNodeId - 1];
    resourceOfUsedMap= pBandInfosOfLink->resourceOfUsedMap;

    //
    //assert((number <= pBandInfosOfLink->grantedResourceUnitNum) && (number > 0));
    if((number > pBandInfosOfLink->grantedResourceUnitNum) || (number == 0)){
        plLog(ERR,"%s,%s:number(%d) > pBandInfosOfLink->grantedResourceUnitNum(%d) || number(%d) == 0",__FILE__,__FUNCTION__,number,(unsigned int)(pBandInfosOfLink->grantedResourceUnitNum),(unsigned int)number); 
    }

    hasDeletedNum = 0;
    for(i = 0; i < resourceUnitNum; i++){
         pResourceAllocateStatus = &resourceAllocateTable[i];

        if((resourceOfUsedMap & (1ULL << i)) > 0){
            //release this resource
            pBandInfosOfLink->resourceOfUsedMap &= (~(1ULL << i));
            pBandInfosOfLink->grantedResourceUnitNum -= 1;
            pBandDemandInfos->fbRuMask &= ~(1ULL << i);

            //update FI resource status
            frameResourceInfos.resourceUnitStatus[i].busy    = 0;
            frameResourceInfos.resourceUnitStatus[i].ptpFlag = 0;
            frameResourceInfos.resourceUnitStatus[i].srcNodeId = 0;
            frameResourceInfos.resourceUnitStatus[i].dstNodeId = 0;

            //update resource allocate table
            pResourceAllocateStatus->busy = 0;
            pResourceAllocateStatus->newFlag = 0;
            pResourceAllocateStatus->nodeId  = 0;
            pResourceAllocateStatus->ptpNodeMap = 0;
            pResourceAllocateStatus->nodeIdFromDstFi = 0;
            pResourceAllocateStatus->reportFiNodeMap = 0;

            hasDeletedNum += 1;
            if(hasDeletedNum == number){   //has released enough resource
                break;
            }
        }
    }

    //update band alloation information of local node
    if(pBandInfosOfLink->waitingForGrantResourceUnitNum > 0 || pBandInfosOfLink-> grantedResourceUnitNum > 0){
        bandInfosOfLocalNode.ptpLinkValidMap |= (1UL << (dstNodeId-1));
    }else{
        bandInfosOfLocalNode.ptpLinkValidMap &= (~(1UL << (dstNodeId-1)));
    }
}

/* Role of the SF1 cell at frameIdx in the static 4-frame control grid:
 *   1 = normal own control cell (FI / ARQ second cell)
 *   3 = extra own ARQ-only cell (max_node_cnt=2)
 *   0 = peer/reserved cell.
 * Compute it from the same formula as init_tx_rx_sf_schdl() instead of
 * trusting ctrlKind, which could have been left stale by an earlier arm. */
static u8 rg_sf1_ctrl_role(u8 frameIdx)
{
    localNodeInfos_t *p = get_local_node_infos();
    u8 ctrlPerFrame = (u8)(p->ctrlSfConf + 1);
    u8 maxN = max_node_cnt;
    u8 nodeNumAdj;
    u16 controlFrameIdx;
    u8 curNodeId;

    if((maxN == 0) || (ctrlPerFrame == 0)){
        return 0;
    }
    nodeNumAdj = (u8)(((maxN + 3) / 4) * 4);
    if(nodeNumAdj == 0){
        return 0;
    }
    /* The first control subframe of each frame is SF1 in this build. */
    controlFrameIdx = (u16)frameIdx * ctrlPerFrame;
    curNodeId = (u8)(((controlFrameIdx + nodeNumAdj / 2) % nodeNumAdj) + 1);

    if(curNodeId == get_own_node_id()){
        return 1;
    }
    if((maxN == 2) && (p->ctrlSfConf == 0) &&
       (curNodeId > maxN) && ((u8)(curNodeId - maxN) == get_own_node_id())){
        return 3;
    }
    return 0;
}

static void schedule_fi_control_sf(void)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 curRf = get_local_node_infos()->radioFrame;
    u8 fiFrame = 0xFF;
    u8 k;

    /* The schedule is a 32-frame ring, so "frameIdx >= curRf" cannot tell last
       period's arm from this period's target (rf6 of the previous period sits
       at ring offset 6 from rf0).  This function runs exactly once per 80 ms
       period, so clear every inherited control arm first and re-arm below.
       It also fixes the old early-return that could skip a period entirely. */
    for(k = 0; k < 32; k++){
        sf_schdl_t *pSf = &sfSchdlPtr[k][NW_MESH_SF0_NUM];
        u8 role = rg_sf1_ctrl_role(k);
        if(pSf->action == SF_TX_CTRL_DATA){
            pSf->action = SF_TX_DATA;
        }
        /* An own control cell must return to its unarmed TX-DATA base state
         * when the period restarts.  If some earlier lookup left the raw
         * action as AGC_DMRS_TX, restore it so the FI scan can see it. */
        if(((role == 1) || (role == 3)) &&
           (pSf->action == SF_AGC_DMRS_TX)){
            pSf->action = SF_TX_DATA;
            pSf->nodeId = 0xff;
        }
        /* Normalize stale arm markers too: a cell whose action was reset to
         * SF_TX_DATA but whose ctrlKind stayed 1/2 must become a candidate
         * again.  Preserve only the extra ARQ-only role (role 3). */
        pSf->ctrlKind = (role == 3) ? 3 : 0;
    }

    /* Arm the NEAREST own control cell inside the current 8-frame period.
       (The previous implementation always armed the lowest frame index, which
       is only reached once per 32-frame superframe.) */
    /* Prefer the normal own control cell (role 1) so the extra ARQ-only
     * cells are not consumed as the FI carrier.  Do not require ctrlKind==0
     * here; the role is authoritative and stale markers were normalized
     * above. */
    for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++){
        u8 frameIdx = (u8)((curRf + k) % 32);
        sf_schdl_t *pSf = &sfSchdlPtr[frameIdx][NW_MESH_SF0_NUM];
        if((pSf->action == SF_TX_DATA) && (pSf->nodeId == 0xff) &&
           (rg_sf1_ctrl_role(frameIdx) == 1)){
            pSf->action = SF_TX_CTRL_DATA;
            pSf->ctrlKind = 1;
            fiFrame = frameIdx;
            break;
        }
    }
    /* Safety fallback for configurations where SF1 has no normal role
     * (e.g. multiple control subframes): use any unmarked own SF1 cell, then
     * finally any own SF1 cell.  Never leave the whole period without FI. */
    if(fiFrame == 0xFF){
        for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++){
            u8 frameIdx = (u8)((curRf + k) % 32);
            sf_schdl_t *pSf = &sfSchdlPtr[frameIdx][NW_MESH_SF0_NUM];
            if((pSf->action == SF_TX_DATA) && (pSf->nodeId == 0xff) &&
               (pSf->ctrlKind != 3)){
                pSf->action = SF_TX_CTRL_DATA;
                pSf->ctrlKind = 1;
                fiFrame = frameIdx;
                break;
            }
        }
    }
    if(fiFrame == 0xFF){
        for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++){
            u8 frameIdx = (u8)((curRf + k) % 32);
            sf_schdl_t *pSf = &sfSchdlPtr[frameIdx][NW_MESH_SF0_NUM];
            if((pSf->action == SF_TX_DATA) && (pSf->nodeId == 0xff)){
                pSf->action = SF_TX_CTRL_DATA;
                pSf->ctrlKind = 1;
                fiFrame = frameIdx;
                break;
            }
        }
    }
    if(fiFrame == 0xFF){
        plLog(ERR,"%s,%s:no control subframe available for FI",__FILE__,__FUNCTION__);
        for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++){
            u8 frameIdx = (u8)((curRf + k) % 32);
            sf_schdl_t *pSf = &sfSchdlPtr[frameIdx][NW_MESH_SF0_NUM];
            plLog(INF, "FIDBG fisel miss: rf=%u act=%u node=%u kind=%u role=%u\r\n",
                frameIdx, pSf->action, pSf->nodeId, pSf->ctrlKind,
                rg_sf1_ctrl_role(frameIdx));
        }
        return;
    }

#if NW_RG_AM_UM_ADAPT && (NW_RG_FB_CTRL_CELLS > 1)
    /* Arm every other own control cell in the current 8-frame period as an
       ARQ-only cell: the normal second cell plus the spare SF1 cells that
       exist when max_node_cnt=2.  The FI is only sent on the ctrlKind=1 cell;
       the ARQ-only cells are flagged to MAC by ctrlKind. */
    if(rg_any_feedback_active() ||
       ((max_node_cnt == 2) && (!rg_peer_fb_reserve_active))){
        u8 armedCnt = 1; /* FI counts as one */
        for(k = 0; (k < NW_RG_ALLOC_PERIOD_FRAMES) &&
                    (armedCnt < (u8)NW_RG_FB_CTRL_CELLS); k++){
            u8 frameIdx = (u8)((curRf + k) % 32);
            sf_schdl_t *pSf = &sfSchdlPtr[frameIdx][NW_MESH_SF0_NUM];
            if(frameIdx == fiFrame){
                continue;
            }
            if((pSf->action == SF_TX_DATA) && (pSf->nodeId == 0xff)){
                pSf->action = SF_TX_CTRL_DATA;
                if((pSf->ctrlKind != 3) ||
                   ((max_node_cnt == 2) && (!rg_any_feedback_active()) &&
                    (!rg_peer_fb_reserve_active))){
                    pSf->ctrlKind = 2;
                }
                armedCnt++;
                plLog(INF, "FIDBG fb cell armed: rf=%u (FI rf=%u) kind=%u\r\n",
                    frameIdx, fiFrame, pSf->ctrlKind);
            }
        }
    }
#endif

    /* The static SF1 grid already reserves every normal own control cell for
     * this node.  Leave none of them idle: otherwise an urgent ICMP packet
     * that misses the FI cell waits a full 80 ms period before it can be sent
     * again.  FI still occupies only fiFrame; the remaining cells carry
     * ARQ/urgent control SDUs. */
    for(k = 0; k < NW_RG_ALLOC_PERIOD_FRAMES; k++)
    {
        u8 frameIdx = (u8)((curRf + k) % 32);
        sf_schdl_t *pSf = &sfSchdlPtr[frameIdx][NW_MESH_SF0_NUM];
        if((frameIdx != fiFrame) &&
           (pSf->action == SF_TX_DATA) && (pSf->nodeId == 0xff) &&
           (rg_sf1_ctrl_role(frameIdx) == 1))
        {
            pSf->action = SF_TX_CTRL_DATA;
            pSf->ctrlKind = 2;
        }
    }
}
/**
  ****************************************************************************************
  * @brief send frame information,include(1)make frame information message(2)send FI to MAC layer
  *        
  * @param[in] void
  *
  * @return u32:1:SUCC 0:FLASE
  * 
  * @note   
  *         
  ****************************************************************************************
  */
 BOOL send_frameInformation()
 {
    u8* ppmsgBody = TX_NULL;
    ctrl_msg_t * pSduBody;
    u32 status;
    frameResourceInfos_t fi;
    u8 peerIdx;

    /* Bounded lifetime for each per-neighbour offer/commit entry. */
    for(peerIdx = 0; peerIdx < MAX_NODE_NUM; peerIdx++)
    {
        if(s_localOfferMask[peerIdx] != 0)
        {
            if(s_localOfferAge[peerIdx] < 0xFF)
            {
                s_localOfferAge[peerIdx]++;
            }
            if(s_localOfferAge[peerIdx] >= (u8)NW_RG_XFER_TTL_PERIODS)
            {
                s_localOfferMask[peerIdx] = 0;
            }
        }
        if(s_localCommitMask[peerIdx] != 0)
        {
            if(s_localCommitAge[peerIdx] < 0xFF)
            {
                s_localCommitAge[peerIdx]++;
            }
            if(s_localCommitAge[peerIdx] >= (u8)NW_RG_XFER_TTL_PERIODS)
            {
                s_localCommitMask[peerIdx] = 0;
            }
        }
    }

    /* !step 1: make frame information message */

    //apply for memory space for FI message
	status = osalBlockGetApi((void **)&ppmsgBody, SDU_BLOCK, (sizeof(ctrl_msg_t) + sizeof(RX_NW_BANDWIDTH_FI_RX_IND_MSG_S) + 1), 0, __func__,__LINE__);
    if(status){
        return FALSE;
    }
    //update FI message parameters
    pSduBody = (ctrl_msg_t *)ppmsgBody;
    pSduBody->msg_type = NW_BANDWIDTH_FI;
    memcpy(&fi,&frameResourceInfos,sizeof(fi));

#if NW_RG_CENTRAL_SCHED
    fi.centralMode = rg_central_active() ? 1 : 0;
    fi.centralMaster = s_centralCoordinatorId;
    fi.centralRelay = (get_own_node_id() == s_centralCoordinatorId) ? 0 : 1;
    fi.centralParent = rg_central_parent_node();
    fi.centralEpoch = 0;
    fi.centralGrantValid = 0;
    fi.centralHold = 0;
    fi.centralGrantLinkCount = 0;
    memset(fi.centralGrantLinkId, 0, sizeof(fi.centralGrantLinkId));
    memset(fi.centralGrantLinkMask, 0, sizeof(fi.centralGrantLinkMask));
    if(rg_central_active())
    {
        const u64 (*pMasks)[NW_RG_CENTRAL_MAX_NODES] = NULL;
        u8 useFilter = (get_own_node_id() != s_centralCoordinatorId) ? 1 : 0;
        u8 count = 0;

        if(s_centralPendingValid)
        {
            fi.centralEpoch = s_centralPendingEpoch;
            fi.centralGrantValid = 1;
            fi.centralHold = s_centralPendingHold;
            pMasks = s_centralPending;
        }
        else if(s_centralAppliedValid)
        {
            fi.centralEpoch = s_centralAppliedEpoch;
            fi.centralGrantValid = 1;
            fi.centralHold = 0;
            pMasks = s_centralApplied;
        }
        if(pMasks != NULL)
        {
            u32 relayFilter = s_centralDescendantMap;
            if(useFilter && (get_own_node_id() >= 1))
            {
                /* The child needs its parent's TX row to build its RX
                 * schedule; include our own row in addition to descendants. */
                relayFilter |= (1UL << (get_own_node_id() - 1U));
            }
            count = rg_central_pack_grant(&fi, pMasks, useFilter,
                                          relayFilter);
        }
        if(useFilter &&
           ((s_centralDescendantMap == 0) ||
            (!s_centralPendingValid && !s_centralAppliedValid)))
        {
            fi.centralGrantValid = 0;
            fi.centralEpoch = 0;
            fi.centralHold = 0;
            fi.centralGrantLinkCount = 0;
        }
    }
#endif

    //fill 2-hop bitmap: for each RU, broadcast the set of 1-hop neighbors we heard occupying it
    {
        int idx;
        for(idx = 0; idx < resourceUnitNum; idx++){
            fi.twoHopBitmap[idx] = resourceAllocateTable[idx].reportFiNodeMap;
        }
    }
    /* Demand snapshot for one-hop neighbours.  This is intentionally only a
     * report; allocation logic is unchanged in this first stage. */
    {
        u32 oneHop = get_neighbour_list()->nListFor1HopMap;
        u8 i;
        fi.demandReportMap = 0;
        fi.demandSeq = ++s_fiDemandSeq;
        memset(fi.demandFbInfo, 0, sizeof(fi.demandFbInfo));
        for(i = 0; i < MAX_NODE_NUM; i++)
        {
            fi.demandBytes[i] = 0;
            fi.demandRu[i] = 0;
            fi.demandAge[i] = 0;
            if(oneHop & (1UL << i))
            {
                bandDemandInfos_t* pDemand = &(get_local_node_infos()->dataSfDemand[i]);
                u32 pending = pDemand->tatalDemandDataByteNum;
                fi.demandBytes[i] = (pending > 0xFFFFU) ? 0xFFFFU : (u16)pending;
                fi.demandRu[i] = pDemand->totalDemandDataSfNum;
#if NW_RG_CENTRAL_SCHED
                if(i < NW_RG_CENTRAL_MAX_NODES)
                {
                    fi.demandFbInfo[i] =
                        rg_central_fb_pack(pDemand->fbRuNeed,
                                           pDemand->peerFbRuNeed);
                }
#endif
                fi.demandAge[i] = pDemand->demandAge;
                /* Only an actually active destination belongs in the active
                 * flow report.  Marking every one-hop neighbour made the
                 * active-flow count over-count idle destinations. */
                if(pending >= NW_RG_FAIR_MIN_FLOW_BYTES)
                {
                    fi.demandReportMap |= (1UL << i);
                }
            }
        }
    }
#if NW_RG_CENTRAL_SCHED
    /* Forward the demand snapshots we know to the rest of the control tree.
     * A chain node (node2) thus carries node3's demand to the master; the
     * master can allocate node3's outgoing links without hearing node3. */
    {
        u8 myId = get_own_node_id();
        u8 i;
        u8 slot = 0;
        u8 relayOverflow = 0;
        u8 d;

        fi.relayDemandCount = 0;
        memset(fi.relayDemandLinkId, 0, sizeof(fi.relayDemandLinkId));
        memset(fi.relayDemandSeq, 0, sizeof(fi.relayDemandSeq));
        memset(fi.relayDemandBytes, 0, sizeof(fi.relayDemandBytes));
        memset(fi.relayDemandRu, 0, sizeof(fi.relayDemandRu));
        memset(fi.relayDemandFbInfo, 0, sizeof(fi.relayDemandFbInfo));
        memset(fi.relayDemandAge, 0, sizeof(fi.relayDemandAge));
        for(i = 0; i < NW_RG_CENTRAL_MAX_NODES; i++)
        {
            if((i == (u8)(myId - 1)) ||
               (!s_neighborDemandInfo[i].valid) ||
               ((s_centralDescendantMap & (1UL << i)) == 0))
            {
                continue;
            }
            for(d = 0; d < NW_RG_CENTRAL_MAX_NODES; d++)
            {
                BOOL hasReport = (BOOL)((s_neighborDemandInfo[i].reportMap &
                                         (1UL << d)) != 0);
                u8 fbInfo = rg_central_fb_pack(s_neighborDemandInfo[i].fbRu[d],
                                               s_neighborDemandInfo[i].peerFb[d]);

                if(!hasReport && (fbInfo == 0))
                {
                    continue;
                }
                if(slot >= (u8)NW_RG_CENTRAL_RELAY_ENTRY_MAX)
                {
                    relayOverflow++;
                    continue;
                }
                fi.relayDemandLinkId[slot] =
                    rg_central_link_id((u8)(i + 1U), (u8)(d + 1U));
                fi.relayDemandSeq[slot] = s_neighborDemandInfo[i].seq;
                fi.relayDemandBytes[slot] =
                    hasReport ? s_neighborDemandInfo[i].bytes[d] : 0;
                fi.relayDemandRu[slot] =
                    hasReport ? s_neighborDemandInfo[i].ru[d] : 0;
                fi.relayDemandFbInfo[slot] = fbInfo;
                fi.relayDemandAge[slot] =
                    hasReport ? s_neighborDemandInfo[i].age[d] : 0;
                slot++;
            }
        }
        fi.relayDemandCount = slot;
        if(relayOverflow != 0)
        {
            plLog(WARN, "FIDBG central relay demand overflow: max=%u dropped=%u\r\n",
                (unsigned int)NW_RG_CENTRAL_RELAY_ENTRY_MAX,
                (unsigned int)relayOverflow);
        }
    }
#endif
    /* Minimal FI-level release/claim notice: advertise RUs already released
     * by this node and report which offered RUs we have claimed. */
    {
        u64 ownedMask = 0;
        u8 li;
        u8 slot;

        memset(fi.releaseOfferMask, 0, sizeof(fi.releaseOfferMask));
        memset(fi.releaseOfferTo, 0, sizeof(fi.releaseOfferTo));
        memset(fi.releaseOfferSeq, 0, sizeof(fi.releaseOfferSeq));
        memset(fi.claimMask, 0, sizeof(fi.claimMask));
        memset(fi.claimPeer, 0, sizeof(fi.claimPeer));
        memset(fi.claimSeq, 0, sizeof(fi.claimSeq));
        memset(fi.commitMask, 0, sizeof(fi.commitMask));
        memset(fi.commitTo, 0, sizeof(fi.commitTo));
        memset(fi.commitSeq, 0, sizeof(fi.commitSeq));
        for(li = 0; li < MAX_NODE_NUM; li++)
        {
            ownedMask |= bandInfosOfLocalNode.bandInfosOfLink[li].resourceOfUsedMap;
            ownedMask |= bandInfosOfLocalNode.bandInfosOfLink[li].resourceOfWaitUsedMap;
        }
        slot = 0;
        for(li = 0; (li < MAX_NODE_NUM) && (slot < NW_RG_XFER_MAX_PEERS); li++)
        {
            if(s_localOfferMask[li] != 0)
            {
                fi.releaseOfferMask[slot] = s_localOfferMask[li];
                fi.releaseOfferTo[slot] = (u8)(li + 1);
                fi.releaseOfferSeq[slot] = s_localOfferSeq[li];
                slot++;
            }
        }
        slot = 0;
        for(li = 0; (li < MAX_NODE_NUM) && (slot < NW_RG_XFER_MAX_PEERS); li++)
        {
            u64 claim = s_peerOfferMask[li] & ownedMask;
            if(claim != 0)
            {
                fi.claimMask[slot] = claim;
                fi.claimPeer[slot] = (u8)(li + 1);
                fi.claimSeq[slot] = s_peerOfferSeq[li];
                slot++;
            }
        }
        slot = 0;
        for(li = 0; (li < MAX_NODE_NUM) && (slot < NW_RG_XFER_MAX_PEERS); li++)
        {
            if(s_localCommitMask[li] != 0)
            {
                fi.commitMask[slot] = s_localCommitMask[li];
                fi.commitTo[slot] = (u8)(li + 1);
                fi.commitSeq[slot] = s_localCommitSeq[li];
                slot++;
            }
        }
    }
    memcpy(pSduBody->msgbody,&fi,sizeof(fi));

    /* !step 2: send FI to MAC layer */
    put_ctlmsg_inbuff(NW_BANDWIDTH_FI, pSduBody, CTRL_MSG_SIZE(RX_NW_BANDWIDTH_FI_RX_IND_MSG_S));
    get_local_node_infos()->ctrlDataTxByte += CTRL_MSG_SIZE(RX_NW_BANDWIDTH_FI_RX_IND_MSG_S);
    plLog(INF, "FIDBG: FI queued to MAC, len=%d ctrlDataTxByte=%d\r\n",
        CTRL_MSG_SIZE(RX_NW_BANDWIDTH_FI_RX_IND_MSG_S),
        get_local_node_infos()->ctrlDataTxByte);
    schedule_fi_control_sf();

    return TRUE;
 }
/**
  ****************************************************************************************
  * @brief update band demand information in local node base structure
  *        
  * @param[in] u8 dstNodeId: the destination Node id of point to point link
  *
  * @return void
  * 
  * @note   
  *         
  ****************************************************************************************
  */
void update_bandDemand_localNodeBase(u8 dstNodeId) 
{
    localNodeInfos_t *         pLocalNodeInfo;
    bandDemandInfos_t*         pBandDemandInfos;
    bandInfosOfLink_t        * pBandInfosOfLink;

    //get band demand of link whoes destination id is dstNodeId from local node base
    pLocalNodeInfo   = get_local_node_infos();
    pBandDemandInfos = &pLocalNodeInfo->dataSfDemand[dstNodeId-1];

    //update band demand information
    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId-1]; 
    pBandDemandInfos->grantedDataSfNum = pBandInfosOfLink->grantedResourceUnitNum;
    pBandDemandInfos->waitingForGrantDataSfNum = pBandInfosOfLink->waitingForGrantResourceUnitNum;

}


/**
  ****************************************************************************************
  * @brief initialize resource allocation table
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note  called immediately after current FI has send
  *         
  ****************************************************************************************
  */
void init_resourceAllocateTable()
{
    int i;
    int linkId;
    u32 ptpLinkValidMap;
    u8  myNodeId;
    //u8  grantedNum;
    //u8  preGrantedNum;
    resourceAllocateStatus_t* pResourceAllocateStatus;
    bandInfosOfLink_t*        pBandInfosOfLink;       
    ptpLinkValidMap = bandInfosOfLocalNode.ptpLinkValidMap;
    myNodeId        = get_own_node_id();
    memset(resourceLinkReports,0,sizeof(resourceLinkReports));
    //grantedNum      = 0;
    //preGrantedNum   = 0;
    
    //each resource is processed one bye one
    for(i = 0; i < resourceUnitNum; i++){

        //step 1: get one resource
        pResourceAllocateStatus = &resourceAllocateTable[i];

        //step 2: clear resoruce parameters 
        pResourceAllocateStatus->busy = 0;
        pResourceAllocateStatus->newFlag = 0;
        pResourceAllocateStatus->nodeId = 0;
        pResourceAllocateStatus->ptpNodeMap = 0;
        pResourceAllocateStatus->reportFiNodeMap = 0;
        pResourceAllocateStatus->nodeIdFromDstFi = 0;
        pResourceAllocateStatus->twoHopNodeMap = 0;

        //step 3: judge whether it has granted or pre-granted to local node,if it is,update resourceAllocateTable
        for(linkId = 0; linkId < MAX_NODE_NUM; linkId++){  //process each ptpLink
            //judge ptpLink is exist
            if((ptpLinkValidMap & (1UL << linkId)) > 0){

                pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[linkId];
                //judge whether it is a granted resource
                if((pBandInfosOfLink->resourceOfUsedMap & (1ULL << i)) > 0){
                    //it's a granted resource,update resourceAllocateTable
                    pResourceAllocateStatus->busy = 2;
                    pResourceAllocateStatus->newFlag = 1;
                    pResourceAllocateStatus->nodeId = myNodeId;
                    pResourceAllocateStatus->nodeIdFromDstFi = 0;
                    pResourceAllocateStatus->reportFiNodeMap |= (1UL << (myNodeId-1));
                    //grantedNum += 1;
                }else if((pBandInfosOfLink->resourceOfWaitUsedMap & (1ULL << i)) > 0){
                    //it's a pre-granted resource,update resourceAllocateTable
                    pResourceAllocateStatus->busy = 1;
                    pResourceAllocateStatus->newFlag = 1;
                    pResourceAllocateStatus->nodeId = myNodeId;
                    pResourceAllocateStatus->nodeIdFromDstFi = 0;
                    pResourceAllocateStatus->reportFiNodeMap |= (1UL << (myNodeId-1));
                    //preGrantedNum += 1;
                }

            }

        }
    }

}

/**
  ****************************************************************************************
  * @brief update resource allocation table of neighbor nodes which are in tow hop
  *        
  * @param[in] void *pMsg:  pointer of trigger message
  * @param[in] u8   condition:  trigger condition
  *                 condition = 0: trigger resource allocation updation when receive FI form neighbor node
  *                 condition = 1: trigger resource allocation updation when next FI sending moment is arriving
  *
  * @return void
  * 
  * @note   
  ****************************************************************************************
  */
void update_resourceAllocateTable(void *pMsg, u8 condition)
{
    switch(condition){
    case 0:
        update_resourceAllocateTable_rcvFI((frameResourceInfos_t *)pMsg);
        break;
    case 1:
        update_resourceAllocateTable_befSendFI();
        break;
    default:
        break;
    }
}

/**
  ****************************************************************************************
  * @brief update resource allocation table when receive frame information from neighbor node,
  *        
  * @param[in] frameResourceInfo_t *pMsg:  pointer of FI from neighbor node
  *
  * @return void
  * 
  * @note   subfuncion called by update_resourceAllocateTable
  ****************************************************************************************
  */
void update_resourceAllocateTable_rcvFI(frameResourceInfos_t *pMsg)
{
    u8  nodeIdOfFI;
    u8  preLinkId;
    u8  linkId;
    BOOL isSuccess;
    BOOL isPreSuccess;
    u8  myNodeId = get_own_node_id();

    int i;
    u8  resourceNum;
    resourceUnitStatus_t* pResourceUnitStatus;
    resourceAllocateStatus_t* pResourceAllocateStatus;

    nodeIdOfFI  = pMsg->nodeIdOfFI;
    resourceNum = pMsg->resourceNum;

    if((nodeIdOfFI == 0) || (nodeIdOfFI > MAX_NODE_NUM)){
        return;
    }
    if(resourceNum > MAX_RESOURCE_UNIT_NUM){
        resourceNum = MAX_RESOURCE_UNIT_NUM;
    }

    for(i = 0; i < resourceNum; i++){

        pResourceUnitStatus = &pMsg->resourceUnitStatus[i];
        if(pResourceUnitStatus->busy > 0){
            resourceLinkReports[nodeIdOfFI - 1][i] = *pResourceUnitStatus;
        }else{
            memset(&resourceLinkReports[nodeIdOfFI - 1][i],0,sizeof(resourceUnitStatus_t));
        }
        //only process allocated or pre-allocated resource units in FI
        if(pResourceUnitStatus->busy == 2){   // allocated resource in FI
           
            //get resource status from  resourceAllocateTable
            pResourceAllocateStatus = &resourceAllocateTable[i];

            //update the status of resource in resourceAllocateTable
            pResourceAllocateStatus->busy = 2;
            pResourceAllocateStatus->newFlag = 1;  

            isSuccess    = isAllocatedResource(i, &linkId);
            isPreSuccess = isPreAllocatedResource(i,&preLinkId);

            if(isSuccess || isPreSuccess){
                //for allocated or pre-allocated resource,if received FI indicate
                //the owner of this resource is not the local node, then update the
                //owner of this resource    
                if(pResourceUnitStatus->srcNodeId != myNodeId){
                    pResourceAllocateStatus->nodeId = pResourceUnitStatus->srcNodeId;
                }

                //for allocated or pre-allocated resource, if received FI is from the destination node
                // of this resource,then set the nodeIdFromDstFi of this resource equal to srcNodeId 
                //prameter of the corresponding resource in recevied FI
                if((isSuccess && (nodeIdOfFI == linkId)) || (isPreSuccess && (nodeIdOfFI == preLinkId))){
                    pResourceAllocateStatus->nodeIdFromDstFi = pResourceUnitStatus->srcNodeId;
                }

            }else{
                pResourceAllocateStatus->nodeId = pResourceUnitStatus->srcNodeId;
            }

            pResourceAllocateStatus->reportFiNodeMap |= (1UL << (nodeIdOfFI - 1));
            if(pResourceUnitStatus->ptpFlag == 1){
                pResourceAllocateStatus->ptpNodeMap |= (1UL << (nodeIdOfFI - 1));
            }

                        
        }else if(pResourceUnitStatus->busy == 1){ //pre-allocated resource in FI
            
            //get resource status from  resourceAllocateTable
            pResourceAllocateStatus = &resourceAllocateTable[i];

            //this resource in resourceAllocateTable has been occpied
            if((pResourceAllocateStatus->busy > 0) && (pResourceAllocateStatus->newFlag == 1)){
                
                //if busy == 1 && resource has been pre-allocated to local node && received FI indicate
                //the owner of this resource is not local node,then update the owner the resource in 
                //resourceAllocateTable
                isPreSuccess = isPreAllocatedResource(i,&preLinkId);
                if(pResourceAllocateStatus->busy == 1){
                    if(isPreSuccess && (pResourceUnitStatus->srcNodeId != myNodeId)){
                        pResourceAllocateStatus->nodeId = pResourceUnitStatus->srcNodeId;
                    }
                }

                pResourceAllocateStatus->reportFiNodeMap |= (1UL << (nodeIdOfFI - 1));

                if(pResourceUnitStatus->ptpFlag == 1){
                    pResourceAllocateStatus->ptpNodeMap |= (1UL << (nodeIdOfFI - 1));
                }

                //if resource has been pre-allocated to local node && received FI is from 
                //the destination node of this resource,then set the nodeIdFromDstFi of this 
                //resource equal to srcNodeId prameter of the corresponding resource in recevied FI
                if(isPreSuccess && (nodeIdOfFI == preLinkId)){
                    pResourceAllocateStatus->nodeIdFromDstFi = pResourceUnitStatus->srcNodeId;
                }

            }else if(pResourceAllocateStatus->newFlag == 0){  //this resource not occpied in resourceAllocateTable

                pResourceAllocateStatus->busy = 1;
                pResourceAllocateStatus->newFlag = 1;
                pResourceAllocateStatus->nodeId  = pResourceUnitStatus->srcNodeId;
                pResourceAllocateStatus->reportFiNodeMap |= (1UL << (nodeIdOfFI - 1));
                if(pResourceUnitStatus->ptpFlag == 1){
                    pResourceAllocateStatus->ptpNodeMap |= (1UL << (nodeIdOfFI - 1));
                }
            }
        }

    }

    /* update 2-hop occupancy bitmap from neighbor's reported 1-hop view.
     * Exclude the 1-hop sender and the local node to avoid self-conflict. */
    {
        u32 twoHopMap;
        for(i = 0; i < resourceNum; i++){
            pResourceAllocateStatus = &resourceAllocateTable[i];
            twoHopMap = pMsg->twoHopBitmap[i]
                      & ~(1UL << (nodeIdOfFI - 1))
                      & ~(1UL << (myNodeId - 1));
            if(twoHopMap != 0){
                pResourceAllocateStatus->twoHopNodeMap |= twoHopMap;
                pResourceAllocateStatus->newFlag = 1;
            }
        }
    }
}


/**
  ****************************************************************************************
  * @brief judge whether current resource has allocated to local node
  *        
  * @param[in] u8 resourceIdx: the resource index
  *
  * @return BOOL:  1:YES  0:NO
  *             
  * 
  * @note   
  ****************************************************************************************
  */
BOOL isAllocatedResource(u8 resourceIdx, u8 *pLinkId)
{
    int i;
    u32 ptpLinkValidMap;
    BOOL judgeResult;
    bandInfosOfLink_t* pBandInfosOfLink;
    judgeResult = FALSE;
    *pLinkId    = 0;
    ptpLinkValidMap = bandInfosOfLocalNode.ptpLinkValidMap;

    //search every ptp link and judge whether resource has allocated one of these links
    for(i = 0; i < MAX_NODE_NUM; i++){
        //ptp link is exist 
        if((ptpLinkValidMap & (1UL << i)) > 0){
            pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
            if((pBandInfosOfLink->resourceOfUsedMap & (1ULL << resourceIdx)) > 0){
                judgeResult = TRUE;
                *pLinkId     = i+1;
                break;
            }
        }
    }
    
    return judgeResult;
}

/**
  ****************************************************************************************
  * @brief judge whether current resource has pre-allocated to local node
  *        
  * @param[in] u8 resourceIdx: the resource index
  *
  * @return BOOL:  1:YES  0:NO
  *             
  * 
  * @note   
  ****************************************************************************************
  */
BOOL isPreAllocatedResource(u8 resourceIdx,u8 *pLinkId)
{
    int i;
    u32 ptpLinkValidMap;
    BOOL judgeResult;
    bandInfosOfLink_t* pBandInfosOfLink;
    judgeResult = FALSE;
    *pLinkId    = 0;
    ptpLinkValidMap = bandInfosOfLocalNode.ptpLinkValidMap;

    //search every ptp link and judge whether resource has pre-allocated one of these links
    for(i = 0; i < MAX_NODE_NUM; i++){
        //ptp link is exist 
        if((ptpLinkValidMap & (1UL << i)) > 0){
            pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
            if((pBandInfosOfLink->resourceOfWaitUsedMap & (1ULL << resourceIdx)) > 0){
                judgeResult = TRUE;
                *pLinkId     = i+1;
                break;
            }
        }
    }
    
    return judgeResult;
}

/**
  ****************************************************************************************
  * @brief update resource allocation table when next FI sending moment is arriving
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   subfuncion called by update_resourceAllocateTable
  ****************************************************************************************
  */

void update_resourceAllocateTable_befSendFI()
{
    int i;
    resourceAllocateStatus_t* pResourceAllocateStatus;

    for(i = 0; i < resourceUnitNum; i++){
        pResourceAllocateStatus =  &resourceAllocateTable[i];
        if(pResourceAllocateStatus->newFlag == 0){
            pResourceAllocateStatus->busy = 0;
            pResourceAllocateStatus->nodeId = 0;
            pResourceAllocateStatus->ptpNodeMap = 0;
            pResourceAllocateStatus->reportFiNodeMap = 0;
            pResourceAllocateStatus->nodeIdFromDstFi = 0;
            pResourceAllocateStatus->twoHopNodeMap = 0;
        }else{
            /* Require a subsequent FI refresh to keep this entry alive. */
            pResourceAllocateStatus->newFlag = 0;
        }

    }
}

/**
  ****************************************************************************************
  * @brief pre-allocate subframe in beacon region and control region
  *        
  * @param[in] u8  sf0Num              sf0 number in current frame configration.value range[1 2]
  * @param[in] u8  controlSubFrameNum  control subframe number in current frame configration,value range[0 6]
  * @param[in] u8  maxNodeNum          max node number supported in adhoc net
  * @return void
  * 
  * @note   
  ****************************************************************************************
  */
void init_tx_rx_sf_schdl(u8 sf0Num, u8 controlSubFrameNum,u8 maxNodeNum)
{
    u8 nodeNumAdj;
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 myNodeId = get_own_node_id();
    int i,j;
    u8 controlFrameIdx = 0;
    u8 curNodeId;
    //sf0Num must not be bigger than MAX_SF0_NUM
    //assert((sf0Num > 0) && (sf0Num <= MAX_SF0_NUM));
    if(sf0Num > MAX_SF0_NUM){
        plLog(ERR,"%s,%s:sf0Num(%d) > MAX_SF0_NUM(%d)",__FILE__,__FUNCTION__,(unsigned int)sf0Num,MAX_SF0_NUM); 
    }

    //controlSumFrameNum must not be bigger than MAX_CONTROLFRAME_NUM
    //assert((controlSubFrameNum >= 0) && (controlSubFrameNum <= MAX_CONTROLFRAME_NUM));
    if(controlSubFrameNum > MAX_CONTROLFRAME_NUM){
        plLog(ERR,"%s,%s:controlSubFrameNum(%d) > MAX_CONTROLFRAME_NUM(%d)",__FILE__,__FUNCTION__,controlSubFrameNum,MAX_CONTROLFRAME_NUM); 
    }

    //max node number must not be bigger than MAX_NODE_NUM
    //assert( (maxNodeNum <= MAX_NODE_NUM));
    if(maxNodeNum > MAX_NODE_NUM){
        plLog(ERR,"%s,%s:maxNodeNum(%d) > MAX_NODE_NUM(%d)",__FILE__,__FUNCTION__,(unsigned int)maxNodeNum,MAX_NODE_NUM); 
    }

    nodeNumAdj = (u8)((maxNodeNum + 3)/4) * 4;  // nodeNumAdj = round(maxNodeNum/4)*4;

    /* control-cell role marker (0 none, 1 FI, 2 ARQ feedback) */
    for(i = 0; i < 32; i++){
        for(j = 0; j < 10; j++){
            sfSchdlPtr[i][j].ctrlKind = 0;
        }
    }

    
    for(i = 0; i < 32; i++){
        for(j = 0; j < 10; j++){
            /*! pre-allocate beacon subframe,only the first maxNodeNum beacon will be occupied,others reserved*/
            if(j < sf0Num){
                if(i < maxNodeNum){ 
                    if(i == myNodeId - 1){   //my beacon,tx
                        sfSchdlPtr[i][j].action = ((j == 0)?SF_TX_BEACON_SF0:SF_TX_BEACON_SF1);
                        sfSchdlPtr[i][j].nodeId = 0xff;
                        if(sf0Num == 1){
                            sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        }else{
                            sfSchdlPtr[i][j].sfType = ((j == 0)?PHY_SF_TYPE_OF_FIRST:PHY_SF_TYPE_OF_LAST);
                        }
                        sfSchdlPtr[i][j].mcs = 6;
                    }else{                   //other node's beacon,rx
                        sfSchdlPtr[i][j].action = ((j == 0)?SF_DETECT_PSS:SF_RX_BEACON);
                        sfSchdlPtr[i][j].nodeId = (i+1);  // who tx
                        if(sf0Num == 1){
                            sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        }else{
                            sfSchdlPtr[i][j].sfType = ((j == 0)?PHY_SF_TYPE_OF_FIRST:PHY_SF_TYPE_OF_LAST);
                        }
                        sfSchdlPtr[i][j].mcs = 6;
                    }   
                }else{
                        sfSchdlPtr[i][j].action = SF_NO_ACTION;
                        sfSchdlPtr[i][j].nodeId = 0;  // who tx
                        if(sf0Num == 1){
                            sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        }else{
                            sfSchdlPtr[i][j].sfType = ((j == 0)?PHY_SF_TYPE_OF_FIRST:PHY_SF_TYPE_OF_LAST);
                        }
                        sfSchdlPtr[i][j].mcs = 6;
                }
            }

            /*! pre-allocate control subframe*/
            if(j >= sf0Num && j < sf0Num + controlSubFrameNum){
                curNodeId = (controlFrameIdx + nodeNumAdj/2) % nodeNumAdj + 1;
                controlFrameIdx = controlFrameIdx + 1;
                if(curNodeId <= maxNodeNum){
                    if(curNodeId == myNodeId){   //my control subframe,tx
                        sfSchdlPtr[i][j].action = SF_TX_DATA; //not specially define action type for control frame
                                                              //now use (action==SF_TX_DATA && nodeId = 0xff) indicate control frame tx
                        sfSchdlPtr[i][j].nodeId = 0xff;
                        sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[i][j].mcs = 6;
                    }else{                   //other node's control subframe,tx
                        sfSchdlPtr[i][j].action = SF_RX_DATA; 
                        sfSchdlPtr[i][j].nodeId = curNodeId;
                        sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[i][j].mcs = 6;
                    }
                }else if((maxNodeNum == 2) && (controlSubFrameNum == 1) &&
                         (sf0Num == NW_MESH_SF0_NUM)){
                    /* With maxNode=2 two of the four SF1 slots per 4 frames are
                     * unused.  Assign them to the would-be node (curNodeId-
                     * maxNodeNum) as extra ARQ-only opportunities.  Peer marks
                     * them as RX so it monitors the ARQ feedback. */
                    u8 owner = (u8)(curNodeId - maxNodeNum);
                    if(owner == myNodeId){
                        sfSchdlPtr[i][j].action = SF_TX_DATA;
                        sfSchdlPtr[i][j].nodeId = 0xff;
                        sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[i][j].mcs = 6;
                        sfSchdlPtr[i][j].ctrlKind = 3;
                    }else{
                        sfSchdlPtr[i][j].action = SF_RX_DATA;
                        sfSchdlPtr[i][j].nodeId = owner;
                        sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[i][j].mcs = 6;
                        sfSchdlPtr[i][j].ctrlKind = 0;
                    }
                }else{                       //reserved
                        sfSchdlPtr[i][j].action = SF_NO_ACTION; 
                        sfSchdlPtr[i][j].nodeId = 0;
                        sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[i][j].mcs = 6;
                }
            } 

            /*! subframe in data region keep free status*/ 
            if(j >= sf0Num + controlSubFrameNum){
                sfSchdlPtr[i][j].action = SF_NO_ACTION; 
                sfSchdlPtr[i][j].nodeId = 0;
                sfSchdlPtr[i][j].sfType = PHY_SF_TYPE_OF_SINGLE;
                sfSchdlPtr[i][j].mcs = 6;
            }
        }
    }
	plLog(INF, "schdl(resoure_grant): rf.sf:0.1,action:%d,sfType:%d \r\n", sfSchdlPtr[0][1].action,sfSchdlPtr[0][1].sfType);
}

/**
  ****************************************************************************************
  * @brief update subframe schedule in data region based on updated resourceAllocateTable
  *        
  * @param[in] void 
  * 
  * @return void
  * 
  * @note   
  ****************************************************************************************
  */
/* SF structure for one resource unit: a 1-SF RU must use SINGLE.
 * FIRST/LAST/MIDDLE only describe the subframes of a multi-SF RU. */
static u8 rg_ru_sf_type(u8 numOfSubFrame, u8 subFrameIdx)
{
    if(numOfSubFrame == 1U)
    {
        return PHY_SF_TYPE_OF_SINGLE;
    }
    if(subFrameIdx == 0U)
    {
        return PHY_SF_TYPE_OF_FIRST;
    }
    if(subFrameIdx == (u8)(numOfSubFrame - 1U))
    {
        return PHY_SF_TYPE_OF_LAST;
    }
    return PHY_SF_TYPE_OF_MIDDLE;
}

#if (NUMBER_SUBFRAME_PER_RESOURCEUNIT == 1)
/* A 1-SF RU still carries an independent per-SF TB, but FIRST/MIDDLE/LAST
 * describe the physical AGC/guard-period structure, not the TB grouping.
 * Contiguous 1-SF RUs granted to the same link and in the same direction are
 * one physical run: the first SF needs AGC (FIRST), the middle SFs need no
 * GP/AGC (MIDDLE), and the last SF carries the trailing GPs (LAST).  Grouping
 * happens after the complete data schedule has been built, so runs never
 * cross a beacon/control SF and an unallocated/different-link SF breaks the
 * run.  This restores the AGC/GP amortisation lost when every 1-SF RU was
 * forced to PHY_SF_TYPE_OF_SINGLE. */
static void rg_apply_data_run_sf_types(void)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    localNodeInfos_t *pLocal = get_local_node_infos();
    u8 dataStart = (u8)(NW_MESH_SF0_NUM + pLocal->ctrlSfConf + 1U);
    u8 rf;
    u8 s;
    u8 end;
    u8 action;
    u8 peer;

    if(dataStart >= 10U)
    {
        return;
    }

    for(rf = 0; rf < 32U; rf++)
    {
        s = dataStart;
        while(s < 10U)
        {
            sf_schdl_t *p = &sfSchdlPtr[rf][s];

            if(((p->action != SF_TX_DATA) && (p->action != SF_RX_DATA)) ||
               (p->nodeId == 0U) || (p->nodeId == 0xFFU))
            {
                s++;
                continue;
            }

            action = p->action;
            peer = p->nodeId;
            end = s;
            while((u8)(end + 1U) < 10U)
            {
                sf_schdl_t *q = &sfSchdlPtr[rf][(u8)(end + 1U)];
                if((q->action != action) || (q->nodeId != peer))
                {
                    break;
                }
                end++;
            }

            if(end == s)
            {
                p->sfType = PHY_SF_TYPE_OF_SINGLE;
            }
            else
            {
                u8 mid;
                sfSchdlPtr[rf][s].sfType = PHY_SF_TYPE_OF_FIRST;
                for(mid = (u8)(s + 1U); mid < end; mid++)
                {
                    sfSchdlPtr[rf][mid].sfType = PHY_SF_TYPE_OF_MIDDLE;
                }
                sfSchdlPtr[rf][end].sfType = PHY_SF_TYPE_OF_LAST;
            }
            s = (u8)(end + 1U);
        }
    }
}
#endif

void update_tx_rx_sf_schdl()
{
    u8 i;
    u8 busy;
    u8 numOfAllocatePeriod = 32/ALLOCATION_FRAME_PERIOD;
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    resourceUnitStatus_t *pResourceUnitStatus;
    resourceUnitPos_t    *pResourceUnitPos;

    u8 frameNum;
    u8 numOfSubFrame;    //number of subframe in this resource unit
    u8 firstSubFrame;    //first subframe number of this resource unit
    
    u8 periodIdx;
    u8 subFrameIdx;
    u8 curFrameNum;
    u8 curSubFrameNum;
    u8 srcNodeId;
    u8 dstNodeId;
    u8 myNodeId = get_own_node_id();
    for(i = 0; i < resourceUnitNum; i++){
        pResourceUnitStatus = &frameResourceInfos.resourceUnitStatus[i];
        pResourceUnitPos        = &resourceUnitMapTable.resourceUnitPos[i];
        busy = pResourceUnitStatus->busy;
        frameNum      = pResourceUnitPos->frameNum;
        numOfSubFrame = pResourceUnitPos->numOfSubFrame;
        firstSubFrame = pResourceUnitPos->firstSubFrame;

        srcNodeId     = pResourceUnitStatus->srcNodeId;
        dstNodeId     = pResourceUnitStatus->dstNodeId;

        switch(busy){
            case 0:    //resource unit is free
                for(periodIdx = 0; periodIdx < numOfAllocatePeriod; periodIdx++){
                    for(subFrameIdx = 0; subFrameIdx < numOfSubFrame; subFrameIdx++){
                        curFrameNum = frameNum + periodIdx*ALLOCATION_FRAME_PERIOD;
                        curSubFrameNum = firstSubFrame + subFrameIdx;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].action = SF_NO_ACTION; 
                        sfSchdlPtr[curFrameNum][curSubFrameNum].nodeId = 0;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].mcs    = 6;
                    }
                }
            break;
            case 1:    //resource unit is pre-allocated (not confirmed yet)
                /* The owner never transmits on a pre-allocated RU (the old
                   srcNodeId == myNodeId branch left it as NO_ACTION).
                   Scheduling RX_DATA here for dstNodeId == myNodeId made the
                   receiver open a window that the transmitter never fills,
                   wasting that RU every period.  UM has no ARQ to recover the
                   lost PDU, so wait until busy==2 (confirmed). */
                for(periodIdx = 0; periodIdx < numOfAllocatePeriod; periodIdx++){
                    for(subFrameIdx = 0; subFrameIdx < numOfSubFrame; subFrameIdx++){
                        curFrameNum = frameNum + periodIdx*ALLOCATION_FRAME_PERIOD;
                        curSubFrameNum = firstSubFrame + subFrameIdx;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].action = SF_NO_ACTION;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].nodeId = 0;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].mcs    = 6;
                    }
                }

            break;
            case 2:    //resource unit is occupied
                for(periodIdx = 0; periodIdx < numOfAllocatePeriod; periodIdx++){
                    for(subFrameIdx = 0; subFrameIdx < numOfSubFrame; subFrameIdx++){
                        curFrameNum = frameNum + periodIdx*ALLOCATION_FRAME_PERIOD;
                        curSubFrameNum = firstSubFrame + subFrameIdx;
                        if(srcNodeId == myNodeId){     //my resource, tx
                            sfSchdlPtr[curFrameNum][curSubFrameNum].action = SF_TX_DATA; 
                            sfSchdlPtr[curFrameNum][curSubFrameNum].nodeId = dstNodeId;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = rg_ru_sf_type(numOfSubFrame, subFrameIdx);
                            
                            //****************undertermined******************
                            sfSchdlPtr[curFrameNum][curSubFrameNum].mcs    = 6;

                        }else if(dstNodeId == myNodeId){
                            sfSchdlPtr[curFrameNum][curSubFrameNum].action = SF_RX_DATA;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].nodeId = srcNodeId;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = rg_ru_sf_type(numOfSubFrame, subFrameIdx);
                            sfSchdlPtr[curFrameNum][curSubFrameNum].mcs    = 6;
                        }else{
                            sfSchdlPtr[curFrameNum][curSubFrameNum].action = SF_NO_ACTION;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].nodeId = 0;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = PHY_SF_TYPE_OF_SINGLE;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].mcs    = 6;
                        }
                    }
                }
            break;
            default:
                for(periodIdx = 0; periodIdx < numOfAllocatePeriod; periodIdx++){
                    for(subFrameIdx = 0; subFrameIdx < numOfSubFrame; subFrameIdx++){
                        curFrameNum = frameNum + periodIdx*ALLOCATION_FRAME_PERIOD;
                        curSubFrameNum = firstSubFrame + subFrameIdx;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].action = SF_NO_ACTION; 
                        sfSchdlPtr[curFrameNum][curSubFrameNum].nodeId = 0;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = PHY_SF_TYPE_OF_SINGLE;
                        sfSchdlPtr[curFrameNum][curSubFrameNum].mcs    = 6;
                    }
                }
            break;
        }

    }

#if (NUMBER_SUBFRAME_PER_RESOURCEUNIT == 1)
    rg_apply_data_run_sf_types();
#endif
}

#ifdef DYNAMIC_SF_ALLOC

/**
  ****************************************************************************************
  * @brief Refresh valid PTP links from the current 1-hop neighbor map and fix dstNodeId.
  *        Mesh only allocates resources toward one-hop neighbors (next hops).
  *
  * @param[in] void
  *
  * @return void
  ****************************************************************************************
  */
void nw_resource_grant_update_link_infos(void)
{
    u8  myNodeId = get_own_node_id();
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8  i;

    bandInfosOfLocalNode.ptpLinkValidMap = oneHopMap & (~(1UL << (myNodeId - 1)));

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        bandInfosOfLocalNode.bandInfosOfLink[i].dstNodeId = i + 1;
    }
}

/**
  ****************************************************************************************
  * @brief Convert MAC byte demand into RU demand for every valid one-hop link.
  *
  * @param[in] void
  *
  * @return void
  ****************************************************************************************
  */
static void nw_resource_grant_update_demand(void)
{
    localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
    bandDemandInfos_t *pBandDemandInfos;
    u8  i;
    u8  mcs;
    u32 byteNumOf1Sf;
    u32 ruCnt;
    u8  need;
#if NW_RG_AM_UM_ADAPT
    u8  allocated;
    u8  fbMin;
    u8  curFix;
    u8  tight;
    u8  peerFbNeed;
#endif

#if NW_RG_AM_UM_ADAPT
    rg_peer_fb_reserve_active = 0;
    rg_peer_fb_exact_mask = 0;
#endif

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        if((bandInfosOfLocalNode.ptpLinkValidMap & (1UL << i)) == 0)
        {
            continue;
        }

        pBandDemandInfos = &pLocalNodeInfo->dataSfDemand[i];

        /* 1. ARQ feedback liveness.  The MAC reports pending feedback bytes in
              byte_request_t.arqByteNum; treating them as data demand used to
              turn 14 B of feedback into one whole RU.  Here they only gate the
              feedback opportunity, never the data RU count.
              "amActive" means "this node owes ARQ feedback", so it is driven by
              feedback bytes only.  The sender's window occupancy (amWinUsed)
              only tightens the cadence; it must not arm a feedback cell on the
              sender (which owns no ACK to send).
              The hold counter keeps the opportunity alive for a couple of
              periods so one lost report does not silently drop the cell. */
#if NW_RG_AM_UM_ADAPT
        tight = 0;
#endif
        if(pBandDemandInfos->tatalArqDemandByteNum > 0)
        {
            pBandDemandInfos->amActive  = 1;
            pBandDemandInfos->fbHoldCnt = NW_RG_FB_HOLD_PERIODS;
#if NW_RG_AM_UM_ADAPT
            if(pBandDemandInfos->tatalArqDemandByteNum >= NW_RG_FB_TIGHT_BYTES)
            {
                tight = 1;
            }
#endif
        }
        else if(pBandDemandInfos->fbHoldCnt > 0)
        {
            pBandDemandInfos->fbHoldCnt--;
        }
        if(pBandDemandInfos->fbHoldCnt == 0)
        {
            pBandDemandInfos->amActive = 0;
        }
#if NW_RG_AM_UM_ADAPT
        /* The sender's AM window also needs the tighter feedback cadence even
           though the sender itself has no ACK to send (amActive=0). */
        if(pBandDemandInfos->amWinUsed >= NW_RG_FB_TIGHT_WIN)
        {
            tight = 1;
        }
        peerFbNeed = 0;
        if((pBandDemandInfos->amWinUsed > 0) ||
           (pBandDemandInfos->has_retx_cnt > 0))
        {
            peerFbNeed = rg_feedback_extra_need(tight);
        }
        pBandDemandInfos->peerFbRuNeed = peerFbNeed;
        if(peerFbNeed > 0)
        {
            rg_peer_fb_reserve_active = 1;
            /* With two nodes and one SF1 control subframe per frame, the peer's
               20 ms control grid is the complement of this node's grid.  The
               extra 4 positions needed for a 10 ms grid are therefore exactly
               this node's own 4 grid positions.  Reserve those 4 RUs only;
               the generic stride mask below would additionally block the 4
               control-grid midpoints and waste 4 data RUs per period. */
            if((max_node_cnt == 2) && (get_local_node_infos()->ctrlSfConf == 0) &&
               (peerFbNeed == 4))
            {
                u64 ownCtrl = rg_ctrl_cell_mask();
                u8 ownCnt = 0;
                u8 b;

                for(b = 0; b < resourceUnitNum; b++)
                {
                    if(ownCtrl & (1ULL << b))
                    {
                        ownCnt++;
                    }
                }
                if(ownCnt == 4)
                {
                    rg_peer_fb_exact_mask = ownCtrl;
                }
            }
        }
#endif
        /* consumed once per allocation period; a fresh MAC report refreshes it */
        pBandDemandInfos->tatalArqDemandByteNum = 0;

        /* 2. data RU demand: AM new/retx + UM, ARQ feedback excluded */
        //mcs = 6;
        mcs = nw_rg_link_alloc_mcs((u8)(i + 1));
        byteNumOf1Sf = nw_sf_get_byte_num_of_1sf(mcs);
        if(byteNumOf1Sf == 0)
        {
            byteNumOf1Sf = 1;
        }
        ruCnt = (pBandDemandInfos->tatalDemandDataByteNum + byteNumOf1Sf - 1) / byteNumOf1Sf;
        need = (ruCnt > 255) ? 255 : (u8)ruCnt;

#if NW_RG_AM_UM_ADAPT
        /* 3. feedback grid: own control cells first; only the remaining
              max-gap hole is covered by extra (data-carrying) RUs. */
        fbMin = rg_update_fb_need((u8)(i + 1), tight, &curFix);
        pBandDemandInfos->fbRuNeed = fbMin;
        pBandDemandInfos->fbCurFix = curFix;
        if(pBandDemandInfos->amActive)
        {
            allocated = (u8)(bandInfosOfLocalNode.bandInfosOfLink[i].grantedResourceUnitNum +
                             bandInfosOfLocalNode.bandInfosOfLink[i].waitingForGrantResourceUnitNum);
            /* minimum total for the target cadence */
            if(need < fbMin)
            {
                need = fbMin;
            }
            /* if the current placement is still too sparse, add RUs instead of
               releasing down to the minimum; once repaired, curFix becomes 0
               and the normal demand hysteresis can release again. */
            if(curFix > 0)
            {
                u8 fixTotal = (u8)(allocated + curFix);
                if(need < fixTotal)
                {
                    need = fixTotal;
                }
            }
        }
#else
        pBandDemandInfos->fbRuNeed = 0;
        pBandDemandInfos->fbCurFix = 0;
        pBandDemandInfos->peerFbRuNeed = 0;
#endif
        pBandDemandInfos->totalDemandDataSfNum = need;

        plLog(INF,"resource_grant_demand-node %d: totalDataByteNum %lu, ruCnt %lu, dataRu %u, fbActive %u, fbRu %u, peerFb %u, totalRu %u, retxMax %u, amWin %u\r\n",
            i, pBandDemandInfos->tatalDemandDataByteNum, ruCnt, (u8)ruCnt,
            pBandDemandInfos->amActive, pBandDemandInfos->fbRuNeed,
            pBandDemandInfos->peerFbRuNeed, need,
            pBandDemandInfos->has_retx_cnt, pBandDemandInfos->amWinUsed);

        /* Protect AM/ARQ links from fast-lane surplus reclaim for a while.
         * A single feedback report means the link is carrying control-plane
         * value that data-RU utilization alone does not show. */
        if((pBandDemandInfos->amActive != 0) ||
           (pBandDemandInfos->fbHoldCnt != 0) ||
           (pBandDemandInfos->fbRuNeed != 0) ||
           (pBandDemandInfos->peerFbRuNeed != 0) ||
           (pBandDemandInfos->amWinUsed != 0) ||
           (pBandDemandInfos->has_retx_cnt != 0))
        {
            pBandDemandInfos->amGuardCnt = (u8)NW_RG_FAST_LANE_GUARD_PERIODS;
        }
        else if(pBandDemandInfos->amGuardCnt > 0)
        {
            pBandDemandInfos->amGuardCnt--;
        }

        if(pBandDemandInfos->tatalDemandDataByteNum > 0)
        {
            if(pBandDemandInfos->demandAge < 0xFFFFU)
            {
                pBandDemandInfos->demandAge++;
            }
        }
        else
        {
            pBandDemandInfos->demandAge = 0;
        }

    }
}

#if NW_RG_CENTRAL_SCHED
/* -------------------------------------------------------------------------
 * Central scheduling domain (one-hop master prototype)
 * ------------------------------------------------------------------------- */

static u8 rg_central_popcount64(u64 v)
{
    u8 n = 0;
    while(v != 0)
    {
        if(v & 1ULL)
        {
            n++;
        }
        v >>= 1;
    }
    return n;
}

/* Apply the grant computed/received in the previous period. */
static void rg_central_apply_pending(void)
{
    u8 myId = get_own_node_id();
    u8 d;
    u8 i;
    u32 oneHopMap;
    bandInfosOfLink_t *pLink;

    if(s_centralPendingValid)
    {
        if(s_centralPendingHold > 0)
        {
            s_centralPendingHold--;
        }
        if(s_centralPendingHold == 0)
        {
            memcpy(s_centralApplied, s_centralPending, sizeof(s_centralApplied));
            s_centralAppliedEpoch = s_centralPendingEpoch;
            s_centralAppliedValid = 1;
            s_centralPendingValid = 0;
            s_centralCooldown = 1;
        }
    }
    else if(s_centralCooldown > 0)
    {
        s_centralCooldown--;
    }

    if((myId == 0) || (myId > NW_RG_CENTRAL_MAX_NODES))
    {
        return;
    }

    oneHopMap = get_neighbour_list()->nListFor1HopMap;
    bandInfosOfLocalNode.ptpLinkValidMap = oneHopMap & (~(1UL << (myId - 1)));
    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        pLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
        pLink->dstNodeId = (u8)(i + 1);
        pLink->resourceOfUsedMap = 0;
        pLink->resourceOfWaitUsedMap = 0;
        pLink->grantedResourceUnitNum = 0;
        pLink->waitingForGrantResourceUnitNum = 0;
    }

    for(d = 0; d < NW_RG_CENTRAL_MAX_NODES; d++)
    {
        u64 mask;
        if(d == (u8)(myId - 1))
        {
            continue;
        }
        mask = s_centralApplied[myId - 1][d];
        pLink = &bandInfosOfLocalNode.bandInfosOfLink[d];
        pLink->dstNodeId = (u8)(d + 1);
        pLink->resourceOfUsedMap = mask;
        pLink->grantedResourceUnitNum = rg_central_popcount64(mask);
        if(mask != 0)
        {
            bandInfosOfLocalNode.ptpLinkValidMap |= (1UL << d);
        }
    }

    init_frameInformation();
    /* Central plans must also populate the legacy resourceUnitStatus table
     * that update_tx_rx_sf_schdl() consumes.  Otherwise only our own TX rows
     * survive init_frameInformation(), and a receiver never opens RX windows
     * for the master's centrally granted RUs. */
    {
        u8 tx;
        for(tx = 0; tx < NW_RG_CENTRAL_MAX_NODES; tx++)
        {
            u8 dst;
            for(dst = 0; dst < NW_RG_CENTRAL_MAX_NODES; dst++)
            {
                u64 ruMask = s_centralApplied[tx][dst];
                u8 ru;
                if((tx == dst) || (ruMask == 0))
                {
                    continue;
                }
                for(ru = 0; (ru < resourceUnitNum) && (ru < MAX_RESOURCE_UNIT_NUM); ru++)
                {
                    if((ruMask & (1ULL << ru)) != 0)
                    {
                        frameResourceInfos.resourceUnitStatus[ru].busy = 2;
                        frameResourceInfos.resourceUnitStatus[ru].ptpFlag = 0;
                        frameResourceInfos.resourceUnitStatus[ru].srcNodeId = (u8)(tx + 1U);
                        frameResourceInfos.resourceUnitStatus[ru].dstNodeId = (u8)(dst + 1U);
                    }
                }
            }
        }
    }
    /* Spatial reuse can place several links on one RU.  The legacy
     * resourceUnitStatus table has only one owner and the loop above lets a
     * later remote link overwrite an earlier local TX/RX row.  Restore the
     * local node's action for every shared RU so update_tx_rx_sf_schdl() still
     * programs this node's own mask. */
    {
        u8 ru;
        for(ru = 0; (ru < resourceUnitNum) && (ru < MAX_RESOURCE_UNIT_NUM); ru++)
        {
            u64 bit = (1ULL << ru);
            u8 txDst = 0;
            u8 rxSrc = 0;

            for(d = 0; d < NW_RG_CENTRAL_MAX_NODES; d++)
            {
                if(((u8)(d + 1U) != myId) &&
                   ((s_centralApplied[myId - 1][d] & bit) != 0))
                {
                    txDst = (u8)(d + 1U);
                    break;
                }
            }
            if(txDst == 0)
            {
                for(d = 0; d < NW_RG_CENTRAL_MAX_NODES; d++)
                {
                    if(((u8)(d + 1U) != myId) &&
                       ((s_centralApplied[d][myId - 1] & bit) != 0))
                    {
                        rxSrc = (u8)(d + 1U);
                        break;
                    }
                }
            }
            if(txDst != 0)
            {
                frameResourceInfos.resourceUnitStatus[ru].busy = 2;
                frameResourceInfos.resourceUnitStatus[ru].ptpFlag = 0;
                frameResourceInfos.resourceUnitStatus[ru].srcNodeId = myId;
                frameResourceInfos.resourceUnitStatus[ru].dstNodeId = txDst;
            }
            else if(rxSrc != 0)
            {
                frameResourceInfos.resourceUnitStatus[ru].busy = 2;
                frameResourceInfos.resourceUnitStatus[ru].ptpFlag = 0;
                frameResourceInfos.resourceUnitStatus[ru].srcNodeId = rxSrc;
                frameResourceInfos.resourceUnitStatus[ru].dstNodeId = myId;
            }
        }
    }
    for(d = 0; d < MAX_NODE_NUM; d++)
    {
        update_bandDemand_localNodeBase((u8)(d + 1));
    }
    plLog(INF, "FIDBG central apply: node=%u epoch=%u valid=%u maps=%llx/%llx/%llx\r\n",
        (unsigned int)myId, (unsigned int)s_centralAppliedEpoch,
        (unsigned int)s_centralAppliedValid,
        (unsigned long long)s_centralApplied[myId - 1][0],
        (unsigned long long)s_centralApplied[myId - 1][1],
        (unsigned long long)s_centralApplied[myId - 1][2]);
    if(s_centralAppliedValid &&
       (s_centralLoggedEpoch != s_centralAppliedEpoch))
    {
        for(d = 0; d < NW_RG_CENTRAL_MAX_NODES; d++)
        {
            if(s_centralApplied[myId - 1][d] != 0)
            {
                plLog(INF, "FIDBG central own link: node=%u dst=%u epoch=%u mask=0x%llx\r\n",
                    (unsigned int)myId, (unsigned int)(d + 1U),
                    (unsigned int)s_centralAppliedEpoch,
                    (unsigned long long)s_centralApplied[myId - 1][d]);
            }
        }
        s_centralLoggedEpoch = s_centralAppliedEpoch;
    }
}

static BOOL rg_central_neighbor_fresh(u8 nodeId)
{
    u8 idx;

    if((nodeId < 1U) || (nodeId > NW_RG_CENTRAL_MAX_NODES))
    {
        return FALSE;
    }
    idx = (u8)(nodeId - 1U);
    return (BOOL)(s_neighborFiSeen[idx] &&
        ((u16)(s_centralPeriodCounter - s_neighborLastFiPeriod[idx]) <=
         (u16)NW_RG_CENTRAL_NEIGHBOR_TIMEOUT_PERIODS));
}

static BOOL rg_central_links_conflict(u8 tx1, u8 dst1, u8 tx2, u8 dst2)
{
    if((tx1 == tx2) || (tx1 == dst2) || (dst1 == tx2) || (dst1 == dst2))
    {
        return TRUE;
    }
    /* The central scheduler uses interferenceRange == maxRange in the
     * simulation and the one-hop bitmap is the conservative interference
     * relation.  If the topology entry is unknown, isInterferenceNeighbor()
     * returns TRUE, which keeps the old disjoint behavior. */
    if(isInterferenceNeighbor(tx1, tx2) || isInterferenceNeighbor(tx1, dst2) ||
       isInterferenceNeighbor(dst1, tx2) || isInterferenceNeighbor(dst1, dst2))
    {
        return TRUE;
    }
    return FALSE;
}

/* Master computes the complete data-RU plan.  Links are grouped into a
 * conflict graph: non-interfering links share the same RU mask, while
 * interfering links use disjoint masks.  When every link conflicts the
 * allocation reduces to the original global-disjoint behavior. */
static void rg_central_compute_pending(void)
{
    u8 myId = get_own_node_id();
    localNodeInfos_t *pLocal = get_local_node_infos();
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 tx, dst;
    u8 active = 0;
    u8 dataLinkCount = 0;
    u8 linkCount = 0;
    u8 overflowLinks = 0;
    u8 need[NW_RG_CENTRAL_MAX_NODES * NW_RG_CENTRAL_MAX_NODES];
    u8 target[NW_RG_CENTRAL_MAX_NODES * NW_RG_CENTRAL_MAX_NODES];
    u8 linkTx[NW_RG_CENTRAL_MAX_NODES * NW_RG_CENTRAL_MAX_NODES];
    u8 linkDst[NW_RG_CENTRAL_MAX_NODES * NW_RG_CENTRAL_MAX_NODES];
    u8 linkFeedback[NW_RG_CENTRAL_MAX_NODES * NW_RG_CENTRAL_MAX_NODES];
    u8 nodeLoad[NW_RG_CENTRAL_MAX_NODES];
    u8 base;
    u8 extra;
    u8 used = 0;
    u8 remaining;
    u8 i;
    u8 k;
    u64 freeMask = 0;

    memset(s_centralPending, 0, sizeof(s_centralPending));

    if(myId != s_centralCoordinatorId)
    {
        s_centralPendingValid = 0;
        return;
    }

    /* After a takeover, keep issuing the last applied plan for a few epochs
     * until the children have had time to receive the new coordinator's
     * epoch.  Recomputing at once from an empty/stale demand snapshot would
     * give the new master a different schedule from children still running
     * the old plan (node3 TX into node2 action=0), which stalls AM ARQ. */
    if((s_centralTakeoverHold > 0) && (s_centralAppliedValid != 0))
    {
        BOOL descendantsFresh = TRUE;

        for(i = 0; (i < NW_RG_CENTRAL_MAX_NODES) && descendantsFresh; i++)
        {
            if((s_centralDescendantMap & (1UL << i)) != 0)
            {
                if(!rg_central_neighbor_fresh((u8)(i + 1U)))
                {
                    descendantsFresh = FALSE;
                }
            }
        }
        if(descendantsFresh)
        {
            s_centralTakeoverHold--;
        }
        if(s_centralTakeoverHold > 0)
        {
            active = 0;
            for(tx = 0; tx < NW_RG_CENTRAL_MAX_NODES; tx++)
            {
                for(dst = 0; dst < NW_RG_CENTRAL_MAX_NODES; dst++)
                {
                    if(s_centralApplied[tx][dst] != 0)
                    {
                        active++;
                    }
                }
            }
            memcpy(s_centralPending, s_centralApplied, sizeof(s_centralPending));
            s_centralPendingEpoch = ++s_centralEpochSeq;
            if(s_centralPendingEpoch == 0)
            {
                s_centralPendingEpoch = ++s_centralEpochSeq;
            }
            s_centralPendingValid = 1;
            s_centralPendingHold = 1;
            return;
        }
    }

    for(tx = 1; tx <= NW_RG_CENTRAL_MAX_NODES; tx++)
    {
        for(dst = 1; dst <= NW_RG_CENTRAL_MAX_NODES; dst++)
        {
            u16 demandBytes = 0;
            u8 demandRu = 0;
            BOOL activeLink = FALSE;
            BOOL feedbackOnlyLink = FALSE;

            if(tx == dst)
            {
                continue;
            }

            if(tx == myId)
            {
                bandDemandInfos_t *pDemand = &pLocal->dataSfDemand[dst - 1];
                nwNeighborDemandInfo_t *pPeer = &s_neighborDemandInfo[dst - 1];
                BOOL peerNeedsFb = FALSE;
                if((oneHopMap & (1UL << (dst - 1))) == 0)
                {
                    continue;
                }
                if(!rg_central_neighbor_fresh(dst))
                {
                    continue;
                }
                if(pPeer->valid &&
                   ((pPeer->reportMap & (1UL << (myId - 1))) != 0) &&
                   (pPeer->peerFb[myId - 1] > 0))
                {
                    peerNeedsFb = TRUE;
                }
                demandBytes = pDemand->tatalDemandDataByteNum;
                /* totalDemandDataSfNum already includes the feedback floor
                 * computed by nw_resource_grant_update_demand().  Do not add
                 * fbRuNeed a second time.  If the peer is not actually an AM
                 * sender, ignore a leftover feedback floor so a UM-only test
                 * does not lose data RUs to unused ARQ feedback reservations. */
                demandRu = pDemand->totalDemandDataSfNum;
                if(!peerNeedsFb && (pDemand->fbRuNeed > 0) &&
                   (demandRu >= pDemand->fbRuNeed))
                {
                    demandRu = (u8)(demandRu - pDemand->fbRuNeed);
                }
                /* Feedback is carried by the MAC's AM ARQ path even though
                 * the generic data-RU utilization counter does not count it.
                 * Keep the feedback direction active when the peer needs
                 * feedback; removing it drops the AM window and throughput. */
                activeLink = (demandBytes >= NW_RG_FAIR_MIN_FLOW_BYTES) ||
                             ((demandRu != 0) && peerNeedsFb &&
                              (pDemand->fbRuNeed > 0));
                feedbackOnlyLink = (demandBytes < NW_RG_FAIR_MIN_FLOW_BYTES) &&
                                   (demandRu != 0) && peerNeedsFb &&
                                   (pDemand->fbRuNeed > 0);
            }
            else
            {
                nwNeighborDemandInfo_t *pInfo = &s_neighborDemandInfo[tx - 1];
                BOOL hasReport;
                BOOL hasFeedback;
                if(!pInfo->valid || !rg_central_neighbor_fresh(tx))
                {
                    continue;
                }
                if(((oneHopMap & (1UL << (dst - 1))) != 0) &&
                   !rg_central_neighbor_fresh(dst))
                {
                    continue;
                }
                hasReport = ((pInfo->reportMap & (1UL << (dst - 1))) != 0);
                hasFeedback = (pInfo->fbRu[dst - 1] > 0);
                if(!hasReport && !hasFeedback)
                {
                    continue;
                }
                demandBytes = hasReport ? pInfo->bytes[dst - 1] : 0;
                demandRu = hasReport ? pInfo->ru[dst - 1] : 0;
                if(hasFeedback && (pInfo->fbRu[dst - 1] > demandRu))
                {
                    demandRu = pInfo->fbRu[dst - 1];
                }
                /* Keep the receiver-driven feedback target.  Using the
                 * sender's peerFb to lower the cadence on a direct link
                 * oscillated between 10 ms and 20 ms and reduced 1->3 AM
                 * throughput; restore the stable 10 ms feedback cadence. */
                /* Feedback-only links are real AM links: the MAC uses the
                 * granted RUs for ARQ feedback even though data-RU counters
                 * report used=0.  Keep them active. */
                activeLink = (demandBytes >= NW_RG_FAIR_MIN_FLOW_BYTES) ||
                             hasFeedback;
                feedbackOnlyLink = (!hasReport) && hasFeedback;
            }

            if(!activeLink)
            {
                continue;
            }
            if(demandRu == 0)
            {
                demandRu = 1;
            }
            if(linkCount >= (u8)NW_RG_CENTRAL_MAX_LINKS)
            {
                overflowLinks++;
                continue;
            }
            need[linkCount] = demandRu;
            target[linkCount] = 0;
            linkTx[linkCount] = tx;
            linkDst[linkCount] = dst;
            linkFeedback[linkCount] = (u8)feedbackOnlyLink;
            if(!feedbackOnlyLink)
            {
                dataLinkCount++;
            }
            linkCount++;
            active++;
        }
    }

    /* Only reserve urgent data RUs after this master has actually generated
     * urgent/ICMP traffic.  The previous version allocated them whenever
     * active==0, which also ran during the idle startup phase of the UM/AM
     * throughput cases and perturbed their subsequent plans.  "dataLinkCount
     * == 0" still allows the allocation when only feedback-only links exist,
     * while normal data cases never enter this path. */
    if(dataLinkCount == 0)
    {
        const u8 urgentDataRu = 16;

        for(dst = 1; dst <= NW_RG_CENTRAL_MAX_NODES; dst++)
        {
            if((dst == myId) ||
               ((oneHopMap & (1UL << (dst - 1U))) == 0) ||
               (txMacUrgentActiveTo(dst) == 0))
            {
                continue;
            }

            for(k = 0; k < 2U; k++)
            {
                u8 uTx = (k == 0U) ? myId : dst;
                u8 uDst = (k == 0U) ? dst : myId;
                u8 found = 0;

                for(i = 0; i < linkCount; i++)
                {
                    if((linkTx[i] == uTx) && (linkDst[i] == uDst))
                    {
                        found = 1;
                        if(need[i] < urgentDataRu)
                        {
                            need[i] = urgentDataRu;
                        }
                        linkFeedback[i] = 0;
                        break;
                    }
                }
                if((found == 0) &&
                   (linkCount < (u8)NW_RG_CENTRAL_MAX_LINKS))
                {
                    need[linkCount] = urgentDataRu;
                    target[linkCount] = 0;
                    linkTx[linkCount] = uTx;
                    linkDst[linkCount] = uDst;
                    linkFeedback[linkCount] = 0;
                    linkCount++;
                    active++;
                }
            }
        }
    }

    if(linkCount != 0)
    {
        base = (u8)(resourceUnitNum / active);
        extra = (u8)(resourceUnitNum % active);
        if(base == 0)
        {
            base = 1;
            extra = 0;
        }
        memset(nodeLoad, 0, sizeof(nodeLoad));
        for(i = 0; i < linkCount; i++)
        {
            u8 take = (need[i] < base) ? need[i] : base;
            target[i] = take;
            used += take;
            nodeLoad[linkTx[i] - 1] = (u8)(nodeLoad[linkTx[i] - 1] + take);
            nodeLoad[linkDst[i] - 1] = (u8)(nodeLoad[linkDst[i] - 1] + take);
        }

        /* Distribute the equal-share remainder by node load instead of
         * giving it to the first links in tx/dst scan order.  The old
         * i < extra rule made node1-adjacent links permanently one RU
         * larger on chains (e.g. CASE7: nodes 1-4 got 5 RU while nodes
         * 5-8 got 4 RU).  Pick each extra RU for the link whose two
         * endpoints currently have the smallest maximum load; this keeps
         * both directions of an edge in the same plan and avoids node-ID
         * bias. */
        while(extra != 0)
        {
            u8 best = linkCount;
            u8 bestMax = 0xFF;
            u8 bestSum = 0xFF;
            u8 maxFair = (u8)(base + 1U);
            for(i = 0; i < linkCount; i++)
            {
                u8 txLoad;
                u8 dstLoad;
                u8 linkMax;
                u8 linkSum;
                if((target[i] >= need[i]) || (target[i] >= maxFair))
                {
                    continue;
                }
                txLoad = nodeLoad[linkTx[i] - 1];
                dstLoad = nodeLoad[linkDst[i] - 1];
                linkMax = (txLoad > dstLoad) ? txLoad : dstLoad;
                linkSum = (u8)(txLoad + dstLoad);
                if((linkMax < bestMax) ||
                   ((linkMax == bestMax) && (linkSum < bestSum)))
                {
                    best = i;
                    bestMax = linkMax;
                    bestSum = linkSum;
                }
            }
            if(best == linkCount)
            {
                break;
            }
            target[best] = (u8)(target[best] + 1U);
            nodeLoad[linkTx[best] - 1] =
                (u8)(nodeLoad[linkTx[best] - 1] + 1U);
            nodeLoad[linkDst[best] - 1] =
                (u8)(nodeLoad[linkDst[best] - 1] + 1U);
            used++;
            extra--;
        }

        /* Water-fill: redistribute capacity left by low-demand links. */
        remaining = (u8)(resourceUnitNum - used);
        while(remaining != 0)
        {
            u8 candidates = 0;
            u8 give;
            u8 progressed = 0;
            for(i = 0; i < linkCount; i++)
            {
                if(target[i] < need[i])
                {
                    candidates++;
                }
            }
            if(candidates == 0)
            {
                break;
            }
            give = (u8)(remaining / candidates);
            if(give == 0)
            {
                give = 1;
            }
            for(i = 0; i < linkCount; i++)
            {
                u8 room;
                u8 add;
                if(target[i] >= need[i])
                {
                    continue;
                }
                room = (u8)(need[i] - target[i]);
                add = (room < give) ? room : give;
                if(add > remaining)
                {
                    add = remaining;
                }
                target[i] += add;
                remaining -= add;
                progressed = 1;
                if(remaining == 0)
                {
                    break;
                }
            }
            if(!progressed)
            {
                break;
            }
        }

        {
            u8 linkColor[NW_RG_CENTRAL_MAX_LINKS];
            u8 colorNeed[NW_RG_CENTRAL_MAX_LINKS];
            u8 colorTarget[NW_RG_CENTRAL_MAX_LINKS];
            u8 colorHasFeedback[NW_RG_CENTRAL_MAX_LINKS];
            u64 colorMask[NW_RG_CENTRAL_MAX_LINKS];
            u8 colorCount = 0;
            u8 c;
            u8 pass;
            u8 feedbackIndex = 0;
            u8 fbStride = (u8)(((u16)NW_RG_FB_TARGET_MS *
                                resourceUnitNum) / 80U);

            memset(linkColor, 0, sizeof(linkColor));
            memset(colorNeed, 0, sizeof(colorNeed));
            memset(colorTarget, 0, sizeof(colorTarget));
            memset(colorHasFeedback, 0, sizeof(colorHasFeedback));
            memset(colorMask, 0, sizeof(colorMask));
            if(fbStride < 2U)
            {
                fbStride = 2U;
            }

            /* Greedy coloring of the link conflict graph. */
            for(i = 0; i < linkCount; i++)
            {
                u8 chosen = 0;
                BOOL assigned = FALSE;

                for(c = 0; c < colorCount; c++)
                {
                    BOOL conflict = FALSE;
                    for(k = 0; k < i; k++)
                    {
                        if((linkColor[k] == c) &&
                           rg_central_links_conflict(linkTx[k], linkDst[k],
                                                      linkTx[i], linkDst[i]))
                        {
                            conflict = TRUE;
                            break;
                        }
                    }
                    if(!conflict)
                    {
                        chosen = c;
                        assigned = TRUE;
                        break;
                    }
                }
                if(!assigned)
                {
                    chosen = colorCount;
                    if(colorCount < (u8)NW_RG_CENTRAL_MAX_LINKS)
                    {
                        colorCount++;
                    }
                }
                linkColor[i] = chosen;
            }

            if((colorCount != 0) && (colorCount < linkCount))
            {
                u8 colorUsed = 0;
                u8 colorRemaining;

                for(i = 0; i < linkCount; i++)
                {
                    u8 c = linkColor[i];
                    if(need[i] > colorNeed[c])
                    {
                        colorNeed[c] = need[i];
                    }
                    if(linkFeedback[i] != 0)
                    {
                        colorHasFeedback[c] = 1;
                    }
                }

                /* Allocate the 64-RU pool once per color.  Links inside one
                 * color reuse the same mask; different colors stay disjoint. */
                {
                    u8 colorBase = (u8)(resourceUnitNum / colorCount);
                    if(colorBase == 0)
                    {
                        colorBase = 1;
                    }
                    for(c = 0; c < colorCount; c++)
                    {
                        u8 take = (colorNeed[c] < colorBase) ?
                                  colorNeed[c] : colorBase;
                        colorTarget[c] = take;
                        colorUsed = (u8)(colorUsed + take);
                    }
                    colorRemaining = (u8)(resourceUnitNum - colorUsed);
                    while(colorRemaining != 0)
                    {
                        u8 candidates = 0;
                        u8 give;
                        u8 progressed = 0;

                        for(c = 0; c < colorCount; c++)
                        {
                            if(colorTarget[c] < colorNeed[c])
                            {
                                candidates++;
                            }
                        }
                        if(candidates == 0)
                        {
                            break;
                        }
                        give = (u8)(colorRemaining / candidates);
                        if(give == 0)
                        {
                            give = 1;
                        }
                        for(c = 0; c < colorCount; c++)
                        {
                            u8 room;
                            u8 add;
                            if(colorTarget[c] >= colorNeed[c])
                            {
                                continue;
                            }
                            room = (u8)(colorNeed[c] - colorTarget[c]);
                            add = (room < give) ? room : give;
                            if(add > colorRemaining)
                            {
                                add = colorRemaining;
                            }
                            colorTarget[c] = (u8)(colorTarget[c] + add);
                            colorRemaining = (u8)(colorRemaining - add);
                            progressed = 1;
                            if(colorRemaining == 0)
                            {
                                break;
                            }
                        }
                        if(!progressed)
                        {
                            break;
                        }
                    }
                }

                for(i = 0; i < resourceUnitNum; i++)
                {
                    freeMask |= (1ULL << i);
                }

                for(pass = 0; pass < 2U; pass++)
                {
                    for(c = 0; c < colorCount; c++)
                    {
                        u8 start;
                        u8 stride;
                        u8 got = 0;
                        u8 rep = 0;
                        u64 mask = 0;
                        BOOL isFeedback = (colorHasFeedback[c] != 0);

                        if(((isFeedback) && (pass != 0)) ||
                           ((!isFeedback) && (pass == 0)))
                        {
                            continue;
                        }
                        if(colorTarget[c] == 0)
                        {
                            continue;
                        }
                        for(i = 0; i < linkCount; i++)
                        {
                            if(linkColor[i] == c)
                            {
                                rep = i;
                                break;
                            }
                        }
                        start = (u8)(((u16)linkTx[rep] * 17U +
                                      (u16)linkDst[rep] * 7U) %
                                     (u8)resourceUnitNum);
                        /* Data colors use a coprime stride so every color can
                         * consume its target even when target is even.  A
                         * stride such as 64/10=6 only reaches one parity class
                         * and can silently produce an all-zero mask for the
                         * last color. */
                        stride = 7;
                        if(isFeedback)
                        {
                            stride = fbStride;
                            if(colorTarget[c] >
                               (u8)(resourceUnitNum / fbStride))
                            {
                                stride = 7;
                            }
                            start = (u8)((start + (u16)feedbackIndex * 4U) %
                                         (u8)resourceUnitNum);
                            feedbackIndex++;
                        }
                        for(k = 0; (k < resourceUnitNum) && (got < colorTarget[c]); k++)
                        {
                            u8 idx = (u8)(((u16)start + (u16)k * stride) %
                                          resourceUnitNum);
                            if((freeMask & (1ULL << idx)) != 0)
                            {
                                freeMask &= ~(1ULL << idx);
                                mask |= (1ULL << idx);
                                got++;
                            }
                        }
                        colorMask[c] = mask;
                    }
                }

                for(i = 0; i < linkCount; i++)
                {
                    u8 c = linkColor[i];
                    target[i] = colorTarget[c];
                    s_centralPending[linkTx[i] - 1][linkDst[i] - 1] =
                        colorMask[c];
                    plLog(INF, "FIDBG central link: tx=%u dst=%u need=%u target=%u fb=%u mask=0x%llx\r\n",
                        (unsigned int)linkTx[i], (unsigned int)linkDst[i],
                        (unsigned int)need[i], (unsigned int)target[i],
                        (unsigned int)(linkFeedback[i] != 0),
                        (unsigned long long)colorMask[c]);
                }
            }
            else
            {
                for(i = 0; i < resourceUnitNum; i++)
                {
                    freeMask |= (1ULL << i);
                }

                for(pass = 0; pass < 2U; pass++)
                {
                    for(i = 0; i < linkCount; i++)
                    {
                        u8 start;
                        u8 stride = 7;
                        u8 got = 0;
                        u8 kk;
                        u64 mask = 0;
                        BOOL isFeedback = (linkFeedback[i] != 0);

                        if(((isFeedback) && (pass != 0)) ||
                           ((!isFeedback) && (pass == 0)))
                        {
                            continue;
                        }
                        if(target[i] == 0)
                        {
                            continue;
                        }
                        start = (u8)(((u16)linkTx[i] * 17U +
                                      (u16)linkDst[i] * 7U) %
                                     (u8)resourceUnitNum);
                        if(isFeedback)
                        {
                            stride = fbStride;
                            if(target[i] > (u8)(resourceUnitNum / fbStride))
                            {
                                stride = 7;
                            }
                            start = (u8)((start + (u16)feedbackIndex * 4U) %
                                         (u8)resourceUnitNum);
                            feedbackIndex++;
                        }
                        for(kk = 0; (kk < resourceUnitNum) && (got < target[i]); kk++)
                        {
                            u8 idx = (u8)(((u16)start + (u16)kk * stride) %
                                          resourceUnitNum);
                            if((freeMask & (1ULL << idx)) != 0)
                            {
                                freeMask &= ~(1ULL << idx);
                                mask |= (1ULL << idx);
                                got++;
                            }
                        }
                        s_centralPending[linkTx[i] - 1][linkDst[i] - 1] = mask;
                        plLog(INF, "FIDBG central link: tx=%u dst=%u need=%u target=%u fb=%u mask=0x%llx\r\n",
                            (unsigned int)linkTx[i], (unsigned int)linkDst[i],
                            (unsigned int)need[i], (unsigned int)target[i],
                            (unsigned int)isFeedback,
                            (unsigned long long)mask);
                    }
                }
            }
        }
    }

    s_centralPendingEpoch = ++s_centralEpochSeq;
    if(s_centralPendingEpoch == 0)
    {
        s_centralPendingEpoch = ++s_centralEpochSeq;
    }
    s_centralPendingValid = 1;
    s_centralPendingHold = rg_central_tree_max_depth();
    if(s_centralPendingHold == 0)
    {
        s_centralPendingHold = 1;
    }
    plLog(INF, "FIDBG central plan: master=%u epoch=%u active=%u overflow=%u hold=%u\r\n",
        (unsigned int)myId, (unsigned int)s_centralPendingEpoch,
        (unsigned int)active, (unsigned int)overflowLinks,
        (unsigned int)s_centralPendingHold);
}

static void rg_central_rx_grant(const frameResourceInfos_t* pMsg)
{
    u8 myId = get_own_node_id();
    u8 incomingMaster;

    if((myId == 0) || (pMsg == NULL) || (pMsg->centralMode == 0) ||
       (pMsg->centralMaster == 0) ||
       (pMsg->centralMaster > NW_RG_CENTRAL_MAX_NODES) ||
       (pMsg->centralGrantValid == 0))
    {
        return;
    }
    incomingMaster = pMsg->centralMaster;
    if(myId == incomingMaster)
    {
        return;
    }
    if(pMsg->centralRelay)
    {
        u8 expectedParent = rg_central_parent_node();
        if((expectedParent != 0) &&
           (pMsg->nodeIdOfFI != expectedParent))
        {
            return;
        }
    }
    /* Coordinators are superseded only by a higher node id.  This makes the
     * fixed backup (node2) take over from node1 and prevents an old master's
     * late plan from stealing the domain back. */
    if(incomingMaster != s_centralCoordinatorId)
    {
        if(incomingMaster < s_centralCoordinatorId)
        {
            return;
        }
        s_centralCoordinatorId = incomingMaster;
        s_centralPendingValid = 0;
        s_centralCooldown = 0;
        if(s_centralAppliedValid)
        {
            s_centralEpochSeq = s_centralAppliedEpoch;
        }
        plLog(INF, "FIDBG central coordinator: node=%u from=%u\r\n",
            (unsigned int)myId, (unsigned int)incomingMaster);
    }

    if(s_centralPendingValid)
    {
        if(pMsg->centralEpoch == s_centralPendingEpoch)
        {
            if(pMsg->centralHold > s_centralPendingHold)
            {
                s_centralPendingHold = pMsg->centralHold;
            }
            return;
        }
        /* The master issues a new epoch only after the previous one has
         * activated (cooldown in the master), so a different epoch while one
         * is still pending is a duplicate/skewed relay.  Ignore it; the plan is
         * repeated every period. */
        return;
    }

    if(s_centralAppliedValid &&
       ((s16)(pMsg->centralEpoch - s_centralAppliedEpoch) <= 0))
    {
        return;
    }

    rg_central_unpack_grant(pMsg, s_centralPending);
    s_centralPendingEpoch = pMsg->centralEpoch;
    s_centralPendingValid = 1;
    s_centralPendingHold = pMsg->centralHold;
    plLog(INF, "FIDBG central grant rx: from=%u epoch=%u hold=%u relay=%u\r\n",
        (unsigned int)pMsg->nodeIdOfFI, (unsigned int)pMsg->centralEpoch,
        (unsigned int)pMsg->centralHold, (unsigned int)pMsg->centralRelay);
}
#endif

/**
  ****************************************************************************************
  * @brief One-shot initialization of the dynamic resource grant engine for Mesh.
  *        Replaces nw_sf_schdl_table_calc() / nw_tx_rx_sf_schdl() init path.
  *
  * @param[in] maxNodeNum   max node number supported in the mesh network.
  *
  * @return void
  ****************************************************************************************
  */
void nw_resource_grant_init(u8 maxNodeNum)
{
    localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
    u8 sf0Num = NW_MESH_SF0_NUM;                    /* SF0 is the beacon subframe; SF1 is the first control subframe */
    u8 controlSubFrameNum = pLocalNodeInfo->ctrlSfConf + 1;
    u8 gapNum = pLocalNodeInfo->gapType;
    u8 myNodeId = get_own_node_id();

    if(gapNum != 1 && gapNum != 2 && gapNum != 3)
    {
        gapNum = 1;
    }
    /* init_sfType_constant expects number of GP OFDM symbols: 1/2/6. */
    if(gapNum == 3)
    {
        gapNum = 6;
    }

    init_sfType_constant(gapNum);
    generate_resourceUnitMapTable(sf0Num, controlSubFrameNum);
    init_tx_rx_sf_schdl(sf0Num, controlSubFrameNum, maxNodeNum);

    plLog(INF, "FIDBG rg cfg: adapt=%d ctrlCells=%d targetMs=%d tightMs=%d tightBytes=%d tightWin=%d\r\n",
        (int)NW_RG_AM_UM_ADAPT, (int)NW_RG_FB_CTRL_CELLS, (int)NW_RG_FB_TARGET_MS,
        (int)NW_RG_FB_TIGHT_MS, (int)NW_RG_FB_TIGHT_BYTES, (int)NW_RG_FB_TIGHT_WIN);
    plLog(INF, "FIDBG sched mode: central=%d networkMax=%u centralMax=%u\r\n",
        (int)NW_RG_CENTRAL_SCHED, (unsigned int)NW_RG_NETWORK_MAX_NODES,
        (unsigned int)NW_RG_CENTRAL_MAX_NODES);
#if NW_RG_AM_UM_ADAPT
    plLog(INF, "FIDBG rg room: ctrlTb=%u fi=%u need=%u arqRoom=%u\r\n",
        (unsigned int)nw_sf_get_ctrl_tb_bytes(6),
        (unsigned int)sizeof(frameResourceInfos_t),
        (unsigned int)(sizeof(frameResourceInfos_t) + 16U + NW_RG_ARQ_FB_ALLOWANCE),
        (unsigned int)rg_ctrl_cell_has_arq_room(1));
#endif

    memset(&bandInfosOfLocalNode, 0, sizeof(bandInfosOfLocalNode));
    memset(&frameResourceInfos, 0, sizeof(frameResourceInfos));
    memset(&resourceAllocateTable, 0, sizeof(resourceAllocateTable));
    memset(resourceLinkReports,0,sizeof(resourceLinkReports));
#if NW_RG_CENTRAL_SCHED
    /* Slave nodes call nw_resource_grant_init() on every node-info update.
     * Do not wipe an already-applied central grant at that boundary: the next
     * periodic update still expects the same epoch's masks. */
    if((!s_centralAppliedValid) && (!s_centralPendingValid))
    {
        memset(s_centralApplied, 0, sizeof(s_centralApplied));
        memset(s_centralPending, 0, sizeof(s_centralPending));
        s_centralAppliedEpoch = 0;
        s_centralPendingEpoch = 0;
        s_centralEpochSeq = 0;
        s_centralPendingValid = 0;
        s_centralAppliedValid = 0;
        s_centralPendingHold = 0;
        s_centralCooldown = 0;
        s_centralTakeoverHold = 0;
        s_centralLoggedEpoch = 0;
        s_centralCoordinatorId = NW_RG_CENTRAL_MASTER_ID;
        s_centralMasterSeen = 0;
        s_centralMasterLastRxPeriod = 0;
        s_centralMasterRxActivity = 0;
        s_centralPeriodCounter = 0;
        s_centralDescendantMap = 0;
        memset(s_neighborParent, 0, sizeof(s_neighborParent));
        memset(s_neighborFiSeen, 0, sizeof(s_neighborFiSeen));
        memset(s_neighborLastFiPeriod, 0, sizeof(s_neighborLastFiPeriod));
    }
    plLog(INF, "FIDBG central cfg: enabled=%d master=%u backup=%u maxNodes=%u active=%u\r\n",
        (int)NW_RG_CENTRAL_SCHED, (unsigned int)s_centralCoordinatorId,
        (unsigned int)NW_RG_CENTRAL_BACKUP_ID,
        (unsigned int)NW_RG_CENTRAL_MAX_NODES, (unsigned int)rg_central_active());
#endif

    frameResourceInfos.resourceNum = resourceUnitNum;
    frameResourceInfos.nodeIdOfFI  = myNodeId;

#if NW_RG_CENTRAL_SCHED
    if(rg_central_active() && s_centralAppliedValid)
    {
        rg_central_apply_pending();
    }
#endif
    nw_resource_grant_update_link_infos();
    nw_resource_grant_update_demand();

    update_tx_rx_sf_schdl();
}

/**
  ****************************************************************************************
  * @brief Handle a received Frame Information message from a neighbor node.
  *
  * @param[in] msgBody   pointer to RX_NW_BANDWIDTH_FI_RX_IND_MSG_S.
  *
  * @return void
  ****************************************************************************************
  */
const nwNeighborDemandInfo_t* nw_resource_grant_get_neighbor_demand(u8 neighborNodeId)
{
    if((neighborNodeId < 1) || (neighborNodeId > MAX_NODE_NUM))
    {
        return NULL;
    }
    return &s_neighborDemandInfo[neighborNodeId - 1];
}

static void nw_rg_update_neighbor_demand(const frameResourceInfos_t* pMsg)
{
    nwNeighborDemandInfo_t* pInfo;
    u8 fromNodeId;
    u8 fromIdx;
    u8 i;
    u8 k;
#if NW_RG_CENTRAL_SCHED
    u8 slot;
    u8 src;
    u8 di;
    u8 end;
    u8 dst;
    u16 relaySeq;
    BOOL fromChild;
#endif
    u8 activeLinks = 0;
    u32 totalBytes = 0;
    u64 offerToMe = 0;
    u64 offerToOthers = 0;
    u16 offerSeq = 0;
    BOOL offerForMe = FALSE;

    if(pMsg == NULL)
    {
        return;
    }
    fromNodeId = pMsg->nodeIdOfFI;
    if((fromNodeId == 0) || (fromNodeId > MAX_NODE_NUM))
    {
        return;
    }
#if NW_RG_CENTRAL_SCHED
    if((pMsg->centralMode != 0) &&
       (fromNodeId == s_centralCoordinatorId) &&
       (pMsg->centralMaster == s_centralCoordinatorId))
    {
        if(!s_centralMasterSeen)
        {
            plLog(INF, "FIDBG central master seen: node=%u coordinator=%u\r\n",
                (unsigned int)get_own_node_id(),
                (unsigned int)s_centralCoordinatorId);
        }
        s_centralMasterSeen = 1;
        s_centralMasterLastRxPeriod = s_centralPeriodCounter;
    }
#endif

    pInfo = &s_neighborDemandInfo[fromNodeId - 1];
    fromIdx = (u8)(fromNodeId - 1);
#if NW_RG_CENTRAL_SCHED
    s_neighborFiSeen[fromIdx] = 1;
    s_neighborLastFiPeriod[fromIdx] = s_centralPeriodCounter;
    if(s_neighborParent[fromIdx] != pMsg->centralParent)
    {
        s_neighborParent[fromIdx] = pMsg->centralParent;
        rg_central_rebuild_descendants();
        plLog(INF, "FIDBG central parent: from=%u parent=%u\r\n",
            (unsigned int)fromNodeId, (unsigned int)pMsg->centralParent);
    }
    fromChild = (pMsg->centralParent == get_own_node_id());
    if(fromChild)
    {
        s_centralDescendantMap |= (1UL << fromIdx);
    }
#endif
    pInfo->valid = 1;
    pInfo->seq = pMsg->demandSeq;
    pInfo->reportMap = pMsg->demandReportMap;
    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        u8 fbInfo = (i < NW_RG_CENTRAL_MAX_NODES) ?
                    pMsg->demandFbInfo[i] : 0;
        pInfo->fbRu[i] = (u8)(fbInfo & 0x0FU);
        pInfo->peerFb[i] = (u8)((fbInfo >> 4) & 0x0FU);
        if(pMsg->demandReportMap & (1UL << i))
        {
            pInfo->bytes[i] = pMsg->demandBytes[i];
            pInfo->ru[i] = pMsg->demandRu[i];
            pInfo->age[i] = pMsg->demandAge[i];
            totalBytes += pInfo->bytes[i];
            activeLinks++;
        }
        else
        {
            pInfo->bytes[i] = 0;
            pInfo->ru[i] = 0;
            pInfo->age[i] = 0;
        }
    }

#if NW_RG_CENTRAL_SCHED
    /* Merge demand snapshots relayed by another node.  This is how a chain
     * master learns about nodes beyond its one-hop FI range. */
    if(fromChild)
    {
        slot = 0;
        while((slot < pMsg->relayDemandCount) &&
              (slot < NW_RG_CENTRAL_RELAY_ENTRY_MAX))
        {
            nwNeighborDemandInfo_t *pRelayInfo;
            u8 groupSrc;
            u8 groupEnd;

            rg_central_link_decode(pMsg->relayDemandLinkId[slot],
                                   &groupSrc, &dst);
            relaySeq = pMsg->relayDemandSeq[slot];
            groupEnd = (u8)(slot + 1U);
            while((groupEnd < pMsg->relayDemandCount) &&
                  (groupEnd < NW_RG_CENTRAL_RELAY_ENTRY_MAX))
            {
                u8 nextSrc;
                u8 nextDst;
                rg_central_link_decode(pMsg->relayDemandLinkId[groupEnd],
                                       &nextSrc, &nextDst);
                if(nextSrc != groupSrc)
                {
                    break;
                }
                groupEnd++;
            }

            if((groupSrc == 0) || (groupSrc > MAX_NODE_NUM) ||
               (groupSrc == fromNodeId) || (groupSrc == get_own_node_id()))
            {
                slot = groupEnd;
                continue;
            }
            s_centralDescendantMap |= (1UL << (groupSrc - 1));
            /* A relayed source is alive only while its parent keeps
             * forwarding it.  Refresh the same freshness stamp used by the
             * direct-FI path so relayed demand can expire too. */
            s_neighborFiSeen[groupSrc - 1U] = 1;
            s_neighborLastFiPeriod[groupSrc - 1U] = s_centralPeriodCounter;
            pRelayInfo = &s_neighborDemandInfo[groupSrc - 1];
            if(pRelayInfo->valid &&
               ((s16)(relaySeq - pRelayInfo->seq) <= 0))
            {
                slot = groupEnd;
                continue;
            }
            pRelayInfo->valid = 1;
            pRelayInfo->seq = relaySeq;
            pRelayInfo->reportMap = 0;
            for(di = 0; di < MAX_NODE_NUM; di++)
            {
                pRelayInfo->bytes[di] = 0;
                pRelayInfo->ru[di] = 0;
                pRelayInfo->peerFb[di] = 0;
                pRelayInfo->fbRu[di] = 0;
                pRelayInfo->age[di] = 0;
            }
            for(end = slot; end < groupEnd; end++)
            {
                rg_central_link_decode(pMsg->relayDemandLinkId[end],
                                       &src, &dst);
                if((src != groupSrc) || (dst == 0) ||
                   (dst > NW_RG_CENTRAL_MAX_NODES))
                {
                    continue;
                }
                if((pMsg->relayDemandBytes[end] != 0) ||
                   (pMsg->relayDemandRu[end] != 0))
                {
                    pRelayInfo->reportMap |= (1UL << (dst - 1U));
                }
                pRelayInfo->bytes[dst - 1U] = pMsg->relayDemandBytes[end];
                pRelayInfo->ru[dst - 1U] = pMsg->relayDemandRu[end];
                pRelayInfo->fbRu[dst - 1U] =
                    (u8)(pMsg->relayDemandFbInfo[end] & 0x0FU);
                pRelayInfo->peerFb[dst - 1U] =
                    (u8)((pMsg->relayDemandFbInfo[end] >> 4) & 0x0FU);
                pRelayInfo->age[dst - 1U] = pMsg->relayDemandAge[end];
            }
            plLog(INF, "FIDBG demand relay rx: from=%u src=%u seq=%u map=0x%x\r\n",
                (unsigned int)fromNodeId, (unsigned int)groupSrc,
                (unsigned int)pRelayInfo->seq,
                (unsigned int)pRelayInfo->reportMap);
            slot = groupEnd;
        }
    }
#endif

    for(k = 0; k < NW_RG_XFER_MAX_PEERS; k++)
    {
        if((pMsg->releaseOfferMask[k] != 0) &&
           (pMsg->releaseOfferTo[k] == get_own_node_id()))
        {
            offerToMe |= pMsg->releaseOfferMask[k];
            offerSeq = pMsg->releaseOfferSeq[k];
            offerForMe = TRUE;
        }
        else if(pMsg->releaseOfferMask[k] != 0)
        {
            offerToOthers |= pMsg->releaseOfferMask[k];
        }
    }
    s_remoteOfferReserve[fromIdx] = offerToOthers;
    if(offerForMe)
    {
        s_peerOfferMask[fromIdx] = offerToMe;
        s_peerOfferSeq[fromIdx] = offerSeq;
        plLog(INF, "FIDBG xfer offer rx: from=%u to=%u mask=0x%llx seq=%u\r\n",
            (unsigned int)fromNodeId, (unsigned int)get_own_node_id(),
            (unsigned long long)offerToMe,
            (unsigned int)offerSeq);
    }
    else
    {
        s_peerOfferMask[fromIdx] = 0;
    }

    for(k = 0; k < NW_RG_XFER_MAX_PEERS; k++)
    {
        if((pMsg->claimMask[k] != 0) &&
           (pMsg->claimPeer[k] == get_own_node_id()) &&
           (pMsg->claimSeq[k] == s_localOfferSeq[fromIdx]))
        {
            u64 claimed = pMsg->claimMask[k] & s_localOfferMask[fromIdx];
            if(claimed != 0)
            {
                s_localOfferMask[fromIdx] &= (~claimed);
                s_localCommitMask[fromIdx] |= claimed;
                s_localCommitSeq[fromIdx] = s_localOfferSeq[fromIdx];
                s_localCommitAge[fromIdx] = 0;
                plLog(INF, "FIDBG xfer claim: from=%u mask=0x%llx remaining=0x%llx\r\n",
                    (unsigned int)fromNodeId, (unsigned long long)claimed,
                    (unsigned long long)s_localOfferMask[fromIdx]);
            }
        }
    }

    for(k = 0; k < NW_RG_XFER_MAX_PEERS; k++)
    {
        if((pMsg->commitMask[k] != 0) &&
           (pMsg->commitTo[k] == get_own_node_id()) &&
           (pMsg->commitSeq[k] == s_peerOfferSeq[fromIdx]))
        {
            s_peerOfferMask[fromIdx] &= (~pMsg->commitMask[k]);
            plLog(INF, "FIDBG xfer commit rx: from=%u mask=0x%llx remaining=0x%llx\r\n",
                (unsigned int)fromNodeId, (unsigned long long)pMsg->commitMask[k],
                (unsigned long long)s_peerOfferMask[fromIdx]);
        }
    }

    plLog(INF, "FIDBG neighbor demand: from=%u seq=%u map=0x%08lx active=%u totalBytes=%lu\r\n",
          (unsigned int)fromNodeId, (unsigned int)pInfo->seq,
          (unsigned long)pInfo->reportMap, (unsigned int)activeLinks,
          (unsigned long)totalBytes);
}

void nw_resource_grant_fi_rx_hdl(void *msgBody)
{
    nwSduIndMsg_t        *pInd;
    ctrl_msg_t           *pCtrl;
    frameResourceInfos_t  fiLocal;

    if(msgBody == NULL)
    {
        return;
    }

    /* NW body from RX MAC is nwSduIndMsg_t: [macRxheader_t][ctrl_msg_t][payload].
    The FI payload starts after the 4-byte MAC RX header and the 1-byte ctrl type.
    Copy it out first: pCtrl->msgbody sits at an odd offset (unaligned u32 access). */
    pInd  = (nwSduIndMsg_t *)msgBody;
    pCtrl = (ctrl_msg_t *)(pInd->aucData);
    if(pCtrl->msg_type != NW_BANDWIDTH_FI)
    {
        plLog(WARN, "FI rx: unexpected ctrl type %d, drop\r\n", pCtrl->msg_type);
        return;
    }
    memcpy(&fiLocal, pCtrl->msgbody, sizeof(fiLocal));
#if NW_RG_CENTRAL_SCHED
    rg_central_rx_grant(&fiLocal);
#endif
    nw_rg_update_neighbor_demand(&fiLocal);
    /* Central mode builds the complete RU table from the master plan in
     * rg_central_apply_pending().  Do not merge distributed ownership state
     * here; that state is unused by the central allocator and would make the
     * two scheduler paths share mutable tables unnecessarily. */
#if NW_RG_CENTRAL_SCHED
    if(!rg_central_active())
    {
        update_resourceAllocateTable(&fiLocal, 0);
        update_frameInformation(&fiLocal, 0);
    }
#else
    update_resourceAllocateTable(&fiLocal, 0);
    update_frameInformation(&fiLocal, 0);
#endif
}
/**
  ****************************************************************************************
  * @brief Dump the subframe resource bitmap after an FI decision: per-link granted
  *        RU maps, per-node data subframe counts, and a visual rf x sf grid.
  *        Learning/diagnostic aid; FIDBG-tagged.
  *
  * @param[in] void
  *
  * @return void
  ****************************************************************************************
  */
void nw_resource_grant_dump_sf_bitmap(void)
{
    /* action -> printable char (see sf_usage_action_t) */
    static const char actChar[SF_ACTION_MAX + 1] =
        {'.', 'R', 'T', '?', 'B', 'b', 'r', 'C', 'a', 'i', 'i', 'i', 'i', '-', 'x'};
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8  myNodeId = get_own_node_id();
    u8  rf, sf;
    int li;
    u32 txCnt[MAX_NODE_NUM];
    u32 rxCnt[MAX_NODE_NUM];

    /* per-link granted RU bitmap */
    for (li = 0; li < MAX_NODE_NUM; li++)
    {
        bandInfosOfLink_t *bl = &bandInfosOfLocalNode.bandInfosOfLink[li];
        txCnt[li] = 0;
        rxCnt[li] = 0;
        if (bl->grantedResourceUnitNum > 0 || bl->waitingForGrantResourceUnitNum > 0)
        {
            plLog(INF, "FIDBG map: link %d->%d demand=%u granted=%u wait=%u used=0x%llx waitMap=0x%llx\r\n",
                myNodeId, li + 1,
                get_local_node_infos()->dataSfDemand[li].totalDemandDataSfNum,
                bl->grantedResourceUnitNum,
                bl->waitingForGrantResourceUnitNum,
                bl->resourceOfUsedMap, bl->resourceOfWaitUsedMap);
        }
    }

    /* the FI just broadcast: own busy=2 and pre-allocated busy=1 RU bitmaps */
    {
        u64 ownBusy2 = 0, ownPre = 0;
        for (li = 0; li < resourceUnitNum; li++)
        {
            u8 b = frameResourceInfos.resourceUnitStatus[li].busy;
            if (b == 2 && frameResourceInfos.resourceUnitStatus[li].srcNodeId == myNodeId)
                ownBusy2 |= (1ULL << li);
            else if (b == 1)
                ownPre |= (1ULL << li);
        }
        plLog(INF, "FIDBG map: my FI txBusy2=0x%llx preBusy1=0x%llx\r\n",
            ownBusy2, ownPre);
    }

    /* per-node data subframe counts across the superframe */
    for (rf = 0; rf < 32; rf++)
    {
        for (sf = 0; sf < 10; sf++)
        {
            u8 nid = sfSchdlPtr[rf][sf].nodeId;
            if (nid == 0 || nid > MAX_NODE_NUM) continue;
            if (sfSchdlPtr[rf][sf].action == SF_TX_DATA) txCnt[nid - 1]++;
            if (sfSchdlPtr[rf][sf].action == SF_RX_DATA) rxCnt[nid - 1]++;
        }
    }
    for (li = 0; li < MAX_NODE_NUM; li++)
    {
        if (txCnt[li] > 0 || rxCnt[li] > 0)
        {
            plLog(INF, "FIDBG map: node%d gets: TX %lu sf, RX %lu sf per superframe\r\n",
                li + 1, txCnt[li], rxCnt[li]);
        }
    }

    /* RU ownership in both directions (own grants + grants heard from peer FI) */
    {
        struct { u8 src; u8 dst; u64 map; } own[MAX_NODE_NUM];
        int oc = 0, oi;
        u8  ri;
        for (ri = 0; (ri < resourceUnitNum) && (ri < MAX_RESOURCE_UNIT_NUM); ri++)
        {
            resourceUnitStatus_t *ru = &frameResourceInfos.resourceUnitStatus[ri];
            if (ru->busy == 0) continue;
            for (oi = 0; oi < oc; oi++)
            {
                if (own[oi].src == ru->srcNodeId && own[oi].dst == ru->dstNodeId) break;
            }
            if (oi == oc && oc < MAX_NODE_NUM)
            {
                own[oc].src = ru->srcNodeId; own[oc].dst = ru->dstNodeId; own[oc].map = 0; oc++;
            }
            if (oi < oc) own[oi].map |= (1ULL << ri);
        }
        for (oi = 0; oi < oc; oi++)
        {
            u8 pc = 0; u64 m = own[oi].map;
            while (m) { pc += (u8)(m & 1); m >>= 1; }
            plLog(INF, "FIDBG map: RU owner %d->%d: 0x%llx (%u RUs)%s\r\n",
                own[oi].src, own[oi].dst, own[oi].map, pc,
                (own[oi].src == myNodeId) ? " mine" : " peer");
        }
    }

    /* visual grid: rows rf0..31, cols sf0..9 */
    plLog(INF, "FIDBG map: node%d grid .=idle T=tx R=rx B/b/r=beacon C=ctrl a/i/m=meas\r\n", myNodeId);
    for (rf = 0; rf < 32; rf++)
    {
        char row[12];
        for (sf = 0; sf < 10; sf++)
        {
            u8 a = sfSchdlPtr[rf][sf].action;
            row[sf] = (a <= SF_ACTION_MAX) ? actChar[a] : 'x';
        }
        row[10] = 0;
        plLog(INF, "FIDBG map: rf%02d |%s|\r\n", rf, row);
    }
}

#if FIDBG_RU_DUMP
/**
  ****************************************************************************************
  * @brief Dump the per-RU state once per 80 ms allocation period.
  *
  *        fi  = frameResourceInfos.resourceUnitStatus[]: the grant/occupancy
  *              snapshot the current period's map was built from (the previous
  *              period's FI plus neighbour FIs received since): busy 0 free /
  *              1 pre-allocated / 2 occupied, source node, destination node.
  *        al  = resourceAllocateTable[]: local + neighbour occupancy knowledge
  *              (busy, owner, two-hop map, reporters, dst-FI owner, new flag).
  *        map = sfAssignMap[] for this RU's first subframe: the template the
  *              radio is using for the current period.
  *
  *        Called at the top of nw_resource_grant_periodic_update(), right after
  *        update_tx_rx_sf_schdl(), before this period's confirm/pre-allocate
  *        computes the next FI.
  ****************************************************************************************
  */
static void fidbg_dump_ru_status(void)
{
    static u8 s_legend_done = 0;
    localNodeInfos_t *pLocal = get_local_node_infos();
    u8 myNodeId = get_own_node_id();
    u8 freeCnt = 0;
    u8 preCnt  = 0;
    u8 occCnt  = 0;
    u8 i;

    for(i = 0; i < resourceUnitNum; i++){
        u8 b = frameResourceInfos.resourceUnitStatus[i].busy;
        if(b == 0){
            freeCnt++;
        }else if(b == 1){
            preCnt++;
        }else{
            occCnt++;
        }
    }

    if(!s_legend_done){
        plLog(INF, "FIDBG RU fmt: [i] pos=frame.first+n fi=busy/src/dst al=busy/node/2hop/report/fromDst/new map=act/node\r\n");
        s_legend_done = 1;
    }
    plLog(INF, "FIDBG RU: sfn=%u rf=%u sf=%u n=%u ptp=0x%08x free=%u pre=%u occ=%u me=%u\r\n",
        (unsigned int)pLocal->superFrame,
        (unsigned int)pLocal->radioFrame,
        (unsigned int)pLocal->subframe,
        (unsigned int)resourceUnitNum,
        (unsigned int)bandInfosOfLocalNode.ptpLinkValidMap,
        (unsigned int)freeCnt, (unsigned int)preCnt, (unsigned int)occCnt,
        (unsigned int)myNodeId);

    for(i = 0; i < resourceUnitNum; i++){
        resourceUnitStatus_t    *fi  = &frameResourceInfos.resourceUnitStatus[i];
        resourceAllocateStatus_t *al = &resourceAllocateTable[i];
        resourceUnitPos_t       *pos = &resourceUnitMapTable.resourceUnitPos[i];
        sf_schdl_t              *map = &pLocal->sfAssignMap[pos->frameNum][pos->firstSubFrame];

#if !FIDBG_RU_DUMP_ALL
        if((fi->busy == 0) && (al->busy == 0) && (al->nodeId == 0)){
            continue;
        }
#endif
        plLog(INF, "FIDBG RU[%02u] %02u.%u+%u fi=%u/%u/%u al=%u/%u/%08x/%08x/%u/%u map=%u/%u\r\n",
            (unsigned int)i,
            (unsigned int)pos->frameNum, (unsigned int)pos->firstSubFrame,
            (unsigned int)pos->numOfSubFrame,
            (unsigned int)fi->busy, (unsigned int)fi->srcNodeId, (unsigned int)fi->dstNodeId,
            (unsigned int)al->busy, (unsigned int)al->nodeId,
            (unsigned int)al->twoHopNodeMap, (unsigned int)al->reportFiNodeMap,
            (unsigned int)al->nodeIdFromDstFi, (unsigned int)al->newFlag,
            (unsigned int)map->action, (unsigned int)map->nodeId);
    }
}
#endif /* FIDBG_RU_DUMP */

/**
  ****************************************************************************************
  * @brief Periodic update called once per ALLOCATION_FRAME_PERIOD at frame boundary.
  *        Detects conflicts, confirms pre-allocations, allocates new RUs, sends FI,
  *        and refreshes the local sfAssignMap.
  *
  * @param[in] void
  *
  * @return void
  ****************************************************************************************
  */
void nw_resource_grant_mark_ru_used(u8 nodeId, u8 rf, u8 sf)
{
    u8 frameIdx;
    u8 i;

    if((nodeId == 0) || (nodeId > MAX_NODE_NUM))
    {
        return;
    }
    frameIdx = (u8)(rf % ALLOCATION_FRAME_PERIOD);
    for(i = 0; i < resourceUnitNum; i++)
    {
        resourceUnitPos_t *pPos = &resourceUnitMapTable.resourceUnitPos[i];
        if((pPos->frameNum == frameIdx) && (pPos->firstSubFrame == sf))
        {
            get_local_node_infos()->dataSfDemand[nodeId - 1].ruUsedMaskInPeriod |=
                (1ULL << i);
            return;
        }
    }
}

/* Close the previous FI period's RU utilization window and open the next
 * one.  A "used RU" is a data-subframe PDU reported by the MAC through
 * TX_NW_DATA_BYTE_TX_FINISH; idle grants produce no such report.  The
 * snapshot is taken from the confirmed grants before this update's
 * pre-allocation, so it describes the resources the just-ended period
 * actually had available. */
static void rg_update_ru_utilization(void)
{
    localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
    bandInfosOfLink_t *pBandInfosOfLink;
    bandDemandInfos_t *pBandDemandInfos;
    u32 usedRu;
    u32 usedBytes;
    u32 grantedRu;
    u32 util;
    u64 usedMask;
    u64 grantedMask;
    u8 nextGranted;
    int i;

    for(i = 0; i < MAX_NODE_NUM; i++)
    {
        pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[i];
        pBandDemandInfos = &pLocalNodeInfo->dataSfDemand[i];

        usedRu = pBandDemandInfos->ruUsedInPeriod;
        usedBytes = pBandDemandInfos->ruUsedBytesInPeriod;
        grantedRu = pBandDemandInfos->ruGrantedSnapshot;
        usedMask = pBandDemandInfos->ruUsedMaskInPeriod;
        grantedMask = pBandDemandInfos->ruGrantedMaskSnapshot;
        pBandDemandInfos->ruIdleMaskLast = grantedMask & (~usedMask);
        util = 0;

        if(grantedRu > 0)
        {
            util = (usedRu * 100U) / grantedRu;
            if(util > 100U)
            {
                util = 100U;
            }
            pBandDemandInfos->ruUtilLast = (u8)util;
            if(!pBandDemandInfos->ruUtilValid)
            {
                pBandDemandInfos->ruUtilAvg = (u8)util;
                pBandDemandInfos->ruUtilValid = 1;
            }
            else
            {
                pBandDemandInfos->ruUtilAvg =
                    (u8)(((u32)pBandDemandInfos->ruUtilAvg * 3U + util) / 4U);
            }
        }
        else
        {
            pBandDemandInfos->ruUtilLast = 0;
        }

        nextGranted = (pBandInfosOfLink->grantedResourceUnitNum > 255U) ?
                      255U : (u8)pBandInfosOfLink->grantedResourceUnitNum;
        if((grantedRu > 0) || (usedRu > 0) || (nextGranted > 0))
        {
            plLog(INF, "FIDBG ru util: node%d granted=%lu used=%lu bytes=%lu last=%u%% avg=%u%% nextGranted=%u\r\n",
                i + 1, (unsigned long)grantedRu, (unsigned long)usedRu,
                (unsigned long)usedBytes, (unsigned int)pBandDemandInfos->ruUtilLast,
                (unsigned int)pBandDemandInfos->ruUtilAvg, (unsigned int)nextGranted);
        }

        pBandDemandInfos->ruGrantedSnapshot = nextGranted;
        pBandDemandInfos->ruGrantedMaskSnapshot = pBandInfosOfLink->resourceOfUsedMap;
        pBandDemandInfos->ruUsedInPeriod = 0;
        pBandDemandInfos->ruUsedBytesInPeriod = 0;
        pBandDemandInfos->ruUsedMaskInPeriod = 0;
    }
}

#if NW_RG_CENTRAL_SCHED
/* Age out demand snapshots whose direct FI or relayed FI has stopped for
 * longer than the neighbor timeout.  This is what removes an exited node from
 * the master plan; the old code only aged demand for fairness scoring and kept
 * allocating RUs to an offline node indefinitely. */
static void rg_central_age_neighbors(void)
{
    u8 i;

    for(i = 0; i < NW_RG_CENTRAL_MAX_NODES; i++)
    {
        if(!s_neighborFiSeen[i])
        {
            continue;
        }
        if((u16)(s_centralPeriodCounter - s_neighborLastFiPeriod[i]) <=
           (u16)NW_RG_CENTRAL_NEIGHBOR_TIMEOUT_PERIODS)
        {
            continue;
        }
        memset(&s_neighborDemandInfo[i], 0, sizeof(s_neighborDemandInfo[i]));
        s_centralDescendantMap &= ~(1UL << i);
        s_neighborParent[i] = 0;
        s_neighborFiSeen[i] = 0;
    }
}

void nw_resource_grant_note_master_rx(u8 srcNodeId)
{
#if NW_RG_CENTRAL_SCHED
    if((srcNodeId >= 1U) && (srcNodeId <= MAX_NODE_NUM) &&
       (srcNodeId == s_centralCoordinatorId) &&
       (srcNodeId != get_own_node_id()))
    {
        s_centralMasterRxActivity = 1;
    }
#else
    (void)srcNodeId;
#endif
}

static void nw_resource_grant_central_periodic_update(void)
{
    u8 myId = get_own_node_id();

    s_centralPeriodCounter++;
#if NW_RG_CENTRAL_SCHED
    /* Any valid decoded PDU from the current coordinator proves the master is
     * still alive.  FI/control TB can be lost while the master keeps sending
     * data or beacon traffic; only FI-based liveness caused false backup
     * takeovers in the AM baseline. */
    if(s_centralMasterRxActivity != 0)
    {
        s_centralMasterRxActivity = 0;
        s_centralMasterSeen = 1;
        s_centralMasterLastRxPeriod = s_centralPeriodCounter;
    }
    if((myId == NW_RG_CENTRAL_BACKUP_ID) &&
       (s_centralCoordinatorId != myId) &&
       (s_centralMasterSeen != 0) &&
       ((u16)(s_centralPeriodCounter - s_centralMasterLastRxPeriod) >
        (u16)NW_RG_CENTRAL_MASTER_TIMEOUT_PERIODS))
    {
        u8 oldCoordinator = s_centralCoordinatorId;
        if((oldCoordinator >= 1) && (oldCoordinator <= MAX_NODE_NUM))
        {
            memset(&s_neighborDemandInfo[oldCoordinator - 1U], 0,
                   sizeof(s_neighborDemandInfo[oldCoordinator - 1U]));
            s_centralDescendantMap &= ~(1UL << (oldCoordinator - 1U));
        }
        s_centralCoordinatorId = myId;
        rg_central_epoch_jump_for_takeover();
        s_centralTakeoverHold = (s_centralAppliedValid && (s_centralDescendantMap != 0)) ?
            (u8)NW_RG_CENTRAL_TAKEOVER_HOLD_EPOCHS : 0;
        s_centralPendingValid = 0;
        s_centralCooldown = 0;
        s_centralMasterLastRxPeriod = s_centralPeriodCounter;
        plLog(INF, "FIDBG central coordinator: node=%u take over (backup)\r\n",
            (unsigned int)myId);
    }
#endif
    if((myId != s_centralCoordinatorId) &&
       (s_centralDescendantMap != 0))
    {
        u8 parent = rg_central_parent_node();
        if((parent >= 1U) && (parent <= NW_RG_CENTRAL_MAX_NODES) &&
           s_neighborFiSeen[parent - 1U] &&
           ((u16)(s_centralPeriodCounter - s_neighborLastFiPeriod[parent - 1U]) >
            (u16)NW_RG_CENTRAL_PARENT_TIMEOUT_PERIODS))
        {
            rg_central_take_coordinator(parent, "parent lost");
        }
    }
    rg_central_age_neighbors();

    rg_update_ru_utilization();
    rg_central_apply_pending();
    nw_resource_grant_update_link_infos();
    nw_resource_grant_update_demand();
    if((myId == s_centralCoordinatorId) &&
       (!s_centralPendingValid) && (s_centralCooldown == 0))
    {
        rg_central_compute_pending();
    }
    update_tx_rx_sf_schdl();
    send_frameInformation();
    nw_resource_grant_dump_sf_bitmap();
    init_frameInformation();
}
#endif

void nw_resource_grant_periodic_update(void)
{
#if NW_RG_CENTRAL_SCHED
    if(rg_central_active())
    {
        nw_resource_grant_central_periodic_update();
        return;
    }
#endif
    rg_update_ru_utilization();

    // FIDBG: FI sequence entry, dump per-neighbour demand/allocated snapshot
    {
        localNodeInfos_t *p = get_local_node_infos();
        int di;
        plLog(INF, "FIDBG seq: demand/alloc per link:");
        for (di = 0; di < MAX_NODE_NUM; di++)
        {
            if (p->dataSfDemand[di].totalDemandDataSfNum > 0 ||
                bandInfosOfLocalNode.bandInfosOfLink[di].grantedResourceUnitNum > 0)
            {
                plLog(INF, " [node%d: demand=%uB/%uunits granted=%u wait=%u]",
                    di + 1, p->dataSfDemand[di].tatalDemandDataByteNum,
                    p->dataSfDemand[di].totalDemandDataSfNum,
                    bandInfosOfLocalNode.bandInfosOfLink[di].grantedResourceUnitNum,
                    bandInfosOfLocalNode.bandInfosOfLink[di].waitingForGrantResourceUnitNum);
            }
        }
        plLog(INF, "\r\n");
    }
    nw_resource_grant_update_link_infos();
    nw_resource_grant_update_demand();

    /* Rebuild this period's sfAssignMap from the grants that were already
    advertised in the PREVIOUS period's FI, i.e. before this period's
    confirm/pre-allocate step.  send_frameInformation() only queues the FI;
    it is actually transmitted 2-3 frames later (schedule_fi_control_sf
    arms frame 2/10/18/26 for node1, 3/11/19/27 for node2), and the peer
    rebuilds its own map at its next rf%8==0 boundary.  Applying the new
    grants here (right after send_frameInformation) made the transmitter
    run one full period ahead of the receiver: whenever a grant changed,
    UM lost the conflicting RU(s) and, without ARQ, never recovered them. */
    update_tx_rx_sf_schdl();

#if FIDBG_RU_DUMP
    /* fi/al: grants advertised in the previous period; map: the template just
       rebuilt from them for the current 80 ms period. */
    //fidbg_dump_ru_status();
#endif

    update_resourceAllocateTable(NULL, 1);
    update_frameInformation(NULL, 1);

    send_frameInformation();

    nw_resource_grant_dump_sf_bitmap();
    init_frameInformation();
    init_resourceAllocateTable();
}

#endif /* DYNAMIC_SF_ALLOC && !DYNAMIC_SF_ALLOC_MFTDMA */

#endif //

/* The generated build lists this translation unit explicitly. */
#ifdef DYNAMIC_SF_ALLOC_MFTDMA
#include "nw_resource_grant_mftdma.c"
#endif

#ifdef __cplusplus
}
#endif
