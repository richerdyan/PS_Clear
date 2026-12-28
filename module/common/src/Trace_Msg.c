#include "Trace_Msg.h"
#include "pl_log.h"
#include "ps_sw_config.h"
#include "l1c_common.h"
#include    "app_task.h"

#undef THIS_MODULE
#define THIS_MODULE  MODULE_TRACE

//#ifdef PS_TEST 


char Msg_mapping[MODULE_MSG_INVALID+1][200]={0};
char Task_mapping[MAX_TASK_ID+1][200]={0};

int layerMsgFilterByPass(u16 msgID)
{

    //printf("msgFilter msgid:0x%x\r\n",msgID);
    if(msgID == L1C_TXMAC_TTI_IND
       ||msgID == L1C_TXMACDATA_SDU_LONG_HDL_IND
       ||msgID == L1C_TXMACDATA_SDU_SHORT_HDL_IND
       ||msgID == NW_L1C_TA_ADJUST_IND
       ||msgID == MAC_PERIODIC_TIMER_ID
       ||msgID == L1C_NW_MEASUREMENT_REPORT
       ||msgID == L1C_RX_SF_RX_IND
       ||msgID == L1C_TX_SF_TX_IND)
    {
        return TRUE;
    }
       
    return (nv_getLayerMsgLogSwitch() == 1)?(FALSE):(TRUE);

}
/*******************************************************************************/
/*  FUNCTION          Trace_TIMER_EXPIRY_MSG                     */
/*  DESCRIPTION       To output TIMER_EXPIRY_MSG message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_TIMER_EXPIRY_MSG(u32* msgBodyPtr)
{
    TIMER_MSG_S* Peer_msg = (TIMER_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================TIMER_EXPIRY_MSG Msg start===========================");
    plLog(DBG,"pid =0x%x", Peer_msg->pid);//Output structure TIMER_MSG_S's parameter pid
    plLog(DBG,"sid =0x%x", Peer_msg->sid);//Output structure TIMER_MSG_S's parameter sid
    plLog(DBG,"timerId =0x%x", Peer_msg->timerId);//Output structure TIMER_MSG_S's parameter timerId
    plLog(DBG,"cyc =0x%x", Peer_msg->cyc);//Output structure TIMER_MSG_S's parameter cyc
    plLog(DBG,"dwPara =0x%x", Peer_msg->dwPara);//Output structure TIMER_MSG_S's parameter dwPara
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------TIMER_EXPIRY_MSG Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_SUBFRAME_TIMING_HEARTBEAT                     */
/*  DESCRIPTION       To output SUBFRAME_TIMING_HEARTBEAT message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_SUBFRAME_TIMING_HEARTBEAT(u32* msgBodyPtr)
{
    plLog(DBG,"========================SUBFRAME_TIMING_HEARTBEAT Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------SUBFRAME_TIMING_HEARTBEAT Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_APP_L1C_START_REQUEST                     */
/*  DESCRIPTION       To output APP_L1C_START_REQUEST message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_L1C_START_REQUEST(u32* msgBodyPtr)
{
    plLog(DBG,"========================APP_L1C_START_REQUEST Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_L1C_START_REQUEST Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_APP_TX_NEW_DATA_TX_REQUEST                     */
/*  DESCRIPTION       To output APP_TX_NEW_DATA_TX_REQUEST message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_TX_NEW_DATA_TX_REQUEST(u32* msgBodyPtr)
{
    APP_TX_NEW_DATA_TX_REQUEST_MSG_S* Peer_msg = (APP_TX_NEW_DATA_TX_REQUEST_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================APP_TX_NEW_DATA_TX_REQUEST Msg start===========================");
    plLog(DBG,"targetNodeId =0x%x", Peer_msg->targetNodeId);//Output structure APP_TX_NEW_DATA_TX_REQUEST_MSG_S's parameter targetNodeId
    plLog(DBG,"sduType =0x%x", Peer_msg->sduType);//Output structure APP_TX_NEW_DATA_TX_REQUEST_MSG_S's parameter sduType
    plLog(DBG,"SDU_SN =0x%x", Peer_msg->SDU_SN);//Output structure APP_TX_NEW_DATA_TX_REQUEST_MSG_S's parameter SDU_SN
    plLog(DBG,"length =0x%x", Peer_msg->length);//Output structure APP_TX_NEW_DATA_TX_REQUEST_MSG_S's parameter length
    plLog(DBG,"priority =0x%x", Peer_msg->priority);//Output structure APP_TX_NEW_DATA_TX_REQUEST_MSG_S's parameter reserve
    plLog(DBG,"pSDU =0x%x", Peer_msg->pSDU);//Output structure APP_TX_NEW_DATA_TX_REQUEST_MSG_S's parameter pSDU
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_TX_NEW_DATA_TX_REQUEST Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_APP_L1C_PS_DEFAULT_CONFIG                     */
/*  DESCRIPTION       To output APP_L1C_PS_DEFAULT_CONFIG message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_L1C_PS_DEFAULT_CONFIG(u32* msgBodyPtr)
{
    APP_L1C_PS_DEFAULT_CONFIG_MSG_S* Peer_msg = (APP_L1C_PS_DEFAULT_CONFIG_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================APP_L1C_PS_DEFAULT_CONFIG Msg start===========================");
    plLog(DBG,"bw_index =0x%x", Peer_msg->bw_index);//Output structure APP_L1C_PS_DEFAULT_CONFIG_MSG_S's parameter bw_index
    plLog(DBG,"node_id =0x%x", Peer_msg->node_id);//Output structure APP_L1C_PS_DEFAULT_CONFIG_MSG_S's parameter node_id
    plLog(DBG,"rx_ante_bitmap =0x%x", Peer_msg->rx_ante_bitmap);//Output structure APP_L1C_PS_DEFAULT_CONFIG_MSG_S's parameter rx_ante_bitmap
    plLog(DBG,"tx_ante_bitmap =0x%x", Peer_msg->tx_ante_bitmap);//Output structure APP_L1C_PS_DEFAULT_CONFIG_MSG_S's parameter tx_ante_bitmap
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_L1C_PS_DEFAULT_CONFIG Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_APP_TX_DATA_SDU_SEND_REQ                     */
/*  DESCRIPTION       To output APP_TX_DATA_SDU_SEND_REQ message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_TX_DATA_SDU_SEND_REQ(u32* msgBodyPtr)
{
    plLog(DBG,"========================APP_TX_DATA_SDU_SEND_REQ Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_TX_DATA_SDU_SEND_REQ Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_APP_NW_NODE_PARAM_CONFIG                     */
/*  DESCRIPTION       To output APP_NW_NODE_PARAM_CONFIG message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_NW_NODE_PARAM_CONFIG(u32* msgBodyPtr)
{
    APP_NW_NODE_PARAM_CONFIG_MSG_S* Peer_msg = (APP_NW_NODE_PARAM_CONFIG_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================APP_NW_NODE_PARAM_CONFIG Msg start===========================");
    plLog(DBG,"nodeIdBit =0x%x", Peer_msg->nodeIdBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter nodeIdBit
    plLog(DBG,"nwTypeBit =0x%x", Peer_msg->nwTypeBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter nwTypeBit
    plLog(DBG,"nwIdBit =0x%x", Peer_msg->nwIdBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter nwIdBit
    plLog(DBG,"freqBandBit =0x%x", Peer_msg->freqBandBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter freqBandBit
    plLog(DBG,"bandwidthBit =0x%x", Peer_msg->bandwidthBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter bandwidthBit
    plLog(DBG,"txPowerBit =0x%x", Peer_msg->txPowerBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter txPowerBit
    plLog(DBG,"gapTypeBit =0x%x", Peer_msg->gapTypeBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter gapTypeBit
    plLog(DBG,"taSyncPerdBit =0x%x", Peer_msg->taSyncPerdBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter taSyncPerdBit
    plLog(DBG,"categoryBit =0x%x", Peer_msg->categoryBit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter categoryBit
    plLog(DBG,"tx_ante_bit =0x%x", Peer_msg->tx_ante_bit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter tx_ante_bit
    plLog(DBG,"rx_ante_bit =0x%x", Peer_msg->rx_ante_bit);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter rx_ante_bit
    plLog(DBG,"reserved =0x%x", Peer_msg->reserved);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter reserved
    plLog(DBG,"freqBand =0x%x", Peer_msg->freqBand);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter freqBand
    plLog(DBG,"txPower =0x%x", Peer_msg->txPower);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter txPower
    plLog(DBG,"taSyncPerd =0x%x", Peer_msg->taSyncPerd);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter taSyncPerd
    //plLog(DBG,"reserved1 =0x%x", Peer_msg->reserved1);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter reserved1
    plLog(DBG,"nodeId =0x%x", Peer_msg->nodeId);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter nodeId
    plLog(DBG,"nwType =0x%x", Peer_msg->nwType);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter nwType
    plLog(DBG,"nwId =0x%x", Peer_msg->nwId);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter nwId
    plLog(DBG,"bw =0x%x", Peer_msg->bw);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter bw
    plLog(DBG,"gapType =0x%x", Peer_msg->gapType);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter gapType
    plLog(DBG,"category =0x%x", Peer_msg->category);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter category
    plLog(DBG,"tx_ante_bitmap =0x%x", Peer_msg->tx_ante_bitmap);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter tx_ante_bitmap
    plLog(DBG,"rx_ante_bitmap =0x%x", Peer_msg->rx_ante_bitmap);//Output structure APP_NW_NODE_PARAM_CONFIG_MSG_S's parameter rx_ante_bitmap
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_NW_NODE_PARAM_CONFIG Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_APP_TX_UM_DATA_AUTOGEN_TIMER                     */
/*  DESCRIPTION       To output APP_TX_UM_DATA_AUTOGEN_TIMER message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_TX_UM_DATA_AUTOGEN_TIMER(u32* msgBodyPtr)
{
    plLog(DBG,"========================APP_TX_UM_DATA_AUTOGEN_TIMER Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_TX_UM_DATA_AUTOGEN_TIMER Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_APP_TX_AM_DATA_AUTOGEN_TIMER                     */
/*  DESCRIPTION       To output APP_TX_AM_DATA_AUTOGEN_TIMER message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_TX_AM_DATA_AUTOGEN_TIMER(u32* msgBodyPtr)
{
    plLog(DBG,"========================APP_TX_AM_DATA_AUTOGEN_TIMER Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_TX_AM_DATA_AUTOGEN_TIMER Msg complete----------------------");
}

/*******************************************************************************/
/*  FUNCTION          Trace_APP_TX_AM_DATA_AUTOGEN_TIMER                     */
/*  DESCRIPTION       To output APP_TX_WHITE_BOX_RESET_MAC message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_TX_WHITE_BOX_RESET_MAC(u32* msgBodyPtr)
{
    plLog(DBG,"========================APP_TX_WHITE_BOX_RESET_MAC Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_TX_WHITE_BOX_RESET_MAC Msg complete----------------------");
}

/*******************************************************************************/
/*  FUNCTION          Trace_APP_TXMACDATA_WHITE_BOX_RESET_MAC                     */
/*  DESCRIPTION       To output APP_TXMACDATA_WHITE_BOX_RESET_MAC message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_APP_TXMACDATA_WHITE_BOX_RESET_MAC(u32* msgBodyPtr)
{
    plLog(DBG,"========================APP_TXMACDATA_WHITE_BOX_RESET_MAC Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------APP_TXMACDATA_WHITE_BOX_RESET_MAC Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_L1C_NODE_SEARCH_START                     */
