/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include "psinterface.h"
#include   "l1c_common.h"
#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "l1_interface.h"
#include   "l1c_phyctrl.h"
#include   "l1c_sysctrl.h"
#include   "l1drv.h"
#include   "pl_log.h"
#ifdef PC_TEST
#include   "node_infos_base.h"
#endif
#ifndef WIN32
#include "nvm.h"
#endif
#undef THIS_MODULE
#define THIS_MODULE               MODULE_L1C

l1c_t l1c;
RF_Calibration_STRU_t gstRfCaliInfo;
RF_Calibration_STRU_t *g_pRfConfig  = &gstRfCaliInfo;
uint16_t g_rfPlatform = 0;

u32 l1cCnt = 0;
extern Harq_Feedback g_harqFeedback;
extern sliceAllocator_t g_harqSliceAllocator;

_NO_INSTRUMENT_  
static void* pl_malloc(u32 size)
{
    s8* pointer = OSAL_NULL;
    if(osalByteGet(&siDbPool, (void**)&pointer, size,__func__,__LINE__) != TX_SUCCESS)
    {
        plLog(FATAL, "allocate db error");
    }
    return pointer;
}

#ifndef PC_TEST
extern int glNwTaskInitFlag;
  _NO_INSTRUMENT_  
static u32  send1msHeartbeatMsg(void)
{
    if (glNwTaskInitFlag != 1)
    {
        return 0;
    }        
    
    u32 status = 0;
    msg_head_struct_t msg = { 0 };
    msg.msgId = SUBFRAME_TIMING_HEARTBEAT;
    msg.dstId = NW_TASK_ID;
    msg.srcId = L1C_TASK_ID;
    msg.length = 0;
    msg.msgBody = TX_NULL;
    status = osalQueueFrontPost(&nwQ, &msg);
    return status;
}
#endif


