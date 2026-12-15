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
#include "nw_sf_scheduler.h"
#include "mac_common.h"
#include "psinterface.h"
#include "ps_sw_config.h"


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
#define NUMBER_SUBFRAME_PER_RESOURCEUNIT   (2)  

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

static BOOL isExposedResourceReusable(u8 resourceIdx, u8 dstNodeId);
static u8 getLocalTxDstNode(u8 resourceIdx);

#if NW_RG_AM_UM_ADAPT
/* Set while the feedback pass is allocating its own feedback RUs: those
 * allocations must be allowed to use the peer-feedback reserve slots. */
static u8 rg_alloc_for_feedback = 0;
/* Set for this 80 ms period if any local link is an AM sender, i.e. it needs
 * the peer to transmit ARQ feedback at the configured target. */
static u8 rg_peer_fb_reserve_active = 0;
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
    u32 resourceOfUsedMap;
    u32 resourceOfWaitUsedMap;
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
                if((resourceOfUsedMap & (1UL << j)) != 0) {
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
                if((resourceOfWaitUsedMap & (1UL << j)) != 0) {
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
        if(((pLink->resourceOfUsedMap | pLink->resourceOfWaitUsedMap) & (1UL << resourceIdx)) != 0){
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
static u32 rg_link_ru_mask(u8 dstNodeId)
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
    need = (u32)sizeof(frameResourceInfos_t) + 16U + 24U;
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

static u32 rg_ctrl_cell_mask(void)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 curRf = get_local_node_infos()->radioFrame;
    u32 mask = 0;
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
            mask |= (1UL << (slot % resourceUnitNum));
        }
        ownIdx++;
    }
    return mask;
}

static u8 rg_max_gap_slots(u32 mask)
{
    u8 n = resourceUnitNum;
    u8 i;
    u8 run = 0;
    u8 maxRun = 0;

    if(mask == 0){
        return n;
    }
    for(i = 0; i < n; i++){
        if(mask & (1UL << i)){
            if(run > maxRun) maxRun = run;
            run = 0;
        }else{
            run++;
        }
    }
    /* close the ring: wrap into the leading zeros */
    for(i = 0; i < n; i++){
        if(mask & (1UL << i)){
            break;
        }
        run++;
    }
    if(run > maxRun) maxRun = run;
    return (maxRun > n) ? n : maxRun;
}

/* How many extra opportunities are needed so that the max gap is <= target?
 * Greedy: put each virtual opportunity in the middle of the largest hole.
 * Returns the count and updates *grid (used for tie-breaking/logging). */
