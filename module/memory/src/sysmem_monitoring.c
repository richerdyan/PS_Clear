/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/


/********************************STANDARD INCLUDES**************************************/
#include <stdio.h>
#include <string.h>

/********************************PROJECT INCLUDES***************************************/
#include "sysmem.h"
#include "sysmem_monitoring.h"
#include "os_porting.h"
#include "ps_sw_config.h"

#ifdef SYS_MEM_MONITOR_ENABLED

static OSAL_TASK gTaskMonitoring;
static OSAL_TASK gTaskChecking;

#ifdef MEM_MON_BY_MODULE

/*************************************DATA STRUCTURE**************************************/
typedef struct _misc_module_info
{
    char fileName[256];
    int size;
    int maxSize;
}tMiscModuleInfo;

/*************************************GLOBAL********************************************/
static tMiscModuleInfo gMiscModInfo [16];
static int firstAvailable = 0;
static tMemMon_Module_Info MemMon_ModuleInfo;
static tMemMon_Module_MaxEver_Info MemMon_Module_MaxEver_Info = {0};

/**********************************PUBLIC FUNCTION DEFINITIONS**************************/

/*****************************************************************************
*  Function:    SysMem_ResetAllModuleMonitoringInfo
*
*  Parameters:  None
*
*  Returns:     None
*
*  Description: Reset both max and current module memory monitoring info
*
*****************************************************************************/
static void SysMem_ResetAllModuleMonitoringInfo()
{
    memset(&MemMon_ModuleInfo, 0, sizeof(tMemMon_Module_Info));

    memset(gMiscModInfo, 0, sizeof(gMiscModInfo));
    firstAvailable = 0;
}

/*****************************************************************************
*  Function:    SysMem_ResetModuleMonitoringCurrentInfo
*
*  Parameters:  None
*
*  Returns:     None
*
*  Description: Reset current memory monitoring info
*
*****************************************************************************/
static void SysMem_ResetModuleMonitoringCurrentInfo()
{
    MemMon_ModuleInfo.L1cMallocSize = 0;
    MemMon_ModuleInfo.MacMallocSize = 0;
    MemMon_ModuleInfo.NwMallocSize = 0;
    MemMon_ModuleInfo.AppMallocSize = 0;
    MemMon_ModuleInfo.RouteMallocSize = 0;
    MemMon_ModuleInfo.SysMallocSize = 0;
}

#endif /* MEM_MON_BY_MODULE */


#ifdef MEM_MON_BY_THREAD

static tMemMon_Thread_Info MemMon_ThreadInfo;

/*****************************************************************************
*  Function:    SysMem_ResetAllThreadMonitoringInfo
*
*  Parameters:  None
*
*  Returns:     None
*
*  Description: Reset All memory monitoring info
*
*****************************************************************************/
static void SysMem_ResetAllThreadMonitoringInfo()
{
    memset(&MemMon_ThreadInfo, 0, sizeof(tMemMon_Thread_Info));
}

/*****************************************************************************
*  Function:    SysMem_ResetThreadMonitoringCurrentInfo
*
*  Parameters:  None
*
*  Returns:     None
*
*  Description: Reset memory monitoring info
*
*****************************************************************************/
static void SysMem_ResetThreadMonitoringCurrentInfo()
{
    // task
    MemMon_ThreadInfo.L1c_TaskAllocSize = 0;
    MemMon_ThreadInfo.L1c_TaskStackUsage = 0;
    
    MemMon_ThreadInfo.Mac_Tx_TaskAllocSize = 0;
    MemMon_ThreadInfo.Mac_Tx_TaskStackUsage = 0;
    
    MemMon_ThreadInfo.Mac_Rx_TaskAllocSize = 0;
    MemMon_ThreadInfo.Mac_Rx_TaskStackUsage = 0;
    
    MemMon_ThreadInfo.Nw_TaskAllocSize = 0;
    MemMon_ThreadInfo.Nw_TaskStackUsage = 0;
    
    MemMon_ThreadInfo.Topo_Route_TaskAllocSize = 0;
    MemMon_ThreadInfo.Topo_Route_TaskStackUsage = 0;
    
    MemMon_ThreadInfo.App_TaskAllocSize = 0;
    MemMon_ThreadInfo.App_TaskStackUsage = 0;
    
    MemMon_ThreadInfo.Print_TaskAllocSize = 0;
    MemMon_ThreadInfo.Print_TaskStackUsage = 0;
    

    MemMon_ThreadInfo.Other_TaskAllocSize = 0;
    MemMon_ThreadInfo.Other_TaskStackUsage = 0;
}

