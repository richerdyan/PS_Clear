/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include "node_infos_base.h"
#include "os_porting.h"
#include "msg.h"
#include "ps_sw_config.h"
#include "nw_access.h"
#include <limits.h>


#include "nw_network_timing_util.h"
#include "nw_network_timing.h"

#ifdef __cplusplus
extern "C" {
#endif

#undef  THIS_MODULE
#define THIS_MODULE MODULE_NW

#define DEBUG_TALOG_LEVEL     (TRC)
#define DEBUG_TALOG_LEVEL1    (TRC)
extern u8 get_l1c_sf(void);
extern u8 get_l1c_sfn(void);
extern u16 get_l1c_superframe(void);

//#define WR_PROTECT

//extern OSAL_SEMAPHORE          nodeInfosBaseSem;
#define UPDATE_SUBFRAME         7
/**
  ****************************************************************************************
  * @brief This function is used to establish  an initial receive window for       
  *         neighbor node,the infromation of the neighbor node is included in       
  *         the L1C_NW_NODE_INFO_RECEIVED_MSG_S message,which is transmitted 
  *         from LIC layer to network layer  
  *        
  * @param[in] msgBody               L1C_NW_NODE_INFO_RECEIVED_MSG pointer
  *
  * @return void
  * 
  ****************************************************************************************
  */
void estab_rcvWindow_nodeInfoMsg(L1C_NW_NODE_INFO_MSG_S* msgBody)
{
    u8     nodeId;
    s16    rxWinStart;
    u8         nodeNum;
    NODE_INFO *pNodeInfo;
    s8     rssi;
    //s8     snr;
    
    
    //node Number in msg
    nodeNum = msgBody->nodenum;

    for(int i = 0; i < nodeNum; i++) {
        pNodeInfo = &msgBody->node[i];

        nodeId     = pNodeInfo->sfn_nodeid;
        rxWinStart = pNodeInfo->rxWinStart;
        rssi       = pNodeInfo->rssi;
        //snr        = pNodeInfo->snr;
        

        if(isNodeIdValid(nodeId)){

            /******************Protect read and write conflicts start*************************/
#ifdef WR_PROTECT
            osalSemPend(&nodeInfosBaseSem);
#endif
            //create intial receive window for node whose id is nodeId
            add1hopNodeRxWinStart(nodeId,rxWinStart, rssi);
            plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),nodeId,rxWinStart(%d,%d)",__FUNCTION__,get_l1c_superframe(),
                 get_l1c_sfn(),get_l1c_sf(),nodeId,rxWinStart);
 

#ifdef WR_PROTECT            
            osalSemPost(&nodeInfosBaseSem);
#endif
           /*******************Protect read and write conflicts end****************************/ 
        }
    }
}

/**
  ****************************************************************************************
  * @brief update receive window offset and delayN2L when receive  L1C_NW_MEASUREMENT_REPORT_S message
  *        
  * @param[in] msgBody               L1C_NW_MEASUREMENT_REPORT_S pointer
  *
  * @return void
  * 
  ****************************************************************************************
  */
