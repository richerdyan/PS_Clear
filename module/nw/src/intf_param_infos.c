/**
 ****************************************************************************************
 *
 * @file intf_param_infos.c
 *
 * @brief The definitions of api functions that handles variables in intf_param_infos.h .
 *
 * Copyright (C) Inspur Group. 2025
 *
 ****************************************************************************************
 */

#include "intf_param_infos.h"
#include "hop_pattern.h"
#include "node_infos_base.h"
#include "nw_access.h"
#include "app_task.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_CHANNUM_SUPPORTED (128)
#define MAX_FREQBAND_SUPPORTED (100000)
#define BEACON_MCS (6)
#define PRBMASKSIZE (7)
//note: the definition of prbMask need to be confirmed
const u8 prbMask5M[PRBMASKSIZE]  = {0xFF,0xF8,0x00,0x00,0x00,0x00,0x00};
const u8 prbMask10M[PRBMASKSIZE] = {0xFF,0xFF,0xFF,0x80,0x00,0x00,0x00};
const u8 prbMask20M[PRBMASKSIZE] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xC0};


 signed short gaus_rssilist[13] = {0};


 /*
 * VARIABLE DEFINITIONS
 *****************************************************************************************
 */
intfParamInfos_t intfParamInfos = { 0 };
extern u8 firstUseRxIntfDecCnt;
extern u8 firstUseTxIntfDecCnt[MAX_NODE_NUM];

extern u8 get_l1c_sf(void);
extern u8 get_l1c_sfn(void);
extern u16 get_l1c_superframe(void);
#if defined(WIN32)
    u8 debug_max_node_num = 8;
#endif

extern u32 gulNvNodeBasicInfoLoadFlag;
extern u32 gulNvBoardConfigInfoLoadFlag;
void nvInit_intfPara()
{
    nvm_node_basic_conf_t *pstNodeBasicCfg = nw_getNvmNodeBasicConf();
    board_config_info_t *pstBoardCfgInfo = app_getNvBoardConfigInfo();
    
    if (1 == gulNvNodeBasicInfoLoadFlag && 1 == gulNvBoardConfigInfoLoadFlag)
    {
        intfParamInfos.initChanFreq = pstNodeBasicCfg->nodeConfigInfo.freqBand;
        intfParamInfos.maxDataBw = pstNodeBasicCfg->nodeConfigInfo.bw;

        for (int i = 0; i < 4; i++)
        {
            intfParamInfos.chanMask[4*i] = pstBoardCfgInfo->chanMask[i]&0xFF;
            intfParamInfos.chanMask[4*i+1] = (pstBoardCfgInfo->chanMask[i] >> 8)&0xFF;
            intfParamInfos.chanMask[4*i+2] = (pstBoardCfgInfo->chanMask[i] >> 16)&0xFF;
            intfParamInfos.chanMask[4*i+3] = (pstBoardCfgInfo->chanMask[i] >> 24)&0xFF;
        }

        intfParamInfos.chanNum = pstBoardCfgInfo->chanNum;
        intfParamInfos.chanInterval = pstBoardCfgInfo->chanInterval;

        if (pstBoardCfgInfo->hopBw > pstNodeBasicCfg->nodeConfigInfo.bw)
        {
            printf("ERROR,hopBw is invalid,hopBw:%d,bw:%d \r\n",pstBoardCfgInfo->hopBw,pstNodeBasicCfg->nodeConfigInfo.bw);
            intfParamInfos.hopBw = pstNodeBasicCfg->nodeConfigInfo.bw;
        }
        else
        {
            intfParamInfos.hopBw = pstBoardCfgInfo->hopBw;
        }
        

        intfParamInfos.idxOfIntfAdj = pstBoardCfgInfo->idxOfIntfAdj;
        intfParamInfos.numOfDectPerSupFrm = pstBoardCfgInfo->numOfDectPerSupFrm;


        intfParamInfos.intfAdjParaFlag = 1;

        //------------------------
        update_intf_param_infos();
        
        
    }
}

