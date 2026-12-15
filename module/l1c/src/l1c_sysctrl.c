/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include "l1c_common.h"
#include "l1c_sysctrl.h"
#include "stdio.h"
#include "l1_interface.h"
#include "psinterface.h"
#include "l1c_phyctrl.h"
#include "node_infos_base.h"
#include "nw_sf_scheduler.h"
#include "l1drv.h"
#include "l1c_txctrl.h"
#include "l1crx_task.h"
#include "sysmem.h"
#include "nw_config.h"
#include "intf_param_infos.h"
#include "app_task.h"

#undef THIS_MODULE
#define THIS_MODULE               MODULE_L1C

#ifdef PC_TEST
extern u32 g_testsfn;
#endif
extern l1c_phyctrl_t l1c_phyctrl;

extern void update_subframe_structure();
extern void set_channel_control_tlv(u8 mode_control, u8 detach_cause);
//#ifdef ANTI_INTERFERE	
//extern void set_interference_detect_tlv();
//#endif
extern u32 g_ulBufferIndexPing;
extern u32 g_ulBufferIndexPong;
extern channel_quality_detail g_meas_report_table[MAX_NODE_NUM];
extern pdu_recv g_pdu_recv_stat_table[MAX_NODE_NUM];

u32 g_rxind_offeset = 0;

l1c_sysctrl_t l1c_sysctrl;
extern l1cTpcManage_t g_l1cTpcMan;
extern l1cTxPwrCtrl_t g_l1cTxPwrCtrl;
extern u8 g_l1_3db_tx_boost_api;
static void inline updateTpcManTick(){
    g_l1cTpcMan.tpcUlDlSyncTick++;
}

void l1c_sysctrl_init(void)
{
    pl_memset(&l1c_sysctrl, 0, sizeof(l1c_sysctrl_t));
    l1c_sysctrl.subframe_check = 0;
    l1c_sysctrl.frame_check = 0;
}

/*This function returns current sfn value in l1c*/
  _NO_INSTRUMENT_   
u16 get_l1c_sfn(void)
{
    return l1c.frame;
}

/*This function returns current sf value in l1c*/
  _NO_INSTRUMENT_  
u8 get_l1c_sf(void)
{
    return l1c.subframe;
}

/*This function returns current superframe value in l1c*/
  _NO_INSTRUMENT_  
u16 get_l1c_superframe (void)
{
    return l1c.superframe;
}

/* This function updates the frame and subframe number kept locally by L1C */
void l1c_sysctrl_update_timing()
{
    /* after dlsync check the sfn report in sfn indication from dsp align with read from reg.
        l1c.subframe is update when handle DSP  rx_ind last sub frame,
        so subframe_check = subframe+1 when new heartbeat recv */
    l1c_sysctrl.subframe_check = l1c.subframe; // (prev_sf + 1) % MAX_SUBFRAME_NUM;
    //read new subframe from reg
    l1c.subframe = l1drv_get_sys_subframe();
    
    if (l1c.subframe == l1c_sysctrl.subframe_check)//dsp report early than l1c, not update subframe_check
    {
       plLog(WARN, " dsp report early, l1c last frame:%u new subf %d,subframe_check:%u \n", 
           l1c.frame, l1c.subframe, l1c_sysctrl.subframe_check);
    }
    
    l1c_sysctrl.frame_check = l1c.frame;//record previous  frame
    if (0 == l1c.subframe) //sfn==x.0 it is new frame start
    {
        l1c.frame = (l1c_sysctrl.frame_check + 1) & 0x1f;
        if (0 == l1c.frame) //sfn==0.0 it is new superframe start
        {
            l1c.superframe++;
            plLog(INF, "l1cxfn:%d.%d.%d \n", l1c.superframe, l1c.frame, l1c.subframe);
        }
    }
}

// report channel qualitity periodic
void l1c_send_period_measment_report()
{
    //check reach report time;
    if ((l1c.subframe == l1c.next_report_subframe) 
        && (l1c.frame == l1c.next_report_frame) 
        && (l1c.superframe == l1c.next_report_superframe))
    {
        u32 nodebitmap = l1c.measmentReportBitmap;
        L1C_APP_CHANNEL_QUALITY_REPORT_MSG_S *msgbody = TX_NULL;
        int reportNode = 0;

        //send to nw update neighbor node ta to presync info
        if(TX_SUCCESS != osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(L1C_APP_CHANNEL_QUALITY_REPORT_MSG_S), 0, __func__, __LINE__))
        {
            plLog(ERR, "alloc err %u,%u,%u", l1c.superframe, l1c.frame, l1c.subframe);
            return;
        }
        
        for (int i = 0; (nodebitmap != 0) && (i < MAX_NODE_NUM); i++, nodebitmap >>= 1)
        {
            // rxWinAdj no need send to
             if (((nodebitmap & 0x1) != 0) && ((g_meas_report_table[i].itemBitmap.measBitmap & 0xf) != 0))
            {
                //fill report struct for app
                msgbody->nodeid_bitmap |= (i << 1);
                // memcpy(&msgbody->quality[i], &g_meas_report_table[i], sizeof(channel_quality));
                msgbody->quality[i].itemBitmap.measBitmap = g_meas_report_table[i].itemBitmap.measBitmap;
                msgbody->quality[i].cqi = g_meas_report_table[i].cqi;
                msgbody->quality[i].ri = g_meas_report_table[i].ri;
                msgbody->quality[i].rsrp = g_meas_report_table[i].rsrp;
                msgbody->quality[i].rssi = g_meas_report_table[i].rssi;
                msgbody->quality[i].snr = g_meas_report_table[i].snr;

                //clear bitmap
                g_meas_report_table[i].itemBitmap.measBitmap &= 0xf0;
                g_meas_report_table[i].cqi = 0;
                g_meas_report_table[i].ri = 0;
                g_meas_report_table[i].snr = 0;
                g_meas_report_table[i].rsrp = 0;
                g_meas_report_table[i].rssi = 0;
                reportNode++; 
            }
        }
        
        if (reportNode != 0)
        {   //report to app
            plLog(TRC, "report at %u,%u,%u", l1c.superframe, l1c.frame, l1c.subframe);
            ps_SendMsg(L1C_TASK_ID, L1C_APP_CHANNEL_QUALITY_REPORT, APP_TASK_ID, (u32 *)msgbody, sizeof(L1C_APP_CHANNEL_QUALITY_REPORT_MSG_S));
        }
        else
        {   //free msg
            plLog(TRC, "no report at %u,%u,%u", l1c.superframe, l1c.frame, l1c.subframe);
            osalBlockPutApi((void*)msgbody, __func__, __LINE__);
        }
        //set next report time
        u32 nextReportXfn = ((l1c.superframe << 5) + l1c.frame) * 10 + l1c.subframe + l1c.measRptInterval;
        u32 tmp = nextReportXfn /10;
        l1c.next_report_subframe = (nextReportXfn) % 10;
        l1c.next_report_frame = tmp & 0x1f;
        l1c.next_report_superframe = tmp >> 5;
        plLog(DBG, "next report at%u, %u,%u,%u", nextReportXfn, l1c.next_report_subframe, l1c.next_report_frame, l1c.next_report_superframe);
    }
}

