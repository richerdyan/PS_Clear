#ifndef _MTC_ROUTING_H_
#define _MTC_ROUTING_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "routing.h"
#include "psinterface.h"

#define MAX_VERTICES MAX_NODE_NUM
#define MAX_EDGES 2048
#define MAX_HEAP_SIZE 2048
#define MAX_PATHS 16
#define MAX_PATH_LEN 32
#define DEFAULT_EDGE_WEIGHT 1
#define INVALID_INDEX -1
#define MAX_MTC_SEQ_NUM             0xFFFF
#define MTC_SEQ_WIN_THRESH          1000


typedef enum
{
    NEGOTIATION_DEFAULT_AVAILABLE,  //首条路由默认可用，不需要参与协商
    NEGOTIATION_UNINITIATED,        // 待选路由，不参与协商
    NEGOTIATION_IN_PROGRESS,        // 协商处理中
    NEGOTIATION_AVAILABLE,          // 协商结果可用
    NEGOTIATION_UNAVAILABLE_LOOP,   // 环路路由，协商结果不可用
    NEGOTIATION_UNAVAILABLE_UNREACHABLE,   // 邻居结点目的不可达，协商结果不可用
    NEGOTIATION_UNAVAILABLE_UNKNOW,
    NEGOTIATION_RENEW               // 重协商
} NegotiationStatus;

typedef struct
{
    int dest;
    int weight;
    int next;
} Edge;

typedef struct
{
    int vertex;
    int hops;
    int distance;
    int prev_node;
    int prev_path;
    int next_hop;
    u32 visited;
    int congested_nodes; // 新增：经过的拥塞结点数
} HeapNode;

typedef struct
{
    int distance;
    int hops;
    int prev_node;
    int prev_path;
    int next_hop;
    u32 visited;
    u8  path[MAX_PATH_LEN];  // 新增：完整路径存储
    int path_len;                // 路径长度
    int congested_nodes;         // 新增：经过的拥塞结点数
    int congested_node_list[MAX_VERTICES]; // 新增：记录拥塞结点编号
    int congested_list_len;      // 新增：拥塞结点列表长度
    u32 pathBitMap;          // 路由映射成bit位
    u32 negotiation_status; // 新增：路由协商状态字段
} RouteEntry;

typedef struct
{
    HeapNode data[MAX_HEAP_SIZE];
    int size;
} MinHeap;

typedef struct
{
    u16 isValid;    
    u16 roueteEntryIdx;
    u32 distance;
    u8  dst_node_id;
    u8  hops;
    u8  next_hop;
    u8  path_len;                // 路径长度
    u8  path[MAX_PATH_LEN];      // 新增：完整路径存储
    u32 pathBitMap;              // 路由路径映射成bit位
    u32 negotiation_status;      // 新增：路由协商状态字段
}mtcRouteEntry;

typedef struct
{
    u8      used;
    u8      nodeId;
    u16     nodeMtcSeq;
    u8      routeCount[MAX_VERTICES];           
    mtcRouteEntry nodeRouteEntry[MAX_VERTICES][MAX_ROUTE_PATH_NUM]; 
}nodeMtcRouteEntryList;

void    add_edge(int src, int dest, int weight);
void    delete_edge(int src, int dest);
void    modify_edge(int src, int dest, int new_weight);
u8      get_route_cnt(u8 dstNodeId);
void    set_congested_node(int node, int is_congested);
int     getRouteEntryNum(u8 dstNodeId);
u8      get_node_congestion_status(u8 nodeId);
u8      isExistDstRoute(u8 dstNodeId);
void    mtc_dijkstra(int src);
void    print_route_table(int node_count);
u32     array_to_bitmask(u8 * array, int size);
int     set_node_mtc_seq(u8 nodeId, u16 newMtcSeq);
u16     get_node_mtc_seq(u8 nodeId);
void    mtc_select_nego_route();
RouteEntry* getRouteEntry(u8 dstNodeId, u8 routeIdx);
nodeMtcRouteEntryList   *get_node_mtc_route_list(u8 nodeId);
void set_route_entry_status(u8 dstNodeID, u16 routeIdx, u32 status);


extern  void insert_route_entry(u8 dest_node, u8 next_hop, u8 hop_count);

#ifdef __cplusplus
}
#endif
#endif

