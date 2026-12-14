#ifdef __cplusplus
extern "C" {
#endif
#include <stdio.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include "mtc_route.h"
#include "nw_access.h"
#include "nw_mtc.h"

Edge edges[MAX_EDGES];
int head[MAX_VERTICES];
int edge_count = 0;

RouteEntry  route_table[MAX_VERTICES][MAX_PATHS];
int         route_counts[MAX_VERTICES] = {0};
MinHeap     heap;
u8 congested[MAX_VERTICES] = {0};

nodeMtcRouteEntryList  g_nodeMtcRouteEntryList[MAX_VERTICES];
extern evalfunentry evalfun;
extern nwMtcRouteNegoReqCtx_t  g_nwMtcRouteNegoReqCxt;

static void swap_nodes(HeapNode* a, HeapNode* b)
{
    HeapNode t = *a;
    *a = *b;
    *b = t;
}

static void heapify_up(MinHeap* heap, int index)
{
    while (index > 0)
    {
        int parent = (index - 1) / 2;
        if (heap->data[index].hops < heap->data[parent].hops ||
            (heap->data[index].hops == heap->data[parent].hops &&
             heap->data[index].distance < heap->data[parent].distance))
        {
            swap_nodes(&heap->data[index], &heap->data[parent]);
            index = parent;
        }
        else
        {
            break;
        }
    }
}

static void heapify_down(MinHeap* heap, int index)
{
    int smallest = index;
    do
    {
        index = smallest;
        int left = 2 * index + 1;
        int right = 2 * index + 2;

        if (left < heap->size)
        {
            if (heap->data[left].hops < heap->data[smallest].hops ||
                (heap->data[left].hops == heap->data[smallest].hops &&
                 heap->data[left].distance < heap->data[smallest].distance))
            {
                smallest = left;
            }
        }
        if (right < heap->size)
        {
            if (heap->data[right].hops < heap->data[smallest].hops ||
                (heap->data[right].hops == heap->data[smallest].hops &&
                 heap->data[right].distance < heap->data[smallest].distance))
            {
                smallest = right;
            }
        }
        if (smallest != index)
        {
            swap_nodes(&heap->data[index], &heap->data[smallest]);
        }
    } while (smallest != index);
}

static void heap_push(MinHeap* heap, HeapNode node)
{
    if (heap->size >= MAX_HEAP_SIZE)
    {
        return;
    }
    heap->data[heap->size] = node;
    heapify_up(heap, heap->size);
    heap->size++;
}

static HeapNode heap_pop(MinHeap* heap)
{
    HeapNode ret = heap->data[0];
    heap->data[0] = heap->data[heap->size - 1];
    heap->size--;
    heapify_down(heap, 0);
    return ret;
}

void add_edge(int src, int dest, int weight)
{
    if (edge_count >= MAX_EDGES)
    {
        return;
    }
    edges[edge_count].dest = dest;
    edges[edge_count].weight = weight;
    edges[edge_count].next = head[src];
    head[src] = edge_count;
    edge_count++;
}

void delete_edge(int src, int dest) {
    int prev = INVALID_INDEX;
    for (int e = head[src]; e != INVALID_INDEX; e = edges[e].next) {
        if (edges[e].dest == dest) {
            if (prev == INVALID_INDEX) {
                head[src] = edges[e].next;
            }
            else {
                edges[prev].next = edges[e].next;
            }
            break;
        }
        prev = e;
    }
}

void modify_edge(int src, int dest, int new_weight) {
    for (int e = head[src]; e != INVALID_INDEX; e = edges[e].next) {
        if (edges[e].dest == dest) {
            edges[e].weight = new_weight;
            break;
        }
    }
}
u32 array_to_bitmask(u8* array, int size)
{
    uint32_t bitmask = 0;
    for (int i = 0; i < size && i < 32; i++)
    {
         bitmask |= (1u << array[i]);

    }
    return bitmask;
}

static int update_route(int node, int hops, int dist,
                        int prev_node, int prev_path,
                        int next_hop, uint32_t visited)
{
    if (route_counts[node] >= MAX_PATHS)
    {
        return INVALID_INDEX;
    }

    uint8_t new_path[MAX_PATH_LEN];
    int path_len = 0;
    memset(new_path, 0, sizeof(new_path));
    new_path[path_len++] = node;

    int current_node = prev_node;
    int current_path = prev_path;
    int congested_list[MAX_VERTICES] = { 0 };
    int congested_list_len = 0;

    while (current_node != INVALID_INDEX && path_len < MAX_PATH_LEN - 1)
    {
        new_path[path_len++] = current_node;
        if (congested[current_node])
        {
            congested_list[congested_list_len++] = current_node;
        }

        if (current_path == INVALID_INDEX || current_path >= route_counts[current_node])
        {
            break;
        }
        RouteEntry* pe = &route_table[current_node][current_path];
        current_path = pe->prev_path;
        current_node = pe->prev_node;
    }

    for (int i = 0; i < path_len / 2; i++)
    {
        uint8_t temp = new_path[i];
        new_path[i] = new_path[path_len - 1 - i];
        new_path[path_len - 1 - i] = temp;
    }

    int new_congested_nodes = 0;
    for (int i = 0; i < path_len - 1; i++)
    {
        if (congested[new_path[i]])
        {
            new_congested_nodes++;
        }
    }

    int pos = route_counts[node];
    route_counts[node]++;
    route_table[node][pos].distance = dist;
    route_table[node][pos].hops = hops;
    route_table[node][pos].prev_node = prev_node;
    route_table[node][pos].prev_path = prev_path;
    route_table[node][pos].next_hop = next_hop;
    route_table[node][pos].visited = visited;
    route_table[node][pos].path_len = path_len;
    route_table[node][pos].congested_nodes = new_congested_nodes;
    memcpy(route_table[node][pos].path, new_path, path_len);
    route_table[node][pos].congested_list_len = congested_list_len;
    memcpy(route_table[node][pos].congested_node_list, congested_list, congested_list_len * sizeof(int));
    route_table[node][pos].pathBitMap = array_to_bitmask(new_path, path_len);
    
    if (!pos)
    {
        route_table[node][pos].negotiation_status = NEGOTIATION_DEFAULT_AVAILABLE;
    }
    else
    {
        route_table[node][pos].negotiation_status = NEGOTIATION_UNINITIATED;
    }

    return pos;
}

static void print_route(int node, int route_idx)
{
    RouteEntry* pe = &route_table[node][route_idx];
    for (int i = 0; i < pe->path_len; i++)
    {
        printf("%d", (int)pe->path[i]);
        if (i < pe->path_len - 1)
        {
            printf("->");
        }
    }
    printf(" (Congested Nodes: %d, Nodes: ", pe->congested_nodes);
    for (int i = 0; i < pe->congested_list_len; i++)
    {
        printf("%d", pe->congested_node_list[i]);
        if (i < pe->congested_list_len - 1)
        {
            printf(", ");
        }
    }

}

void mtc_dijkstra(int src)
{
    heap.size = 0;
    memset(route_counts, 0, sizeof(route_counts));
    memset(route_table, 0, sizeof(route_table));
        
    update_route(src, 0, 0, INVALID_INDEX, INVALID_INDEX, INVALID_INDEX, 1u << src);
    HeapNode initial_node = { src, 0, 0, INVALID_INDEX, INVALID_INDEX, INVALID_INDEX, 1u << src, 0 };
    heap_push(&heap, initial_node);

    while (heap.size > 0)
    {
        HeapNode cur = heap_pop(&heap);

        int valid = 0;
        for (int i = 0; i < route_counts[cur.vertex]; i++)
        {
            if (route_table[cur.vertex][i].hops == cur.hops &&
                route_table[cur.vertex][i].distance == cur.distance)
            {
                valid = 1;
                break;
            }
        }
        if (!valid)
        {
            continue;
        }

        for (int e = head[cur.vertex]; e != INVALID_INDEX; e = edges[e].next)
        {
            int target = edges[e].dest;
            int weight = edges[e].weight;

            if (cur.visited & (1u << target))
            {
                continue;
            }

            int new_hops = cur.hops + 1;
            int new_dist = cur.distance + weight;
            uint32_t new_visited = cur.visited | (1u << target);
            int new_next_hop = (cur.prev_node == INVALID_INDEX) ? target : cur.next_hop;

            int pos = update_route(target, new_hops, new_dist,
                cur.vertex, cur.prev_path,
                new_next_hop, new_visited);
            if (pos != INVALID_INDEX)
            {
                HeapNode new_node = { target, new_hops, new_dist, cur.vertex, pos, new_next_hop, new_visited, route_table[target][pos].congested_nodes };
                heap_push(&heap, new_node);
            }
        }
    }
}

u8  get_node_congestion_status(u8 nodeId)
{
    return congested[nodeId];
}

RouteEntry  *select_need_negotiation_route_entry(u8 dstNodeId, u8 *selectRouteEntryIdx)
{
    u8 i = 0;

    if(!route_counts[dstNodeId])
    {
        return NULL;
    }
    
    for(i = 0; i < route_counts[dstNodeId]; i++)
    {
        if(NEGOTIATION_UNINITIATED == route_table[dstNodeId][i].negotiation_status)
        {
            *selectRouteEntryIdx = i;
            return &route_table[dstNodeId][i];
        }
    }

    return NULL;
    
}

void set_default_available_routes()
{
    for (int i = 0; i < MAX_VERTICES; i++)
    {
        for (int j = 0; j < route_counts[i]; j++)
        {
            if (route_table[i][j].hops == 1 || j == 0)
            {
                route_table[i][j].negotiation_status = NEGOTIATION_DEFAULT_AVAILABLE;
            }
        }
    }
}

void update_select_nego_route_to_dst_node(u8 dstNodeId, nodeMtcRouteEntryList *pLocalNodeMtcRouteList)
{
    mtcRouteEntry *pMtcRouteEntry = NULL;
    RouteEntry    *pSelectRouteEntry = NULL;
    u8 i = 0;
    u8 selectRouteEntryIdx = 0;

    if(NULL == pLocalNodeMtcRouteList)
    {
		plLog(ERR, "nw localNodeMtcRouteList is NULL ");        
        return;
    }

    if(pLocalNodeMtcRouteList->routeCount[dstNodeId] >= MAX_ROUTE_PATH_NUM)
    {
		plLog(DBG, "select mtc route count overstep");
        return;
    }

    for(i = 0; i < MAX_ROUTE_PATH_NUM; i++)
    {
        pMtcRouteEntry = &pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i];
        if(!pMtcRouteEntry->isValid)
        {
            continue;
        }

        pSelectRouteEntry = select_need_negotiation_route_entry(i, &selectRouteEntryIdx);
        if(NULL == pSelectRouteEntry)
        {
            break;
        }

        pMtcRouteEntry->isValid = 1;
        pMtcRouteEntry->roueteEntryIdx = selectRouteEntryIdx;
        pMtcRouteEntry->distance = pSelectRouteEntry->distance;
        pMtcRouteEntry->dst_node_id = i;
        pMtcRouteEntry->hops = pSelectRouteEntry->hops;
        pMtcRouteEntry->next_hop = pSelectRouteEntry->next_hop;
        pMtcRouteEntry->path_len = pSelectRouteEntry->path_len;
        memcpy(pMtcRouteEntry->path, pSelectRouteEntry->path, pSelectRouteEntry->path_len);
        pMtcRouteEntry->pathBitMap = pSelectRouteEntry->pathBitMap;
        pMtcRouteEntry->negotiation_status = pSelectRouteEntry->negotiation_status;

    }

    return;
}