// report pdu stat periodic
void l1c_send_stat_pdu_report()
{
    //check reach report time;
    if ((l1c.subframe == l1c.next_stat_subframe) 
        && (l1c.frame == l1c.next_stat_frame) 
        && (l1c.superframe == l1c.next_stat_superframe))
    {
        u32 nodebitmap = l1c.pduStatBitmap;
        L1C_APP_PDU_RECV_STAT_REPORT_MSG_S *msgbody = TX_NULL;
        //u8 reportNode = 0;

        //send to nw update neighbor node ta to presync info
        if(TX_SUCCESS != osalBlockGetApi((void**)&msgbody, MSG_BLOCK, sizeof(L1C_APP_PDU_RECV_STAT_REPORT_MSG_S), 0, __func__, __LINE__))
        {
            plLog(ERR, "alloc err %u,%u,%u", l1c.superframe, l1c.frame, l1c.subframe);
            return;
        }
        memset(msgbody, 0, sizeof(L1C_APP_PDU_RECV_STAT_REPORT_MSG_S));

        for (int i = 0; (nodebitmap != 0) && (i < MAX_NODE_NUM); i++, nodebitmap >>= 1)
        {
            if ((nodebitmap & 0x1) != 0)
            {
                //fill report struct for app
                msgbody->nodeid_bitmap |= (1 << i);
                u16 totalNewTxPdu = g_pdu_recv_stat_table[i].newTxPduRcv + g_pdu_recv_stat_table[i].newTxCrcErrPdu;
                if (totalNewTxPdu > 0)
                {
                    msgbody->stat[i].initBler = (100 * (g_pdu_recv_stat_table[i].newTxPduRcv << 8) / totalNewTxPdu);
                } //else init bler 0
                else
                {
                    msgbody->stat[i].initBler = 0;
                }
                
                u16 totalReTxPdu = g_pdu_recv_stat_table[i].reTxPduRcv + g_pdu_recv_stat_table[i].reTxCrcErrPdu;
                if (totalReTxPdu > 0)
                {
                    msgbody->stat[i].retxBler = (100 * (g_pdu_recv_stat_table[i].reTxPduRcv << 8) /totalReTxPdu);
                } //else reTx bler 0
                else
                {
                    msgbody->stat[i].retxBler = 0;
                }
                
                if (l1c.pduStatInterval)
                {
                    msgbody->stat[i].throughput = ((g_pdu_recv_stat_table[i].totalRxByte << 3) / l1c.pduStatInterval);
                }
                else
                {
                    plLog(ERR, "pduStatInterval is 0!!!");
                }
                plLog(DBG, "NODE:%u,bler:%u,%u tput:%u,new:%u,err:%u,re:%u,%u", i, msgbody->stat[i].initBler,
                    msgbody->stat[i].retxBler, msgbody->stat[i].throughput,
                    g_pdu_recv_stat_table[i].newTxPduRcv, g_pdu_recv_stat_table[i].newTxCrcErrPdu,
                    g_pdu_recv_stat_table[i].reTxPduRcv, g_pdu_recv_stat_table[i].reTxCrcErrPdu);
                //reportNode++; 
            }                
            //clear table
            g_pdu_recv_stat_table[i].newTxPduRcv = 0;
            g_pdu_recv_stat_table[i].newTxCrcErrPdu = 0;
            g_pdu_recv_stat_table[i].reTxPduRcv = 0;
            g_pdu_recv_stat_table[i].reTxCrcErrPdu = 0;
            g_pdu_recv_stat_table[i].totalRxByte = 0;
        }
        
        if (l1c.pduStatBitmap != 0)
        {   //report to app
            plLog(DBG, "report at %u,%u,%u,%x", l1c.superframe, l1c.frame, l1c.subframe,msgbody->nodeid_bitmap);
            ps_SendMsg(L1C_TASK_ID, L1C_APP_PDU_RECV_STAT_REPORT, APP_TASK_ID, (u32 *)msgbody, sizeof(L1C_APP_PDU_RECV_STAT_REPORT_MSG_S));
        }
        else
        {   //free msg
            plLog(DBG, "no report at %u,%u,%u", l1c.superframe, l1c.frame, l1c.subframe);
            osalBlockPutApi((void*)msgbody, __func__, __LINE__);
        }
        //set next report time
        u32 nextReportXfn = ((l1c.superframe << 5) + l1c.frame) * 10 + l1c.subframe + l1c.pduStatInterval;
        u32 tmp = nextReportXfn /10;
        l1c.next_stat_subframe = (nextReportXfn) % 10;
        l1c.next_stat_frame = tmp & 0x1f;
        l1c.next_stat_superframe = tmp >> 5;
        plLog(DBG, "next report at%u, %u,%u,%u", nextReportXfn, l1c.next_stat_subframe, l1c.next_stat_frame, l1c.next_stat_superframe);
    }
}


/*This function process the messages in the L1C rsv message queue*/
  _NO_INSTRUMENT_  