void update_rcvWindowAndDelayN2L_measureReport(L1C_NW_MEASUREMENT_REPORT_S * msgBody)
{
    //s16 rxWinAdj;
    u8  nodeId;
    //u8  cqi = 0;
    //s8  snr = 0;
    //s16 delay = 0;
    nNodefor1Hop_t*  pNodefor1Hop = NULL;   
    topo_t* topoPtr = NULL;
    u8 myNodeId = get_own_node_id();

    //whether msgBody contain valid rxWinAdj
    if(msgBody->itemBitmap.measBitmap == 0){
        return;
    }

    nodeId = msgBody->nodeId;       
    if((nodeId == 0) || (nodeId > MAX_NODE_NUM))
    {
        return;
    }

    /******************Protect read and write conflicts start*************************/
#ifdef WR_PROTECT
    osalSemPend(&nodeInfosBaseSem);
#endif

    pNodefor1Hop = get_1_hop_neighbour_infos(nodeId);
    topoPtr = get_topology();
    
    //if nodeId is in 1hop neighbor list
    if(get_neighbour_list()->nListFor1HopMap & (1L<<(nodeId - 1)))
    {   
        //update receive window and delayN2L for node whose id is nodeId
        if(msgBody->itemBitmap.rxWinAdj)
        {
            //update rxWinStart
            //note: rxWinAdj represent delay amount of receive window
            pNodefor1Hop->rxWinStart -= msgBody->rxWinAdj; 
            plLog(INF,"L1C-NW-RPT-TA:%s:srf,rf,sf(%d,%d,%d),nodeId,AdjVal,RxWinStart(%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
                 get_l1c_sfn(),get_l1c_sf(),nodeId,msgBody->rxWinAdj,pNodefor1Hop->rxWinStart);


            //update dealyN2L
            pNodefor1Hop->delayN2L = pNodefor1Hop->rxWinStart;          
            get_neighbour_list()->flagDelayN2L |= (1<<(nodeId-1));
            //update topo when it has joined in nw.
            if(myNodeId > 0)
            {
                topoPtr->topoEle[myNodeId-1][nodeId-1].delayRx = pNodefor1Hop->delayN2L;
            }           
        }
        
        //update snr for node whose id is nodeId
        if(msgBody->itemBitmap.snr)
        {
            pNodefor1Hop->snrN2L = msgBody->snr >> 2;
            //update topo when it has joined in nw.
            if(myNodeId > 0)
            {
                topoPtr->topoEle[myNodeId-1][nodeId-1].snr = pNodefor1Hop->snrN2L;
            }               
        }
        
        //update receive window and delayN2L for node whose id is nodeId
        //(msgBody->itemBitmap.delay)
        //{
           //to be continue  
        //}

    }

    //update receive window and delayN2L for node whose id is nodeId
    //update1hopNodeRxWinAndDelayN2L(nodeId,rxWinAdj);

#ifdef WR_PROTECT            
    osalSemPost(&nodeInfosBaseSem);
#endif
    /*******************Protect read and write conflicts end****************************/ 
    
}

/**
  ****************************************************************************************
  * @brief update reference clock when nw layer recieve MSG2 message
  *        
  * @param[in] msgBody   RX_NW_JOIN_IN_NW_CONFIRM_RX_IND_MSG_S pointer
  *
  * @return BOOL   1：send NW_L1C_TA_ADJUST_IND_MSG_S message successfully  0:unsucessful
  * 
  * @note   when receive MSG2 message ,first call this function,then modify network status
  * 
  ****************************************************************************************
  */
