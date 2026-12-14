/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include <math.h>
#include "node_infos_base.h"
//#include "ps_sw_config.h"
#include "nw_network_timing_util.h"
#include "nw_access.h"
#include "pl_log.h"
#include "l1c_common.h"
#include "nw_sf_scheduler.h"
#include "pl_log.h"


#ifdef __cplusplus
extern "C" {
#endif

#undef THIS_MODULE
#define THIS_MODULE MODULE_NW

u16 nextSuperFrameAdj;          //superframe value of next system clk updation time
u8  nextRadioFrameAdj;          //raidoframe value of next system clk updation time

u16 superFrameOfUpdatePeriod;    //supperframe value of revised system clk updation period
u8  radioFrameOfUpdatePeriod;    //radioframe value of revised system clk updation period


#define SUBFRAME_OF_SYSCLK_ADJ  3
#define ADJPERIOD_SUPERFRAME    29
#define ADJPERIOD_RADIOFRAME    3
#define ADJPERIOD_TOTALFRAME    (ADJPERIOD_SUPERFRAME*MAX_NODE_NUM+ADJPERIOD_RADIOFRAME)
#define REVISE_RATIO            0.9
#define MAX_SUPERFRAME_ADJ      (1<<12)

extern void nw_get_sf_schdl_infos_dyn(u8 sfIdx,u8 rfIdx,u16 supfIdx, sf_schdl_t* sf_schdl);
/**
  ****************************************************************************************
  * @brief judge nodeID validation  
  *        
  * @param[in] nodeId               u16
  *
  * @return BOOL
  * 
  ****************************************************************************************
  */
   _NO_INSTRUMENT_   BOOL isNodeIdValid(u8 nodeId)
{
   return (nodeId > 0) && (nodeId <= MAX_NODE_NUM);
}

/**
  ****************************************************************************************
  * @brief add nodeId to 1hop neighbor list and update rxWinStart parameter for this node
  *        
  * @param[in] nodeId               u8  : node id
  * @param[in] rxWinStart           s16 : rx window offset relative to refrence clock
  *
  * @return BOOL
  * 
  * @note  read and write confilct of nodeinfobase structure is not processed here
  *        need to protect outside
  * 
  ****************************************************************************************
  */
void add1hopNodeRxWinStart(u8 nodeId,s16 rxWinStart, s8 rssi)
{
    neighborList_t*  pNeighborList;
    nNodefor1Hop_t*  pNodefor1Hop;

    pNeighborList = get_neighbour_list();

    //nodeId add in 1hop neighbor list
    pNeighborList->nListFor1HopMap |= (1L << (nodeId - 1));

    //update rxWinStart
    pNodefor1Hop = &pNeighborList->node1Hop[nodeId-1];
    pNodefor1Hop->rxWinStart = rxWinStart;  //note,rxWinStart in nNodefor1Hop structure is u16,need to modify
    pNodefor1Hop->rssiN2L = rssi;

    //update dealyN2L
    pNodefor1Hop->delayN2L = pNodefor1Hop->rxWinStart;
    get_neighbour_list()->flagDelayN2L |= (1<<(nodeId-1));
}


/**
  ****************************************************************************************
  * @brief update rxWinStart parameter for the node whose id equal to nodeId
  *        
  * @param[in] nodeId            u8   : node ID
  * @param[in] rxWinAdj          s16  : adjustment amount of receiver window
  *
  * @return BOOL
  * 
  * @note  read and write confilct of nodeinfobase structure is not processed here
  *        need to protect outside
  * 
  ****************************************************************************************
  */
void update1hopNodeRxWinStart(u8 nodeId,s16 rxWinAdj)
{
    neighborList_t*  pNeighborList;
    nNodefor1Hop_t*  pNodefor1Hop;

    pNeighborList = get_neighbour_list();

    //if nodeId is in 1hop neighbor list
    if((pNeighborList->nListFor1HopMap) | (1 << (nodeId-1))){

        //
        pNodefor1Hop = &pNeighborList->node1Hop[nodeId-1];

        //update rxWinStart
        //note: rxWinAdj represent delay amount of receive window
        pNodefor1Hop->rxWinStart -= rxWinAdj;

        //update dealyN2L
        pNodefor1Hop->delayN2L = pNodefor1Hop->rxWinStart;
        get_neighbour_list()->flagDelayN2L |= (1<<(nodeId-1));
    }

}

/**
  ****************************************************************************************
  * @brief update rxWinStart parameter and dealyN2L for the node whose id equal to nodeId
  *        
  * @param[in] nodeId            u8   : node ID
  * @param[in] rxWinAdj          s16  : adjustment amount of receiver window
  *
  * @return BOOL
  * 
  * @note  read and write confilct of nodeinfobase structure is not processed here
  *        need to protect outside
  * 
  ****************************************************************************************
  */
void update1hopNodeRxWinAndDelayN2L(u8 nodeId,s16 rxWinAdj)
{
    neighborList_t*  pNeighborList;
    nNodefor1Hop_t*  pNodefor1Hop;

    pNeighborList = get_neighbour_list();

    //if nodeId is in 1hop neighbor list
    if((pNeighborList->nListFor1HopMap) | (1 << (nodeId-1))){

        //
        pNodefor1Hop = &pNeighborList->node1Hop[nodeId-1];

        //update rxWinStart
        //note: rxWinAdj represent delay amount of receive window
        pNodefor1Hop->rxWinStart -= rxWinAdj; 

        //update dealyN2L
        pNodefor1Hop->delayN2L = pNodefor1Hop->rxWinStart;
        pNeighborList->flagDelayN2L |= (1<<(nodeId-1));
    }

}

/**
  ****************************************************************************************
  * @brief judge whether network layer status is DL_SYNC
  *        
  * @param[in] void
  *
  * @return BOOL  : 1. IN DL_SYNC status  0. not in DL_SYNC status
  * 
  * @note  
  * 
  ****************************************************************************************
  */
   _NO_INSTRUMENT_   BOOL isNwInDLsyncStatus()
 {
    
    int status;
    status = get_nw_ra_state();
    return ((status < NW_BE_RUNNING) && (status > NW_W_BEACON));
 }

/**
  ****************************************************************************************
  * @brief judge whether network layer status is in WAIT_MSG2 status
  *        
  * @param[in] void
  *
  * @return BOOL  : 1. IN WAIT_MSG2 status  0. not in WAIT_MSG2C status
  * 
  * @note  
  * 
  ****************************************************************************************
  */
 BOOL isNwInWaitMsg2Status()
 {
    int status;
    status = get_nw_ra_state();
    return ((status == NW_W_JOIN_IN_NW_CNF) || (status == NW_W_UPDATE_RECV_WIN_MSG2));
 }

/**
  ****************************************************************************************
  * @brief judge whether current frame need to adjust the system clock
  *        
  * @param[in] void
  *
  * @return BOOL  : 1. YES 0. NO
  * 
  * @note  
  * 
  *****************************************************************************************
*/
BOOL isNwSysClkAdjFrame()
{
  u16 superFrame;
  u8  radioFrame;
  //u8  subframe;
  localNodeInfos_t *pLocalNodeInfos;

  //get current superFrame/radioFrame/subFrame
  pLocalNodeInfos = get_local_node_infos();
  superFrame = pLocalNodeInfos->superFrame;
  radioFrame = pLocalNodeInfos->radioFrame;
  //subframe   = pLocalNodeInfos->subframe;

  return ((superFrame == nextSuperFrameAdj) && (radioFrame == nextRadioFrameAdj));
}

/**
  ****************************************************************************************
  * @brief calculate the next adjustment moment of system clock
  *        
  * @param[in] void
  *
  * @return    void
  * 
  * @note  
  * 
  *****************************************************************************************
*/
void calcNextMomentOfSysClkAdj(u8 statFlag)
{
  u16 superFrame;
  u8  radioFrame;
  u32 totalFrameCnt;
  u32 totalFrameOfUpdatePeriod;
  u32 n;
  localNodeInfos_t *pLocalNodeInfos;

  //get current superFrame/radioFrame/subFrame
  pLocalNodeInfos = get_local_node_infos();
  superFrame = pLocalNodeInfos->superFrame;
  radioFrame = pLocalNodeInfos->radioFrame;

  //
  totalFrameCnt = superFrame*MAX_NODE_NUM + radioFrame + 1;
  totalFrameOfUpdatePeriod = superFrameOfUpdatePeriod * MAX_NODE_NUM + radioFrameOfUpdatePeriod;

 // if (totalFrameOfUpdatePeriod != 0)
      n = (u32)(totalFrameCnt / totalFrameOfUpdatePeriod) + 1;
 // else
 //     n = 1;
  
  //calculate next update moment
  plLog(INF,"calcNextMoment-first,nSuperFrameAdj = %d,RadioFrmAdj = %d,cond1=%d,cond2=%d\n",nextSuperFrameAdj,nextRadioFrameAdj,totalFrameOfUpdatePeriod * n,MAX_SUPERFRAME_ADJ * MAX_NODE_NUM);
  if (totalFrameOfUpdatePeriod * n < MAX_SUPERFRAME_ADJ * MAX_NODE_NUM) {
      nextSuperFrameAdj = ((u32)((totalFrameOfUpdatePeriod * n) / MAX_NODE_NUM));
      nextRadioFrameAdj = totalFrameOfUpdatePeriod * n - nextSuperFrameAdj * MAX_NODE_NUM;
      
      plLog(INF,"calcNextMoment-2nd,nSuperFrameAdj = %d,RadioFrmAdj = %d\n",nextSuperFrameAdj,nextRadioFrameAdj); 
      if(statFlag==1){  
        int superFlag = 1; 
        int loopJumpCnt = 0;  
        //insure next sf0 is Rx behavior for in-sync state
        sf_schdl_t sf_type = {0};
        u8 subframe_zero = 0;
        u8 frame_next = 0;
        u8 subframe_c_n = 0;   
        while (1){
          frame_next = (nextRadioFrameAdj+1)%32;
          subframe_c_n = nextSuperFrameAdj+((nextRadioFrameAdj%32)==31);   
          plLog(INF,"calcNextMoment-3rd,nSuperFrameAdj = %d,RadioFrmAdj = %d\n",nextSuperFrameAdj,nextRadioFrameAdj);
          //nw_get_sf_schdl_infos_with_interfer_opt(subframe_zero, frame_next, subframe_c_n, &sf_type);
          if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
          {
            nw_get_sf_schdl_infos(subframe_zero, frame_next ,&sf_type);
          }
          else
          {
            #ifdef DYN_SF_SCHDL
              nw_get_sf_schdl_infos_dyn(subframe_zero, frame_next, subframe_c_n, &sf_type);
            #else
            #ifndef RAND_M_SF_ALLOC
              nw_get_sf_schdl_infos_with_interfer(subframe_zero, frame_next, subframe_c_n, &sf_type);
            #else
              nw_get_sf_schdl_infos_with_interfer_opt(subframe_zero, frame_next, subframe_c_n, &sf_type);
            #endif
            #endif
          }          

          plLog(INF,"calcNextMoment-4th(nSupFrmnxt,nRaFrmnxt,action) = ( %d, %d, %d) \n",nextSuperFrameAdj+((nextRadioFrameAdj%32)==31),(nextRadioFrameAdj+1)%32,sf_type.action);                      
          
          if((sf_type.action == SF_RX_DATA) || (sf_type.action == SF_RX_BEACON)){         
             break;
          }else{
            if((superFlag==1)&&(((nextRadioFrameAdj)%32)==31)){
              nextSuperFrameAdj = nextSuperFrameAdj+1;//superframe +1, once pass frame 31 after mod(Superframe boundary)  
              superFlag = 0;
            }
            nextRadioFrameAdj  = nextRadioFrameAdj+1;//forward 1 frame, insure/check next frame's SF0 
            loopJumpCnt = loopJumpCnt+1;
          }
          if(loopJumpCnt>31){
            plLog(ERR,"calcNextMoment-loopJumpCnt exceed 1 superFrame!!!,loopJumpCnt = ( %d) \n",loopJumpCnt);                      
            break;
          }
        }
      }
          
  }else{
      nextSuperFrameAdj = 0;
      nextRadioFrameAdj = 1;//[PS_SYNC!!!]avoid superframe boundary,otherwise,issue happened when calling " nw_get_sf_schdl_infos..."

      plLog(INF,"calcNextelse-2nd-else,nSuperFrameAdj = %d,RadioFrmAdj = %d\n",nextSuperFrameAdj,nextRadioFrameAdj); 
      if(statFlag==1){ 
        int superFlag = 1; 
        int loopJumpCnt = 0;   
        //insure next sf0 is Rx behavior for in-sync state
        sf_schdl_t sf_type = {0};
        u8 subframe_zero = 0;
        u8 frame_next = 0;
        u8 subframe_c_n = 0;   
        while (1){
          frame_next = (nextRadioFrameAdj+1)%32;
          subframe_c_n = nextSuperFrameAdj+((nextRadioFrameAdj%32)==31); 
          plLog(INF,"calcNextelse-3rd,nSuperFrameAdj = %d,RadioFrmAdj = %d\n",nextSuperFrameAdj,nextRadioFrameAdj);
          //nw_get_sf_schdl_infos_with_interfer_opt(subframe_zero, frame_next, subframe_c_n, &sf_type); 
          if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
          {
            nw_get_sf_schdl_infos(subframe_zero, frame_next ,&sf_type);
          }
          else
          {
            #ifdef DYN_SF_SCHDL
              nw_get_sf_schdl_infos_dyn(subframe_zero, frame_next, subframe_c_n, &sf_type);
            #else
            #ifndef RAND_M_SF_ALLOC
              nw_get_sf_schdl_infos_with_interfer(subframe_zero, frame_next, subframe_c_n, &sf_type);
            #else
              nw_get_sf_schdl_infos_with_interfer_opt(subframe_zero, frame_next, subframe_c_n, &sf_type);
            #endif
            #endif
          } 

          plLog(INF,"calcNextelse-4th(nSupFrmnxt,nRaFrmnxt,action) = ( %d, %d, %d) \n",nextSuperFrameAdj+((nextRadioFrameAdj%32)==31),(nextRadioFrameAdj+1)%32,sf_type.action);                      
          
          if((sf_type.action == SF_RX_DATA) || (sf_type.action == SF_RX_BEACON)){         
             break;
          }else{
            if((superFlag==1)&&(((nextRadioFrameAdj)%32)==31)){
              nextSuperFrameAdj = nextSuperFrameAdj+1;//superframe +1, once pass frame 31 after mod(Superframe boundary)  
              superFlag = 0;
            }
            nextRadioFrameAdj  = nextRadioFrameAdj+1;//forward 1 frame, insure/check next frame's SF0 
            loopJumpCnt = loopJumpCnt+1;
          }
          if(loopJumpCnt>31){
            plLog(ERR,"calcNextMoment-else-loopJumpCnt exceed 1 superFrame!!!,loopJumpCnt = ( %d) \n",loopJumpCnt);                      
            break;
          }
          
        }
      }
      //plLog(INF,"calcNextelse-4th,nSuperFrameAdj = %d,RadioFrmAdj = %d\n",nextSuperFrameAdj,nextRadioFrameAdj);
  }
  plLog(INF,"calcNextMomentOfSysClkAdj,nSuperFrameAdj = %d,RadioFrmAdj = %d\n",nextSuperFrameAdj,nextRadioFrameAdj);
}


/**
  ****************************************************************************************
  * @brief revise the update period of system clk to ensure 2^16 superframe contain multiple
  *        of update period of system clk and need to be the max value which is less than the
  *        setting value but meet the condition mentioned above
  *        
  * @param[in] void
  *
  * @return    void
  * 
  * @note  called in initialization
  * 
  *****************************************************************************************
*/
void reviseSysClkUpdatePeriod()
{
  u32 totalFrameOfUpdatePeriod;

  superFrameOfUpdatePeriod = ADJPERIOD_SUPERFRAME;
  radioFrameOfUpdatePeriod = ADJPERIOD_RADIOFRAME;

  //initial value of update period      unit:frame
  totalFrameOfUpdatePeriod = superFrameOfUpdatePeriod * MAX_NODE_NUM + radioFrameOfUpdatePeriod;

  //revise update period
  while((MAX_SUPERFRAME_ADJ *MAX_FRAME_NUM)%(totalFrameOfUpdatePeriod) < (u32)(totalFrameOfUpdatePeriod * REVISE_RATIO)) {
    totalFrameOfUpdatePeriod -= 1;
  }
  
  //translate to superfame and frame format
  superFrameOfUpdatePeriod = (u16) (totalFrameOfUpdatePeriod/MAX_NODE_NUM);
  radioFrameOfUpdatePeriod = (u8) (totalFrameOfUpdatePeriod - superFrameOfUpdatePeriod*MAX_NODE_NUM);

  plLog(INF,"systme clk update period,superframe = %d,radioframe = %d\n",superFrameOfUpdatePeriod,radioFrameOfUpdatePeriod);
}

/**
  ****************************************************************************************
  * @brief  get system clk updation period
  *        
  * @param[in]  pSuperFrame   u16*  
  * @param[in]  pRadioFrame   u8* 
  *
  * @return    void
  * 
  * @note  
  * 
  *****************************************************************************************
*/
  _NO_INSTRUMENT_  
void getSysClkUpdatePeriod(u16 *pSuperFrame, u8 *pRadioFrame)
{
  *pSuperFrame = superFrameOfUpdatePeriod;
  *pRadioFrame = radioFrameOfUpdatePeriod;
}

/**
  ****************************************************************************************
  * @brief  get next system clk update moment
  *        
  * @param[in]  pSuperFrame   u16*  
  * @param[in]  pRadioFrame   u8* 
  *
  * @return    void
  * 
  * @note  
  * 
  *****************************************************************************************
  */
    _NO_INSTRUMENT_  
void getNextMomentOfSysClkAdj(u16 *pSuperFrame, u8 *pRadioFrame)
{
  *pSuperFrame = nextSuperFrameAdj;
  *pRadioFrame = nextRadioFrameAdj;
}

#ifdef __cplusplus
}
#endif