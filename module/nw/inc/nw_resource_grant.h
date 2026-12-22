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

#define MAX_RESOURCE_UNIT_NUM      (64)

/* subframes per resource unit: 1 (finer granularity, 64 RUs per 8-rf period) */
#define NUMBER_SUBFRAME_PER_RESOURCEUNIT   (1)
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

/* Feedback cadence targets.  The log at 14:10 showed that with a 20 ms
 * opportunity grid the 128-SDU window left ~59 entries newer than the
 * feedback sample: 4 ms MAC prefill + 7 ms feedback build/air, so only the
 * older ~60-70 SDUs were released per report.  Halve the cadence to 10 ms
 * so the same window turns over sooner; NW reserves ~4 data RUs per 80 ms
 * for the receiver's extra opportunities (see NW_RG_FB_TARGET_MS users). */
#ifndef NW_RG_FB_TARGET_MS
#define NW_RG_FB_TARGET_MS             (10)//(20)//(40)
#endif
#ifndef NW_RG_FB_TIGHT_MS
#define NW_RG_FB_TIGHT_MS              (10)
#endif
#ifndef NW_RG_FB_TIGHT_WIN
#define NW_RG_FB_TIGHT_WIN             (96)   /* 3/4 of TX_AM_ARQ_MAX_WIN_LEN=128 */
#endif
/* Feedback-limited proxy: when the window is nearly full, or a link reports
 * this many ARQ bytes per period, `tight` is set.  With both target and tight
 * cadence now at 10 ms this only keeps the existing reserve/hysteresis flag;
 * the old 40/20 ms profile used it to switch from 40 ms to 20 ms. */
#ifndef NW_RG_FB_TIGHT_BYTES
#define NW_RG_FB_TIGHT_BYTES           (2816) /* 128 x MAX_ARQ_PAYLOAD_SIZE(22) */
#endif

/* Keep the feedback grid alive this many 80 ms periods after the last ARQ
 * report; prevents one lost report from silently dropping the feedback cell. */
#ifndef NW_RG_FB_HOLD_PERIODS
#define NW_RG_FB_HOLD_PERIODS          (2)
#endif

/* Fallback number of data RUs to leave free for a peer's extra ARQ
 * opportunities.  For the 10 ms target the peer's extra RU positions are the
 * midpoints of its 20 ms SF1 grid; with max_node_cnt=2 the two SF1 grids are
 * interleaved, so those midpoints coincide with this node's own SF1 grid and
 * nw_resource_grant.c reserves that exact 4-position mask where possible.
 * This stride value is the conservative fallback for other layouts. */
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

/* Limited-scope fast lane (first step toward an FI-EFA urgency pool).
 * Keep this many pre-authorized data RUs alive per one-hop link so a newly
 * arrived sparse/short burst can use an already confirmed data grant instead
 * of waiting for busy1 -> busy2 -> schedule.  This deliberately applies only
 * to small networks (the current 2-node test case) and is skipped while an
 * AM feedback/window is active, so the ARQ feedback grid and AM throughput
 * are not disturbed.  It is a fast lane, not full FI-EFA claim/rel/commit. */
#ifndef NW_RG_FAST_LANE_RU
#define NW_RG_FAST_LANE_RU             (1)
#endif
#ifndef NW_RG_FAST_LANE_MAX_NODES
#define NW_RG_FAST_LANE_MAX_NODES      (2)
#endif

/* Keep the fast-lane base RU, but reclaim RUs above that base once the link's
 * data-RU utilization has stayed low.  The base RU is never released here;
 * AM/ARQ/feedback links are excluded because their grant carries control-plane
 * value that the data-RU utilization metric does not capture. */
#ifndef NW_RG_SURPLUS_UTIL_LOW_PCT
#define NW_RG_SURPLUS_UTIL_LOW_PCT     (30)
#endif
#ifndef NW_RG_SURPLUS_RELEASE_STEP
#define NW_RG_SURPLUS_RELEASE_STEP     (2)
#endif
#ifndef NW_RG_FAST_LANE_GUARD_PERIODS
#define NW_RG_FAST_LANE_GUARD_PERIODS  (8)
#endif
/* A one-hop neighbour reporting at least this many RUs raises the pressure
 * signal used to reclaim our own idle surplus faster. */
#ifndef NW_RG_NEIGHBOR_PRESSURE_RU
#define NW_RG_NEIGHBOR_PRESSURE_RU    (8)
#endif
#ifndef NW_RG_NEIGHBOR_RELEASE_STEP
#define NW_RG_NEIGHBOR_RELEASE_STEP   (4)
#endif
#ifndef NW_RG_XFER_TTL_PERIODS
#define NW_RG_XFER_TTL_PERIODS        (4)
#endif
#ifndef NW_RG_XFER_MAX_PEERS
#define NW_RG_XFER_MAX_PEERS          (4)
#endif
#ifndef NW_RG_FAIR_REBALANCE_ENABLE
#define NW_RG_FAIR_REBALANCE_ENABLE   (1)
#endif
#ifndef NW_RG_FAIR_HYSTERESIS_RU
#define NW_RG_FAIR_HYSTERESIS_RU      (2)
#endif
#ifndef NW_RG_FAIR_REBALANCE_STEP
#define NW_RG_FAIR_REBALANCE_STEP     (8)
#endif
#ifndef NW_RG_FAIR_MIN_FLOW_BYTES
#define NW_RG_FAIR_MIN_FLOW_BYTES     (256)
#endif

