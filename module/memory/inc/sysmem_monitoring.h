/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef __SYSMEM_MONITORING_H__
#define __SYSMEM_MONITORING_H__

#include "sysmem.h"

#ifdef SYS_MEM_MONITOR_ENABLED

#define MEM_MON_BY_MODULE
#define MEM_MON_BY_THREAD
#define MEM_MON_BY_POOL

#if defined(SYS_MEM_CNFG_PROTECTION)
 #define MEM_CHECK_OVERFLOW
#endif

#define MEM_MONITOR_PERIOD_MS				   50	/* log mem usage every 50 ms */
#define MEM_PRINT_PERIOD_MS					1000	/* 10000 print out memory stats every 10 sec. */
#define MEM_MONITOR_PRINT_PERIOD_MULTIPLE	(MEM_PRINT_PERIOD_MS / MEM_MONITOR_PERIOD_MS)

extern void SysMem_StartMonitoringTask(void);


#ifdef MEM_MON_BY_MODULE

typedef struct MemMon_Module_Info
{
    s32 SysMallocSize;
    s32 SysMaxMallocSize;

    s32 L1cMallocSize;
    s32 L1cMaxMallocSize;

    s32 MacMallocSize;
    s32 MacMaxMallocSize;
  
    s32 NwMallocSize;
    s32 NwMaxMallocSize;
    
    s32 AppMallocSize;
    s32 AppMaxMallocSize;
    
    s32 RouteMallocSize;
    s32 RouteMaxMallocSize;

} tMemMon_Module_Info;

typedef struct MemMon_Module_MAxEver_Info
{
    s32 SysMaxEverMallocSize;
    s32 L1cMaxEverMallocSize;
    s32 MacMaxEverMallocSize;
    s32 NwMaxEverMallocSize;
    s32 AppMaxEverMallocSize;
    s32 RouteMaxEverMallocSize;

} tMemMon_Module_MaxEver_Info;


extern void SysMem_LogAlloc_Module(char * filename, u32 size);

#endif /* MEM_MON_BY_MODULE */


#ifdef MEM_MON_BY_THREAD

typedef struct MemMon_Thread_Info
{
	s32 L1c_TaskAllocSize;
	s32 L1c_TaskMaxAllocSize;
	s32 L1c_TaskStackUsage;
	s32 L1c_TaskMaxStackUsage;

    s32 Mac_Tx_TaskAllocSize;
	s32 Mac_Tx_TaskMaxAllocSize;
	s32 Mac_Tx_TaskStackUsage;
	s32 Mac_Tx_TaskMaxStackUsage;
	
	s32 Mac_Rx_TaskAllocSize;
	s32 Mac_Rx_TaskMaxAllocSize;
	s32 Mac_Rx_TaskStackUsage;
	s32 Mac_Rx_TaskMaxStackUsage;
	
	s32 Nw_TaskAllocSize;
	s32 Nw_TaskMaxAllocSize;
	s32 Nw_TaskStackUsage;
	s32 Nw_TaskMaxStackUsage;
	
	s32 Topo_Route_TaskAllocSize;
	s32 Topo_Route_TaskMaxAllocSize;
	s32 Topo_Route_TaskStackUsage;
	s32 Topo_Route_TaskMaxStackUsage;
	
	s32 App_TaskAllocSize;
	s32 App_TaskMaxAllocSize;
	s32 App_TaskStackUsage;
	s32 App_TaskMaxStackUsage;
	
	s32 Print_TaskAllocSize;
	s32 Print_TaskMaxAllocSize;
	s32 Print_TaskStackUsage;
	s32 Print_TaskMaxStackUsage;
	

	s32 Other_TaskAllocSize;
	s32 Other_TaskMaxAllocSize;
	s32 Other_TaskStackUsage;
	s32 Other_TaskMaxStackUsage;

} tMemMon_Thread_Info;

extern void SysMem_LogAlloc_Thread(char * threadName, u32 size);
extern void SysMem_LogThreadStackUsage(void);

#endif /* MEM_MON_BY_THREAD */


#ifdef MEM_MON_BY_POOL
extern void SysMem_LogAlloc_Pool(MEM_POOL_TYPES_E poolType, u32 totalBlocks, u32 numAllocBlocks, u32 blockSize, u32 maxAllocBlocks, u32 maxAllocSize);
#endif

#endif /* SYS_MEM_MONITOR_ENABLED */

#endif /* __SYSMEM_MONITORING_H__ */

