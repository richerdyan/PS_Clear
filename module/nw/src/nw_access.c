/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#ifdef __cplusplus
extern "C" {
#endif
#include   "psinterface.h"
#include   <limits.h>
#include   <stdbool.h>
#include   <stdio.h>
#include   "msg.h"
#ifndef ANTI_INTERFERE
#include   "node_infos_base.h"
#include   "os_porting.h"
#include   "routing.h"
#endif
#include   "nw_access.h"
#include   "ps_sw_config.h"
#include   "pl_log.h"
#include   "app_task.h"
#ifdef WIN32
#include   "main.h"
#ifdef PS_TEST
#include   "test_main.h"
#endif
#endif
#include   "mac_common.h"
#include   "nw_buffer.h"
#include   "beacon.h"
#include   "nw_network_timing.h"
#include   "nw_network_timing_util.h"   
#include   "routing.h"
#include   "nw_sf_scheduler.h"
#include   "nw_resource_grant.h"
#include   "utilities_def.h"
#include   "cipher.h"
#include   "cipher_key.h"
#include   "nw_father.h"
#include   "os_porting.h"
#include   "nw_nvm_struc.h"
#include   "node_infos_base.h"
#include   "l1c_common.h"
#include   "trace.h"
#include   "intf_param_infos.h"
#include   "intf_dec_handle.h"
#include   "nw_sf_scheduler_dyn.h"
#include   "l1c_sysctrl.h"
#include   "mac_common.h"
#include   "l1c_phyctrl.h"
#undef  THIS_MODULE
#define THIS_MODULE           MODULE_NW

#define DEFAULT_CQI           (6)
#define HOPPING_CHANNELS      (8)
//extern void charcopy(u8 *dest, u8 *src, u32 length);
/*add for #2243*/
u8 waitForRefClkUpdate = 0;  //0: no need to update   1: need to update
//remove macro PS_TEST
extern bool test_switch;
extern nvm_node_basic_conf_t gst_nw_flash_mirror;  //pointer to flash mirror.
bool nw_flash_mirror_update = false;
//delcare beacon monitor list.
bea_mon_list *bea_lst = NULL;
// to declare node_search waiting duration.
u32 node_search_w_time_dura = NODE_SEARCH_TMR_DURA;
u32 bea_recv_time_dura = NODE_RECV_BEACON_TMR_DURA;
u32 w_join_cnf_time_dura = JOIN_NW_DURA;
u32 bea_mon_ticks = 0;  //to check the beacon alive counters
u8 running_case_mark = 0;
#define ROOT_RESEL_CONFIRM  (1)   /* multi-hop: confirm-window rounds before the min online node self-elects */
#define ROOT_RESEL_SEARCH_DURA  (TIME_TO_TICKS(640))   /* multi-hop: search round = 640ms; isolated cold-start node N self-elects after ~980ms + (N-1)x640ms */
/* Keep one root-resel scan alive long enough for a live root's beacon to
 * arrive, but do not reuse a stale sync forever: a discovered node may still
 * be a non-root and only later win the election (S5: node3 hears node2 before
 * node2 loses node1).  Four 640ms waits allow several beacon periods, then a
 * fresh search re-learns the peer's current root role. */
#define ROOT_RESEL_DEFER_WAIT_ROUNDS (4U)
/* S6/S7 slow-path: an elected root periodically yields the root role for a
 * wide (cs_type=0) listen.  This breaks the stable dual-root state when the
 * two cold-start clocks are too far apart for the root's 1ms cs_type=3
 * neighbour search to hear the other root. */
#define ROOT_PROBE_BASE          (TIME_TO_TICKS(2560))   /* first probe: 2.56s after election */
#define ROOT_PROBE_JITTER        (TIME_TO_TICKS(1280))   /* 0..1.28s random phase */
#define ROOT_PROBE_MAX_DELAY     (TIME_TO_TICKS(20000))  /* exponential-backoff cap */
#define ROOT_PROBE_MIN_ROUNDS    (2U)                    /* 2x640ms minimum wide listen */
#define ROOT_PROBE_ROUND_MOD     (4U)                    /* id-based extra rounds to break a simultaneous probe */
#define ROOT_PROBE_ROUND_STEP    (2U)                    /* 1.28s margin > one 640ms search round */
ra_st  nw_st = NW_INIT;
bool has_join_network = FALSE;
u8  rootNodeId = 1;             /* running root id (multi-hop root re-election); init = NVM nodeId==1 */
static BOOL s_root_reselection_active = FALSE;
static BOOL s_root_probe_active = FALSE;   /* this WAIT_ROOT_RESEL is a root yield-probe */
static u8   s_root_probe_miss = 0;         /* failed probes, for exponential backoff */
static u8   s_root_resel_defer_rounds = 0; /* bounded defer wait within one scan attempt */
/* A non-root child that times out its smaller-ID father must not immediately
 * elect itself ahead of that father: the father may still be alive and have
 * just changed into the root role (S4: node3 loses node2 while node2 is
 * becoming root2).  keep the lost ID as a virtual smaller candidate for one
 * bounded defer window; expiry drops it so a truly dead parent cannot block
 * election forever.  node1 is the default root whose loss must be taken over
 * by the smallest survivor without waiting for it to come back. */
static u8   s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
static void nw_root_probe_resume_for_child(u8 childId);
fault_handler_st f_handler_st = NW_NORMAL;
tx_mac_buff_t pmsg_ctl_buff[TX_MAC_QUE_SIZE-1];

u32 gulNvNodeBasicInfoLoadFlag = 0;
/* Last radio frame in which the central scheduler ran.  The central update
 * must not be tied to sf==0: under AM load nw_access can enter a frame at a
 * later subframe, and skipping the whole 8-frame allocation period lets the
 * fixed backup take over even though the master is still alive. */
static u8 s_lastCentralAllocRf = 0xFFU;
#ifdef COEXIST_OPTI_EN
	coexist_cont_t coexist ={0};	
#endif


#ifdef ANTI_INTERFERE
typedef struct cnf_msg_ctl
{
	u32 node_map;
	u8  node_num;
	u8 retry[MAX_NODES_IN_SON];
}cnf_msg_ctl_t;

	static node_acc_info_t cached_join_cnf[MAX_NODES_IN_SON]={0};
	static cnf_msg_ctl_t cnf_msg_mon = {0};
	static u32 slave_acc_rand = 0;
#endif
#ifdef ZYNQ7035
    u8 trace_port = 1;
#else
    u8 trace_port = 0;
#endif
    extern void estab_router(u32 conn_map[], u8 src);
extern u32 getLogRefTimestamp();
extern void setLogRefTimestamp(u32 clock_master);

    nvm_node_basic_conf_t *nw_getNvmNodeBasicConf()
    {
        return &gst_nw_flash_mirror;
    }


    /// <summary>
    /// use to get the address of static variable nw_st 
    /// </summary>
    /// <returns>address of nw_st</returns>
      _NO_INSTRUMENT_  
    u32 get_nw_ra_addr()
    {
        return (u32)(&nw_st);
    }

    bool central_node;
    bool initial_node;
    bool w_sf7_timing = false;
    u8 appointed_fater_id = UNASSIGNED_NODE_ID;
    extern OSAL_QUEUE l1cQ;
    u8 temp_node_id[6] = { 0 };
    static u8 node_id = 0x01;
      _NO_INSTRUMENT_  
    u8 get_current_id()
    {
        return node_id;
    }

    //to create a nodeid for resolution process
    void create_resolution_id(void)
    {
        u32 t1 = rand();
        u32 t2 = rand();
        *(u32*)temp_node_id = t1;
        *(u16*)(temp_node_id + 4) = t2;
    }
    extern topo_t  topo;
    /*! Timer defination */
    static OSAL_TIMER         w_join_nw_cnf_tmr;
    static OSAL_TIMER         node_search_tmr;
    static OSAL_TIMER         beacon_recv_tmr;
    static OSAL_TIMER         bea_mon_tmr;
    static OSAL_TIMER         select_father_tmr;
    static OSAL_TIMER         flash_mirror_mon_tmr;   
    static OSAL_TIMER         root_probe_tmr;
    //OSAL_TIMER         w_acc_timing_tmr;
#ifdef PS_TEST    
    OSAL_TIMER         sim_msg_tmr;
#endif
    u32 global1 = 0;
    u32 global2 = 0;

    //timer defintion
    static nw_tmr_t reg_tmr[] = {
        {&w_join_nw_cnf_tmr,"wait nw confirm\0",nw_timer_dispos_entry,NW_W_JOIN_CONF_TIMER_ID,JOIN_NW_DURA,0 },
        {&node_search_tmr, "find network\0", nw_timer_dispos_entry, NW_NODE_SEARCH_TIMER_ID, NODE_SEARCH_TMR_DURA,0/* NODE_SEARCH_TMR_DURA*/},
        {&beacon_recv_tmr, "recv beacons\0", nw_timer_dispos_entry, NW_RECV_BEACON_TIMER_ID, NODE_RECV_BEACON_TMR_DURA, 0},
        //{&w_acc_timing_tmr, "acc timing\0", nw_timer_dispos_entry, NW_W_ACC_TIMING_TIMER_ID, 30, 0},
#ifdef PS_TEST
        {&sim_msg_tmr,"test timer\0",nw_test_timer_dispos_entry,NW_SIM_MSG_TIMER_ID,100,0},
#endif
#ifndef ANTI_INTERFERE
        {&bea_mon_tmr,"beacon monitor\0",nw_timer_dispos_entry,NW_BEA_MON_TIMER_ID,BEACON_LIFECYCLE_DURA,0},
#endif        
        {&select_father_tmr,"sel new father\0",nw_timer_dispos_entry,NW_FATHER_DECISIVE_TIMER_ID,WAIT_NEW_FATHER_ACK_DURA,0},
        {&flash_mirror_mon_tmr,"NVM data update\0",nw_timer_dispos_entry,NW_FLASH_MIRROR_MON_TIMER_ID,TIME_TO_TICKS(10*1000),0},
        {&root_probe_tmr,"root probe\0",nw_timer_dispos_entry,NW_ROOT_PROBE_TIMER_ID,ROOT_PROBE_BASE,0},
        {NULL,"no timer\0",NULL,0,0,0},
    };


#define GET_NODE_INFO_PTR(stname) (&nodeInfosBase.stname)

#define INSERT_NEW_BEA_INFO(beaid,beainfo)  \
    {        \
        bea_mon_list* temp = (bea_mon_list*)(beainfo);\
        temp->elem.beaconid = beaid;\
        temp->elem.life_cycle_abort = osalTimeGet() + BEACON_LIFECYCLE_DURA;\
        temp->elem.status = true;\
        temp->elem.update_count = 0;\
        temp->next = bea_lst;\
        bea_lst = temp;\
    }

    u32 get_bea_mon_dura(void);

    /* Any valid beacon renews the whole lease.  update_count is kept only as
     * a diagnostic window counter; it must never delay renewal across a role
     * change or a gap in beacon reception. */
    static void nw_beacon_monitor_touch(bea_elem_t* elem)
    {
        u32 curr_ticks;

        if ((elem == NULL) || !elem->status)
            return;

        curr_ticks = osalTimeGet();
        elem->life_cycle_abort = curr_ticks + BEACON_LIFECYCLE_DURA;
        if (++elem->update_count >= BEA_RECVS_COUNTS_PER_CYCLE)
            elem->update_count = 0;
#ifdef ANTI_INTERFERE
        bea_mon_ticks = curr_ticks + get_bea_mon_dura();
#endif
    }

    /* Monitors describe liveness inside one root/clock epoch.  Stop judging
     * deadlines while the node is searching or changing role. */
    static void nw_beacon_monitor_suspend(void)
    {
#ifndef ANTI_INTERFERE
        osalTimerDeactivatee(&bea_mon_tmr);
#else
        bea_mon_ticks = 0;
#endif
    }

    static BOOL nw_local_is_root(void)
    {
        localNodeInfos_t* local = get_local_node_infos();

        return (BOOL)((local->layer == 1U) &&
                      (local->role == CENTRA_NODE) &&
                      (local->fatherNodeId == UNASSIGNED_NODE_ID));
    }

    /* Rebuild the whole monitor table for the new root/clock epoch from the
     * neighbours that are live in the direct neighbour map, and arm one fresh
     * lease window.  This both drops stale old-epoch deadlines and avoids a
     * blind interval waiting for the first beacon to recreate the table. */
    static void nw_beacon_monitor_rebuild(void)
    {
        neighborList_t* nListPtr = get_neighbour_list();
        topo_t* topoPtr = get_topology();
        u32 idMap = nListPtr->nListFor1HopMap;
        u8 father = get_own_father_node();
        u8 myId = get_own_node_id();
        u8 i;

        nw_beacon_monitor_suspend();
        release_bea_list();

        /* topo.connectMap[self] is this node's authoritative one-hop/online
         * child set (also used by get_ps_status and applications).  Re-sync it
         * with the live neighbour map when entering the new root epoch. */
        if ((myId >= 1) && (myId <= MAX_NODE_NUM))
            topoPtr->connectMap[myId - 1] = nListPtr->nListFor1HopMap;

        if ((father >= 1) && (father <= MAX_NODE_NUM) &&
            (nw_st == NW_BE_RUNNING))
            idMap |= (1UL << (father - 1));
#ifdef ANTI_INTERFERE
        if ((nw_st == NW_BE_RUNNING) && !nw_local_is_root() &&
            (father >= 1) && (father <= MAX_NODE_NUM))
            idMap &= (1UL << (father - 1));
#endif

        for (i = 0; i < MAX_NODE_NUM; i++)
        {
            void* bea_mon = NULL;
            u32 status;
            if ((idMap & (1UL << i)) == 0)
                continue;
            status = osalBlockGetApi(&bea_mon, SDU_BLOCK, sizeof(bea_mon_list),
                                     0, __func__, __LINE__);
            if ((TX_SUCCESS == status) && (TX_NULL != bea_mon))
            {
                INSERT_NEW_BEA_INFO(i + 1, bea_mon);
            }
            else
            {
                plLog(ERR, "MeshSync: rebuild monitor for node %d failed (%u)\n",
                      i + 1, status);
                break;
            }
        }

        if (bea_lst != NULL)
        {
            u32 t = get_bea_mon_dura();
#ifndef ANTI_INTERFERE
            u32 s = TMR_MIN_TIME;
            NW_RUN_TIMER(bea_mon_tmr, t < s ? s : t);
#else
            bea_mon_ticks = osalTimeGet() + t;
#endif
        }
    }

    /// <summary>b-
    ///  to get the current node's father ID
    /// </summary>
    /// <param name=""></param>
    /// <returns>node's id</returns>
    u8 get_father_id(void)
    {
        u8 id = UNASSIGNED_NODE_ID;
#ifndef PS_TEST
        if (osalSemPend(&topo_sem))
#endif
        {
            id = GET_NODE_INFO_PTR(topo)->fatherNodeId[get_own_node_id()-1];
        }
#ifndef PS_TEST
        osalSemPost(&topo_sem);
#endif
        return id;
    }

    /// <summary>
    ///  currently not supported due to  new access process
    /// </summary>
    /// <param name="msgbody"></param>
/*    void nw_preamble_rx_hdl(L1C_NW_PREAMBLE_RX_IND_MSG_S* msgbody)
    {
        if (central_node)
        {
            //TODO: produce RAR message(msg2),and create NW_L1C_RAR_IND msg to L1C.
            u8 num = 1;
            NW_L1C_RAR_IND_MSG_S* prar = NULL;
            acc_msg2_t* acc_msg2 = NW_MALLOC(sizeof(acc_msg2_t) + num * sizeof(NW_L1C_RAR_IND_MSG_S));
            if (acc_msg2)
            {
                prar = acc_msg2->prar;
                acc_msg2->detect_nodeid = get_current_id();
                acc_msg2->num_of_premble = num;
                prar->temp_nodeid = 0;
            }
            else
                NW_ASSERT(0);
            //to contuct msg and send to L1C
            msg_head_struct_t *msg = NW_MALLOC(sizeof(msg_head_struct_t));
            if (msg == NULL)
                NW_ASSERT(0);
            else {
                msg->dstId = L1C_TASK_ID;
                msg->srcId = NW_TASK_ID;
                msg->msgBody = (u32*)acc_msg2;
                msg->msgId = NW_L1C_RAR_IND;
                msg->length = sizeof(sizeof(acc_msg2_t) + num * sizeof(NW_L1C_RAR_IND_MSG_S));
                osalQueuePost(&l1cQ, msg);
            }
        }
        else {
            //to get current node's father ID.
            u8 num = 1;
            acc_msg1_t* msg = NW_MALLOC(sizeof(acc_msg1_t) + num*sizeof(L1C_NW_PREAMBLE_RX_IND_MSG_S));
            if (msg)
            {
                msg->amount = 1;
                msg->nexthopId = get_father_id();
                msg->detect_nodeid = get_current_id();  //which node receives this premble random request.
                memcpy(msg->info, msgbody, sizeof(msgbody));
                //write to control msg bitmap
                put_ctlmsg_inbuff(NW_JOIN_IN_NW_REQUEST, msg, sizeof(acc_msg1_t) + num * sizeof(L1C_NW_PREAMBLE_RX_IND_MSG_S));
            }
        }
    }

    /// <summary>
    ///  nw dispose for a random access request receive.
    /// </summary>
    /// <param name="msgbody">access message</param>
    void nw_random_access_recv_hdl(acc_msg1_t* msgbody)
    {
        if (central_node)
        {

        }
        else {
            //to get current node's father ID.
            msgbody->nexthopId = get_father_id();
            //write to control msg bitmap
            put_ctlmsg_inbuff(NW_JOIN_IN_NW_REQUEST, msgbody, sizeof(acc_msg1_t)+(msgbody->amount)*sizeof(L1C_NW_PREAMBLE_RX_IND_MSG_S));
        }
    }
*/
    /// <summary>
    /// to dispose random aceess message in NW layer.
    /// </summary>
    /// <param name="msgBody"></param>
    void nw_random_access_respone_recv_hdl(RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S* msgBody)
    {
        //judge whether NCS is for local node or else.
        if (central_node)   
        {
        }
        else {
            if (msgBody->nexthopid == get_current_id()
                && !central_node) //arrive at the nexthop id
            {
                //check route table for the next hop id.
                u8 nexthop = 0;
                if ((nexthop = find_nexthop(msgBody->fatherNodeId)) != UNASSIGNED_NODE_ID)
                {
                    msgBody->nexthopid = nexthop;
                    put_ctlmsg_inbuff(NW_RANDOM_ACCESS_REQUEST, msgBody, (msgBody->length) + sizeof(RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S));
                }
                else
                {
                    //TODO: find bakup route or alarm
                    plLog(ERR, "no router\n");
                }
            }
        }
    }

    /// <summary>
    /// to dispose the join network request message
    /// </summary>
    /// <param name="msgbody">payload</param>
    /// nwSduIndMsg_t
    void nw_join_nw_request_recv_hdl(nwSduIndMsg_t* msg)
    {
        NW_JOIN_IN_NW_REQUEST_MSG_S* msgbody = (NW_JOIN_IN_NW_REQUEST_MSG_S *) (msg->aucData + 1);  //1:meas: message type size
        sf_schdl_t(*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);  //update the rx sf action
        //topo_t* topoPtr = get_topology();
        u8 myNodeId = get_own_node_id(); //
        //u32 len = 0;
#ifdef ANTI_INTERFERE
        if(get_networkId() != (u8)msgbody->network_id)
            return;
#endif
#ifdef WHITE_LIST_ENABLE
        u8 i,j;
        u8 flag = 0;
        for(i=0;i<MAX_NODE_NUM;i++)
        {
            flag = 0;
            for(j = 0; j<MAC_ADDR_LEN; j++)
            {
                if(msgbody->acc_node_addr[j] != whiteList[i][j])
                {
                    flag = 1;
                    break;
                }
            }
            
            if(flag == 0)
                break;
        }

        if(flag == 1)
            return;
#endif      

        /* A root probe temporarily turns an elected root into a wide-listen
         * searcher (WAIT_ROOT_RESEL/layer0).  If a child's msg3 reaches that
         * listener, this root is still needed: abort the probe, restore the
         * owner/root schedule before touching the receive-slot table below,
         * and let the normal state/layer checks accept this same msg3. */
        if ((myNodeId == msgbody->relay_father_node_id) &&
            (msgbody->temp_id >= 1U) && (msgbody->temp_id <= MAX_NODE_NUM))
            nw_root_probe_resume_for_child(msgbody->temp_id);

        sfSchdlPtr[msgbody->temp_id - 1][0].action = SF_RX_BEACON;  //don't detect pss again, only rx beacon        
        // BUGFIX: do NOT write sf1 here. In NW_MESH (NW_MESH_SF0_NUM==1) sf1 is the
        // control subframe owned by rg_sf1_ctrl_role(), not the child beacon. Writing
        // SF_RX_BEACON overwrote the center's own control cell (sf1) and corrupted it.

        //only the expected node could dispose this message.
        if (myNodeId == msgbody->relay_father_node_id)
        {
            /* A node may relay only after it has joined successfully, and a
             * node at the configured maximum layer must not extend the chain. */
            if (((nw_st != NW_BE_RUNNING) && (nw_st != NW_CENTRAL_SENDING_BEACON)) ||
                (get_local_node_infos()->layer == 0U) ||
                ((u32)get_local_node_infos()->layer >= (u32)NW_MESH_MAX_LAYER))
            {
                plLog(INF, "MeshSync: reject msg3 child=%d local state=%d layer=%d maxLayer=%d\n",
                      msgbody->temp_id, nw_st, get_local_node_infos()->layer, NW_MESH_MAX_LAYER);
                return;
            }

            //get TA from neighbour list
            neighborList_t* pNeighborList;
            nNodefor1Hop_t* pNodefor1Hop;
            u32              nListFor1hopMap;
            s16              ta = 0;
            pNeighborList = get_neighbour_list();
            //map for 1hop neighbor node
            nListFor1hopMap = pNeighborList->nListFor1HopMap;

            //nodeId is in 1hop neighbor list
            if ((nListFor1hopMap & (1L << (msgbody->temp_id - 1)))) {
                pNodefor1Hop = &pNeighborList->node1Hop[msgbody->temp_id - 1];
                ta = pNodefor1Hop->rxWinStart;
                plLog(INF, "nw_join_nw_request_recv_hdl-temp_id-ta %d,%d\n", msgbody->temp_id, ta);
                plLog(INF, "MeshSync: recv msg3 child=%d rxWinStart=%d ta_half=%d\n",
                      msgbody->temp_id, ta, ta/2);
#ifdef	ANTI_INTERFERE		
				cached_join_cnf[msgbody->temp_id - 1].ta = ta/2;
				cached_join_cnf[msgbody->temp_id - 1].nodeid = msgbody->temp_id;
				cached_join_cnf[msgbody->temp_id - 1].relay_father_id = myNodeId;
				cached_join_cnf[msgbody->temp_id - 1].rand_value = msgbody->rand_value;
				cached_join_cnf[msgbody->temp_id - 1].father_ta_adj = get_local_node_infos()->txTaAdj;
				cached_join_cnf[msgbody->temp_id - 1].father_clock_rank = get_local_node_infos()->layer;
				memcpy(cached_join_cnf[msgbody->temp_id -1].acc_node_addr,msgbody->acc_node_addr,MAC_ADDR_LEN);
				cnf_msg_mon.node_map |= 1<<(msgbody->temp_id-1);
				cnf_msg_mon.retry[msgbody->temp_id-1] = 0;
				cnf_msg_mon.node_num++;
				plLog(INF, "Acc rand %d\n", msgbody->rand_value);
#endif
            }
            else
            {
                plLog(ERR, " TA data lost 0x%x  0x%x\n", nListFor1hopMap, msgbody->temp_id);
   //             NW_ASSERT(0);
            }
#ifdef  ANTI_INTERFERE
            //to dispose the interfere elements
            intf_dec_joinNwReq_handle(msgbody->temp_id,msgbody->bw,msgbody->chan,msgbody->mcs,msgbody->prbMask);
#endif
            update_rcvWindow_sendMsg2(msgbody->temp_id,ta/2); 
#ifndef ANTI_INTERFERE
			//send MSG2 
				//constuct the join_nw_conf message.
			u16 len = CTRL_MSG_SIZE(RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S);
			if(MAX_SDU_SIZE < len)
			{
				plLog(ERR, "size too big");
				return;
			}
			u32 status;
			u8* ppmsgbody = NULL;
			status = osalBlockGetApi((void **)&ppmsgbody, SDU_BLOCK, sizeof(ctrl_msg_t) + sizeof(RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S), 0, __func__,__LINE__);
			if (status != TX_SUCCESS)
			{
				plLog(ERR, "memory apply failed");
				return;
			}
			ctrl_msg_t* sdubody = (ctrl_msg_t*) ppmsgbody;

			RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S* conf_msg = (RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S* )(sdubody->msgbody);
			sdubody->msg_type = NW_JOIN_IN_NW_CONFIRM;
			if (conf_msg)
			{
				memcpy(conf_msg->acc_node_addr, msgbody->acc_node_addr, MAC_ADDR_LEN);
				conf_msg->nodeid = msgbody->temp_id;
				//currently P2P network, father id equals relay_father_id
				//however field:relay_father_id should be reserved for further multi_hops network.
				conf_msg->relay_father_id = myNodeId;
				conf_msg->ta = (s16)(ta/2);    //get it from TA_REPORT
				conf_msg->father_ta_adj = get_local_node_infos()->txTaAdj;    //multi-hop: father's cumulated TA to centra
				conf_msg->father_clock_rank = get_local_node_infos()->layer;  //multi-hop: father's layer (root=1, +1 per hop)
				plLog(INF, "MeshSync: pack msg2 child=%d myTa=%d myLayer=%d\n",
				      msgbody->temp_id, get_local_node_infos()->txTaAdj, get_local_node_infos()->layer);
				memcpy(conf_msg->acc_node_addr,msgbody->acc_node_addr,MAC_ADDR_LEN);
				//conf_msg->master_clk = getLogRefTimestamp();//osalTimeGet();
				//conf_msg->offset = 0;
				conf_msg->rand_value= msgbody->rand_value;
                plLog(INF, "requst recv sendMsg :%d, nodeid :%d", conf_msg->ta, sdubody->msg_type);
				plLog(ERR, "send conf_msg rand_value:%d,master_clk:%d", conf_msg->rand_value,conf_msg->master_clk);
				
				len = CTRL_MSG_SIZE(RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S); 
				put_ctlmsg_inbuff(NW_JOIN_IN_NW_CONFIRM, sdubody, len);
				get_local_node_infos()->ctrlDataTxByte += len; //update
				get_local_node_infos()->ctrlDataClear = 0;
				/* multi-hop: a node that admits a child becomes a relay (PROXY) */
				if (get_own_node_role() == LEAF_NODE)
				{
					set_own_node_role(PROXY_NODE);
					plLog(INF, "MeshSync: node %d upgraded LEAF->PROXY\n", myNodeId);
				}
				#ifdef DYN_SF_SCHDL
                ctrlSfNum++;
                #endif
			}
#endif
        }
#ifdef COEXIST_OPTI_EN
		//get sync IEs with root MASTER
		if(msgbody->valid)
		{
			coexist.fram_offset = s6_to_s8(msgbody->fram_offset);
			coexist.offset_in_frame = s20_to_s32(msgbody->offset_in_frame);
			plLog(INF,"coexist:decode msg3  0x%x timing 0x%x orgin %d ,timing %d",msgbody->fram_offset,msgbody->offset_in_frame ,coexist.fram_offset,coexist.offset_in_frame);			
		}
#endif
		add_to_beacon_monitor_list((u8)msgbody->temp_id);
            
   }

    /// <summary>
    ///   join network confirm message dispose 
    /// </summary>
    /// <param name="msg">message payloads from peer nodes</param>
    //extern int ps_SendMsg(u16 src, u16 msgID, u16 dst, u32* msgBodyPtr, u16 len);
    /* A join confirm is accepted only when it is the response from the father
     * selected for this attempt and its layer agrees with the father's clock
     * path currently known from beacons. */
    static BOOL mesh_confirm_parent_is_valid(u8 fatherNode, u8 fatherRank)
    {
        s8 knownRank;

        if ((fatherNode == UNASSIGNED_NODE_ID) ||
            (fatherNode != appointed_fater_id))
            return FALSE;
        if ((fatherRank == 0U) || ((u32)fatherRank >= (u32)NW_MESH_MAX_LAYER))
            return FALSE;

        knownRank = cal_clk_rank(fatherNode);
        if ((knownRank < 0) || ((u8)(knownRank + 1) != fatherRank))
            return FALSE;
        return TRUE;
    }

    void nw_join_nw_conf_recv_hdl(nwSduIndMsg_t* msg)
    {
        u8 fatherNode = (u8)(msg->stMacRxhdr.srcID & 0xff);
        BOOL join_cnf_accepted = FALSE;
#ifndef ANTI_INTERFERE
        RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S* msgbody = (RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S *)(msg->aucData + 1); //1:meas: message type size
#else
        RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_V2_S* msgbody = (RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_V2_S *)(msg->aucData + 1); //1:meas: message type size
#endif
#ifdef ANTI_INTERFERE
        if(msgbody->networkId != get_networkId())
			return;
#endif		

        if (NW_W_JOIN_IN_NW_CNF != nw_st)
            return;

#ifndef ANTI_INTERFERE        
        if (0 != memcmp(msgbody->acc_node_addr, get_own_mac_address(), MAC_ADDR_LEN))
            return;   /* a confirm for another node must not affect our timer */

        plLog(INF, "ready to update TA\r\n");
        plLog(INF, "receive conf_msg rand_value:%d,TA:%d,log clock changed,old:%d,master_clk:%d", msgbody->rand_value,msgbody->ta,getLogRefTimestamp(),msgbody->master_clk);
        plLog(INF, "MeshSync: rcv msg2 father=%d father_ta_adj=%d father_rank=%d ta=%d\n",
              fatherNode, msgbody->father_ta_adj, msgbody->father_clock_rank, msgbody->ta);

        if (!mesh_confirm_parent_is_valid(fatherNode, msgbody->father_clock_rank))
        {
            plLog(ERR, "MeshSync: reject msg2 father=%d rank=%d (selected=%d knownRank=%d)\n",
                  fatherNode, msgbody->father_clock_rank, appointed_fater_id, cal_clk_rank(fatherNode));
            return;
        }

        /* Only advance the join state after the reference clock has actually
         * been updated. */
        if (update_ReferenceClock_rcvMsg2(msgbody->ta, msgbody->father_ta_adj, msgbody->father_clock_rank))
        {
            setLogRefTimestamp(msgbody->master_clk + msgbody->offset);
            plLog(INF, "SEND TA to LIC\r\n");
            set_own_father_node(fatherNode);
            nw_st = NW_W_UPDATE_RECV_WIN_MSG2;
            //to stop timer.
            osalTimerDeactivatee(&w_join_nw_cnf_tmr);
            add_to_beacon_monitor_list(fatherNode);
            join_cnf_accepted = TRUE;
        }
        else
        {
            plLog(ERR, "MeshSync: update ref clk from msg2 failed, stay waiting\n");
        }
#else
			u8 i = 0;
			BOOL find_cnf = FALSE;
			node_acc_info_t* acc = NULL;
		   	if(msgbody->node_num)
		   	{
		       //check slave's own addr or its acc_rand to assure itself join confirm message
		       	for(i=0;i<msgbody->node_num;i++)
		       	{
		       		acc = &msgbody->acc_info[i];
					if (0 == memcmp(acc->acc_node_addr, get_own_mac_address(), MAC_ADDR_LEN)
						&& acc->rand_value == slave_acc_rand)
					{
						find_cnf = TRUE;
                		plLog(INF, "ready to update TA\r\n");
						plLog(INF, "receive conf_msg rand_value:%d,TA:%d,log clock changed,old:%d,master_clk:%d", acc->rand_value,acc->ta,getLogRefTimestamp(),msgbody->master_clk);
						plLog(INF, "MeshSync: rcv msg2 father=%d father_ta_adj=%d father_rank=%d ta=%d\n",
						      fatherNode, acc->father_ta_adj, acc->father_clock_rank, acc->ta);

                           if (!mesh_confirm_parent_is_valid(fatherNode, acc->father_clock_rank))
			            {
			                plLog(ERR, "MeshSync: reject msg2 father=%d rank=%d (selected=%d knownRank=%d)\n",
			                      fatherNode, acc->father_clock_rank, appointed_fater_id, cal_clk_rank(fatherNode));
			                break;
			            }

                        if (update_ReferenceClock_rcvMsg2(acc->ta, acc->father_ta_adj, acc->father_clock_rank))
                		{
                            setLogRefTimestamp(msgbody->master_clk + msgbody->offset);
                    		plLog(INF, "SEND TA to LIC\r\n");
                            set_own_father_node(fatherNode);
                            nw_st = NW_W_UPDATE_RECV_WIN_MSG2;
                            //to stop timer.
                            osalTimerDeactivatee(&w_join_nw_cnf_tmr);
                            join_cnf_accepted = TRUE;
#ifdef COEXIST_OPTI_EN
							//aovid of not receiving beacon duo to adjust timing, then took this join network cnf as the first beacon recved.
					            bea_elem_t* elem = find_bea_info(fatherNode);
					            if (elem && elem->status == true)
					            {
					                nw_beacon_monitor_touch(elem);
					            }
					            else if (elem == NULL)
					            {
					                //to create bea monitor in lists
					                void* bea_mon = NULL;
					                u32 status = osalBlockGetApi((void**)&bea_mon, SDU_BLOCK, sizeof(bea_mon_list), 0, __func__,__LINE__);
					                if ((TX_SUCCESS == status) && (TX_NULL != bea_mon))
					                {
					                    plLog(INF, "create bea monitor in lists:%u",fatherNode);
					                    status = TX_TRUE;
					                    INSERT_NEW_BEA_INFO(fatherNode, bea_mon);
					                }
				                else
				                {
				                    plLog(FATAL, "osalByteGet msgBuffPool status:%u", status);
				                    status = TX_FALSE;
				                    return;
				                }
				            }
							else
							{
								 plLog(ERR, "NOT create monitor list\r\n");
							}
#endif
                		}
                		else
                		{
                            plLog(ERR, "MeshSync: update ref clk from msg2 failed, stay waiting\n");
                		}
						break;
					}
					
		       	}
				if(!find_cnf)
				{
					plLog(INF, "not find itself confirm message in body\r\n");
				}
		   	}
		   	else
		   	{
		       	plLog(INF, "actually no join cnf message\r\n");
		   }
#endif
        if (join_cnf_accepted)
        {
            extern  u8 search_count;
            extern  u8  join_cnf_count;
            search_count = 0;
            join_cnf_count = 0;
            has_join_network = TRUE;
#ifdef COEXIST_OPTI_EN
			sync_with_root_clk();
#endif
        }
    }

    extern OSAL_SEMAPHORE tx_mac_buff_sem;
    /// <summary>
    /// put controle message into the queue,and TX_MAC would sent it to the expected buffer.
    /// </summary>
    /// <param name=""></param>
    /// <param name="msg"></param>
    /// <param name="size"></param>
    /// TODO: need to make clear the structure and interface with TX_MAC.
    void put_ctlmsg_inbuff(nw_sdu_type_t msgid, void * msg, u16 size)
    {
        tx_mac_buff_t* buff = NULL;
        u16 msgLen;
#ifndef WIN32
        u8 *pIntegrityKey;
        u32 integrityCount;     
        //u8 strWin[512];
        IntegrityCommand  integrityCmd;
#endif
        if ((msg == NULL) || (size == 0))
        {
            plLog(ERR, "invalid argument\r\n");
            return;
        }
        
        if(msgid == NW_JOIN_IN_NW_REQUEST)
        {
            GET_TX_QUE_ARRY(NW_CONFIG_AND_MAGEMENT, buff);   //join_in_req & beacon is on same buff.
        }
        else
        {
            GET_TX_QUE_ARRY(msgid, buff);      //other ctrl signalling msg
        }
#ifndef WIN32    
        //integrity proctect
        if(0){//cipherMode != 0){
            pIntegrityKey = get_integirty_key();
            integrityCount = get_integirty_count();
            SetKey(AES, 1, (unsigned char*)pIntegrityKey, 16);
            integrity_cfg(&integrityCmd, (unsigned int *)msg, (unsigned int *)integrityResult,size,AES, 1,1,5,integrityCount);
            CalculateIntegirtyEIA2_HW(&integrityCmd, 1);


            memcpy((u8*)msg+size,integrityResult,4);

            msgLen = size + 4;
        }else{
#endif
            msgLen = size;
#ifndef WIN32        
        }
#endif
        
        //wait for semaphore to set data.
        if (TX_SUCCESS == osalSemPend(&tx_mac_buff_sem))
        {
            if ((buff->valid) && (buff->sdu != TX_NULL))  //if still valid then need to release the old data
            {
                osalBlockPutApi(buff->sdu,__func__,__LINE__);
            }
            SET_DATA_IN_MAC_QUE(buff, msg, msgLen);
        }
        osalSemPost(&tx_mac_buff_sem);
    }

    /// <summary>
    ///  to get 
    /// </summary>
    /// <param name="">ptr: the buff address</param>
    /// <returns>TX_SUCCES ==0 :able to visit tx_mac_buff</returns>
    ///          OTHER failed
      _NO_INSTRUMENT_  
    u32 get_mac_buff(void** ptr)
    {
        *ptr = (void*)pmsg_ctl_buff;
        return osalSemPend(&tx_mac_buff_sem);
    }

    /// <summary>
    /// to release the control of TX_MAC_BUFFER
    /// </summary>
    /// <param name=""></param>
      _NO_INSTRUMENT_  
    void reset_mac_buff(void)
    {
        osalSemPost(&tx_mac_buff_sem);
    }
/*  currently no need to implement belowing 2 funs
    void create_msg1(void)
    {

    }

    void create_RAR_msg(void)
    {

    }
*/

    /// <summary>
    /// in current design ,this msg3 is the first messge,that nodes send to network
    /// for joining the network. actually its payload is message:JOIN_NW_REQUEST.
    /// not start w_join_cnf_tmr ,it will be started when it nearly to reach its sending timing.
    /// </summary>
    /// <param name="father_id">the node to which this message sent</param>
    s8 create_send_msg3(u8 father_id)
    {
        u8 num = 0;
        static u8 seq =0;
#ifndef ANTI_INTERFERE
        u8 i = 0;
        u8 idlist[32] = { 0 };
        node_meas_t* node_meas = NULL;
        num = collect_nodeid_from_map(nodeInfosBase.nList.nListFor1HopMap, idlist);
        u16 len = CTRL_MSG_SIZE(NW_JOIN_IN_NW_REQUEST_MSG_S) + num * sizeof(meas_item_t);
#else
        u16 len = CTRL_MSG_SIZE(NW_JOIN_IN_NW_REQUEST_MSG_S);
#endif
        if(MAX_SDU_SIZE < len)
        {
            plLog(ERR, "SIZE too big %s",__FUNCTION__);
            return NW_ERR;
        }
        u32 status;
        u8* ppmsgbody = NULL;
        status = osalBlockGetApi((void **)&ppmsgbody, SDU_BLOCK, sizeof(ctrl_msg_t) + sizeof(NW_JOIN_IN_NW_REQUEST_MSG_S) + 1, 0, __func__,__LINE__);
        if (status)
        {
            plLog(ERR, "%s, sduPool alloc failed. \n", __func__);
            return NW_ERR;
        }
        ctrl_msg_t* ctrl_msg = (ctrl_msg_t*)ppmsgbody;
        ctrl_msg->msg_type = NW_JOIN_IN_NW_REQUEST;
        NW_JOIN_IN_NW_REQUEST_MSG_S* req_msg = (NW_JOIN_IN_NW_REQUEST_MSG_S *)ctrl_msg->msgbody;
        if (req_msg)
        {
            memcpy(req_msg->acc_node_addr, get_own_mac_address(), MAC_ADDR_LEN);
            req_msg->acc_seq = seq++;
#ifdef ANTI_INTERFERE           
            req_msg->network_id = get_networkId();
#endif
            req_msg->tempfatherNodeId = father_id;
            req_msg->relay_father_node_id = father_id;
            req_msg->temp_id = get_own_node_id();
			req_msg->rand_value = getLogRefTimestamp();//osalTimeGet();  //need to change to 1ms units.
#ifdef ANTI_INTERFERE
			slave_acc_rand = req_msg->rand_value;
#endif			
			plLog(INF, "request rand value %d",req_msg->rand_value);
#ifndef ANTI_INTERFERE          
            //according to design , mesurements of neighbors should involed in this message
            //howerver considering this message is mainly for uplink sync purpose, so the message body
            //should be short without measuerments information.
            req_msg->neighbor_num = num;
            node_meas = req_msg->meas;
            for (i = 0; i < num; i++)
            {
                node_meas->node_id = idlist[i];
#define MEMENT_ITEM_SET(data,ptr)  \
        ((node_meas_t*)ptr)->item.rssi = data.rssiN2L; \
        ((node_meas_t*)ptr)->item.snr =  (s8)data.snrN2L; \
        ((node_meas_t*)ptr)->item.cqi =  data.cqiN2L;

                MEMENT_ITEM_SET(GET_ELEMETARRY_FROM_NODEINFO(nList, node1Hop, idlist[i] - 1), node_meas);
                node_meas++;
            }
#else
         //start to collect local node's interfere infos around.
         intfParamInfos_t* intpara = get_intf_param_infos();
         intfDecRlt_t * rxIntfDecRlt = &intpara->rxIntfDecRlt;
         req_msg->bw = rxIntfDecRlt->bw;
         req_msg->chan = rxIntfDecRlt->chan;
         req_msg->mcs = rxIntfDecRlt->mcs;
         memcpy(req_msg->prbMask,rxIntfDecRlt->prbMask,sizeof(rxIntfDecRlt->prbMask));
#endif 
#ifdef COEXIST_OPTI_EN
		 {
		 	req_msg->valid = 1;
	     	req_msg->fram_offset = s8_to_s6(coexist.fram_offset);
	     	req_msg->offset_in_frame = s32_to_s20(coexist.offset_in_frame);
		 	plLog(INF,"coexist:creat msg3  0x%x timing 0x%x orgin %d ,timing %d",req_msg->fram_offset,req_msg->offset_in_frame ,coexist.fram_offset,coexist.offset_in_frame);
		 }
#endif
       	 put_ctlmsg_inbuff(NW_JOIN_IN_NW_REQUEST, ctrl_msg, CTRL_MSG_SIZE(NW_JOIN_IN_NW_REQUEST_MSG_S)+ num * sizeof(meas_item_t));
        }
        return NW_OK;
    }
    /// <summary>
    ///   this msg is sent to NW,which need to construct the MSG3 upon RAR info.
    ///   and deliver the MSG3 body,and TA to L1C for the following MSG3 sending event.
    /// </summary>
    /// <param name="msg">contains the TA ,sending frame of MSG3</param>
      _NO_INSTRUMENT_  
    /*void l1c_nw_rar_recv_hdl(L1C_NW_RAR_IND_MSG_S* msg)
    {
        //curr node is the target one (the accessing node)
        u8* node = NULL;
        node = &GET_ELEMENT_FROM_NODEINFO(localNodeInfos, nodeId);
        *(node)= msg->temp_nodeid;
        //create RAR msg to L1C.
        create_send_msg3(*node);
    }*/

    /// <summary>
    /// collect nodeid LIST.
    /// </summary>
    /// <param name="map"></param>
    /// <param name="idlist"></param>
    /// <returns></returns>
    u8 collect_nodeid_from_map(u32 map, u8* idlist)
    {
        u32 temp = map;
        u8 i = 0;
        u8 n = 0;
        u8 m = 0;
        while (temp != 0)
        {
            i += temp & 0x01;
            if (temp & 0x01)
            {
                i += 1;
                idlist[m++] = n + 1;
            }
            temp = temp >>1;
            n++;
        }
        return m;
    }
    //void rand_access_request_recv_hdl(RX_NW_RANDOM_ACCESS_REQUEST_RX_MSG_S* msgbody
#define REGS_NUM   (4)
#define SLOTS_IN_FRAME (10)
#define SFO_BIT   (1<<0)
    typedef struct res_pos
    {
        u8 reg;  //the region on which the resource assigned.
        u8 sub_reg; //marked from 0 to 7.
        u8 pos;    //the pos in the reg.
    }res_pos_t;
#define RES_CPY(addr,reg1,sub_reg1,pos1) \
do \
{   \
    addr->reg = reg1;\
    addr->sub_reg = sub_reg1;\
    addr->pos = pos1;\
}while (0);
    /// <summary>
    /// to find the available resouce for SF0
    /// </summary>
    /// <param name="type"></param>
    /// <param name="res"></param>
    /// <returns></returns>
    u8 beacon_res_sche(res_type type, res_pos_t * res)
    {
        u8 pos = 0;
        sfIndMap_t psfmap = { 0 };
        u8** ptr = NULL;
        memcpy(psfmap,&GET_ELEMENT_FROM_NODEINFO(localNodeInfos, allocatedSfMap),sizeof(sfIndMap_t));
        if (MSG3_RES == type)
        {
            //get first unused slot from the maps
            for (u8 m = 0; m < REGS_NUM; m++)
                for (u8 n = 0; n < SLOTS_IN_FRAME; n++)
                {
                    if ((psfmap[m][n] & (1 << (pos % 8))) == 0)
                    {
                        RES_CPY(res, m, pos / SLOTS_IN_FRAME, pos);
                        ptr = (u8**)&GET_ELEMENT_FROM_NODEINFO(localNodeInfos, allocatedSfMap);
                        //set the bit to mark it is not free.
                        ptr[m][n] |= (1 << (pos % 8));
                        return NW_OK;
                    }
                    pos += 10;
                }
        }
        else if(RELAY_MSG3_RES==type)
        { 
            return NW_ERR;
        }
        return NW_ERR;
    }

    /// <summary>
    ///  SELECT A GOOD NODE to sync.
    /// </summary>
    /// <param name=""></param>
    /// <returns></returns>
    u8 select_father_id(void)
    {
#ifdef PS_TEST
        if (test_switch)
            return 0x01;   //only for test purpose.
        else
#endif 
        {
            nNodefor1Hop_t* hop_1 = NULL;
            u8 father_id = UNASSIGNED_NODE_ID;
            u8 fallback_id = UNASSIGNED_NODE_ID;
            s8 best_rank = 0x7f;        /* smaller = closer to root */
            s8 best_rssi = -128;
            s8 fallback_rssi = -128;
            u32 connectMap = (get_neighbour_list())->nListFor1HopMap;

            hop_1 = get_1_hop_neighbour_infos(1); //  directly
            for (u8 m = 0; m < MAX_NODE_NUM; m++)
            {
                if(connectMap & (1L<<m))
                {
                    s8 rank = cal_clk_rank(m + 1);  /* hop count to root; -1 = unreachable/loop */
                    s8 rssi = hop_1->rssiN2L;
                    if ((rank >= 0) && ((u32)(rank + 1) < (u32)NW_MESH_MAX_LAYER))
                    {
                        /* multi-hop: prefer reachable & closer-to-root father; rssi as tie-break */
                        if ((father_id == UNASSIGNED_NODE_ID) ||
                            (rank < best_rank) ||
                            ((rank == best_rank) && (rssi > best_rssi)))
                        {
                            best_rank = rank;
                            best_rssi = rssi;
                            father_id = (m + 1);
                        }
                    }
                    else if ((rank < 0) &&
                             ((fallback_id == UNASSIGNED_NODE_ID) || (rssi > fallback_rssi)))
                    {
                        /* Non-mesh modes keep their legacy RSSI fallback.  Mesh modes
                         * must not join an unknown/unrooted clock source. */
                        fallback_rssi = rssi;
                        fallback_id = (m + 1);
                    }
                }
                hop_1++;
            }
            if (father_id == UNASSIGNED_NODE_ID)
            {
                if ((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
                {
                    plLog(ERR, "MeshSync: select_father none reachable (maxLayer=%d connMap=0x%x)\n",
                          NW_MESH_MAX_LAYER, connectMap);
                    return UNASSIGNED_NODE_ID;
                }
                father_id = fallback_id;  /* no reachable candidate, best-rssi fallback */
                plLog(INF, "MeshSync: select_father fallback id=%d (no reachable-root cand)\n", father_id);
            }
            else
            {
                plLog(INF, "MeshSync: select_father id=%d clock_rank=%d rssi=%d\n",
                      father_id, best_rank, best_rssi);
            }

            return  father_id;
        }
    }

    /// <summary>
    /// ready to construct join_nw_req message and check the sending timing befor
    /// it sent to TX_MAC queue. this func only revoked under new access procedure.
    /// </summary>
    /// <param name=""></param>
    static void init_access_action(void)
    {
        // here to check current sub frame of  local node. NW needs sometimes to compute timing windwos.
        // if current subframe NO >=6, then it needs to delay the MSG3 sending to tx_mac until timing between 
        //       NO.0 subframe and subframe NO.6 in next frame.
        // else it should directly send msg3 to tx_mac. 
        // i)   call routing to adjust timing
        // ii)  hold data ,and check current sf,if current subframe>=7.

        // to check current subframe
        if (GET_ELEMENT_FROM_NODEINFO(localNodeInfos, subframe) >= SUB_FRAME_7)
        {
            nw_st = NW_W_ACCESS_TIMING;
            /*add for bug #2243 */
            waitForRefClkUpdate = 1;
        }
        else
        {
            //to create for joinning nw request.
            BOOL res = FALSE;
            res = update_ReferenceClock_selectFatherNode(appointed_fater_id);
            if(!res)
            {
                plLog(ERR, "update ref clk failed %d \r\n", appointed_fater_id);
            }
            set_own_node_role(LEAF_NODE);

            nw_st = NW_W_UPDATE_RECV_WIN;
        }
		plLog(INF,"init access process %d\n",nw_st);
    }
    /// <summary>
    /// 
    /// </summary>
    /// <param name=""></param>
    /// <returns></returns>
    u8 start_join_nw(void)
    {
        if ((NW_W_BEACON != nw_st) && (NW_BE_RUNNING_NODE_RESEL != nw_st))
            return NW_ERR;
        if (UNASSIGNED_NODE_ID == (appointed_fater_id = select_father_id()))
            return NW_ERR;
        plLog(INF,"Father: %d", appointed_fater_id);
        init_access_action();
        return NW_OK;
    }
    extern u32 count;

    void send_empty_msg(void)
    {
        if (need_wait_for_sf())
        {
            //sent an invalid message to nw task self avoid task suspending to miss the expected subframe.
            msg_head_struct_t msg = { 0 };
            msg.msgId = (u16)MODULE_MSG_INVALID;
            msg.dstId = NW_TASK_ID;
            msg.srcId = NW_TEST_TASK_ID;
            msg.length = 0;
            osalQueuePost(&nwQ, &msg);
        }
    }

#define TIMER_CALLBACK
    TIMER_CALLBACK   _NO_INSTRUMENT_   void nw_timer_dispos_entry(ul32 timerid)
    {
        //here to send timer expire message to NW task.
        ps_SendMsg(TIMER_THREAD_ID,(u16)timerid, NW_TASK_ID, NULL, 0);
    }

    /// <summary>
    /// 
    /// </summary>
    /// <param name=""></param>
    u8 join_cnf_count = 0;
    void nw_w_join_nw_cnf_tmr(void)
    {
        //not recv the join nw conf message
        plLog(INF, "join cnf tmr\n");
        if (join_cnf_count++ < MAX_JOIN_NW_RETRY_COUNTS)
        {
            u8 fath_id = select_father_id();
            if (UNASSIGNED_NODE_ID == fath_id)
            {
                plLog(INF, "no father\n");
                return;
            }
            appointed_fater_id = fath_id;
            init_access_action();
        }
        else
        {
            nw_st = NW_L1C_READY;
            extern u8 search_count;
            search_count = 0;
            start_find_net(ALL_NODES_LOST);
        }
    }
    /// <summary>
    /// 
    /// </summary>
    /// <param name=""></param>
    u8 search_count = 0;
    /* multi-hop: smallest node that is provably alive in our own neighbourhood.
     * topology.heartbeat also carries nodes relayed by neighbours and must not
     * decide an election after the old root has died. */
    static u8 get_min_online_node_id(void)
    {
        u8 myId = get_own_node_id();
        u32 live = get_neighbour_list()->nListFor1HopMap;

        if ((myId >= 1) && (myId <= MAX_NODE_NUM))
            live |= (1UL << (myId - 1));

        for (u8 i = 1; i <= MAX_NODE_NUM; i++)
        {
            if (live & (1UL << (i - 1)))
                return i;
        }
        return 0;
    }

    /* States in which node_search_tmr is allowed to drive nw_node_search_expire().
     * A running node, a node that is joining, and a self-elected root
     * (NW_CENTRAL_SENDING_BEACON) are not search states: stale timer callbacks
     * and L1C scan reports must never tear them down. */
    static BOOL nw_in_search_state(void)
    {
        return (BOOL)((nw_st <= NW_W_BEACON) ||
                      (nw_st == NW_BE_RUNNING_NODE_RESEL) ||
                      (nw_st == NW_WAIT_ROOT_RESEL));
    }

    static u8 nw_clock_root_id(u8 node);
    static void nw_enter_root_reselection(void);

    static u32 nw_root_probe_rand_state = 0;

    /* Small local PRNG; DO NOT use rand(): the two cold-start nodes would see
     * the same (unseeded) sequence and keep colliding on every probe. */
    static u32 nw_root_probe_rand(void)
    {
        u32 x = nw_root_probe_rand_state;

        if (x == 0)
        {
            x = osalTimeGet() ^ ((u32)get_own_node_id() * 0x9E3779B9UL) ^ 0x85EBCA6BUL;
            if (x == 0)
                x = 0x1F123BB5UL;
        }
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        nw_root_probe_rand_state = x;
        return x;
    }

    static u32 nw_root_probe_jitter(void)
    {
        return nw_root_probe_rand() % (ROOT_PROBE_JITTER + 1U);
    }

    static void nw_root_probe_arm(u32 delay_ticks)
    {
        if (delay_ticks < TMR_MIN_TIME)
            delay_ticks = TMR_MIN_TIME;
        NW_RUN_TIMER(root_probe_tmr, delay_ticks);
    }

    static u32 nw_root_probe_delay_ticks(void)
    {
        u32 delay = ROOT_PROBE_BASE;
        u8 shift = s_root_probe_miss;

        if (shift > 4U)
            shift = 4U;
        delay <<= shift;
        if (delay > ROOT_PROBE_MAX_DELAY)
            delay = ROOT_PROBE_MAX_DELAY;
        return delay + nw_root_probe_jitter();
    }

    /* Listen window (in 640ms search rounds).  The id-dependent extra rounds
     * make a smaller root finish probing first and start beaconing again while
     * a larger root is still listening; the larger root then hears it and
     * yields, even when both entered the probe at the same instant. */
    static u8 nw_root_probe_rounds(void)
    {
        u8 myId = get_own_node_id();
        u8 extra = (myId > 1U) ?
                   (u8)(((myId - 1U) % ROOT_PROBE_ROUND_MOD) * ROOT_PROBE_ROUND_STEP) : 0U;

        return (u8)(ROOT_PROBE_MIN_ROUNDS + extra);
    }

    /* True when at least one live node's clock path ends at this root.  Such a
     * child depends on our beacon, so an isolated-root probe must not silence
     * it for a full listen window. */
    static BOOL nw_root_has_followers(void)
    {
        topo_t* topoPtr = get_topology();
        neighborList_t* nListPtr = get_neighbour_list();
        u8 myId = get_own_node_id();
        u32 live = topoPtr->heartbeat | nListPtr->nListFor1HopMap;
        u8 i;

        for (i = 1; i <= MAX_NODE_NUM; i++)
        {
            u32 bit = (1UL << (i - 1));

            if ((i == myId) || ((live & bit) == 0))
                continue;
            if (topoPtr->fatherNodeId[i - 1] == myId)
                return TRUE;
            if (nw_clock_root_id(i) == myId)
                return TRUE;
        }
        return FALSE;
    }

    /* The one and only root-entry tail.  Shared by normal self-election and
     * by a probe abort (root kept because the other root has a larger id). */
    static void nw_elect_self_as_root(BOOL logSelfElect)
    {
        u8 myId = get_own_node_id();
        topo_t* topoPtr = get_topology();

        (void)logSelfElect;
        s_root_reselection_active = FALSE;
        s_root_resel_defer_rounds = 0;
        s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
        rootNodeId = myId;
        nw_beacon_monitor_suspend();
        /* topology.heartbeat may still contain nodes relayed by the lost
         * branch.  A new root must only advertise itself and its currently
         * live direct neighbours; otherwise an old smaller root can be
         * resurrected and immediately trigger the dual-root downgrade. */
        topoPtr->heartbeat &= get_neighbour_list()->nListFor1HopMap;
#ifdef PC_TEST
        count = 0;
        centra_node_init();
        //TODO: report to upper laer.
        //current node create network by itself
        #if !defined(DYN_SF_SCHDL) && defined(STATIC_SF_ALLOC)
        /*! Centra node initalizes static sf scheduler table. */
        if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
        {
#ifdef DYNAMIC_SF_ALLOC
            nw_resource_grant_init(max_node_cnt);
#else
            nw_sf_schdl_table_calc(max_node_cnt);
            if(default_nw_type != NW_MESH_D2D)
            {
                nw_tx_rx_sf_schdl(0, RF_NUM_IN_REGION, 1);  //first allocation sf
            }
#endif
        }
        #endif
        create_network();
        calcNextMomentOfSysClkAdj(0);     //recalc next adjustment time
#else
        if (logSelfElect)
            plLog(INF, "MeshSync: root resel node %d self-elects as root\n", myId);
        deactive_all_nw_timers();   /* stop search timers + set nw_st = NW_L1C_READY */
        count = 0;
        centra_node_init();
        #if !defined(DYN_SF_SCHDL) && defined(STATIC_SF_ALLOC)
        if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
        {
#ifdef DYNAMIC_SF_ALLOC
            nw_resource_grant_init(max_node_cnt);
#else
            nw_sf_schdl_table_calc(max_node_cnt);
            if(default_nw_type != NW_MESH_D2D)
            {
                nw_tx_rx_sf_schdl(0, RF_NUM_IN_REGION, 1);
            }
#endif
        }
        #endif
        create_network();
        calcNextMomentOfSysClkAdj(0);
#endif
        /* create_network() has set NW_CENTRAL_SENDING_BEACON.  The child
         * neighbours are still in nList; give them a fresh full lease in
         * the new root epoch and re-arm the monitor timer. */
        nw_beacon_monitor_rebuild();
    }

    /* Called when the root-probe timer expires.  An isolated elected root
     * yields the role and does a wide (NS_INIT_SEARCH -> cs_type=0) listen via
     * the existing root-reselection search path. */
    void nw_root_probe_expire(void)
    {
        u8 myId = get_own_node_id();

        if ((nw_st != NW_CENTRAL_SENDING_BEACON) || !nw_local_is_root())
            return;
        if (myId <= 1U)
            return;
        if (nw_root_has_followers())
        {
            /* A child depends on our beacon now; check again later. */
            nw_root_probe_arm(nw_root_probe_delay_ticks());
            return;
        }

        plLog(INF, "MeshSync: root probe node %d yields for wide listen rounds=%u\n",
              myId, (unsigned int)nw_root_probe_rounds());
        s_root_probe_active = TRUE;
        s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
        nw_enter_root_reselection();
        if (nw_st != NW_WAIT_ROOT_RESEL)
        {
            plLog(ERR, "MeshSync: root probe node %d failed to start wide search\n", myId);
            s_root_probe_active = FALSE;
            nw_elect_self_as_root(FALSE);
            nw_root_probe_arm(nw_root_probe_delay_ticks());
        }
    }

    /* We heard a larger root while probing: smaller nodeId must win, so stop
     * listening and become a beaconing root again immediately. */
    static void nw_root_probe_abort_keep_root(void)
    {
        u8 myId = get_own_node_id();

        s_root_probe_active = FALSE;
        /* The smaller root stays beaconing longer after an abort so the larger
         * root's next probe can hear it; do not reset miss to 0 here. */
        if (s_root_probe_miss < 8U)
            s_root_probe_miss++;
        plLog(INF, "MeshSync: root probe node %d keeps root, other root has larger id\n", myId);
        nw_elect_self_as_root(FALSE);
        if (myId > 1U)
            nw_root_probe_arm(nw_root_probe_delay_ticks());
    }

    /* A msg3 arriving during a root-probe wide-listen window is direct
     * evidence that a child still needs this root.  Do not reject it because
     * the probe temporarily set role=LEAF/layer=0: restore the owner/root
     * state first, then let nw_join_nw_request_recv_hdl() process the same
     * request through the normal CENTRAL-root path and answer with msg2. */
    static void nw_root_probe_resume_for_child(u8 childId)
    {
        u8 myId = get_own_node_id();

        if ((nw_st != NW_WAIT_ROOT_RESEL) || !s_root_probe_active)
            return;

        plLog(INF, "MeshSync: root probe node %d resumes root for msg3 child=%d\n",
              myId, childId);
        s_root_probe_active = FALSE;
        s_root_probe_miss = 0;
        nw_elect_self_as_root(FALSE);
        if (myId > 1U)
            nw_root_probe_arm(nw_root_probe_delay_ticks());
    }

    void nw_node_search_expire(void)
    {
        BOOL root_resel = (nw_st == NW_WAIT_ROOT_RESEL);
#ifdef PC_TEST
        u8 ownNodeId = get_own_node_id();
#endif
        u8 myId = get_own_node_id();
        u8 minOnline = get_min_online_node_id();
        u8 deferMinOnline = minOnline;

        /* A stale node_search_tmr may still fire after the node became a root or
         * joined the network.  It must never re-run centra_node_init()/create_network()
         * on an already running/central node. */
        if (!nw_in_search_state())
            return;

        /* get_min_online_node_id() includes self, so minOnline is never 0.
           Restore the cold-start stagger while no peer has been heard: node N
           waits (myId - 1) search rounds before self-electing (node2 one extra
           round, node3 two).  A runtime root re-election must keep the single
           ROOT_RESEL_CONFIRM round so the smallest survivor takes over fast. */
        u32 peerMap = get_neighbour_list()->nListFor1HopMap;
        if ((myId >= 1) && (myId <= MAX_NODE_NUM))
            peerMap &= ~(1UL << (myId - 1));
        u8 confirmRounds;
        if (s_root_probe_active)
        {
            /* Probe listen window: an id-dependent number of 640ms rounds
             * (search_count++ below means N rounds need confirmRounds=N-1). */
            confirmRounds = (u8)(nw_root_probe_rounds() - 1U);
        }
        else
        {
            confirmRounds = ((!root_resel) && (!s_root_reselection_active) && (peerMap == 0)) ?
                            (u8)((myId > 1) ? (myId - 1) : 0) : ROOT_RESEL_CONFIRM;
        }

        /* re-election uses a shorter search round for a fast confirm window */
        node_search_w_time_dura = ROOT_RESEL_SEARCH_DURA;

        /* A lost smaller father was removed from the 1-hop map by
         * nw_clear_lost_nodes().  If no other smaller live neighbour is known,
         * keep its ID as a candidate for this bounded wait so role handover
         * (non-root father -> root) has time to deliver its new beacon. */
        if ((s_root_resel_priority_peer != UNASSIGNED_NODE_ID) &&
            (s_root_resel_priority_peer < deferMinOnline))
            deferMinOnline = s_root_resel_priority_peer;

        /* not the smallest online node: defer, keep searching.  A root probe
         * is a bounded wide-listen window, so it must not defer forever on a
         * possibly stale smaller-node record. */
        if (!s_root_probe_active && (deferMinOnline != 0) && (deferMinOnline < myId))
        {
            plLog(INF, "MeshSync: root resel defer minOnline=%d myId=%d\n", deferMinOnline, myId);
            if (root_resel)
            {
                if (s_root_resel_defer_rounds < ROOT_RESEL_DEFER_WAIT_ROUNDS)
                {
                    /* Already in a root-reselection search round.  Restarting
                     * it with ALL_NODES_LOST on every 640ms tick resets
                     * L1C/DSP DL sync before the live root's beacon can arrive
                     * (seen in S11 after the non-root father dies).  Keep the
                     * current scan alive for a few rounds so it can finish. */
                    s_root_resel_defer_rounds++;
                    NW_RUN_TIMER(node_search_tmr, node_search_w_time_dura);
                }
                else
                {
                    /* The peer heard by this scan may have changed role since
                     * nodeinfo was reported (S5: node2 was still a non-root
                     * child when node3 found it, then became root).  A bounded
                     * defer must eventually start a fresh search or node3 stays
                     * in the old DL-sync/beacon window forever while node2's
                     * root probe yields again because it has no follower. */
                    plLog(INF, "MeshSync: root resel defer window expired, resync myId=%d\n", myId);
                    s_root_resel_defer_rounds = 0;
                    s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
                    nw_st = NW_L1C_READY;
                    if (NW_OK == start_find_net(ALL_NODES_LOST))
                        nw_st = NW_WAIT_ROOT_RESEL;
                    else
                        NW_RUN_TIMER(node_search_tmr, node_search_w_time_dura);
                }
            }
            else
            {
                s_root_resel_defer_rounds = 0;
                s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
                nw_st = NW_L1C_READY;
                start_find_net(ALL_NODES_LOST);
            }
            return;
        }

        // static u8 toCnt = 0;
        if (search_count++ < confirmRounds)
        {
#ifdef PC_TEST
            if(   ((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR)  || (default_nw_type == NW_MESH) || (default_nw_type == NW_MESH_D2D)) 
               && !nw_local_is_root() && !s_root_reselection_active)
            {
                search_count = 0;
            }
#else
            /* multi-hop root re-election: keep accumulating search_count for the
               confirm window; only the min online node self-elects after it. */
#endif

            //and then start finding network
            if(nw_st == NW_W_BEACON)
            {
                plLog(INF,"not get beacon. \n");
            }
            nw_st = NW_L1C_READY;
    #if 0
            if(toCnt == 2)
            {
                toCnt = 0;
                start_find_net(ALL_NODES_LOST);
            }
            else
            {
                toCnt++;
            start_find_net(NORMAL_RESET);
            }
    #else
            if ((NW_OK == start_find_net(ALL_NODES_LOST)) && root_resel)
                nw_st = NW_WAIT_ROOT_RESEL;
            //start_find_net(NORMAL_RESET);
    #endif
            return;
        }
        else
        {
            BOOL was_root_probe = s_root_probe_active;

            s_root_probe_active = FALSE;
            if (was_root_probe)
            {
                u8 inc = (myId <= 2U) ? 2U : 1U;
                if (s_root_probe_miss > (u8)(8U - inc))
                    s_root_probe_miss = 8U;
                else
                    s_root_probe_miss = (u8)(s_root_probe_miss + inc);
                plLog(INF, "MeshSync: root probe node %d timeout, keeps root (miss=%u)\n",
                      myId, (unsigned int)s_root_probe_miss);
            }
            else
            {
                s_root_probe_miss = 0;
            }
            nw_elect_self_as_root(!was_root_probe);
            /* Any elected root (not the default power-on root1) periodically
             * probes; the handler skips while it has followers. */
            if (myId > 1U)
                nw_root_probe_arm(nw_root_probe_delay_ticks());
        }
    }

    /* multi-hop: dual-root resolution — if I'm root and a smaller node is also root, downgrade myself */
    void nw_dual_root_resolve(void)
    {
        u8 myId = get_own_node_id();
        topo_t* topoPtr = get_topology();

        /* only a real root (in NW_CENTRAL_SENDING_BEACON, set by create_network())
           participates in dual-root resolution.  Topology roles are initialized
           and cleared to INVALID_NODE_TYPE (not the CENTRA_NODE==0 default), so
           a still-joining/unknown node can no longer be mistaken for a root. */
        if (nw_st != NW_CENTRAL_SENDING_BEACON)
            return;

        for (u8 k = 1; k < myId; k++)
        {
            if ((topoPtr->role[k - 1] == CENTRA_NODE) && (topoPtr->heartbeat & (1UL << (k - 1))))
            {
                plLog(INF, "MeshSync: dual root self(%d) downgrades, other root=%d\n", myId, k);
                s_root_probe_active = FALSE;
                s_root_probe_miss = 0;
                osalTimerDeactivatee(&root_probe_tmr);
                set_own_node_role(LEAF_NODE);
                rootNodeId = k;
                nw_beacon_monitor_suspend();
                /* The beacon that exposed this smaller root is already in
                 * hand, so follow the same "yield and join" tail as the
                 * probe/root-resel path.  Restarting a bare search here
                 * left nw_st in START_NODE_DETECT, where the S11 defer fix
                 * cannot apply: every 640ms node_search_tmr reset the scan
                 * and node3 never reached select_father/msg3 after S7's
                 * dual-root downgrade. */
                nw_st = NW_W_BEACON;
                if (NW_OK != start_join_nw())
                {
                    /* Candidate disappeared between beacon RX and select;
                     * fall back to a regular root-reselection wait. */
                    nw_st = NW_L1C_READY;
                    s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
                    nw_enter_root_reselection();
                }
                else
                {
                    osalTimerDeactivatee(&node_search_tmr);
                }
                return;
            }
        }
    }

    static u8 nw_clock_root_id(u8 node)
    {
        topo_t* topoPtr = get_topology();
        u32 visited = 0;

        while ((node >= 1) && (node <= MAX_NODE_NUM))
        {
            u32 bit = (1UL << (node - 1));
            u8 father;

            if (((topoPtr->heartbeat & bit) == 0) || (visited & bit))
                return UNASSIGNED_NODE_ID;
            visited |= bit;

            father = topoPtr->fatherNodeId[node - 1];
            if (father == UNASSIGNED_NODE_ID)
            {
                return (topoPtr->role[node - 1] == CENTRA_NODE) ?
                    node : UNASSIGNED_NODE_ID;
            }
            if ((father > MAX_NODE_NUM) || (father == node))
                return UNASSIGNED_NODE_ID;
            node = father;
        }
        return UNASSIGNED_NODE_ID;
    }

    /* A root change makes the same physical tree one hop shallower: the old
     * root's child becomes a layer-1 root and every surviving descendant moves
     * up one layer.  Beacons carry the father chain, so re-derive the local
     * layer after topology updates instead of leaving the old join-time value. */
    void nw_mesh_refresh_local_layer(void)
    {
        localNodeInfos_t* local = get_local_node_infos();
        u8 myId = get_own_node_id();
        s8 rank;
        u8 expected;
        u8 rootId;
        BOOL epochChanged = FALSE;

        if ((default_nw_type != NW_MESH) && (default_nw_type != NW_MESH_D2D) &&
            (default_nw_type != NW_CHAIN))
            return;
        if ((nw_st != NW_BE_RUNNING) || (myId < 1) || (myId > MAX_NODE_NUM))
            return;

        rank = cal_clk_rank(myId);
        if (rank < 0)
            return;
        rootId = nw_clock_root_id(myId);
        if ((rootId != UNASSIGNED_NODE_ID) && (rootNodeId != rootId))
        {
            plLog(INF, "MeshSync: root changed %u -> %u\n", rootNodeId, rootId);
            rootNodeId = rootId;
            epochChanged = TRUE;
        }
        expected = (u8)rank + 1U;
        if ((expected <= (u32)NW_MESH_MAX_LAYER) && (local->layer != expected))
        {
            plLog(INF, "MeshSync: local layer refreshed %u -> %u after root change\n",
                  local->layer, expected);
            local->layer = expected;
            epochChanged = TRUE;
        }
        if (epochChanged)
            nw_beacon_monitor_rebuild();
    }

    /// <summary>
    ///  timers to monitor beacon recv process and start to join network.
    /// </summary>
    /// <param name=""></param>
    void nw_beacon_recv_expired(void)
    {
        //start to get the available father and send access request to network 
        plLog(INF, "nw_beacon_recv_expired\r\n");
        //start to join the NW process.
        if (NW_OK != start_join_nw())
        {
            plLog(ERR, "MeshSync: no reachable father in beacon window, restart search\n");
            nw_st = NW_L1C_READY;
            if (NW_OK == start_find_net(ALL_NODES_LOST))
            {
                s_root_resel_defer_rounds = 0;
                if (s_root_reselection_active)
                    nw_st = NW_WAIT_ROOT_RESEL;
            }
        }
    }
    

    /// <summary>
    /// l1c report TA of the peer nodes to NW,and NW dispose this TA
    /// </summary>
    /// <param name="msgbody">TA payload</param>
    void l1c_nw_ta_report_ind_hdl(L1C_NW_TA_REPORT_IND_MSG_S* msgbody)
    {
        plLog(INF, "L1C ta rpt\r\n");
    }
    /// <summary>
    /// the nodes to find network around.
    /// </summary>
    /// <param name=""></param>
    /// <returns></returns>
    u8 start_find_net(reset_cause reason)
    {
        //u32 status = 0;
#ifdef ANTI_INTERFERE
        static u8 chan_order = 0;
#endif
        localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
        plLog(INF, "nw_start_find net %d:%d nw_st:%d,reason:%u\r\n",pLocalNodeInfo->networkId,pLocalNodeInfo->freqBand, nw_st,reason);
#ifndef ANTI_INTERFERE      
        if ((NW_L1C_READY != nw_st)
            && (NW_START_NODE_DETECT != nw_st))
#else 
        if((NW_L1C_READY != nw_st)
            && (NW_START_NODE_DETECT != nw_st)
            && (NW_INIT_INTF_DETECT != nw_st))
#endif
        {
            plLog(INF, "L1C NOT READY or still in node search\r\n");
            return NW_ERR;
        }
		osalTimerDeactivatee(&w_join_nw_cnf_tmr);
		osalTimerDeactivatee(&beacon_recv_tmr);
        NW_L1C_NODE_SEARCH_START_MSG_S *msgbody =  TX_NULL;
        //send to nw update neighbor node ta to prsync info
#ifdef COEXIST_OPTI_EN
		coexist.beacon_trigger_start = FALSE;
#endif        
        if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(NW_L1C_NODE_SEARCH_START_MSG_S), 0, __func__, __LINE__))   
        {
            msgbody->nodeSearchType = NS_INIT_SEARCH; //set the initial search type. others
            msgbody->networkId = pLocalNodeInfo->networkId;
            msgbody->reserve = 0;
#ifndef ANTI_INTERFERE
            msgbody->frequency = pLocalNodeInfo->freqBand;
#else
            intfParamInfos_t* ptr =  get_intf_param_infos();
            msgbody->channo = ptr->dwellChanOrder[(chan_order++)%HOPPING_CHANNELS];
			plLog(INF, "nw_start_find chan %u\r\n",msgbody->channo);
#endif
            msgbody->cause = reason;
            ps_SendMsg(NW_TASK_ID, NW_L1C_NODE_SEARCH_START, test_switch? NW_TEST_TASK_ID : L1C_TASK_ID, (u32*)msgbody, sizeof(NW_L1C_NODE_SEARCH_START_MSG_S));
            nw_st = NW_START_NODE_DETECT;
			unsigned int tmr_active = TX_FALSE;
            if (TX_SUCCESS == osalTimerInfoGet(&node_search_tmr, NULL, &tmr_active, NULL, NULL, NULL))
            {
            	if(tmr_active == TX_FALSE)
            	{
            NW_RUN_TIMER(node_search_tmr, node_search_w_time_dura);
            	}
            }
            else
            {
            	NW_RUN_TIMER(node_search_tmr, node_search_w_time_dura);
            }
            extern  u8  join_cnf_count;
            join_cnf_count = 0;
            return NW_OK;
        }
        else
        {
            plLog(ERR, "prepare msgbody failed\r\n");
            return NW_ERR;
        }
    }

    /// <summary>
    ///   handle the node info message
    /// </summary>
    /// <param name="msgbody">node info in which payload delivered </param>
    void    nw_nodeinfo_recv_hdl(L1C_NW_NODE_INFO_MSG_S* msgbody)
    {
        BOOL root_resel = (nw_st == NW_WAIT_ROOT_RESEL);

        plLog(INF, "nodeifo nw_st %d %d %d \r\n",nw_st,msgbody->cs_type, msgbody->nodenum);
        {
            char ids[96] = {0};
            int off = 0;
            for (u8 i = 0; i < msgbody->nodenum && off < 80; i++)
            {
                off += sprintf(&ids[off], "%d,", msgbody->node[i].sfn_nodeid);
            }
            plLog(INF, "MeshSync: nodeinfo nodenum=%d cs_type=%d nodes=[%s]\n",
                  msgbody->nodenum, msgbody->cs_type, ids);
        }
        //only for fast search
        if(msgbody->cs_type==0 && msgbody->nodenum==0)
        {
            /* "Nothing found" is only meaningful while we are still searching.
             * A joining/running node or a self-elected root must ignore it,
             * otherwise the root is kicked back to NW_L1C_READY and self-elects
             * again on every node_search_tmr round. */
            if (!nw_in_search_state())
                return;
            plLog(INF, "fast search\r\n");
            nw_st = NW_L1C_READY;
            if (NW_OK == start_find_net(ALL_NODES_LOST))
            {
                /* An empty fast-search must not extend the virtual hold for a
                 * missing smaller father; only real nodeinfo/beacon evidence
                 * may renew that wait window. */
                if (s_root_resel_priority_peer == UNASSIGNED_NODE_ID)
                    s_root_resel_defer_rounds = 0;
                if (root_resel)
                    nw_st = NW_WAIT_ROOT_RESEL;
            }
            return;
        }

        //call to establish the recv windows for neighbor nodes
        estab_rcvWindow_nodeInfoMsg(msgbody);

        //by hujianwu 20250731  && fix bug #2368
        if (nw_st >= NW_W_BEACON && nw_st <= NW_BE_RUNNING ) return;

        /* Central (self-elected root) and other non-search states: nodeinfo is
         * only used for neighbour measurements above, never to re-arm the
         * search timer or change nw_st. */
        if (!nw_in_search_state())
            return;


        if(nw_st< NW_W_BEACON)
            nw_st = NW_W_BEACON;
        /* This is a fresh beacon-acquisition attempt; allow a full bounded
         * defer window before forcing another search. */
        if (s_root_resel_priority_peer == UNASSIGNED_NODE_ID)
            s_root_resel_defer_rounds = 0;
        //to reschedule node_search_tmr and update its duration.
        if(get_own_node_id()!=1)
        {
            u32 wait_dura = TIME_TO_TICKS(32*2*10);
            if (nw_st == NW_W_BEACON)
            {
                /* NODE_INFO is reported before L1C/DSP finishes DL sync.  The
                 * first beacon can only be decoded after sync (one radio-frame
                 * period), so a plain 640ms beacon-period timeout can fire
                 * before the first beacon is delivered to NW.  If it wins the
                 * race, nw_node_search_expire() restarts the search with
                 * ALL_NODES_LOST and the node never reaches beacon_recv_tmr /
                 * select_father / msg3.  Give DL sync one extra superframe;
                 * once a beacon arrives nw_beacon_monitor_hdl() deactivates
                 * this timer and uses beacon_recv_tmr instead. */
                wait_dura += TIME_TO_TICKS(32*10);
            }
            NW_RUN_TIMER(node_search_tmr, wait_dura);
		   	#ifdef COEXIST_OPTI_EN
            coexist.fram_offset = msgbody->rootsfn;
            coexist.offset_in_frame = msgbody->roottiming;
			#endif
        }
        return;
    }

    bea_elem_t* find_bea_info(u8 bea_id)
    {
        bea_mon_list* head = bea_lst;
        for (;head!=NULL;head = head->next)
        {
            if (head->elem.beaconid == bea_id)
                return (bea_elem_t*)head;
        }
        return NULL;
       
    }

    void insert_bea_elem(u8 bea_id)
    {
        bea_elem_t* bea_inf = find_bea_info(bea_id);
        if (bea_inf)
        {
            bea_inf->beaconid = bea_id;
            bea_inf->life_cycle_abort = BEACON_LIFECYCLE_DURA;
            bea_inf->status = true;
            bea_inf->update_count = 0;
        }
        else  //allocate a new node.
        {

        }
    }

    u32 get_bea_mon_dura(void)
    {
        bea_mon_list* head = bea_lst;
        u32 curr_tick = osalTimeGet();
#ifdef WIN32
        u32 temp_min = _UI32_MAX;
#else
        u32 temp_min = UINT32_MAX;
#endif      
        u32 u = 0;
        for( ;head != NULL;head = head->next)
        {
            if (head->elem.status == true)
            {
                u = SUB_TICKS(head->elem.life_cycle_abort, curr_tick);
                u = u < BEACON_LIFECYCLE_DURA ? u : BEACON_LIFECYCLE_DURA;  //to protect ticks in a valid scope.
                temp_min = temp_min < u ? temp_min : u;  
            }
        }
        return temp_min;
    }
    /// <summary>
    /// NW layers to handle the beacon payload.
    /// </summary>
    /// <param name="msgbody">the message in which beacon payload delivered</param>
    void nw_beacon_monitor_hdl(void* sduPtr, u32 length)
    {
        //store arrounding beacon info.
#ifndef ANTI_INTERFERE
        unsigned int tmr_active = TX_FALSE;
#endif
        nwSduIndMsg_t* body = (nwSduIndMsg_t*)sduPtr;
        u8 bea_id = (u8)body->stMacRxhdr.srcID;
        void* bea_mon = NULL;
#ifdef ANTI_INTERFERE
			static u32 expect_fn = 0xffff;
			static u32 total_beacon_recvs = 0;
			static u32 lost_beas = 0;
			u32 curr_fn = get_l1c_sfn();
			plLog(INF, "anti:curr_fn, %d: ",curr_fn);
			if((curr_fn != expect_fn) && (expect_fn!= 0xffff))
			{
				plLog(INF, "anti:bea lost, expect at fn %d: but at fn %d",expect_fn,curr_fn);
				u8 lost = (curr_fn>expect_fn)? (curr_fn-expect_fn)>>1:(curr_fn+32-expect_fn)>>1;
				lost_beas += lost;
			}
			expect_fn = (curr_fn+2)%32;
			total_beacon_recvs++;
			if((total_beacon_recvs & 0x3ff) == 0)
			{
				plLog(INF, "anti:has total received %d beas lost %d beas ",total_beacon_recvs,lost_beas);		
			}
#endif

        if ((nw_st == NW_WAIT_ROOT_RESEL) && (cal_clk_rank(bea_id) >= 0))
        {
            /* A beacon from a node that now has a valid clock path to a root
             * means another node has finished (or preserved) the election. */
            if (s_root_probe_active)
            {
                u8 myId = get_own_node_id();
                u8 otherRoot = nw_clock_root_id(bea_id);

                if ((otherRoot != UNASSIGNED_NODE_ID) && (otherRoot < myId))
                {
                    /* Same priority rule as nw_dual_root_resolve(): the
                     * smaller root wins, so yield and join its network. */
                    s_root_probe_active = FALSE;
                    s_root_probe_miss = 0;
                    plLog(INF, "MeshSync: dual root self(%d) downgrades, other root=%d\n",
                          myId, otherRoot);
                    plLog(INF, "MeshSync: root reselection found clock node %d, try join\n", bea_id);
                    nw_st = NW_W_BEACON;
                    if (NW_OK != start_join_nw())
                    {
                        nw_st = NW_WAIT_ROOT_RESEL;
                    }
                    else
                    {
                        /* Leaving WAIT_ROOT_RESEL for a join: the election-round
                         * timer must not fire while we are joining.  The normal
                         * NW_W_BEACON path deactivates it in the same way. */
                        osalTimerDeactivatee(&node_search_tmr);
                        return;
                    }
                }
                else
                {
                    /* I am the smaller root: do NOT surrender to a larger
                     * root.  Stop listening and beacon again immediately. */
                    nw_root_probe_abort_keep_root();
                    return;
                }
            }
            else
            {
                plLog(INF, "MeshSync: root reselection found clock node %d, try join\n", bea_id);
                nw_st = NW_W_BEACON;
                if (NW_OK != start_join_nw())
                    nw_st = NW_WAIT_ROOT_RESEL;
                else
                {
                    /* Leaving WAIT_ROOT_RESEL for a join: the election-round
                     * timer must not fire while we are joining.  The normal
                     * NW_W_BEACON path deactivates it in the same way. */
                    osalTimerDeactivatee(&node_search_tmr);
                    return;
                }
            }
        }

        if (nw_st == NW_W_BEACON)
        {
#ifndef ANTI_INTERFERE       
            if (TX_SUCCESS == osalTimerInfoGet(&beacon_recv_tmr, NULL, &tmr_active, NULL, NULL, NULL))
            {
                if (TX_FALSE == tmr_active)
                {
                    plLog(INF, "run bea time\r\n");
                    NW_RUN_TIMER(beacon_recv_tmr, bea_recv_time_dura);
                    //to stop the node_search tmr;
                    osalTimerDeactivatee(&node_search_tmr);
                }
            }
#else
//start to check whether its central node and then start network access process.
            if (cal_clk_rank(bea_id) >= 0) //a reachable clock parent, not just node1
            {
            //start to send network access request.
                //to stop the node_search tmr;
                osalTimerDeactivatee(&node_search_tmr);         
                //start to join the NW process.
                start_join_nw();
            }
#endif
        }
#ifndef ANTI_INTERFERE      
        if ((NW_BE_RUNNING == nw_st) || (NW_CENTRAL_SENDING_BEACON == nw_st))
#else
        if (((NW_BE_RUNNING == nw_st) && (bea_id == get_own_father_node())) // monitor our clock parent
             || (NW_CENTRAL_SENDING_BEACON == nw_st)) // to recv leaf-nodes
#endif
        {
            //to update the beacon monitor list upon the recevied beacon package
            bea_elem_t* elem = find_bea_info(bea_id);
            if (elem && elem->status == true)
            {
                nw_beacon_monitor_touch(elem);
#ifdef ANTI_INTERFERE                   
                //bea_mon_ticks is renewed by nw_beacon_monitor_touch().
                return;
#endif                  
            }
            else if (elem == NULL)
            {
                //to create bea monitor in lists
                u32 status = osalBlockGetApi((void**)&bea_mon, SDU_BLOCK, sizeof(bea_mon_list), 0, __func__,__LINE__);
                if ((TX_SUCCESS == status) && (TX_NULL != bea_mon))
                {
                    plLog(INF, "create bea monitor in lists:%u",bea_id);
                    status = TX_TRUE;
                    INSERT_NEW_BEA_INFO(bea_id, bea_mon);
                }
                else
                {
                    plLog(FATAL, "osalByteGet msgBuffPool status:%u", status);
                    status = TX_FALSE;
                    return;
                }
            }
            else
            {
            };
#ifndef ANTI_INTERFERE              
            //check whether the beacon monitor timer is running or not,
            // if it is not running ,then restart it.
            if (TX_SUCCESS == osalTimerInfoGet(&bea_mon_tmr, NULL, &tmr_active, NULL, NULL, NULL))
            {
                if (TX_FALSE == tmr_active)
                {
                    plLog(INF, "bea_mon_tmr not running\r\n");
                    u32 t = get_bea_mon_dura();
                    u32 s = TMR_MIN_TIME;
                    plLog(INF, "mon_tmr not running %d\r\n",t);
                    NW_RUN_TIMER(bea_mon_tmr, t < s ? s : t);
                }
            }
#endif          
        }
    }

    /* Restart the search as a root-election round, keeping the election timer
     * separate from the normal join-confirmation timers. */
    static void nw_enter_root_reselection(void)
    {
        u8 myId = get_own_node_id();
        localNodeInfos_t* local = get_local_node_infos();
        topo_t* topoPtr = get_topology();
        extern u8 join_cnf_count;
        extern u8 search_count;

        if (s_root_reselection_active)
        {
            plLog(INF, "MeshSync: root reselection already active myId=%d\n", myId);
            return;
        }

        plLog(INF, "MeshSync: root reselection start myId=%d oldFather=%d\n",
              myId, local->fatherNodeId);
        deactive_all_nw_timers();
        nw_beacon_monitor_suspend();

        if ((myId >= 1) && (myId <= MAX_NODE_NUM))
            topoPtr->heartbeat &= ~(1UL << (myId - 1));
        set_own_father_node(UNASSIGNED_NODE_ID);
        set_own_node_role(LEAF_NODE);
        local->layer = 0;
        local->txTaAdj = 0;
        local->updateRefClkEn = 0;

        search_count = 0;
        join_cnf_count = 0;
        s_root_resel_defer_rounds = 0;
        node_search_w_time_dura = ROOT_RESEL_SEARCH_DURA;
        s_root_reselection_active = TRUE;
        nw_st = NW_L1C_READY;
        if (NW_OK == start_find_net(ALL_NODES_LOST))
            nw_st = NW_WAIT_ROOT_RESEL;
    }

    void nw_research_beacon(u32 id_list, reset_cause rea)
    {
        //decide to start either cell search process or join network process upon rese_casue
        topo_t* tptr = get_topology();
        u8 local = get_own_node_id();
        u8 father = ((local >= 1) && (local <= MAX_NODE_NUM)) ?
                    tptr->fatherNodeId[local - 1] : UNASSIGNED_NODE_ID;
        BOOL fatherLost = (BOOL)((father >= 1) && (father <= MAX_NODE_NUM) &&
                                 (id_list & (1UL << (father - 1))));

        /* In a multi-hop mesh the loss of our parent clock must enter the
         * root-election/search path.  The old father_lost_dispose path only
         * swaps to another already-running father and can never elect node2
         * when node1 (the root) disappears. */
        if (!nw_local_is_root() &&
            (default_nw_type != NW_D2D) && (default_nw_type != NW_STAR) &&
            ((ALL_NODES_LOST == rea) || fatherLost))
        {
            plLog(INF, "MeshSync: clock path lost idList=0x%x cause=%d father=%d -> election\n",
                  id_list, rea, father);
            /* A smaller non-default-root father may still be alive and just
             * switched from child/proxy to root; keep its ID as a virtual
             * candidate for the bounded defer window handled by
             * nw_node_search_expire().  Do not hold root1: when the default
             * root is lost, the smallest survivor must take over immediately. */
            if (fatherLost && (father > 1U) && (father < local))
            {
                s_root_resel_priority_peer = father;
                plLog(INF, "MeshSync: root resel hold lost smaller father=%d myId=%d\n",
                      father, local);
            }
            else
            {
                s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
            }
            nw_enter_root_reselection();
            return;
        }

        if ( ALL_NODES_LOST == rea)
        {
            extern u8 join_cnf_count;
            extern u8 search_count;
            search_count =0;
            join_cnf_count =0;
            start_find_net(rea);
        }
        else
        {
            //check whether its father lost.
            if (fatherLost)
            {
                //father lost ,then start to find new father locally.
                if (NW_OK == father_lost_dispose(local))
                {
                    //star timer to monitor process
                    NW_RUN_TIMER(select_father_tmr, 0);
                    plLog(INF,"run father timer\n");
                    //update local routers.
                    extern void estab_router(u32 conn_map[], u8 src);
                    estab_router(tptr->connectMap,local);

                }
                else
                {
                    //todo: no father available ,how to do next?
                }
                //sent the 
            }
            else
            {
                plLog(ERR, "not start father timer %d ", id_list);
            }
        }
    }
    u32 count = 0;
 
    ///below macro definitions to create timers
#define TMR_CREAT(ptmr)  \
    do  \
    {    \
        nw_tmr_t* ptr = &(ptmr);  \
       if(strlen(ptr->name)>TMR_NAME_LEN) \
       { \
           plLog(ERR, "too long name %d\r\n", ptr->param);\
       }\
       u32 status = osalTimerCreate(ptr->tmr_addr, ptr->name,ptr->callback, ptr->param, ptr->tick, ptr->res_tick);\
       if(status) \
       { \
           plLog(ERR, "fail to create timer %s %d\r\n", ptr->name,ptr->param);  \
       }\
    }while (0);

    void release_bea_list(void)
    {
	    u32 status = 0;
    	bea_mon_list* iter = bea_lst;
		bea_mon_list* temp = NULL;
		while (iter!=NULL)
        {
        	temp = iter->next;
        	status = osalBlockPutApi((void *)iter,__func__,__LINE__);
            if(TX_SUCCESS == status)
            {
                plLog(TRC, "free beacon succ 0x%x",iter);
            }
            else
            {
                plLog(TRC, "Free beacon failed %d-0x%x", status,iter);
            }
			iter = temp;
		}
		bea_lst = NULL;
		
    }
    u32 nw_check_beacon_lst(bool * nodes_online)
    {
        bea_mon_list* iter = bea_lst;
        u32 curr_tick = osalTimeGet();
        u32 bea_bits = 0;
        *nodes_online = false;
        u32 status = 0;
        bea_mon_list* prev = bea_lst;
        while(iter!=NULL)
        {
            if (iter->elem.status)
            {
                if (IS_NODE_LOST(curr_tick, iter->elem.life_cycle_abort))
                {
                    bea_bits |= (1UL << (iter->elem.beaconid - 1));
                    bea_mon_list* next = iter->next;
                    //todo release the buffer.
                    status = osalBlockPutApi((void *)iter,__func__,__LINE__);
                    if(TX_SUCCESS == status)
                    {
                        // remove this node from lists
                        if (bea_lst == iter)
                        {
                            bea_lst = next;
                            prev = bea_lst;
                        }
                        else
                        {
                            prev->next = next;
                        }
                        plLog(TRC, "BEACON Free msgBody status");
                    }
                    else
                    {
                        iter->elem.status = false;
                        plLog(ERR, "Free BEACON msgBody status:%u", status);
                    }
					iter = next;
                }
                else
                {
                    prev = iter;
					iter = iter->next;
                    *nodes_online = true;
                }
            }
			else
			{
				prev=iter;
				iter=iter->next;
			}
        }
        if(*nodes_online == false)
        {
            //NO ONE CELL  in lists
            bea_lst = NULL;
        }
        return  bea_bits;
    }

    static void nw_clear_lost_nodes(u32 id_lst)
    {
        topo_t* topoPtr = get_topology();
        neighborList_t* nListPtr = get_neighbour_list();
        u8 i;

        for (i = 0; i < MAX_NODE_NUM; i++)
        {
            u32 bit = (1UL << i);
            if ((id_lst & bit) == 0)
                continue;

            memset(&nListPtr->node1Hop[i], 0, sizeof(nNodefor1Hop_t));
            nListPtr->node1Hop[i].heartBeatTim = 0xffff;

            topoPtr->heartbeat &= ~bit;
            /* Keep the last heartbeat timestamp.  The topology receive path in
             * this tree compares a relayed row against that stored timestamp;
             * resetting it to 0xffff would let a child's cached copy of the
             * dead root be accepted again and re-create the old root record. */
            topoPtr->connectMap[i] = 0;
            memset(&topoPtr->topoEle[i][0], 0, sizeof(topoPtr->topoEle[i]));
            topoPtr->fatherNodeId[i] = 0;
            topoPtr->role[i] = INVALID_NODE_TYPE;
            topoPtr->payloadLvl[i] = 0;
            topoPtr->taBaseCentra[i] = 0;
            plLog(INF,"id-%d lost and cleared\n",i+1);
            plLog(INF, "MeshSync: lost node %d removed from topology\n", i + 1);
        }
    }

    u32 bea_mon_tmr_handle(void)
    {
        u32 id_lst = 0;
        bool exist_node = false;
        id_lst = nw_check_beacon_lst(&exist_node);
        //update topo struct about the related beacons
        topo_t* topoPtr = get_topology();
        //below update the info of related node.
        u8  id = get_own_node_id();
        get_neighbour_list()->nListFor1HopMap &= ~id_lst;
        topoPtr->connectMap[id - 1] = get_neighbour_list()->nListFor1HopMap;
		if(id_lst)
		{
			topoPtr->updateFlag = 1;  //to make route recalucate.
#ifdef COEXIST_OPTI_EN
			if((id==1) && (default_nw_type == NW_D2D) )
			{
				coexist.master_slave_synced = FALSE;
			}
#endif				
		}
        if (id_lst)
        {
            nw_clear_lost_nodes(id_lst);
            topoPtr->updateFlag = 1;
        }
        //check whether one of the lost sync node is father node.then
        //need to reset nw_st  value
        plLog(TRC, "MON idlst %d fa %d exist %d \n",id_lst,get_father_id(),exist_node);
        /* nodeId is no longer a reliable root indicator: after re-election the
         * root can be node2 (or any other id).  Only the actual root state is
         * exempt from the leaf father-loss path. */
        if(!nw_local_is_root())
        {
            if (exist_node == false)
            {
                nw_st = NW_L1C_READY;
            }
            //check whether one of the lost sync node is father node.then
            //need to reset nw_st  value
            if (id_lst > 0  || (exist_node == false))  //some beacons invalidated
            {
                nw_research_beacon(id_lst, exist_node ? ALL_NODES_LOST+1:ALL_NODES_LOST);
            }
        }
        if(exist_node && (bea_lst != NULL) &&
           (nw_st != NW_WAIT_ROOT_RESEL) && !s_root_reselection_active)
        {
            //to calculate the next monitor time duration,and reschedue it.
            u32 t = get_bea_mon_dura();
            u32 s = TMR_MIN_TIME;
            NW_RUN_TIMER(bea_mon_tmr, t<s ? s:t);
            plLog(TRC, "MON %d\n", t);
        }	
        return NW_OK;
    }
    /// <summary>
    /// initialize of NW access functionary. mainly used to create NW layers timers
    /// </summary>
    /// <param name=""></param>



    void nw_LoadParaCfg()
    {        
#ifdef ZYNQ7035
                    // ZYNQ7035 hasnot usb, log should be outputted through network adapter.
       gst_nw_flash_mirror.nodeConfigInfo.trace_port = IP_PORT;
#endif
        extern u8 trace_port;
        trace_port = gst_nw_flash_mirror.nodeConfigInfo.trace_port;

        gulNvNodeBasicInfoLoadFlag = 1;

        nvInit_intfPara();
        
        //test flash
        //        nvm_node_basic_conf_t * ptr = (nvm_node_basic_conf_t*)&gst_nw_flash_mirror;
        //        FLASH_MIRROR_DATA_UPDATE(ptr->mac_addr.addr+2000,dev_addr,6);
        //        localNodeInfos_t* ptr3 = get_local_node_infos();


      APP_NW_NODE_PARAM_CONFIG_MSG_S stAppNwNodeParaCfg = {0};
      node_config_info_t *pNodeCfgInfo =  &gst_nw_flash_mirror.nodeConfigInfo;


      stAppNwNodeParaCfg.nodeIdBit = 1;
      stAppNwNodeParaCfg.nodeId = pNodeCfgInfo->nodeId;

      stAppNwNodeParaCfg.nwTypeBit = 1;
      stAppNwNodeParaCfg.nwType = pNodeCfgInfo->nwType;
      
      stAppNwNodeParaCfg.freqBandBit = 1;
      stAppNwNodeParaCfg.freqBand = pNodeCfgInfo->freqBand;


    #if 0
    //for debug for debug for debug for debug for debug
      if (stAppNwNodeParaCfg.freqBand != 1400000)
      {
        ps_nvm_delete(NVM_NW_ID);
      }
    #endif
      stAppNwNodeParaCfg.bandwidthBit = 1;
      stAppNwNodeParaCfg.bw = pNodeCfgInfo->bw;

      stAppNwNodeParaCfg.txPowerBit = 1;
      stAppNwNodeParaCfg.txPower = pNodeCfgInfo->txPower;

      stAppNwNodeParaCfg.taSyncPerdBit = 1;
      stAppNwNodeParaCfg.taSyncPerd = pNodeCfgInfo->taSyncPerd;

      stAppNwNodeParaCfg.categoryBit = 1;
      stAppNwNodeParaCfg.category = pNodeCfgInfo->category;

      stAppNwNodeParaCfg.tx_ante_bit = 1;
      stAppNwNodeParaCfg.tx_ante_bitmap = pNodeCfgInfo->tx_ante_bitmap;

      stAppNwNodeParaCfg.rx_ante_bit = 1;
      stAppNwNodeParaCfg.rx_ante_bitmap = pNodeCfgInfo->rx_ante_bitmap;
      
      stAppNwNodeParaCfg.nwIdBit = 1;
      stAppNwNodeParaCfg.nwId = pNodeCfgInfo->nwId;

      stAppNwNodeParaCfg.gapTypeBit = 1;
      stAppNwNodeParaCfg.gapType = pNodeCfgInfo->gapType;

      nw_node_param_config(&stAppNwNodeParaCfg);

      printf("nv: nwType:%d,tddRatio:%d\r\n",pNodeCfgInfo->nwType,pNodeCfgInfo->tddRatio);

      #ifdef ANTI_INTERFERE
      if (NW_D2D == pNodeCfgInfo->nwType || NW_STAR == pNodeCfgInfo->nwType)
      {
          default_nw_type = pNodeCfgInfo->nwType;

          if (NW_D2D == pNodeCfgInfo->nwType)
          {
            default_d2d_sf_config = (pNodeCfgInfo->tddRatio > D2D_CONFIG_11)?(D2D_CONFIG_11):(pNodeCfgInfo->tddRatio);
          }
          
          else
          {
            default_star_sf_config = (pNodeCfgInfo->tddRatio > STAR_CONFIG_4)?(STAR_CONFIG_4):(pNodeCfgInfo->tddRatio);
          }
      }
      #else
      
        if (default_nw_type == NW_MESH_D2D)
          {
              if (gst_nw_flash_mirror.nodeConfigInfo.tddRatio <= D2D_CONFIG_10)
              {
                  default_d2d_sf_config = gst_nw_flash_mirror.nodeConfigInfo.tddRatio;
              }
          }
          else //if(DEFAULT_NW_TYPE == NW_D2D)
          {
              if (gst_nw_flash_mirror.nodeConfigInfo.tddRatio <= STAR_CONFIG_4)
              {
                  default_star_sf_config = gst_nw_flash_mirror.nodeConfigInfo.tddRatio;
              }
          }
      
      #endif
      printf("used: nwType:%d,d2d_tddRatio:%d,star_tddRatio:%d\r\n",default_nw_type,default_d2d_sf_config,default_star_sf_config);


    }

    void nw_saveNodeConfigInfo()
    {
        nvm_node_basic_conf_t *pstNodeInfo = nw_getNvmNodeBasicConf();    
        localNodeInfos_t* pLocalNodeInfos = get_local_node_infos();

        //xil_printf("%s,entry \r\n",__func__);

         pstNodeInfo->nodeConfigInfo.nodeId = pLocalNodeInfos->nodeId;

         pstNodeInfo->nodeConfigInfo.nwType = pLocalNodeInfos->netType;

         pstNodeInfo->nodeConfigInfo.freqBand = pLocalNodeInfos->freqBand;

         pstNodeInfo->nodeConfigInfo.bw = pLocalNodeInfos->bw;

         pstNodeInfo->nodeConfigInfo.txPower = pLocalNodeInfos->txPower;

         pstNodeInfo->nodeConfigInfo.taSyncPerd = pLocalNodeInfos->taSyncPeriod;

         pstNodeInfo->nodeConfigInfo.category = pLocalNodeInfos->node_category;

         pstNodeInfo->nodeConfigInfo.tx_ante_bitmap = pLocalNodeInfos->tx_ante_bitmap;

         pstNodeInfo->nodeConfigInfo.rx_ante_bitmap = pLocalNodeInfos->rx_ante_bitmap;
        #ifndef WIN32
            ps_nvm_write(AT_CMD_TASK_ID,NVM_NW_ID,pstNodeInfo,sizeof(nvm_node_basic_conf_t),1);
        #endif
    }
    
    void nw_init(void)
    {
        //count = _tx_time_get();
        //printf("tmr tick %d\n",count); //to do 0711
        for (u8 i = 0; i < (sizeof(reg_tmr) / sizeof(nw_tmr_t)); i++)
        {
            if (reg_tmr[i].tmr_addr != NULL)
            {
                TMR_CREAT(reg_tmr[i]);
            }
        }
#ifdef ZYNQ7S
        extern void dsp_logmem_init(void);
        dsp_logmem_init();
#endif
        extern u8 bin_mem[32*1024+sizeof(trace_mem_ctl_t)];
        ((trace_mem_ctl_t*)bin_mem)->r_pos = ((trace_mem_ctl_t*)bin_mem)->w_pos =0;
        //initialize route process.
        rout_process_init();
        global1 = _tx_time_get();
        //releas TX_MAC_BUFF semaphore
        extern OSAL_SEMAPHORE tx_mac_buff_sem;
        osalSemPost(&tx_mac_buff_sem);
        osalSemPost(&topo_sem);
        //calc period of reference clock.
        reviseSysClkUpdatePeriod();
        memset(&supFrameRecStru, 0, sizeof(supFrameRecStru_t));
#ifdef ANTI_INTERFERE       
        init_intf_param_infos();
#endif
#ifdef COEXIST_OPTI_EN
 		memset(&coexist,0,sizeof(coexist));
		coexist.beacon_sent_count = -1;
#endif
        f_handler_st = NW_NORMAL;
        //nw_nvm_init();
    }

    /// <summary>
    ///  create and pack the beacon info with ctrl head.
    /// </summary>
    /// <param name="bea_info">output memmory pointer that hold beacon pdu</param>
    /// <returns></returns>
    static u16 create_pack_beacon(u8** bea_info)
    {
        int status = TX_SUCCESS;
        u16 len = 0;
        u8* ppmsgbody = NULL;
        status = osalBlockGetApi((void **)&ppmsgbody, NW_SDU_BLOCK, MAX_NW_SDU_SIZE, 0, __func__,__LINE__);
        if(status != TX_SUCCESS)
        {
            plLog(ERR, "fun:%s, sduPool memory alloc fail. \n", __func__);
            return 0;
        }
#ifndef ANTI_INTERFERE      
        len = nw_beacon_generate(ppmsgbody, TRUE, TRUE, TRUE);
#else
        len = nw_beacon_generate_new(ppmsgbody, TRUE);
#endif
        *bea_info = ppmsgbody;
        return len;
    }

    /// <summary>
    /// node create network if no sinal of mesh network arround.cofigure beacon 
    /// information to tx_mac and send message to notify L1C as well.
    /// </summary>
    /// <param name=""></param>
    /// <returns> SUCESS : NW_OK  
    ///           FAILE : NW_ERR</returns>
    u8 create_network(void)
    {
        u8* bea_pdu = TX_NULL;
        u16 len = 0;
        u8 myNodeId = get_own_node_id();
        //centra_node_init();  //init by centra node config
        //create and pack beacon PDU.
        len = create_pack_beacon(&bea_pdu);
        plLog(INF, "create network  bea len %d\n",len);
        if (TX_NULL == bea_pdu || len==0)
        {
            plLog(ERR, "fail to create network\n");
            return NW_ERR;
        }

        extern u8 app_st;
        app_st = APP_ONLINE;
        // sent to tx_mac QUE.
        put_ctlmsg_inbuff(NW_CONFIG_AND_MAGEMENT, bea_pdu, len);

        //notify L1C to trigger beacon sending event.
        // NW_L1C_START_BEACON_TX_IND
        NW_L1C_START_BEACON_TX_MSG_S* ppmsgbody = NULL;
        int status = TX_NO_MEMORY;
        status = osalBlockGetApi((void**)&ppmsgbody, MSG_BLOCK, sizeof(NW_L1C_START_BEACON_TX_MSG_S), 0, __func__, __LINE__);
        if (TX_SUCCESS == status)
        {
            //TODO: to set the message body.
            ppmsgbody->frame = myNodeId -1;
            ppmsgbody->nodeid = myNodeId;
            ppmsgbody->mcs = MAX_BEACON_MCS;
            ppmsgbody->txpower = MAX_TRANS_POWER;
            status = ps_SendMsg(NW_TASK_ID, NW_L1C_START_BEACON_TX_IND, test_switch ? NW_TEST_TASK_ID :L1C_TASK_ID, (u32*)ppmsgbody, sizeof(NW_L1C_START_BEACON_TX_MSG_S));
            if(status)
            {
                plLog(ERR,"To send NW_L1C_START_BEACON_TX_IND failed\n");
                return NW_ERR;
            }
        }
        else
        {
            plLog(ERR,"%s memory apply failed\n",__FUNCTION__);
            return NW_ERR;
        }
        nw_st = NW_CENTRAL_SENDING_BEACON;
        return NW_OK;
    }

#define ONCE_B_F_SLAVE
    /// <summary>
    ///  to do stuff in an expected subframe.
    /// </summary>
    /// <param name="c_sf">currently subframe</param>
    void done_for_currsf(u8 c_sf, u8 c_rf, u16 supf)
    {
        //TODO: if this function could not be finished in one subframe duration, 
        // then consider to swtich off interrupts not to be blocked by other thread.
        u8 sf = c_sf;

        u8 rf = c_rf;
        topo_t* topoPtr = get_topology();
        u8 myNodeId = get_own_node_id(); 
        {
            static u8 prev_sf1 = 0xFF;
            u8 cur_sf1 = get_local_node_infos()->sfAssignMap[2][1].action;
            if (cur_sf1 != prev_sf1)
            {
                plLog(INF, "FIDBG sf1chg: rf=%u sf=%u sf1 %u->%u nodeId=%u\r\n",
                    (unsigned int)rf, (unsigned int)sf, (unsigned int)prev_sf1,
                    (unsigned int)cur_sf1, (unsigned int)get_local_node_infos()->sfAssignMap[2][1].nodeId);
                prev_sf1 = cur_sf1;
            }
        }

#ifdef PS_TEST
        if (test_switch)
        { 
            extern s8 test_sf_conf;
            sf = test_sf_conf > 0 ? test_sf_conf:c_sf;
        }
#endif
        extern u8 appointed_fater_id;

        if(supFrameRecStru.superFrameFlag > 0)
        {
            plLog(TRC, "superframeflag %d rf %d\r\n", supFrameRecStru.superFrameFlag,sf);
			if(DEFAULT_NW_TYPE != NW_D2D)
			{
	            if((supFrameRecStru.superFrameFlag == 6) && (sf == 9))
	            {
	                NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S* msgbody = TX_NULL;
	                if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S), 0, __func__, __LINE__))
	                {
	                    msgbody->newSupframe = supFrameRecStru.newSuperFrameSn;
	                    msgbody->oldSupframe = supFrameRecStru.oldSuperFrameSn;
	                    msgbody->newRadioframe = supFrameRecStru.newRadioFrameSn;
	                    msgbody->oldRadioframe = supFrameRecStru.oldRadioFrameSn;
	                    msgbody->reason = DIFFER_WITH_FATHER_NODE;
	                    ps_SendMsg(NW_TASK_ID, NW_L1C_SUPERFRAME_NO_UPDATA_REQ, L1C_TASK_ID, (u32*)msgbody, sizeof(NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S));
	                }
	                supFrameRecStru.superFrameFlag = 0;         
	            }
	            else if((supFrameRecStru.superFrameFlag < 6) && (sf < 9))
	            {
	                supFrameRecStru.superFrameFlag++;
	            }
	            /* there is abnormal and abandon updating. */
	            else
	            {
	                supFrameRecStru.superFrameFlag = 0;   
	            }
			}
			else
			{
			    NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S* msgbody = TX_NULL;
                if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S), 0, __func__, __LINE__))
                {
                    msgbody->newSupframe = supFrameRecStru.newSuperFrameSn;
                    msgbody->oldSupframe = supFrameRecStru.oldSuperFrameSn;
                    msgbody->newRadioframe = supFrameRecStru.newRadioFrameSn;
                    msgbody->oldRadioframe = supFrameRecStru.oldRadioFrameSn;
                    msgbody->reason = DIFFER_WITH_FATHER_NODE;
                    ps_SendMsg(NW_TASK_ID, NW_L1C_SUPERFRAME_NO_UPDATA_REQ, L1C_TASK_ID, (u32*)msgbody, sizeof(NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S));
                }
                supFrameRecStru.superFrameFlag = 0;  
			}
        }
