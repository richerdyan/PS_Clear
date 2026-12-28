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
#include   "node_infos_base.h"
#include   "nw_access.h"
#include   "os_porting.h"
#include   "ps_sw_config.h"
#include   "routing.h"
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
#include   "nw_father.h"
#include   "beacon.h"
#include   "nw_network_timing.h"
#include   "nw_network_timing_util.h"   
#include   "routing.h"
#include   "nw_sf_scheduler.h"
#include   "utilities_def.h"
#include   "psinterface.h"

#undef  THIS_MODULE
#define THIS_MODULE           MODULE_NW

#define CLOCK_RANK_0 0

typedef struct candidate_father {
	u8 nodeid;
	u8 clk_rank;
	u8 cqi;
	u8 reserved;
}cand_fath_t;
#define GET_MSG_SENDER(sduptr) (((nwSduIndMsg_t*)sduptr)->stMacRxhdr.srcID)

cand_fath_t candidates[MAX_NODE_NUM];

#define CLEAR_CANDIDATES_TBL  memset(candidates,0,sizeof(candidates))

/// <summary>
/// calculate the clk rank of a node 
/// </summary>
/// <param name="node">node id</param>
/// <returns></returns>
s8 cal_clk_rank(u8 node)
{
	topo_t* tptr = get_topology();
	u32 visited = 0;
	u8 current = node;
	u8 rank = 0;

	if ((node < 1) || (node > MAX_NODE_NUM))
		return -1;

	while ((current >= 1) && (current <= MAX_NODE_NUM))
	{
		u32 bit = (1UL << (current - 1));
		u8 father;

		/* fatherNodeId[] is zero for both "no father" and an unknown record.
		 * Only a node heard in a valid beacon may be used as a clock parent. */
		if ((tptr->heartbeat & bit) == 0)
			return -1;
		if (visited & bit)
			return -1; /* parent chain contains a cycle */
		visited |= bit;

		father = tptr->fatherNodeId[current - 1];
		if (father == CLOCK_RANK_0)
		{
			/* Only a real root terminates a valid clock path. */
			return (tptr->role[current - 1] == CENTRA_NODE) ? (s8)rank : -1;
		}

		if ((father > MAX_NODE_NUM) || (father == current) ||
			(rank >= (MAX_NODE_NUM - 1)))
		{
			return -1;
		}

		current = father;
		rank++;
	}
	return -1;
}

/// <summary>
///  a process to trace back a clk node lists which does not include check_node.
/// </summary>
/// <param name="node">the start node of a clk_rank list</param>
/// <param name="check_node">a node which should not be in clk_rank lists</param>
/// <param name="clk_rank">output the clk_rank of "node" </param>
/// <returns></returns>
bool back_trace_clk_rank(u8 node,u8 check_node,u8 *clk_rank)
{
	topo_t* tptr = get_topology();
	u8 father;
	u8 prefather = node;
	u8 rank = 0;
	u32 visited = 0;

	if ((node < 1) || (node > MAX_NODE_NUM) || (clk_rank == TX_NULL))
		return false;
	father = tptr->fatherNodeId[node-1];
	if ((father != check_node) || (father != prefather))
	{
		return false;
	}
	while ((father != CLOCK_RANK_0)
		&& (father != check_node))
	{
		u32 bit;

		/* Same cycle/bounds guard as cal_clk_rank(): a malformed chain must
		 * return false instead of walking forever or indexing out of bounds. */
		if ((father > MAX_NODE_NUM) || (rank >= MAX_NODE_NUM))
			return false;
		bit = (1UL << (father - 1));
		if (visited & bit)
			return false;
		visited |= bit;

		prefather = father;
		father = tptr->fatherNodeId[father - 1];
		if (prefather == father)
		{
			return false;
		}
		else
		{
			rank++;
		}
	}
	*clk_rank = rank;
	return true;
}

/// <summary>
///  a external interface to caller to find a clock rank lists
/// </summary>
/// <param name="check_node">a node which should not be in clock rank list</param>
/// <param name="idbits">neighbour lists,each one is a start node of a clk rank lists</param>
/// <returns></returns>
u32 clock_backtrack(u8 check_node, u32 idbits)
{
	u32 candidate_node_map = 0;
	u8 rank = 0;
	//to get current node's neighbor lists.
	u32 neighbormap = idbits;
	for (u8 i = 0; i < MAX_NODE_NUM; i++)
	{
		if (neighbormap & (1 << i))
		{
			if (back_trace_clk_rank(1 << i, check_node, &rank))
			{
				candidate_node_map |= (1 << i);
				candidates[(1 << i) - 1].clk_rank = rank;
				candidates[(1 << i) - 1].nodeid = 1 << i;
			}
		}
	}
	return candidate_node_map;
}