/*  DESCRIPTION       To output NW_L1C_NODE_SEARCH_START message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_L1C_NODE_SEARCH_START(u32* msgBodyPtr)
{
    NW_L1C_NODE_SEARCH_START_MSG_S* Peer_msg = (NW_L1C_NODE_SEARCH_START_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================NW_L1C_NODE_SEARCH_START Msg start===========================");
    plLog(DBG,"nodeSearchType =0x%x", Peer_msg->nodeSearchType);//Output structure NW_L1C_NODE_SEARCH_START_MSG_S's parameter nodeSearchType
    plLog(DBG,"networkId =0x%x", Peer_msg->networkId);//Output structure NW_L1C_NODE_SEARCH_START_MSG_S's parameter networkId
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure NW_L1C_NODE_SEARCH_START_MSG_S's parameter reserve[0]
#ifndef ANTI_INTERFERE
    plLog(DBG,"frequency =0x%x", Peer_msg->frequency);//Output structure NW_L1C_NODE_SEARCH_START_MSG_S's parameter frequency
#endif
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_L1C_NODE_SEARCH_START Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_L1C_JOIN_IN_NW_SUCC                     */
/*  DESCRIPTION       To output NW_L1C_JOIN_IN_NW_SUCC message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_L1C_JOIN_IN_NW_SUCC(u32* msgBodyPtr)
{
    NW_L1C_JOIN_IN_NW_SUCC_MSG_S* Peer_msg = (NW_L1C_JOIN_IN_NW_SUCC_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================NW_L1C_JOIN_IN_NW_SUCC Msg start===========================");
    plLog(DBG,"nodeid =0x%x", Peer_msg->nodeid);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter nodeid
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter reserve
    plLog(DBG,"acc_node_addr[0] =0x%x", Peer_msg->acc_node_addr[0]);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter acc_node_addr[0]
    plLog(DBG,"acc_node_addr[1] =0x%x", Peer_msg->acc_node_addr[1]);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter acc_node_addr[1]
    plLog(DBG,"acc_node_addr[2] =0x%x", Peer_msg->acc_node_addr[2]);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter acc_node_addr[2]
    plLog(DBG,"acc_node_addr[3] =0x%x", Peer_msg->acc_node_addr[3]);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter acc_node_addr[3]
    plLog(DBG,"acc_node_addr[4] =0x%x", Peer_msg->acc_node_addr[4]);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter acc_node_addr[4]
    plLog(DBG,"acc_node_addr[5] =0x%x", Peer_msg->acc_node_addr[5]);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter acc_node_addr[5]
    plLog(DBG,"ta =0x%x", Peer_msg->ta);//Output structure NW_L1C_JOIN_IN_NW_SUCC_MSG_S's parameter ta
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_L1C_JOIN_IN_NW_SUCC Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_L1C_TA_ADJUST_IND                     */
/*  DESCRIPTION       To output NW_L1C_TA_ADJUST_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_L1C_TA_ADJUST_IND(u32* msgBodyPtr)
{
    NW_L1C_TA_ADJUST_IND_MSG_S* Peer_msg = (NW_L1C_TA_ADJUST_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================NW_L1C_TA_ADJUST_IND Msg start===========================");
    plLog(DBG,"timeAdjust =0x%x", Peer_msg->timeAdjust);//Output structure NW_L1C_TA_ADJUST_IND_MSG_S's parameter timeAdjust
    plLog(DBG,"targetFrame =0x%x", Peer_msg->targetFrame);//Output structure NW_L1C_TA_ADJUST_IND_MSG_S's parameter targetFrame
    plLog(DBG,"targetSubframe =0x%x", Peer_msg->targetSubframe);//Output structure NW_L1C_TA_ADJUST_IND_MSG_S's parameter targetSubframe
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_L1C_TA_ADJUST_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_L1C_START_BEACON_TX_IND                     */
/*  DESCRIPTION       To output NW_L1C_START_BEACON_TX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_L1C_START_BEACON_TX_IND(u32* msgBodyPtr)
{
    NW_L1C_START_BEACON_TX_MSG_S* Peer_msg = (NW_L1C_START_BEACON_TX_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================NW_L1C_START_BEACON_TX_IND Msg start===========================");
    plLog(DBG,"nodeid =0x%x", Peer_msg->nodeid);//Output structure NW_L1C_START_BEACON_TX_MSG_S's parameter nodeid
    plLog(DBG,"frame =0x%x", Peer_msg->frame);//Output structure NW_L1C_START_BEACON_TX_MSG_S's parameter frame
    plLog(DBG,"mcs =0x%x", Peer_msg->mcs);//Output structure NW_L1C_START_BEACON_TX_MSG_S's parameter mcs
    plLog(DBG,"txpower =0x%x", Peer_msg->txpower);//Output structure NW_L1C_START_BEACON_TX_MSG_S's parameter txpower
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_L1C_START_BEACON_TX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_L1C_SUPERFRAME_NO_UPDATA_REQ                     */
/*  DESCRIPTION       To output NW_L1C_SUPERFRAME_NO_UPDATA_REQ message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_L1C_SUPERFRAME_NO_UPDATA_REQ(u32* msgBodyPtr)
{
    NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S* Peer_msg = (NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================NW_L1C_SUPERFRAME_NO_UPDATA_REQ Msg start===========================");
    plLog(DBG,"oldSupframe =0x%x", Peer_msg->oldSupframe);//Output structure NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S's parameter oldSupframe
    plLog(DBG,"newSupframe =0x%x", Peer_msg->newSupframe);//Output structure NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S's parameter newSupframe
    plLog(DBG,"reason =0x%x", Peer_msg->reason);//Output structure NW_L1C_SUPERFRAME_NO_UPDATA_REQ_S's parameter reason
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_L1C_SUPERFRAME_NO_UPDATA_REQ Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_APP_NODE_PARAM_CONFIG_RESULT                     */
/*  DESCRIPTION       To output NW_APP_NODE_PARAM_CONFIG_RESULT message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_APP_NODE_PARAM_CONFIG_RESULT(u32* msgBodyPtr)
{
    NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S* Peer_msg = (NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================NW_APP_NODE_PARAM_CONFIG_RESULT Msg start===========================");
    plLog(DBG,"status =0x%x", Peer_msg->status);//Output structure NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S's parameter status
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_APP_NODE_PARAM_CONFIG_RESULT Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_APP_JOIN_IN_NW_SUCC                     */
/*  DESCRIPTION       To output NW_APP_JOIN_IN_NW_SUCC message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_APP_JOIN_IN_NW_SUCC(u32* msgBodyPtr)
{
    NW_APP_JOIN_IN_NW_SUCC_MSG_S* Peer_msg = (NW_APP_JOIN_IN_NW_SUCC_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================NW_APP_JOIN_IN_NW_SUCC Msg start===========================");
    plLog(DBG,"nodeID =0x%x", Peer_msg->nodeID);//Output structure NW_APP_JOIN_IN_NW_SUCC_MSG_S's parameter nodeID
    plLog(DBG,"result =0x%x", Peer_msg->result);//Output structure NW_APP_JOIN_IN_NW_SUCC_MSG_S's parameter result
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure NW_APP_JOIN_IN_NW_SUCC_MSG_S's parameter reserve
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_APP_JOIN_IN_NW_SUCC Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_TX_NW_DATA_BYTE_DEMAND_REQ                     */
/*  DESCRIPTION       To output TX_NW_DATA_BYTE_DEMAND_REQ message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_TX_NW_DATA_BYTE_DEMAND_REQ(u32* msgBodyPtr)
{
    TX_NW_DATA_BYTE_DEMAND_MSG_S* Peer_msg = (TX_NW_DATA_BYTE_DEMAND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================TX_NW_DATA_BYTE_DEMAND_REQ Msg start===========================");
    plLog(DBG,"dstNodeNum =0x%x", Peer_msg->dstNodeNum);//Output structure TX_NW_DATA_BYTE_DEMAND_MSG_S's parameter dstNodeNum
    plLog(DBG,"byteReqPtr =0x%x", Peer_msg->byteReqPtr);//Output structure TX_NW_DATA_BYTE_DEMAND_MSG_S's parameter byteReqPtr
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------TX_NW_DATA_BYTE_DEMAND_REQ Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_TX_NW_DATA_BYTE_TX_FINISH                     */
/*  DESCRIPTION       To output TX_NW_DATA_BYTE_TX_FINISH message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_TX_NW_DATA_BYTE_TX_FINISH(u32* msgBodyPtr)
{
    TX_NW_DATA_BYTE_TX_FINISH_MSG_S* Peer_msg = (TX_NW_DATA_BYTE_TX_FINISH_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================TX_NW_DATA_BYTE_TX_FINISH Msg start===========================");
    plLog(DBG,"nodeId =0x%x", Peer_msg->nodeId);//Output structure TX_NW_DATA_BYTE_TX_FINISH_MSG_S's parameter nodeId
    plLog(DBG,"dataType =0x%x", Peer_msg->dataType);//Output structure TX_NW_DATA_BYTE_TX_FINISH_MSG_S's parameter dataType
    plLog(DBG,"rf =0x%x", Peer_msg->rf);//Output structure TX_NW_DATA_BYTE_TX_FINISH_MSG_S's parameter rf
    plLog(DBG,"sf =0x%x", Peer_msg->sf);//Output structure TX_NW_DATA_BYTE_TX_FINISH_MSG_S's parameter sf
    plLog(DBG,"byteNum =0x%x", Peer_msg->byteNum);//Output structure TX_NW_DATA_BYTE_TX_FINISH_MSG_S's parameter byteNum
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------TX_NW_DATA_BYTE_TX_FINISH Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_APP_DSP_STARTED                     */
/*  DESCRIPTION       To output L1C_APP_DSP_STARTED message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_APP_DSP_STARTED(u32* msgBodyPtr)
{
    L1C_APP_DSP_STARTED_IND_MSG_S* Peer_msg = (L1C_APP_DSP_STARTED_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_APP_DSP_STARTED Msg start===========================");
    plLog(DBG,"node_category =0x%x", Peer_msg->node_category);//Output structure L1C_APP_DSP_STARTED_IND_MSG_S's parameter node_category
    plLog(DBG,"reserve[0] =0x%x", Peer_msg->reserve[0]);//Output structure L1C_APP_DSP_STARTED_IND_MSG_S's parameter reserve[0]
    plLog(DBG,"reserve[1] =0x%x", Peer_msg->reserve[1]);//Output structure L1C_APP_DSP_STARTED_IND_MSG_S's parameter reserve[1]
    plLog(DBG,"reserve[2] =0x%x", Peer_msg->reserve[2]);//Output structure L1C_APP_DSP_STARTED_IND_MSG_S's parameter reserve[2]
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_APP_DSP_STARTED Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_APP_ERROR_REPORT                     */
/*  DESCRIPTION       To output L1C_APP_ERROR_REPORT message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_APP_ERROR_REPORT(u32* msgBodyPtr)
{
    L1C_APP_ERROR_REPORT_MSG_S* Peer_msg = (L1C_APP_ERROR_REPORT_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_APP_ERROR_REPORT Msg start===========================");
    plLog(DBG,"errorCode =0x%x", Peer_msg->errorCode);//Output structure L1C_APP_ERROR_REPORT_MSG_S's parameter errorCode
    plLog(DBG,"reserve[0] =0x%x", Peer_msg->reserve[0]);//Output structure L1C_APP_ERROR_REPORT_MSG_S's parameter reserve[0]
    plLog(DBG,"reserve[1] =0x%x", Peer_msg->reserve[1]);//Output structure L1C_APP_ERROR_REPORT_MSG_S's parameter reserve[1]
    plLog(DBG,"reserve[2] =0x%x", Peer_msg->reserve[2]);//Output structure L1C_APP_ERROR_REPORT_MSG_S's parameter reserve[2]
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_APP_ERROR_REPORT Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_NW_NODE_INFO_RECEIVED                     */
/*  DESCRIPTION       To output L1C_NW_NODE_INFO_RECEIVED message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_NW_NODE_INFO_RECEIVED(u32* msgBodyPtr)
{
    L1C_NW_NODE_INFO_MSG_S* Peer_msg = (L1C_NW_NODE_INFO_MSG_S*)msgBodyPtr;//Type conversion pointer


    plLog(DBG,"========================L1C_NW_NODE_INFO_RECEIVED Msg start===========================");
    plLog(DBG,"nodenum =0x%x", Peer_msg->nodenum);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter nodenum
    plLog(DBG,"cs_type =0x%x", Peer_msg->cs_type);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter reserve[0]
#ifndef COEXIST_OPTI_EN
    plLog(DBG,"reserve[0] =0x%x", Peer_msg->reserve[0]);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter reserve[0]
    plLog(DBG,"reserve[1] =0x%x", Peer_msg->reserve[1]);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter reserve[1]
#endif
#ifndef ANTI_INTERFERE
    for(int i = 0; i < MAX_NODE_INFO_NUM; i++)
    {
        plLog(DBG,"node[%d].bandwidth =0x%x", i, Peer_msg->node[0].bandwidth);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter node[0].bandwidth
        plLog(DBG,"node[%d].sfn_nodeid =0x%x", i, Peer_msg->node[0].sfn_nodeid);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter node[0].sfn_nodeid
        plLog(DBG,"node[%d].nodeType =0x%x", i, Peer_msg->node[0].nodeType);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter node[0].nodeType
        plLog(DBG,"node[%d].reserve =0x%x", i, Peer_msg->node[0].reserve);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter node[0].reserve
        plLog(DBG,"node[%d].rssi =0x%x", i, Peer_msg->node[0].rssi);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter node[0].rssi
        plLog(DBG,"node[%d].noise =0x%x", i, Peer_msg->node[0].noise);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter node[0].noise
        plLog(DBG,"node[%d].rxWinStart =0x%x", i, Peer_msg->node[0].rxWinStart);//Output structure L1C_NW_NODE_INFO_MSG_S's parameter node[0].rxWinStart
                
    }
#endif
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_NW_NODE_INFO_RECEIVED Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_RX_SF_RX_IND                     */
/*  DESCRIPTION       To output L1C_RX_SF_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_RX_SF_RX_IND(u32* msgBodyPtr)
{
    L1C_RX_SF_RX_IND_MSG_S* Peer_msg = (L1C_RX_SF_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_RX_SF_RX_IND Msg start===========================");
    plLog(DBG,"frame =0x%x", Peer_msg->frame);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter frame
    plLog(DBG,"subframe =0x%x", Peer_msg->subframe);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter subframe
    plLog(DBG,"tb_num =0x%x", Peer_msg->tb_num);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter tb_num
    plLog(DBG,"harqid =0x%x", Peer_msg->harqid);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter harqid
    plLog(DBG,"lengthTB1 =0x%x", Peer_msg->lengthTB1);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter lengthTB1
    plLog(DBG,"lengthTB2 =0x%x", Peer_msg->lengthTB2);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter lengthTB2
    plLog(DBG,"pPayloadTB1 =0x%x", Peer_msg->pPayloadTB1);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter pPayloadTB1
    plLog(DBG,"pPayloadTB2 =0x%x", Peer_msg->pPayloadTB2);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter pPayloadTB2
    plLog(DBG,"dmac_l1c_buffer_p =0x%x", Peer_msg->dmac_l1c_buffer_p);//Output structure L1C_RX_SF_RX_IND_MSG_S's parameter dmac_l1c_buffer_p
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_RX_SF_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_NW_MEASUREMENT_REPORT                     */
/*  DESCRIPTION       To output L1C_NW_MEASUREMENT_REPORT message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_NW_MEASUREMENT_REPORT(u32* msgBodyPtr)
{
    L1C_NW_MEASUREMENT_REPORT_S* Peer_msg = (L1C_NW_MEASUREMENT_REPORT_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_NW_MEASUREMENT_REPORT Msg start===========================");
    plLog(DBG,"nodeId =0x%x", Peer_msg->itemBitmap);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter nodeId
    plLog(DBG,"rssi =0x%x", Peer_msg->rssi);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter rf
    plLog(DBG,"ri =0x%x", Peer_msg->ri);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter sf
    plLog(DBG,"rsrp =0x%x", Peer_msg->rsrp);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter byteNum
    plLog(DBG,"snr =0x%x", Peer_msg->snr);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter byteNum
    plLog(DBG,"rxWinAdj =0x%x", Peer_msg->rxWinAdj);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter byteNum

    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_NW_MEASUREMENT_REPORT Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_NW_PDUNUM_RETX_FINISH                     */