#ifndef DYN_SF_SCHDL
        u8 idx = (rf / RF_NUM_IN_REGION);
#ifdef DYNAMIC_SF_ALLOC
        BOOL centralDue = (BOOL)((default_nw_type == NW_MESH) &&
            ((rf % NW_RG_ALLOC_PERIOD_FRAMES) == 0) &&
            (s_lastCentralAllocRf != rf));
#else
        BOOL centralDue = FALSE;
#endif
#ifdef DYNAMIC_SF_ALLOC
        /* Rebuild the schedule when max_node_cnt changed via AT (AT+SCFG
         * networkSize / AT+intfDecNetwork).  Run on the 80ms period boundary
         * so the SF0/SF1 ownership grid is not torn down mid-frame. */
        if (g_nw_sched_reinit_req &&
            ((rf % NW_RG_ALLOC_PERIOD_FRAMES) == 0) && (sf == 0))
        {
            g_nw_sched_reinit_req = 0;
            nw_resource_grant_init(max_node_cnt);
        }
#endif
        /*! Do pre-assignment in every schedule region.*/
        if ((rf % RF_NUM_IN_REGION == 0) &&
            ((sf == 0) || centralDue) &&
            (nw_st > NW_START_NODE_DETECT))
        {
            if(default_nw_type == NW_MESH)
            {
#ifdef DYNAMIC_SF_ALLOC
                if(centralDue)
                {
                    s_lastCentralAllocRf = rf;
                    nw_resource_grant_periodic_update();  //dynamic FI-based allocation
                }
#else
                nw_tx_rx_sf_schdl(idx, RF_NUM_IN_REGION, 0);  //update tx sf assignment table
#endif
            }
            else if((default_nw_type == NW_STAR) && (myNodeId == 1) && (sf == 0))
            {
                nw_tx_rx_sf_schdl_with_interfer(idx, RF_NUM_IN_REGION, 0);
            }
        }