/* Central scheduling domain prototype.  One master computes the complete
 * 64-RU data plan and broadcasts per-transmitter/per-destination masks in FI;
 * slave nodes only report demand and apply the granted masks.  The current
 * domain supports up to 8 nodes; multi-hop control-tree relay is implemented
 * and still under test. */
#ifndef NW_RG_CENTRAL_MAX_NODES
#define NW_RG_CENTRAL_MAX_NODES         (8)
#endif
/* Compile-time network scale selector.  This is deliberately a build-time
 * decision, not a runtime adaptive switch: networks planned for more than
 * NW_RG_CENTRAL_MAX_NODES nodes are built with the distributed scheduler;
 * smaller networks keep the central scheduler.  Override for larger
 * deployments with, for example, -DNW_RG_NETWORK_MAX_NODES=16. */
#ifndef NW_RG_NETWORK_MAX_NODES
#define NW_RG_NETWORK_MAX_NODES         (NW_RG_CENTRAL_MAX_NODES)
#endif
#ifndef NW_RG_CENTRAL_SCHED
#if (NW_RG_NETWORK_MAX_NODES > NW_RG_CENTRAL_MAX_NODES)
#define NW_RG_CENTRAL_SCHED             (0)
#else
#define NW_RG_CENTRAL_SCHED             (1)
#endif
#endif
#if (NW_RG_CENTRAL_SCHED != 0) && (NW_RG_NETWORK_MAX_NODES > NW_RG_CENTRAL_MAX_NODES)
#error "NW_RG_CENTRAL_SCHED requires NW_RG_NETWORK_MAX_NODES <= NW_RG_CENTRAL_MAX_NODES"
#endif
/* Compact FI tables.  Active links, not the N*N matrix, are transmitted.
 * 24 links cover an 8-node chain and a 5-node full mesh; larger meshes need
 * multiple scheduling domains. */
#ifndef NW_RG_CENTRAL_MAX_LINKS
#define NW_RG_CENTRAL_MAX_LINKS         (24)
#endif
#ifndef NW_RG_CENTRAL_RELAY_ENTRY_MAX
#define NW_RG_CENTRAL_RELAY_ENTRY_MAX   (20)
#endif
#ifndef NW_RG_CENTRAL_MASTER_ID
#define NW_RG_CENTRAL_MASTER_ID         (1)
#endif
#ifndef NW_RG_CENTRAL_BACKUP_ID
#define NW_RG_CENTRAL_BACKUP_ID         (2)
#endif
#ifndef NW_RG_CENTRAL_MASTER_TIMEOUT_PERIODS
#define NW_RG_CENTRAL_MASTER_TIMEOUT_PERIODS (4)
#endif
#ifndef NW_RG_CENTRAL_PARENT_TIMEOUT_PERIODS
#define NW_RG_CENTRAL_PARENT_TIMEOUT_PERIODS (4)
#endif
/* Drop a neighbor's demand snapshot when no direct FI or relayed FI for it
 * has been received for this many central periods.  Without this expiry, a
 * node that leaves the network keeps receiving scheduled RUs forever. */
#ifndef NW_RG_CENTRAL_NEIGHBOR_TIMEOUT_PERIODS
#define NW_RG_CENTRAL_NEIGHBOR_TIMEOUT_PERIODS (4)
#endif
/* On coordinator takeover, leave enough epoch head-room above the local
 * applied epoch.  The old master may have advanced several epochs while the
 * backup was already timing it out; reusing those epoch numbers makes two
 * different plans share the same epoch and splits the domain. */
#ifndef NW_RG_CENTRAL_TAKEOVER_EPOCH_GUARD
#define NW_RG_CENTRAL_TAKEOVER_EPOCH_GUARD (16)
#endif
/* Keep the previous master's active schedule while followers still have to
 * hear the new coordinator's epoch.  Recomputing immediately from an empty
 * demand snapshot makes the new master schedule no data while its children
 * continue to transmit under the old plan, which stalls AM ARQ. */
#ifndef NW_RG_CENTRAL_TAKEOVER_HOLD_EPOCHS
#define NW_RG_CENTRAL_TAKEOVER_HOLD_EPOCHS (16)
#endif
/* Periods between master grant issue and its activation.  A plan is relayed
 * one hop per period; the hold count lets all nodes in a multi-hop tree apply
 * the same epoch together. */
