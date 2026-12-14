/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include "l1c_common.h"
#include "sysmem.h"
#include "l1_interface.h"
#include "l1drv.h"
#include "l1c_phyctrl.h"
#include "l1c_sysctrl.h"
#include "nw_access.h"
#include "app_task.h"
#include "Global_Macro.h"

#include "tx_api.h"
#include <os_porting.h>

#undef THIS_MODULE
#define THIS_MODULE               MODULE_L1C

extern OSAL_BYTE_POOL     siDbPool;

tlv_cfg_record_t tlv_cfg_record = { 0 };

BOOL g_tlvDbg = FALSE;
u16 g_tlvOffset = 0;
pcch_tx_config_tlv_t g_pcch_tx_config_bak = {0};
BOOL g_pcch_tx_config_bak_en = FALSE;

ALIGN(64) node_sys_param_t node_config_tlv[] = {
    { ENUM_TLV_CHANNEL_CONTROL,                 1,       sizeof(channel_control_tlv_t),          0,   0},
    { ENUM_TLV_NODE_SPECIFIC_CONFIG,           2,       sizeof(node_specific_config_tlv_t),    0,   0},
    { ENUM_TLV_NODE_SEARCH_CONTROL,          3,       sizeof(node_search_control_tlv_t),     0,   0},
    { ENUM_TLV_SSB_TX_CONFIG,                       4,       sizeof(ssb_tx_config_tlv_t),              0,   0},
    { ENUM_TLV_TIME_ADJ_CONFIG,                    5,       sizeof(timing_adj_config_tlv_t),        0,   0},
    { ENUM_TLV_DATA_RX_CONFIG,                     6,       sizeof(data_rx_config_tlv_t),            0,   0},
    { ENUM_TLV_PCCH_TX_CONFIG,                     7,       sizeof(pcch_tx_config_tlv_t),            0,   0},
    { ENUM_TLV_SUBFRAME_STRUCTURE,             8,       sizeof(subframe_structure_type_tlv_t),    0,   0},
    { ENUM_TLV_LOG_LEVEL,                              9,       sizeof(dsp_log_cfg_tlv_t),                 0,   0},
    { ENUM_TLV_TEST_PARAM,                          10,       sizeof(dsp_testpara_tlv_t),                0,   0},
    /*In order to be compatible with the DSP version, a fixed value of 132 is temporarily set, and it will be changed back to the actual size later*/
    { ENUM_TLV_RF_CONFIG,                            11,       132/*sizeof(dsp_rf_cfg_tlv_t)*/,                  0,   0},
    { ENUM_TLV_GAIN_TABLE_CONFIG0,             12,       sizeof(dsp_gain_tbl_tlv_t),              0,   0},
    { ENUM_TLV_GAIN_TABLE_CONFIG1,             13,       sizeof(dsp_gain_tbl_tlv_t),              0,   0},
// #ifdef ANTI_INTERFERE
    { ENUM_TLV_FAST_LOCK_CONFIG,                 14,       sizeof(fast_lock_tlv_t),                  0,   0},
    { ENUM_TLV_INTF_INIT_CONFIG,                  15,       sizeof(intf_init_cfg_tlv_t),               0,   0},
   // { ENUM_TLV_INTF_DETECT_CONFIG,              16,       sizeof(intf_detect_cfg_tlv_t),           0,   0},
    { ENUM_TLV_INTF_DECISION,                       16,       sizeof(intf_get_intf_dec_tlv_t),           0,   0},
    { ENUM_TLV_TX_POWER_CTRL_CONFIG,          17,       sizeof(tx_power_ctrl_tlv_t),           0,   0},
    { ENUM_TLV_DSP_RESET_CONFIG,          18,       0,           0,   0},
    { ENUM_TLV_LAST,                                     19,      0,      0,   0}
// #else
//    { ENUM_TLV_LAST,                                      14,      0,      0,   0}
// #endif
};

sidb_t sidb;