#endif
            
        plLog(TRC, "done_sf st  %d sf %d rf %d,max_node_cnt:%u:myNodeId:%u\r\n", nw_st,sf,c_rf,max_node_cnt,myNodeId);
        if (((nw_st == NW_W_ACCESS_TIMING) || (nw_st == NW_W_UPDATE_RECV_WIN)
			 || (nw_st == NW_W_JOIN_IN_NW_CNF))  //need to update reference clock and
            && (sf< SUB_FRAME_7))
        {
            //adjust the referenceClock with selected father_id.
            // and then need to call update_rcvWindow_selectFatherNode in 7th subframe.
            if (waitForRefClkUpdate == 1)  /*bug #2243*/
            {
                if (!update_ReferenceClock_selectFatherNode(appointed_fater_id))
                {
                    plLog(ERR, "update ref clk failed %d \r\n", appointed_fater_id);
                }
                waitForRefClkUpdate = 0;
            }
#ifndef ANTI_INTERFERE
            if((SUB_FRAME_4 == sf) && (rf == ((myNodeId +32 - 2)%32)))
#else
            //according to new SF0/1 schedule, the sub_nodes take SF0/1 in odds RF. 
            //central nodes always takes SF0/1 in even RF.
            //note:1. currenlty max_node_cnt only support one in {2,4,16,32}
            //     2. access message needs to be ready in even RF, and sent to air at next frame in itself SF0/1 timing.
#ifdef ONCE_B_F_SLAVE
			if((SUB_FRAME_4 == sf) && (rf % 2 == 0) && (rf/2 == ((myNodeId +32 - 2)%32)))
#else
            if((SUB_FRAME_4 == sf) && (rf % 2 == 0)&&(((rf/2) % (max_node_cnt-1)) == (myNodeId-2)))  
#endif
#endif
            //if(SUB_FRAME_4 == sf) 
            {
                set_own_node_role(LEAF_NODE);

                if(NW_OK == create_send_msg3(appointed_fater_id))
                {
                    if(nw_st != NW_W_JOIN_IN_NW_CNF)
                        nw_st = NW_W_UPDATE_RECV_WIN;
                    plLog(INF,"msg3 is sent! \r\n");
                    plLog(INF, "MeshSync: send msg3 father=%d\n", appointed_fater_id);
                    NW_RUN_TIMER(w_join_nw_cnf_tmr, w_join_cnf_time_dura);					
                }
                else
                {
                    //start w_join_nw_cnf_tmr directly,and wait for next time to try.
                    nw_st = NW_W_JOIN_IN_NW_CNF;
                    NW_RUN_TIMER(w_join_nw_cnf_tmr, w_join_cnf_time_dura);
                }
            }
            
        }
        else if ((sf == SUB_FRAME_7)
            &&(nw_st == NW_W_UPDATE_RECV_WIN))
        {
            update_rcvWindow_selectFatherNode();
            nw_st = NW_W_JOIN_IN_NW_CNF;
        }
        else if ((sf == SUB_FRAME_7)
            && (nw_st == NW_W_UPDATE_RECV_WIN_MSG2))
        {
            update_rcvWindow_rcvMsg2();
            nw_st = NW_BE_RUNNING;  
            /* Make our own topology record immediately visible in the beacon:
             * the self entry carries the father/role/TA other nodes use to
             * rank us as a potential parent. */
            if ((myNodeId >= 1) && (myNodeId <= MAX_NODE_NUM))
            {
                topoPtr->heartbeat |= (1UL << (myNodeId - 1));
            }
            s_root_reselection_active = FALSE;
            s_root_resel_defer_rounds = 0;
            s_root_resel_priority_peer = UNASSIGNED_NODE_ID;
            nw_beacon_monitor_rebuild();
            plLog(INF, "MeshSync: join success father=%d txTaAdj=%d layer=%d\n",
                  get_own_father_node(), get_local_node_infos()->txTaAdj, get_local_node_infos()->layer);
            join_in_nw_succ();
            estab_router(topoPtr->connectMap, myNodeId);  // establish route table
        }
		plLog(INF, "done_sf st(nwType:%d) %d sf %d rf %d, isNwSysClkAdjFrame %d,Nmax_node_cnt:%u:myNodeId:%u\r\n",default_nw_type, nw_st,sf,c_rf,isNwSysClkAdjFrame(),max_node_cnt,myNodeId);	
        /*! To do global TA adjustment. */  
        //under DL_SYNC stauts except either the node is just on selecting father  or just receving MSG2 frame.
        //and under DL_UL_SYNC time, node should dispose global TA adjustment at sf7.
        if((nw_st == NW_BE_RUNNING || nw_st == NW_W_JOIN_IN_NW_CNF || nw_st == NW_W_ACCESS_TIMING) && (sf == SUB_FRAME_7) && isNwSysClkAdjFrame())
        {
            update_ReferenceClock_globalSysClkAdj();  
            update_rcvWindow_globalSysClkAdj();        // global TA adjust
            if (nw_st == NW_BE_RUNNING){ // only consider for DL_SYNC status
                calcNextMomentOfSysClkAdj(0);  
            }
            else{
                calcNextMomentOfSysClkAdj(0);     //recalc next adjustment time
            }
        }

        if(sf == 0 && rf == 1){
            //[PS_SYNC!!!]if calling at superFrame boundary, then conflict with L1's sf_type
            calcNextMomentOfSysClkAdj(0);
            //SF0 DL limitation sceheme
            //calcNextMomentOfSysClkAdj(0); //pre-check according to setted period
            //calcNextMomentOfSysClkAdj(1); //insure SF9+SF0 with DL
                  	
        }

        /*! Generate beacon sdu and put into ctrl buffer. */
        sf_schdl_t(*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
        /*! It is time to generate beacon sdu. */
        if ((sf == SUB_FRAME_3) && (sfSchdlPtr[(rf + 1)%32][0].action == SF_TX_BEACON_SF0) && ((nw_st == NW_BE_RUNNING) || (nw_st == NW_CENTRAL_SENDING_BEACON)))
        {
            u8* bea_pdu = TX_NULL;
            u16 len = 0;
			static u8 expect_fn = 0xff;
			static u8 curr_fn = 0;
			static u32 total_lost_beas_nw = 0;
            //create and pack beacon PDU.
            len = create_pack_beacon(&bea_pdu);
            if(len>0)
            {
                // put beacon sdu into tx_mac QUE.
                put_ctlmsg_inbuff(NW_CONFIG_AND_MAGEMENT, bea_pdu, len);
            }
            else
            {
                //todo:dengyiyun
                plLog(ERR, "pack beacon fail \n");
           }
			//check beas
			curr_fn = (rf+1)%32;
			if((expect_fn != curr_fn) && (expect_fn != 0xff))
			{
				u8 lost = curr_fn > expect_fn ? (curr_fn - expect_fn)>>1: (curr_fn - expect_fn +32)>>1;
				total_lost_beas_nw+=lost;
				plLog(INF,"anti:lost nw bea expect %d curr %d total lost %d",expect_fn,curr_fn,total_lost_beas_nw);
				
			}
			expect_fn = (curr_fn +2)%32;
        }       

#ifdef ANTI_INTERFERE
		// pack cnf message advanced by 5 slots. actually sent in slot1.
		if ((myNodeId==1)&&(sf == SUB_FRAME_6) && (sfSchdlPtr[(rf + 1)%32][0].action == SF_TX_BEACON_SF0 || sfSchdlPtr[(rf + 1)%32][1].action == SF_TX_CTRL_DATA ) && (nw_st == NW_CENTRAL_SENDING_BEACON))
		{
			s8 result = 0;
			if((result = pack_join_cnf_msg()) != NW_OK)
			{
				plLog(INF,"failed to send join cnf msg %d",result);
			}
		}

		if(nw_st >= NW_BE_RUNNING)
		{
            intf_dec_timeTrig_handle(supf,rf,sf);
        }
#endif		

#if !defined(WIN32) && defined(DYN_SF_SCHDL)
        if( ((rf == FIRST_SCHDL_POINT) || (rf == SECND_SCHDL_POINT)) && (sf == 0))
        {
            u8 half_flag = (rf == FIRST_SCHDL_POINT)? 1 : 0;
            
            if(myNodeId == 1)
            {
                nw_sf_scheduler(half_flag);
            }
            else
            {
                nw_set_fixed_sf_and_act(half_flag, supf);
            }
        }

        if(    ( (rf == 31) || (rf == 0) || (rf == 1) || (rf == 2) || (rf == 15) || (rf == 16) || (rf == 17) || (rf == 18) )
            && (sf == SUB_FRAME_4) && (myNodeId == CENTER_NODE_ID) && (nw_st >= NW_CENTRAL_SENDING_BEACON))
        {
            if(0 == nw_pre_band_conf_sdu())
            {
                plLog(ERR,"Sf_grant_sdu NOT putted in ctrl buffer. \r\n");
            }
        }

        if( ((rf == 4) || (rf == 20)) && (sf == 0) && (myNodeId != 1))
        {
            nw_clr_bConfCnt();
        }
#endif

#ifndef DYN_SF_SCHDL
        extern u32 sfNums[32];
        if(((supf % 32) == 0) && (rf == 0) && (sf == 0) && (nw_st >= NW_BE_RUNNING))
        {
            plLog(INF,"Data Sf statistics: Node 1 : %lu, Node 2: %lu. Node3: %lu. Node4: %lu. \r\n", sfNums[0], sfNums[1],sfNums[2],sfNums[3]);
        }
#endif

#ifdef COEXIST_OPTI_EN
		if(coexist.master_sync_root_start && (sf == SUB_FRAME_2) && (myNodeId==1))
		{
		// dsp HAS send LAST confirm message to air. so need to take the sync IEs into effect with DSP.
            coexist.master_sync_root_start = FALSE;
		// pack new message TO l1c to sync
			sync_with_root_clk();
            coexist.master_synced_slave_start = TRUE;  //start to sync
		}
#endif
        
    }

    /// <summary>
    /// check wether need to wait for some expected sub frame in the future.
    /// </summary>
    /// <param name=""></param>
    /// <returns>ture: need to check the subframe to do sth.</returns>
    ///          false: no need to check the subframe.
      _NO_INSTRUMENT_   BOOL need_wait_for_sf(void)
    {
        return ((nw_st == NW_W_UPDATE_RECV_WIN_MSG2)
            || (NW_W_UPDATE_RECV_WIN == nw_st)
            || (NW_W_ACCESS_TIMING == nw_st));
    }

    /// <summary>
    ///  test the timers in NW ACCESS procdure.
    /// </summary>
    /// <param name=""></param>
    void test_timers_oper(u32 tid)
    {
        nw_tmr_t* tmrlist = reg_tmr;
        while (tmrlist->param != tid)
            tmrlist++;
        if(tmrlist->tmr_addr)
            NW_RUN_TIMER(*tmrlist->tmr_addr, 0);
    }
    /// <summary>
    /// init for NW to start network search .
    /// </summary>
    /// <param name=""></param>
    void nw_sys_power_on(L1C_NW_SYS_POWER_ON_MSG_S* msgBody)
    {
        u8 ownNodeId = get_own_node_id();
        nw_st = NW_L1C_READY;
#ifdef COEXIST_OPTI_EN		
		if(ownNodeId == 1)
		{
			coexist.seq = 0xff;    //should not equal to 0, make difference to  slave at first start.
		}
#endif		
#ifndef ANTI_INTERFERE
        localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
        if(ownNodeId == rootNodeId)
        {
            deactive_all_nw_timers();
            l1c.carrier_freq = pLocalNodeInfo->freqBand;
            l1c.networkId = pLocalNodeInfo->networkId;
            count = 0;
            centra_node_init();
            //TODO: report to upper laer.
            //current node create network by itself
            #if !defined(DYN_SF_SCHDL) && defined(STATIC_SF_ALLOC)
            /*! Centra node initalizes dynamic or static sf scheduler table. */
#ifdef DYNAMIC_SF_ALLOC
            nw_resource_grant_init(max_node_cnt);
#else
            nw_sf_schdl_table_calc(max_node_cnt);
			if(default_nw_type != NW_MESH_D2D)
			{
                nw_tx_rx_sf_schdl(0, RF_NUM_IN_REGION, 1);  //first allocation sf
			}
#endif
            #endif
            create_network();
            //call the API to initialize the central node.   
        }
        else
        {
            start_find_net(NORMAL_RESET);
        }
#else
        NW_L1C_INTERFERENCE_DETECT_S* msgbody = NULL;
        intfParamInfos_t* intpara = get_intf_param_infos();
        if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(NW_L1C_INTERFERENCE_DETECT_S), 0, __func__, __LINE__)) 
        {
            msgbody->intfDetMode = ownNodeId==1?CENTRAL_INIT_INTF_DETECT:NODE_INIT_INTF_DETECT;
            msgbody->dectCycNum = intpara->init_dectCycNum;
            msgbody->freqSwitchMode = intpara->init_freqSwitchMode;
            msgbody->dectProcMode = intpara->init_dectProcMode;
            ps_SendMsg(NW_TASK_ID, NW_L1C_INTERFERENCE_DETECT, test_switch? NW_TEST_TASK_ID : L1C_TASK_ID, (u32*)msgbody, sizeof(NW_L1C_INTERFERENCE_DETECT_S));
            nw_st = NW_INIT_INTF_DETECT;
        }
        else
        {
            plLog(ERR, "no mem resource\n");
        }