/*  DESCRIPTION       To output L1C_NW_PDUNUM_RETX_FINISH message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_NW_PDUNUM_RETX_FINISH(u32* msgBodyPtr)
{
    L1C_NW_PDUNUM_RETX_FINISH_MSG_S* Peer_msg = (L1C_NW_PDUNUM_RETX_FINISH_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_NW_PDUNUM_RETX_FINISH Msg start===========================");
    plLog(DBG,"nodeId =0x%x", Peer_msg->nodeId);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter nodeId
    plLog(DBG,"rf =0x%x", Peer_msg->rf);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter rf
    plLog(DBG,"sf =0x%x", Peer_msg->sf);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter sf
    plLog(DBG,"pduNum =0x%x", Peer_msg->pduNum);//Output structure L1C_NW_PDUNUM_RETX_FINISH_MSG_S's parameter byteNum
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_NW_PDUNUM_RETX_FINISH_MSG_S Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_NW_TA_REPORT_IND                     */
/*  DESCRIPTION       To output L1C_NW_TA_REPORT_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_NW_TA_REPORT_IND(u32* msgBodyPtr)
{
    L1C_NW_TA_REPORT_IND_MSG_S* Peer_msg = (L1C_NW_TA_REPORT_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_NW_TA_REPORT_IND Msg start===========================");
    plLog(DBG,"node_id =0x%x", Peer_msg->node_id);//Output structure L1C_NW_TA_REPORT_IND_MSG_S's parameter node_id
    plLog(DBG,"ta =0x%x", Peer_msg->ta);//Output structure L1C_NW_TA_REPORT_IND_MSG_S's parameter ta
    plLog(DBG,"resrved =0x%x", Peer_msg->resrved);//Output structure L1C_NW_TA_REPORT_IND_MSG_S's parameter resrved
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_NW_TA_REPORT_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_TX_SF_TX_IND                     */
/*  DESCRIPTION       To output L1C_TX_SF_TX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_TX_SF_TX_IND(u32* msgBodyPtr)
{
    L1C_TX_SF_TX_IND_MSG_S* Peer_msg = (L1C_TX_SF_TX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_TX_SF_TX_IND Msg start===========================");
    plLog(DBG,"targetFrame =0x%x", Peer_msg->targetFrame);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter targetFrame
    plLog(DBG,"targetSubframe =0x%x", Peer_msg->targetSubframe);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter targetSubframe
    plLog(DBG,"targetNodeId =0x%x", Peer_msg->targetNodeId);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter targetNodeId
    plLog(DBG,"pschDataType =0x%x", Peer_msg->pschDataType);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter pschDataType
    plLog(DBG,"tbBitmap =0x%x", Peer_msg->tbBitmap);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter tbBitmap
    plLog(DBG,"pduBufferid =0x%x", Peer_msg->pduBufferid);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter pduBufferid
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter reserve
    plLog(DBG,"reserve1[0] =0x%x", Peer_msg->reserve1[0]);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter reserve1[0]
    plLog(DBG,"reserve1[1] =0x%x", Peer_msg->reserve1[1]);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter reserve1[1]
    plLog(DBG,"maxTbSize =0x%x", Peer_msg->maxTbSize);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter maxTbSize
    plLog(DBG,"pduBuffer[0] =0x%x", Peer_msg->pduBuffer[0]);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter pduBuffer[0]
    plLog(DBG,"pduBuffer[1] =0x%x", Peer_msg->pduBuffer[1]);//Output structure L1C_TX_SF_TX_IND_MSG_S's parameter pduBuffer[1]
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_TX_SF_TX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_L1C_NW_SYS_POWER_ON                     */
/*  DESCRIPTION       To output L1C_NW_SYS_POWER_ON message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_L1C_NW_SYS_POWER_ON(u32* msgBodyPtr)
{
    L1C_NW_SYS_POWER_ON_MSG_S* Peer_msg = (L1C_NW_SYS_POWER_ON_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================L1C_NW_SYS_POWER_ON Msg start===========================");
    plLog(DBG,"node_category =0x%x", Peer_msg->node_category);//Output structure L1C_NW_SYS_POWER_ON_MSG_S's parameter node_category
    plLog(DBG,"reserve[0] =0x%x", Peer_msg->reserve[0]);//Output structure L1C_NW_SYS_POWER_ON_MSG_S's parameter reserve[0]
    plLog(DBG,"reserve[1] =0x%x", Peer_msg->reserve[1]);//Output structure L1C_NW_SYS_POWER_ON_MSG_S's parameter reserve[1]
    plLog(DBG,"reserve[2] =0x%x", Peer_msg->reserve[2]);//Output structure L1C_NW_SYS_POWER_ON_MSG_S's parameter reserve[2]
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------L1C_NW_SYS_POWER_ON Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_BEACON_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_BEACON_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_BEACON_RX_IND(u32* msgBodyPtr)
{
    RX_NW_BEACON_RX_IND_MSG_S* Peer_msg = (RX_NW_BEACON_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_BEACON_RX_IND Msg start===========================");
    plLog(DBG,"nodeId =0x%x", Peer_msg->nodeId);//Output structure RX_NW_BEACON_RX_IND_MSG_S's parameter nodeId
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure RX_NW_BEACON_RX_IND_MSG_S's parameter reserve
    plLog(DBG,"length =0x%x", Peer_msg->length);//Output structure RX_NW_BEACON_RX_IND_MSG_S's parameter length
    plLog(DBG,"pBeacon =0x%x", Peer_msg->pBeacon);//Output structure RX_NW_BEACON_RX_IND_MSG_S's parameter pBeacon
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_BEACON_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND(u32* msgBodyPtr)
{
    RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S* Peer_msg = (RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND Msg start===========================");
    plLog(DBG,"fatherNodeId =0x%x", Peer_msg->fatherNodeId);//Output structure RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S's parameter fatherNodeId
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S's parameter reserve
    plLog(DBG,"nexthopid =0x%x", Peer_msg->nexthopid);//Output structure RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S's parameter nexthopid
    plLog(DBG,"length =0x%x", Peer_msg->length);//Output structure RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S's parameter length
    plLog(DBG,"pRAR =0x%x", Peer_msg->pRAR);//Output structure RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND_MSG_S's parameter pRAR
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_JOIN_IN_NW_REQUEST_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_JOIN_IN_NW_REQUEST_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_JOIN_IN_NW_REQUEST_RX_IND(u32* msgBodyPtr)
{
    NW_JOIN_IN_NW_REQUEST_MSG_S* Peer_msg = (NW_JOIN_IN_NW_REQUEST_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_JOIN_IN_NW_REQUEST_RX_IND Msg start===========================");
    plLog(DBG,"tempfatherNodeId =0x%x", Peer_msg->tempfatherNodeId);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter tempfatherNodeId
    plLog(DBG,"temp_id =0x%x", Peer_msg->temp_id);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter temp_id
    plLog(DBG,"relay_father_node_id =0x%x", Peer_msg->relay_father_node_id);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter relay_father_node_id
    plLog(DBG,"acc_seq =0x%x", Peer_msg->acc_seq);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter acc_seq
    plLog(DBG,"reserved =0x%x", Peer_msg->reserved);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter reserved
    plLog(DBG,"acc_node_addr[0] =0x%x", Peer_msg->acc_node_addr[0]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter acc_node_addr[0]
    plLog(DBG,"acc_node_addr[1] =0x%x", Peer_msg->acc_node_addr[1]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter acc_node_addr[1]
    plLog(DBG,"acc_node_addr[2] =0x%x", Peer_msg->acc_node_addr[2]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter acc_node_addr[2]
    plLog(DBG,"acc_node_addr[3] =0x%x", Peer_msg->acc_node_addr[3]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter acc_node_addr[3]
    plLog(DBG,"acc_node_addr[4] =0x%x", Peer_msg->acc_node_addr[4]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter acc_node_addr[4]
    plLog(DBG,"acc_node_addr[5] =0x%x", Peer_msg->acc_node_addr[5]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter acc_node_addr[5]
#ifndef ANTI_INTERFERE 
    plLog(DBG,"onehop_bitmap[0] =0x%x", Peer_msg->onehop_bitmap[0]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter onehop_bitmap[0]
    plLog(DBG,"onehop_bitmap[1] =0x%x", Peer_msg->onehop_bitmap[1]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter onehop_bitmap[1]
    plLog(DBG,"onehop_bitmap[2] =0x%x", Peer_msg->onehop_bitmap[2]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter onehop_bitmap[2]
    plLog(DBG,"onehop_bitmap[3] =0x%x", Peer_msg->onehop_bitmap[3]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter onehop_bitmap[3]
    plLog(DBG,"neighbor_num =0x%x", Peer_msg->neighbor_num);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter neighbor_num
    plLog(DBG,"reserved2 =0x%x", Peer_msg->reserved2);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter reserved2
 #endif  
    //plLog(DBG,"NW_JOIN_IN_NW_REQUEST_MSG_S[0] =0x%x", Peer_msg->NW_JOIN_IN_NW_REQUEST_MSG_S[0]);//Output structure NW_JOIN_IN_NW_REQUEST_MSG_S's parameter NW_JOIN_IN_NW_REQUEST_MSG_S[0]
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_JOIN_IN_NW_REQUEST_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_JOIN_IN_NW_CONFIRM_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_JOIN_IN_NW_CONFIRM_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_JOIN_IN_NW_CONFIRM_RX_IND(u32* msgBodyPtr)
{
    RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S* Peer_msg = (RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_JOIN_IN_NW_CONFIRM_RX_IND Msg start===========================");
    plLog(DBG,"nodeid =0x%x", Peer_msg->nodeid);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter nodeid
	plLog(DBG,"relay_father_id =0x%x", Peer_msg->relay_father_id);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter relay_father_id
    plLog(DBG,"reserve1 =0x%x", Peer_msg->reserve1);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter reserve[0]
#ifdef ANTI_INTERFERE    
    plLog(DBG,"networkId =0x%x", Peer_msg->networkId);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter reserve[1]
#endif    
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);
    plLog(DBG,"acc_node_addr[0] =0x%x", Peer_msg->acc_node_addr[0]);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter acc_node_addr[0]
    plLog(DBG,"acc_node_addr[1] =0x%x", Peer_msg->acc_node_addr[1]);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter acc_node_addr[1]
    plLog(DBG,"acc_node_addr[2] =0x%x", Peer_msg->acc_node_addr[2]);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter acc_node_addr[2]
    plLog(DBG,"acc_node_addr[3] =0x%x", Peer_msg->acc_node_addr[3]);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter acc_node_addr[3]
    plLog(DBG,"acc_node_addr[4] =0x%x", Peer_msg->acc_node_addr[4]);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter acc_node_addr[4]
    plLog(DBG,"acc_node_addr[5] =0x%x", Peer_msg->acc_node_addr[5]);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter acc_node_addr[5]
    plLog(DBG,"ta =0x%x", Peer_msg->ta);//Output structure RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S's parameter ta
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_JOIN_IN_NW_CONFIRM_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_BANDWIDTH_GRANT_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_BANDWIDTH_GRANT_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_BANDWIDTH_GRANT_RX_IND(u32* msgBodyPtr)
{
    RX_NW_BANDWIDTH_GRANT_RX_IND_MSG_S* Peer_msg = (RX_NW_BANDWIDTH_GRANT_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_BANDWIDTH_GRANT_RX_IND Msg start===========================");
    plLog(DBG,"length =0x%x", Peer_msg->length);//Output structure RX_NW_BANDWIDTH_GRANT_RX_IND_MSG_S's parameter length
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure RX_NW_BANDWIDTH_GRANT_RX_IND_MSG_S's parameter reserve
    plLog(DBG,"pBandwidthGrant =0x%x", Peer_msg->pBandwidthGrant);//Output structure RX_NW_BANDWIDTH_GRANT_RX_IND_MSG_S's parameter pBandwidthGrant
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_BANDWIDTH_GRANT_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_RANDOM_ACCESS_REQUEST_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_RANDOM_ACCESS_REQUEST_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_RANDOM_ACCESS_REQUEST_RX_IND(u32* msgBodyPtr)
{
    plLog(DBG,"========================RX_NW_RANDOM_ACCESS_REQUEST_RX_IND Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_RANDOM_ACCESS_REQUEST_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_BANDWIDTH_REQUEST_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_BANDWIDTH_REQUEST_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_BANDWIDTH_REQUEST_RX_IND(u32* msgBodyPtr)
{
    RX_NW_BANDWIDTH_REQUEST_RX_IND_MSG_S* Peer_msg = (RX_NW_BANDWIDTH_REQUEST_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_BANDWIDTH_REQUEST_RX_IND Msg start===========================");
    plLog(DBG,"length =0x%x", Peer_msg->length);//Output structure RX_NW_BANDWIDTH_REQUEST_RX_IND_MSG_S's parameter length
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure RX_NW_BANDWIDTH_REQUEST_RX_IND_MSG_S's parameter reserve
    plLog(DBG,"pBandwidthRequest =0x%x", Peer_msg->pBandwidthRequest);//Output structure RX_NW_BANDWIDTH_REQUEST_RX_IND_MSG_S's parameter pBandwidthRequest
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_BANDWIDTH_REQUEST_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_BANDWIDTH_CONFIRM_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_BANDWIDTH_CONFIRM_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_BANDWIDTH_CONFIRM_RX_IND(u32* msgBodyPtr)
{
    RX_NW_BANDWIDTH_CONFIRM_RX_IND_MSG_S* Peer_msg = (RX_NW_BANDWIDTH_CONFIRM_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_BANDWIDTH_CONFIRM_RX_IND Msg start===========================");
    plLog(DBG,"length =0x%x", Peer_msg->length);//Output structure RX_NW_BANDWIDTH_CONFIRM_RX_IND_MSG_S's parameter length
    plLog(DBG,"reserve =0x%x", Peer_msg->reserve);//Output structure RX_NW_BANDWIDTH_CONFIRM_RX_IND_MSG_S's parameter reserve
    plLog(DBG,"pBandwidthConfirm =0x%x", Peer_msg->pBandwidthConfirm);//Output structure RX_NW_BANDWIDTH_CONFIRM_RX_IND_MSG_S's parameter pBandwidthConfirm
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_BANDWIDTH_CONFIRM_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_BANDWIDTH_USED_UPD_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_BANDWIDTH_USED_UPD_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_BANDWIDTH_USED_UPD_RX_IND(u32* msgBodyPtr)
{
    plLog(DBG,"========================RX_NW_BANDWIDTH_USED_UPD_RX_IND Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_BANDWIDTH_USED_UPD_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_NW_BANDWIDTH_FI_RX_IND                     */