/// <summary>
///  select a better father as a clock provider depends on some criterias.
/// </summary>
/// <param name="node_bits">candidates of new fathers</param>
/// <returns></returns>
u8 sel_best_father(u32 node_bits)
{
	u8 i = 0;
	u8 temp = 0xff;
	u8 cand = 0xff;
	if (node_bits == 0)
		return UNASSIGNED_NODE_ID;
	for (i = 0; i < MAX_NODE_NUM; i++)
	{
		if (node_bits & (1 << i))
		{
			//todo: take quality of neighbors into consideration.
			//currently the smaller rank is the better candidate.
			if (temp > candidates[i].clk_rank)
			{
				temp = candidates[i].clk_rank;
				cand = i;
			}
		}
	}
	return cand + 1;
}

/// <summary>
/// external interface to caller to find new father.
/// </summary>
/// <param name="local">the node to locate new father</param>
/// <param name="checked_node">the node should not be in clk rank lists</param>
/// <returns></returns>
u8 search_new_father(u8 local, u8 checked_node)
{
	topo_t* tptr = get_topology();
	CLEAR_CANDIDATES_TBL;
	u32 conn_maps = tptr->connectMap[local - 1];
	u32 cand_map = clock_backtrack(checked_node, conn_maps);
	return sel_best_father(cand_map);
}

/// <summary>
/// the handler of receiving RX_NW_FATHER_LOST_UPDATE_IND
/// </summary>
/// <param name="">input parameters</param>
s8 father_lost_update_msg_hdl(void* sduptr)
{
	u8 peer_node = (u8)GET_MSG_SENDER(sduptr);
	u8 local = get_own_node_id();
	u8 cand_f = UNASSIGNED_NODE_ID;
	NW_FATHER_LOST_UPDATE_S * lost = (NW_FATHER_LOST_UPDATE_S *)(((nwSduIndMsg_t*)sduptr)->aucData + 1);
	topo_t* tptr = get_topology();
	//step 1: update corresponding connection map.update router.
	u32 idlist = lost->idlist;
	tptr->connectMap[peer_node - 1] &= ~idlist;
	get_neighbour_list()->nListFor1HopMap &= ~idlist;
	// update local router
	extern void estab_router(u32 conn_map[], u8 src);
	estab_router(tptr->connectMap, local);
	if (lost->fatherid == UNASSIGNED_NODE_ID)
	{
		//step 2: start find a new father.
		cand_f = search_new_father(local, peer_node);
		//step 3: if exist candidate father for current node ,then sent back msg,and updates its father node id.
		if (cand_f > 0)
		{
			tptr->fatherNodeId[local - 1] = cand_f;
			//construct control package to old_father;
			u32 len = CTRL_MSG_SIZE(NW_FATHER_LOST_UPDATE_ACK_S);
			if (MAX_SDU_SIZE < len)
			{
				plLog(ERR, "SIZE too big %s", __FUNCTION__);
				return NW_ERR;
			}
			u8* ppmsgbody = NULL;
			s32 status = -1;
			status = osalBlockGetApi((void **)&ppmsgbody, SDU_BLOCK, sizeof(ctrl_msg_t) + sizeof(NW_FATHER_LOST_UPDATE_ACK_S) , 0, __func__,__LINE__);
			if (status != TX_SUCCESS)
			{
				plLog(ERR, "memory apply failed");
				return NW_ERR;
			}
			ctrl_msg_t* sdubody = (ctrl_msg_t*)ppmsgbody;

			NW_FATHER_LOST_UPDATE_ACK_S* msg = (NW_FATHER_LOST_UPDATE_ACK_S*)(sdubody->msgbody);
			sdubody->msg_type = NW_FATHER_LOST_UPDATE_ACK;
			msg->clock_rank = candidates[cand_f - 1].clk_rank + 1;
			msg->fatherid = cand_f;
			put_ctlmsg_inbuff(NW_FATHER_LOST_UPDATE_ACK, sdubody, len);
			get_local_node_infos()->ctrlDataTxByte += len; //update
			get_local_node_infos()->ctrlDataClear = 0;
		}
	}
	return NW_OK;
}