void intfParaInfoPrint()
{
    plLog(ANTI_LOG_LOWLEVEL,"nwType:%d,d2d_tddRatio:%d,star_tddRatio:%d\r\n",default_nw_type,default_d2d_sf_config,default_star_sf_config);
    plLog(ANTI_LOG_LOWLEVEL,"intfAdjParaFlag:%d,idxOfIntfAdj:%d,numOfDectPerSupFrm:%d\r\n",intfParamInfos.intfAdjParaFlag,intfParamInfos.idxOfIntfAdj,intfParamInfos.numOfDectPerSupFrm);
    plLog(ANTI_LOG_LOWLEVEL,"initChanFreq:%d,,maxDataBw:%d,hopBw:%d,chanNum:%d,chanInterval:%d\r\n",intfParamInfos.initChanFreq,
           intfParamInfos.maxDataBw,intfParamInfos.hopBw,intfParamInfos.chanNum,intfParamInfos.chanInterval);
    plLog(ANTI_LOG_LOWLEVEL,"chanMask:0x%08x,0x%08x,0x%08x,0x%08x\r\n",intfParamInfos.chanMask[0],intfParamInfos.chanMask[1],intfParamInfos.chanMask[2],intfParamInfos.chanMask[3]);

    plLog(ANTI_LOG_LOWLEVEL,"ANTI:after hopFreq:%d,%d,%d,%d,%d,%d,%d,%d\r\n",intfParamInfos.hopChan[0],intfParamInfos.hopChan[1],intfParamInfos.hopChan[2],intfParamInfos.hopChan[3],intfParamInfos.hopChan[4],intfParamInfos.hopChan[5],intfParamInfos.hopChan[6],intfParamInfos.hopChan[7]);
    plLog(ANTI_LOG_LOWLEVEL,"occuSubFrmNum:%d\r\n",intfParamInfos.occuSubFrmNum);

    localNodeInfos_t * pLocalNodeInfos = get_local_node_infos();
    plLog(ANTI_LOG_LOWLEVEL,"rbTypeHasHarq:%d,rbStartIdxOfHarq:%d,rbLenOfHarq:%d,rbStartIdxOfDataHasHarq:%d,rbLenOfDataHasHarq:%d,rbTypeNoHarq:%d\r\n",
         pLocalNodeInfos->rbResourceAlloc.rbTypeHasHarq,pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfHarq,pLocalNodeInfos->rbResourceAlloc.rbLenOfHarq,
         pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfDataHasHarq,pLocalNodeInfos->rbResourceAlloc.rbLenOfDataHasHarq,pLocalNodeInfos->rbResourceAlloc.rbTypeNoHarq);    
}

/*
 * EXPORTED FUNCTION DEFINITIONS
 ****************************************************************************************
 */

/**
 ****************************************************************************************
 * @brief To get the pointer of intfParamInfos.
 *
 * @param[in]
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
intfParamInfos_t* get_intf_param_infos(void)
{
    return &intfParamInfos;
}

/**
 ****************************************************************************************
 * @brief calculate the hop frequency pattern based on the init channel frequency, channel number, and channel interval.
 *
 * @param[in]
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
static void calcu_hop_freq_pattern(void)
{
    int i,j,k;
    localNodeInfos_t * pLocalNodeInfos = get_local_node_infos();
    u8 networkID = pLocalNodeInfos->networkId;
    //u8 valChanNum = intfParamInfos.chanNum;
    u8 valChanNum = 0;
    u8 chanSeq[MAX_CHANNUM_SUPPORTED];
    i = 0;
    for(j = 0;j < 16; j++){
        for(k = 0; k < 8; k++){
           // if(intfParamInfos.chanMask[j] & (1 << (7-k))){
                chanSeq[valChanNum++] = j*8+k;
           // }
            i++;
            if(i == intfParamInfos.chanNum){
                break;
            }            
        }
        if(i == intfParamInfos.chanNum){
            break;
        }

    }
#ifdef  _EIGHT_HOPPING_FREQ
    u8 groupHopFreq = (valChanNum%8) == 0 ? (valChanNum/8) : (valChanNum/8)+1;
    /*
	if (groupHopFreq == 0) {
        groupHopFreq = 1;
    }*/
    u8 offHopFreq   = networkID%groupHopFreq;
    u8 hopFreq[8];
    for(i = 0; i < 8; i++){
        hopFreq[i] = chanSeq[(offHopFreq+i*groupHopFreq)%valChanNum];
    }
