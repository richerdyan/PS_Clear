/**
 ****************************************************************************************
 *
 * @file intf_dec_handle.c
 *
 * @brief implementation of inteference detection handle function.
 *
 * Copyright (C) Inspur Group. 2025-
 *
 ****************************************************************************************
 */
#include "intf_dec_handle.h"
#include "intf_param_infos.h"
#include "node_infos_base.h"
#include "psinterface.h"



#ifdef __cplusplus
extern "C" {
#endif

#define TRIG_CONDITION_1 0       //trigger condition 1
#define TRIG_CONDITION_2 1       //trigger condition 2
#define TRIG_CONDITION_3 2       //trigger condition 3
#define TRIG_CONDITION_4 3       //trigger condition 4

#define FRAME_TRIGPOINT_JUDGE    29   //frame number used to judge trigger condition
#define SUBFRAME_TRIGPOINT_JUDGE 2    //subframe number used to judge trigger condition

#define FRAME_INTFDEC_TRIGGER  29   //frame number used to trigger inteference detection
#define SUBFRAME_INTFDEC_TRIGGER 2    //subframe number used to trigger inteference detection

#define FRAME_INTFDEC_HANDOVER 31   //frame number used to trigger inteference handover
#define SUBFRAME_INTFDEC_HANDOVER 8    //subframe number used to trigger inteference handover

#define FRAME_INTFDEC_BEACON_UPDATE 31   //frame number used to update inteference decision in beacon
#define SUBFRAME_INTFDEC_BEACON_UPDATE 2    //subframe number used to update inteference decision in beacon


extern u8 get_l1c_sf(void);
extern u8 get_l1c_sfn(void);
extern u16 get_l1c_superframe(void);
//interference detection trigger flag
u8 trigIntfDecFlag = 0;  //External event-triggered interference decision flag
u8 trigIntfDecOvrFlag = 0; //interference decision trigger completion flag
u8 trigIntfDecRxHandoverFlag = 0; //status flag used for indicating whether rx should use new 
                                  //interference decision result
                                  //0-->1: when the first {31,4} subframe arrived after new interference decsion result has been received 
                                  //1-->2: when the first {31,8} subframe arrived after new interference decsion result has been received
                                  //2-->0: when the second {31,8} subframe arrived after new interference decsion result has been received
                                  //       and rx could use new interference decision result at this moment
u8 firstUseRxIntfDecCnt = 255;    // flag used for judging whether this is the first time using the new rx interference decision feedback result
                                  // 255-->0: when the first {31,8} subframe arrived after new interference decsion result has been received
                                  // 0  -->1: {31,0} arrived in next superframe
                                  // 1  -->255:The first subframe used for data receiving arrives in the next superframe.
u8 firstUseTxIntfDecCnt[MAX_NODE_NUM] ={0};  //flag used for judging whether this is the first time using the new tx interference decision result
                                             //included in the received beacon
                                             //0-->1: new tx interference decision result has been received
                                             //1-->2: when the first {31,4} subframe arrived after new tx interference decision result has been received
                                             //2-->0: The first subframe used for data transmission arrives in the next superframe.
u8 BeaconHasUptFlag[MAX_NODE_NUM] = { 0 };  //flag used for indicating whether interference decision 
                                            //carried by beacon has been updated

static u8 is_bigger_u6(u8 a, u8 b){
    if(a > b){
        return (a - b < (1 << 5) ? 1 : 0);
    }else{
        return (b - a < (1 << 5) ? 0 : 1);
    }
}


//judge trigger point of extern event
static u8 judge_trigPoint(u16 supFrmNo,u8 frmNo, u8 subFrmNo)
{
    intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();
    u8 idxOfIntfAdj = pIntfParamInfos->idxOfIntfAdj;
    u8 supFrmNoJug  = (u8)(supFrmNo & ((1 << (idxOfIntfAdj)) - 1));
    u8 intfDecPeriod = (1 << idxOfIntfAdj);  //interference detection period N
    if(idxOfIntfAdj == 0){
        return TRIG_CONDITION_4;
    }

    //trigger condition 1:{supFrmNo,frmN0,subFrmN0}>={N-2,29,2}
    if((supFrmNoJug >= (intfDecPeriod - 2)) && (frmNo >= FRAME_TRIGPOINT_JUDGE) 
          && (subFrmNo >= SUBFRAME_TRIGPOINT_JUDGE))  {
        return TRIG_CONDITION_1;
    }

    //trigger condition 2:{supFrmNo,frmN0,subFrmN0}<{N-2,29,2} && {frmN0,subFrmN0}>={29,2}
    if((frmNo >= FRAME_TRIGPOINT_JUDGE) && (subFrmNo >= SUBFRAME_TRIGPOINT_JUDGE)){
        return TRIG_CONDITION_2;
    }else{
        //trigger condition 2:{supFrmNo,frmN0,subFrmN0}<{N-2,29,2} && {frmN0,subFrmN0}<{29,2}
        return TRIG_CONDITION_3;
    }


}

/**
 ****************************************************************************************
 * @brief external event trigger inteference detection.
 *
 * @param[in] supFrmNo: super frame number.
 * @param[in] frmNo: frame number.
 * @param[in] subFrmNo: sub frame number.
 ****************************************************************************************
 */
void trig_intf_dec_extEvent(u16 supFrmNo,u8 frmNo, u8 subFrmNo)
{
    u8 trigPoint = judge_trigPoint(supFrmNo,frmNo,subFrmNo);
    if(trigPoint > TRIG_CONDITION_1){
        trigIntfDecFlag = 1;
#if defined(WIN32)
        plLog(ANTI_LOG_LOWLEVEL, "ANTI:trig_intf_dec_extEvent{%d,%d,%d}", supFrmNo, frmNo, subFrmNo);
#endif
    }
}

/**
 ****************************************************************************************
 * @brief handle function of interference detection feedback message
 *
 * @param[in] pMsgBody: point of interference decision feedback message body.
 * @param[in] 
 * @param[in] 
 ****************************************************************************************
 */
void intf_dec_feedback_handle(L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S* pMsgBody)
{
    u8 reasonCode = pMsgBody->reasonCode;
    u8 feedbackType = pMsgBody->feedbackType;
    if(reasonCode == 0){
        //store the feedback result
        intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();
        u8 myNodeId = get_own_node_id();
        //pIntfParamInfos->rxIntfUpNum++;
        if(feedbackType < 2){   //
            //update intf decsion result used in receiving immediately
            pIntfParamInfos->rxIntfDecRlt.bw = pMsgBody->bwSelected;
            pIntfParamInfos->rxIntfDecRlt.chan = pMsgBody->chanSelected;
            pIntfParamInfos->rxIntfDecRlt.mcs  = pMsgBody->mcs;
            memcpy(pIntfParamInfos->rxIntfDecRlt.prbMask,pMsgBody->prbMask,7);
            memcpy(pIntfParamInfos->dwellChanOrder,pMsgBody->dwellChanOrder,8); //only needed by slave node
            //update intf decsion result transmitted in beacon immediately
            pIntfParamInfos->beaconIntDecRlt.bw = pMsgBody->bwSelected;
            pIntfParamInfos->beaconIntDecRlt.chan = pMsgBody->chanSelected;
            pIntfParamInfos->beaconIntDecRlt.mcs  = pMsgBody->mcs;
            memcpy(pIntfParamInfos->beaconIntDecRlt.prbMask,pMsgBody->prbMask,7);
#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
            plLog(ANTI_LOG_HIGHLEVEL,"ANTI:intf_dec_feedback_handle: dwellChanOrder{%d,%d,%d,%d,%d,%d,%d,%d}",pMsgBody->dwellChanOrder[0],pMsgBody->dwellChanOrder[1],pMsgBody->dwellChanOrder[2],pMsgBody->dwellChanOrder[3],pMsgBody->dwellChanOrder[4],pMsgBody->dwellChanOrder[5],pMsgBody->dwellChanOrder[6],pMsgBody->dwellChanOrder[7]);
#endif
        }else{
            pIntfParamInfos->intfDecRltUptFlag[myNodeId-1] = 1;
            pIntfParamInfos->rxIntfDecRltUpt.bw = pMsgBody->bwSelected;
            pIntfParamInfos->rxIntfDecRltUpt.chan = pMsgBody->chanSelected;
            pIntfParamInfos->rxIntfDecRltUpt.mcs  = pMsgBody->mcs;
            memcpy(pIntfParamInfos->rxIntfDecRltUpt.prbMask,pMsgBody->prbMask,7);
        }
    }else{
        //feedback result invalid
        return;
    }
#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:intf_dec_feedback_handle(%d-%d-%d): reasonCode = %d, feedbackType = %d,bw = %d, chan = %d, mcs = %d",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),reasonCode,feedbackType,pMsgBody->bwSelected,pMsgBody->chanSelected,pMsgBody->mcs);
#endif

}

/**
 ****************************************************************************************
 * @brief handle function when receive beacon which include intf decision info from tx node
 *
 * @param[in] nodeId: node id.
 * @param[in] bw: bandwidth.
 * @param[in] chan: channel.
 * @param[in] mcs: mcs.
 * @param[in] pPrbMask: point of prb mask.
 ****************************************************************************************
 */
void intf_dec_beacon_handle(u8 nodeId,u8 bw,u8 chan,u8 mcs,u8* pPrbMask,u8 uptNum,u8 isUptNow)
{
    u8 myNodeId = get_own_node_id();
    if(nodeId < 0 || nodeId > MAX_NODE_NUM || nodeId == myNodeId){
        plLog(ERR,"ANTI:intf_dec_beacon_handle: nodeId %d is invalid",nodeId);
        return;
    }
    intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();
    u8 curUptNum = pIntfParamInfos->txIntfUpNum[nodeId-1];	
#if defined(WIN32)|| defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:intf_dec_beacon_handle(Before): nodeId = %d, bw = %d, chan = %d, mcs = %d, uptNum = %d,curUptNum = %d",nodeId,bw,chan,mcs,uptNum,curUptNum);
#endif
    if(isUptNow){
        pIntfParamInfos->intfDecRltUptFlag[nodeId-1] = 0;
        pIntfParamInfos->txIntfDecRlt[nodeId-1].bw = bw;
        pIntfParamInfos->txIntfDecRlt[nodeId-1].chan = chan;
        pIntfParamInfos->txIntfDecRlt[nodeId-1].mcs  = mcs;
        memcpy(pIntfParamInfos->txIntfDecRlt[nodeId-1].prbMask,pPrbMask,7);
        pIntfParamInfos->txIntfUpNum[nodeId-1] = uptNum;
    }else{
        if(is_bigger_u6(uptNum,curUptNum)){
            pIntfParamInfos->intfDecRltUptFlag[nodeId-1] = 1;
            pIntfParamInfos->txIntfDecRltUpt[nodeId-1].bw = bw;
            pIntfParamInfos->txIntfDecRltUpt[nodeId-1].chan = chan;
            pIntfParamInfos->txIntfDecRltUpt[nodeId-1].mcs  = mcs;
            memcpy(pIntfParamInfos->txIntfDecRltUpt[nodeId-1].prbMask,pPrbMask,7);
            firstUseTxIntfDecCnt[nodeId-1] = 1;
            pIntfParamInfos->txIntfUpNum[nodeId-1] = uptNum;
#if defined(WIN32)|| defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:intf_dec_beacon_handle(After)(%d-%d-%d): nodeId = %d, bw = %d, chan = %d, mcs = %d, uptNum = %d,curUptNum = %d",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),nodeId,bw,chan,mcs,uptNum,pIntfParamInfos->txIntfUpNum[nodeId-1]);
#endif
        }
    }    
}

/**
 ****************************************************************************************
 * @brief handle function when receive join request message which include intf decision info from tx node
 *
 * @param[in] nodeId: node id.
 * @param[in] bw: bandwidth.
 * @param[in] chan: channel.
 * @param[in] mcs: mcs.
 * @param[in] pPrbMask: point of prb mask.
 ****************************************************************************************
 */
void intf_dec_joinNwReq_handle(u8 nodeId,u8 bw,u8 chan,u8 mcs,u8* pPrbMask)
{
    u8 myNodeId = get_own_node_id();
    if(nodeId < 0 || nodeId > MAX_NODE_NUM || nodeId == myNodeId){
        plLog(ERR,"intf_dec_beacon_handle: nodeId %d is invalid",nodeId);
        return;
    }
    intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();
    pIntfParamInfos->txIntfDecRlt[nodeId-1].bw = bw;
    pIntfParamInfos->txIntfDecRlt[nodeId-1].chan = chan;
    pIntfParamInfos->txIntfDecRlt[nodeId-1].mcs  = mcs;
    memcpy(pIntfParamInfos->txIntfDecRlt[nodeId-1].prbMask,pPrbMask,7);
    pIntfParamInfos->txIntfUpNum[nodeId-1] = 0;
#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:intf_dec_joinNwReq_handle: nodeId = %d, bw = %d, chan = %d, mcs = %d, txUpNum = %d",nodeId,bw,chan,mcs,pIntfParamInfos->txIntfUpNum[nodeId-1]);

#endif
}

/**
 ****************************************************************************************
 * @brief intf decision handle function trigger by every subframe
 *
 * @param[in] supFrmNo: super frame number.
 * @param[in] frmNo: frame number.
 * @param[in] subFrmNo: sub frame number.
 ****************************************************************************************
 */
void intf_dec_timeTrig_handle(u16 supFrmNo,u8 frmNo, u8 subFrmNo)
{
    u8 myNodeId;
    u8 intfDecFeedbackFlag;
    intfParamInfos_t* pIntfParamInfos = get_intf_param_infos();
    u8 idxOfIntfAdj = pIntfParamInfos->idxOfIntfAdj;
    u8 supFrmNoJug  = (u8)(supFrmNo & ((1 << (idxOfIntfAdj)) - 1));
    u8 intfDecPeriod = (1<<idxOfIntfAdj);  //interference detection period N
    int i;
    if(idxOfIntfAdj == 0){
        //plLog(ERR,"ANTI:intf_dec_timeTrig_handle: idxOfIntfAdj is 0");
        return;
    }

    //{~,29,2}  trigger inteference detection
    if((frmNo == FRAME_INTFDEC_TRIGGER) && (subFrmNo == SUBFRAME_INTFDEC_TRIGGER)){
        //{N-2,29,2}
        if(supFrmNoJug == intfDecPeriod - 2){            
            if(trigIntfDecOvrFlag == 1){  //{N-2,29,2} && has trigged inteference detection
#if defined(WIN32)
                plLog(ANTI_LOG_LOWLEVEL,"ANTI:intf_dec_timeTrig_handle{N-2,29,2}: extern event has trigerred intf dect");
#endif                
                return;
            }
        }else{
            if(trigIntfDecFlag == 0){    //{not N-2,29,2} && no ext event has inteference detection
#if defined(WIN32)
                plLog(ANTI_LOG_LOWLEVEL,"ANTI:intf_dec_timeTrig_handle{not N-2,29,2}: no extern event has trigerred intf dect");
#endif  
                return;
            }
        }

        //{N-2,29,2} || {not N-2,29,2} && has ext event trigged inteference detection
        int status = ps_SendMsg(NW_TASK_ID, NW_L1C_GET_INTF_DECISION, L1C_TASK_ID, NULL, 0);
        if(status != 0){
            plLog(ERR,"ANTI:intf_dec_timeTrig_handle: ps_SendMsg NW_L1C_GET_INTF_DECISION failed");
            return;
        }    
        trigIntfDecOvrFlag = 1;
        trigIntfDecFlag = 0;
#if defined(WIN32)|| defined(ANTI_DEC_DEBUG)
            plLog(ANTI_LOG_HIGHLEVEL,"ANTI:intf_dec_timeTrig_handle{~,29,2}(%d-%d-%d): triger intf dect",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf());
#endif  
        return;
    }
    //{~,31,4}  trigger inteference decision update in beacon
    if((frmNo == FRAME_INTFDEC_BEACON_UPDATE) && (subFrmNo == SUBFRAME_INTFDEC_BEACON_UPDATE)){
        myNodeId = get_own_node_id();
        intfDecFeedbackFlag = pIntfParamInfos->intfDecRltUptFlag[myNodeId - 1];
        if(intfDecFeedbackFlag == 1 && BeaconHasUptFlag[myNodeId - 1] == 0) {
            //update the feedback result to beacon
            memcpy(&(pIntfParamInfos->beaconIntDecRlt),&(pIntfParamInfos->rxIntfDecRltUpt),sizeof(intfDecRlt_t));            
            trigIntfDecRxHandoverFlag = 1;
            BeaconHasUptFlag[myNodeId - 1] = 1;
            pIntfParamInfos->rxIntfUpNum++;
#if defined(WIN32)
            plLog(ANTI_LOG_LOWLEVEL,"ANTI:intf_dec_timeTrig_handle{~,31,4}:update beacon intf dec result");
#endif  
        }

        //
        for(i = 0; i < MAX_NODE_NUM; i++){
            if(firstUseTxIntfDecCnt[i] == 1){
                firstUseTxIntfDecCnt[i] = 2;
            }
        }
        return;
    }


    //{~,31,8}  trigger inteference handover
    if((frmNo == FRAME_INTFDEC_HANDOVER) && (subFrmNo == SUBFRAME_INTFDEC_HANDOVER)){
        myNodeId = get_own_node_id();
        intfDecFeedbackFlag = pIntfParamInfos->intfDecRltUptFlag[myNodeId - 1];
        if(trigIntfDecRxHandoverFlag == 2) { //update rx inteference decision result
            memcpy(&(pIntfParamInfos->rxIntfDecRlt),&(pIntfParamInfos->rxIntfDecRltUpt),sizeof(intfDecRlt_t));
            pIntfParamInfos->intfDecRltUptFlag[myNodeId - 1] = 0;
            trigIntfDecRxHandoverFlag = 0;
#if defined(WIN32)
            plLog(ANTI_LOG_LOWLEVEL,"ANTI:intf_dec_timeTrig_handle{~,31,8}:update rx intf dec result");
#endif  
        }else{
            if(trigIntfDecRxHandoverFlag == 1){
                trigIntfDecRxHandoverFlag = 2;
                firstUseRxIntfDecCnt = 0;
            }
        }

        for(i = 0; i < MAX_NODE_NUM; i++){
            if(pIntfParamInfos->intfDecRltUptFlag[i] == 1 &&  i != myNodeId - 1){
                memcpy(&(pIntfParamInfos->txIntfDecRlt[i]),&(pIntfParamInfos->txIntfDecRltUpt[i]),sizeof(intfDecRlt_t));
                pIntfParamInfos->intfDecRltUptFlag[i] = 0;
#if defined(WIN32)
            plLog(ANTI_LOG_HIGHLEVEL,"ANTI:intf_dec_timeTrig_handle{~,31,8}:update node %d tx intf dec result",i+1);
#endif  
            }

        }
        return;
    }

    ///{X,31,0}
    if((frmNo == FRAME_INTFDEC_HANDOVER) && (subFrmNo == 0) ){
        if(firstUseRxIntfDecCnt < 3){
            firstUseRxIntfDecCnt++;
#if defined(WIN32)
            plLog(ANTI_LOG_LOWLEVEL,"ANTI:intf_dec_timeTrig_handle{X,31,0}:firstUseRxIntfDecCnt %d",firstUseRxIntfDecCnt);
#endif
        }
    }

    //{0,0,0} reset all flag
    if((frmNo == 0) && (subFrmNo == 0) && (supFrmNoJug == 0)){
        trigIntfDecOvrFlag = 0;
        trigIntfDecFlag = 0;
        trigIntfDecRxHandoverFlag = 0;
        for(i = 0; i < MAX_NODE_NUM; i++){
            pIntfParamInfos->intfDecRltUptFlag[i] = 0;
            BeaconHasUptFlag[i] = 0;
        }

#if defined(WIN32)
            plLog(ANTI_LOG_LOWLEVEL,"ANTI:intf_dec_timeTrig_handle{0,0,0}:reset all flag");
#endif  
        return;
    }
}


#ifdef __cplusplus
}
#endif /* __cplusplus */