/// <summary>
/// to construct a message to the around nodes 
/// once current node failed to find a new father
/// </summary>
/// <param name="nodeid">node which lost its father </param>
/// <returns></returns>
s8 father_lost_dispose(u8 nodeid)
{
	u8  cand_node = search_new_father(nodeid,nodeid);
	topo_t* tptr = get_topology();

	if (cand_node == UNASSIGNED_NODE_ID)
	{
		plLog(ERR, "MeshSync: father lost node %d has no candidate\n", nodeid);
		return NW_ERR;
	}

	tptr->fatherNodeId[nodeid - 1] = cand_node == UNASSIGNED_NODE_ID ? nodeid : cand_node;
	//construct control package to old_father;
	u32 len = CTRL_MSG_SIZE(NW_FATHER_LOST_UPDATE_S);
	if (MAX_SDU_SIZE < len)
	{
		plLog(ERR, "SIZE too big %s", __FUNCTION__);
		return NW_ERR;
	}
	u8* ppmsgbody = NULL;
	s32 status = -1;
	status = osalBlockGetApi((void **)&ppmsgbody, SDU_BLOCK, (sizeof(ctrl_msg_t) + sizeof(NW_FATHER_LOST_UPDATE_S) + 1), 0, __func__,__LINE__);
	if (status != TX_SUCCESS)
	{
		plLog(ERR, "memory apply failed");
		return NW_ERR;
	}
	ctrl_msg_t* sdubody = (ctrl_msg_t*)ppmsgbody;

	NW_FATHER_LOST_UPDATE_S* msg = (NW_FATHER_LOST_UPDATE_S*)(sdubody->msgbody);
	sdubody->msg_type = NW_FATHER_LOST_UPDATE;
	msg->clock_rank = candidates[cand_node - 1].clk_rank + 1;
	msg->fatherid = cand_node;
	put_ctlmsg_inbuff(NW_FATHER_LOST_UPDATE, sdubody, len);
	get_local_node_infos()->ctrlDataTxByte += len; //update
	get_local_node_infos()->ctrlDataClear = 0;
	return NW_OK;

}

/// <summary>
/// message dispose for entry message father lost update ack message.
/// </summary>
/// <param name="sduptr"></param>
/// <returns></returns>
s8 father_lost_update_ack_msg_hdl(void* sduptr)
{
	u8 peer_node = (u8)GET_MSG_SENDER(sduptr);
	if ((peer_node == UNASSIGNED_NODE_ID)
		|| (peer_node > MAX_NODE_NUM))
	{
		plLog(ERR,"invalid NODE ID\n");
		return NW_ERR;
	}
	u8 nw_st = get_nw_ra_state();
	if ((nw_st != NW_BE_RUNNING) && (nw_st != NW_CENTRAL_SENDING_BEACON))
	{
		plLog(ERR, "wrong status %d %s", nw_st, __FUNCTION__);
		return NW_ERR;
	}
	//reuse the buffer of candidate
	u8 cmd_value = *((nwSduIndMsg_t*)sduptr)->aucData;
	if (cmd_value != NW_FATHER_LOST_UPDATE_ACK)
	{
		plLog(ERR, "wrong cmd id\n");
		return NW_ERR;
	}
	NW_FATHER_LOST_UPDATE_ACK_S* lost = (NW_FATHER_LOST_UPDATE_ACK_S*)(((nwSduIndMsg_t*)sduptr)->aucData+1);
	candidates[peer_node - 1].nodeid = lost->fatherid;
	candidates[peer_node - 1].clk_rank = lost->clock_rank;
	return NW_OK;

}
/// <summary>
/// 
/// </summary>
/// <param name=""></param>
/// <returns></returns>
s8 waite_newfather_tmr_expire(void)
{
	//step1: collect the recommended father from neighbor cells.
	//find the smallest rank from candidate lists
	u8 rank = 0xff;
	u8 candidate = UNASSIGNED_NODE_ID;
	u8 local = get_own_node_id();
	for (u8 i = 0;i < MAX_NODE_NUM;i++)
	{
		if (candidates[i].nodeid > UNASSIGNED_NODE_ID && candidates[i].nodeid < MAX_NODE_NUM)
		{
			candidate = candidates[i].clk_rank < rank ? candidates[i].nodeid : candidate;
			rank = candidates[i].clk_rank < rank ? candidates[i].clk_rank : rank;
		}
	}
	if (UNASSIGNED_NODE_ID == candidate)
		return NW_ERR;
	//step2: updates its father info.
	topo_t* tptr = get_topology();
	tptr->fatherNodeId[local - 1] = candidate;
	return NW_OK;

}

#ifdef __cplusplus
}
#endif