static u8 rg_plan_feedback_extra(u32 *grid, u8 targetSlots)
{
    u8 extra = 0;
    u8 n = resourceUnitNum;

    while((rg_max_gap_slots(*grid) > targetSlots) && (extra < 16)){
        u8 i;
        u8 run = 0;
        u8 start = 0;
        u8 bestRun = 0;
        u8 bestMid = 0;
        u32 g = *grid;

        for(i = 0; i < (u8)(2 * n); i++){
            u8 idx = (u8)(i % n);
            if(g & (1UL << idx)){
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
        *grid |= (1UL << bestMid);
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

static u32 rg_peer_fb_reserve_mask(void)
{
    u32 mask = 0;
    u8 n = resourceUnitNum;
    u8 i;

    for(i = 0; i < n; i++)
    {
        if(rg_is_peer_fb_reserved_ru(i))
        {
            mask |= (1UL << i);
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
    if(rg_peer_fb_reserve_active && (!rg_alloc_for_feedback) &&
       rg_is_peer_fb_reserved_ru(resourceIdx)){
        return FALSE;
    }
    /* never re-select an RU already granted/pre-granted to myself */
    if((p->busy > 0) && (p->nodeId == get_own_node_id())){
        return FALSE;
    }
    if(rg_link_ru_mask(dstNodeId) & (1UL << resourceIdx)){
        return FALSE;
    }
    if((p->busy == 0) && (p->twoHopNodeMap == 0)){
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
    u32 grid = rg_ctrl_cell_mask() | rg_link_ru_mask(dstNodeId);
    u32 resourceMap = 0;
    bandInfosOfLink_t *pBandInfosOfLink;

    while(allocated < number){
        u8 best = 0xFF;
        u8 bestGap = 0xFF;
        u8 k;

        for(k = 0; k < n; k++){
            u8 idx = (u8)(((u16)baseIdx + k) % n);
            u8 gap;

            if(!rg_ru_is_available(idx, dstNodeId)){
                continue;
            }
            gap = rg_max_gap_slots(grid | (1UL << idx));
            if(gap < bestGap){
                bestGap = gap;
                best = idx;
            }
        }
        if(best == 0xFF){
            break;
        }
        rg_reserve_ru(best, dstNodeId);
        grid |= (1UL << best);
        resourceMap |= (1UL << best);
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

    plLog(INF, "FIDBG gapalloc: dst=%u want=%u got=%u map=0x%lx maxgap=%u\r\n",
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
    u32 ctrlGrid;
    u32 curGrid;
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
        u32 plan = ctrlGrid;
        u8 minTotal = rg_plan_feedback_extra(&plan, target);
        /* how many more RUs the current placement needs */
        u32 planCur = curGrid;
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
    u32 plan = rg_ctrl_cell_mask();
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
    u32 resourceOfUsedMap;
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
                if((resourceOfUsedMap & (1UL << j)) != 0) {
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
                    isConflict = !isExposedResourceReusable(j,dstNodeId);
#endif 
                    //
                 if(isConflict){   //resource conflict happened

                        //delete conflicting resource from resource allocation table of local node
                        pBandInfosOfLink->grantedResourceUnitNum -= 1;
                        //assert(pBandInfosOfLink->grantedResourceUnitNum >= 0);
                        if(pBandInfosOfLink->grantedResourceUnitNum < 0){
                            plLog(ERR,"%s,%s:pBandInfosOfLink->grantedResourceUnitNum(%d) is less than 0",__FILE__,__FUNCTION__,(unsigned int)(pBandInfosOfLink->grantedResourceUnitNum)); 
                        }

                        pBandInfosOfLink->resourceOfUsedMap &= (~(1UL << j));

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
    u32 resourceOfWaitUsedMap;
    resourceAllocateStatus_t * pResourceAllocateStatus;
    bandInfosOfLink_t *        pBandInfosOfLink;
    BOOL  isSuccess;
    int   resourceCnt;
    u8 myNodeId = get_own_node_id();
    u8 dstNodeId;           
    //confirm preallocated resource of every ptp link
    ptpLinkValidMap = bandInfosOfLocalNode.ptpLinkValidMap;
    for(i = 0; i < MAX_NODE_NUM; i++){
        //judge whether ptp link exit
        if((i != (myNodeId - 1)) && ((ptpLinkValidMap & (1UL << i)) != 0)){
            pBandInfosOfLink      = &bandInfosOfLocalNode.bandInfosOfLink[i];
            resourceOfWaitUsedMap = pBandInfosOfLink->resourceOfWaitUsedMap;
            dstNodeId = pBandInfosOfLink->dstNodeId;
            
            resourceCnt = 0;
            for(j = 0; j < resourceUnitNum; j++){
                //judge whether resource unit has pre-allocated to local node
                if((resourceOfWaitUsedMap & (1UL << j)) != 0) {
                    resourceCnt += 1;

                    //get resource allocation information from resourceAllocateTable which
                    //contains all one-hop FI
                    pResourceAllocateStatus = &resourceAllocateTable[j];
                    

#ifdef SUPPORT_PTP_OPTIMIZE   //support ptp resource allocation opimization                    
                    isSuccess = ((!((pResourceAllocateStatus->busy > 0) && (pResourceAllocateStatus->ptpNodeMap & (~(1UL << (dstNodeId-1)))))) ...
                                 && (!((pResourceAllocateStatus->busy > 2) && (pResourceAllocateStatus->nodeIdFromDstFi != myNodeId))));
#else
                    isSuccess = ((pResourceAllocateStatus->nodeId == myNodeId) &&
                                 (pResourceAllocateStatus->twoHopNodeMap == 0)) ||
                                isExposedResourceReusable(j,dstNodeId);
#endif 
                    //
                    if(isSuccess){   //confirm pre-allocate resource

                        //add confirmed pre-allocated resource to allocated resource table
                        pBandInfosOfLink->grantedResourceUnitNum += 1;

                        //assert((pBandInfosOfLink->resourceOfUsedMap & (1UL << j)) == 0); //pre-allocated resource mustn't be allocated before
                        if((pBandInfosOfLink->resourceOfUsedMap & (1UL << j)) != 0){
                            plLog(ERR,"%s,%s:pBandInfosOfLink->resourceOfUsedMap[%d bit] is not equal to 0",__FILE__,__FUNCTION__,j); 
                        }
                        pBandInfosOfLink->resourceOfUsedMap |= ((1UL << j));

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
static u8 rg_alloc_feedback_ru(u8 dstNodeId, u8 need)
{
    u8 got;
    u8 remaining;
    u8 donorSurplus;
    u8 donorLid;
    u8 gotNow;

    if(need == 0)
    {
        return 0;
    }
    rg_alloc_for_feedback = 1;
    got = rg_alloc_new(dstNodeId, need, TRUE);
    rg_alloc_for_feedback = 0;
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
        rg_alloc_for_feedback = 1;
        gotNow = rg_alloc_new(dstNodeId, donorSurplus, TRUE);
        rg_alloc_for_feedback = 0;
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
            /* Pure feedback link: nobody needs these RUs for data. */
            if((alloc > target) ||
               ((alloc == target) && (pDemand->fbCurFix > 0)))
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
    u32 bit;

    if((dstNodeId == 0) || (dstNodeId > MAX_NODE_NUM) ||
       (resourceIdx >= resourceUnitNum))
    {
        return FALSE;
    }
    pLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId - 1];
    bit = (1UL << resourceIdx);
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
    u32 reservedMask;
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
        u32 held;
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
            if((held & (1UL << r)) != 0)
            {
                rg_release_ru_at((u8)(i + 1), r);
            }
        }
        update_bandDemand_localNodeBase((u8)(i + 1));
        plLog(INF,"FIDBG peer fb release: node%u freedMask=0x%lx\r\n",
            (unsigned int)(i + 1), held);
    }
}
#endif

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
        if(s_lastPeerFbReserve != rg_peer_fb_reserve_active)
        {
            s_lastPeerFbReserve = rg_peer_fb_reserve_active;
            plLog(INF,"FIDBG peer fb reserve: active=%u slots=%u\r\n",
                rg_peer_fb_reserve_active,
                (unsigned int)NW_RG_PEER_FB_RESERVE_SLOTS);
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

    for(i = 0; i < MAX_NODE_NUM; i++){
        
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
                }else if(demandDiff < -DEMAND_JITTER_HYSTERESIS){
                    //demand is smaller than current allocation, release resource
                    number = (u8)(-demandDiff - DEMAND_JITTER_HYSTERESIS);
                    if(number > DEMAND_JITTER_MAX_STEP){
                        number = DEMAND_JITTER_MAX_STEP;
                    }
                    release_resource_with_jitter(linkId+1, number);
                }
                //else: demand is within hysteresis margin, keep current allocation stable

                update_bandDemand_localNodeBase(linkId+1);
            }
        }


        linkId += 1;
        if(linkId == MAX_NODE_NUM){
            linkId = 0;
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
    u32 resourceMap;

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

    //search each resource unit and judge whether it's available for local node
    for(i = 0; i < resourceUnitNum; i++){
        resourceIdx = (u8)(((u16)baseIdx + (u16)i * stride) % resourceUnitNum);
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
                       (pResourceAllocateStatus->twoHopNodeMap == 0)) ||
                      isExposedResourceReusable(resourceIdx,dstNodeId);
#endif  
#if (FIDBG_NODE2_MIN_TX_RU > 0)
        /* master: leave the slave's reserved TX RUs free */
        if((myNodeId == 1) && (dstNodeId == 2) &&
           fidbg_is_node2_reserved_ru(resourceIdx)){
            isAvailable = FALSE;
        }
#endif
        if(isAvailable){
            resourceMap = resourceMap | (1UL << resourceIdx);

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

    //update band alloation information of local node
    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId-1];
    pBandInfosOfLink->waitingForGrantResourceUnitNum += preAllocatedNum;
    pBandInfosOfLink->resourceOfWaitUsedMap          |= resourceMap;

    plLog(INF, "FIDBG search: dst=%d want=%d got=%d map=0x%lx\r\n",
        dstNodeId, number, preAllocatedNum, resourceMap);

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
    u32 *                      pResourceMap;

    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId-1];
    releasedNum = 0;

    //step 1: cancel waiting (pre-allocated) resources first
    pResourceMap = &pBandInfosOfLink->resourceOfWaitUsedMap;
    for(i = 0; (i < resourceUnitNum) && (releasedNum < number); i++){
        if((*pResourceMap & (1UL << i)) > 0){
            pResourceAllocateStatus = &resourceAllocateTable[i];

            //clear from waiting map
            *pResourceMap &= ~(1UL << i);
            pBandInfosOfLink->waitingForGrantResourceUnitNum -= 1;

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
    u32  resourceOfUsedMap;     
    pBandInfosOfLink = &bandInfosOfLocalNode.bandInfosOfLink[dstNodeId-1]; 
    resourceOfUsedMap= pBandInfosOfLink->resourceOfUsedMap;

    //
    //assert((number <= pBandInfosOfLink->grantedResourceUnitNum) && (number > 0));
    if((number > pBandInfosOfLink->grantedResourceUnitNum) || (number == 0)){
        plLog(ERR,"%s,%s:number(%d) > pBandInfosOfLink->grantedResourceUnitNum(%d) || number(%d) == 0",__FILE__,__FUNCTION__,number,(unsigned int)(pBandInfosOfLink->grantedResourceUnitNum),(unsigned int)number); 
    }

    hasDeletedNum = 0;
    for(i = 0; i < resourceUnitNum; i++){
         pResourceAllocateStatus = &resourceAllocateTable[i];

        if((resourceOfUsedMap & (1UL << i)) > 0){
            //release this resource
            pBandInfosOfLink->resourceOfUsedMap &= (~(1UL << i));
            pBandInfosOfLink->grantedResourceUnitNum -= 1;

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
    if(rg_any_feedback_active()){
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
                if(pSf->ctrlKind != 3){
                    pSf->ctrlKind = 2;
                }
                armedCnt++;
                plLog(INF, "FIDBG fb cell armed: rf=%u (FI rf=%u) kind=%u\r\n",
                    frameIdx, fiFrame, pSf->ctrlKind);
            }
        }
    }
#endif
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

    //fill 2-hop bitmap: for each RU, broadcast the set of 1-hop neighbors we heard occupying it
    {
        int idx;
        for(idx = 0; idx < resourceUnitNum; idx++){
            fi.twoHopBitmap[idx] = resourceAllocateTable[idx].reportFiNodeMap;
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
                if((pBandInfosOfLink->resourceOfUsedMap & (1UL << i)) > 0){
                    //it's a granted resource,update resourceAllocateTable
                    pResourceAllocateStatus->busy = 2;
                    pResourceAllocateStatus->newFlag = 1;
                    pResourceAllocateStatus->nodeId = myNodeId;
                    pResourceAllocateStatus->nodeIdFromDstFi = 0;
                    pResourceAllocateStatus->reportFiNodeMap |= (1UL << (myNodeId-1));
                    //grantedNum += 1;
                }else if((pBandInfosOfLink->resourceOfWaitUsedMap & (1UL << i)) > 0){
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
            if((pBandInfosOfLink->resourceOfUsedMap & (1UL << resourceIdx)) > 0){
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
            if((pBandInfosOfLink->resourceOfWaitUsedMap & (1UL << resourceIdx)) > 0){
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
                            sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = ((subFrameIdx == 0)?PHY_SF_TYPE_OF_FIRST:((subFrameIdx == numOfSubFrame-1)? PHY_SF_TYPE_OF_LAST:PHY_SF_TYPE_OF_MIDDLE));
                            
                            //****************undertermined******************
                            sfSchdlPtr[curFrameNum][curSubFrameNum].mcs    = 6;

                        }else if(dstNodeId == myNodeId){
                            sfSchdlPtr[curFrameNum][curSubFrameNum].action = SF_RX_DATA;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].nodeId = srcNodeId;
                            sfSchdlPtr[curFrameNum][curSubFrameNum].sfType = ((subFrameIdx == 0)?PHY_SF_TYPE_OF_FIRST:((subFrameIdx == numOfSubFrame-1)? PHY_SF_TYPE_OF_LAST:PHY_SF_TYPE_OF_MIDDLE));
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
    u32 byteNumOf2Sf;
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
        }
#endif
        /* consumed once per allocation period; a fresh MAC report refreshes it */
        pBandDemandInfos->tatalArqDemandByteNum = 0;

        /* 2. data RU demand: AM new/retx + UM, ARQ feedback excluded */
        //mcs = 6;
        mcs = nw_rg_link_alloc_mcs((u8)(i + 1));
        byteNumOf2Sf = nw_sf_get_byte_num_of_2sfs(mcs);
        if(byteNumOf2Sf == 0)
        {
            byteNumOf2Sf = 1;
        }
        ruCnt = (pBandDemandInfos->tatalDemandDataByteNum + byteNumOf2Sf - 1) / byteNumOf2Sf;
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

    }
}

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
#if NW_RG_AM_UM_ADAPT
    plLog(INF, "FIDBG rg room: ctrlTb=%u fi=%u need=%u arqRoom=%u\r\n",
        (unsigned int)nw_sf_get_ctrl_tb_bytes(6),
        (unsigned int)sizeof(frameResourceInfos_t),
        (unsigned int)(sizeof(frameResourceInfos_t) + 16U + 24U),
        (unsigned int)rg_ctrl_cell_has_arq_room(1));
#endif

    memset(&bandInfosOfLocalNode, 0, sizeof(bandInfosOfLocalNode));
    memset(&frameResourceInfos, 0, sizeof(frameResourceInfos));
    memset(&resourceAllocateTable, 0, sizeof(resourceAllocateTable));
    memset(resourceLinkReports,0,sizeof(resourceLinkReports));

    frameResourceInfos.resourceNum = resourceUnitNum;
    frameResourceInfos.nodeIdOfFI  = myNodeId;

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
    update_resourceAllocateTable(&fiLocal, 0);
    update_frameInformation(&fiLocal, 0);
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
void nw_resource_grant_periodic_update(void)
{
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
    fidbg_dump_ru_status();
#endif

    update_resourceAllocateTable(NULL, 1);
    update_frameInformation(NULL, 1);

    send_frameInformation();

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
