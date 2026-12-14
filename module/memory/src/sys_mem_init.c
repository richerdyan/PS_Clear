/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

 
/********************************STANDARD INCLUDES**************************************/

/********************************PROJECT INCLUDES***************************************/
#include "sysmem.h"
#include "sysmem_second.h"
#include "sysmem_monitoring.h"

/**************************** PRIVATE VARIABLE DEFINITIONS ***************************/
extern u32 g_UL_DATAUNIT_NUM;
extern u32 g_UL_DATA_NUM;
extern u32 g_DL_DATAUNIT_NUM;
extern u32 g_DL_DATA_NUM;
extern u32 g_HI_Byte_Num;
extern u32 g_LO_Byte_Num;

/* define enum table of mem pools to work out the number of pools. The block size is used as the
   enumerator, which enforces the use of unique block sizes */
#define MEM_POOL_DEF(block_size, num_blocks, pool_type) BLK_##pool_type##block_size,
typedef enum
{
    #include "sys_mem_pools.h"
    
    SYS_NUM_MEM_POOLS
    
} eMemPools;
#undef MEM_POOL_DEF


/* define mem pool table */
#define MEM_POOL_DEF(block_size, num_blocks, pool_type) {pool_type, block_size, {0}, (((SYS_CALC_POOL_SIZE(block_size, num_blocks) + 3)/sizeof(u32))*sizeof(u32)), num_blocks},

static SysMemPool memPools[SYS_NUM_MEM_POOLS] = 
{
    #include "sys_mem_pools.h"
};
    
/*static SysMemPool memPoolsBackup[SYS_NUM_MEM_POOLS] = 
{
    #include "sys_mem_pools.h"
};*/

#undef MEM_POOL_DEF


/* define static pointers to memory allocated for mem pools. Each bank is named as memBank_pool_typeblock_size, for uniqueness */
#define MEM_POOL_DEF(block_size, num_blocks, pool_type) static u32* memBank_##pool_type##block_size;

#include "sys_mem_pools.h"

#undef MEM_POOL_DEF


/**********************************PUBLIC FUNCTION DEFINITIONS**************************/


extern int System_memInit()
{
	//RET_STATUS_E retStat = RET_SUCCESS;
	int requestedPoolsSize;

    plLog(INF, "%s entry.\n",__func__);
    
	//memcpy(memPools,memPoolsBackup,sizeof(SysMemPool) * SYS_NUM_MEM_POOLS);

    /* allocate the mem banks for each pool */
    #define MEM_POOL_DEF(block_size, num_blocks, pool_type)                                                        \
	memBank_##pool_type##block_size = osal_MemAllocAligned(SYS_CALC_POOL_SIZE(block_size, num_blocks), SYS_MEM_ALIGNMENT, pool_type); \
    if (memBank_##pool_type##block_size == NULL)                                                                   \
    {                                                                                                              \
        plLog(INF, "Could not allocate memory for Pool size %d.\n", block_size);                                       \
        return RET_NO_MEM;                                                                                    \
    }                                                                                                              \
    memPools[BLK_##pool_type##block_size].mem.startOfPhysicalMemory = memBank_##pool_type##block_size;             \

    #include "sys_mem_pools.h"
    
    #undef MEM_POOL_DEF


    SysMemConfig(memPools, SYS_NUM_MEM_POOLS);

	g_UL_DATAUNIT_NUM = 0;
	g_UL_DATA_NUM = 0;
	g_DL_DATAUNIT_NUM = 0;
	g_DL_DATA_NUM = 0;
	g_HI_Byte_Num = 0;
	g_LO_Byte_Num = 0;

	requestedPoolsSize = 0;

	#define MEM_POOL_DEF(block_size, num_blocks, pool_type) \
	    requestedPoolsSize += (block_size * num_blocks);\

    #include "sys_mem_pools.h"
    
    #undef MEM_POOL_DEF

	#define MEM_POOL_DEF(block_size, num_blocks, pool_type)                                             \
	if(pool_type >= MEM_POOL_DL_DATA_UNIT && pool_type <=MEM_POOL_UL_DATA)					\
	{\
		SysCreatePoolPageList(pool_type,num_blocks); \
	}\
   
    #include "sys_mem_pools.h"
    
    #undef MEM_POOL_DEF

	SysLocalMemInit();
#ifdef SYS_MEM_MONITOR_ENABLED
    SysMem_StartMonitoringTask();
#endif

    plLog(INF, "%s exit.\n",__func__);
    return RET_SUCCESS;
}

void memory_pool_UT0()
{
    u8 *pMem = NULL;
    //int result = 0;

    plLog(INF, "%s entry.\n", __func__);
    
    SYS_HIP_GEN_MEM_ALLOC(pMem,90);

    SYS_MEM_ALLOC_INC_REF(pMem);

    //SYS_MEM_DEALLOC(pMem);
    //SYS_MEM_DEALLOC(pMem);
    //SYS_MEM_DEALLOC(pMem);
    
}




void memory_pool_UT1()
{
    //tData_Unit *pdataUnit = NULL;
    tData_Unit *pdataUnitMem = NULL;
    //tData_Unit *pdataUnitDlBlk = NULL;
    //int result = 0;

    pdataUnitMem = pdataUnitMem;//for compile warning

    plLog(INF, "%s entry.\n", __func__);

    //SYS_LOCAL_UL_DATA_UNIT_MEM_ALLOC(pUlDataUnit,pdataUnit);

    pdataUnitMem = SYS_LOCAL_MEM_ALLOC_BLK(pUlData,pUlDataUnit,10*512);

    //SYS_LOCAL_MEM_DEALLOC_BLK(pUlDataDealloc,pUlDataUnitDealloc,pdataUnitMem);
    

    //pdataUnitDlBlk = SYS_LOCAL_MEM_ALLOC_BLK(pDLData,pDLDataUnit,600);

    plLog(INF, "%s exit.\n", __func__);
    
    
}