void first_select_nego_route_to_dst_node(u8 dstNodeId, nodeMtcRouteEntryList                  *pLocalNodeMtcRouteList)
{
    int i = 0;
    int slectRouteCount = 0;
   
    if(!route_counts[dstNodeId])
    {
        return;
    }

    if(route_counts[dstNodeId] > MAX_ROUTE_PATH_NUM)
    {
        slectRouteCount = MAX_ROUTE_PATH_NUM;
    }
    else
    {
        slectRouteCount = route_counts[dstNodeId];
    }

    pLocalNodeMtcRouteList->routeCount[dstNodeId] = slectRouteCount;
        
    for(i = 0; i < slectRouteCount; i++)
    {
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].isValid = 1;
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].roueteEntryIdx = i;
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].distance = route_table[dstNodeId][i].distance;
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].dst_node_id = dstNodeId;
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].hops = route_table[dstNodeId][i].hops;
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].next_hop = route_table[dstNodeId][i].next_hop;
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].path_len = route_table[dstNodeId][i].path_len;
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].pathBitMap = route_table[dstNodeId][i].pathBitMap;
        memcpy(pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].path, route_table[dstNodeId][i].path, MAX_PATH_LEN);
        pLocalNodeMtcRouteList->nodeRouteEntry[dstNodeId][i].negotiation_status = route_table[dstNodeId][i].negotiation_status;     
   }

   return;
}

