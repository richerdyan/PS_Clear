/**
 ****************************************************************************************
 *
 * @file nw_resource_grant.h
 *
 * @brief  Definitions of function used to grant data resource.
 *
 * Copyright (C) inspur. 2024
 *
 ****************************************************************************************
 */

#ifndef _NW_RESOURCE_GRANT_H_
#define _NW_RESOURCE_GRANT_H_

/*
 * include header file
 ****************************************************************************************
 */

#include "data_type_def.h"


#ifdef __cplusplus
extern "C" {
#endif

#ifdef DYNAMIC_SF_ALLOC

#define MAX_RESOURCE_UNIT_NUM      (32)
#define MAX_REQMSGELEM_NUM         (6)
#define NW_RG_ALLOC_PERIOD_FRAMES  (8)    /* resource allocation period in radio frames */
#define NW_MESH_SF0_NUM            (1)    /*NW_MESH sf0Num */

/* ---- AM/UM adaptive allocation (2026-12-14) ------------------------------
 * NW_RG_AM_UM_ADAPT:
 *   1) ARQ feedback bytes are reported separately (byte_request_t.arqByteNum)
 *      and never converted into a data RU by themselves;
 *   2) a per-link "feedback opportunity grid" (own control cells + own TX RUs
 *      toward that peer) drives RU placement so the max gap between two
 *      consecutive feedback chances stays bounded;
 *   3) if the grid is still too sparse, the link gets extra feedback-only RUs,
 *      which are selected by max-gap minimisation instead of hash+stride;
 *   4) UM links keep pure on-demand allocation and use a spread stride.
 * Set to 0 to recover the pre-2026-12-14 behaviour. */
#ifndef NW_RG_AM_UM_ADAPT
#define NW_RG_AM_UM_ADAPT              (1)
#endif

/* Max number of own SF1 control cells armed per 80 ms period.  The actual
 * number is limited by the available own SF1 cells:
 *  - max_node_cnt=2, SF1-only control: 4 cells (FI + 3 ARQ-only; e.g. node2
 *    1.1/3.1/5.1/7.1)
 *  - max_node_cnt=4: 2 cells; max_node_cnt=8: 1 cell.
 * Only the cells that exist in the schedule are armed. */
#ifndef NW_RG_FB_CTRL_CELLS
#define NW_RG_FB_CTRL_CELLS            (4)
#endif

/* Feedback cadence targets.  40 ms is 2x the ARQ report throttle (20 ms);
 * 20 ms is the AM 24 Mbps profile: a 64-SDU (=64 KB) window can then turn
 * over at ~26 Mbps, whereas 40 ms is limited to ~13 Mbps.  Below 40 ms the
 * control cells alone are not enough; the sender reserves data RU slots for
 * the receiver's extra ARQ opportunities (see NW_RG_PEER_FB_RESERVE_SLOTS). */
#ifndef NW_RG_FB_TARGET_MS
#define NW_RG_FB_TARGET_MS             (20)//(40)
#endif
#ifndef NW_RG_FB_TIGHT_MS
#define NW_RG_FB_TIGHT_MS              (20)
#endif
#ifndef NW_RG_FB_TIGHT_WIN
#define NW_RG_FB_TIGHT_WIN             (96)   /* 3/4 of TX_AM_ARQ_MAX_WIN_LEN=128 */
#endif
/* Feedback-limited proxy when the window occupancy is not visible locally.
 * The 40 ms grid supports 64 SDU / 40 ms = 12.8 Mbps; above that the sender
 * fills its window before the next feedback chance, so switch to 20 ms.
 * 12.8 Mbps at 1 KB/SDU = 128 AM PDUs per 80 ms = 128 x 14 B of reports. */
#ifndef NW_RG_FB_TIGHT_BYTES
#define NW_RG_FB_TIGHT_BYTES           (2816) /* 128 x MAX_ARQ_PAYLOAD_SIZE(22) */
#endif

/* Keep the feedback grid alive this many 80 ms periods after the last ARQ
 * report; prevents one lost report from silently dropping the feedback cell. */
#ifndef NW_RG_FB_HOLD_PERIODS
#define NW_RG_FB_HOLD_PERIODS          (2)
#endif

/* Data RUs left free by an AM sender so the peer can place its 20 ms feedback
 * opportunity at the 20 ms midpoints of its 40 ms control-cell grid.  The
 * positions used are every (resourceUnitNum / this) slots; with 32 RUs this
 * is 8 RUs at slots 0,4,8,...,28.  All possible 20 ms midpoints of an 8-frame
 * control grid are among those slots. */
#ifndef NW_RG_PEER_FB_RESERVE_SLOTS
#define NW_RG_PEER_FB_RESERVE_SLOTS    (8)
#endif

/* UM data: spread the granted RUs over the 80 ms period instead of taking a
 * contiguous block, so a burst waits at most one RU interval (~2.5 ms * gap). */
#ifndef NW_RG_UM_SPREAD_STRIDE
#define NW_RG_UM_SPREAD_STRIDE         (7)
#endif

/* Fairness: rotate the first link served each period. */
#ifndef NW_RG_LINK_ROTATION
#define NW_RG_LINK_ROTATION            (1)
#endif

/* Minimum grant for any link that has pending data, when free RUs exist.
 * One RU (2 SF = 2 ms per 80 ms) is ~55 kbps at MCS6/25 PRB and keeps a
 * low-rate neighbour alive under congestion instead of starving it. */
#ifndef NW_RG_MIN_RU_PER_LINK
#define NW_RG_MIN_RU_PER_LINK          (1)
#endif

/* Ramp / release steps per 80 ms period.  UM has no ARQ to absorb a slow
 * ramp, so a burst may take several RUs at once; AM is window-limited and
 * keeps the conservative 2-RU step.  Release is gradual so a short gap in
 * the offered load does not tear the grant down completely. */
#ifndef NW_RG_UM_RAMP_STEP
#define NW_RG_UM_RAMP_STEP             (8)
#endif
#ifndef NW_RG_AM_RAMP_STEP
#define NW_RG_AM_RAMP_STEP             (2)
#endif
#ifndef NW_RG_RELEASE_STEP
#define NW_RG_RELEASE_STEP             (2)
#endif


//structure of Frame inforamtion
typedef struct
{
    u8  busy      : 2;        //0:free  1:pre-allocate  2:busy
    u8  priority  : 2;
    u8  ptpFlag   : 1;        //point to point service flag
    u8  reserved  : 3; 

    u8  srcNodeId;            //node who occupy this resource unit 
    u8  dstNodeId;            //node who receives information from this resource unit,only available when ptpFlag = 1
}resourceUnitStatus_t;

typedef struct
{
    u8 nodeIdOfFI;            //node id of frame information
    u8 resourceNum;           //number of total resource units
    resourceUnitStatus_t  resourceUnitStatus[MAX_RESOURCE_UNIT_NUM];
    u32 twoHopBitmap[MAX_RESOURCE_UNIT_NUM]; //2-hop occupancy bitmap; MFTDMA: reported TX occupancy
#ifdef DYNAMIC_SF_ALLOC_MFTDMA
    u32 rxNodeBitmap[MAX_RESOURCE_UNIT_NUM]; //reported RX occupancy for direction-aware reuse
#endif
}frameResourceInfos_t;

// resource request message body
/*
typedef struct
{
    u8  dstNodeId;            //destination node 
    u32 resourceReqMap;       //requested resource map corresponds to the destination node
}resourceReqMsgElem_t;

typedef struct
{
    u8  srcNodeId;            //node who requests resources
    u8  reqElemNum;           //number of resource request message elements, each one corresponds to a destination node
    resourceReqMsgElem_t  reqMsgElem[MAX_REQMSGELEM_NUM];               
}resourceReqMsg_t;
*/
//structure of resource allocation table
typedef struct
{
    u8 busy      : 2;         //0:free  1:pre-allocate  2:busy
    u8 newFlag   : 1;         //update recently, 1: YES 0:NO
    u8 reserved  : 5;

    u8  nodeId;               //node who occpy this resource,only record the newest result 
    u8  nodeIdFromDstFi;      //occpied node id which get from FI of destination node 
    u32 ptpNodeMap;           //map of point to point service flag, bit0 responds to link0 whoes destination is node 0,...
    u32 reportFiNodeMap;      //map of Fis who report this source has been occpied
    u32 twoHopNodeMap;        //map of 2-hop neighbor nodes reported to occupy this resource
}resourceAllocateStatus_t;


//relation between resource unit and frame/subframe number
typedef struct
{
    u8 frameNum      : 5;
    u8 numOfSubFrame : 3;    //number of subframe in this resource unit

    u8 firstSubFrame;        //first subframe number of this resource unit
}resourceUnitPos_t;

typedef struct
{
    u8 numOfResourceUnit;
    resourceUnitPos_t resourceUnitPos[MAX_RESOURCE_UNIT_NUM];
}resourceUnitMapTable_t;


//struct of band alloation information of local node
typedef struct
{
    u8   dstNodeId;                                    /// destination of point-to-point link
    u8   grantedResourceUnitNum;                       /// number of resource units which have been granted to this ptp link
    u8   waitingForGrantResourceUnitNum;               /// number of resource units which is waiting for being granted to this ptp link
    u32  resourceOfUsedMap;                            /// granted resource units mapping
    u32  resourceOfWaitUsedMap;                        /// pre-granted resource units mapping
}bandInfosOfLink_t;

typedef struct
{
    u32 ptpLinkValidMap;                               /// link valid flag, bit0 responds to link0 whose destination node is node0, bit1 responds to link1,...
    bandInfosOfLink_t bandInfosOfLink[MAX_NODE_NUM];   /// band allocate information of each link        
}bandAllocateInfos_t;
/*
 * function definition
 ****************************************************************************************
 */
//initialize sf type constant 
void init_sfType_constant(u8 gapNum);

//establish map table between resource unit number and frame/subframe number
//based on special frame configration
void generate_resourceUnitMapTable(u8 sf0Num, u8 controlSubFrameNum);

//initialization frame information
void init_frameInformation();

//update frame information
void update_frameInformation(void *pMsg, u8 condition);

//update frame information when receive frame information from neighbor node,called by update_frameInfomation
void update_frameInformation_rcvFI(frameResourceInfos_t *pMsg);

//update frame infomation structure of local node when next FI sending moment is arriving
void update_frameInformation_befSendFI();

//detect resource allocation conflict
void detect_resource_conflict();

//confirm pre-allocated resource
void confirm_preAllocate_resource();

//pre-allocate resource to local node when demand larger than allocated
void preAllocate_new_resource();

//search new available resource
u8 search_available_resource(u8 dstNodeId, u8 startPos, u8 number, u8 stride);

//release granted resource 
void release_granted_resource(u8 dstNodeId,u8 number);

//update band demand information in local node base structure
void update_bandDemand_localNodeBase(u8 dstNodeId);

//send frame information,include:(1)make frame information message (2)send FI to MAC layer
BOOL send_frameInformation();

//initialize resource allocation table
void init_resourceAllocateTable();

//update resource allocation table of neighbor nodes which are in tow hop
void update_resourceAllocateTable(void *pMsg, u8 condition);

//update resource allocation table when receive frame information from neighbor node, called by update_resourceAllocateTable
void update_resourceAllocateTable_rcvFI(frameResourceInfos_t *pMsg);

//judge whether current resource has allocated to local node
BOOL isAllocatedResource(u8 resourceIdx, u8 *pLinkId);

//judge whether current resource has pre-allocated to local node
BOOL isPreAllocatedResource(u8 resourceIdx,u8 *pLinkId);

//update resource allocation table when ready to send next FI, called by update_resourceAllocateTable
void update_resourceAllocateTable_befSendFI();

//update node infomation based on local frame information and resource allocate table
//void update_nodeInfoBase();

//pre-allocate subframe in beacon region and control region
void init_tx_rx_sf_schdl(u8 sf0Num, u8 controlSubFrameNum,u8 maxNodeNum);

//update subframe schedule in data region based on updated resourceAllocateTable
void update_tx_rx_sf_schdl();

/* Integration wrappers for Mesh dynamic scheduling and its MFTDMA variant. */
void nw_resource_grant_init(u8 maxNodeNum);
void nw_resource_grant_fi_rx_hdl(void *msgBody);
void nw_resource_grant_periodic_update(void);
void nw_resource_grant_update_link_infos(void);

#endif

#ifdef __cplusplus
}
#endif 

#endif