#endif
    }

    /// <summary>
    ///  to deactive all the timers in NW, only for the test script running purpose.
    /// </summary>
    /// <param name=""></param>
      _NO_INSTRUMENT_  
    void deactive_all_nw_timers(void)
    {
        osalTimerDeactivatee(&w_join_nw_cnf_tmr);
        osalTimerDeactivatee(&node_search_tmr);
        osalTimerDeactivatee(&beacon_recv_tmr);
        osalTimerDeactivatee(&root_probe_tmr);
#ifdef PS_TEST		
        osalTimerDeactivatee(&sim_msg_tmr);
#endif
        osalTimerDeactivatee(&select_father_tmr);
        nw_st = NW_L1C_READY;
    }

#ifndef WIN32
      void FLASH_MIRROR_DATA_UPDATE(u8* dest,u8* src,u32 len)
      {
          if((dest<(u8*)&gst_nw_flash_mirror)||(dest>(u8*)&gst_nw_flash_mirror + sizeof(nvm_node_basic_conf_t))) \
          {
              plLog(ERR,"bad NW nvm mirror addr\n");\
              return;
          };
          if(memcmp(dest,src,len)==0)
          {
              plLog(ERR, "same value as in cached\n");
              return;
          }
          extern bool nw_flash_mirror_update;
          nw_flash_mirror_update = true;
          memcpy(dest,src,len);
          extern OSAL_TIMER flash_mirror_mon_tmr;
          NW_RUN_TIMER(flash_mirror_mon_tmr,0);
      }
  _NO_INSTRUMENT_  
    s8 nw_write_data2flash(void)
    {
        nw_flash_mirror_update = false;
        plLog(INF, "nw save to flash\n");
        return ps_nvm_write(NW_TASK_ID, NVM_NW_ID, &gst_nw_flash_mirror, sizeof(nvm_node_basic_conf_t), false);
    }

