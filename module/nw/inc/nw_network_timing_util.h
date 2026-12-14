/**
 ****************************************************************************************
 *
 * @file nw_network_timing_util.h
 *
 * @brief  Definitions of util function used to read and modify nodeInfo structure.
 *
 * Copyright (C) inspur. 2024
 *
 ****************************************************************************************
 */

#ifndef _NW_NETWORK_TIMING_UTIL_H_
#define _NW_NETWORK_TIMING_UTIL_H_


/*
 * include header file
 ****************************************************************************************
 */
#include "data_type_def.h"


#ifdef __cplusplus
extern "C" {
#endif

//judge nodeId validation
BOOL isNodeIdValid(u8 nodeId);

//add nodeId to 1hop neighbor list and update rxWinStart parameter for this node
void add1hopNodeRxWinStart(u8 nodeId, s16 rxWinStart, s8 rssi);

//update rxWinStart parameter of 1 hod Node which id is NodeId
void update1hopNodeRxWinStart(u8 nodeId, s16 rxWinAdj);

//update rxWinStart and delayN2L parameters of 1 hod Node which id is NodeId
void update1hopNodeRxWinAndDelayN2L(u8 nodeId,s16 rxWinAdj);

//judge whether network layer status is DL_SYNC
BOOL isNwInDLsyncStatus();

//judge whether network layer status is in WAIT_MSG2 status
BOOL isNwInWaitMsg2Status();

//judge whether current frame need to adjust the system clock
BOOL isNwSysClkAdjFrame();

//calculate the next adjustment moment of system clock
void calcNextMomentOfSysClkAdj(u8 statFlag);

//revise the update period of system clk to ensure 2^16 superframe contain multiple
//of update period of system clk and need to be the max value which is less than the
//setting value but meet the condition mentioned above
void reviseSysClkUpdatePeriod();

//get system clk updation period
void getSysClkUpdatePeriod(u16 *pSuperFrame, u8 *pRadioFrame);

//get next system clk update moment
void getNextMomentOfSysClkAdj(u16 *pSuperFrame, u8 *pRadioFrame);


#ifdef __cplusplus
}
#endif 

#endif