void l1_param_init(void)
{
    int i;
    node_sys_param_t* sys_param;
    get_l1_param()->curr_sys_config = node_config_tlv;
    for (i = ENUM_TLV_ZERO + 1; i < ENUM_TLV_LAST; i++)
    {
        sys_param = &node_config_tlv[i - 1];
        sys_param->data = pl_malloc(sys_param->length);
        //set default value for l1c TLV table
        switch ((node_tlv_type_t)i)
        {
        case ENUM_TLV_CHANNEL_CONTROL:
        {
            channel_control_tlv_t* channel_control = (channel_control_tlv_t*)sys_param->data;
            channel_control->mode_control = DETACHED_MODE;
            channel_control->detach_cause = TLV_INVALID_U8;
            channel_control->HARQ_monitor = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_NODE_SPECIFIC_CONFIG:
        {
            node_specific_config_tlv_t* node_specific_config = (node_specific_config_tlv_t*)sys_param->data;
            pl_memset(node_specific_config, 0x0, sizeof(node_specific_config_tlv_t));
            node_specific_config->ante_bitmap_rx = 0;
            node_specific_config->ante_bitmap_tx = 0;
            break;
        }
        case ENUM_TLV_NODE_SEARCH_CONTROL:
        {
            node_search_control_tlv_t* node_search_control = (node_search_control_tlv_t*)sys_param->data;
            node_search_control->ns_flag = TLV_INVALID_U8;
            node_search_control->ns_type = TLV_INVALID_U8;
            node_search_control->node_num = TLV_INVALID_U8;
            pl_memset(node_search_control->phy_nodeid, TLV_INVALID_U8, 32);
            break;
        }
        case ENUM_TLV_SSB_TX_CONFIG:
        {
            ssb_tx_config_tlv_t* ssb_tx_config = (ssb_tx_config_tlv_t*)sys_param->data;
            ssb_tx_config->ssb_flag = TLV_INVALID_U8;
            ssb_tx_config->tx_bw = TLV_INVALID_U8;
            ssb_tx_config->nodeid = TLV_INVALID_U8;
            ssb_tx_config->node_type = TLV_INVALID_U8;
            ssb_tx_config->target_frame = TLV_INVALID_U8;
            ssb_tx_config->target_subframe = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_TIME_ADJ_CONFIG:
        {
            timing_adj_config_tlv_t* timing_adj_config = (timing_adj_config_tlv_t*)sys_param->data;
            timing_adj_config->flag = TLV_INVALID_U8;
            timing_adj_config->ta = TLV_INVALID_U16;
            break;
        }
        case ENUM_TLV_DATA_RX_CONFIG:
        {
            data_rx_config_tlv_t* data_rx_config = (data_rx_config_tlv_t*)sys_param->data;
            data_rx_config->target_fn = TLV_INVALID_U8;
            data_rx_config->target_sfn = TLV_INVALID_U8;
            data_rx_config->subframe_data_type = TLV_INVALID_U8;
            data_rx_config->source_node_id = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_PCCH_TX_CONFIG:
        {
            pcch_tx_config_tlv_t* pcch_tx_config = (pcch_tx_config_tlv_t*)sys_param->data;
            pcch_tx_config->dci_num= TLV_INVALID_U8;
            pcch_tx_config->target_sfn = TLV_INVALID_U8;
            pcch_tx_config->target_subf = TLV_INVALID_U8;
            pcch_tx_config->rsv = TLV_INVALID_U8;
            pcch_tx_config->pschtx_power = TLV_INVALID_U8;
            pcch_tx_config->dci_para[0].DCIType = TLV_INVALID_U8;
            pcch_tx_config->dci_para[1].DCIType = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_SUBFRAME_STRUCTURE:
        {
            subframe_structure_type_tlv_t* subframe_structure_type = (subframe_structure_type_tlv_t*)sys_param->data;
            subframe_structure_type->subframe_structure_type = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_LOG_LEVEL:
        {
            dsp_log_cfg_tlv_t* dsp_log_config = (dsp_log_cfg_tlv_t*)sys_param->data;
            dsp_log_config->HLMOD_level = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_TEST_PARAM:
        {
            dsp_testpara_tlv_t* dsp_test_para = (dsp_testpara_tlv_t*)sys_param->data;
            dsp_test_para->parameter[0] = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_RF_CONFIG:
        {
            //dsp_rf_cfg_tlv_t* dsp_rf_config = (dsp_rf_cfg_tlv_t*)sys_param->data;
            //dsp_rf_config->u8FreqBand = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_GAIN_TABLE_CONFIG0:
        case ENUM_TLV_GAIN_TABLE_CONFIG1:
        {
            dsp_gain_tbl_tlv_t* dsp_gain_tbl = (dsp_gain_tbl_tlv_t*)sys_param->data;
            dsp_gain_tbl->stGainSubTable[0].u8DCandDig = TLV_INVALID_U8;
            break;
        }
#ifdef ANTI_INTERFERE
        case ENUM_TLV_FAST_LOCK_CONFIG:
        {
            fast_lock_tlv_t* fast_lock = (fast_lock_tlv_t*)sys_param->data;
            fast_lock->initChanFreq = TLV_INVALID_U8;
            break;
        }
        case ENUM_TLV_INTF_INIT_CONFIG:
        {
            intf_init_cfg_tlv_t* intf_init_config = (intf_init_cfg_tlv_t*)sys_param->data;
            intf_init_config->intfDetMode = TLV_INVALID_U8;
            break;
        }
        //case ENUM_TLV_INTF_DETECT_CONFIG:
        //{
        //    intf_detect_cfg_tlv_t* intf_detect_config = (intf_detect_cfg_tlv_t*)sys_param->data;
        //    intf_detect_config->target_sfn = TLV_INVALID_U8;
        //    break;
        //}
        case ENUM_TLV_INTF_DECISION:
        {
            intf_get_intf_dec_tlv_t* intf_res = (intf_get_intf_dec_tlv_t*)sys_param->data;
            intf_res->intf_dec_fb = TLV_INVALID_U8;
            break;
        }
#endif
        case ENUM_TLV_TX_POWER_CTRL_CONFIG:
        {
            tx_power_ctrl_tlv_t* tx_power_ctrl = (tx_power_ctrl_tlv_t*)sys_param->data;
            tx_power_ctrl->ctrl_type = TLV_INVALID_U8;
            tx_power_ctrl->adjust_txPwr_dB = TLV_INVALID_S8;
            tx_power_ctrl->boostFlag= TLV_INVALID_U8;
            tx_power_ctrl->rsv = TLV_INVALID_U8;
            break;
        }
        default:
            break;
        }
    }

    get_l1_param()->curr_subframe_config[0] = (subframe_config_t*)pl_malloc(sizeof(subframe_config_t));
    get_l1_param()->curr_subframe_config[1] = (subframe_config_t*)pl_malloc(sizeof(subframe_config_t));
    get_l1_param()->curr_start_confirm = (rxind_start_confirm_t*)pl_malloc(sizeof(rxind_start_confirm_t));
    get_l1_param()->curr_node_info = (rxind_nodeinfo_t*)pl_malloc(sizeof(rxind_nodeinfo_t));
    get_l1_param()->curr_sf_report = (rxind_sfn_sf_report_t*)pl_malloc(sizeof(rxind_sfn_sf_report_t));
    get_l1_param()->curr_nodeserach_stop_confirm = (rxind_nodesearch_stop_confirm_t*)pl_malloc(sizeof(rxind_nodesearch_stop_confirm_t));
    get_l1_param()->curr_meas_report[0] = (rxind_meas_report_t*)pl_malloc(sizeof(rxind_meas_report_t));
    get_l1_param()->curr_meas_report[1] = (rxind_meas_report_t*)pl_malloc(sizeof(rxind_meas_report_t));
    get_l1_param()->curr_rf_status_check_confirm = (rxind_rf_state_check_confirm_t*)pl_malloc(sizeof(rxind_rf_state_check_confirm_t));
    get_l1_param()->curr_node_syn_status = (rxind_node_syn_status_t*)pl_malloc(sizeof(rxind_node_syn_status_t));
    get_l1_param()->curr_phy_err_report = (rxind_phy_error_report_t*)pl_malloc(sizeof(rxind_phy_error_report_t));
    get_l1_param()->curr_harq_ack_lost = (rxind_harq_ack_lost_t*)pl_malloc(sizeof(rxind_harq_ack_lost_t));
#ifdef ANTI_INTERFERE
    get_l1_param()->curr_intf_decision_feedback = (rxind_intf_decision_feedback_t*)pl_malloc(sizeof(rxind_intf_decision_feedback_t));
#endif
}



 /*  This function initialize the L1C task */
void l1c_init()
{
    plLog(INF, "l1c init");
    pl_memset(&l1c, 0, sizeof(l1c_t));
    l1_param_init();
    l1c.subframe = 0;
    l1c.frame = 0;
    l1c.bw_index = 0x07; //init bandwidth is 20M
    l1c.ctrl_bw_index = 0x07; //init bandwidth is 20M
    l1c.carrier_freq = 0xFFFFFFFF;
    l1c.isDistribute = 0;
    l1c.ta_frame = INVALID_VALUE_U8;
    l1c.ta_subframe = INVALID_VALUE_U8;
    l1c.rx_ante_bitmap = 0; //init to invalid
    l1c.tx_ante_bitmap = 0; //init to invalid
    l1c.tm = 2;  //multiplexing
    l1c.node_id = INVALID_VALUE_U8; //VALID NODE ID SET AFTER APP CONFIG
    l1c.max_harq_tx = MAX_HARQ_RETX_NUM;
    l1c.is_first_dlsync_sfn = TX_FALSE;
    l1c.has_special_psch = 0;
    l1c.fixMcsTest = 0; //non test mode
    l1c.next_report_frame = 16; //invalid value, no report
    l1c.next_stat_subframe = 16; //invalid value, no report
    l1c.measmentReportBitmap = 0; //no meas report default
    l1c.pduStatBitmap = 0; //no pdu stat default
    l1c.afc_config.afc_calibration = 0x1234;
    g_rfPlatform = 0;

#ifndef WIN32
    if (ps_nvm_read(L1C_TASK_ID, NVM_RF_CALIBRATION, g_pRfConfig, sizeof(RF_Calibration_STRU_t)))
    {
        plLog(FATAL, "get RfConfig fail");
        return;
    }
    g_rfPlatform = g_pRfConfig->u16RFPlatform;
    l1c.afc_config.afc_calibration = g_pRfConfig->u16AfcInitCtrlWord;
    printf("afc config,afcInit:%lx,afcSlop:%d, platform:%u\n", l1c.afc_config.afc_calibration, g_pRfConfig->u16AfcSlop, g_pRfConfig->u16RFPlatform);
#else
    g_testsfn = 1;
#endif

    l1drv_buffer_init();
    l1c_sysctrl_init();
    l1c_phyctrl_init();
    allocate_harq_slice_buffers();
    sliceAllocator_init(&g_harqSliceAllocator);
    //harq feedbback table init
    g_harqFeedback.new_fb_mask = 0;
    for (int i = 0; i < MAX_NODE_NUM; i++)
    {
        g_harqFeedback.fb[2*i] = 0x3fffffffffffffff;//default all dtx, todo cqi
        g_harqFeedback.fb[2*i+1] = 0xffffffffffffffff;//default all dtx, todo cqi
    }
}

#ifndef WIN32
  extern int idleTaskClearCount;
  extern OSAL_TASK               idleTask;
#endif
  _NO_INSTRUMENT_  
void l1cTaskEntry(u32 taskInPara)
{
    THREAD_STATS_INIT;
    u32    status = 0;
        
    l1c_init();

#ifdef PC_TEST
    l1c_sem_give();
#endif

    /* l1ctask */
    while (1)
    {
#ifndef WIN32
        
        if (idleTaskClearCount > IDLE_TASK_WAIT_CLEAR_MS)
        {
        	unsigned int old_priority;
            int result = 0;
            result = tx_thread_priority_change(&idleTask,2,&old_priority);
            printf("idleTask old_priority:%d,change result:%d,\r\n",old_priority,result);
            
            idleTaskClearCount = 0;
            
        }

        idleTaskClearCount++;
        
#endif
        extern BOOL g_L1cTaskOn;
        g_L1cTaskOn = TRUE;

        /* Print results.  */
        //plLog(TRC,"L1c task: %d\r\n", l1cCnt++);
        /*Wait for display to be available, then lock it*/
        status = osalSemPend(&l1_sem);
        if (status != TX_SUCCESS)
        {
            plLog(FATAL,"Task %d: get l1_sem status:= %d \r\n", taskInPara, status);
            return;
        }
        THREAD_STATS_ENTER(taskInPara-1);
        l1c_sysctrl_interrupt_hdl();

#ifndef PC_TEST
        status = send1msHeartbeatMsg();
        //status = osalEventFlagsSet(&eventFlags1ms, (BIT_MASK_GEN(APP_TASK_ID) + BIT_MASK_GEN(NW_TASK_ID)), TX_OR);   ///< Do logical OR operation with current event flag group
        if (TX_SUCCESS != status)
        {
            plLog(ERR,"Main: sending 1ms HeartBeat is ERR:%u \n",status);        
        }
#endif
        THREAD_STATS_EXIT(taskInPara-1);
    }//while(1)
}


#ifdef PC_TEST
//to define paramer structure for test
typedef struct l1c_param_cof
{
    u8 frame;
    u8 subframe;
    u8 ta_frame;
    u8 ta_subframe;
}l1c_param_cof_t;


/// <summary>
/// //add dengyiyun to configure test data in L1C
/// </summary>
/// <param name="data"></param>
void test_l1c_param_set(u8* data)
{
    l1c_param_cof_t* param = (l1c_param_cof_t*)data;
    l1c.frame = param->frame;
    l1c.subframe = param->subframe;
    l1c.ta_frame = param->ta_frame;
    l1c.ta_subframe = param->ta_subframe;
    g_testsfn = l1c.frame *10+ l1c.subframe;
}
#endif