#endif

#ifdef ANTI_INTERFERE
    void beacon_lost(u32 curr_time)
    {
        u32 id_lst = 0;
        bool exist_node = false;
        id_lst = nw_check_beacon_lst(&exist_node);
        //update topo struct about the related beacons
        topo_t* topoPtr = get_topology();
        //below update the info of related node.
        u8  id = get_own_node_id();
        topoPtr->connectMap[id - 1] &= ~id_lst;
        get_neighbour_list()->nListFor1HopMap &= ~id_lst;
		if(id_lst)
		{
			plLog(INF,"lost and clear %x\n", id_lst);
	        nw_clear_lost_nodes(id_lst);
	        topoPtr->updateFlag = 1;  //to make route recalucate.
#ifdef COEXIST_OPTI_EN
			if((id==1) && (default_nw_type == NW_D2D) )
			{
				coexist.master_slave_synced = FALSE;
			}
#endif
		}
        //check whether one of the lost sync node is father node.then
        //need to reset nw_st  value
        plLog(TRC, "MON idlst %d fa %d exist %d \n",id_lst,get_father_id(),exist_node);
        if(!nw_local_is_root() && id_lst)
        {
            if (exist_node == false)
            {
                nw_st = NW_L1C_READY;
            }
            //check whether one of the lost sync node is father node.then
            //need to reset nw_st  value
            if (id_lst > 0  || (exist_node == false))  //some beacons invalidated
            {
            	plLog(INF,"lost father\n", id_lst);
                nw_research_beacon(id_lst, exist_node ? ALL_NODES_LOST+1:ALL_NODES_LOST);
            }
        }
        if(exist_node)
        {
            //to calculate the next monitor time duration,and reschedue it.
            u32 t = get_bea_mon_dura();
            u32 s = TMR_MIN_TIME;
            bea_mon_ticks += t<s ? s:t;
        }

    }

    void create_network_after_intfdect(void)
    {
        localNodeInfos_t* pLocalNodeInfo = get_local_node_infos();
        if ((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR))
        {
            deactive_all_nw_timers();
            l1c.carrier_freq = pLocalNodeInfo->freqBand;
            l1c.networkId = pLocalNodeInfo->networkId;
            count = 0;
            centra_node_init();
#if !defined(DYN_SF_SCHDL) && defined(STATIC_SF_ALLOC)
            /*! Centra node initalizes static sf scheduler table. */
            if (default_nw_type == NW_STAR)
            {
                nw_tx_rx_sf_schdl_with_interfer(0, RF_NUM_IN_REGION, 1);  //first allocation sf
            }
#endif
            create_network();
            //call the API to initialize the central node.  
         }         
    }