BOOL update_ReferenceClock_rcvMsg2(s16 ta, s16 fatherTaAdj, u8 fatherRank)
{
    //u8   nodeId;
    s16  refClockAdj;        //adjust amount of reference clock
    s32  newTaAdj;
    localNodeInfos_t *pLocalNodeInfo;
    BOOL ret = 1;
    //msg_head_struct_t msg = {0};

    //nodeId      = msgBody->nodeid; 
    refClockAdj =  ta;

    if (!isNwInWaitMsg2Status())
    {
        return 0;
    }

    if ((fatherRank == 0U) || ((u32)fatherRank >= (u32)NW_MESH_MAX_LAYER))
    {
        plLog(ERR, "MeshSync: invalid msg2 fatherRank=%u\n", fatherRank);
        return 0;
    }

    newTaAdj = (s32)refClockAdj + (s32)fatherTaAdj;
    if ((newTaAdj < SHRT_MIN) || (newTaAdj > SHRT_MAX))
    {
        plLog(ERR, "MeshSync: msg2 TA overflow ta=%d fatherTaAdj=%d\n",
              ta, fatherTaAdj);
        return 0;
    }

    NW_L1C_TA_ADJUST_IND_MSG_S *msgBodyTa = TX_NULL;
    if (TX_SUCCESS != osalBlockGetApi((void**)&msgBodyTa, MSG_BLOCK, sizeof(NW_L1C_TA_ADJUST_IND_MSG_S), 0, __func__, __LINE__))
    {
        plLog(ERR, "MeshSync: msg2 TA adjust message allocation failed\n");
        return 0;
    }

    //update txTaAdj,not worry read and write confilct of nodeInfoBase
    //other module not use read and write this parameter
    pLocalNodeInfo = get_local_node_infos();

    /* multi-hop sync: local offset + father's cumulated TA to centra.
       (replaces the old isNwSysClkAdjFrame()-only accumulation, so a 2+ hop
        node is absolutely aligned to the centra at join time.) */
    pLocalNodeInfo->txTaAdj = (s16)newTaAdj;
    pLocalNodeInfo->layer   = fatherRank + 1;
    plLog(INF, "MeshSync: rcvMsg2 ta=%d fatherTaAdj=%d fatherRank=%d -> txTaAdj=%d layer=%d\n",
          ta, fatherTaAdj, fatherRank, pLocalNodeInfo->txTaAdj, pLocalNodeInfo->layer);

    pLocalNodeInfo->updateRefClkEn = 1;   //note: add this parameter to localNodeInfos_t structure

    //generate NW_L1C_TA_ADJUST_IND message and send it to L1C

    //msgBodyTa->timeAdjust = pLocalNodeInfo->txTaAdj;
    if(pLocalNodeInfo->txTaAdj == 1){//[PS_SYNC!!! HW WR,not support value 1 to cause SF confusion]
      msgBodyTa->timeAdjust = 0;
    }
    else{
      msgBodyTa->timeAdjust = pLocalNodeInfo->txTaAdj;
    }
    msgBodyTa->targetFrame = pLocalNodeInfo->radioFrame;
    msgBodyTa->targetSubframe = pLocalNodeInfo->subframe+1;
    plLog(INF,"TA:%s:srf,rf,sf,target_rf,target_sf(%d,%d,%d,%d,%d),ta,fatherTa,adjust ref_clk(%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
             get_l1c_sfn(),get_l1c_sf(),msgBodyTa->targetFrame,msgBodyTa->targetSubframe,ta,fatherTaAdj,msgBodyTa->timeAdjust);

    ps_SendMsg(NW_TASK_ID, NW_L1C_TA_ADJUST_IND, L1C_TASK_ID, (u32*)msgBodyTa, sizeof(NW_L1C_TA_ADJUST_IND_MSG_S));
    return ret;
}


/**
  ****************************************************************************************
  * @brief update receive window offset of all 1hop neighbor nodes when receive msg2 message
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   (1) this function is called when subframe = 7 and nw layer status is in DL_SYNC and MSG2
  *         is received, the judgement of the call time is in this function
  *         (2) when receive msg2, must call update_ReferenceClock_rcvMsg2 first ,then call this function
  *         
  ****************************************************************************************
  */