#else
	u8 groupHopFreq = (valChanNum % 4) ==0 ? (valChanNum / 4) : (valChanNum/4)+1;
	u8 hopFreq[4];
	for(i = 0; i < 4; i++){
		hopFreq[i] = chanSeq[(i*groupHopFreq) % valChanNum];
	}
#endif
#if defined(WIN32)
    plLog(ANTI_LOG_LOWLEVEL,"ANTI:before hopFreq:%d,%d,%d,%d,%d,%d,%d,%d",hopFreq[0],hopFreq[1],hopFreq[2],hopFreq[3],hopFreq[4],hopFreq[5],hopFreq[6],hopFreq[7]);
#endif
#ifdef  _EIGHT_HOPPING_FREQ
    for(i = 0; i < 8; i++){
        intfParamInfos.hopChan[i] = hopFreq[hopPattern[(u8)(networkID/groupHopFreq)][i]];
    }
#else
	for(i = 0; i < 8; i++){
		intfParamInfos.hopChan[i] = hopFreq[hopPatternOfFour[networkID%4][i % 4]];
	}
#endif

#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:after hopFreq:%d,%d,%d,%d,%d,%d,%d,%d",intfParamInfos.hopChan[0],intfParamInfos.hopChan[1],intfParamInfos.hopChan[2],intfParamInfos.hopChan[3],intfParamInfos.hopChan[4],intfParamInfos.hopChan[5],intfParamInfos.hopChan[6],intfParamInfos.hopChan[7]);
#endif

}

