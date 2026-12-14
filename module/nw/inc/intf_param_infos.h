/**
 ****************************************************************************************
 *
 * @file intf_param_infos.h
 *
 * @brief The informations of interference parameters, including frequency chan,interference
 * detect period .etc.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */

#ifndef _INTF_PARAM_INOFS_H_
#define _INTF_PARAM_INOFS_H_

#include "data_type_def.h"
#ifndef WIN32
#include "global_types.h"
#endif
#include "sys_common.h"

#define ANTI_DEC_DEBUG
#define ANTI_LOG_HIGHLEVEL   (INF)
#define ANTI_LOG_LOWLEVEL   (DBG)

#ifdef __cplusplus
extern "C" {
#endif

/*!<  for conveniently management */
typedef struct
{
    u8 chan;
    u8 bw;
    u8 prbMask[7];
    u8 mcs;
}intfDecRlt_t;


/*!<  for conveniently management */
typedef struct 
{
    /* freq channel-related parameters */
    u32  initChanFreq;   //unit:kHz
    u8   chanNum     ;   //supported channel number,<=128
    u8   chanInterval: 4;   //0:360k(2RB)  1:720KHz(4RB)  2:1080KHz(6RB)  4 1440KHz(8RB) 5:1.8MHz(10RB)
    u8   maxDataBw   : 2;   //0:5M  1:10M  2:20M
    u8   hopBw       : 2;   //0:5M  1:10M  2:20M
    u8   chanMask[16];      //The highest bit of the first byte corresponds to channel 0, 
                            //the second highest bit corresponds to channel 1, and so on. 
                            //For each bit, 1: valid,  0 :invalid.
    /*hop frequency-related parameters */
    u8   hopChan[8];        //channels of hop frequency pattern 
    u8   dwellChanOrder[8]; //dwell channel order when search hop frequency pattern 


    /* inteference detection-related parameters */ 
    u8   idxOfIntfAdj:5;          //inteference detect period N=2^idxOfIntfAdj
    u8   numOfDectPerSupFrm:3;    //number of inteference detection per super frame
    u8   occuSubFrmNum:3;         //occupied subframe number in each inteference detect
    u8   intfAdjParaFlag:1;       //interference adjust parameter flag
    u8   intfAdjreserved:4;
    u8   init_dectCycNum;		  // cycles number = (2^dectCycNum)
	u8   init_freqSwitchMode;     // 0: frequency first  1:periodicity first
	u8   init_dectProcMode;       // 0: peak value, 1:latest value 2:avage value

    /* inteference decision-related parameters */ 
    intfDecRlt_t rxIntfDecRlt;               //current rx inteference decision result
    intfDecRlt_t beaconIntDecRlt;            //inteference decision result transmitted in beacon
    intfDecRlt_t txIntfDecRlt[MAX_NODE_NUM]; //current tx inteference decision result

    intfDecRlt_t rxIntfDecRltUpt;      //updated rx inteference decision result
    intfDecRlt_t txIntfDecRltUpt[MAX_NODE_NUM];   //updated tx inteference decision result
    
    u8 intfDecRltUptFlag[MAX_NODE_NUM];   //updated inteference decision result flag
    u8 rxIntfUpNum:6;                       //number of updated rx inteference decision result
    u8 rxIntfUpNumReved:2;
    u8 txIntfUpNum[MAX_NODE_NUM];         //number of updated tx inteference decision result
}intfParamInfos_t;

intfParamInfos_t* get_intf_param_infos(void);
void init_intf_param_infos(void);
void update_intf_param_infos(void);
void get_curTxRxFreq_for_report(u32 pTxFreq[32], u32* pRxFreq);
void get_intfDec_for_beacon(intfDecRlt_t* pIntfDecRlt);
void get_rxIntfDecOfData_for_l1c(u8 frmNo,intfDecRlt_t* pIntfDecRlt, u8* useInitMcs);
void get_txIntfDecOfData_for_l1c(u8 frmNo, u8 nodeId,intfDecRlt_t* pIntfDecRlt, u8* useInitMcs);
void get_rxIntfDecOfBeacon_for_l1c(u8 supFrmNo, u8 frmNo,intfDecRlt_t* pIntfDecRlt);
void get_txIntfDecOfBeacon_for_l1c(u8 supFrmNo, u8 frmNo,intfDecRlt_t* pIntfDecRlt);
void nvInit_intfPara();


#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