void update_rcvWindow_rcvMsg2()
{
    neighborList_t*  pNeighborList;
    localNodeInfos_t *pLocalNodeInfo;
    u32              nListFor1hopMap;
    s16              rxWinAdj;
    u8               subframe;
    BOOL             updateRefClockEn;
    pNeighborList = get_neighbour_list();

    /******************Protect read and write conflicts start*************************/
#ifdef WR_PROTECT
    osalSemPend(&nodeInfosBaseSem);
#endif    

    pLocalNodeInfo = get_local_node_infos();
    subframe       = pLocalNodeInfo->subframe;
    updateRefClockEn = pLocalNodeInfo->updateRefClkEn;

    plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),WaitMsgStat,AdjVal(%d,%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
                    get_l1c_sfn(),get_l1c_sf(),isNwInWaitMsg2Status(),subframe,updateRefClockEn,-pLocalNodeInfo->txTaAdj);
    
    //judge whether current occation can update receive window offset of 1hop neighbors
    if(isNwInWaitMsg2Status() && (subframe == UPDATE_SUBFRAME) && (updateRefClockEn))
    {
            //map for 1hop neighbor node
        nListFor1hopMap = pNeighborList->nListFor1HopMap;

        rxWinAdj       = -pLocalNodeInfo->txTaAdj;  //note: reference clock advanced, receive window delay

        for(int i = 0; i < MAX_NODE_NUM; i++){
        
            if((nListFor1hopMap & (1 << i)))   //note: node i+1 is in 1Hop neighbor list
            {
                //update receive window for node whose id is i+1
                update1hopNodeRxWinStart(i+1,rxWinAdj);
                plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),nodeId,AdjVal(%d,%d)",__FUNCTION__,get_l1c_superframe(),
                    get_l1c_sfn(),get_l1c_sf(),i+1,rxWinAdj);


            }
    }
      
        //clear update flag 
        pLocalNodeInfo->updateRefClkEn = 0;   
    }
#ifdef WR_PROTECT             
    osalSemPost(&nodeInfosBaseSem);
#endif
    /*******************Protect read and write conflicts end****************************/ 
}

/**
  ****************************************************************************************
  * @brief update receive window offset of node who is waiting msg2 message
  *        
  * @param[in] u8 nodeId: NODE ID of the node who si waiting msg2 message
  * @param[in] s16 ta   : TA adjustment amount in msg2 message
  *
  * @return void
  * 
  * @note   (1) call this function when node will send msg2 message 
  *         
  ****************************************************************************************
  */
void update_rcvWindow_sendMsg2(u8 nodeId, s16 ta)
{
    neighborList_t*  pNeighborList;
    u32              nListFor1hopMap;
    s16              rxWinAdj;
    //nNodefor1Hop_t*  pNodefor1Hop;
    pNeighborList = get_neighbour_list();

    /******************Protect read and write conflicts start*************************/
#ifdef WR_PROTECT
    osalSemPend(&nodeInfosBaseSem);
#endif  

    //map for 1hop neighbor node
     nListFor1hopMap = pNeighborList->nListFor1HopMap;
      
     //nodeId is in 1hop neighbor list
     if((nListFor1hopMap & (1L << (nodeId - 1)))){
        //pNodefor1Hop = &pNeighborList->node1Hop[nodeId-1];
        rxWinAdj = ta;
        update1hopNodeRxWinStart(nodeId,rxWinAdj);
        plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),nodeId,AdjVal(%d,%d)",__FUNCTION__,get_l1c_superframe(),
              get_l1c_sfn(),get_l1c_sf(),nodeId,rxWinAdj);
     }
   
#ifdef WR_PROTECT             
    osalSemPost(&nodeInfosBaseSem);
#endif
    /*******************Protect read and write conflicts end****************************/ 
}