int l1i_set_sys_param(node_tlv_type_t type, void* value, int flag)
{
    //State indication
    if (type == ENUM_TLV_CHANNEL_CONTROL)
    {
        static int state = 0;
        channel_control_tlv_t* p0 = (channel_control_tlv_t*)value;
        if (state != p0->mode_control)
        {
            state = p0->mode_control;
            plLog(INF, "DSP State changes to %d", state);
        }
    }

    //count TLVs need to be updated
    node_sys_param_t* param = &node_config_tlv[type - 1];
    if ((0 == param->flag) && (1 == flag))
    {
        tlv_cfg_record.tlvType[tlv_cfg_record.tlvNum] = type - 1;
        tlv_cfg_record.tlvNum++;
    }

    //invalid check.
    switch (type)
    {
    case ENUM_TLV_CHANNEL_CONTROL:
    {
        channel_control_tlv_t* pchannel_control = (channel_control_tlv_t*)value;
        if ((pchannel_control->mode_control > IDLE_MODE) 
            || (pchannel_control->detach_cause == TLV_INVALID_U8))
        {
            plLog(FATAL, "parameter in CHANNEL CONTROL Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_NODE_SPECIFIC_CONFIG:
    {
        node_specific_config_tlv_t* pnode_specific_config = (node_specific_config_tlv_t*)value;
        if ((pnode_specific_config->tx_bw > 2) || (pnode_specific_config->nodeid > 32))
        {
            plLog(FATAL, "parameter in NODE SPECIFIC CONFIG Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_NODE_SEARCH_CONTROL:
    {
        node_search_control_tlv_t* pnode_search_control = (node_search_control_tlv_t*)value;
        if ((pnode_search_control->ns_flag == TLV_INVALID_U8) || (pnode_search_control->ns_type == TLV_INVALID_U8))
        {
            plLog(FATAL, "parameter in NODE SEARCH CONTROL Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
     case ENUM_TLV_SSB_TX_CONFIG:
    {
        ssb_tx_config_tlv_t* pssb_tx_config = (ssb_tx_config_tlv_t*)value;
        if (pssb_tx_config->ssb_flag == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in ssb TX Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_TIME_ADJ_CONFIG:
    {
        timing_adj_config_tlv_t* ptiming_adj_config = (timing_adj_config_tlv_t*)value;
        if (ptiming_adj_config->flag == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in TA ADJUSTIMENT CONFIG Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_DATA_RX_CONFIG:
    {
        data_rx_config_tlv_t* pdata_rx_config = (data_rx_config_tlv_t*)value;
        if (pdata_rx_config->target_sfn == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in DATA TX CONFIG Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_PCCH_TX_CONFIG:
    {
        pcch_tx_config_tlv_t* ppcch_tx_config = (pcch_tx_config_tlv_t*)value;
        if (ppcch_tx_config->dci_num == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in PCCH TX CONFIG Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_SUBFRAME_STRUCTURE:
    {
        subframe_structure_type_tlv_t* psubframe_structure_type = (subframe_structure_type_tlv_t*)value;
        if (psubframe_structure_type->subframe_structure_type == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in frame structure Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_LOG_LEVEL:
    {
        dsp_log_cfg_tlv_t* pdsp_log_config = (dsp_log_cfg_tlv_t*)value;
        if (pdsp_log_config->HLMOD_level == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in log level Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_TEST_PARAM:
    {
        dsp_testpara_tlv_t* pdsp_test_para = (dsp_testpara_tlv_t*)value;
        if (pdsp_test_para->parameter[0] == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in test param Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_RF_CONFIG:
    {
        /*
        dsp_rf_cfg_tlv_t* pdsp_rf_config = (dsp_rf_cfg_tlv_t*)value;
        if (pdsp_rf_config->u8FreqBand == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in rf config Invalid !");
            param->flag = 0;
            return 0;
        }
        */
        break;
    }
    case ENUM_TLV_GAIN_TABLE_CONFIG0:
    case ENUM_TLV_GAIN_TABLE_CONFIG1:
    {
        dsp_gain_tbl_tlv_t* pdsp_gain_config = (dsp_gain_tbl_tlv_t*)value;
        if (pdsp_gain_config->stGainSubTable[0].u8DCandDig == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in gain config Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
#ifdef ANTI_INTERFERE		
    case ENUM_TLV_FAST_LOCK_CONFIG:
    {
        fast_lock_tlv_t* fastlock_config = (fast_lock_tlv_t*)value;
        if (fastlock_config->initChanFreq == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in fast lock Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    case ENUM_TLV_DSP_RESET_CONFIG:
        break;
    case ENUM_TLV_INTF_INIT_CONFIG:
    {
        intf_init_cfg_tlv_t* intf_init_config = (intf_init_cfg_tlv_t*)value;
        if (intf_init_config->intfDetMode == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in intf init Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
   // case ENUM_TLV_INTF_DETECT_CONFIG:
   // {
     //   intf_detect_cfg_tlv_t* intf_detect_config = (intf_detect_cfg_tlv_t*)value;
      //  if (intf_detect_config->target_sfn == TLV_INVALID_U8)
     //   {
      //      plLog(FATAL, "parameter in intf detect Invalid !");
       //     param->flag = 0;
       //     return 0;
      //  }
    //    break;
    //}
    case ENUM_TLV_INTF_DECISION:
    {
        intf_get_intf_dec_tlv_t* intf_res = (intf_get_intf_dec_tlv_t*)value;
        if (intf_res->intf_dec_fb == TLV_INVALID_U8)
        {
            plLog(FATAL, "parameter in get intf dec Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
#endif
    case ENUM_TLV_TX_POWER_CTRL_CONFIG:
    {
        tx_power_ctrl_tlv_t* tx_power_ctrl = (tx_power_ctrl_tlv_t*)value;
        if ((tx_power_ctrl->adjust_txPwr_dB == TLV_INVALID_S8)||(tx_power_ctrl->ctrl_type == TLV_INVALID_U8))
        {
            plLog(FATAL, "parameter in intf detect Invalid !");
            param->flag = 0;
            return 0;
        }
        break;
    }
    default:
        break;
    }
    
    if (value)
    {
        pl_memcpy(param->data, value, param->length);
    }
    param->flag = flag;
    return 0;
};


  _NO_INSTRUMENT_   sidb_t* get_sidb(void) { return &sidb; }

  _NO_INSTRUMENT_   l1_param_t* get_l1_param(void)
{
    return &(get_sidb()->l1_param);
}

void checkMemConsistency(void* pSrc, u8 checkPointNo){
    if(g_pcch_tx_config_bak_en){
        pcch_tx_config_tlv_t tmpDst = {0};
        pl_memcpy(&tmpDst, (u8*)pSrc, sizeof(pcch_tx_config_tlv_t));
        int cmpFlg = memcmp(&tmpDst, &g_pcch_tx_config_bak, sizeof(pcch_tx_config_tlv_t));
        if(cmpFlg != 0){
            plLog(WARN, "Error, pcchTx mem corruption detected. Check point 0x%02X, CMP: %d", checkPointNo, cmpFlg);
        }
    }
}

void checkMemConsistencyL12Dsp(void* pSrc, u8 checkPointNo){
    if(g_tlvDbg){
        u8* pBase = ((u8*)(pSrc));
        // u16 totalOffset =4 /*api_msg_header*/ + 4 /*num of tlv*/ +  g_tlvOffset /* tlv offset */+ 4 /* sub header*/;
        pBase += (4 + 4 + g_tlvOffset + 4);
        checkMemConsistency(pBase, checkPointNo);
    }
}

/* fill TLV into buf, TLV T:1byte,Reserve:1byte,L:2byte */
int add_tlvs(u8* buf, int* totallen)
{
    int i, tlv_len;
    node_sys_param_t* param;
    int nb_of_tlvs = 0;
    unsigned int ulTlvType = 0;
    *totallen = 0;
    u8* start = buf;

    if (tlv_cfg_record.tlvNum > TLV_CFG_MAX_NUM)
    {
        plLog(ERR,"[Err]TLV Num:%d", tlv_cfg_record.tlvNum);
        return nb_of_tlvs;
    }
    //plLog(TRC, "TLV Num:%d", tlv_cfg_record.usTlvNum);
    for (i = 0; i < tlv_cfg_record.tlvNum; i++)
    {
        ulTlvType = tlv_cfg_record.tlvType[i];
        if (ENUM_TLV_LAST < ulTlvType)
        {
            //plLog(ERR,"[Err] Tlv Type:%d", ulTlvType);
            return nb_of_tlvs;
        }
        param = &node_config_tlv[ulTlvType];
        if(param->tag == ENUM_TLV_PCCH_TX_CONFIG){
            g_tlvDbg = TRUE;
            g_tlvOffset = buf - start; // tlv offset include message sub-header.
        }
        /* sub header filling  */
        /*
            Fill the l1c<->dsp message interface
            Format : 
                unsigned char msg_type_id;
                unsigned char reserved;
                unsigned short length;//include sub_msg_header_t, not include api_msg_header_t
         */
        buf[0] = param->tag; /*Add tag*/
        // plLog(TRC,"add tlv:%d", param->tag);
        buf[1] = 0;   /*zero reserved*/
        buf[2] = (u8)((param->length     ) & 0xFF); /*Add length, lower byte*/
        buf[3] = (u8)((param->length >> 8) & 0xFF); /*Add length, higher byte*/
        buf += 4;  /*move pointer to data*/
        /*  sub message content filling  */
        tlv_len = param->length;
        pl_memcpy(buf, param->data, tlv_len);
        buf += tlv_len;
        nb_of_tlvs++;
        *totallen += (tlv_len + 4);
        param->flag = 0; /*un-set flag*/
    }
    tlv_cfg_record.tlvNum = 0;
    return nb_of_tlvs;
};

//THIS FUNCTION CREATE API WITH DSP
int l1api_request_create(enum l1api_msg_type type, BUF_UNIT_S* buf_unit, int user_data_len)
{
    u8* nb_of_tlv;
    int payload_len = 0;
    u8* data_buf = (u8*)buf_unit->pBufData;
    api_msg_header_t* msg_header = (api_msg_header_t*)data_buf;
    switch (type)
    {
        case ENUM_L1API_START_RQUEST:
            plLog(INF, "CREATE ENUM_L1API_START_RQUEST");
            msg_header->msg_type_id = ENUM_L1API_START_RQUEST;

            l1c_request_msg_start_t *pstReqMsgStart = (l1c_request_msg_start_t*)(data_buf + 4);
            
            //nvm_node_basic_conf_t* pstNvNodeCnf = nw_getNvmNodeBasicConf();
            pstReqMsgStart->bandwidth = l1c.bw_index;//pstNvNodeCnf->nodeConfigInfo.bw;
            pstReqMsgStart->logChannelType = nv_getDspLogChannel();
            
            msg_header->length = sizeof(l1c_request_msg_start_t) + 4;
            buf_unit->ulLength = msg_header->length + 4;
            break;
        case ENUM_L1API_CONFIG_REQUEST:
            msg_header->msg_type_id = ENUM_L1API_CONFIG_REQUEST;
            data_buf += 4; //skip msg_header, move pointer to data
            nb_of_tlv = data_buf;
            *((u32*)nb_of_tlv) = 0;  /*set nb_of_tlv and 3byte reserved to 0*/
            data_buf += 4;// move pointer to TLVs
            *nb_of_tlv = add_tlvs(data_buf, &payload_len);
            msg_header->length = payload_len + 4;
            buf_unit->ulLength = msg_header->length + 4;
            break;
        case ENUM_L1API_STOP_REQUEST:
            msg_header->msg_type_id = ENUM_L1API_STOP_REQUEST;
            msg_header->length = 0;
            break;

        case ENUM_L1API_CALI_CMD_RQUEST:
        {
            plLog(INF, "CREATE ENUM_L1API_CALI_CMD_RQUEST");
            msg_header->msg_type_id = ENUM_L1API_CALI_CMD_RQUEST;            
            msg_header->length = user_data_len + 4;
            buf_unit->ulLength = msg_header->length + 4;
        }break;           
            
        default:
            break;
    }
    return 0;
}