#ifndef NW_RG_CENTRAL_HOLD_PERIODS
#define NW_RG_CENTRAL_HOLD_PERIODS      (3)
#endif
#ifndef NW_RG_CENTRAL_RELAY_DEMAND_MAX
#define NW_RG_CENTRAL_RELAY_DEMAND_MAX  (NW_RG_CENTRAL_MAX_NODES)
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
    /* One-hop demand snapshot broadcast with this FI.  The report is a
     * snapshot of the sender's per-destination pending data; zero bytes is a
     * valid report, and demandReportMap says which destination entries are
     * present.  This is discovery/visibility only: it does not by itself
     * change which RUs a node grants. */
    u32 demandReportMap;                    // bit (dstNodeId-1): report present
    u16 demandSeq;                          // FI demand snapshot sequence
    u16 demandBytes[MAX_NODE_NUM];          // pending data bytes per destination
    u8  demandRu[MAX_NODE_NUM];             // estimated RU need per destination
    /* Low nibble: sender's own fbRuNeed, high nibble: peerFbRuNeed.
     * Central scheduling only supports up to NW_RG_CENTRAL_MAX_NODES. */
    u8  demandFbInfo[NW_RG_CENTRAL_MAX_NODES];
    u16 demandAge[MAX_NODE_NUM];            // age of pending demand, in FI periods
    /* Minimal FI-based release/claim handshake: the releasing node advertises
     * RUs it has already released, the target neighbour preferentially claims
     * them through its normal allocation and reports the claimed mask back. */
    u64 releaseOfferMask[NW_RG_XFER_MAX_PEERS];
    u8  releaseOfferTo[NW_RG_XFER_MAX_PEERS];
    u16 releaseOfferSeq[NW_RG_XFER_MAX_PEERS];
    u64 claimMask[NW_RG_XFER_MAX_PEERS];
    u8  claimPeer[NW_RG_XFER_MAX_PEERS];
    u16 claimSeq[NW_RG_XFER_MAX_PEERS];
    u64 commitMask[NW_RG_XFER_MAX_PEERS];
    u8  commitTo[NW_RG_XFER_MAX_PEERS];
    u16 commitSeq[NW_RG_XFER_MAX_PEERS];
    /* Central scheduling-domain grant.  The master owns every entry; each
     * node applies its own transmitter row.  A slave only reads grants from
     * centralMaster.  centralGrantValid=0 means no central plan is present. */
    u8  centralMode;
    u8  centralMaster;
    u16 centralEpoch;
    u8  centralGrantValid;
    u8  centralRelay;
    u8  centralParent;
    u8  centralHold;
    /* Active-link grant table.  Each entry packs (tx-1)*8 + (dst-1). */
    u8  centralGrantLinkCount;
    u8  centralGrantLinkId[NW_RG_CENTRAL_MAX_LINKS];
    u64 centralGrantLinkMask[NW_RG_CENTRAL_MAX_LINKS];
    /* Multi-hop demand relay.  Each entry is (src-1)*8 + (dst-1); entries for
     * one source are contiguous and share the same demand seq. */
    u8  relayDemandCount;
    u8  relayDemandLinkId[NW_RG_CENTRAL_RELAY_ENTRY_MAX];
    u16 relayDemandSeq[NW_RG_CENTRAL_RELAY_ENTRY_MAX];
    u16 relayDemandBytes[NW_RG_CENTRAL_RELAY_ENTRY_MAX];
    u8  relayDemandRu[NW_RG_CENTRAL_RELAY_ENTRY_MAX];
    u8  relayDemandFbInfo[NW_RG_CENTRAL_RELAY_ENTRY_MAX];
    u16 relayDemandAge[NW_RG_CENTRAL_RELAY_ENTRY_MAX];
}frameResourceInfos_t;

typedef struct
{
    u8  valid;
    u16 seq;
    u32 reportMap;
    u16 bytes[MAX_NODE_NUM];
    u8  ru[MAX_NODE_NUM];
    u8  peerFb[MAX_NODE_NUM];
    u8  fbRu[MAX_NODE_NUM];
    u16 age[MAX_NODE_NUM];
}nwNeighborDemandInfo_t;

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
    u64  resourceOfUsedMap;                            /// granted resource units mapping (64 RUs at 1 sf/RU)
    u64  resourceOfWaitUsedMap;                        /// pre-granted resource units mapping (64 RUs at 1 sf/RU)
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
void nw_resource_grant_note_master_rx(u8 srcNodeId);
void nw_resource_grant_update_link_infos(void);

/* Latest demand snapshot received from a one-hop FI sender.  The cache is
 * read-only outside the resource-grant module and is intended to be consumed
 * by the later use-first/release policy. */
const nwNeighborDemandInfo_t* nw_resource_grant_get_neighbor_demand(u8 neighborNodeId);

/* Per-RU utilization feedback from the MAC: record that data RU (rf,sf) was
 * actually transmitted for the given destination. */
void nw_resource_grant_mark_ru_used(u8 nodeId, u8 rf, u8 sf);

#endif

#ifdef __cplusplus
}
#endif 

#endif