/**
  ****************************************************************************************
  * @brief update reference clock when node has selected father node 
  *        
  * @param[in] void
  *
  * @return BOOL   1：send NW_L1C_TA_ADJUST_IND_MSG_S message successfully  0:unsucessful
  * 
  * @note   only allowed to be call when subframe is less than or equal to six
  * 
  ****************************************************************************************
  */
 BOOL update_ReferenceClock_selectFatherNode(u8 fatherId)
{

    localNodeInfos_t *pLocalNodeInfo;
    BOOL ret = 1;
    //msg_head_struct_t msg = {0};
    neighborList_t*  pNeighborList;
    u32              nListFor1hopMap;
    nNodefor1Hop_t*  pNodefor1Hop;
    s16              rxWinStartFather;

    //judge whether fatherId is a 1Hop node
    pNeighborList   = get_neighbour_list();
    nListFor1hopMap = pNeighborList->nListFor1HopMap;
    if(nListFor1hopMap & (1L << (fatherId-1))){
      pNodefor1Hop = &pNeighborList->node1Hop[fatherId-1];
      //obtain rxWinStart of fatherId
      rxWinStartFather = pNodefor1Hop->rxWinStart;

      //update txTaAdj,not worry read and write confilct of nodeInfoBase
      //other module not read and write this parameter
      pLocalNodeInfo = get_local_node_infos();
      if(isNwSysClkAdjFrame()){
        //global system clk adjust moment, need to revise reference clock adjust amount
        pLocalNodeInfo->txTaAdj = -rxWinStartFather + pNodefor1Hop->txTaAdj;
      }else{
        pLocalNodeInfo->txTaAdj = -rxWinStartFather;  //note: original defintion of txTaAdj is u16, suggestion modify to s16
      }
    
      pLocalNodeInfo->updateRefClkEn = 1;   //note: add this parameter to localNodeInfos_t structure

      //generate NW_L1C_TA_ADJUST_IND message and send it to L1C
      NW_L1C_TA_ADJUST_IND_MSG_S *msgBody = TX_NULL;
	  if(TX_SUCCESS == osalBlockGetApi((void**)&msgBody, MSG_BLOCK, sizeof(NW_L1C_TA_ADJUST_IND_MSG_S), 0, __func__, __LINE__))
	  {
        //msgBody->timeAdjust = pLocalNodeInfo->txTaAdj;
        if(pLocalNodeInfo->txTaAdj == 1){//[PS_SYNC!!! HW WR,not support value 1 to cause SF confusion]
          msgBody->timeAdjust =  0;
        }
        else{
          msgBody->timeAdjust =  pLocalNodeInfo->txTaAdj;
        }
        //note:whether L1C process this msg immediately or process it on targetFrame/targetSumframe
        //need to be determined
        msgBody->targetFrame = pLocalNodeInfo->radioFrame;
        msgBody->targetSubframe = pLocalNodeInfo->subframe+1;
        plLog(INF,"TA:%s:srf,rf,sf,target_rf,target_sf(%d,%d,%d,%d,%d),adjust ref_clk(%d)",__FUNCTION__,get_l1c_superframe(),
                 get_l1c_sfn(),get_l1c_sf(),msgBody->targetFrame,msgBody->targetSubframe,msgBody->timeAdjust);
        extern bool test_switch;
        ps_SendMsg(NW_TASK_ID, NW_L1C_TA_ADJUST_IND, test_switch == true ? NW_TEST_TASK_ID:L1C_TASK_ID, (u32*)msgBody, sizeof(NW_L1C_TA_ADJUST_IND_MSG_S));
      }else{
        pLocalNodeInfo->updateRefClkEn = 0;   //send message unsuccessfully, not update Reference clock
        ret = 0;
      }

    }else{
      ret = 0;
    }       
    return  ret;
}


/**
  ****************************************************************************************
  * @brief update receive window offset of all 1hop neighbor nodes when node has selected
  *        father node
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   (1) this function is called when subframe = 7 and nw layer status is in NW_W_BEACON
  *             and father node has been selected, the judgement of the call time is in this function
  *         (2) when select father node, must call update_ReferenceClock_selectFatherNode first ,
  *            then call this function
  *         
  ****************************************************************************************
  */