/*  DESCRIPTION       To output RX_NW_BANDWIDTH_FI_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_NW_BANDWIDTH_FI_RX_IND(u32* msgBodyPtr)
{
    RX_NW_BANDWIDTH_FI_RX_IND_MSG_S* Peer_msg = (RX_NW_BANDWIDTH_FI_RX_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_NW_BANDWIDTH_FI_RX_IND Msg start===========================");
    plLog(DBG,"frameResourceInfos.nodeIdOfFI =0x%x", Peer_msg->frameResourceInfos.nodeIdOfFI);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.nodeIdOfFI
    plLog(DBG,"frameResourceInfos.resourceNum =0x%x", Peer_msg->frameResourceInfos.resourceNum);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceNum
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[0].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[0].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[0].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[0].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[0].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[0].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[0].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[0].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[0].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[0].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[0].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[0].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[0].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[0].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[0].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[0].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[0].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[0].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[1].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[1].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[1].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[1].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[1].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[1].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[1].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[1].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[1].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[1].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[1].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[1].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[1].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[1].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[1].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[1].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[1].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[1].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[2].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[2].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[2].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[2].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[2].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[2].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[2].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[2].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[2].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[2].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[2].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[2].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[2].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[2].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[2].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[2].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[2].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[2].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[3].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[3].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[3].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[3].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[3].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[3].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[3].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[3].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[3].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[3].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[3].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[3].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[3].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[3].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[3].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[3].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[3].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[3].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[4].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[4].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[4].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[4].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[4].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[4].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[4].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[4].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[4].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[4].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[4].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[4].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[4].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[4].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[4].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[4].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[4].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[4].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[5].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[5].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[5].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[5].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[5].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[5].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[5].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[5].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[5].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[5].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[5].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[5].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[5].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[5].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[5].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[5].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[5].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[5].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[6].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[6].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[6].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[6].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[6].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[6].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[6].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[6].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[6].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[6].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[6].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[6].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[6].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[6].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[6].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[6].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[6].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[6].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[7].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[7].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[7].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[7].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[7].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[7].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[7].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[7].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[7].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[7].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[7].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[7].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[7].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[7].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[7].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[7].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[7].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[7].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[8].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[8].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[8].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[8].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[8].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[8].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[8].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[8].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[8].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[8].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[8].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[8].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[8].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[8].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[8].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[8].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[8].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[8].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[9].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[9].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[9].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[9].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[9].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[9].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[9].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[9].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[9].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[9].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[9].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[9].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[9].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[9].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[9].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[9].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[9].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[9].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[10].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[10].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[10].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[10].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[10].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[10].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[10].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[10].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[10].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[10].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[10].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[10].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[10].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[10].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[10].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[10].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[10].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[10].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[11].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[11].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[11].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[11].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[11].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[11].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[11].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[11].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[11].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[11].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[11].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[11].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[11].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[11].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[11].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[11].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[11].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[11].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[12].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[12].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[12].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[12].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[12].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[12].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[12].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[12].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[12].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[12].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[12].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[12].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[12].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[12].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[12].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[12].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[12].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[12].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[13].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[13].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[13].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[13].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[13].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[13].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[13].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[13].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[13].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[13].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[13].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[13].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[13].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[13].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[13].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[13].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[13].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[13].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[14].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[14].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[14].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[14].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[14].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[14].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[14].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[14].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[14].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[14].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[14].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[14].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[14].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[14].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[14].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[14].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[14].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[14].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[15].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[15].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[15].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[15].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[15].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[15].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[15].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[15].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[15].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[15].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[15].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[15].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[15].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[15].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[15].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[15].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[15].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[15].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[16].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[16].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[16].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[16].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[16].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[16].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[16].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[16].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[16].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[16].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[16].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[16].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[16].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[16].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[16].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[16].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[16].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[16].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[17].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[17].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[17].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[17].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[17].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[17].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[17].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[17].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[17].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[17].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[17].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[17].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[17].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[17].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[17].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[17].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[17].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[17].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[18].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[18].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[18].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[18].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[18].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[18].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[18].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[18].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[18].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[18].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[18].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[18].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[18].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[18].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[18].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[18].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[18].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[18].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[19].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[19].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[19].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[19].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[19].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[19].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[19].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[19].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[19].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[19].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[19].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[19].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[19].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[19].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[19].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[19].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[19].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[19].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[20].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[20].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[20].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[20].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[20].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[20].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[20].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[20].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[20].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[20].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[20].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[20].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[20].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[20].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[20].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[20].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[20].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[20].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[21].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[21].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[21].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[21].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[21].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[21].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[21].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[21].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[21].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[21].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[21].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[21].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[21].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[21].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[21].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[21].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[21].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[21].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[22].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[22].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[22].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[22].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[22].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[22].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[22].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[22].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[22].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[22].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[22].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[22].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[22].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[22].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[22].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[22].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[22].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[22].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[23].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[23].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[23].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[23].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[23].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[23].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[23].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[23].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[23].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[23].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[23].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[23].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[23].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[23].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[23].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[23].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[23].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[23].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[24].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[24].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[24].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[24].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[24].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[24].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[24].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[24].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[24].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[24].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[24].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[24].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[24].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[24].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[24].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[24].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[24].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[24].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[25].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[25].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[25].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[25].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[25].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[25].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[25].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[25].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[25].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[25].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[25].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[25].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[25].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[25].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[25].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[25].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[25].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[25].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[26].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[26].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[26].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[26].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[26].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[26].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[26].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[26].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[26].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[26].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[26].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[26].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[26].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[26].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[26].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[26].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[26].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[26].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[27].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[27].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[27].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[27].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[27].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[27].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[27].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[27].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[27].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[27].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[27].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[27].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[27].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[27].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[27].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[27].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[27].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[27].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[28].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[28].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[28].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[28].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[28].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[28].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[28].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[28].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[28].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[28].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[28].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[28].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[28].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[28].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[28].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[28].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[28].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[28].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[29].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[29].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[29].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[29].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[29].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[29].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[29].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[29].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[29].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[29].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[29].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[29].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[29].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[29].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[29].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[29].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[29].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[29].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[30].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[30].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[30].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[30].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[30].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[30].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[30].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[30].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[30].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[30].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[30].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[30].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[30].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[30].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[30].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[30].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[30].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[30].dstNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[31].busy =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[31].busy);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[31].busy
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[31].priority =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[31].priority);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[31].priority
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[31].ptpFlag =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[31].ptpFlag);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[31].ptpFlag
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[31].reserved =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[31].reserved);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[31].reserved
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[31].srcNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[31].srcNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[31].srcNodeId
    plLog(DBG,"frameResourceInfos.resourceUnitStatus[31].dstNodeId =0x%x", Peer_msg->frameResourceInfos.resourceUnitStatus[31].dstNodeId);//Output structure RX_NW_BANDWIDTH_FI_RX_IND_MSG_S's parameter frameResourceInfos.resourceUnitStatus[31].dstNodeId
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_NW_BANDWIDTH_FI_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_APP_SDU_RX_IND                     */
/*  DESCRIPTION       To output RX_APP_SDU_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_APP_SDU_RX_IND(u32* msgBodyPtr)
{
    plLog(DBG,"========================RX_APP_SDU_RX_IND Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_APP_SDU_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_APP_UM_SDU_RX_IND                     */
