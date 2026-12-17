/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "node_infos_base.h"
#include   "psinterface.h"
#include   "pl_log.h"
#include   "beacon.h"
#include   "nw_config.h"
#include   "mac_common.h"
#include   "sysmem.h"
#include   "nw_access.h"
#include   "nw_network_timing.h"
#include    "simu_common.h"
#include   "nw_sf_scheduler.h"
#include   "nw_resource_grant.h"
#include   "nw_father.h"
#include   "nw_mtc.h"
#include   "nw_nvm_struc.h"
#include   "os_porting.h"
#include   "nw_access.h"
#include   "intf_dec_handle.h"
#include   "intf_param_infos.h"
#include   "nw_sf_scheduler_dyn.h"
#undef THIS_MODULE
#define THIS_MODULE           MODULE_NW

extern bool test_switch;


extern void estab_router(u32 conn_map[], u8 src);
extern u8 get_l1c_sf(void);
extern u8 get_l1c_sfn(void);
extern u16 get_l1c_superframe(void);

#ifdef PS_TEST
extern void access_message_construct();
#endif

/*
void nw_start_joinin_msg_hdl(APP_NW_START_JOIN_IN_NW_MSG_S* data)
{
    PRINT("nw_start_joinin_msg_hdl\r\n");
    //send L1C start node search
    msg_head_struct_t msg = { 0 };
    msg.msgId = APP_L1C_START_REQUEST;
    msg.dstId = L1C_TASK_ID;
    msg.srcId = NW_TASK_ID;
    msg.length = sizeof(NW_L1C_INIT_NODE_SEARCH_START_MSG_S);
    NW_L1C_INIT_NODE_SEARCH_START_MSG_S msgbody = {0};
    msgbody.frequency = data->frequency;
    msgbody.networkId = data->networkId;
    msgbody.nodeSearchType = NS_INIT_SEARCH;
    osalQueuePost(&l1cQ, &msg);
}
*/

/// <summary>
///  notify L1C the result of join network
/// </summary>
void join_in_nw_succ()
{
    plLog(INF,"nw_start_joinin_msg_hdl\r\n");
    //send L1C start node search
    NW_L1C_JOIN_IN_NW_SUCC_MSG_S* msgbody  = TX_NULL;
    if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(NW_L1C_JOIN_IN_NW_SUCC_MSG_S), 0, __func__, __LINE__))
    {
        msgbody->nodeid = get_own_node_id();
        memcpy(msgbody->acc_node_addr, get_own_mac_address(), sizeof(macAddr_t));
        extern bool test_switch;
        ps_SendMsg(NW_TASK_ID, NW_L1C_JOIN_IN_NW_SUCC,test_switch ? NW_TEST_TASK_ID:L1C_TASK_ID, (u32*)msgbody, sizeof(NW_L1C_JOIN_IN_NW_SUCC_MSG_S));
    }

        //send L1C start node search
    NW_APP_JOIN_IN_NW_SUCC_MSG_S* msgbody1  = TX_NULL;
    if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody1, MSG_BLOCK, sizeof(NW_APP_JOIN_IN_NW_SUCC_MSG_S), 0, __func__, __LINE__))
    {
        msgbody1->nodeID = get_own_node_id();
        msgbody1->result = 1;
        ps_SendMsg(NW_TASK_ID, NW_APP_JOIN_IN_NW_SUCC, APP_TASK_ID, (u32*)msgbody1, sizeof(NW_APP_JOIN_IN_NW_SUCC_MSG_S));
    }

    
}

int glNwTaskInitFlag = 0;
  _NO_INSTRUMENT_  