void update_rcvWindow_selectFatherNode()
{
    neighborList_t*  pNeighborList;
    localNodeInfos_t *pLocalNodeInfo;
    u32              nListFor1hopMap;
    s16              rxWinAdj;
    u8               subframe;
    BOOL             updateRefClockEn;
    pNeighborList = get_neighbour_list();

    /******************Protect read and write conflicts start*************************/
#ifdef WR_PROTECT    
    osalSemPend(&nodeInfosBaseSem);
#endif

    pLocalNodeInfo = get_local_node_infos();
    subframe       = pLocalNodeInfo->subframe;
    updateRefClockEn = pLocalNodeInfo->updateRefClkEn;

    //judge whether current occation can update receive window offset of 1hop neighbors
    if((subframe == UPDATE_SUBFRAME) && (updateRefClockEn))
    {
      //map for 1hop neighbor node
      nListFor1hopMap = pNeighborList->nListFor1HopMap;

      rxWinAdj       = -pLocalNodeInfo->txTaAdj;  //note: reference clock advanced, receive window delay

      for(int i = 0; i < MAX_NODE_NUM; i++){
        
        if((nListFor1hopMap & (1 << i)))   //note: node i+1 is in 1Hop neighbor list
        {
          //update receive window for node whose id is i+1
          update1hopNodeRxWinStart(i+1,rxWinAdj);
          plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),nodeId,AdjVal(%d,%d)",__FUNCTION__,get_l1c_superframe(),
              get_l1c_sfn(),get_l1c_sf(),i+1,rxWinAdj);

        }
      }
      
      //clear update flag 
      pLocalNodeInfo->updateRefClkEn = 0;   
    }

#ifdef WR_PROTECT             
    osalSemPost(&nodeInfosBaseSem);
#endif
    /*******************Protect read and write conflicts end****************************/ 
}

/**
  ****************************************************************************************
  * @brief update receive window offset of all 1hop neighbor nodes when reach the moment of 
  *        global system clock adjustment
  *        
  * @param[in] void
  *
  * @return void
  * 
  * @note   (1) this function is called when subframe = 7 and current frame is the time to adjust
  *             global system clk, the judgement of the call time is in this function
  *         
  ****************************************************************************************
  */
void update_rcvWindow_globalSysClkAdj()
{
    neighborList_t*  pNeighborList;
    nNodefor1Hop_t*  pNodefor1Hop;
    localNodeInfos_t *pLocalNodeInfo;
    u32              nListFor1hopMap;
    s16              txTaAdjLocalNode;
    s16              txTaAdjNeighbor;
    u8               subframe;
    BOOL             updateRefClkEn;
    pNeighborList = get_neighbour_list();

    /******************Protect read and write conflicts start*************************/
#ifdef WR_PROTECT    
    osalSemPend(&nodeInfosBaseSem);
#endif

    pLocalNodeInfo = get_local_node_infos();
    subframe       = pLocalNodeInfo->subframe;
    updateRefClkEn = pLocalNodeInfo->updateRefClkEn;

    //judge whether current frame is the time to adjust global system clock
    if((subframe == UPDATE_SUBFRAME) && (updateRefClkEn))
    {
      //map for 1hop neighbor node
      nListFor1hopMap = pNeighborList->nListFor1HopMap;

      txTaAdjLocalNode  = pLocalNodeInfo->txTaAdj;  //note: reference clock advanced, receive window delay

      for(int i = 0; i < MAX_NODE_NUM; i++){
        
        if((nListFor1hopMap & (1 << i)))   //note: node i+1 is in 1Hop neighbor list
        {
          //update receive window for node whose id is i+1
          pNodefor1Hop    = &pNeighborList->node1Hop[i];
          txTaAdjNeighbor = pNodefor1Hop->txTaAdj;

          //[PS_SYNC!!!]comment due to not supporting parallel DL_TPU&RX_TPU(RX_TPU not work when DL_TPU working)) 
          //pNodefor1Hop->rxWinStart += txTaAdjLocalNode - txTaAdjNeighbor;

          //update dealyN2L
          pNodefor1Hop->delayN2L = pNodefor1Hop->rxWinStart;
          get_neighbour_list()->flagDelayN2L |= (1<<i);
          plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),nodeId,AdjVal,rxWinStart(%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
               get_l1c_sfn(),get_l1c_sf(),i+1,txTaAdjLocalNode - txTaAdjNeighbor,pNodefor1Hop->rxWinStart);
        }
      }
      
      //clear update flag 
      pLocalNodeInfo->updateRefClkEn = 0;
      //update txTaAdj of local node and flagXN2L of one hop neighbor list
      pLocalNodeInfo->txTaAdj = 0;
      pNeighborList->flagXN2L = 0;
    }

