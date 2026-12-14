#include "l1_interface.h"
#define ADR_HL_REQ_BUFFER_SIZE      (512)//arm:#define DSP_TX_DMA_BUFF_SIZE 512    (1536) /*Unit:Byte,1.5k,L1C->DSP,request buffer size*/
#define ADR_HL_IND_BUFFER_SIZE      (1024)//arm:#define DSP_RX_DMA_BUFF_SIZE 512    (1024) /*Unit:Byte,1k,DSP->L1C,Indication buffer size*/

#define HL_REQUEST_PING_OFFSET (0x04)
#define HL_REQUEST_PONG_OFFSET (HL_REQUEST_PING_OFFSET+4/*length*/+ADR_HL_REQ_BUFFER_SIZE)

#define ADDR_BUNDLE_SIZE 1 //0:ZSP(mean 2byte)£¬1: ARM(mean 1byte)
#define SUBF_NUM_PER_RF (10)      // subfarme number in one radio frame

u8 tmpTlvBuffer[1024] = { 0 };


typedef enum
{
    DATA_RX_WITH_PBCH = 0,  //Network config subframe with PBCH
    DATA_RX_CONTRL_SF = 1,  //Control subframe
    DATA_RX_SF = 2,         //Data subframe
    DATA_RX_SF0_MSG3 = 3,    //SF0 msg3
    DATA_RX_INVALID = 0xFF
}Data_RX_Type;

#if 0
void L1C_Dummy_CaseRx20002(u32 subframeNum)
{
    static uint16 cstrigger = 0;
    int32 subframeNum =sfn*10 + subfn;
    //    int16 L1CsubframeIdx =
    Uint16 u16ReqAddrOffset = (subframeNum % 2 == 0) ? HL_REQUEST_PING_OFFSET : HL_REQUEST_PONG_OFFSET;

    Uint8 *pu8CurrPosition = TX_NULL;
    l1c_generic_msg_header_t *pst_gener_header;
    l1c_request_tlv_header_t *pst_req_ptr;
    node_tlv_msg_header_t *pst_tlv_ptr;
    subframe_type_config_tlv_t *pst_STC_ptr;
    channel_control_tlv_t *pst_CC_ptr;
    node_specific_config_tlv_t *pst_NS_ptr;
    data_rx_config_tlv_t *pst_DRC_ptr;
    node_search_control_tlv_t *pst_CS_ptr;

    pu8CurrPosition = (Uint8 *)((AddrSize)ADR_HL_REQUEST_HEADER);
    pu8CurrPosition += 2;
    *((Uint16 *)pu8CurrPosition) = u16ReqAddrOffset;
    pu8CurrPosition += 2;//?
    pu8CurrPosition = (Uint8 *)((AddrSize)ADR_HL_REQUEST_HEADER + (u16ReqAddrOffset >> (1 - ADDR_BUNDLE_SIZE)));
    pu8CurrPosition += 2;
    *((Uint16 *)pu8CurrPosition) = 1; // means not empty req
    pu8CurrPosition += 2;
    pst_gener_header = (l1c_generic_msg_header_t *)pu8CurrPosition;
    pst_gener_header->msgtype = ENUM_L1API_CONFIG_REQUEST;
    pu8CurrPosition += sizeof(l1c_generic_msg_header_t);

    switch (subframeNum)
    {
    case 317:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 3;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 0;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
        pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
        pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
        pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
        pu8CurrPosition += sizeof(channel_control_tlv_t);
        // 2
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
        pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
        pst_NS_ptr->ante_bitmap = 0x3;
        pst_NS_ptr->node_category = 4;
        pst_NS_ptr->nodeid = 31;
        pst_NS_ptr->tx_bw = 2;
        pu8CurrPosition += sizeof(node_specific_config_tlv_t);

        break;
    case 318:
    if(cstrigger == 0)
    {
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 1;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithAGC;//ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_NODE_SEARCH_CONTROL;
        pst_tlv_ptr->length = sizeof(node_search_control_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_CS_ptr = (node_search_control_tlv_t *)pu8CurrPosition;
        pst_CS_ptr->cs_flag = 1;
        pst_CS_ptr->cs_type = CS_INIT_SEARCH;
        pst_CS_ptr->carr_freq = gu32CarrierFrequencyKhz;
        pu8CurrPosition += sizeof(node_search_control_tlv_t);
        cstrigger = 1;
    }
    else
    {
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 1;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithAGC;//ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
        pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
        pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
        pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
        pu8CurrPosition += sizeof(channel_control_tlv_t);
        // 2
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
        pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
        pst_NS_ptr->ante_bitmap = 0x3;
        pst_NS_ptr->node_category = 4;
        pst_NS_ptr->nodeid = 31;
        pst_NS_ptr->tx_bw = 2;
        pu8CurrPosition += sizeof(node_specific_config_tlv_t);

        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 0;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
    }

        break;
    case 319:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 2;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 2
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 1;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithAGC;//ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);

        gu16DebugFlag = 1;

        break;
    case 0:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 3;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 2;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);

        break;

    case 1:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 4;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 3;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);
        break;

    case 2:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 5;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 4;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);
        break;
    case 3:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 6;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 5;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);
        break;
    case 4:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 7;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 6;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);
        break;
    case 5:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 8;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 7;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);

        break;
    case 6:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 9;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = D;
        pst_STC_ptr->subframe_structure_type = OneGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 8;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 0;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);
        break;

    case 7:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 4;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 0;
        pst_STC_ptr->target_sfn = 1;
        pst_STC_ptr->subframe_tr_type = N;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->target_subf = 9;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        pst_DRC_ptr->subframe_structure_type = OneGPWithOutAGC;
        pst_DRC_ptr->tx_node_id = 0;
        pst_DRC_ptr->pa = 0;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        // 1
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
                pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
                pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
                pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
                pu8CurrPosition += sizeof(channel_control_tlv_t);
                // 2
                pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
                pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
                pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
                pu8CurrPosition += sizeof(node_tlv_msg_header_t);
                pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
                pst_NS_ptr->ante_bitmap = 0x3;
                pst_NS_ptr->node_category = 4;
                pst_NS_ptr->nodeid = 31;
                pst_NS_ptr->tx_bw = 2;
                pu8CurrPosition += sizeof(node_specific_config_tlv_t);
        break;
    default:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 1;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = (subframeNum + SUBF_NUM_PER_RF + 3) % SUBF_NUM_PER_RF;
        pst_STC_ptr->target_sfn = (pst_STC_ptr->target_subf < subframeNum)? (sfn+1):sfn;
        pst_STC_ptr->subframe_tr_type = N;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        break;
    }

}
#endif

