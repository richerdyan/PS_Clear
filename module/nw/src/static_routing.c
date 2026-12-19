/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#ifdef __cplusplus
extern "C" {
#endif
#include   <stdio.h>
#include   <limits.h>
#include   <stdarg.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "node_infos_base.h"
#include   "nw_access.h"
#include   "routing.h"
#include   "pl_log.h"

#define UNUSED (0xff)
#undef	THIS_MODULE
#define THIS_MODULE           MODULE_NW
#ifndef WIN32
#define _UI16_MAX  (0xFFFF)
#endif

    u16 eval_cost_func(topo_matrix_ele_t value);
    u8 get_net_dist(void);
    u8 get_path_hop(u8 node_id);
    u8 static pos = 0;
    void est_route_table();
    evalfunentry evalfun = NULL;
    u8 rout_process_init(void);
    /* routing table entry status */
    u8 routingTable_entryPtr_put(RoutingTableEntry* entry);
#define MAXTRIX_SIZE (MAX_NODES_IN_SON^2)
#define UNASSIGNED_NODE_ID (0)
#ifndef OFFSETOF
#define OFFSETOF(type,field)	((u32)(unsigned long)&((type*)0)->field)
#endif
    u8 current_node_id = 0;
    u16 graph[MAX_NODES_IN_SON][MAX_NODES_IN_SON] ={ 0 };  //refer to 
    static u16 cost[MAX_NODES_IN_SON][MAX_NODES_IN_SON] = { 0 };
    static u8 prev[MAX_NODES_IN_SON] = { 0 };
    static u8 prev2[MAX_NODES_IN_SON][MAX_NODES_IN_SON] = { 0 };
    static u8 path[MAX_NODES_IN_SON][MAX_NODES_IN_SON] = { 0 };
    static RoutingTableEntry rtable[MAX_NODES_IN_SON] = { 0 };
    /* 0-based matrix index of the node the last dijkstra() ran from.  All
     * internal routing state (prev/path/rtable.dest/nextHop) is 0-based;
     * conversion to the 1-based node id happens only in find_nexthop(). */
    static u8 s_route_srcIdx = 0;
    //floyd algorithm implement
//#define V MAX_NODES_IN_SON

    /// <summary>
    ///   floyid alogrithm implememnts
    /// </summary>
    /// <param name="cost"> adjacent matrix</param>
    void floydWarshall(u16 graph[][V]) {
        u16 dist[V][V] = { 0 };

        // initial shortest most matrix
        for (int i = 0; i < V; i++)
            for (int j = 0; j < V; j++)
            {
                if (graph[i][j] == 0)
                {
                    dist[i][j] = _UI16_MAX;
                }
                else
                {
                    dist[i][j] = graph[i][j];
                }
            }
        // update the shortest most matrix
        for (int k = 0; k < V; k++)
        {
            for (int i = 0; i < V; i++)
            {
                for (int j = 0; j < V; j++)
                {
                    if (dist[i][k] != _UI16_MAX && dist[k][j] != _UI16_MAX &&
                        dist[i][k] + dist[k][j] < dist[i][j]) {
                        dist[i][j] = dist[i][k] + dist[k][j];
                        prev2[i][j] = k;  //record the path.
                    }
                }
            }
        }
        memcpy(cost, dist, sizeof(dist));
#if (1)
        //print floyd alogrithm output

#endif
    }

    //dijkstra algorithm

#define V MAX_NODES_IN_SON   

    int minDistance(u16 dist[], u16 sptset[]) {
        u16 min = _UI16_MAX;
		int min_index = -1;

        /* strictly less than INF: never select unreachable nodes */
        for (int v = 0; v < V; v++)
            if (sptset[v] == 0 && dist[v] < min)
            {
                min = dist[v];
                min_index = v;
            }

        return min_index;
    }

    /// @brief dijkstra alogrithm implements
    /// @param graph the basic neighbor nodes infomation
    /// @param src : the current device (0-based matrix index).
    void dijkstra(u16 graph[V][V], int src) {
        u16 dist[V] = { 0 };
        u16 sptset[V] = { 0 };

        for (int i = 0; i < V; i++) {
            dist[i] = _UI16_MAX;
            sptset[i] = 0;
        }

        /* prev[] must not keep stale predecessors from a previous run:
         * est_route_table() treats prev[m]==UNUSED as "no route". */
        memset(prev, UNUSED, sizeof(prev));
        s_route_srcIdx = (u8)src;

        dist[src] = 0;

        for (int count = 0; count < V - 1; count++) {
            int u = minDistance(dist, sptset);

            if (u < 0)
                break;   /* every remaining node is unreachable */
            sptset[u] = 1;

            for (int v = 0; v < V; v++)
                if (graph[u][v] && sptset[v] == 0 && dist[v] > dist[u] + graph[u][v])
                {
                    dist[v] = dist[u] + graph[u][v];
                    prev[v] = u;  //record node on path
                }
        }
        //copy the distance to the cost array.
        memcpy (cost[src], dist, V * sizeof(u16));
#if 1
        //printf("Vertex   Distance from Source\n"); //to do 0711
        for (int i = 0; i < V; i++)
        {
            if(_UI16_MAX !=dist[i])
            {
				//printf("%d     %d\n", i, dist[i]); //to do 0711
			}
                
        }
#endif        
    }
#if 1

    //configure the test data of a adjacent matrix.
      _NO_INSTRUMENT_   int test_rout_main() {
        u16 gra[V][V] = {
        {0, 4, 0, 0, 0, 0, 0, 8, 0},
        {4, 0, 8, 0, 0, 0, 0, 11, 0},
        {0, 8, 0, 7, 0, 4, 0, 0, 2},
        {0, 0, 7, 0, 9, 14, 0, 0, 0},
        {0, 0, 0, 9, 0, 10, 0, 0, 0},
        {0, 0, 4, 14, 10, 0, 2, 0, 0},
        {0, 0, 0, 0, 0, 2, 0, 1, 6},
        {8, 11, 0, 0, 0, 0, 1, 0, 7},
        {0, 0, 2, 0, 0, 0, 6, 7, 0}
                          };

        rout_process_init();
        //to calculat the distance from currentid to others.
        dijkstra(gra, current_node_id);
        plLog(TRC,"prev:");
        for (u8 n = 0; n < 9; n++)
        {
            plLog(INF,"%u ",prev[n]);
        }
        plLog(INF,"\n");
        est_route_table();
        for (u8 m = 0; m < 9; m++)
        {
            get_path_hop(m);
        }
        for (u8 m = 0; m < 9; m++)
        {
            plLog(INF,"to node %d : %d %d %d %d \n",m,path[m][0], path[m][1], path[m][2],path[m][3]);
        }
        u8 m = get_net_dist();
        plLog(INF,"max hop in net %d\n",m); //to do 0711

        //check route table.
        plLog(INF,"route info:\n"); //to do 0711
        for (m = 0; m < MAX_NODES_IN_SON; m++)
        {
            if(UNUSED!=rtable[m].dest)
            {
                plLog(INF,"dest=%02d count=%02d nexhop=%02d\n", rtable[m].dest, rtable[m].hopCount, rtable[m].nextHop); //to do 0711
			}
               
        }


        //test floyd algorithm
        floydWarshall(gra);
        return 0;
    }
#endif
    
    /// <summary>
    /// to calculate the network topo,get max node counts in the path.
    /// </summary>
    /// <param name=""></param>
    /// <returns>return the max hops in all paths.</returns>
      _NO_INSTRUMENT_   u8 get_net_dist(void)
    {
        u8 max_hop = 0;
        u8 n = 0;
        for (u8 m = 0; m < MAX_NODES_IN_SON; m++)
        {
            /* Use the route table hop count as the primary source.  The
             * path[]/prev[] arrays are rebuilt by routing-table maintenance
             * and can be stale when the MAC fills a relay header, which made
             * a two-hop 2->1->3 packet carry routeHopRemains=0 and get
             * discarded by rx_send_data_to_tx(). */
            n = get_path_hop(m);
            if (rtable[m].hopCount > n)
            {
                n = rtable[m].hopCount;
            }
            if ((rtable[m].hopCount > 0) && (rtable[m].nextHop != (u8)m) && (n < 2))
            {
                n = 2;
            }
            max_hop = (max_hop >= n) ? max_hop : n;
        }
        /* Routing maintenance can briefly expose an incomplete distance
         * table while a relay is being forwarded.  Never shrink the header
         * allowance below the configured domain width - 1; this is an upper
         * bound (packets still use their real destination/next hop), and it
         * prevents a valid two-hop relay from carrying routeHopRemains=0. */
        if ((max_node_cnt > 1U) && (max_hop < (u8)(max_node_cnt - 1U)))
        {
            max_hop = (u8)(max_node_cnt - 1U);
        }
        return max_hop;
    }

    /// <summary>
    /// get hops in one path (direct neighbor = 1).  Returns 0 when no route.
    /// </summary>
    /// <param name="node_id">0-based matrix index of the destination</param>
    /// <returns>hops</returns>
      _NO_INSTRUMENT_   u8 get_path_hop(u8 node_id)
    {
        u8 n = 0;
        if (prev[node_id] == UNUSED)
            return 0;
        while ((n < MAX_NODES_IN_SON) && (path[node_id][n] != UNUSED))
            n++;
        return (u8)(n + 1);   /* intermediate nodes + final hop */
    }

    /// <summary>
    ///  add a new router entry into router table.
    ///  note: currently only support a dest node mapping to one entry in table.
    /// </summary>
    /// <param name="entry">to a dest node router info</param>
    /// <returns>sucess.</returns>
      _NO_INSTRUMENT_   u8 routingTable_entryPtr_put(RoutingTableEntry* entry)
    {
        memcpy(&rtable[entry->dest], entry, sizeof(RoutingTableEntry));
        return 0;
    }

#if 0
#define ROUTE_INFO_CPY(pentry,dest_node,next_hop,hop_count)  \
       ((RoutingTableEntry*)pentry)->dest =  dest_node;   \
       ((RoutingTableEntry*)pentry)->nextHop = next_hop;  \
       ((RoutingTableEntry*)pentry)->hopCount = hop_count;   \
       ((RoutingTableEntry*)pentry)->expirationTime  =-1;\
       ((RoutingTableEntry*)pentry)->status =  (Route_Status_Type)ACTIVE; \
       ((RoutingTableEntry*)pentry)->listOfPrecursors = NULL;
#endif 

#define ROUTE_INFO_CPY(pentry,dest_node,next_hop,hop_count,pstruct)  \
       ((pstruct*)pentry)->dest =  dest_node;   \
       ((pstruct*)pentry)->nextHop = next_hop;  \
       ((pstruct*)pentry)->hopCount = hop_count;   \
       ((pstruct*)pentry)->expirationTime  =-1;\
       ((pstruct*)pentry)->status =  (Route_Status_Type)ACTIVE; \
       ((pstruct*)pentry)->listOfPrecursors = NULL;
    
    /// <summary>
    /// insert the routes into table
    /// </summary>
    /// <param name="dest_node">the destination node to which a path found (0-based)</param>
    /// <param name="next_hop"> the next node that is in the path (0-based)</param>
    /// <param name="hop_count">the hop count of this path (direct neighbor = 1)</param>
    void insert_route_entry(u8 dest_node, u8 next_hop, u8 hop_count)
    {
        RoutingTableEntry entry = { 0 };

        ROUTE_INFO_CPY(&entry, dest_node, next_hop, hop_count, RoutingTableEntry);
        routingTable_entryPtr_put(&entry);
    }

    /// <summary>
    /// to record the intermediate nodes from source to dest.used recursive funtion.
    /// </summary>
    /// <param name="prenode"> the precursor list from current node to source node</param>
    /// <param name="curr_node">the node from which the next hop comes </param>
    /// <param name="dest_node">the node to which a route record </param>
    /*
    void record_path(u8 prenode, u8 curr_node, u8 dest_node)
    {
        DEBUG_PRINTF("pre %d curr %d dest %d\n", prenode, curr_node, dest_node);
        if (prenode != curr_node && UNUSED!=prenode)
        {
            record_path(prev[prenode], curr_node, dest_node);
            DEBUG_PRINTF("dest 0x%x\n", dest_node);
            path[dest_node][pos++] = prenode;
            DEBUG_PRINTF("pos %d  node %d\n", pos - 1, prenode);
        }
        return;
    }
    */
    /// <summary>
    /// to record the intermediate nodes from source to dest.use buffer to implement.
    /// All indices are 0-based matrix indices.
    /// </summary>
    /// <param name="prenode">the precursor list from current node to source node</param>
    /// <param name="src_node">0-based index of the node dijkstra ran from </param>
    /// <param name="dest_node">the node to which a route record</param>
    /// <returns>number of intermediate nodes (0 for a direct neighbor)</returns>
    static u8 record_path(u8 prenode, u8 src_node, u8 dest_node)
    {
        plLog(TRC,"pre %d src %d dest %d\n", prenode, src_node, dest_node);
        u8 temp_buffer[MAX_NODES_IN_SON] = { 0 };
        u8 p = 0;
        s8 m, n;
        memset(temp_buffer,UNUSED,sizeof(temp_buffer));

        while (prenode != src_node && UNUSED != prenode && p < MAX_NODES_IN_SON)
        {
            temp_buffer[p++] = prenode;
            prenode = prev[prenode];
            plLog(TRC,"prev 0x%x\n",prenode);
        }
        plLog(TRC,"dest 0x%x\n", dest_node);
        for(m = (s8)(p-1),n=0; m >= 0; m--,n++)
        {
            path[dest_node][n] = temp_buffer[m];
        }
        /* terminate so get_path_hop() and re-runs never see stale tail nodes */
        path[dest_node][p] = UNUSED;
        return p;
    }

    /// <summary>
    /// create the router table.
    /// </summary>
    void est_route_table()
    {
        /* drop entries left over from a previous topology before rebuilding */
        for (u8 m = 0; m < MAX_NODES_IN_SON; m++)
        {
            memset(&rtable[m], 0, sizeof(RoutingTableEntry));
            memset(&rtable[m], 0xff, OFFSETOF(RoutingTableEntry, listOfPrecursors));
        }
        for (u8 m = 0; m < MAX_NODES_IN_SON; m++)
        {
            u8 interCnt;
            if (m == s_route_srcIdx)
                continue;
            if (prev[m] == UNUSED)
                continue;
            interCnt = record_path(prev[m], s_route_srcIdx, m);
            plLog(TRC,"path 0x%x 0x%x 0x%x 0x%x\n", path[m][0], path[m][1], path[m][2], path[m][3]);
            /* path[m][0] is the first hop out of the source; a direct
             * neighbor has no intermediate node, so its next hop is the dest
             * itself. */
            insert_route_entry(m, (interCnt == 0) ? m : path[m][0], (u8)(interCnt + 1));
            pos = 0;
        }
    }

    /// <summary>
    /// to find an rout entry for a dest
    /// </summary>
    /// <param name="dest">the destination find in route table</param>
    /// <returns> RouintTable entry address  otherwise NULL</returns>
      _NO_INSTRUMENT_   RoutingTableEntry* find_route_entry(u8 dest)
    {
        for (u8 m = 0; m < MAX_NODES_IN_SON; m++)
        {
            if (rtable[m].dest == dest)
                return &rtable[m];
        }
        return NULL;
    }

    /// <summary>
    ///  to find the next hop ID from dest
    /// </summary>
    /// <param name="dest"> dest id</param>
    /// <returns> 0: not found next hop id
    ///           others: found next hop id</returns>
      _NO_INSTRUMENT_   u8 find_nexthop(u8 dest)
    {
#if 0
        return dest;
#endif

        RoutingTableEntry* entry = NULL;
        entry = find_route_entry(dest -1); // to decrease by 1 and get the index in adjacent matrix
        if (entry)
            return entry->nextHop +1;   //plus 1 
        else
            return UNASSIGNED_NODE_ID;
    }
    /// @brief find an backup route once the shortest path works failed.
    /// @param dest:the destion node
    /// @return 
    /// TODO: further coding
      _NO_INSTRUMENT_   u8 find_bakup_route(u8 dest)
    {
        // firstly to check the node  on which that the service is broken.
        return 0;
    }

    /// <summary>
    /// initializtion process for router procedure
    /// </summary>
    /// <param name=""></param>
    /// <returns></returns>
    u8 rout_process_init(void)
    {
        evalfun = eval_cost_func;
        memset(prev,UNUSED,sizeof(prev));
        memset(path, UNUSED, sizeof(path));
        memset(rtable, 0, sizeof(rtable));

        u32 len = OFFSETOF(RoutingTableEntry,listOfPrecursors);

        //note: below is only for test purpose ,to set some fields non-zero.
        for (int u = 0; u < MAX_NODES_IN_SON; u++)
        {
            //partly initialize with 0xff
            memset(&rtable[u], 0xff, len);
            
        }
        return 0;
    }

// to set the threshhold of the signal quality level.
#define SUPPER_STAUS  (1)
#define GOOD_STATUS   (2)
#define NORMAL_STATUS (4)
#define WORSE_STATUS  (8)
#define SUPPER_LEVEL  (20)
#define GOOD_LEVEL    (10)
#define NORMAL_LEVEL  (0)
    /// <summary>
    ///  to calucation the cost between 2 successive nodes.
    /// </summary>
    /// <param name="value">a structure to store mesurement varibles</param>
    /// <returns>cost value</returns>
      _NO_INSTRUMENT_   u16 eval_cost_func(topo_matrix_ele_t value)
    {
        if (value.snr >= SUPPER_LEVEL)
            return SUPPER_STAUS;
        else if ((value.snr < SUPPER_LEVEL) && (value.snr >= GOOD_LEVEL))
            return GOOD_STATUS;
        else if ((value.snr < GOOD_LEVEL) && (value.snr >= NORMAL_LEVEL))
            return NORMAL_STATUS;
        else
            return WORSE_STATUS;        
    }

    /// <summary>
    ///  to create adjacency matirx
    /// </summary>
    /// <param name="ptopo"></param>
    /// <returns>0 success</returns>
    /*  currently not used 
    u8 rout_creat_map_from_topo(topo_t* ptopo)
    {
        memcpy(graph, ptopo->connectMap, sizeof(ptopo->connectMap));
        if (osalSemPend(&topo_sem))
        {
            for (u8 m = 0; m < MAX_NODES_IN_SON; m++)
                for (u8 n = 0; n < MAX_NODES_IN_SON; n++)
                {
                    cost[m][n] = evalfun(ptopo->topoEle[m][n]);
                }
        }
        osalSemPost(&topo_sem);
        return 0;
    }
    */

    /// <summary>
    /// create adjacent matrix upon connection map.
    /// </summary>
    /// <param name="conn_map"></param>
    void create_adjacent_table(u32* conn_map)
    {
        //1. create adjacent matrix.
        u8 i, j = 0;
        u32 ptr = 0;
        for (i = 0; i < MAX_NODES_IN_SON; i++)
        {
            ptr = conn_map[i];
            for (j = 0; j < MAX_NODES_IN_SON; j++)
            {
                graph[i][j] = (ptr & (1 << j)) ? 1 : 0;
            }
        }
        //2. create cost matrix between 2 neighbors
        // cost evaluation function is dynamical.
        topo_t* topo = get_topology();
        for (u8 m = 0; m < MAX_NODES_IN_SON; m++)
            for (u8 n = 0; n < MAX_NODES_IN_SON; n++)
            {
                if((graph[m][n])&&(m!=n))
                    graph[m][n] = evalfun(topo->topoEle[m][n]);
            }
    }

    void static_route(u32 conn_map[], u8 src)
    {
        //create adjacent table.
        create_adjacent_table(conn_map);
        //calc shortest path from current nodes to others.
        dijkstra(graph, src-1);
        //create router table.
        est_route_table();

        return;
    }


    /// <summary>
    ///  a interface to create the routing upon the current node's direct connections with other nodes.
    /// </summary>
    /// <param name="conn_map"> at most 32 nodes connections with each other </param>
    /// <param name="src">current node id ,must greater than 0</param>
    void estab_router(u32 conn_map[], u8 src)
    {
        if(src==0)
        {
        	plLog(ERR,"node id not valid");
        	return;
        }

        static_route(conn_map, src);

        return;
    }
    /// <summary>
    /// to copy data from test script to the programing memmory sapce.
    /// </summary>
    /// <param name="ptr">the sorce data</param>
    /// <param name="dst">global variable name</param>
    /// <returns>sucess or failure</returns>
      _NO_INSTRUMENT_   u8 test_router_memcpy(u8* ptr, char* dst)
    {
        if (0 == strcmp(dst, "graph"))
        {
            memcpy(graph, (const void*)ptr, sizeof(graph));
        }
        return 0;
    }

    void test_router_table_memcpy(RoutingTableEntry *pDst)
    {
        memcpy((void *)pDst, (void *)rtable, sizeof(rtable));
    }

    /// <summary>
    ///   only for test purpose.
    /// </summary>
    /// <param name="dst"></param>
    /// <returns>the address of variable</returns>
      _NO_INSTRUMENT_   u8* test_router_get_addr(char* dst)
    {
        if (0 == strcmp(dst, "RoutingTableEntry"))
        {
            return (u8*)rtable;
        }
        return NULL;
    }
    
#ifdef __cplusplus
}
#endif