#ifdef WR_PROTECT             
    osalSemPost(&nodeInfosBaseSem);
#endif
    /*******************Protect read and write conflicts end****************************/ 
}


/**
  ****************************************************************************************
  * @brief update reference clock when reach to the adjust moment of golbal system clock 
  *        
  * @param[in] void
  *
  * @return BOOL   1：send NW_L1C_TA_ADJUST_IND_MSG_S message successfully  0:unsucessful
  * 
  * @note   only allowed to be call when subframe is equall to 7
  * 
  ****************************************************************************************
  */
 BOOL update_ReferenceClock_globalSysClkAdj()
{

    localNodeInfos_t *pLocalNodeInfo;
    BOOL ret = 1;
    //msg_head_struct_t msg = {0};

    pLocalNodeInfo = get_local_node_infos();

    plLog(INF,"nw_st = %d,updateRefClkEn = %d",get_nw_ra_state(),pLocalNodeInfo->updateRefClkEn);
    //is DL_SYNC status
    if(isNwInDLsyncStatus()) {
      //MSG2 message has received in this frame or father node selection happened in this frame
      //NW_L1C_TA_ADJUST_IND message has send
      if(pLocalNodeInfo->updateRefClkEn){
        return ret;
      }
    }

    pLocalNodeInfo = get_local_node_infos();
    pLocalNodeInfo->updateRefClkEn = 1;   //note: add this parameter to localNodeInfos_t structure
    
    //generate NW_L1C_TA_ADJUST_IND message and send it to L1C
    NW_L1C_TA_ADJUST_IND_MSG_S *msgBody = TX_NULL;
	if(TX_SUCCESS == osalBlockGetApi((void**)&msgBody, MSG_BLOCK, sizeof(NW_L1C_TA_ADJUST_IND_MSG_S), 0, __func__, __LINE__))
	{
      //msgBody->timeAdjust = pLocalNodeInfo->txTaAdj;
      if(pLocalNodeInfo->txTaAdj == 1){//[PS_SYNC!!! HW WR,not support value 1 to cause SF confusion]
        msgBody->timeAdjust =  0;
      }
      else{
        msgBody->timeAdjust = pLocalNodeInfo->txTaAdj;
      }

      //note:whether L1C process this msg immediately or process it on targetFrame/targetSumframe
      //need to be determined
      msgBody->targetFrame = pLocalNodeInfo->radioFrame;
      msgBody->targetSubframe = pLocalNodeInfo->subframe+1;
      plLog(INF,"TA:%s:srf,rf,sf,target_rf,target_sf(%d,%d,%d,%d,%d),adjust ref_clk(%d)",__FUNCTION__,get_l1c_superframe(),
               get_l1c_sfn(),get_l1c_sf(),msgBody->targetFrame,msgBody->targetSubframe,msgBody->timeAdjust);
      ps_SendMsg(NW_TASK_ID, NW_L1C_TA_ADJUST_IND, L1C_TASK_ID, (u32*)msgBody, sizeof(NW_L1C_TA_ADJUST_IND_MSG_S));
    }else{
      pLocalNodeInfo->updateRefClkEn = 0;   //send message unsuccessfully, not update Reference clock
      ret = 0;
    }
    return  ret;
}