/*  DESCRIPTION       To output RX_APP_UM_SDU_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_APP_UM_SDU_RX_IND(u32* msgBodyPtr)     // boris, need to change to current data structure.
{
    RX_APP_DATA_SEND_IND_MSG_S* Peer_msg = (RX_APP_DATA_SEND_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_APP_UM_SDU_RX_IND Msg start===========================");
    plLog(DBG,"ucSourceNodeId =0x%x", Peer_msg->ucSourceNodeId);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter ucSourceNodeId
    plLog(DBG,"ulReqDataLen =0x%x", Peer_msg->ulReqDataLen);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter ulReqDataLen
    plLog(DBG,"srcSn =0x%x", Peer_msg->srcSn);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter srcSn
    plLog(DBG,"pData =0x%x", Peer_msg->pData);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter pData
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_APP_UM_SDU_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_APP_AM_SDU_RX_IND                     */
/*  DESCRIPTION       To output RX_APP_AM_SDU_RX_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_APP_AM_SDU_RX_IND(u32* msgBodyPtr)   // boris, need to change to current data structure.
{
    RX_APP_DATA_SEND_IND_MSG_S* Peer_msg = (RX_APP_DATA_SEND_IND_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_APP_AM_SDU_RX_IND Msg start===========================");
    plLog(DBG,"ucSourceNodeId =0x%x", Peer_msg->ucSourceNodeId);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter ucSourceNodeId
    plLog(DBG,"ulReqDataLen =0x%x", Peer_msg->ulReqDataLen);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter ulReqDataLen
    plLog(DBG,"srcSn =0x%x", Peer_msg->srcSn);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter srcSn
    plLog(DBG,"pData =0x%x", Peer_msg->pData);//Output structure RX_APP_DATA_SEND_IND_MSG_S's parameter pData
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_APP_AM_SDU_RX_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_TX_ARQ_FEEDBACK_MSG                     */
/*  DESCRIPTION       To output RX_TX_ARQ_FEEDBACK_MSG message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_TX_ARQ_FEEDBACK_MSG(u32* msgBodyPtr)
{
    RX_TX_ARQ_FEEDBACK_MSG_S* Peer_msg = (RX_TX_ARQ_FEEDBACK_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_TX_ARQ_FEEDBACK_MSG Msg start===========================");
    plLog(DBG,"sendID =0x%x", Peer_msg->sendID);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter sendID
    plLog(DBG,"receiveID =0x%x", Peer_msg->receiveID);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter receiveID
    plLog(DBG,"sduSN =0x%x", Peer_msg->sduSN);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter sduSN
    plLog(DBG,"sduFeedBackMapNumIdx =0x%x", Peer_msg->sduFeedBackMapNumIdx);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter sduFeedBackMapNumIdx
    plLog(DBG,"feedBackMap[0] =0x%x", Peer_msg->feedBackMap[0]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[0]
    plLog(DBG,"feedBackMap[1] =0x%x", Peer_msg->feedBackMap[1]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[1]
    plLog(DBG,"feedBackMap[2] =0x%x", Peer_msg->feedBackMap[2]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[2]
    plLog(DBG,"feedBackMap[3] =0x%x", Peer_msg->feedBackMap[3]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[3]
    plLog(DBG,"feedBackMap[4] =0x%x", Peer_msg->feedBackMap[4]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[4]
    plLog(DBG,"feedBackMap[5] =0x%x", Peer_msg->feedBackMap[5]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[5]
    plLog(DBG,"feedBackMap[6] =0x%x", Peer_msg->feedBackMap[6]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[6]
    plLog(DBG,"feedBackMap[7] =0x%x", Peer_msg->feedBackMap[7]);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter feedBackMap[7]
    plLog(DBG,"receiveWindows =0x%x", Peer_msg->receiveWindows);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter receiveWindows
    plLog(DBG,"rsv =0x%x", Peer_msg->rsv);//Output structure RX_TX_ARQ_FEEDBACK_MSG_S's parameter rsv
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_TX_ARQ_FEEDBACK_MSG Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_RX_TX_DATA_RELAY_MSG                     */
/*  DESCRIPTION       To output RX_TX_DATA_RELAY_MSG message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_RX_TX_DATA_RELAY_MSG(u32* msgBodyPtr)
{
    RX_TX_DATA_RELAY_MSG_S* Peer_msg = (RX_TX_DATA_RELAY_MSG_S*)msgBodyPtr;//Type conversion pointer
    plLog(DBG,"========================RX_TX_DATA_RELAY_MSG Msg start===========================");
    plLog(DBG,"sduType =0x%x", Peer_msg->sduType);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter sduType
    plLog(DBG,"initSrcID =0x%x", Peer_msg->initSrcID);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSrcID
    plLog(DBG,"initDestID =0x%x", Peer_msg->initDestID);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initDestID
    plLog(DBG,"initSendSduSN =0x%x", Peer_msg->initSendSduSN);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSendSduSN
    plLog(DBG,"routeHopMax =0x%x", Peer_msg->routeHopMax);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter routeHopMax
    plLog(DBG,"routeHopRemains =0x%x", Peer_msg->routeHopRemains);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter routeHopRemains
    plLog(DBG,"macIdOptFlag =0x%x", Peer_msg->macIdOptFlag);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter macIdOptFlag
    plLog(DBG,"priority =0x%x", Peer_msg->priority);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter priority
    plLog(DBG,"cipherFlag =0x%x", Peer_msg->cipherFlag);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter cipherFlag
    plLog(DBG,"cipherInfo =0x%x", Peer_msg->cipherInfo);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter cipherInfo
//    plLog(DBG,"rsv =0x%x", Peer_msg->rsv);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter rsv
    plLog(DBG,"initSrcNodeMacAddr[0] =0x%x", Peer_msg->initSrcNodeMacAddr[0]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSrcNodeMacAddr[0]
    plLog(DBG,"initSrcNodeMacAddr[1] =0x%x", Peer_msg->initSrcNodeMacAddr[1]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSrcNodeMacAddr[1]
    plLog(DBG,"initSrcNodeMacAddr[2] =0x%x", Peer_msg->initSrcNodeMacAddr[2]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSrcNodeMacAddr[2]
    plLog(DBG,"initSrcNodeMacAddr[3] =0x%x", Peer_msg->initSrcNodeMacAddr[3]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSrcNodeMacAddr[3]
    plLog(DBG,"initSrcNodeMacAddr[4] =0x%x", Peer_msg->initSrcNodeMacAddr[4]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSrcNodeMacAddr[4]
    plLog(DBG,"initSrcNodeMacAddr[5] =0x%x", Peer_msg->initSrcNodeMacAddr[5]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initSrcNodeMacAddr[5]
    plLog(DBG,"initDestNodeMacAddr[0] =0x%x", Peer_msg->initDestNodeMacAddr[0]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initDestNodeMacAddr[0]
    plLog(DBG,"initDestNodeMacAddr[1] =0x%x", Peer_msg->initDestNodeMacAddr[1]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initDestNodeMacAddr[1]
    plLog(DBG,"initDestNodeMacAddr[2] =0x%x", Peer_msg->initDestNodeMacAddr[2]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initDestNodeMacAddr[2]
    plLog(DBG,"initDestNodeMacAddr[3] =0x%x", Peer_msg->initDestNodeMacAddr[3]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initDestNodeMacAddr[3]
    plLog(DBG,"initDestNodeMacAddr[4] =0x%x", Peer_msg->initDestNodeMacAddr[4]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initDestNodeMacAddr[4]
    plLog(DBG,"initDestNodeMacAddr[5] =0x%x", Peer_msg->initDestNodeMacAddr[5]);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter initDestNodeMacAddr[5]
    plLog(DBG,"pucPayload =0x%x", Peer_msg->pucPayload);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter pucPayload
    plLog(DBG,"payloadLen =0x%x", Peer_msg->payloadLen);//Output structure RX_TX_DATA_RELAY_MSG_S's parameter payloadLen
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------RX_TX_DATA_RELAY_MSG Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_MAC_PERIODIC_TIMER_ID                     */
/*  DESCRIPTION       To output MAC_PERIODIC_TIMER_ID message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_MAC_PERIODIC_TIMER_ID(u32* msgBodyPtr)
{
    plLog(DBG,"========================MAC_PERIODIC_TIMER_ID Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------MAC_PERIODIC_TIMER_ID Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_TIMER_ID_START                     */
/*  DESCRIPTION       To output NW_TIMER_ID_START message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_TIMER_ID_START(u32* msgBodyPtr)
{
    plLog(DBG,"========================NW_TIMER_ID_START Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_TIMER_ID_START Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_TIMER_ID_START                     */
/*  DESCRIPTION       To output NW_TIMER_ID_START message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_MAC_TX_ARQ_RPT_UPDATE_EVENT(u32* msgBodyPtr)
{
    plLog(DBG,"========================MAC_TX_ARQ_RPT_UPDATE_EVENT Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------MAC_TX_ARQ_RPT_UPDATE_EVENT complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_W_JOIN_CONF_TIMER_ID                     */
/*  DESCRIPTION       To output NW_W_JOIN_CONF_TIMER_ID message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_W_JOIN_CONF_TIMER_ID(u32* msgBodyPtr)
{
    plLog(DBG,"========================NW_W_JOIN_CONF_TIMER_ID Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_W_JOIN_CONF_TIMER_ID Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_NODE_SEARCH_TIMER_ID                     */
/*  DESCRIPTION       To output NW_NODE_SEARCH_TIMER_ID message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_NODE_SEARCH_TIMER_ID(u32* msgBodyPtr)
{
    plLog(DBG,"========================NW_NODE_SEARCH_TIMER_ID Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_NODE_SEARCH_TIMER_ID Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_RECV_BEACON_TIMER_ID                     */
/*  DESCRIPTION       To output NW_RECV_BEACON_TIMER_ID message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_RECV_BEACON_TIMER_ID(u32* msgBodyPtr)
{
    plLog(DBG,"========================NW_RECV_BEACON_TIMER_ID Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_RECV_BEACON_TIMER_ID Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_W_ACC_TIMING_TIMER_ID                     */
