/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#ifndef _ROUTING_H_
#define _ROUTING_H_

#include "data_type_def.h"
#include "node_infos_base.h"
#include "nw_config.h"
#include "os_porting.h"
#include "msg.h"
#include "ps_sw_config.h"
#include "node_infos_base.h"


#ifdef __cplusplus
extern "C" {
#endif

#define MAX_NODES_IN_SON  (CONFIG_MAX_NODE_NUM)
#define V MAX_NODES_IN_SON

typedef u16(*evalfunentry)(topo_matrix_ele_t val);
typedef void* Evhandle;
typedef void sFifo;

typedef enum Route_Status_Type
{
    ACTIVE = 0,       // Entry is active
    INVALID = 1,      // Entry is invalid
    UNDER_REPAIR = 2  // Entry is under repair. It must not be deleted.
} Route_Status_Type;


#pragma pack(1) 
typedef struct
{
    u8 dest;
    int destSeqNb;
    u8 hopCount;
    int lastHopCount;
    u8 nextHop;
    sFifo* listOfPrecursors;
    double expirationTime;
    double lastExpirationTime;
    Route_Status_Type status;
    Evhandle expiration_evt;
} RoutingTableEntry; // a routing table entry 
#pragma pack() 


/// <summary>
///  to find the next hop ID from dest
/// </summary>
/// <param name="dest"> dest id</param>
/// <returns> 0: not found next hop id
///           others: found next hop id</returns>
u8 find_nexthop(u8 dest);

/// <summary>
///  to find an rout entry for a dest
/// </summary>
/// <param name="dest">0-based matrix index of the destination</param>
/// <returns> RoutingTable entry address otherwise NULL</returns>
RoutingTableEntry* find_route_entry(u8 dest);

//routing process initial.
u8 rout_process_init(void);

//only for test purpose.
int test_rout_main(void);

/// <summary>
/// create adjacent matrix upon connection map.
/// </summary>
/// <param name="conn_map"></param>
void create_adjacent_table(u32 conn_map[]);

/// <summary>
/// to copy data from test script to the programing memmory sapce.
/// </summary>
/// <param name="ptr">the sorce data</param>
/// <param name="dst">global variable name</param>
/// <returns>sucess or failure</returns>
u8 test_router_memcpy(u8*,char*);

/// <summary>
///   only for test purpose.
/// </summary>
/// <param name="dst"></param>
/// <returns>the address of variable</returns>
u8* test_router_get_addr(char* dst);

/// <summary>
/// create the router table.
/// </summary>
void est_route_table(void);

/// @brief dijkstra alogrithm implements
/// @param graph the basic neighbor nodes infomation
/// @param src : the current device.
void dijkstra(u16 graph[V][V], int src);

void test_router_table_memcpy(RoutingTableEntry *pDst);

void static_route(u32 graph[], u8 src);

void estab_router(u32 conn_map[], u8 src);


#ifdef __cplusplus
}
#endif
#endif