typedef struct
{
    unsigned char msgtype; /*ID of message type*/
    unsigned char reserved;
    unsigned short length; /*l1c msg length*/
} l1c_generic_msg_header_t;

typedef struct
{
    unsigned char msgtype; /*ID of message type*/
    unsigned char reserved0;
    unsigned short length; /*l1c msg length*/

    unsigned char tlv_num; /*Number of TLVs*/
    unsigned char reserved[3];
} l1c_cfg_msg_header_t;

typedef struct
{
    unsigned char tlv_num; /*Number of TLVs*/
    unsigned char reserved[3];
} l1c_request_tlv_header_t;

typedef struct
{
    unsigned char tag; /*TLV tag*/
    unsigned char reserved;
    unsigned short length; /*TLV length*/
} node_tlv_msg_header_t;

// shoule be sended to phy in subframe(n-3)
typedef struct
{
    unsigned char subframe_structure_type; /*
     0:OneGPWithAGC
     1:OneGPWithOutAGC
     2:TwoGPWithAGC
     3:TwoGPWithOutAGC
     4:SixGPWithAGC
     5:SixGPWithOutAGC
     6:ZeroGPWithAGC
     7:ZeroGPWithOutAGC*/
    unsigned char subframe_tr_type;        // tx subframe of rx subframe : 0=N(do nothing); 1=D(rx); 2=U(tx);
    unsigned char target_sfn;              // 0...31
    unsigned char target_subf;             // 0...9
} subframe_type_config_tlv_t;