void l1c_sysctrl_process_msg_queue()
{   
    while (1)
    {
        u32    status = 0;
        msg_head_struct_t msg = { 0 };
        status = osalQueueAccept(&l1cQ, &msg);

        if (status == TX_SUCCESS)
        {
            plLog(TRC, "MsgId = %x rxed by l1c task. \n", msg.msgId);

            if (msg.dstId == L1C_TASK_ID)
            {
                switch (msg.msgId)
                {
                case APP_L1C_START_REQUEST:
                    l1c_msgctrl_phy_start_hdl();
                    break;
                case APP_L1C_PS_DEFAULT_CONFIG:
                    l1c_msgctrl_ps_default_config_hdl((APP_L1C_PS_DEFAULT_CONFIG_MSG_S*) msg.msgBody);
                    break;
                case NW_L1C_NODE_SEARCH_START:
                    l1c_msgctrl_start_search_node_hdl((NW_L1C_NODE_SEARCH_START_MSG_S*)msg.msgBody);
                    break;
                case NW_L1C_JOIN_IN_NW_SUCC:
                    l1c_msgctrl_join_network_succ_hdl((NW_L1C_JOIN_IN_NW_SUCC_MSG_S*)msg.msgBody);                
                    break;
                case NW_L1C_TA_ADJUST_IND:
                    l1c_msgctrl_time_adjust_hdl((NW_L1C_TA_ADJUST_IND_MSG_S*)msg.msgBody);
                    break;
                case NW_L1C_START_BEACON_TX_IND:
                    l1c_msgctrl_start_beacon_tx_hdl((NW_L1C_START_BEACON_TX_MSG_S*)msg.msgBody);                
                    break;
                case NW_L1C_SUPERFRAME_NO_UPDATA_REQ:
                    l1c_msgctrl_superframe_update_hdl((NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S*)msg.msgBody);                
                    break;
#ifdef ANTI_INTERFERE    
                case NW_L1C_INTERFERENCE_DETECT:
                    l1c_msgctrl_interfrrence_detect_hdl((NW_L1C_INTERFERENCE_DETECT_S*)msg.msgBody);      
                    break;
                case NW_L1C_GET_INTF_DECISION:
                    l1c_msgctrl_get_intf_decision_hdl();
                    break;
#endif
#ifdef COEXIST_OPTI_EN
                case NW_L1C_SYNC_WITH_ROOT:
                    l1c_msgctrl_sync_with_root_hdl((NW_L1C_SYNC_TO_ROOT_S*)msg.msgBody);
                    break;
#endif

                case  APP_L1C_DSPLOG_CONFIG:
                    l1c_msgctrl_dsp_log_config_hdl((APP_L1C_DSPLOG_CONFIG_MSG_S*)msg.msgBody);                
                    break;
                case  APP_L1C_DSP_PRIVATE_REG_CONFIG:
                    l1c_msgctrl_dsp_para_config_hdl((APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S*)msg.msgBody);
                    break;
                case  APP_L1C_START_CHANQUALITY_STATISTICS:
                    l1c_msgctrl_quality_stat_config_hdl((APP_L1C_START_CHANQUALITY_STATISTICS_MSG_S*)msg.msgBody);
                    break;
                case APP_L1C_START_PDU_RECV_STATISTICS:
                    l1c_msgctrl_pdu_stat_config_hdl((APP_L1C_START_PDU_RECV_STATISTICS_MSG_S*)msg.msgBody);
                    break;
                case APP_L1C_SET_FIX_MCS:
                    l1c_msgctrl_fix_mcs_config_hdl((APP_L1C_SET_FIX_MCS_MSG_S*)msg.msgBody);                    
                    break;
                case APP_L1C_SET_FIX_POWER:
                    l1c_msgctrl_fix_pwr_config_hdl((APP_L1C_SET_FIX_POWER_MSG_S*)msg.msgBody);
                    break;
                    //to do if L1C support more msgs
                default:
                    break;
                }
            }
            else
            {
                plLog(ERR, "Destination error Discards this msg!\r\n");
            }

            /* Receiver needs to free the msgBody block into block pool.  */
            if (msg.msgBody)
            {
#ifdef MEMORY_POOL_USED
                SYS_MEM_DEALLOC((void *)msg.msgBody);
#else
                status = osalBlockPutApi((void *)(msg.msgBody),__func__,__LINE__);
                if(TX_SUCCESS == status)
                {
                    //plLog(TRC, "Free msgBody status");
                    msg.msgBody = TX_NULL;
                }
                else
                {
                    plLog(ERR, "Free msgBody status:%u", status);
                }
#endif        
            }
        }
        else if(status == TX_QUEUE_EMPTY)
        {
            break;
        }
        else
        {
            plLog(ERR, "status %u fatal error! \n", status);
            break;
        }
    }
    return;
}

#ifdef COEXIST_OPTI_EN
void l1c_sysctrl_process_msg_ticker()
{
    if(g_l1cTickerConfigTimingAdjust.commandSwitch == 1)
    {
        if(l1c.frame == g_l1cTickerConfigTimingAdjust.targetFrame && l1c.subframe == g_l1cTickerConfigTimingAdjust.targetSubframe)
        {
            l1i_set_sys_param(ENUM_TLV_TIME_ADJ_CONFIG, &g_l1cTickerConfigTimingAdjust.timing_adj_config, 1);
            l1c.dsp_command.config_req = 1;
            g_l1cTickerConfigTimingAdjust.commandSwitch = 0;
			plLog(INF, "set_ta_config_ticker:%u,%d,%d", g_l1cTickerConfigTimingAdjust.timing_adj_config.type, g_l1cTickerConfigTimingAdjust.timing_adj_config.sfn, g_l1cTickerConfigTimingAdjust.timing_adj_config.ta);
        }
    }
}
#endif

//not use DMA todo remame
void l1_dsp_tx_dma_start(enum l1api_msg_type type)
{
    BUF_UNIT_S *buf = get_dsp_tx_buf();

    if (type == ENUM_L1API_NO_INFO)
    {
        buf->ulLength = 0;
    }
    else
    {
        l1api_request_create(type, buf, 0);
    }
    //plLog(INF,"l1drv_private.dspTxDmaBuff = %x",*(l1drv_private.dspTxDmaBuff));
    l1drv_write_dsp();
}

void l1_dsp_sendCaliCmd(char *cmd_str)
{
    BUF_UNIT_S *buf = get_dsp_tx_buf();
    char *pstr_cmd = (char *)(buf->pBufData) + sizeof(api_msg_header_t);
    int cmdLen = strlen(cmd_str);

    printf("%s cmdLen:%d,cmd_str:%s\r\n",__func__,strlen(cmd_str),cmd_str);

    int aligned_len = ((cmdLen + 1) + 3) & ~3;
    l1api_request_create(ENUM_L1API_CALI_CMD_RQUEST, buf, aligned_len);

    strcpy(pstr_cmd,cmd_str);
    pstr_cmd[cmdLen] = '\0';
    
    l1drv_write_dsp();

}

void l1i_send_dsp()
{
    dsp_tx_bitmap_t bitmap = l1c.dsp_command;
    //plLog(INF, "l1i_send_dsp(bitmap):%x,%x,%x\n", bitmap.start_req, bitmap.config_req, bitmap.stop_req);
    //start and stop req have higher prority, so put it before config_req, dsp should not handle 2 kinds of req at one subframe
    if (bitmap.start_req)
    {
        l1_dsp_tx_dma_start(ENUM_L1API_START_RQUEST);
        l1c.dsp_command.start_req = 0;    //clear dsp command for next subframe
        return;
    }
    
    if (bitmap.stop_req)
    {
        l1_dsp_tx_dma_start(ENUM_L1API_STOP_REQUEST);
        l1c.dsp_command.stop_req = 0;    //clear dsp command for next subframe
        return;
    }

    if (bitmap.config_req)
    {
        l1_dsp_tx_dma_start(ENUM_L1API_CONFIG_REQUEST);
        l1c.dsp_command.config_req = 0;    //clear dsp command for next subframe
        return;
    }
    
    l1_dsp_tx_dma_start(ENUM_L1API_NO_INFO);
}


/*check if the SFN reported by DSP match with the one kept by L1C, Use the one from DSP if there is mismatch*/
void l1c_phyctrl_sfn_report_hdl(rxind_sfn_sf_report_t* p_sf_report)
{
    if (PHY_CTRL_DL_SYNC > l1c_phyctrl.phyctrl_mode)
    {
        return; //not report sfn before dl_sync
    }

    if ((p_sf_report->frame < MAX_FRAME_NUM) && (p_sf_report->subframe < MAX_SUBFRAME_NUM))
    {
        if ((l1c_sysctrl.frame_check != p_sf_report->frame)) //sub frame is read from reg so only check frame 
        {
            plLog(WARN, "reset fn, l1c %u.%u, dsp report %u, check:%u", l1c.frame, l1c.subframe, 
                p_sf_report->frame, l1c_sysctrl.frame_check);
            if (0 == l1c.subframe) //sfn==x.0 it is new frame start
            {
                 l1c.frame = (p_sf_report->frame + 1) & 0x1f;
            }
            else
            {
                l1c.frame = p_sf_report->frame;
            }
            //l1c.superframe = p_sf_report->superframe;//dsp does not handle superframe
        }
        if (l1c_sysctrl.subframe_check != p_sf_report->subframe)
        {
            plLog(WARN, "l1c sfn check %u dsp sfn:%u", l1c_sysctrl.subframe_check, p_sf_report->subframe);
        }
    }
    return;
}