/**
 ****************************************************************************************
 * @brief calculate number of subframes in each inteference detection.
 *
 * @param[in]
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
static void calcu_numOfSubFrm_perIntfDect(void){
    u8 effMeasBwRb;
    u8 chanIntervalRb;
    u8 chanNum;
    u8 chanNumPerMeas;
    //u8 rbNumPerMeas;
    u8 measNum;

    switch(intfParamInfos.maxDataBw){
        case 0:                //5M
            effMeasBwRb = 26;
            break;
        case 1:                //10M
            effMeasBwRb = 50;
            break;
        case 2:                //20M
            effMeasBwRb = 100;
            break;  
        default:
            effMeasBwRb = 100;
            break;
    }
    switch(intfParamInfos.chanInterval){
        case 0:                 //360KHz
            chanIntervalRb = 2;
            break;
        case 1:                 //720KHz
            chanIntervalRb = 4;
            break;
        case 2:                 //1080KHz
            chanIntervalRb = 6;
            break;
        case 3:                   //1440KHz
            chanIntervalRb = 8;
            break;
        case 4:
            chanIntervalRb = 10;  //1800KHz
            break;
        default:
            chanIntervalRb = 10;
            break;
    }
    chanNum = intfParamInfos.chanNum;
    chanNumPerMeas = (u8)(effMeasBwRb/chanIntervalRb);
    //rbNumPerMeas = chanNumPerMeas * chanIntervalRb;
    measNum = ((chanNum - 1)%chanNumPerMeas)? ((u8)((chanNum - 1)/chanNumPerMeas) + 2): ((chanNum - 1)/chanNumPerMeas + 1);
    intfParamInfos.occuSubFrmNum = (measNum%6) ? (u8)(measNum/6 + 1) : (u8)(measNum/6);

    if(intfParamInfos.occuSubFrmNum == 3){
        intfParamInfos.occuSubFrmNum = 4;
        plLog(ERR,"ANTI:intfParamInfos.occuSubFrmNum is 3 and modified to 4");
    }
    if(intfParamInfos.occuSubFrmNum > 4){
        intfParamInfos.occuSubFrmNum = 4;
        plLog(ERR,"ANTI:intfParamInfos.occuSubFrmNum is bigger than 4 and modified to 4");
    }
#if defined(WIN32)
    u32 freqbandWidth = (u32)((chanNum-1)*chanIntervalRb*180 + effMeasBwRb*180);
    u32 measWidth     = (u32)(effMeasBwRb*180);
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:freqbandWidth:%d,measWidth:%d,measNum:%d,occuSubFrmNum:%d",freqbandWidth,measWidth,measNum,intfParamInfos.occuSubFrmNum);
#endif
}

static void syns_params_to_nodeInfos(void)
{
    localNodeInfos_t * pLocalNodeInfos = get_local_node_infos();
    pLocalNodeInfos->bw = intfParamInfos.maxDataBw;
    switch (pLocalNodeInfos->bw)
    {
        case 0: // 5M
            pLocalNodeInfos->rbResourceAlloc.rbTypeHasHarq = 3; //type0,localize,5M
            pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfHarq = 0;
            pLocalNodeInfos->rbResourceAlloc.rbLenOfHarq = 5;
            pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfDataHasHarq = 5;
            pLocalNodeInfos->rbResourceAlloc.rbLenOfDataHasHarq = 20;
            pLocalNodeInfos->rbResourceAlloc.rbTypeNoHarq = 2; //type0
            break;
        case 1: // 10M
            pLocalNodeInfos->rbResourceAlloc.rbTypeHasHarq = 4; //type0,localize,10M
            pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfHarq = 0;
            pLocalNodeInfos->rbResourceAlloc.rbLenOfHarq = 5;
            pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfDataHasHarq = 5;
            pLocalNodeInfos->rbResourceAlloc.rbLenOfDataHasHarq = 45;
            pLocalNodeInfos->rbResourceAlloc.rbTypeNoHarq = 2; //type0
            break;
        default: // 20M
            pLocalNodeInfos->rbResourceAlloc.rbTypeHasHarq = 5; //type2,localize,20M
            pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfHarq = 0;
            pLocalNodeInfos->rbResourceAlloc.rbLenOfHarq = 5;
            pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfDataHasHarq = 5;
            pLocalNodeInfos->rbResourceAlloc.rbLenOfDataHasHarq = 95;
            pLocalNodeInfos->rbResourceAlloc.rbTypeNoHarq = 2;  //type0,20M
            break;                                 
    }
}

/**
 ****************************************************************************************
 * @brief initiatize intfParamInfos.
 *
 * @param[in]
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
void init_intf_param_infos(void)
{
    int i;
    memset(&intfParamInfos, 0, sizeof(intfParamInfos));
    //initialize freq channel-related parameters
    //todo:ininitial values should be from nvm
    intfParamInfos.initChanFreq = 1360000;   //1KHz
    intfParamInfos.chanNum = 1;              //fixed freq    
    intfParamInfos.chanInterval = 1;         //
    intfParamInfos.maxDataBw = 2;            //dataBw=20MHz
    intfParamInfos.hopBw = 2;                //hopBw=20MHz
    memset(intfParamInfos.chanMask, 0, 16);  
    intfParamInfos.chanMask[0] = 0x80;       //only channel 0 is valid

    //calculate the hop frequency pattern
    calcu_hop_freq_pattern();
    for(i = 0;i < 8; i++){
        intfParamInfos.dwellChanOrder[i] = i;
    }

    //initialize inteference detection-related parameters
    //todo:ininitial values should be from nvm
    intfParamInfos.idxOfIntfAdj = 5;   //period of interference detection N=2^5 
    intfParamInfos.numOfDectPerSupFrm = 0; //Interference detection is performed every 4 superframes
    intfParamInfos.init_dectCycNum = 2;
	intfParamInfos.init_dectProcMode = PEAK_VALUE;
	intfParamInfos.init_freqSwitchMode = FREQ_FIRST;
	intfParamInfos.intfAdjParaFlag = 1;
    calcu_numOfSubFrm_perIntfDect();
}

/**
 ****************************************************************************************
 * @brief update intfParamInfos.
 *
 * @param[in]
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
void update_intf_param_infos(void){
    calcu_hop_freq_pattern();
    calcu_numOfSubFrm_perIntfDect();
    syns_params_to_nodeInfos();
}

/**
 ****************************************************************************************
 * @brief get current tx and rx frequency for reporting to UI. 
 *
 * @param[out] pTxFreq: pointer to store current tx frequency array,unit:KHz
 * @param[out] pRxFreq: pointer to store current rx frequency.unit:KHz
 ****************************************************************************************
 */
