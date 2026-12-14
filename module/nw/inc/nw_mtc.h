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

#ifndef _NW_MTC_H_
#define _NW_MTC_H_


#ifdef __cplusplus
extern "C" {
#endif

#include "sys_common.h"
#include "psinterface.h"
#include "mtc_route.h"


#define NODE_NET_CONGESTION_THRESHOLD   90     
#define MTC_ROUTE_NEGO_HEAD_LEN      8

typedef enum
{
    NODE_NET_FREE,
    NODE_NET_CONGESTION,
}nodeNetStatus;

typedef enum
{
    ROUTE_CONGESTION_RST_SUCCESS,
    ROUTE_CONGESTION_RST_LOOP,
    ROUTE_CONGESTION_UNREACHABLE
}routeCongestionResult;

typedef struct
{
    u16 curMtcSeq;
    u32 routeReqMap;
    u32 routeRespMap;   
    nodeMtcRouteEntryList   *pLocalNodeMtcRoute;
}nwMtcRouteNegoReqCtx_t;

typedef struct
{
    u8  used;
    u8  nodeId;
    u16 mtcSeq;
    u8  num;
    nwMtcRouteNegoInfo_t    routeNegoResp[MAX_TOTAL_ROUTE_PATH_NUM];
}nwMtcRouteNegoRespCtx_t;

void nw_mtc_rx_node_congestion_ind(void* pMsg);
void nw_mtc_rx_net_congestion_ind(void *sduptr);
void nw_mtc_rx_route_nego_msg(void *sduptr);


#ifdef __cplusplus
}
#endif 

#endif