//not using dma todo rename
void l1_dsp_rx_dma_end(u32* data, u32 bytes)
{
    sub_msg_header_t* msg_type_ptr;
    u8* tmp_ptr = TX_NULL;
    u8* sub_msg_body_ptr;
    int msg_lenth;
    api_msg_header_t* general_head_ptr = (api_msg_header_t*)data;
    int remaining_len = bytes;
    dsp_rx_bitmap_t* bitmap = &l1c.dsp_rx_cmd;
    u8 isSfnMismatch = 0;

    pl_memset(bitmap, 0, sizeof(dsp_rx_bitmap_t));
    //plLog(INF,"bytes: %d data1(0x%08X): %08X data2(0x%08X): %08X", bytes, &(data[0]), data[0], &(data[1]), data[1]);

    //plLog(TRC, "bytes = %d", bytes);
    if (bytes == 0)
    {
        return;
    }

    while (1)
    {
        //plLog(TRC, "msg_type_id = 0x%x, length = 0x%x,remaining_len:%u", general_head_ptr->msg_type_id, general_head_ptr->length, remaining_len);
        if (general_head_ptr->msg_type_id == ENUM_L1API_UE_RX_INDICATION)
        {
            tmp_ptr = (u8 *)general_head_ptr + sizeof(api_msg_header_t);
            msg_lenth = general_head_ptr->length + sizeof(api_msg_header_t);
            if(remaining_len >= msg_lenth)
            {
                /*Calculate remaining length*/
                remaining_len -= msg_lenth;
            }
            else
            {
                plLog(FATAL, "remaining_len < msg_lenth %d", msg_lenth);
                break;
            }
            msg_type_ptr = (sub_msg_header_t*)tmp_ptr;
            sub_msg_body_ptr = (u8 *)tmp_ptr + sizeof(sub_msg_header_t);
            //plLog(TRC, "msg_type = %x", msg_type_ptr->sub_msgtype);
            switch (msg_type_ptr->sub_msgtype)
            {
                case ENUM_IND_START_CONFIRM:
                    pl_memcpy(get_l1_param()->curr_start_confirm, sub_msg_body_ptr, sizeof(rxind_start_confirm_t));
                    bitmap->start_confirm = 1;
                    break;
                case ENUM_IND_NODE_INFO:
                    if (general_head_ptr->length > sizeof(sub_msg_header_t))
                    {
                        //plLog(DBG, "node info msg_lenth %u", general_head_ptr->length);
                        pl_memcpy(get_l1_param()->curr_node_info, sub_msg_body_ptr, (general_head_ptr->length - sizeof(sub_msg_header_t)));//sizeof(rxind_nodeinfo_t));
                        bitmap->node_info = 1;
                    }
                    else
                    {
                        plLog(ERR, "err node info msg_lenth %u", msg_lenth);
                        break;
                    }
                    break;
                case ENUM_IND_SFN_SF_REPORT:
                    pl_memcpy(get_l1_param()->curr_sf_report, sub_msg_body_ptr, sizeof(rxind_sfn_sf_report_t));
                    if ((msg_type_ptr->sf != get_l1_param()->curr_sf_report->subframe) 
                        || (msg_type_ptr->sfn != get_l1_param()->curr_sf_report->frame))
                    {
                        plLog(ERR, "ENUM_IND_SFN_SF_REPORT %u,%u; %u,%u; %u,%u, bytes :%u,remaining_len:%u", 
                            msg_type_ptr->sfn, msg_type_ptr->sf,
                            get_l1_param()->curr_sf_report->frame, get_l1_param()->curr_sf_report->subframe, 
                            l1c.frame, l1c.subframe,
                            bytes,remaining_len);
                        get_l1_param()->curr_sf_report->frame = (u8)msg_type_ptr->sfn;
                        get_l1_param()->curr_sf_report->subframe = (u16)msg_type_ptr->sf;
                        isSfnMismatch = 1;
                    }
                    bitmap->sfn_sf_report = 1;
                    break;
                case ENUM_IND_NODE_SEARCH_STOP_CONFIRM:
                    pl_memcpy(get_l1_param()->curr_nodeserach_stop_confirm, sub_msg_body_ptr, sizeof(rxind_nodesearch_stop_confirm_t));  
                    bitmap->nodesearch_stop = 1;
                    break;
                case ENUM_IND_MEASUREMENT_REPORT:
                    if (bitmap->meas_report < 2)
                    {
                        pl_memcpy(get_l1_param()->curr_meas_report[bitmap->meas_report], sub_msg_body_ptr, sizeof(rxind_meas_report_t)); 
                        bitmap->meas_report++;
                    }
                    else
                    {
                        plLog(ERR, "bitmap->meas_report %u", bitmap->meas_report);
                    }
                    break;
                case ENUM_IND_RF_STATUS:
                    pl_memcpy(get_l1_param()->curr_rf_status_check_confirm, sub_msg_body_ptr, sizeof(rxind_rf_state_check_confirm_t));
                    bitmap->rf_status= 1;
                    break;
                case ENUM_IND_NODE_SYN_STATUS:
                    pl_memcpy(get_l1_param()->curr_node_syn_status, sub_msg_body_ptr, sizeof(rxind_node_syn_status_t));
                    bitmap->node_sync_stat = 1;
                    plLog(INF, "set node_sync_stat:%u,%u",get_l1_param()->curr_node_syn_status->sf,get_l1_param()->curr_node_syn_status->sfn);

                    break;
                case ENUM_IND_PHY_ERROR_REPORT:
                    //son_memcpy(get_sidb()->l1_param.curr_rf_chk_rsp_info, temp_msg_type, sizeof(RF_QUERY_RSP_S)); 
                    bitmap->phy_err_report = 1;
                    break;
                case ENUM_IND_HARQ_ACK_LOST:
                    pl_memcpy(get_l1_param()->curr_harq_ack_lost, sub_msg_body_ptr, sizeof(rxind_harq_ack_lost_t)); 
                    bitmap->harq_ack_lost = 1;
                    break;
#ifdef ANTI_INTERFERE
                case ENUM_IND_RESET_READY_INDICATION:
                    bitmap->dsp_reset_ready = 1;
                    break;
                case ENUM_IND_INTF_DECISION_FEEDBACK:
                    pl_memcpy(get_l1_param()->curr_intf_decision_feedback, sub_msg_body_ptr, sizeof(rxind_intf_decision_feedback_t)); 
                    bitmap->intf_decision_fb = 1;
                    break;
#endif
#ifdef COEXIST_OPTI_EN
                case ENUM_IND_COEXIST_MASTER_TIMING:
                    pl_memcpy(get_l1_param()->curr_coexist_nb_timing, sub_msg_body_ptr, sizeof(rxind_coexist_nb_timing_t));
                    bitmap->coexist_nb_timing = 1;
                    break;
#endif
                default:
                    break;
            }
        }
        else if (general_head_ptr->msg_type_id == ENUM_L1API_CALI_CMD_RSP)
        {
            //printf("%s remaining_len:%d\r\n",__func__,remaining_len);
            
            msg_lenth = general_head_ptr->length + sizeof(api_msg_header_t);
            if(remaining_len >= msg_lenth)
            {
                /*Calculate remaining length*/
                remaining_len -= msg_lenth;
            }
            else
            {
                plLog(FATAL, "remaining_len < msg_lenth %d", msg_lenth);
                break;
            }
   
            char *cmdRsp = (char*)general_head_ptr + sizeof(api_msg_header_t);

            #ifndef WIN32
            extern int net_sendAtRspToAp(u8 *pdata,u32 length);
            //net_sendAtRspToAp((u8 *)cmdRsp,general_head_ptr->length);
            net_sendAtRspToAp((u8 *)cmdRsp,strlen(cmdRsp));
            #endif
                
            printf("caliCmdRsp:%s len:%d,strlen:%d \r\n",cmdRsp,general_head_ptr->length,strlen(cmdRsp));
            plLog(INF, "caliCmdRsp:%s len:%d,strlen:%d \r\n",cmdRsp,general_head_ptr->length,strlen(cmdRsp));
        }
        else 
        {
            plLog(FATAL, "error msg_type_id:%d\r\n", general_head_ptr->msg_type_id);            
            break;
        }
        
        if (remaining_len == 0)
        {
            // all rxind from dsp has been saved
            break;
        }
        else
        {
             /*Move point to next msg*/
            general_head_ptr = (api_msg_header_t*)((char*)general_head_ptr + msg_lenth);
        }
    }
    
    if (1 == isSfnMismatch)
    {
        char buffer[2048] = {0}; //bytes<1024
        u16 i;
        char *output = buffer;   
        u8 len = (bytes>>2);
        for (i = 0; i < len; i++) 
        {
            output += sprintf(output, "%08lX ", *(data+i));
        }
        plLog(ERR, "dump memery,%s", buffer);
    }
    return;
}