/*  DESCRIPTION       To output NW_W_ACC_TIMING_TIMER_ID message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_W_ACC_TIMING_TIMER_ID(u32* msgBodyPtr)
{
    plLog(DBG,"========================NW_W_ACC_TIMING_TIMER_ID Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_W_ACC_TIMING_TIMER_ID Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_NW_SIM_MSG_TIMER_ID                     */
/*  DESCRIPTION       To output NW_SIM_MSG_TIMER_ID message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_NW_SIM_MSG_TIMER_ID(u32* msgBodyPtr)
{
    plLog(DBG,"========================NW_SIM_MSG_TIMER_ID Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_SIM_MSG_TIMER_ID Msg complete----------------------");
}

  _NO_INSTRUMENT_   
void Trace_NW_TIME_CONSUME_STATS_TIME_ID(u32* msgBodyPtr)
{
    plLog(DBG,"========================NW_TIME_CONSUME_STATS_TIME_ID Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------NW_TIME_CONSUME_STATS_TIME_ID Msg complete----------------------");
}

/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_ID_START                     */
/*  DESCRIPTION       To output AT_CMD_ID_START message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_ID_START(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_ID_START Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_ID_START Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_RCV_MSG_IND                     */
/*  DESCRIPTION       To output AT_CMD_RCV_MSG_IND message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_RCV_MSG_IND(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_RCV_MSG_IND Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_RCV_MSG_IND Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_APP_L1C_START_REQUEST                     */
/*  DESCRIPTION       To output AT_CMD_APP_L1C_START_REQUEST message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_APP_L1C_START_REQUEST(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_APP_L1C_START_REQUEST Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_APP_L1C_START_REQUEST Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_APP_L1C_PS_DEFAULT_CONFIG                     */
/*  DESCRIPTION       To output AT_CMD_APP_L1C_PS_DEFAULT_CONFIG message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_APP_L1C_PS_DEFAULT_CONFIG(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_APP_L1C_PS_DEFAULT_CONFIG Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_APP_L1C_PS_DEFAULT_CONFIG Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_APP_NW_NODE_PARAM_CONFIG                     */
/*  DESCRIPTION       To output AT_CMD_APP_NW_NODE_PARAM_CONFIG message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_APP_NW_NODE_PARAM_CONFIG(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_APP_NW_NODE_PARAM_CONFIG Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_APP_NW_NODE_PARAM_CONFIG Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_APP_TX_NEW_DATA_TX_REQUEST                     */
/*  DESCRIPTION       To output AT_CMD_APP_TX_NEW_DATA_TX_REQUEST message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_APP_TX_NEW_DATA_TX_REQUEST(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_APP_TX_NEW_DATA_TX_REQUEST Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_APP_TX_NEW_DATA_TX_REQUEST Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_START_THROUGHTPUT_MODE                     */
/*  DESCRIPTION       To output AT_CMD_START_THROUGHTPUT_MODE message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_START_THROUGHTPUT_MODE(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_START_THROUGHTPUT_MODE Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_START_THROUGHTPUT_MODE Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_START_SDURECV_STATISTICS                     */
/*  DESCRIPTION       To output AT_CMD_START_SDURECV_STATISTICS message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_START_SDURECV_STATISTICS(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_START_SDURECV_STATISTICS Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_START_SDURECV_STATISTICS Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED                     */
/*  DESCRIPTION       To output AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED Msg complete----------------------");
}


/*******************************************************************************/
/*  FUNCTION          Trace_AT_CMD_START_THROUGHPUTMODE                     */
/*  DESCRIPTION       To output AT_CMD_START_THROUGHPUTMODE message structure             */
/*  INPUT             msgBodyPtr           Pointer to memory block             */
/*  OUTPUT                                                                     */
/*******************************************************************************/
  _NO_INSTRUMENT_   
void Trace_AT_CMD_START_THROUGHPUTMODE(u32* msgBodyPtr)
{
    plLog(DBG,"========================AT_CMD_START_THROUGHPUTMODE Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------AT_CMD_START_THROUGHPUTMODE Msg complete----------------------");
}

  /*******************************************************************************/
  /*  FUNCTION          Trace_MODULE_MSG_INVALID                     */
  /*  DESCRIPTION       To output MODULE_MSG_INVALID message structure             */
  /*  INPUT             msgBodyPtr           Pointer to memory block             */
  /*  OUTPUT                                                                     */
  /*******************************************************************************/
    _NO_INSTRUMENT_
  void Trace_MODULE_MSG_INVALID(u32* msgBodyPtr)
  {
      plLog(DBG,"========================MODULE_MSG_INVALID Msg start===========================");
      /*Mark the end of this msg output*/
      plLog(DBG,"----------------------MODULE_MSG_INVALID Msg complete----------------------");
  }
  _NO_INSTRUMENT_   
void Trace_L1C_NW_INTEFERENCE_DESION_FEEDBACK(u32* msgBodyPtr)
{
    plLog(DBG,"========================Trace_L1C_NW_INTEFERENCE_DESION_FEEDBACK Msg start===========================");
    /*Mark the end of this msg output*/
    plLog(DBG,"----------------------Trace_L1C_NW_INTEFERENCE_DESION_FEEDBACK Msg complete----------------------");
}

_NO_INSTRUMENT_
void Trace_NW_L1C_INTERFERENCE_DETECT(u32* msgBodyPtr)
{
  plLog(DBG,"========================Trace_NW_L1C_INTERFERENCE_DETECT Msg start===========================");
  /*Mark the end of this msg output*/
  plLog(DBG,"----------------------Trace_NW_L1C_INTERFERENCE_DETECT Msg complete----------------------");
}