void get_curTxRxFreq_for_report(u32 pTxFreq[32], u32* pRxFreq)
{
    u32 initFreq = intfParamInfos.initChanFreq;
    u8  rxChan   = intfParamInfos.rxIntfDecRlt.chan;
    u8  txChan   = 0;
    u8  chanIntervalRb = 0;

    switch(intfParamInfos.chanInterval){
        case 0:                 //360KHz
            chanIntervalRb = 2;
            break;
        case 1:                 //720KHz
            chanIntervalRb = 4;
            break;
        case 2:                 //1080KHz
            chanIntervalRb = 6;
            break;
        case 3:                   //1440KHz
            chanIntervalRb = 8;
            break;
        case 4:
            chanIntervalRb = 10;  //1800KHz
            break;
        default:
            chanIntervalRb = 10;
            break;
    }
    *pRxFreq     = initFreq + rxChan * chanIntervalRb * 180;
    for(int i = 0;i < MAX_NODE_NUM; i++){
        txChan = intfParamInfos.txIntfDecRlt[i].chan;
        pTxFreq[i] = initFreq + txChan * chanIntervalRb * 180;
    }
}
/**
 ****************************************************************************************
 * @brief get intf decsion result used for beacon transmission.
 *
 * @param[in]
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
void get_intfDec_for_beacon(intfDecRlt_t* pIntfDecRlt)
{
    memcpy(pIntfDecRlt,&(intfParamInfos.beaconIntDecRlt),sizeof(intfDecRlt_t));
#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:get_intfDec_for_beacon(%d-%d-%d): bw = %d, chan = %d, mcs = %d, rxNum = %d",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),pIntfDecRlt->bw,pIntfDecRlt->chan,pIntfDecRlt->mcs,intfParamInfos.rxIntfUpNum);
#endif
}

/**
 ****************************************************************************************
 * @brief get rx intf decsion result used for L1c to receive data subframe.
 *
 * @param[in] u8 frmNo: frame number.
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
void get_rxIntfDecOfData_for_l1c(u8 frmNo,intfDecRlt_t* pIntfDecRlt, u8* useInitMcs)
{
    u8 myNodeId = get_own_node_id();
    if((frmNo == 0) && (firstUseRxIntfDecCnt == 1)) {  //special process for frameNum == 0 in order to prevent L1c from using intf decision result of last frame.
        memcpy(pIntfDecRlt,&(intfParamInfos.rxIntfDecRltUpt),sizeof(intfDecRlt_t));
        *useInitMcs = 1;
        firstUseRxIntfDecCnt = 255;
        intfParamInfos.intfDecRltUptFlag[myNodeId-1] = 0;
        memcpy(&(intfParamInfos.rxIntfDecRlt),&(intfParamInfos.rxIntfDecRltUpt),sizeof(intfDecRlt_t));
    }else{
        memcpy(pIntfDecRlt,&(intfParamInfos.rxIntfDecRlt),sizeof(intfDecRlt_t));
        *useInitMcs = 0;
    }
#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_LOWLEVEL,"ANTI:get_rxIntfDecOfData_for_l1c(%d-%d-%d): bw = %d, chan = %d, mcs = %d, useInitMcs = %d",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),pIntfDecRlt->bw,pIntfDecRlt->chan,pIntfDecRlt->mcs,*useInitMcs);
#endif
}

/**
 ****************************************************************************************
 * @brief get tx intf decsion result used for L1c to send data subframe.
 *
 * @param[in] u8 frmNo: frame number.
 * @param[in] u8 nodeId: node id.
 * @param[in]
 ****************************************************************************************
 */
void get_txIntfDecOfData_for_l1c(u8 frmNo, u8 nodeId,intfDecRlt_t* pIntfDecRlt, u8* useInitMcs)
{
    u8 myNodeId = get_own_node_id();
    if((nodeId < 0) || (nodeId >= MAX_NODE_NUM) || (nodeId == myNodeId)){
        plLog(ERR, "ANTI:get_tx_intf_dec_for_l1c: invalid nodeId %d",nodeId);
        return;
    }
    if(frmNo == 0 && firstUseTxIntfDecCnt[nodeId - 1] == 2){
        memcpy(pIntfDecRlt,&(intfParamInfos.txIntfDecRltUpt[nodeId-1]),sizeof(intfDecRlt_t));
        *useInitMcs = 1;
        intfParamInfos.intfDecRltUptFlag[nodeId-1] = 0;
        firstUseTxIntfDecCnt[nodeId - 1] = 0;
        memcpy(&(intfParamInfos.txIntfDecRlt[nodeId-1]),&(intfParamInfos.txIntfDecRltUpt[nodeId-1]),sizeof(intfDecRlt_t));
    }else{
        memcpy(pIntfDecRlt,&(intfParamInfos.txIntfDecRlt[nodeId-1]),sizeof(intfDecRlt_t));
        *useInitMcs = 0;
    }
#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_LOWLEVEL,"ANTI:get_txIntfDecOfData_for_l1c(%d-%d-%d): bw = %d, chan = %d, mcs = %d, useInitMcs = %d",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),pIntfDecRlt->bw,pIntfDecRlt->chan,pIntfDecRlt->mcs,*useInitMcs);
#endif
}