//not using dma todo rename
void l1i_dsp_rx_dma_start(void)
{
    u32 ulDspOffsetSize = 0;
    u32 ulDspDataSize = 0;
    u32 dsp_rx_reg = 0;
    u8 rxindPingpongFlag = 0;
    
    //plLog(TRC, "l1i_dsp_rx_dma_start!!!!!!!!!!!!!!!!!!!!!\n");
    rxindPingpongFlag = (l1c.subframe + 1) & 0x1;//PS (0,2,4,6,8) read PONG
    if (L1DRV_PING == rxindPingpongFlag)
    {
        ulDspOffsetSize = DSP_RX_BUFF_OFFSET1;
    }
    else
    {
        ulDspOffsetSize = DSP_RX_BUFF_OFFSET2;
    }
    
    //plLog(INF, "rx offset = 0x%x", ulDspOffsetSize);
    
    dsp_rx_reg = l1drv_read_dsp_rx_reg2(ulDspOffsetSize);
    ulDspDataSize = (dsp_rx_reg >> 16) & 0x0000ffff;
    if (ulDspDataSize == 0) /* in order to make dsp rx dma done can be called, always need to start dma */
    {
        l1drv_private.dspRxDmaBytes = 0;
        //plLog(TRC, "rx offset= 0x%x", ulDspOffsetSize);
    }
    else if ((ulDspDataSize > DSP_RX_DMA_BUFF_SIZE) || ((ulDspDataSize & 0x3) != 0)) //check data size over limit or not 4bit align
    {
        plLog(ERR, "dsp read size = 0x%x,ulDspOffsetSize:0x%x", ulDspDataSize,ulDspOffsetSize);
        l1drv_private.dspRxDmaBytes = 0;
    }
    else
    {
        //plLog(TRC, "rx len= 0x%x,rx offset= 0x%x", ulDspDataSize,ulDspOffsetSize);
        l1drv_private.dspRxDmaBytes = ulDspDataSize;
        
#ifdef PC_TEST            
        l1drv_set_dsp_reg2(0);
#else
        pl_memcpy((void*)(l1drv_private.dspRxDmaBuff), (const void*)(LTEUE_DSP_RX_BASE + ulDspOffsetSize + 4/* length */), ulDspDataSize);
        l1drv_reg_write(LTEUE_DSP_RX_BASE + ulDspOffsetSize, 0);
#endif
    }
    l1_dsp_rx_dma_end(l1drv_private.dspRxDmaBuff, l1drv_private.dspRxDmaBytes);
#ifdef PC_TEST
    g_rxind_offeset = 0;  //update offset.workround
#endif
    return;
}

/*This function executes the operation after receiving the DMA transfer from DSP completed interrupt*/
void l1c_sysctrl_dsp_rx_ready_hdl()
{

#ifndef WIN32   
    extern u32 gulPhyExceptionFlag;
    if (gulPhyExceptionFlag)
    {
        return;
    }    
#endif
    /* get msg from L1C/DSP shared REG*/
    l1i_dsp_rx_dma_start();
    
    dsp_rx_bitmap_t bitmap = {0};
    sidb_t* p_sidb =  get_sidb();

    pl_memcpy(&bitmap, &l1c.dsp_rx_cmd, sizeof(dsp_rx_bitmap_t));
    pl_memset(&l1c.dsp_rx_cmd, 0, sizeof(dsp_rx_bitmap_t));

    if (bitmap.sfn_sf_report) //sync sfn before other rxind after dlsync, do not change order
        l1c_phyctrl_sfn_report_hdl(p_sidb->l1_param.curr_sf_report);

    if (TX_TRUE == l1c.is_first_dlsync_sfn)//skip check once when sfn info just got from mib?
    {
        l1c_phyctrl.phy_next_msg = PHY_WAIT_NO_MSG;
        l1c_phyctrl.phyctrl_mode = PHY_CTRL_DL_UL_SYNC;
        set_channel_control_tlv(DL_UL_SYNCHRONIZED_MODE,NO_REASON);
        l1c.is_first_dlsync_sfn = TX_FALSE;
        plLog(INF, "DLUL_SYNC in first_dlsync_sfn");
        // tpc proc reset in l1 state transition.
        reClockingL1cTpcMan();
#if L1_CTPC_EN
        // entering dl_ul_sync, reset l1c tpc management.
        resetL1cTpcPeerMan(); 
#endif
#if L1_OTPC_EN
        // entering dl_ul_sync, reset l1c tpc management.
        resetL1cTpcLocalMan(); 
#endif
        resetMcsStat();
        postAdaBlerMcsEvnt(ADA_MCS_EVNT_RESET);
        initL1cMeas();
    }
    l1c_phyctrl_rxind_dsp_hdl(&bitmap, p_sidb);
}