void Trace_out(u16 src, u16 msgID, u16 dst, u32* msgBodyPtr)
{

    if(L1C_TXMAC_TTI_IND == msgID || 
       MAC_PERIODIC_TIMER_ID == msgID || 
       L1C_TXMACDATA_SDU_LONG_HDL_IND == msgID || 
       L1C_TXMACDATA_SDU_SHORT_HDL_IND == msgID ||
       L1C_RX_SF_RX_IND == msgID ||
       RX_TX_ARQ_FEEDBACK_MSG == msgID ||
       L1C_TX_SF_TX_IND == msgID ||
       RX_APP_SDU_RX_IND == msgID ||
        NW_L1C_TA_ADJUST_IND == msgID)
    {
        return;
    }

	if(Msg_mapping[0][0] == 0)
    {
        memset(Msg_mapping,0,sizeof(Msg_mapping));
        /* initialize Msg_mapping array */
        strcpy(Msg_mapping[BEGIN_MESSAGE],"BEGIN_MESSAGE");
        strcpy(Msg_mapping[TIMER_EXPIRY_MSG],"TIMER_EXPIRY_MSG");
        //strcpy(Msg_mapping[SUBFRAME_TIMING_HEARTBEAT],"SUBFRAME_TIMING_HEARTBEAT");
        strcpy(Msg_mapping[APP_L1C_START_REQUEST],"APP_L1C_START_REQUEST");
        strcpy(Msg_mapping[APP_TX_NEW_DATA_TX_REQUEST],"APP_TX_NEW_DATA_TX_REQUEST");
        strcpy(Msg_mapping[APP_L1C_PS_DEFAULT_CONFIG],"APP_L1C_PS_DEFAULT_CONFIG");
        strcpy(Msg_mapping[APP_TX_DATA_SDU_SEND_REQ],"APP_TX_DATA_SDU_SEND_REQ");
        strcpy(Msg_mapping[APP_NW_NODE_PARAM_CONFIG],"APP_NW_NODE_PARAM_CONFIG");
        strcpy(Msg_mapping[APP_TX_UM_DATA_AUTOGEN_TIMER],"APP_TX_UM_DATA_AUTOGEN_TIMER");
        strcpy(Msg_mapping[APP_TX_AM_DATA_AUTOGEN_TIMER],"APP_TX_AM_DATA_AUTOGEN_TIMER");
        strcpy(Msg_mapping[APP_TX_WHITE_BOX_RESET_MAC],"APP_TX_WHITE_BOX_RESET_MAC");
        strcpy(Msg_mapping[APP_TXMACDATA_WHITE_BOX_RESET_MAC],"APP_TXMACDATA_WHITE_BOX_RESET_MAC");
        strcpy(Msg_mapping[NW_L1C_NODE_SEARCH_START],"NW_L1C_NODE_SEARCH_START");
        strcpy(Msg_mapping[NW_L1C_JOIN_IN_NW_SUCC],"NW_L1C_JOIN_IN_NW_SUCC");
        strcpy(Msg_mapping[NW_L1C_TA_ADJUST_IND],"NW_L1C_TA_ADJUST_IND");
        strcpy(Msg_mapping[NW_L1C_START_BEACON_TX_IND],"NW_L1C_START_BEACON_TX_IND");
        strcpy(Msg_mapping[NW_L1C_SUPERFRAME_NO_UPDATA_REQ],"NW_L1C_SUPERFRAME_NO_UPDATA_REQ");
#ifdef ANTI_INTERFERE
        strcpy(Msg_mapping[NW_L1C_INTERFERENCE_DETECT],"NW_L1C_INTERFERENCE_DETECT");
#endif
        strcpy(Msg_mapping[NW_APP_NODE_PARAM_CONFIG_RESULT],"NW_APP_NODE_PARAM_CONFIG_RESULT");
        strcpy(Msg_mapping[NW_APP_JOIN_IN_NW_SUCC],"NW_APP_JOIN_IN_NW_SUCC");
        strcpy(Msg_mapping[TX_NW_DATA_BYTE_DEMAND_REQ],"TX_NW_DATA_BYTE_DEMAND_REQ");
        strcpy(Msg_mapping[TX_NW_DATA_BYTE_TX_FINISH],"TX_NW_DATA_BYTE_TX_FINISH");
        strcpy(Msg_mapping[L1C_APP_DSP_STARTED],"L1C_APP_DSP_STARTED");
        strcpy(Msg_mapping[L1C_APP_ERROR_REPORT],"L1C_APP_ERROR_REPORT");
        strcpy(Msg_mapping[L1C_NW_NODE_INFO_RECEIVED],"L1C_NW_NODE_INFO_RECEIVED");
        strcpy(Msg_mapping[L1C_RX_SF_RX_IND],"L1C_RX_SF_RX_IND");
        strcpy(Msg_mapping[L1C_NW_MEASUREMENT_REPORT],"L1C_NW_MEASUREMENT_REPORT");
        strcpy(Msg_mapping[L1C_NW_RETX_PDU_DEMAND],"L1C_NW_RETX_PDU_DEMAND");
        //strcpy(Msg_mapping[L1C_NW_PDUNUM_RETX_FINISH],"L1C_NW_PDUNUM_RETX_FINISH");
        strcpy(Msg_mapping[L1C_NW_TA_REPORT_IND],"L1C_NW_TA_REPORT_IND");
        strcpy(Msg_mapping[L1C_TX_SF_TX_IND],"L1C_TX_SF_TX_IND");
        strcpy(Msg_mapping[L1C_NW_SYS_POWER_ON],"L1C_NW_SYS_POWER_ON");
#ifdef ANTI_INTERFERE
        strcpy(Msg_mapping[L1C_NW_INTEFERENCE_DESION_FEEDBACK],"L1C_NW_INTEFERENCE_DESION_FEEDBACK");
#endif
        strcpy(Msg_mapping[RX_NW_BEACON_RX_IND],"RX_NW_BEACON_RX_IND");
        strcpy(Msg_mapping[RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND],"RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND");
        strcpy(Msg_mapping[RX_NW_JOIN_IN_NW_REQUEST_RX_IND],"RX_NW_JOIN_IN_NW_REQUEST_RX_IND");
        strcpy(Msg_mapping[RX_NW_JOIN_IN_NW_CONFIRM_RX_IND],"RX_NW_JOIN_IN_NW_CONFIRM_RX_IND");
        strcpy(Msg_mapping[RX_NW_BANDWIDTH_GRANT_RX_IND],"RX_NW_BANDWIDTH_GRANT_RX_IND");
        strcpy(Msg_mapping[RX_NW_RANDOM_ACCESS_REQUEST_RX_IND],"RX_NW_RANDOM_ACCESS_REQUEST_RX_IND");
        strcpy(Msg_mapping[RX_NW_BANDWIDTH_REQUEST_RX_IND],"RX_NW_BANDWIDTH_REQUEST_RX_IND");
        strcpy(Msg_mapping[RX_NW_BANDWIDTH_CONFIRM_RX_IND],"RX_NW_BANDWIDTH_CONFIRM_RX_IND");
        strcpy(Msg_mapping[RX_NW_BANDWIDTH_USED_UPD_RX_IND],"RX_NW_BANDWIDTH_USED_UPD_RX_IND");
        strcpy(Msg_mapping[RX_NW_BANDWIDTH_FI_RX_IND],"RX_NW_BANDWIDTH_FI_RX_IND");
        strcpy(Msg_mapping[RX_APP_SDU_RX_IND],"RX_APP_SDU_RX_IND");
        strcpy(Msg_mapping[RX_APP_UM_SDU_RX_IND],"RX_APP_UM_SDU_RX_IND");
        strcpy(Msg_mapping[RX_APP_AM_SDU_RX_IND],"RX_APP_AM_SDU_RX_IND");
        strcpy(Msg_mapping[RX_TX_ARQ_FEEDBACK_MSG],"RX_TX_ARQ_FEEDBACK_MSG");
        strcpy(Msg_mapping[RX_TX_DATA_RELAY_MSG],"RX_TX_DATA_RELAY_MSG");
        strcpy(Msg_mapping[MAC_TX_ARQ_RPT_UPDATE_EVENT],"MAC_TX_ARQ_RPT_UPDATE_EVENT");
        strcpy(Msg_mapping[MAC_PERIODIC_TIMER_ID],"MAC_PERIODIC_TIMER_ID");
        strcpy(Msg_mapping[NW_TIMER_ID_START],"NW_TIMER_ID_START");
        strcpy(Msg_mapping[NW_W_JOIN_CONF_TIMER_ID],"NW_W_JOIN_CONF_TIMER_ID");
        strcpy(Msg_mapping[NW_NODE_SEARCH_TIMER_ID],"NW_NODE_SEARCH_TIMER_ID");
        strcpy(Msg_mapping[NW_RECV_BEACON_TIMER_ID],"NW_RECV_BEACON_TIMER_ID");
        strcpy(Msg_mapping[NW_W_ACC_TIMING_TIMER_ID],"NW_W_ACC_TIMING_TIMER_ID");
        strcpy(Msg_mapping[NW_SIM_MSG_TIMER_ID],"NW_SIM_MSG_TIMER_ID");
		strcpy(Msg_mapping[NW_TIME_CONSUME_STATS_TIME_ID],"NW_TIME_CONSUME_STATS_TIME_ID");
        strcpy(Msg_mapping[AT_CMD_ID_START],"AT_CMD_ID_START");
        strcpy(Msg_mapping[AT_CMD_RCV_MSG_IND],"AT_CMD_RCV_MSG_IND");
        strcpy(Msg_mapping[AT_CMD_APP_L1C_START_REQUEST],"AT_CMD_APP_L1C_START_REQUEST");
        strcpy(Msg_mapping[AT_CMD_APP_L1C_PS_DEFAULT_CONFIG],"AT_CMD_APP_L1C_PS_DEFAULT_CONFIG");
        strcpy(Msg_mapping[AT_CMD_APP_NW_NODE_PARAM_CONFIG],"AT_CMD_APP_NW_NODE_PARAM_CONFIG");
        strcpy(Msg_mapping[AT_CMD_APP_TX_NEW_DATA_TX_REQUEST],"AT_CMD_APP_TX_NEW_DATA_TX_REQUEST");
        strcpy(Msg_mapping[AT_CMD_START_THROUGHTPUT_MODE],"AT_CMD_START_THROUGHTPUT_MODE");
        strcpy(Msg_mapping[AT_CMD_START_SDURECV_STATISTICS],"AT_CMD_START_SDURECV_STATISTICS");
        strcpy(Msg_mapping[AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED],"AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED");
        strcpy(Msg_mapping[AT_CMD_START_THROUGHPUTMODE],"AT_CMD_START_THROUGHPUTMODE");
        strcpy(Msg_mapping[NW_BEA_MON_TIMER_ID],"NW_BEA_MON_TIMER_ID");        
        strcpy(Msg_mapping[NW_ROOT_PROBE_TIMER_ID],"NW_ROOT_PROBE_TIMER_ID");
        strcpy(Msg_mapping[MODULE_MSG_INVALID],"MODULE_MSG_INVALID");

        for (int i = 0; i < MODULE_MSG_INVALID; i++)
        {
            if (Msg_mapping[i][0] == 0)
            {
                snprintf(Msg_mapping[i],200,"unknow msg:%d",i);
            }
        }


        /* initialize Task_mapping array */
        strcpy(Task_mapping[L1C_TASK_ID],"L1C_TASK");      //Mapping the task L1C_TASK to task ID L1C_TASK_ID
        strcpy(Task_mapping[L1CRX_TASK_ID],"L1CRX_TASK");      //Mapping the task L1CRX_TASK to task ID L1CRX_TASK_ID
        strcpy(Task_mapping[MAC_TX_TASK_ID],"MAC_TX_TASK");      //Mapping the task MAC_TX_TASK to task ID MAC_TX_TASK_ID
        strcpy(Task_mapping[MAC_RX_TASK_ID],"MAC_RX_TASK");      //Mapping the task MAC_RX_TASK to task ID MAC_RX_TASK_ID
        strcpy(Task_mapping[NW_TASK_ID],"NW_TASK");      //Mapping the task NW_TASK to task ID NW_TASK_ID
    #if 0
        strcpy(Task_mapping[TOPO_ROUTE_TASK_ID],"TOPO_ROUTE_TASK");      //Mapping the task TOPO_ROUTE_TASK to task ID TOPO_ROUTE_TASK_ID
    #endif
        strcpy(Task_mapping[APP_TASK_ID],"APP_TASK");      //Mapping the task APP_TASK to task ID APP_TASK_ID
        strcpy(Task_mapping[PRINT_TASK_ID],"PRINT_TASK");      //Mapping the task PRINT_TASK to task ID PRINT_TASK_ID
    #if (defined(MEM_MON_BY_MODULE) || defined(MEM_MON_BY_THREAD) || defined(MEM_MON_BY_POOL))
        strcpy(Task_mapping[MEM_MONITOR_ID],"MEM_MONITOR");      //Mapping the task MEM_MONITOR to task ID MEM_MONITOR_ID
    #endif
    #ifdef MEM_CHECK_OVERFLOW
        strcpy(Task_mapping[MEM_CHECKER_ID],"MEM_CHECKER");      //Mapping the task MEM_CHECKER to task ID MEM_CHECKER_ID
    #endif
        strcpy(Task_mapping[TIMER_THREAD_ID],"TIMER_THREAD");      //Mapping the task TIMER_THREAD to task ID TIMER_THREAD_ID
    #ifdef PS_TEST
        strcpy(Task_mapping[NW_TEST_TASK_ID],"NW_TEST_TASK");      //Mapping the task NW_TEST_TASK to task ID NW_TEST_TASK_ID
    #endif
    #ifdef SON_SIMU_TEST_ENABLE 
        strcpy(Task_mapping[SIMU_TEST_ID],"SIMU_TEST");      //Mapping the task SIMU_TEST to task ID SIMU_TEST_ID
    #endif
    #ifdef SIMU_EXAMPLE_ENABLE
        strcpy(Task_mapping[SIMU_STUB_ID],"SIMU_STUB");      //Mapping the task SIMU_STUB to task ID SIMU_STUB_ID
        strcpy(Task_mapping[AT_CMD_LISTEN],"AT_CMD_LISTEN");      //Mapping the task AT_CMD_LISTEN to task ID AT_CMD_LISTEN       
    #endif
        strcpy(Task_mapping[AT_CMD_TASK_ID],"AT_CMD_TASK");      //Mapping the task AT_CMD_TASK to task ID AT_CMD_TASK_ID
        strcpy(Task_mapping[AT_CMD_RCV_TASK_ID],"AT_CMD_RCV_TASK");      //Mapping the task AT_CMD_RCV_TASK to task ID AT_CMD_RCV_TASK_ID
        strcpy(Task_mapping[MAC_TX_DATA_TASK_ID],"MAC_TX_DATA_TASK");      //Mapping the task MAC_TX_DATA_TASK to task ID MAC_TX_DATA_TASK_ID
        strcpy(Task_mapping[MAX_TASK_ID],"UNKNOW_TASK");   //dengyiyun
    }


    src = src>MAX_TASK_ID?MAX_TASK_ID:src;

    dst = dst> MAX_TASK_ID?MAX_TASK_ID:dst;

    msgID = msgID> MODULE_MSG_INVALID ? MODULE_MSG_INVALID:msgID;
	//if((src < MAX_TASK_ID) && (src != TIMER_THREAD_ID))
	if((src < MAX_TASK_ID) && (msgID != MAC_PERIODIC_TIMER_ID) && (msgID != L1C_NW_MEASUREMENT_REPORT))
	{
 		//plLog(INF,"--SFN:%d.%d,Src=%s,Dst=%s,Msg=%s--\n",l1c.frame,l1c.subframe,Task_mapping[src],Task_mapping[dst],Msg_mapping[msgID]);
        plLog(INF,"--Src=%s,Dst=%s,Msg=%s--\n",Task_mapping[src],Task_mapping[dst],Msg_mapping[msgID]);
	}

    /* Map each msgID to its trace msg */
    switch (msgID){
        case TIMER_EXPIRY_MSG:
            Trace_TIMER_EXPIRY_MSG(msgBodyPtr);    //Output message TIMER_EXPIRY_MSG
            break;
        case SUBFRAME_TIMING_HEARTBEAT:
            Trace_SUBFRAME_TIMING_HEARTBEAT(msgBodyPtr);    //Output message SUBFRAME_TIMING_HEARTBEAT
            break;
        case APP_L1C_START_REQUEST:
            Trace_APP_L1C_START_REQUEST(msgBodyPtr);    //Output message APP_L1C_START_REQUEST
            break;
        case APP_TX_NEW_DATA_TX_REQUEST:
            Trace_APP_TX_NEW_DATA_TX_REQUEST(msgBodyPtr);    //Output message APP_TX_NEW_DATA_TX_REQUEST
            break;
        case APP_L1C_PS_DEFAULT_CONFIG:
            Trace_APP_L1C_PS_DEFAULT_CONFIG(msgBodyPtr);    //Output message APP_L1C_PS_DEFAULT_CONFIG
            break;
        case APP_TX_DATA_SDU_SEND_REQ:
            Trace_APP_TX_DATA_SDU_SEND_REQ(msgBodyPtr);    //Output message APP_TX_DATA_SDU_SEND_REQ
            break;
        case APP_NW_NODE_PARAM_CONFIG:
            Trace_APP_NW_NODE_PARAM_CONFIG(msgBodyPtr);    //Output message APP_NW_NODE_PARAM_CONFIG
            break;
        case APP_TX_UM_DATA_AUTOGEN_TIMER:
            Trace_APP_TX_UM_DATA_AUTOGEN_TIMER(msgBodyPtr);    //Output message APP_TX_UM_DATA_AUTOGEN_TIMER
            break;
        case APP_TX_AM_DATA_AUTOGEN_TIMER:
            Trace_APP_TX_AM_DATA_AUTOGEN_TIMER(msgBodyPtr);    //Output message APP_TX_AM_DATA_AUTOGEN_TIMER
            break;
        case APP_TX_WHITE_BOX_RESET_MAC:
            Trace_APP_TX_WHITE_BOX_RESET_MAC(msgBodyPtr);    //Output message APP_TX_WHITE_BOX_RESET_MAC
            break;
        case APP_TXMACDATA_WHITE_BOX_RESET_MAC:
            Trace_APP_TXMACDATA_WHITE_BOX_RESET_MAC(msgBodyPtr);    //Output message APP_TXMACDATA_WHITE_BOX_RESET_MAC
            break;        
        case NW_L1C_NODE_SEARCH_START:
            Trace_NW_L1C_NODE_SEARCH_START(msgBodyPtr);    //Output message NW_L1C_NODE_SEARCH_START
            break;
        case NW_L1C_JOIN_IN_NW_SUCC:
            Trace_NW_L1C_JOIN_IN_NW_SUCC(msgBodyPtr);    //Output message NW_L1C_JOIN_IN_NW_SUCC
            break;
        case NW_L1C_TA_ADJUST_IND:
            Trace_NW_L1C_TA_ADJUST_IND(msgBodyPtr);    //Output message NW_L1C_TA_ADJUST_IND
            break;
        case NW_L1C_START_BEACON_TX_IND:
            Trace_NW_L1C_START_BEACON_TX_IND(msgBodyPtr);    //Output message NW_L1C_START_BEACON_TX_IND
            break;
        case NW_L1C_SUPERFRAME_NO_UPDATA_REQ:
            Trace_NW_L1C_SUPERFRAME_NO_UPDATA_REQ(msgBodyPtr);    //Output message NW_L1C_SUPERFRAME_NO_UPDATA_REQ
            break;
        case NW_APP_NODE_PARAM_CONFIG_RESULT:
            Trace_NW_APP_NODE_PARAM_CONFIG_RESULT(msgBodyPtr);    //Output message NW_APP_NODE_PARAM_CONFIG_RESULT
            break;
        case NW_APP_JOIN_IN_NW_SUCC:
            Trace_NW_APP_JOIN_IN_NW_SUCC(msgBodyPtr);    //Output message NW_APP_JOIN_IN_NW_SUCC
            break;
        case TX_NW_DATA_BYTE_DEMAND_REQ:
            Trace_TX_NW_DATA_BYTE_DEMAND_REQ(msgBodyPtr);    //Output message TX_NW_DATA_BYTE_DEMAND_REQ
            break;
        case TX_NW_DATA_BYTE_TX_FINISH:
            Trace_TX_NW_DATA_BYTE_TX_FINISH(msgBodyPtr);    //Output message TX_NW_DATA_BYTE_TX_FINISH
            break;
        case L1C_APP_DSP_STARTED:
            Trace_L1C_APP_DSP_STARTED(msgBodyPtr);    //Output message L1C_APP_DSP_STARTED
            break;
        case L1C_APP_ERROR_REPORT:
            Trace_L1C_APP_ERROR_REPORT(msgBodyPtr);    //Output message L1C_APP_ERROR_REPORT
            break;
        case L1C_NW_NODE_INFO_RECEIVED:
            Trace_L1C_NW_NODE_INFO_RECEIVED(msgBodyPtr);    //Output message L1C_NW_NODE_INFO_RECEIVED
            break;
        case L1C_RX_SF_RX_IND:
            Trace_L1C_RX_SF_RX_IND(msgBodyPtr);    //Output message L1C_RX_SF_RX_IND
            break;
        case L1C_NW_MEASUREMENT_REPORT:
            Trace_L1C_NW_MEASUREMENT_REPORT(msgBodyPtr);    //Output message L1C_NW_MEASUREMENT_REPORT
            break;
        //case L1C_NW_PDUNUM_RETX_FINISH:
       //     Trace_L1C_NW_PDUNUM_RETX_FINISH(msgBodyPtr);    //Output message L1C_NW_PDUNUM_RETX_FINISH
        //    break;
        case L1C_NW_TA_REPORT_IND:
            Trace_L1C_NW_TA_REPORT_IND(msgBodyPtr);    //Output message L1C_NW_TA_REPORT_IND
            break;
        case L1C_TX_SF_TX_IND:
            Trace_L1C_TX_SF_TX_IND(msgBodyPtr);    //Output message L1C_TX_SF_TX_IND
            break;
        case L1C_NW_SYS_POWER_ON:
            Trace_L1C_NW_SYS_POWER_ON(msgBodyPtr);    //Output message L1C_NW_SYS_POWER_ON
            break;
        case RX_NW_BEACON_RX_IND:
            Trace_RX_NW_BEACON_RX_IND(msgBodyPtr);    //Output message RX_NW_BEACON_RX_IND
            break;
        case RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND:
            Trace_RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND(msgBodyPtr);    //Output message RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND
            break;
        case RX_NW_JOIN_IN_NW_REQUEST_RX_IND:
            Trace_RX_NW_JOIN_IN_NW_REQUEST_RX_IND(msgBodyPtr);    //Output message RX_NW_JOIN_IN_NW_REQUEST_RX_IND
            break;
        case RX_NW_JOIN_IN_NW_CONFIRM_RX_IND:
            Trace_RX_NW_JOIN_IN_NW_CONFIRM_RX_IND(msgBodyPtr);    //Output message RX_NW_JOIN_IN_NW_CONFIRM_RX_IND
            break;
        case RX_NW_BANDWIDTH_GRANT_RX_IND:
            Trace_RX_NW_BANDWIDTH_GRANT_RX_IND(msgBodyPtr);    //Output message RX_NW_BANDWIDTH_GRANT_RX_IND
            break;
        case RX_NW_RANDOM_ACCESS_REQUEST_RX_IND:
            Trace_RX_NW_RANDOM_ACCESS_REQUEST_RX_IND(msgBodyPtr);    //Output message RX_NW_RANDOM_ACCESS_REQUEST_RX_IND
            break;
        case RX_NW_BANDWIDTH_REQUEST_RX_IND:
            Trace_RX_NW_BANDWIDTH_REQUEST_RX_IND(msgBodyPtr);    //Output message RX_NW_BANDWIDTH_REQUEST_RX_IND
            break;
        case RX_NW_BANDWIDTH_CONFIRM_RX_IND:
            Trace_RX_NW_BANDWIDTH_CONFIRM_RX_IND(msgBodyPtr);    //Output message RX_NW_BANDWIDTH_CONFIRM_RX_IND
            break;
        case RX_NW_BANDWIDTH_USED_UPD_RX_IND:
            Trace_RX_NW_BANDWIDTH_USED_UPD_RX_IND(msgBodyPtr);    //Output message RX_NW_BANDWIDTH_USED_UPD_RX_IND
            break;
        case RX_NW_BANDWIDTH_FI_RX_IND:
            Trace_RX_NW_BANDWIDTH_FI_RX_IND(msgBodyPtr);    //Output message RX_NW_BANDWIDTH_FI_RX_IND
            break;
        case RX_APP_SDU_RX_IND:
            Trace_RX_APP_SDU_RX_IND(msgBodyPtr);    //Output message RX_APP_SDU_RX_IND
            break;
        case RX_APP_UM_SDU_RX_IND:
            Trace_RX_APP_UM_SDU_RX_IND(msgBodyPtr);    //Output message RX_APP_UM_SDU_RX_IND
            break;
        case RX_APP_AM_SDU_RX_IND:
            Trace_RX_APP_AM_SDU_RX_IND(msgBodyPtr);    //Output message RX_APP_AM_SDU_RX_IND
            break;
        case RX_TX_ARQ_FEEDBACK_MSG:
            Trace_RX_TX_ARQ_FEEDBACK_MSG(msgBodyPtr);    //Output message RX_TX_ARQ_FEEDBACK_MSG
            break;
        case RX_TX_DATA_RELAY_MSG:
            Trace_RX_TX_DATA_RELAY_MSG(msgBodyPtr);    //Output message RX_TX_DATA_RELAY_MSG
            break;
        case MAC_PERIODIC_TIMER_ID:
            Trace_MAC_PERIODIC_TIMER_ID(msgBodyPtr);    //Output message MAC_PERIODIC_TIMER_ID
            break;
        case MAC_TX_ARQ_RPT_UPDATE_EVENT:
            Trace_MAC_TX_ARQ_RPT_UPDATE_EVENT(msgBodyPtr);    //Output message MAC_TX_ARQ_RPT_UPDATE_EVENT
            break;
        case NW_TIMER_ID_START:
            Trace_NW_TIMER_ID_START(msgBodyPtr);    //Output message NW_TIMER_ID_START
            break;
        case NW_W_JOIN_CONF_TIMER_ID:
            Trace_NW_W_JOIN_CONF_TIMER_ID(msgBodyPtr);    //Output message NW_W_JOIN_CONF_TIMER_ID
            break;
        case NW_NODE_SEARCH_TIMER_ID:
            Trace_NW_NODE_SEARCH_TIMER_ID(msgBodyPtr);    //Output message NW_NODE_SEARCH_TIMER_ID
            break;
        case NW_RECV_BEACON_TIMER_ID:
            Trace_NW_RECV_BEACON_TIMER_ID(msgBodyPtr);    //Output message NW_RECV_BEACON_TIMER_ID
            break;
        case NW_W_ACC_TIMING_TIMER_ID:
            Trace_NW_W_ACC_TIMING_TIMER_ID(msgBodyPtr);    //Output message NW_W_ACC_TIMING_TIMER_ID
            break;
        case NW_SIM_MSG_TIMER_ID:
            Trace_NW_SIM_MSG_TIMER_ID(msgBodyPtr);    //Output message NW_SIM_MSG_TIMER_ID
            break;
		case NW_TIME_CONSUME_STATS_TIME_ID:
            Trace_NW_TIME_CONSUME_STATS_TIME_ID(msgBodyPtr);    //Output message NW_TIME_CONSUME_STATS_TIME_ID
            break;
#ifdef ANTI_INTERFERE
		case L1C_NW_INTEFERENCE_DESION_FEEDBACK:
			 Trace_L1C_NW_INTEFERENCE_DESION_FEEDBACK(msgBodyPtr);
			break;
		case NW_L1C_INTERFERENCE_DETECT:
			 Trace_NW_L1C_INTERFERENCE_DETECT(msgBodyPtr);
			break;
#endif
        case AT_CMD_ID_START:
            Trace_AT_CMD_ID_START(msgBodyPtr);    //Output message AT_CMD_ID_START
            break;
        case AT_CMD_RCV_MSG_IND:
            Trace_AT_CMD_RCV_MSG_IND(msgBodyPtr);    //Output message AT_CMD_RCV_MSG_IND
            break;
        case AT_CMD_APP_L1C_START_REQUEST:
            Trace_AT_CMD_APP_L1C_START_REQUEST(msgBodyPtr);    //Output message AT_CMD_APP_L1C_START_REQUEST
            break;
        case AT_CMD_APP_L1C_PS_DEFAULT_CONFIG:
            Trace_AT_CMD_APP_L1C_PS_DEFAULT_CONFIG(msgBodyPtr);    //Output message AT_CMD_APP_L1C_PS_DEFAULT_CONFIG
            break;
        case AT_CMD_APP_NW_NODE_PARAM_CONFIG:
            Trace_AT_CMD_APP_NW_NODE_PARAM_CONFIG(msgBodyPtr);    //Output message AT_CMD_APP_NW_NODE_PARAM_CONFIG
            break;
        case AT_CMD_APP_TX_NEW_DATA_TX_REQUEST:
            Trace_AT_CMD_APP_TX_NEW_DATA_TX_REQUEST(msgBodyPtr);    //Output message AT_CMD_APP_TX_NEW_DATA_TX_REQUEST
            break;
        case AT_CMD_START_THROUGHTPUT_MODE:
            Trace_AT_CMD_START_THROUGHTPUT_MODE(msgBodyPtr);    //Output message AT_CMD_START_THROUGHTPUT_MODE
            break;
        case AT_CMD_START_SDURECV_STATISTICS:
            Trace_AT_CMD_START_SDURECV_STATISTICS(msgBodyPtr);    //Output message AT_CMD_START_SDURECV_STATISTICS
            break;
        case AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED:
            Trace_AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED(msgBodyPtr);    //Output message AT_CMD_SDURECV_STATISTIC_TIMER_EXPIRED
            break;
        case AT_CMD_START_THROUGHPUTMODE:
            Trace_AT_CMD_START_THROUGHPUTMODE(msgBodyPtr);    //Output message AT_CMD_START_THROUGHPUTMODE
            break;
        case MODULE_MSG_INVALID:
            Trace_MODULE_MSG_INVALID(msgBodyPtr);    //Output message MODULE_MSG_INVALID
            break;


    }
    
}

//#endif