#endif


	/**
	 ****************************************************************************************
	 * @brief API for upper layer to check current PS status
	 *
	 * @param[out] u32	  current PS status.
	 *
	 ****************************************************************************************
	 */

	u32 get_ps_status(void)
	{
		u8 id = get_own_node_id();
		u32 status = nw_st;
		if(status == NW_IDLE)
		{
			return PS_READY;
		}	
		if(id == rootNodeId)//master side
		{	
			/* root may be any node id after re-election; read this node's
			 * own connectivity row rather than the original root1 row. */
			u32 map = get_own_connectMap(id);
			if((status == NW_CENTRAL_SENDING_BEACON) && (map>0))
				return PS_ONLINE;
			else if (status == NW_CENTRAL_SENDING_BEACON)
				return PS_OFFLINE;
			else
				return PS_WRONG;
		}
		else // slave side
		{
		    if(status == NW_BE_RUNNING)
				return PS_ONLINE;
			if(status  < NW_BE_RUNNING )
				return PS_OFFLINE;
			return 	PS_WRONG;
		}
	}


/**
 ****************************************************************************************
 * @brief to pack join confirm message
 *
 * @param[out] u32	  current PS status.
 *
 ****************************************************************************************
 */
#ifdef ANTI_INTERFERE
s8 pack_join_cnf_msg(void)
{
	u32 len = 0;
	u32 status;
	u8* ppmsgbody = NULL;
	if(cnf_msg_mon.node_num == 0)
	{
		return 0;
	}
	status = osalBlockGetApi((void **)&ppmsgbody, SDU_BLOCK, len = sizeof(ctrl_msg_t) + sizeof(RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_V2_S) +cnf_msg_mon.node_num*sizeof(node_acc_info_t), 0, __func__,__LINE__);
	if (status != TX_SUCCESS)
	{
		plLog(ERR, "memory apply failed");
		return -4;
	}
	ctrl_msg_t* sdubody = (ctrl_msg_t*) ppmsgbody;

	RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_V2_S* conf_msg = (RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_V2_S* )(sdubody->msgbody);
	sdubody->msg_type = NW_JOIN_IN_NW_CONFIRM;
	u8 n,m=0;
	if (conf_msg)
	{
		conf_msg->node_num = cnf_msg_mon.node_num;
		conf_msg->networkId = get_networkId();
	    node_acc_info_t* acc_cnf_node_ptr = conf_msg->acc_info;
		for(n=0;n<MAX_NODES_IN_SON;n++)
		{
	    	if(cnf_msg_mon.node_map & (1<<n)  && cnf_msg_mon.retry[n]<MAX_JOIN_CNF_MSG_RETRIES)
	    	{
				memcpy(acc_cnf_node_ptr,&cached_join_cnf[n],sizeof(node_acc_info_t));
				/* Use the father's values at transmit time so a global clock
				 * adjustment between MSG3 and the batched MSG2 is reflected. */
				acc_cnf_node_ptr->father_ta_adj = get_local_node_infos()->txTaAdj;
				acc_cnf_node_ptr->father_clock_rank = get_local_node_infos()->layer;
				cnf_msg_mon.retry[n]++;
#ifdef COEXIST_OPTI_EN
				if (cnf_msg_mon.retry[n] == MAX_JOIN_CNF_MSG_RETRIES)
				{
					coexist.master_sync_root_start = TRUE;
				}
#endif
				m++;
				plLog(INF, "send conf_msg  slave rand_value:%d",cached_join_cnf[n].rand_value);					
				acc_cnf_node_ptr++;
	    	}
			else if(cnf_msg_mon.node_map & (1<<n))
			{
				cnf_msg_mon.node_num--;
				cnf_msg_mon.node_map &= ~(1<<n);
				cnf_msg_mon.retry[n] = 0;
			}
			else
			{
			}		
			if(m==cnf_msg_mon.node_num)
			{
				break;
			}
		}
		plLog(INF,"pack conf_msg %d nodes",cnf_msg_mon.node_num);		
		if(cnf_msg_mon.node_num==0)
		{
			osalBlockPutApi(ppmsgbody,__func__,__LINE__);
			return 0;
		}
#ifdef ANTI_INTERFERE               
		conf_msg->networkId = get_networkId();
#endif		
		put_ctlmsg_inbuff(NW_JOIN_IN_NW_CONFIRM, sdubody, len);
		get_local_node_infos()->ctrlDataTxByte += len; //update
		get_local_node_infos()->ctrlDataClear = 0;
		return 0;
	}
	else
	{
		plLog(ERR, "malloc join cnf messsage error\n");
		return -2;	
	}
}
#endif