#if 1
const char g_strPhyMode[][16] = { 
    "INIT", 
    "DSP_START", 
    "SETTING_RF", 
#ifdef ANTI_INTERFERE
    "FAST_LOCK", 
#endif
    "RF_CONF_DONE", 
#ifdef ANTI_INTERFERE
    "INTF_DECI_DONE",
#endif
    "DL_SYNC",
    "DL_UL_SYNC",
};
const char g_strAction[][16] = { 
    "NO_ACTION", 
    "RX_DATA", 
    "TX_DATA", 
    "DETECT_PSS", 
    "TX_BEACON0", 
    "TX_BEACON1",
    "RX_BEACON",
    "TX_CTRL",
    "AGC_DMRS_TX",
    "INTF_MEAS0",
    "INTF_MEAS1",
    "INTF_MEAS2",
    "INTF_MEAS3",
    "RX_NO_ACT",
    "ACTION_MAX",
    "NaN0"
};
#endif
extern void nw_get_sf_schdl_infos_dyn(u8 sfIdx,u8 rfIdx,u16 supfIdx, sf_schdl_t* sf_schdl);
void update_subframe_schedule_n3n4(void)
{
    u8 frame_n4 = (l1c.frame + ((l1c.subframe +4) / 10)) & 0x1f;
    u8 subframe_n4 = (l1c.subframe +4) % 10;
    sf_schdl_t subframe_sche_info_n4 = {0};
    u16 supframe_n4 = (frame_n4 < l1c.frame)? (l1c.superframe + 1) : l1c.superframe;
    
    l1c.subframe_structure_n3 = l1c.subframe_structure_n4;//new n-3 is last n-4
    l1c.action_n3 = l1c.action_n4;
    l1c.measL1_n3 = l1c.measL1_n4;
    l1c.nodeid_n3 = l1c.nodeid_n4;
    l1c.subframe_datatype_n3 = get_subframe_datatype(l1c.action_n3);
    if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
    {
        nw_get_sf_schdl_infos(subframe_n4, frame_n4 ,&subframe_sche_info_n4);
    }
    else
    {
        #ifdef DYN_SF_SCHDL
        nw_get_sf_schdl_infos_dyn(subframe_n4, frame_n4, supframe_n4, &subframe_sche_info_n4);
        #else
        #ifndef RAND_M_SF_ALLOC
        nw_get_sf_schdl_infos_with_interfer(subframe_n4, frame_n4, supframe_n4, &subframe_sche_info_n4);
        #else
        nw_get_sf_schdl_infos_with_interfer_opt(subframe_n4, frame_n4, supframe_n4, &subframe_sche_info_n4);
        #endif
        #endif
    }
    l1c.subframe_structure_n4 = subframe_sche_info_n4.sfType;//update new n-4
    l1c.action_n4 = subframe_sche_info_n4.action;
    l1c.nodeid_n4 = subframe_sche_info_n4.nodeId;
    l1c.ctrl_kind_n4 = (l1c.action_n4 == SF_TX_CTRL_DATA) ?
                        subframe_sche_info_n4.ctrlKind : 0;
    if (l1c.action_n4 == SF_RX_DATA){
        incL1cMeasRxSf(1);
    }

    L1cIntfMeasEvnt_e l1cIntfMeasEvnt = updateL1cMeasInfo(frame_n4, subframe_n4, l1c.action_n4);
    BOOL nwMeas = (l1c.action_n4 == SF_INTF_MEAS0) || 
                  (l1c.action_n4 == SF_INTF_MEAS1) ||
                  (l1c.action_n4 == SF_INTF_MEAS2) ||
                  (l1c.action_n4 == SF_INTF_MEAS3);

    if(l1cIntfMeasEvnt || nwMeas){
        plLog(INF, "phyMode %s N+4 act %s sfStruct %u act_l1cIntfMeas %u",
               g_strPhyMode[l1c_phyctrl.phyctrl_mode & 0x07], 
               g_strAction[l1c.action_n4 & 0x0F], l1c.subframe_structure_n4,
               l1cIntfMeasEvnt);
    }
        // translate to nw-action type
    if(l1cIntfMeasEvnt){
        l1c.action_n4 = (l1cIntfMeasEvnt - L1C_INTF_MEAS0) + SF_INTF_MEAS0;
        l1c.measL1_n4 = 1;
    }else{
        l1c.measL1_n4 = 0;
    }
}


void l1c_sysctrl_schedule_dl_sync()
{
#ifdef PC_TEST  ///stub on pc from dsp
    //if (l1c_phyctrl.phyctrl_mode >= PHY_CTRL_DL_SYNC)
    extern void test_add_dsp_rxind_sfn_sf_report();
    //RX ind is send from DSP every tti after dl sync
    test_add_dsp_rxind_sfn_sf_report();
#endif //PC_TEST
    //first update new sf
    l1c_sysctrl_update_timing();
    //update scheduled info and in l1c for n-3, n-4
    update_subframe_schedule_n3n4();
    //n-3, put this tlv as the first tlv every tti. update subframe_tr_type & phy_tx_flag
    update_subframe_structure();
    //after received data from dsp, handle rx_ind
    l1c_sysctrl_dsp_rx_ready_hdl();

    //phy_rx_flag check and send TLV on n-2(set flag on n-3), do not change the order
    l1c_set_rx_config();
    
    //check if n is Rx time for local node at n-3, set phy_rx_flag
    l1c_rx_preschedule_process();
    
    //send measuremetreport
    l1c_send_period_measment_report();
    l1c_send_stat_pdu_report();
}

void l1c_sysctrl_schedule_dlul_sync()//if (l1c_phyctrl.phyctrl_mode == PHY_CTRL_DL_UL_SYNC)
{
#ifdef PC_TEST  ///stub on pc from dsp
    //if (l1c_phyctrl.phyctrl_mode >= PHY_CTRL_DL_SYNC)
        extern void test_add_dsp_rxind_sfn_sf_report();
        //RX ind is send from DSP every tti after dl sync
        test_add_dsp_rxind_sfn_sf_report();
#endif //PC_TEST

    //n-2, copy TX PSCH config to FPGA
    configPschToFpga();

    //first update new sf
    l1c_sysctrl_update_timing();

    //update scheduled info and in l1c for n-3, n-4
    update_subframe_schedule_n3n4();

    //n-3, put this tlv as the first tlv every tti. update subframe_tr_type & phy_tx_flag
    update_subframe_structure();

    // update tpc tick.
    updateTpcManTick();
    //n-2, copy TX PSCH config to FPGA
    //configPschToFpga();
    
    //notice phy data tx at n-3, flag set at n-4
    if (l1c.subframe_tr_type == TX)
    {
        if (INVALID_NODE_ID != l1c.nodeid_n3)
        {
            l1c_prepare_tx_to_fpga();
        }
        else if(l1c.has_special_psch) //this sf is special psch only
        {
            l1c_prepare_fbonly_to_fpga();
        }
    }//else no TX or sche
    
    //handle rx_ind from dsp
    l1c_sysctrl_dsp_rx_ready_hdl();

    //phy_rx_flag check and send TLV on n-2(set flag on n-3), do not change the order
    l1c_set_rx_config();

    //tx preschedule at n-4, set phy_tx_flag
    l1c_tx_preschedule_process();
    
    //check if n is Rx time for local node at n-3, set phy_rx_flag
    l1c_rx_preschedule_process();
    
    //send measuremetreport
    l1c_send_period_measment_report();
    l1c_send_stat_pdu_report();
    l1c_updateMcsStatUlDl();

}

void l1c_sysctrl_schedule_dsp_init()
{
    /* do not check sfn and sf in detach mode */
    l1c.subframe = l1drv_get_sys_subframe();
    
    //handle rx_ind from dsp
    l1c_sysctrl_dsp_rx_ready_hdl();
}