/**
 ****************************************************************************************
 * @brief get rx intf decsion result used for L1c to receive beacon and control subframe.
 *
 * @param[in] u8 frmNo: frame number.
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
void get_rxIntfDecOfBeacon_for_l1c(u8 supFrmNo, u8 frmNo,intfDecRlt_t* pIntfDecRlt)

{
    u8 myNodeId = get_own_node_id();
    if(myNodeId == 1){   //master node
        if((frmNo == 0) && (firstUseRxIntfDecCnt == 1/*intfParamInfos.intfDecRltUptFlag[myNodeId-1] == 1*/)){  //special process for frameNum == 0 in order to prevent L1c from using intf decision result of last frame.
            pIntfDecRlt->chan = intfParamInfos.rxIntfDecRltUpt.chan;

        }else{
            pIntfDecRlt->chan = intfParamInfos.rxIntfDecRlt.chan;
        }
        pIntfDecRlt->bw = intfParamInfos.hopBw;
        pIntfDecRlt->mcs = BEACON_MCS;
        switch(intfParamInfos.hopBw){
            case 0:
                memcpy(pIntfDecRlt->prbMask,prbMask5M,PRBMASKSIZE);
                break;
            case 1:
                memcpy(pIntfDecRlt->prbMask,prbMask10M,PRBMASKSIZE);
                break;
            case 2:
                memcpy(pIntfDecRlt->prbMask,prbMask20M,PRBMASKSIZE);
                break;
            default:
                break;
        }
    }else{             //slave node
#if defined(WIN32)
        u8 maxNodeNum = debug_max_node_num;
#else
        u8 maxNodeNum = max_node_cnt;
#endif
        if(maxNodeNum != 2 && maxNodeNum != 4 && maxNodeNum != 8){
            plLog(ERR,"ANTI:get_rxIntfDecOfBeacon_for_l1c: maxNodeNum %d is not supported",maxNodeNum);
            maxNodeNum = 8;
        }
        //u8 nSuperFrame = (maxNodeNum%4) ? ((u8)(maxNodeNum/4) + 1) : (maxNodeNum/4);
        //u8 nGroup = (u8)(((supFrmNo%nSuperFrame)*32 + frmNo)/maxNodeNum);
        #ifdef DYN_SF_SCHDL
        if((frmNo >= 0) && (frmNo <= 3))
        {
            pIntfDecRlt->chan = intfParamInfos.hopChan[(frmNo) % 8];
        }
        else if((frmNo >= 16) && (frmNo <= 19))
        {
            pIntfDecRlt->chan = intfParamInfos.hopChan[(frmNo - 16) % 8];
        }
        #else
        pIntfDecRlt->chan = intfParamInfos.hopChan[(frmNo/2)%8];
        #endif
        pIntfDecRlt->bw = intfParamInfos.hopBw;
        pIntfDecRlt->mcs = BEACON_MCS;
        switch(intfParamInfos.hopBw){
            case 0:
                memcpy(pIntfDecRlt->prbMask,prbMask5M,PRBMASKSIZE);
                break;
            case 1:
                memcpy(pIntfDecRlt->prbMask,prbMask10M,PRBMASKSIZE);
                break;
            case 2:
                memcpy(pIntfDecRlt->prbMask,prbMask20M,PRBMASKSIZE);
                break;
            default:
                break;
        }
    }

#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:get_rxIntfDecOfBeacon_for_l1c(%d-%d-%d): bw = %d, chan = %d, mcs = %d",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),pIntfDecRlt->bw,pIntfDecRlt->chan,pIntfDecRlt->mcs);
#endif
}