void nwTaskEntry(ul32 taskInPara)
{
    THREAD_STATS_INIT;
    u32 status;
    msg_head_struct_t msg = { 0 };
    //u32 nwCnt = 0;
    topo_t* topoPtr = get_topology();
    u8 myNodeId = get_own_node_id();
    //u32 eventInFact = 0;
    //u32 sduLength = 0;
    //u8* sduPtr = NULL;
#ifdef ANTI_INTERFERE
	//intfParamInfos_t* pIntfParamInfos;
#endif

    /*NW access function init*/
    nw_init();

#ifdef DYN_SF_SCHDL
    nw_scheduler_init();
#endif
    
    /*! Initialize the nw task.*/
    nw_node_Infos_base_Init();  ///< initialize node infos base.

	//to check MAC and L1C is ready or not
#ifndef WIN32	
	extern BOOL g_L1cRxTaskOn;
	extern BOOL g_L1cTaskOn;
	extern BOOL g_RxMacTaskOn;
	extern BOOL g_TxMacDataTaskOn;
	extern BOOL g_TxMacTaskOn;
	extern BOOL g_ATTaskOn;
	extern BOOL g_idleTaskOn;
	extern BOOL g_sonTaskOn;
	extern BOOL g_appTaskOn;
	extern BOOL g_ps_tasks_init_done;
	while(g_ps_tasks_init_done == FALSE || g_L1cRxTaskOn == FALSE || g_L1cTaskOn == FALSE  || g_RxMacTaskOn == FALSE
		|| g_TxMacDataTaskOn == FALSE || g_TxMacTaskOn == FALSE || g_ATTaskOn == FALSE
		|| g_idleTaskOn == FALSE || g_sonTaskOn == FALSE || g_appTaskOn == FALSE)
	{
		 osalTaskSleep(1);
	}
	set_nw_ra_state(NW_IDLE); // MAC ,L1C is ready, NVM value has read and config.
#endif

    //nw_sf_schdl_table_calc(15);

#ifdef PS_TEST
    extern s8 test_sf_conf;
#endif

    glNwTaskInitFlag = 1;

    /* nwtask */
    while (1)
    {
        /* Print results.  */
        //plLog(INF, "Nw task : %d \n", nwCnt++);
        /*! handle msg which is from other module. */
        //plLog(INF, "get msg \n");
        status = osalQueuePend(&nwQ, &msg);
        //plLog(INF, "Task %d: eveFlag status:= %d \n", taskInPara, status);
        THREAD_STATS_ENTER(taskInPara-1);

        if (status == TX_SUCCESS)
        {
            #ifdef SIMU_EXAMPLE_ENABLE
            if (msg.msgBody) 
                osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
            continue;
            #endif

            if (msg.dstId == taskInPara)
            {
                //if(msg.msgId != SUBFRAME_TIMING_HEARTBEAT)
                if((msg.msgId == TX_NW_DATA_BYTE_DEMAND_REQ) ||(msg.msgId == TX_NW_DATA_BYTE_TX_FINISH))
                {
                    bandDemandInfos_t* demandPtr0 = &(get_local_node_infos()->dataSfDemand[0]);
                
                    plLog(TRC, "msgId:0x%x is received by nw task, dataByte0:%ld , dataByte1:%ld \n",msg.msgId, demandPtr0->tatalDemandDataByteNum,
                        (bandDemandInfos_t*)(demandPtr0+1)->tatalDemandDataByteNum);
                }

                switch (msg.msgId)
                {
                    /*! ***************************  Msg: APP->NW  **************************** */
                    case APP_NW_NODE_PARAM_CONFIG:
                        nw_node_param_config((APP_NW_NODE_PARAM_CONFIG_MSG_S *)msg.msgBody);
                        
                        NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S* msgbody = TX_NULL;
                        if(TX_SUCCESS == osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S), 0, __func__, __LINE__))
                        {
                            msgbody->status = 1;  //success
                            ps_SendMsg(NW_TASK_ID, NW_APP_NODE_PARAM_CONFIG_RESULT, APP_TASK_ID, (u32*)msgbody, sizeof(NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S));
                        }
                        
                        plLog(INF,"nodeId=%d,netType=%d,networkId=%d,freqBand=%d,bandwidthBit=%d",localNodeInfos.nodeId,localNodeInfos.netType,localNodeInfos.networkId,localNodeInfos.freqBand,localNodeInfos.bw);
                        plLog(INF,"txPower=%d,gapType=%d,taSyncPeriod=%d,node_category=%d,tx_ante_bitmap=%d,rx_ante_bitmap=%d",localNodeInfos.txPower,localNodeInfos.gapType,localNodeInfos.taSyncPeriod,localNodeInfos.node_category,localNodeInfos.tx_ante_bitmap,localNodeInfos.rx_ante_bitmap);

                        break;
                    
                //case APP_NW_START_JOIN_IN_NW:
                 //   nw_start_joinin_msg_hdl((APP_NW_START_JOIN_IN_NW_MSG_S*)msg.msgBody);
                 //   break;
                     
                /*! ***************************  Msg: L1C->NW  **************************** */
                    /*! Check on 1ms timer */
                case SUBFRAME_TIMING_HEARTBEAT:

                    if (!test_switch)
                    { 
                        localNodeInfos.subframe = get_l1c_sf();
                        localNodeInfos.radioFrame = (u8)get_l1c_sfn();
                        localNodeInfos.superFrame = (u16)get_l1c_superframe();  ///< ??? fix: read from l1c.
                    }
                    //do necessary works for every subframe, e.g. schedule, .etc.
                    done_for_currsf(localNodeInfos.subframe, localNodeInfos.radioFrame, localNodeInfos.superFrame);
                    //check_neighbor_node_offline(localNodeInfos.superFrame, localNodeInfos.radioFrame, localNodeInfos.subframe);

                    /*! Need to recalculate route table. */
                    if (topoPtr->updateFlag > 0)
                    {
                        myNodeId = get_own_node_id();
                        if (myNodeId != 0)   //has joined in nw
                        {
                            estab_router(topoPtr->connectMap, myNodeId);  // reestablish route table
                            topoPtr->updateFlag = 0;     //clear route update flag
                        }
                    }
#ifdef  ANTI_INTERFERE
                    u32 curr_ticks = osalTimeGet();
                    extern u32 bea_mon_ticks;
                    if(IS_NODE_LOST(curr_ticks,bea_mon_ticks))
                    {
                        beacon_lost(curr_ticks);
                    }
#endif
                    break;

                case L1C_NW_NODE_INFO_RECEIVED:
                    nw_nodeinfo_recv_hdl((L1C_NW_NODE_INFO_MSG_S*)msg.msgBody);
                    #if !defined(DYN_SF_SCHDL) && defined(STATIC_SF_ALLOC)
                    /*! When using static subframe assignment, sub-Nodes calculate static 
                    subframe allocation table based on max_node_cnt what be rxed in beacon. */
                    if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR) && (get_own_node_id() != 1))
                    {
#ifdef DYNAMIC_SF_ALLOC
                        nw_resource_grant_init(max_node_cnt);
#else
                        nw_sf_schdl_table_calc(max_node_cnt);
						if(default_nw_type != NW_MESH_D2D)
						{
                            u16 rfNo = get_l1c_sfn();
                            u8 idx = rfNo / RF_NUM_IN_REGION;
                            nw_tx_rx_sf_schdl(idx, RF_NUM_IN_REGION, 1);  //do the first tx sf allocation, as subnode.
						}
#endif
                    }
                    #endif   
                    break;
#if 0
                case L1C_NW_RAR_RX_IND:
                    l1c_nw_rar_recv_hdl((L1C_NW_RAR_IND_MSG_S*)msg.msgBody);
                    break;

                case L1C_NW_PREAMBLE_RX_IND:
                    nw_preamble_rx_hdl((L1C_NW_PREAMBLE_RX_IND_MSG_S*)msg.msgBody);
                    break;
#endif
                case L1C_NW_SYS_POWER_ON:
                    //TODO: done to  next phase.
                    nw_sys_power_on((L1C_NW_SYS_POWER_ON_MSG_S*)msg.msgBody);
                    break;

                case L1C_NW_MEASUREMENT_REPORT:
                    update_rcvWindowAndDelayN2L_measureReport((L1C_NW_MEASUREMENT_REPORT_S *)msg.msgBody);
#ifdef COEXIST_OPTI_EN
					get_sync_info_from_meas((void*)msg.msgBody);
#endif
                    break;
#if 0
                case L1C_NW_CHANNEL_QUALITY_REPORT:
                    update_snr_report((L1C_NW_CHANNEL_QUALITY_REPORT_MSG_S*)msg.msgBody);
                    break;                  
#endif
                        
#ifdef NW_HARQ_ENABLE
                case L1C_NW_RETX_PDU_DEMAND:
                    nw_harq_retx_pdu_req_hdl((L1C_NW_RETX_PDU_DEMAND_MSG_S*)msg.msgBody);
                    break;
                //case L1C_NW_PDUNUM_RETX_FINISH:
                   // nw_harq_pdu_retx_finish_hdl((L1C_NW_PDUNUM_RETX_FINISH_MSG_S*)msg.msgBody);
                   // break;
#endif


                /*! ***************************  Msg: TxMac->NW *************************** */
                case TX_NW_DATA_BYTE_DEMAND_REQ:
                    nw_data_demand_req_hdl((TX_NW_DATA_BYTE_DEMAND_MSG_S*)msg.msgBody);
                    break;

                case TX_NW_DATA_BYTE_TX_FINISH:
                    nw_data_tx_finish_hdl((TX_NW_DATA_BYTE_TX_FINISH_MSG_S*)msg.msgBody);
                    break;
                case TX_NW_MTC_NODE_CONGESTIION_IND:
                    nw_mtc_rx_node_congestion_ind((void *)msg.msgBody);
                    break;
                        
                /*! ***************************  Msg: RxMac->NW *************************** */
                case RX_NW_BEACON_RX_IND :
                    
#ifndef ANTI_INTERFERE  
#ifdef PS_TEST
                    nw_beacon_receive_hdl((void*)msg.msgBody, msg.length);
                    nw_beacon_monitor_hdl((void*)msg.msgBody, msg.length);
#else
                    if(ACCEPTED_BEACON == nw_beacon_receive_hdl((void*)msg.msgBody, msg.length))
						nw_beacon_monitor_hdl((void*)msg.msgBody, msg.length);
#endif
#else
                    if(ACCEPTED_BEACON == nw_beacon_receive_hdl_new((void*)msg.msgBody, msg.length))
						nw_beacon_monitor_hdl((void*)msg.msgBody, msg.length);
#endif
                    nw_dual_root_resolve();
                    break;

                case RX_NW_JOIN_IN_NW_REQUEST_RX_IND:
                    nw_join_nw_request_recv_hdl((nwSduIndMsg_t*)msg.msgBody);
                    break;

                case RX_NW_JOIN_IN_NW_CONFIRM_RX_IND:
                    nw_join_nw_conf_recv_hdl((nwSduIndMsg_t*)msg.msgBody);
                    break;

                case RX_NW_FATHER_LOST_UPDATE_IND:
                    father_lost_update_msg_hdl((nwSduIndMsg_t*)msg.msgBody);
                    break;

                case RX_NW_FATHER_LOST_UPDATE_ACK_IND:
                    father_lost_update_ack_msg_hdl((nwSduIndMsg_t*)msg.msgBody);
                    break;
                
                case RX_NW_MTC_NET_CONGESTIION_IND:
                    nw_mtc_rx_net_congestion_ind((nwSduIndMsg_t*)msg.msgBody);
                    break;
                
                case RX_NW_MTC_ROUTE_NEGO_MSG:
                    nw_mtc_rx_route_nego_msg((nwSduIndMsg_t*)msg.msgBody);
                    break;

#ifdef DYNAMIC_SF_ALLOC
                case RX_NW_BANDWIDTH_FI_RX_IND:
                    nw_resource_grant_fi_rx_hdl((RX_NW_BANDWIDTH_FI_RX_IND_MSG_S*)msg.msgBody);
                    break;
#endif

#ifdef DYN_SF_SCHDL
				case RX_NW_BANDWIDTH_REQUEST_RX_IND:
                    nw_sf_req_s_rx_hdl((nwSduIndMsg_t*)msg.msgBody);
				    break;
				
				case RX_NW_BANDWIDTH_CONFIRM_RX_IND:
                    break;
                case RX_NW_BANDWIDTH_GRANT_RX_IND :
				    {
					    s8 half_flag = 0;
	                    half_flag = nw_set_schdl_table((nwSduIndMsg_t*)msg.msgBody, localNodeInfos.radioFrame);
						if(half_flag >= 0)
						{
	                        nw_set_sf_type(half_flag);
						}
					}
				    break;
				case TX_NW_SF_REQ:
                    nw_sf_req_msg_hdl((TX_NW_SF_REQ_MSG_S*)msg.msgBody);
				    break;

				case TX_NW_SF_TX_FINISH:
                    nw_sf_tx_fin_msg_hdl((TX_NW_SF_TX_FINISH_MSG_S*)msg.msgBody);
				    break;
#endif
                 
#if 0
                case RX_NW_RANDOM_ACCESS_REQUEST_RX_IND:
                    nw_random_access_recv_hdl((acc_msg1_t *)msg.msgBody);
                    break;

                case RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND:
                    nw_random_access_respone_recv_hdl((RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S*)msg.msgBody);
                    break;
#endif                 
                //timer events dispose entry.
                case NW_W_JOIN_CONF_TIMER_ID:
                    nw_w_join_nw_cnf_tmr();
                    break;

                case NW_NODE_SEARCH_TIMER_ID:
                {
                    nw_node_search_expire();
                }
                    break;

                case NW_RECV_BEACON_TIMER_ID:
                    nw_beacon_recv_expired();
                    break;
                
#ifndef ANTI_INTERFERE
                case NW_BEA_MON_TIMER_ID:
                    bea_mon_tmr_handle();
                    break;
#endif
                case NW_FATHER_DECISIVE_TIMER_ID:
                    waite_newfather_tmr_expire();
                    break;

#ifndef WIN32
                case NW_FLASH_MIRROR_MON_TIMER_ID:
                {
                    nw_write_data2flash();
                }
                    break;
#endif
#if 0
                case NW_W_ACC_TIMING_TIMER_ID:
                {
                    acc_timer_expired();

                }
                    break;
#endif
#ifdef PS_TEST
                case NW_SIM_MSG_TIMER_ID:
                    access_message_contruct();
                    break;
#endif                
                case L1C_NW_TA_REPORT_IND:
                   // l1c_nw_ta_report_ind_hdl((L1C_NW_TA_REPORT_IND_MSG_S*) msg.msgBody);
                    break;
#ifdef TIME_CONSUMP_STATS
                case NW_TIME_CONSUME_STATS_TIME_ID:
                    funcTimeConsumPrint();
                    break;
#endif
#ifdef ANTI_INTERFERE
                case L1C_NW_INTEFERENCE_DESION_FEEDBACK:
                    if (get_nw_ra_state() == NW_INIT_INTF_DETECT)
                    {
                        intf_dec_feedback_handle((L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S*)msg.msgBody);
                        
						#if !defined(DYN_SF_SCHDL) && defined(STATIC_SF_ALLOC)
			            nw_sf_schdl_table_calc(max_node_cnt);
						#endif

                        u8 id = get_own_node_id();
                        if (id == 1)
                        {
                            create_network_after_intfdect();                        
                        }
                        else
                        {
                            start_find_net(NORMAL_RESET);
                        }
                    }
					else if(get_nw_ra_state() >= NW_BE_RUNNING)  
					{
                        intf_dec_feedback_handle((L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S*)msg.msgBody);
					}
					else
					{
                        plLog(ERR, "Rxed intf dec feedback in nw_st: %u \n", get_nw_ra_state());
                    }
                    break;
#endif
                default:
                    break;
                }
                /*Receiver needs to free the msgBody block into block pool.  */
                if (msg.msgBody)
                {
                   #ifdef MEMORY_POOL_USED
                        SYS_MEM_DEALLOC((void *)msg.msgBody);
                    #else
                    status = osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
                    if(TX_SUCCESS == status)
                    {
                        plLog(TRC, "Free msgBody status");
                        msg.msgBody = TX_NULL;
                    }
                    else
                    {
                        plLog(ERR, "Free msgBody status:%u msg:%x", status,msg.msgId);
                    }
                    #endif        
                    
                }

            }
            else
            {
                plLog(ERR, "Destination Id error! Discards this msg! \n");
            }

        }

#if 0
        if( TX_SUCCESS == osalSemAccept(&nodeInfosBaseSem) )
        {
            plLog(INF, "nw: Successfully get semaphore: nodeInfosBaseSem. \n");
            nodeInfosBase.localNodeInfos.freqBand = 20;

            /*!  After this semaphore is used, MUST free this sempahore so that other task could use nodeInfosBase.*/
            status = osalSemPost(&nodeInfosBaseSem);
            plLog(INF, "nw: Post semaphore nodeInfosBaseSem is %d. \n", status);
        }
#endif
        THREAD_STATS_EXIT(taskInPara-1);
        //osalTaskSleep(15);
    }

}


