/**
 ****************************************************************************************
 *
 * @file nw_network_timing.h
 *
 * @brief  Definitions of network symtem timing function and parameters.
 *
 * Copyright (C) inspur. 2024
 *
 ****************************************************************************************
 */

#ifndef _NW_NETWORK_TIMING_H_
#define _NW_NETWORK_TIMING_H_


/*
 * include header file
 ****************************************************************************************
 */
// todo 
#include "psinterface.h"


#ifdef __cplusplus
extern "C" {
#endif

//This function is used to establish  an initial receive window for       
//neighbor node when nw layer receive node_info message
void estab_rcvWindow_nodeInfoMsg(L1C_NW_NODE_INFO_MSG_S* msgBody);

//update receive window offset and delayN2L when receive  L1C_NW_MEASUREMENT_REPORT_S message
void update_rcvWindowAndDelayN2L_measureReport(L1C_NW_MEASUREMENT_REPORT_S * msgBody);

//update reference clock when nw layer recieve MSG2 message
BOOL update_ReferenceClock_rcvMsg2(s16 ta, s16 fatherTaAdj, u8 fatherRank);

//update receive window offset of all 1hop neighbor nodes when receive msg2 message
void update_rcvWindow_rcvMsg2();

//update receive window offset of node who is waiting msg2 message
void update_rcvWindow_sendMsg2(u8 nodeId, s16 ta);

//update reference clock when node has selected father node
BOOL update_ReferenceClock_selectFatherNode(u8 fatherId);

//update receive window offset of all 1hop neighbor nodes when node has selected
//father node
void update_rcvWindow_selectFatherNode();

//update receive window offset of all 1hop neighbor nodes when reach the moment of 
//global system clock adjustment
void update_rcvWindow_globalSysClkAdj();

//update adjustment amount of reference clock when receive beacon from father node
BOOL update_ReferenceClock_globalSysClkAdj();

//calculate system clock error X of 1 hop neighbor relative to that of local node
// when receive beacon frame of 1 hop neighbor
void calc_sysClkErrX_rcvBeacon(u8 nodeId, u32 flagDelayN2L);

//update adjustment amount of reference clock when receive beacon from father node
void update_TxTaAdj_rcvBeacon(u8 nodeId, u32 flagXN2L, s16 txTaAdj);

#ifdef __cplusplus
}
#endif 

#endif