/**
 ****************************************************************************************
 * @brief to send sync IEs with ROOT to local L1C
 *
 * @param[out] s8  0, sent to L1C
 *
 ****************************************************************************************
 */
 #ifdef COEXIST_OPTI_EN

s8 sync_with_root_clk(void)
{
 
	NW_L1C_SYNC_TO_ROOT_S *msgbody =	TX_NULL;
	//send to nw update neighbor node ta to prsync info
	if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(NW_L1C_SYNC_TO_ROOT_S), 0, __func__, __LINE__))	 
	{
		msgbody->fram_offset = coexist.fram_offset;
		msgbody->offset_in_frame = coexist.offset_in_frame;
		plLog(INF,"coexist: sync_with_root_clk %d timing %d",msgbody->fram_offset, msgbody->offset_in_frame);
		ps_SendMsg(NW_TASK_ID, NW_L1C_SYNC_WITH_ROOT,L1C_TASK_ID, (u32*)msgbody, sizeof(NW_L1C_SYNC_TO_ROOT_S));
		return NW_OK;
	}
	else
	{
		plLog(ERR, "prepare msgbody failed\r\n");
		return NW_ERR;
	}
}

extern u8 get_own_node_id(void);

s8 get_sync_info_from_meas(void * meas)
{
	L1C_NW_MEASUREMENT_REPORT_S * ptr = (L1C_NW_MEASUREMENT_REPORT_S *)meas;
	u8 local_id = get_own_node_id();	
	if ((ptr->sync_elem.type == 1) && (local_id ==2) && (nw_st == NW_BE_RUNNING))
	{
		coexist.fram_offset = ptr->sync_elem.rootsfn;
		coexist.offset_in_frame = ptr->sync_elem.roottiming;
		coexist.beacon_trigger_start = 1;
	    plLog(INF,"coexist: beacon tirgger nw_st %d",nw_st);
		coexist.seq = (coexist.seq +1) & 0x1f;  //only take 5 bits 
		return 0;
	}
	else
	{
		return -1;

	}
}