#endif /* MEM_MON_BY_THREAD */

#if (defined(MEM_MON_BY_MODULE) || defined(MEM_MON_BY_THREAD) || defined(MEM_MON_BY_POOL))

/*****************************************************************************
*  Function:    SysMem_Monitor
*
*  Parameters:  
*               pArgs: pointer to user-specified data
*
*  Returns:     None
*
*  Description: Reset memory monitoring info
*
*****************************************************************************/
static void SysMem_Monitor(ul32 taskInPara)
{
    THREAD_STATS_INIT;
    float value, total;
    float value2, total2;
    static u16 numperiods=0;
    int i;

    while (1) 
    {
        osalTaskSleep(10);
        numperiods++;
		THREAD_STATS_ENTER(taskInPara-1);

        CountMemAllocations();

#ifdef MEM_MON_BY_MODULE
        
        /* Collect max memory usage info */

        if (MemMon_ModuleInfo.L1cMaxMallocSize < MemMon_ModuleInfo.L1cMallocSize)
        {
            MemMon_ModuleInfo.L1cMaxMallocSize = MemMon_ModuleInfo.L1cMallocSize;
        }
        if (MemMon_Module_MaxEver_Info.L1cMaxEverMallocSize < MemMon_ModuleInfo.L1cMallocSize)
        {
            MemMon_Module_MaxEver_Info.L1cMaxEverMallocSize = MemMon_ModuleInfo.L1cMallocSize;
        }

        if (MemMon_ModuleInfo.MacMaxMallocSize < MemMon_ModuleInfo.MacMallocSize)
        {
            MemMon_ModuleInfo.MacMaxMallocSize = MemMon_ModuleInfo.MacMallocSize;
        }
        if (MemMon_Module_MaxEver_Info.MacMaxEverMallocSize < MemMon_ModuleInfo.MacMallocSize)
        {
            MemMon_Module_MaxEver_Info.MacMaxEverMallocSize = MemMon_ModuleInfo.MacMallocSize;
        }

        if (MemMon_ModuleInfo.NwMaxMallocSize < MemMon_ModuleInfo.NwMallocSize)
        {
            MemMon_ModuleInfo.NwMaxMallocSize = MemMon_ModuleInfo.NwMallocSize;
        }
        if (MemMon_Module_MaxEver_Info.NwMaxEverMallocSize < MemMon_ModuleInfo.NwMallocSize)
        {
            MemMon_Module_MaxEver_Info.NwMaxEverMallocSize = MemMon_ModuleInfo.NwMallocSize;
        }

        if (MemMon_ModuleInfo.AppMaxMallocSize < MemMon_ModuleInfo.AppMallocSize)
        {
            MemMon_ModuleInfo.AppMaxMallocSize = MemMon_ModuleInfo.AppMallocSize;
        }
        if (MemMon_Module_MaxEver_Info.AppMaxEverMallocSize < MemMon_ModuleInfo.AppMallocSize)
        {
            MemMon_Module_MaxEver_Info.AppMaxEverMallocSize = MemMon_ModuleInfo.AppMallocSize;
        }

        if (MemMon_ModuleInfo.RouteMaxMallocSize < MemMon_ModuleInfo.RouteMallocSize)
        {
            MemMon_ModuleInfo.RouteMaxMallocSize = MemMon_ModuleInfo.RouteMallocSize;
        }
        if (MemMon_Module_MaxEver_Info.RouteMaxEverMallocSize < MemMon_ModuleInfo.RouteMallocSize)
        {
            MemMon_Module_MaxEver_Info.RouteMaxEverMallocSize = MemMon_ModuleInfo.RouteMallocSize;
        }

        if (MemMon_ModuleInfo.SysMaxMallocSize < MemMon_ModuleInfo.SysMallocSize)
        {
            MemMon_ModuleInfo.SysMaxMallocSize = MemMon_ModuleInfo.SysMallocSize;
        }
        if (MemMon_Module_MaxEver_Info.SysMaxEverMallocSize < MemMon_ModuleInfo.SysMallocSize)
        {
            MemMon_Module_MaxEver_Info.SysMaxEverMallocSize = MemMon_ModuleInfo.SysMallocSize;
        }

        for(i = 0; i < 16; i++)
        {
            if(gMiscModInfo[i].size > gMiscModInfo[i].maxSize)
            {
                gMiscModInfo[i].maxSize = gMiscModInfo[i].size;
            }

            gMiscModInfo[i].size = 0;   // reset at the same palce...
        }

        /* Reset counts of current memory usage */
        SysMem_ResetModuleMonitoringCurrentInfo();

#endif /* MEM_MON_BY_MODULE */


#ifdef MEM_MON_BY_THREAD

        // task heap usage

        if(MemMon_ThreadInfo.L1c_TaskMaxAllocSize < MemMon_ThreadInfo.L1c_TaskAllocSize)
        {
            MemMon_ThreadInfo.L1c_TaskMaxAllocSize = MemMon_ThreadInfo.L1c_TaskAllocSize;
        }
        
        if(MemMon_ThreadInfo.Mac_Tx_TaskMaxAllocSize < MemMon_ThreadInfo.Mac_Tx_TaskAllocSize)
        {
            MemMon_ThreadInfo.Mac_Tx_TaskMaxAllocSize = MemMon_ThreadInfo.Mac_Tx_TaskAllocSize;
        }
        
        if(MemMon_ThreadInfo.Mac_Rx_TaskMaxAllocSize < MemMon_ThreadInfo.Mac_Rx_TaskAllocSize)
        {
            MemMon_ThreadInfo.Mac_Rx_TaskMaxAllocSize = MemMon_ThreadInfo.Mac_Rx_TaskAllocSize;
        }
        
        if(MemMon_ThreadInfo.Nw_TaskMaxAllocSize < MemMon_ThreadInfo.Nw_TaskAllocSize)
        {
            MemMon_ThreadInfo.Nw_TaskMaxAllocSize = MemMon_ThreadInfo.Nw_TaskAllocSize;
        }
        
        if(MemMon_ThreadInfo.Topo_Route_TaskMaxAllocSize < MemMon_ThreadInfo.Topo_Route_TaskAllocSize)
        {
            MemMon_ThreadInfo.Topo_Route_TaskMaxAllocSize = MemMon_ThreadInfo.Topo_Route_TaskAllocSize;
        }
        
        if(MemMon_ThreadInfo.App_TaskMaxAllocSize < MemMon_ThreadInfo.App_TaskAllocSize)
        {
            MemMon_ThreadInfo.App_TaskMaxAllocSize = MemMon_ThreadInfo.App_TaskAllocSize;
        }
        
        if(MemMon_ThreadInfo.Print_TaskMaxAllocSize < MemMon_ThreadInfo.Print_TaskAllocSize)
        {
            MemMon_ThreadInfo.Print_TaskMaxAllocSize = MemMon_ThreadInfo.Print_TaskAllocSize;
        }
        
        
        
        if(MemMon_ThreadInfo.Other_TaskMaxAllocSize < MemMon_ThreadInfo.Other_TaskAllocSize)
        {
            MemMon_ThreadInfo.Other_TaskMaxAllocSize = MemMon_ThreadInfo.Other_TaskAllocSize;
        }

        // task stack usage
        
        if(MemMon_ThreadInfo.L1c_TaskMaxStackUsage < MemMon_ThreadInfo.L1c_TaskStackUsage)
        {
            MemMon_ThreadInfo.L1c_TaskMaxStackUsage = MemMon_ThreadInfo.L1c_TaskStackUsage;
        }
        
        if(MemMon_ThreadInfo.Mac_Tx_TaskMaxStackUsage < MemMon_ThreadInfo.Mac_Tx_TaskStackUsage)
        {
            MemMon_ThreadInfo.Mac_Tx_TaskMaxStackUsage = MemMon_ThreadInfo.Mac_Tx_TaskStackUsage;
        }
        
        if(MemMon_ThreadInfo.Mac_Rx_TaskMaxStackUsage < MemMon_ThreadInfo.Mac_Rx_TaskStackUsage)
        {
            MemMon_ThreadInfo.Mac_Rx_TaskMaxStackUsage = MemMon_ThreadInfo.Mac_Rx_TaskStackUsage;
        }
        
        if(MemMon_ThreadInfo.Nw_TaskMaxStackUsage < MemMon_ThreadInfo.Nw_TaskStackUsage)
        {
            MemMon_ThreadInfo.Nw_TaskMaxStackUsage = MemMon_ThreadInfo.Nw_TaskStackUsage;
        }
        
        if(MemMon_ThreadInfo.Topo_Route_TaskMaxStackUsage < MemMon_ThreadInfo.Topo_Route_TaskStackUsage)
        {
            MemMon_ThreadInfo.Topo_Route_TaskMaxStackUsage = MemMon_ThreadInfo.Topo_Route_TaskStackUsage;
        }
        
        if(MemMon_ThreadInfo.App_TaskMaxStackUsage < MemMon_ThreadInfo.App_TaskStackUsage)
        {
            MemMon_ThreadInfo.App_TaskMaxStackUsage = MemMon_ThreadInfo.App_TaskStackUsage;
        }
        
        if(MemMon_ThreadInfo.Print_TaskMaxStackUsage < MemMon_ThreadInfo.Print_TaskStackUsage)
        {
            MemMon_ThreadInfo.Print_TaskMaxStackUsage = MemMon_ThreadInfo.Print_TaskStackUsage;
        }

        if(MemMon_ThreadInfo.Other_TaskMaxStackUsage < MemMon_ThreadInfo.Other_TaskStackUsage)
        {
            MemMon_ThreadInfo.Other_TaskMaxStackUsage = MemMon_ThreadInfo.Other_TaskStackUsage;
        }

        SysMem_ResetThreadMonitoringCurrentInfo();

#endif /* MEM_MON_BY_THREAD */


        if (numperiods == MEM_MONITOR_PRINT_PERIOD_MULTIPLE)
        {
            PRINT("\n******************************************\n\n");

#ifdef MEM_MON_BY_MODULE

            PRINT("\n----- Per Module Aollocation Summary -----\n\n");

            total = 0.0;
            total2 = 0.0;

            value = (float) MemMon_ModuleInfo.L1cMaxMallocSize;
            total += value;
            value2 = (float) MemMon_Module_MaxEver_Info.L1cMaxEverMallocSize;
            total2 += value2;
            PRINT("L1c Memory usage = %0.2f kB (Max. ever = %0.2f kB)\n", value / 1024, value2 / 1024);

            value = (float) MemMon_ModuleInfo.MacMaxMallocSize;
            total += value;
            value2 = (float) MemMon_Module_MaxEver_Info.MacMaxEverMallocSize;
            total2 += value2;
            PRINT("MAC Memory usage = %0.2f kB (Max. ever = %0.2f kB)\n", value / 1024, value2 / 1024);


            value = (float) MemMon_ModuleInfo.NwMaxMallocSize;
            total += value;
            value2 = (float) MemMon_Module_MaxEver_Info.NwMaxEverMallocSize;
            total2 += value2;
            PRINT("Nw Memory usage = %0.2f kB (Max. ever = %0.2f kB)\n", value / 1024, value2 / 1024);

            value = (float) MemMon_ModuleInfo.AppMaxMallocSize;
            total += value;
            value2 = (float) MemMon_Module_MaxEver_Info.AppMaxEverMallocSize;
            total2 += value2;
            PRINT("App Memory usage = %0.2f kB (Max. ever = %0.2f kB)\n", value / 1024, value2 / 1024);

            value = (float) MemMon_ModuleInfo.RouteMaxMallocSize;
            total += value;
            value2 = (float) MemMon_Module_MaxEver_Info.RouteMaxEverMallocSize;
            total2 += value2;
            PRINT("Route Memory usage = %0.2f kB (Max. ever = %0.2f kB)\n", value / 1024, value2 / 1024);

            value = (float) MemMon_ModuleInfo.SysMaxMallocSize;
            total += value;
            value2 = (float) MemMon_Module_MaxEver_Info.SysMaxEverMallocSize;
            total2 += value2;
            PRINT("General (unknown module) Memory usage = %0.2f kB (Max. ever = %0.2f kB)\n", value / 1024, value2 / 1024);

            for(i = 0; i < 16; i++)
            {
                PRINT("File %s allocated %d bytes at max. \n", gMiscModInfo[i].fileName, gMiscModInfo[i].maxSize);
            }

            PRINT("\nTotal Memory usage = %0.2f kB\n\n", total / 1024);

            /* reset counters */
            SysMem_ResetAllModuleMonitoringInfo();

#endif /* MEM_MON_BY_MODULE */


#ifdef MEM_MON_BY_THREAD

            PRINT("\n----- Per Thread Heap Aollocation Summary -----\n\n");

            total = 0;
            
            value = (float) MemMon_ThreadInfo.L1c_TaskMaxAllocSize;
            total += value;
            PRINT("L1c Task memory usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Mac_Tx_TaskMaxAllocSize;
            total += value;
            PRINT("mac tx Task memory usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Mac_Rx_TaskMaxAllocSize;
            total += value;
            PRINT("mac rx memory usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Nw_TaskMaxAllocSize;
            total += value;
            PRINT("Nw Task memory usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Topo_Route_TaskAllocSize;
            total += value;
            PRINT("topo route Tx Task memory usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.App_TaskMaxAllocSize;
            total += value;
            PRINT("App Task memory usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Print_TaskMaxAllocSize;
            total += value;
            PRINT("print Task memory usage = %0.0f B\n", value);
            

            value = (float) MemMon_ThreadInfo.Other_TaskMaxAllocSize;
            total += value;
            PRINT("Other Task memory usage = %0.0f B\n", value);
            
            PRINT("\nTotal Memory usage by tasks = %0.2f kB\n\n", total / 1024);
            

            PRINT("\n----- Per Thread Stack Usage Summary -----\n\n");
            
            total = 0;
            
            value = (float) MemMon_ThreadInfo.L1c_TaskMaxStackUsage;
            total += value;
            PRINT("l1c Task stack usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Mac_Tx_TaskMaxStackUsage;
            total += value;
            PRINT("mac tx Task stack usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Mac_Rx_TaskMaxStackUsage;
            total += value;
            PRINT("mac rx Task stack usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Nw_TaskMaxStackUsage;
            total += value;
            PRINT("NW Task stack usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Topo_Route_TaskMaxStackUsage;
            total += value;
            PRINT("Topo Route Task stack usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.App_TaskMaxStackUsage;
            total += value;
            PRINT("app Task stack usage = %0.0f B\n", value);
            
            value = (float) MemMon_ThreadInfo.Print_TaskMaxStackUsage;
            total += value;
            PRINT("print Task stack usage = %0.0f B\n", value);
            

            value = (float) MemMon_ThreadInfo.Other_TaskMaxStackUsage;
            total += value;
            PRINT("Other Task stack usage = %0.0f B\n", value);
            
            PRINT("\nTotal stack usage by tasks = %0.2f kB\n\n", total / 1024);

            SysMem_ResetAllThreadMonitoringInfo();

#endif /* MEM_MON_BY_THREAD */


#ifdef MEM_MON_BY_POOL

            PRINT("\n----- Per Pool Aollocation Summary -----\n\n");
            CountPoolMemAllocations();

#endif /* MEM_MON_BY_POOL */

            PRINT("\n******************************************\n\n");
            numperiods = 0;
        }
		THREAD_STATS_EXIT(taskInPara-1);
    }
}

#endif /* (defined(MEM_MON_BY_MODULE) || defined(MEM_MON_BY_THREAD) || defined(MEM_MON_BY_POOL)) */


#ifdef MEM_CHECK_OVERFLOW
/*****************************************************************************
*  Function:    SysMem_Checker
*
*  Parameters:  
*               pArgs: pointer to user-specified data
*
*  Returns:     None
*
*  Description: check memory monitoring info
*
*****************************************************************************/
static void SysMem_Checker(ul32 taskInPara)
{
    THREAD_STATS_INIT;
    while(1)
    {
        osalTaskSleep(20);
		THREAD_STATS_ENTER(taskInPara-1);

        CheckMemOverflow();
		THREAD_STATS_EXIT(taskInPara-1);
    }
}
#endif /* MEM_CHECK_OVERFLOW */

/*****************************************************************************
*  Function:    SysMem_StartMonitoringTask
*
*  Parameters:  None
*
*  Returns:     None
*
*  Description: check memory monitoring info
*
*****************************************************************************/
#define MEM_MONITOR_TASK_STACK_SIZE   (2048)
#define MEM_MONITOR_TASK_PRIORITY    (30)
extern void SysMem_StartMonitoringTask(void)
{
    s8 *stack = NULL;
    u32 status = 0;
    
    /* reset counters */
#ifdef MEM_MON_BY_MODULE
    SysMem_ResetAllModuleMonitoringInfo();
#endif

#ifdef MEM_MON_BY_THREAD
    SysMem_ResetAllThreadMonitoringInfo();
#endif

#if (defined(MEM_MON_BY_MODULE) || defined(MEM_MON_BY_THREAD) || defined(MEM_MON_BY_POOL))

    stack = malloc(MEM_MONITOR_TASK_STACK_SIZE);
    PRINT("stack  = 0x%x \n", (u32)stack);
    status = osalTaskCreate(&gTaskMonitoring, "MemMonTask", SysMem_Monitor, MEM_MONITOR_ID, stack, MEM_MONITOR_TASK_STACK_SIZE, MEM_MONITOR_TASK_PRIORITY);
    PRINT("osalTaskCreate MemMonTask status  = %d \n", status);
    

#endif /* (defined(MEM_MON_BY_MODULE) || defined(MEM_MON_BY_THREAD) || defined(MEM_MON_BY_POOL)) */

#ifdef MEM_CHECK_OVERFLOW

    stack = malloc(MEM_MONITOR_TASK_STACK_SIZE);
    PRINT("stack  = 0x%x \n", (u32)stack);
    status = osalTaskCreate(&gTaskMonitoring, "MemCheckTask", SysMem_Checker, MEM_CHECKER_ID, stack, MEM_MONITOR_TASK_STACK_SIZE, MEM_MONITOR_TASK_PRIORITY);
    PRINT("osalTaskCreate MemCheckTask status  = %d \n", status);

#endif /* MEM_CHECK_OVERFLOW */

}

#if 1
static char * strToLow (char *in)
{
    char *ret = in;

    while (*in != '\0')
    {
        if (isupper (*in))
        *in = tolower (*in);
        ++in;
    }
    return ret;
}
#endif

#ifdef MEM_MON_BY_MODULE

/*****************************************************************************
*  Function:    SysMem_LogAlloc_Module
*
*  Parameters:  
*               filename    : pointer to file
*               size        : size of file
*
*  Returns:     None
*
*  Description: stores memory monitoring log
*
*****************************************************************************/
extern void SysMem_LogAlloc_Module(char * filename, u32 size)
{
    char _filename[256];
    BOOL found = FALSE;
    int i;

    if (filename != NULL)
    {
        /* make a local copy so that strlwr can modify it */

        strncpy(_filename, filename, 255);
        _filename[255] = '\0';


        filename = strToLow(_filename);

        /* Check the string for module name */
        if (strstr(_filename, "mac") != NULL)
        {
            MemMon_ModuleInfo.MacMallocSize += size;
        }
        else if ( strstr(_filename, "l1c") != NULL)
        {
            MemMon_ModuleInfo.L1cMallocSize += size;
        }
        else if (strstr(_filename, "nw") != NULL)
        {
            MemMon_ModuleInfo.NwMallocSize += size;
        }
        else if (strstr(_filename, "app") != NULL)

        {
            MemMon_ModuleInfo.AppMallocSize += size;
        }
        else if ( (strstr(_filename, "topo") != NULL) || (strstr(_filename, "route") != NULL) )
        {
            MemMon_ModuleInfo.RouteMallocSize += size;
        }
        else
        {
            /* Could not determine module from file name */
            MemMon_ModuleInfo.SysMallocSize += size;

            for(i = 0; i < 16; i++)
            {
                if(0 == strcmp(gMiscModInfo[i].fileName, _filename))
                {
                    gMiscModInfo[i].size += size;
                    found = TRUE;
                    break;
                }
            }

            if((found == FALSE) && (firstAvailable != 16))
            {
                strncpy(gMiscModInfo[firstAvailable].fileName, _filename, 255);
                gMiscModInfo[firstAvailable].fileName[255] = '\0';
                gMiscModInfo[firstAvailable].size += size;
                ++firstAvailable;
            }
        }
    }
}

#endif /* MEM_MON_BY_MODULE */


#ifdef MEM_MON_BY_THREAD

/*****************************************************************************
*  Function:    SysMem_LogAlloc_Thread
*
*  Parameters:  
*               threadName  : pointer to thread
*               size        : size of file
*
*  Returns:     None
*
*  Description: stores memory threads log
*
*****************************************************************************/
extern void SysMem_LogAlloc_Thread(char * threadName, u32 size)
{
    if(NULL != strstr(TASK_NAME_L1C, threadName))
    {
        MemMon_ThreadInfo.L1c_TaskAllocSize += size;
    }
    if(NULL != strstr(TASK_NAME_L1C_RX, threadName))
    {
        MemMon_ThreadInfo.L1c_TaskAllocSize += size;
    }

    else if(NULL != strstr(TASK_NAME_TX_MAC, threadName))
    {
        MemMon_ThreadInfo.Mac_Tx_TaskAllocSize += size;
    }
    else if(NULL != strstr(TASK_NAME_RX_MAC, threadName))
    {
        MemMon_ThreadInfo.Mac_Rx_TaskAllocSize += size;
    }
    else if(NULL != strstr(TASK_NAME_NW, threadName))
    {
        MemMon_ThreadInfo.Nw_TaskAllocSize += size;
    }
    else if(NULL != strstr(TASK_NAME_TOPO_ROUTE, threadName))
    {
        MemMon_ThreadInfo.Topo_Route_TaskAllocSize += size;
    }
    else if(NULL != strstr(TASK_NAME_TOPO_ROUTE, threadName))
    {
        MemMon_ThreadInfo.App_TaskAllocSize += size;
    }
    else if(NULL != strstr(TASK_NAME_PRINT, threadName))
    {
        MemMon_ThreadInfo.Print_TaskAllocSize += size;
    }
    else
    {
        MemMon_ThreadInfo.Other_TaskAllocSize += size;
    }
    
}


/*****************************************************************************
*  Function:    SysMem_LogThreadStackUsage
*
*  Parameters:  None
*
*  Returns:     None
*
*  Description: stores memory threads stack usage log
*
*****************************************************************************/
extern void SysMem_LogThreadStackUsage(void)
{
    char threadName[128] = {0};
    int stackSize;
    
    stackSize = get_CurrentStackUsage(threadName);

    if(-1 == stackSize) return; // not supported
    
    if(NULL != strstr(TASK_NAME_L1C, threadName))
    {
        MemMon_ThreadInfo.L1c_TaskStackUsage = stackSize;
    }
    else if(NULL != strstr(TASK_NAME_TX_MAC, threadName))
    {
        MemMon_ThreadInfo.Mac_Tx_TaskStackUsage = stackSize;
    }
    else if(NULL != strstr(TASK_NAME_RX_MAC, threadName))
    {
        MemMon_ThreadInfo.Mac_Rx_TaskStackUsage = stackSize;
    }
    else if(NULL != strstr(TASK_NAME_NW, threadName))
    {
        MemMon_ThreadInfo.Nw_TaskStackUsage = stackSize;
    }
    else if(NULL != strstr(TASK_NAME_TOPO_ROUTE, threadName))
    {
        MemMon_ThreadInfo.Topo_Route_TaskStackUsage = stackSize;
    }
    else if(NULL != strstr(TASK_NAME_APP, threadName))
    {
        MemMon_ThreadInfo.App_TaskStackUsage = stackSize;
    }
    else if(NULL != strstr(TASK_NAME_PRINT, threadName))
    {
        MemMon_ThreadInfo.Print_TaskStackUsage = stackSize;
    }
    else
    {
        MemMon_ThreadInfo.Other_TaskStackUsage = stackSize;
    }
}

#endif /* MEM_MON_BY_THREAD */


#ifdef MEM_MON_BY_POOL

/*****************************************************************************
*  Function:    SysMem_LogAlloc_Pool
*
*  Parameters:  
*               poolType        : type of pool used
*               totalBlocks     : total number of blocks
*               blockSize       : total block size
*               maxAllocBlocks  : max allocated block
*               maxAllocSize    : max allocated size
*
*  Returns:     None
*
*  Description: stores memory Log of allocated pool
*
*****************************************************************************/
extern void SysMem_LogAlloc_Pool(MEM_POOL_TYPES_E poolType, u32 totalBlocks, u32 numAllocBlocks, u32 blockSize, u32 maxAllocBlocks, u32 maxAllocSize)
{
    char* poolName;

    switch(poolType)
    {
        case MEM_POOL_HI_PRIORITY_GEN:
            poolName = "High Priority Gen Pool ";
            break;
            
        case MEM_POOL_LO_PRIORITY_GEN:
            poolName = "Low Priority Gen Pool  ";
            break;

        case MEM_POOL_DL_DATA_UNIT:
            poolName = "Downlink Data Unit Pool";
            break;

        case MEM_POOL_UL_DATA_UNIT:
            poolName = "Uplink Data Unit Pool  ";
            break;

        case MEM_POOL_DL_DATA:
            poolName = "Downlink Data Pool     ";
            break;

        case MEM_POOL_UL_DATA:
            poolName = "Uplink Data Pool       ";
            break;

        case MEM_POOL_LOGGING:
            poolName = "Logging Pool           ";
            break;

        case MEM_POOL_MAC_TX_GEN:
            poolName = "MAC TX Gen Pool    ";
            break;

        case MEM_POOL_MAC_RX_GEN:
            poolName = "MAC RX Gen Pool    ";
            break;

        default:
            poolName = "Other Pool             ";
            break;
    }

    PRINT("%s : totalBlocks: %4d, numAllocBlocks:%4d,Block-size: %6d, Max allocated blocks: %4d, Max allocated size: %6d \n", 
        poolName, totalBlocks, numAllocBlocks,blockSize, maxAllocBlocks, maxAllocSize);
}

#endif /* MEM_MON_BY_POOL */


#endif /* SYS_MEM_MONITOR_ENABLED */