void l1c_sysctrl_schedule_init_node_search()
{
    /* do not check sfn and sf in detach mode */
    l1c.subframe = l1drv_get_sys_subframe();
    // start to send subframe info after dsp config done
    l1c.subframe_tr_type  = RX;
    if (7 == l1c.subframe)//subframe_n3 == 0
    {
        l1c.subframe_structure_n3 = 6;
    }
    else
    {
        l1c.subframe_structure_n3 = 7;
    }
    plLog(INF, "SET RX TYPE %u ON before DL_SYNC, sfn %u.%u", l1c.subframe_structure_n3, l1c.frame, l1c.subframe);
        
    u8  target_subframe = (l1c.frame + ((l1c.subframe + 3) / 10)) & 0x1f; //frame_n3;
    u8  target_frame =  (l1c.subframe + 3) % 10; //subframe_n3;

    //n-3, put this tlv as the first tlv every tti. update subframe_tr_type & phy_tx_flag
#ifdef ANTI_INTERFERE
    set_subframe_structure_type_tlv((u8)l1c.carrier_freq, target_frame, target_subframe, 0);
#else
    set_subframe_structure_type_tlv(0, target_frame, target_subframe, 0);
#endif
    //handle rx_ind from dsp
    l1c_sysctrl_dsp_rx_ready_hdl();
}

// placeholder for nv_getFixPowerCfgInfo
#if 0
void nv_getFixPowerCfgInfo(u8 *fixPowerEnable,u8 *fixTxPower){
    *fixTxPower = 0;
    *fixPowerEnable = 1;
}
#endif

static inline void l1c_config_on_boot(BOOL enCfg){
    static BOOL bootCfg = TRUE;
    if(enCfg && bootCfg){
        bootCfg = FALSE;
        // extern void nv_getFixPowerCfgInfo(u8 *fixPowerEnable,u8 *fixTxPower);
        u8 fixPowerEnable = 0;
        u8 fixTxPower = 0;
        nv_getFixPowerCfgInfo(&fixPowerEnable, &fixTxPower);
#if (TX_PWR_FIXED || L1_CTPC_EN || L1_OTPC_EN)
        g_l1cTxPwrCtrl.txPwrCfgValid = e_TX_PWR_CFG_BOOST;
        g_l1cTxPwrCtrl.txPwrFixMode = fixPowerEnable;
        if(fixPowerEnable)
            g_l1cTxPwrCtrl.txPwrCfgValid |= e_TX_PWR_CFG_RANGE;
#else
        g_l1cTxPwrCtrl.txPwrCfgValid = e_TX_PWR_CFG_BOOST;
#endif
        g_l1cTxPwrCtrl.txPwrVal = fixTxPower;
        g_l1cTxPwrCtrl.txPwrBoostFlg = g_l1_3db_tx_boost_api;  // direct from app side after nvm reading done.
        plLog(INF, "boot tx fixPwr %u val %u boost %u", fixPowerEnable, fixTxPower, g_l1_3db_tx_boost_api);
    }
}

void l1c_sysctrl_interrupt_hdl()
{
    u8 phySts = l1c_phyctrl.phyctrl_mode;
    switch (phySts)
    {
        case PHY_CTRL_DL_SYNC:
            l1c_sysctrl_schedule_dl_sync();
            break;
        case PHY_CTRL_DL_UL_SYNC:
            l1c_sysctrl_schedule_dlul_sync();
            break;
        case PHY_CTRL_INIT:
        case PHY_CTRL_DSP_START:
            l1c_config_on_boot((phySts==PHY_CTRL_DSP_START));
        case PHY_CTRL_SETTING_RF:
#ifdef ANTI_INTERFERE
        case PHY_CTRL_FAST_LOCK:
        case  PHY_CTRL_RF_CONFIG_DONE:            
#endif        
            l1c_sysctrl_schedule_dsp_init();
            break;
#ifdef ANTI_INTERFERE
       case PHY_CTRL_INTF_DECISION_DONE:
#else
       case  PHY_CTRL_RF_CONFIG_DONE:            
#endif        
            l1c_sysctrl_schedule_dsp_init();
            break;
        default:
            plLog(ERR, "unexpcet mode %u",phySts);
            break;
    }
    
    /* process messages from upper layer */
    l1c_sysctrl_process_msg_queue();
        
#ifdef COEXIST_OPTI_EN
    l1c_sysctrl_process_msg_ticker();
#endif
    /* send TLV configurations to DSP, shoud handle at last*/
    l1i_send_dsp();
    //plLog(TRC, "TX to DSP finished");
#ifdef PC_TEST
    u32 status = osalSemPost(&psch_rx_sem);                //set pschrx interrupt
//#else do nothing, just wait interupt
#endif // PC_TEST
}