#endif

void add_to_beacon_monitor_list(u8 id)
{
#ifndef ANTI_INTERFERE
	unsigned int tmr_active = TX_FALSE;
#endif
	void * bea_mon = NULL;
	bea_elem_t* elem = find_bea_info(id);
	if (elem && elem->status == true)
	{
		nw_beacon_monitor_touch(elem);
#ifdef ANTI_INTERFERE
		//bea_mon_ticks is renewed by nw_beacon_monitor_touch().
		return;
#endif
	}
	else if (elem == NULL)
	{
		//to create bea monitor in lists
		u32 status = osalBlockGetApi((void**)&bea_mon, SDU_BLOCK, sizeof(bea_mon_list), 0, __func__,__LINE__);
		if ((TX_SUCCESS == status) && (TX_NULL != bea_mon))
		{
			plLog(INF, "create bea monitor in lists:%u",id);
			INSERT_NEW_BEA_INFO(id, bea_mon);
		}
		else
		{
			plLog(FATAL, "osalByteGet msgBuffPool status:%u", status);
		}
	}
	else
	{
		plLog(ERR, "NOT create node %d in monitor list",id);
	};
#ifndef ANTI_INTERFERE              
	//check whether the beacon monitor timer is running or not,
	// if it is not running ,then restart it.
	if (TX_SUCCESS == osalTimerInfoGet(&bea_mon_tmr, NULL, &tmr_active, NULL, NULL, NULL))
	{
		if (TX_FALSE == tmr_active)
		{
			plLog(INF, "bea_mon_tmr not running\r\n");
			u32 t = get_bea_mon_dura();
			u32 s = TMR_MIN_TIME;
			plLog(INF, "mon_tmr not running %d\r\n",t);
			NW_RUN_TIMER(bea_mon_tmr, t < s ? s : t);
		}
	}
#endif

}

//belowing function only for unit test
void disable_bea_mon_tmr(void)
{
	osalTimerDeactivatee(&bea_mon_tmr);
}

void nw_rlf_clear(u32       id_lst)
{
    topo_t* topoPtr = get_topology();
    u8  id = get_own_node_id();
    localNodeInfos_t* lNodePtr = get_local_node_infos();
    nNodefor1Hop_t* neigh = TX_NULL;
    //u8 resetFlag = 0;

    if(((!nw_local_is_root()) && (id_lst == 0)) || (default_nw_type == NW_D2D) || (default_nw_type == NW_MESH_D2D))
    {
        #ifdef ANTI_INTERFERE
        nw_st = NW_IDLE;
        #else
        nw_st = NW_L1C_READY;
        #endif

        memset(&supFrameRecStru, 0, sizeof(supFrameRecStru_t));
        osalSemPost(&tx_mac_buff_sem);
        osalSemPost(&topo_sem);

        lNodePtr->layer = 0;
        lNodePtr->role = 0;   /* local role: l1c treats >0 as non-centre */
        lNodePtr->fatherNodeId = 0;
        lNodePtr->superFrame = 0;
        lNodePtr->radioFrame = 0;
        lNodePtr->subframe = 0;
        lNodePtr->txTaAdj = 0;
        lNodePtr->updateRefClkEn = 0;
        lNodePtr->ctrlDataTxByte = 0;
        lNodePtr->ctrlDataClear = 1;
        lNodePtr->beaconRxSfIdx = 0;
        lNodePtr->beaconTxSfIdx = 0;
        memset(&lNodePtr->sfAssignMap[0][0], 0 ,sizeof(lNodePtr->sfAssignMap));

        osalTimerDeactivatee(&bea_mon_tmr);
        //resetFlag = 1;
    }

    osalTimerDeactivatee(&node_search_tmr);
    osalTimerDeactivatee(&beacon_recv_tmr);
    osalTimerDeactivatee(&w_join_nw_cnf_tmr);
    osalTimerDeactivatee(&select_father_tmr);
    
    topoPtr->connectMap[id - 1] &= ~id_lst;
    topoPtr->heartbeat &= ~id_lst;
    get_neighbour_list()->nListFor1HopMap &= ~id_lst;
    
    
if(id_lst)
{
        plLog(INF,"lost and clear %x\n", id_lst);

        
      for (u8 i = 0;i<= max_node_cnt; i++)
      {
            if ((id_lst >> i) & 0x01)
          {
                neigh = get_1_hop_neighbour_infos(i + 1);
              memset(neigh, 0, sizeof(nNodefor1Hop_t));
                neigh->heartBeatTim = 0xffff;

               topoPtr->fatherNodeId[i] = 0;
               topoPtr->role[i] = INVALID_NODE_TYPE;
               topoPtr->payloadLvl[i] = 0;
               topoPtr->taBaseCentra[i] = 0;
               topoPtr->connectMap[i] = 0;

               memset(&topoPtr->topoEle[id-1][i], 0 , sizeof(topo_matrix_ele_t));
               memset(&topoPtr->topoEle[i][0], 0, sizeof(topoPtr->topoEle[i]));

               memset(&lNodePtr->dataSfDemand[i], 0 , sizeof(bandDemandInfos_t));
               memset(&lNodePtr->harqRetxDemand[i], 0, sizeof(harqRetxDemand_t));
               
          }
      }
}

    topoPtr->updateFlag = 1;
    
    #ifdef DYN_SF_SCHDL
    nw_scheduler_init();
    #endif

}




static u8 nw_link_reestablish_proc(u32 id_list)
{
    #ifdef ANTI_INTERFERE
    u8  id = get_own_node_id();
    if(    ((default_nw_type == NW_STAR) && (id > 1) && (id <=32))
        || (default_nw_type == NW_D2D))
    {
        l1c_set_dsp_reset();
    }
    else
    {
        plLog(ERR, "Invalid nw type config: %d in RLR process\n",default_nw_type);
        return 1;
    }
      
    #else
    
    if((default_nw_type == NW_MESH_D2D) || (default_nw_type == NW_MESH))
    {
        nw_rlf_clear(id_list);
        start_find_net(ALL_NODES_LOST);
    }
    else
    {
        plLog(ERR, "Invalid nw type config: %d \n",default_nw_type);
        return 1;
    }
    #endif

    return 0;
}

void nw_link_reestablish_handler(u32               node_list)
{
    u8 status = 0;
    if(f_handler_st >= NW_FAULT_HANDLE_2)
    {
        plLog(ERR, "PS has already been in status: %d ! ",f_handler_st);
        return;
    }
    
    plLog(INF,"Start to ps fault handling, in Level 2, radio link reestablishment. \n");
    
    nw_rlf_clear(node_list);
    mac_rlf_clear(node_list);
    l1c_rlf_clear(node_list);

    //to start radio link reestablish
    status = nw_link_reestablish_proc(node_list);

    if(status == 0)
    {
        f_handler_st = NW_FAULT_HANDLE_2;
        plLog(INF,"Has finished dsp reset !");
    }

}
#ifdef __cplusplus
}
#endif