/**
  ****************************************************************************************
  * @brief calculate system clock error X of 1 hop neighbor relative to that of local node
  *        when receive beacon frame of 1 hop neighbor
  *        
  * @param[in] u8  nodeId              nodeId of 1 hop neighbor.
  * @param[in] u32 flagDelayN2L        dalyN2L valid flag.
  *
  * @return void
  * 
  * @note   called by beacon_received, and must be called after beacon_received function have
  *         updated delayL2N parameter of 1 hop neighbor
  ****************************************************************************************
  */
 void calc_sysClkErrX_rcvBeacon(u8 nodeId, u32 flagDelayN2L)
 {
    u8 myNodeId;
    neighborList_t*  pNeighborList;
    nNodefor1Hop_t*  pNodefor1Hop;
    s16              delayL2N;
    s16              delayN2L;
    s16              sysClkErrX;

    myNodeId      = get_own_node_id();
    pNeighborList = get_neighbour_list();

    //DelayN2L of nodeId is new
    if(flagDelayN2L & (1L << (myNodeId-1))){

      //get delayL2N from 1 hop neighbor
      //note: need beacon_received function first update this pamameter 
      pNodefor1Hop = &pNeighborList->node1Hop[nodeId-1];
      delayL2N     = pNodefor1Hop->delayL2N;   //note :delayL2N should be define to S16

      //assume that L1C_NW_MEASURE_REPORT message is processed before beacon receive
      delayN2L     = pNodefor1Hop->delayN2L;
      
      //
      sysClkErrX   = (s16)((delayN2L - delayL2N)/2);
      plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),nodeId,myNodeId,delayL2N,delayN2L,sysClkErrX(%d,%d,%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
            get_l1c_sfn(),get_l1c_sf(),nodeId,myNodeId,delayL2N,delayN2L,sysClkErrX);


      //update xN2L 
      pNodefor1Hop->xN2L = sysClkErrX;
      pNeighborList->flagXN2L |= (1L << (nodeId-1));

    }
 }

/**
  ****************************************************************************************
  * @brief update adjustment amount of reference clock when receive beacon from father node
  *        
  * @param[in] u8  nodeId              Id of the node who send the beacon.
  * @param[in] u32 flagXN2L            dalyN2L valid flag of beacon received
  * @param[in] s16 txTaAdj             txTaAdj of node whoes id is nodeId.
  *
  * @return void
  * 
  * @note   called by beacon_received, and must be called after beacon_received function have
  *         updated XL2N parameter of 1 hop neighbor
  ****************************************************************************************
  */
 void update_TxTaAdj_rcvBeacon(u8 nodeId, u32 flagXN2L, s16 txTaAdj)
 {
    u8 nodeIdOfFather;
    //u8 myNodeId;
    s16 txTaAdjOfMyNode;
    s16 XL2N;
    localNodeInfos_t *pLocalNodeInfo;
    neighborList_t*  pNeighborList;
    nNodefor1Hop_t*  pNodefor1Hop;
    u8 myNodeId = get_own_node_id();

    pLocalNodeInfo = get_local_node_infos();
    nodeIdOfFather = pLocalNodeInfo->fatherNodeId;
    //myNodeId       = get_own_node_id();
    pNeighborList  = get_neighbour_list();

    plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),fatherNodeId,nodeId,flagXN2L,txTaAdj(%d,%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
         get_l1c_sfn(),get_l1c_sf(),nodeIdOfFather,nodeId, flagXN2L,txTaAdj);
    //only process beacon from father node
    if(nodeId == nodeIdOfFather){

      //only update when XN2L is new
      if(flagXN2L & (1L << (myNodeId - 1))){
      
        //get XL2N from 1 hop neighbor
        //note: beacon_received function must be update this parameter firstly 
        pNodefor1Hop = &pNeighborList->node1Hop[nodeId-1];
        XL2N         = pNodefor1Hop->xL2N;   //note :XL2N should be define to S16

        txTaAdjOfMyNode = txTaAdj + XL2N;

        //update txTaAdj of local node
        pLocalNodeInfo->txTaAdj = txTaAdjOfMyNode;
        plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),fatherNodeId,txTaAdj,XL2N,XN2L,txTaAdjOfMyNode(%d,%d,%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
             get_l1c_sfn(),get_l1c_sf(),nodeId,txTaAdj, XL2N,pNodefor1Hop->xN2L,txTaAdjOfMyNode);
      }
    }

 }

#ifdef __cplusplus
}
#endif