void first_select_nego_route(nodeMtcRouteEntryList            *pLocalNodeMtcRouteList)
{
    int i = 0;
    int j = 0;
    int slectRouteCount = 0;
    u8  ownNodeId = get_own_node_id();

    pLocalNodeMtcRouteList->used = 1;

    pLocalNodeMtcRouteList->nodeId = get_own_node_id();
    pLocalNodeMtcRouteList->nodeMtcSeq++;
    
    for(i = 0; i < MAX_VERTICES; i++)
    {
        if(!route_counts[i])
        {
            continue;
        }

        if(i == ownNodeId)
        {
            continue;
        }

        if(route_counts[i] > MAX_ROUTE_PATH_NUM)
        {
            slectRouteCount = MAX_ROUTE_PATH_NUM;
        }
        else
        {
            slectRouteCount = route_counts[i];
        }

        pLocalNodeMtcRouteList->routeCount[i] = slectRouteCount;
        
        for(j = 0; j < slectRouteCount; j++)
        {
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].isValid = 1;
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].roueteEntryIdx = j;
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].distance = route_table[i][j].distance;
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].dst_node_id = i;
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].hops = route_table[i][j].hops;
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].next_hop = route_table[i][j].next_hop;
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].path_len = route_table[i][j].path_len;
            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].pathBitMap = route_table[i][j].pathBitMap;
            memcpy(pLocalNodeMtcRouteList->nodeRouteEntry[i][j].path, route_table[i][j].path, MAX_PATH_LEN);
            
            if(NEGOTIATION_DEFAULT_AVAILABLE != route_table[i][j].negotiation_status && 
               NEGOTIATION_AVAILABLE != route_table[i][j].negotiation_status)
            {
                route_table[i][j].negotiation_status = NEGOTIATION_IN_PROGRESS;
            }

            pLocalNodeMtcRouteList->nodeRouteEntry[i][j].negotiation_status = route_table[i][j].negotiation_status;                

            
        }
    }     

    return;
}