/*
void L1C_Dummy_CaseRx1001(u16 subframeNum)
{
    u16 u16ReqAddrOffset = ((subframeNum & 0x1) == 0) ? HL_REQUEST_PING_OFFSET : HL_REQUEST_PONG_OFFSET;
    u8 *pu8CurrPosition = TX_NULL;
    l1c_generic_msg_header_t *pst_gener_header;
    l1c_request_tlv_header_t *pst_req_ptr;
    node_tlv_msg_header_t *pst_tlv_ptr;
    subframe_type_config_tlv_t *pst_STC_ptr;
    channel_control_tlv_t *pst_CC_ptr;
    node_specific_config_tlv_t *pst_NS_ptr;
    data_rx_config_tlv_t *pst_DRC_ptr;

    pu8CurrPosition = tmpTlvBuffer;
    pu8CurrPosition += 2;
    *((u16 *)pu8CurrPosition) = u16ReqAddrOffset;
    pu8CurrPosition = (u8 *)(tmpTlvBuffer + (u16ReqAddrOffset >> (1 - ADDR_BUNDLE_SIZE)));
    pu8CurrPosition += 2;
    *((u16 *)pu8CurrPosition) = 1; // means not empty req
    pu8CurrPosition += 2;
    pst_gener_header = (l1c_generic_msg_header_t *)pu8CurrPosition;
    pst_gener_header->msgtype = ENUM_L1API_CONFIG_REQUEST;
    pu8CurrPosition += sizeof(l1c_generic_msg_header_t);

#if 1
    switch (subframeNum)
    {
    case 317:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 3;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 0;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_CHANNEL_CONTROL;
        pst_tlv_ptr->length = sizeof(channel_control_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_CC_ptr = (channel_control_tlv_t *)pu8CurrPosition;
        pst_CC_ptr->mode_control = DSP_STATE_DL_UL_SYNC;
        pst_CC_ptr->detach_cause = DETACH_CAUSE_NO_REASON;
        pu8CurrPosition += sizeof(channel_control_tlv_t);
        // 2
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_NODE_SPECIFIC_CONFIG;
        pst_tlv_ptr->length = sizeof(node_specific_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_NS_ptr = (node_specific_config_tlv_t *)pu8CurrPosition;
        pst_NS_ptr->ante_bitmap = 0x3;
        pst_NS_ptr->node_category = 4;
        pst_NS_ptr->nodeid = 31;
        pst_NS_ptr->tx_bw = 2;
        pu8CurrPosition += sizeof(node_specific_config_tlv_t);

        //

        break;
    case 318:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 1;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 0;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 2;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;
    case 319:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 2;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 1;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        break;
    case 0:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 3;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 2;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);

        break;

    case 1:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 4;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 3;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;

    case 2:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 5;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 4;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;
    case 3:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 6;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 5;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;
    case 4:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 7;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 6;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;
    case 5:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 8;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 7;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;
    case 6:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 9;
        pst_STC_ptr->target_sfn = 0;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 8;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;

    case 7:
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 2;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = 0;
        pst_STC_ptr->target_sfn = 1;
        pst_STC_ptr->subframe_tr_type = DL;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);
        // 1
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_DATA_RX_CONFIG;
        pst_tlv_ptr->length = sizeof(data_rx_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_DRC_ptr = (data_rx_config_tlv_t *)pu8CurrPosition;
        pst_DRC_ptr->target_fn = 0;
        pst_DRC_ptr->target_sfn = 9;
        pst_DRC_ptr->subframe_data_type = DATA_RX_SF;
        //pst_DRC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pst_DRC_ptr->source_node_id = 0;
        pst_DRC_ptr->rx_window_ta = 3;//todo: zk
        pst_DRC_ptr->pa = 4;
        pst_DRC_ptr->pb = 0;
        pu8CurrPosition += sizeof(data_rx_config_tlv_t);
        break;
    default:
#if 0
        pu8CurrPosition = (Uint8 *)((AddrSize)ADR_HL_REQUEST_HEADER);
        pu8CurrPosition += 2;
        *((Uint16 *)pu8CurrPosition) = u16ReqAddrOffset;
        pu8CurrPosition += 2;
        pu8CurrPosition = (Uint8 *)((AddrSize)ADR_HL_REQUEST_HEADER + (u16ReqAddrOffset >> (1 - ADDR_BUNDLE_SIZE)));
        pu8CurrPosition += 2;
        *((Uint16 *)pu8CurrPosition) = 0; // means empty req
        pu8CurrPosition += 2;
#else
        pst_req_ptr = (l1c_request_tlv_header_t *)pu8CurrPosition;
        pst_req_ptr->tlv_num = 1;
        pu8CurrPosition += sizeof(l1c_request_tlv_header_t);
        // 0
        pst_tlv_ptr = (node_tlv_msg_header_t *)pu8CurrPosition;
        pst_tlv_ptr->tag = ENUM_TLV_SUBFRAME_STRUCTURE;
        pst_tlv_ptr->length = sizeof(subframe_type_config_tlv_t);
        pu8CurrPosition += sizeof(node_tlv_msg_header_t);
        pst_STC_ptr = (subframe_type_config_tlv_t *)pu8CurrPosition;
        pst_STC_ptr->target_subf = (subframeNum + SUBF_NUM_PER_RF + 3) % SUBF_NUM_PER_RF;
        pst_STC_ptr->target_sfn = (pst_STC_ptr->target_subf < subframeNum)? (subframeNum % SUBF_NUM_PER_RF +1): (subframeNum % SUBF_NUM_PER_RF);
        pst_STC_ptr->subframe_tr_type = N;
        pst_STC_ptr->subframe_structure_type = ZeroGPWithOutAGC;
        pu8CurrPosition += sizeof(subframe_type_config_tlv_t);

#endif
        break;
    }

#endif
}


void writeTlvBin()
{
    int sfn  = 0;
    int tlvlength[320] = {0};
    u8 *pStartPosition= TX_NULL;

    FILE* binFile = fopen("caseRx1001.bin", "ab+");
    if (NULL == binFile)
    {
        printf("File open fail!\n");
        return;
    }

    for(int sfn = 0; sfn<320; sfn++)
    {
        L1C_Dummy_CaseRx1001(sfn);//fill tmpTlvBuffer 
        if(1024 == fwrite(tmpTlvBuffer, sizeof(u8), 1024, binFile))
        {
            printf("write sfn %u !\n", sfn);
        }
        else
        {
            printf("File write err!\n");
        }
    }
    
    fclose(binFile);
}


*/