#if 0
void l1c_sysctrl_interrupt_hdl(void)
{
#ifdef PC_TEST  ///stub on pc from dsp
    if (l1c_phyctrl.phyctrl_mode >= PHY_CTRL_DL_SYNC)
    {
        extern void test_add_dsp_rxind_sfn_sf_report();
        //RX ind is send from DSP every tti after dl sync
        test_add_dsp_rxind_sfn_sf_report();
    }            
#endif //PC_TEST
#ifdef ANTI_INTERFERE 
    if (l1c_phyctrl.phyctrl_mode == PHY_CTRL_RF_CONFIG_DONE)//after RF_CONFIG before init INTF_DECISION
    {
        //update sf from reg
        l1c.subframe = l1drv_get_sys_subframe();
        
        if (l1c_phyctrl.phy_next_msg != PHY_WAIT_INTF_DECISION)
        {//STILL NEED TO SEND interference_detect
            static u8 firstFreqCurSf = 0;            
            intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();
            static u8 i = 0;
            extern u8 channelNumPerMeas[3][4];
            //measFreqNumwhole bw
            u8 measFreqNumInOnePeriod
                = ((pIntfParamInfos->chanNum - 1) /channelNumPerMeas[l1c.bw_index][pIntfParamInfos->chanInterval]) + 1;
            u8 freq_num_last = measFreqNumInOnePeriod % 6;
            u8 count_for_6freq = measFreqNumInOnePeriod / 6;

            if (i < count_for_6freq)
            {   
                set_interference_detect_tlv(0, firstFreqCurSf, 6, pIntfParamInfos->chanInterval);
                plLog(DBG, "i:%u,chanInterval:%u,firstFreqCurSf:%u", i, pIntfParamInfos->chanInterval, firstFreqCurSf);
                i++;                
                firstFreqCurSf += 6 * channelNumPerMeas[l1c.bw_index][pIntfParamInfos->chanInterval];
            }
            else if (i == count_for_6freq)
            {
                //the last detect
                if (freq_num_last != 0)
                {
                    set_interference_detect_tlv(0, firstFreqCurSf, freq_num_last, pIntfParamInfos->chanInterval);
                    plLog(DBG, "i:%u,freq_num_last:%u,firstFreqCurSf:%u", i, freq_num_last, firstFreqCurSf);
                }
                l1c_phyctrl.phy_next_msg = PHY_WAIT_INTF_DECISION;
                i = 255;
                firstFreqCurSf = 255;
            }
            else
            {   
                plLog(ERR, "SHOULD WAIT_INTF_DECISION",l1c_phyctrl.phyctrl_mode);
            }
        }//else 
        else
        {
            plLog(ERR, "PHY_WAIT_INTF_DECISION");
        }
    }
    else if (l1c_phyctrl.phyctrl_mode < PHY_CTRL_DL_SYNC)
#else
    if (l1c_phyctrl.phyctrl_mode < PHY_CTRL_DL_SYNC)
#endif
    {
        /* do not check sfn and sf in detach mode */
        l1c.subframe = l1drv_get_sys_subframe();
        l1c.subframe_tr_type  = RX;
        if (6 == l1c.subframe)//subframe_n4 == 0
        {
            l1c.subframe_structure_type = 6;
        }
        else
        {
            l1c.subframe_structure_type = 7;
        }
        plLog(INF, "SET RX, TYPE %u ON after DSP_START before DL_SYNC, sfn %u.%u",
            l1c.subframe_structure_type,l1c.frame,l1c.subframe);
    }
    else//after get dsp dlsync stat
    {
        //first update new sf
        l1c_sysctrl_update_timing();

        //update scheduled info and in l1c for n-3, n-4
        update_subframe_schedule_n3n4();

        //n-3, put this tlv as the first tlv every tti. update subframe_tr_type & phy_tx_flag
        update_subframe_structure();

        //tx should be scheduled after DL_UL_SYNC
        if (l1c_phyctrl.phyctrl_mode == PHY_CTRL_DL_UL_SYNC)
        {
            //n-2, copy TX PSCH config to FPGA
            configPschToFpga();
            //notice phy data tx at n-3, flag set at n-4
            if (l1c.subframe_tr_type == TX)
            {
                if (INVALID_NODE_ID != l1c.nodeid_n3)
                {
                    l1c_prepare_tx_to_fpga();
                }
                else if(l1c.has_special_psch) //this sf is special psch only
                {
                    l1c_prepare_fbonly_to_fpga();
                }
            }//else no TX or sche
        }
    }
    
    /* get msg from L1C/DSP shared REG*/
    l1i_dsp_rx_dma_start();
    //after received data from dsp, handle rx_ind
    l1c_sysctrl_dsp_rx_ready_hdl();

     //do nothing before dsp start, send sf struc info before dlsync
    if (l1c_phyctrl.phyctrl_mode >= PHY_CTRL_DL_SYNC)
    {
        //phy_rx_flag check and send TLV on n-2(set flag on n-3), do not change the order
        l1c_set_rx_config();

        //tx preschedule at n-4, set phy_tx_flag
        if (l1c_phyctrl.phyctrl_mode == PHY_CTRL_DL_UL_SYNC)
        {
            l1c_tx_preschedule_process();
        }
        
        //check if n is Rx time for local node at n-3, set phy_rx_flag
        l1c_rx_preschedule_process();
        
        //send measuremetreport
        l1c_send_period_measment_report();
        l1c_send_stat_pdu_report();
    }

    /* process messages from upper layer */
    l1c_sysctrl_process_msg_queue();
        
    /* send TLV configurations to DSP, shoud handle at last*/
    l1i_send_dsp();
    //plLog(TRC, "TX to DSP finished");
    
#ifdef PC_TEST
    u32 status = osalSemPost(&psch_rx_sem);                //set pschrx interrupt
//#else do nothing, just wait interupt
#endif // PC_TEST
}
#endif

/*This function release the l1 sem*/
  _NO_INSTRUMENT_  
void l1c_sem_give()
{
    u32 status = TX_SUCCESS;

    status = osalSemPost(&l1_sem);
    if (TX_SUCCESS != status)
    {
        plLog(ERR,"!!!!!!!!!!!!!!!!!!!!!!!Main: Post l1_sem fail. \n");
    }
}


#if 0 //STUB for test, to do later can used by AT
void stub_start_request()
{
    msg_head_struct_t msg = { 0 };
    msg.msgId = APP_L1C_START_REQUEST;
    msg.dstId = L1C_TASK_ID;
    msg.srcId = APP_TASK_ID;
    msg.length = 0;
    osalQueuePost(&l1cQ, &msg);
    plLog(INF, "stub APP_L1C_START_REQUEST");
}

void stub_start_node_search()
{
    msg_head_struct_t msg = { 0 };
    msg.msgId = NW_L1C_NODE_SEARCH_START;
    msg.dstId = L1C_TASK_ID;
    msg.srcId = NW_TASK_ID;
    msg.length = sizeof(NW_L1C_NODE_SEARCH_START_MSG_S);
    NW_L1C_NODE_SEARCH_START_MSG_S*msgBody = TX_NULL;
    if(TX_SUCCESS == osalBlockGetApi((void**)&msgBody, MSG_BLOCK, sizeof(NW_L1C_NODE_SEARCH_START_MSG_S), 0, __func__, __LINE__))
    {
        msgBody->frequency = 1000000;
        msgBody->networkId = 66;
        msgBody->nodeSearchType = NS_INIT_SEARCH;
        msg.msgBody = (u32*)msgBody;
        osalQueuePost(&l1cQ, &msg);
    }
    plLog(INF, "stub NW_L1C_NODE_SEARCH_START");
}

void stub_nw_start_beacon_ind()
{
    msg_head_struct_t msg = { 0 };
    msg.msgId = NW_L1C_START_BEACON_TX_IND;
    msg.dstId = L1C_TASK_ID;
    msg.srcId = NW_TASK_ID;
    msg.length = sizeof(NW_L1C_START_BEACON_TX_MSG_S);
    NW_L1C_START_BEACON_TX_MSG_S *msgBody = TX_NULL;
    if(TX_SUCCESS == osalBlockGetApi((void**)&msgBody, MSG_BLOCK, sizeof(NW_L1C_START_BEACON_TX_MSG_S), 0, __func__, __LINE__))
    {
        msgBody->nodeid = 0;
        msgBody->frame = 0;
        msgBody->mcs = 2;
        msgBody->txpower = 66;
        msg.msgBody = (u32*)msgBody;
        osalQueuePost(&l1cQ, &msg);
    }
    plLog(INF, "stub stub_nw_start_beacon_ind");
}

void stub_nw_time_adjust_ind()
{
    msg_head_struct_t msg = { 0 };
    msg.msgId = NW_L1C_TA_ADJUST_IND;
    msg.dstId = L1C_TASK_ID;
    msg.srcId = NW_TASK_ID;
    msg.length = sizeof(NW_L1C_TA_ADJUST_IND_MSG_S);
    NW_L1C_TA_ADJUST_IND_MSG_S *msgBody = TX_NULL;
    if(TX_SUCCESS == osalBlockGetApi((void**)&msgBody, MSG_BLOCK, sizeof(NW_L1C_TA_ADJUST_IND_MSG_S), 0, __func__, __LINE__))   
    {
        msgBody->timeAdjust = 111;
        msgBody->targetFrame = 1;
        msgBody->targetSubframe = 8;
        msg.msgBody = (u32*)msgBody;
        osalQueuePost(&l1cQ, &msg);
    }
    plLog(INF, "stub stub_nw_time_adjust_ind");
}
#endif