/**
 ****************************************************************************************
 * @brief get tx intf decsion result used for L1c to send beacon and control subframe.
 *
 * @param[in] u8 frmNo: frame number.
 * @param[in]
 * @param[in]
 ****************************************************************************************
 */
void get_txIntfDecOfBeacon_for_l1c(u8 supFrmNo, u8 frmNo,intfDecRlt_t* pIntfDecRlt)
{
    u8 myNodeId = get_own_node_id();
    if(myNodeId == 1){
         //master node
#if defined(WIN32)
        u8 maxNodeNum = debug_max_node_num;
#else
        u8 maxNodeNum = max_node_cnt;
#endif
        if(maxNodeNum != 2 && maxNodeNum != 4 && maxNodeNum != 8){
            plLog(ERR,"ANTI:get_txIntfDecOfBeacon_for_l1c: maxNodeNum %d is not supported",maxNodeNum);
            maxNodeNum = 8;
        }
        //u8 nSuperFrame = (maxNodeNum%4) ? ((u8)(maxNodeNum/4) + 1) : (maxNodeNum/4);
        //u8 nGroup = (u8)(((supFrmNo%nSuperFrame)*32 + frmNo)/maxNodeNum);
        #ifdef DYN_SF_SCHDL
        if((frmNo >= 0) && (frmNo <= 3))
        {
            pIntfDecRlt->chan = intfParamInfos.hopChan[(frmNo) % 8];
        }
        else if((frmNo >= 16) && (frmNo <= 19))
        {
            pIntfDecRlt->chan = intfParamInfos.hopChan[(frmNo - 16) % 8];
        }
        #else
        pIntfDecRlt->chan = intfParamInfos.hopChan[(frmNo / 2) % 8];
        #endif
        pIntfDecRlt->bw = intfParamInfos.hopBw;
        pIntfDecRlt->mcs = BEACON_MCS;
        switch(intfParamInfos.hopBw){
            case 0:
                memcpy(pIntfDecRlt->prbMask,prbMask5M,PRBMASKSIZE);
                break;
            case 1:
                memcpy(pIntfDecRlt->prbMask,prbMask10M,PRBMASKSIZE);
                break;
            case 2:
                memcpy(pIntfDecRlt->prbMask,prbMask20M,PRBMASKSIZE);
                break;
            default:
                break;
        }
    }else{             //slave node
        if((frmNo == 0) && (firstUseTxIntfDecCnt[0] == 2/*intfParamInfos.intfDecRltUptFlag[0] == 1*/)){  //special process for frameNum == 0 in order to prevent L1c from using intf decision result of last frame.
            pIntfDecRlt->chan = intfParamInfos.txIntfDecRltUpt[0].chan;
			plLog(ANTI_LOG_HIGHLEVEL,"ANTI:changed(%d-%d-%d): chan %d ",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),pIntfDecRlt->chan);
        }else{
            pIntfDecRlt->chan = intfParamInfos.txIntfDecRlt[0].chan;
        }
        pIntfDecRlt->bw = intfParamInfos.hopBw;
        pIntfDecRlt->mcs = BEACON_MCS;
        switch(intfParamInfos.hopBw){
            case 0:
                memcpy(pIntfDecRlt->prbMask,prbMask5M,PRBMASKSIZE);
                break;
            case 1:
                memcpy(pIntfDecRlt->prbMask,prbMask10M,PRBMASKSIZE);
                break;
            case 2:
                memcpy(pIntfDecRlt->prbMask,prbMask20M,PRBMASKSIZE);
                break;
            default:
                break;
        }
    }

#if defined(WIN32) || defined(ANTI_DEC_DEBUG)
    plLog(ANTI_LOG_HIGHLEVEL,"ANTI:get_txIntfDecOfBeacon_for_l1c(%d-%d-%d): chan %d bw %d mcs %d",(u16)get_l1c_superframe(),(u8)get_l1c_sfn(),get_l1c_sf(),pIntfDecRlt->chan,pIntfDecRlt->bw,pIntfDecRlt->mcs);
#endif

}

#ifdef __cplusplus
}
#endif /* __cplusplus */