void mtc_select_nego_route()
{
    int i = 0;
    u8  ownNodeId = get_own_node_id();
    
    nodeMtcRouteEntryList  *pLocalNodeMtcRouteList = NULL;

    pLocalNodeMtcRouteList = get_node_mtc_route_list(ownNodeId);
    if(NULL == pLocalNodeMtcRouteList)
    {
		plLog(ERR, "nw localNodeMtcRouteList is NULL ");
        return;
    }
    
    if(!pLocalNodeMtcRouteList->used)
    {
        first_select_nego_route(pLocalNodeMtcRouteList);
    }
    else
    {
        for(i = 0; i < MAX_VERTICES; i++)
        {
            if(!route_counts[i])
            {
                continue;
            }

            if(!pLocalNodeMtcRouteList->routeCount)
            {
                first_select_nego_route_to_dst_node(i, pLocalNodeMtcRouteList);
            }
            else
            {
                update_select_nego_route_to_dst_node(i, pLocalNodeMtcRouteList);
            }
        }        
    }

    g_nwMtcRouteNegoReqCxt.curMtcSeq = pLocalNodeMtcRouteList->nodeMtcSeq;
    g_nwMtcRouteNegoReqCxt.pLocalNodeMtcRoute = pLocalNodeMtcRouteList;
    
    
}

void set_route_entry_status(u8 dstNodeID, u16 routeIdx, u32 status)
{
    if(!route_counts[routeIdx])
    {
        return;
    }
    
    route_table[dstNodeID][routeIdx].negotiation_status = status;
    
}

void print_route_table(int node_count)
{
    printf("%-8s%-12s%-8s%-10s%-16s%-20s%s\n",
           "Vertex", "Distance", "Hops", "NextHop", "Congested Nodes", "Negotiation Status", "Path");
    for (int i = 0; i < node_count; i++)
    {
        printf("Vertex %d:\n", i);
        for (int j = 0; j < route_counts[i]; j++)
        {
            printf("  %-6d%-12d%-8d%-10d%-16d",
                   i,
                   route_table[i][j].distance,
                   route_table[i][j].hops,
                   route_table[i][j].next_hop,
                   route_table[i][j].congested_nodes);
            switch (route_table[i][j].negotiation_status)
            {
                case NEGOTIATION_UNINITIATED:
                    printf("%-20s", "Uninitiated");
                    break;
                case NEGOTIATION_IN_PROGRESS:
                    printf("%-20s", "In Progress");
                    break;
                case NEGOTIATION_AVAILABLE:
                    printf("%-20s", "Available");
                    break;
            }
            print_route(i, j);
            printf("\n");
        }
    }
}

void set_congested_node(int node, int is_congested)
{
    if (node >= 0 && node < MAX_VERTICES)
    {
        congested[node] = is_congested;
    }
}

uint32_t congested2bitmask()
{
    uint32_t bitmask = 0;
    for (int i = 0; i < MAX_VERTICES; i++)
    {
        if (congested[i])
        {
            bitmask |= (1u << i);
        }
    }
    return bitmask;
}

void bitmask2congested(uint32_t bitmask)
{
    for (int i = 0; i < MAX_VERTICES; i++)
    {
        congested[i] = (bitmask & (1u << i)) ? 1 : 0;
    }
}

u32 route_path_to_bitmap(const uint8_t *path, int path_len) {
    u32 bitmap = 0;
    for (int i = 0; i < path_len; i++) {
        if (path[i] < 32) {
            bitmap |= (1u << path[i]);
        }
    }
    return bitmap;
}

void update_mtc_route_table_with_congestion()
{
    for (int i = 0; i < MAX_VERTICES; i++)
    {
        for (int j = 0; j < route_counts[i]; j++)
        {
            RouteEntry* entry = &route_table[i][j];
            int new_congested_nodes = 0;
            int new_congested_list_len = 0;
            int new_congested_list[MAX_VERTICES] = {0};

            for (int k = 0; k < entry->path_len - 1; k++)
            {
                if (congested[entry->path[k]]) {
                    new_congested_nodes++;
                    new_congested_list[new_congested_list_len++] = entry->path[k];
                }
            }

            entry->congested_nodes = new_congested_nodes;
            entry->congested_list_len = new_congested_list_len;
            memcpy(entry->congested_node_list, new_congested_list, new_congested_list_len * sizeof(int));
        }
    }
}


nodeMtcRouteEntryList   *get_node_mtc_route_list(u8 nodeId)
{
    if(nodeId == UNASSIGNED_NODE_ID  || nodeId >= MAX_NODE_NUM)
    {
        return NULL;
    }
    
    return &g_nodeMtcRouteEntryList[nodeId];
}

u16 get_node_mtc_seq(u8 nodeId)
{
    if(nodeId == UNASSIGNED_NODE_ID  || nodeId >= MAX_NODE_NUM)
    {
        return 0;
    }
    
    return g_nodeMtcRouteEntryList[nodeId].nodeMtcSeq;    
}


int set_node_mtc_seq(u8 nodeId, u16 newMtcSeq)
{
    if(nodeId == UNASSIGNED_NODE_ID  || nodeId >= MAX_NODE_NUM)
    {
        return NW_ERR;
    }
    
    g_nodeMtcRouteEntryList[nodeId].nodeMtcSeq = newMtcSeq;

    return NW_OK;
}

void create_adjacent_mtc_edges_table(u32* conn_map)
{
    //1. create adjacent matrix.
    u8 i, j = 0;
    u32 ptr = 0;
    topo_t* topo = get_topology();
    
    for (i = 0; i < MAX_NODES_IN_SON; i++)
    {
        ptr = conn_map[i];
        for (j = 0; j < MAX_NODES_IN_SON; j++)
        {
            if((ptr & (1 << j)))
            {
                add_edge(i, j, evalfun(topo->topoEle[i][j]));
            }
        }
    }

    return;
}

void est_mtc_route_table()
{
    for (u8 m = 0; m < MAX_NODES_IN_SON; m++)
    {
        if (!route_counts[m])
        {
            continue;
        }
        
        insert_route_entry(m, route_table[m][0].next_hop, route_table[m][0].hops);
    }
}

void mtc_route(u32 conn_map[], u8 src)
{


    //create adjacent table.
    create_adjacent_mtc_edges_table(conn_map);
    
    mtc_dijkstra(src -1);

    set_default_available_routes();

    mtc_select_nego_route();

    est_mtc_route_table();
    return;
}


#ifdef __cplusplus
}
#endif


