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
#include "sysmem_second.h"
#include "sysmem_monitoring.h"
#ifndef WIN32
#include "global_types.h"
#endif

#undef THIS_MODULE
#define THIS_MODULE           MODULE_MEMORY

/**********************************TYPE DEFINITIONS*************************************/

#define GEN_PERPOSE_POOLS_NUMBER MEM_POOL_SECOND_START


u8 PoolIndexTable[LAST_MEM_POOL];
u8 poolTypeLUT[LAST_MEM_POOL][2];

volatile u32 g_UL_DATAUNIT_NUM = 0;
volatile u32 g_UL_DATA_NUM = 0;
volatile u32 g_DL_DATAUNIT_NUM = 0;
volatile u32 g_DL_DATA_NUM = 0;

volatile u32 g_HI_Byte_Num = 0;
volatile u32 g_LO_Byte_Num = 0;

extern volatile u32 g_UL_Data_Byte;
extern volatile u32 g_UL_DU_Byte;
extern tSysMemPoolSecondary *g_pLocalPoolMonitorAlloc[50];
extern u32 g_u32LocalPoolIndexAlloc;
extern tSysMemPoolSecondary *g_pLocalPoolMonitorDealloc[50];
extern u32 g_u32LocalPoolIndexDealloc;

extern tSysMemPoolSecondary *g_pLocalPoolMonitorAlloc[50];
extern u32 g_u32LocalPoolIndexAlloc;
extern tSysMemPoolSecondary *g_pLocalPoolMonitorDealloc[50];
extern u32 g_u32LocalPoolIndexDealloc;

	
#define MEM_POOL_DEF(x, y, z)
#include "sys_mem_pools.h"

unsigned short tempUsageCounter = 0;


tSysMemInfo SysMemConfigInfo;


SysMemDataPoolList *pListCurrentDataPage[NO_OF_DATA_PLANE_POOLS]={NULL,NULL,NULL,NULL};
SysMemDataPoolList *pListEmptyDataPage[NO_OF_DATA_PLANE_POOLS]={NULL,NULL,NULL,NULL};

/* different mutexes for different pool types */
static SYS_Mutex MemLocks[LAST_MEM_POOL] = {0};
/* N.B. Following mutex defines are in the same order as defines in MEM_POOL_TYPES_E */
#define MUT_MEM_HIP_GEN (MemLocks[MEM_POOL_HI_PRIORITY_GEN])
#define MUT_MEM_LOP_GEN (MemLocks[MEM_POOL_LO_PRIORITY_GEN])

#define MUT_MEM_MAC_TX (MemLocks[MEM_POOL_MAC_TX_GEN])
#define MUT_MEM_MAC_RX (MemLocks[MEM_POOL_MAC_RX_GEN])

#define MUT_MEM_LOGGING (MemLocks[MEM_POOL_LOGGING])

#define MUT_MEM_DL_DATA_UNIT (MemLocks[MEM_POOL_DL_DATA_UNIT])
#define MUT_MEM_UL_DATA_UNIT (MemLocks[MEM_POOL_UL_DATA_UNIT])

#define MUT_MEM_DL_DATA (MemLocks[MEM_POOL_DL_DATA])
#define MUT_MEM_UL_DATA (MemLocks[MEM_POOL_UL_DATA])



#define SELECT_MEM_LOCK(poolType) MemLocks[poolType]


#ifdef WIN32
void* osal_MemAllocAligned(u32 size, u32 alignment, MEM_POOL_TYPES_E poolType)
{
#if 0
    u8 *mem = malloc(size+alignment+sizeof(u32));

    if (NULL == mem)
    {
        return NULL;
    }

    u8 **ptr = (u8**)((unsigned int)(mem+alignment+sizeof(u32)) & ~(alignment-1));
    ptr[-1] = mem;
#else
    void *ptr = NULL;
    ptr = malloc(size);
#endif
    return ptr;
	
}

void osal_MemFreeAligned(void *ptr)
{
    #if 0
    free(((void**)ptr)[-1]);
    #else
    free(ptr);
    #endif
}
void *osal_MemAlloc(u32 bytes)
{
	void *ptr = NULL;
	
	
	ptr = malloc(bytes);

	
    return ptr;
}

/*****************************************************************************
*  Function:	osal_MemFree
*
*  Parameters:	
*				*ptr: pointer to specific address
*
*  Returns:		None
*
*  Description:	OSAL dynamic memory freeing function
*
*****************************************************************************/
void osal_MemFree(void *ptr)
{
    free(ptr);
}
#else
extern void osal_MemFree(void *ptr);
extern void *osal_MemAlloc(u32 bytes);
#endif
int get_CurrentStackUsage(char *name)
{
    OSAL_TASK *thread_ptr =tx_thread_identify();

    if (NULL == thread_ptr)
        return -1;

    strcpy(name,thread_ptr->tx_thread_name);

    return (u32)thread_ptr->tx_thread_stack_ptr - (u32)thread_ptr->tx_thread_stack_start;
}
char* get_CurrentTaskName()
{
    OSAL_TASK *thread_ptr =tx_thread_identify();

    if (NULL == thread_ptr)
        return "no_task";

    return thread_ptr->tx_thread_name;
}



/****************************************************************************
*  Function:	SysMemDisplayAllocations
*
*  Parameters:	None
*
*  Returns:		None
*
*  Description:	Memory Display Allocations function
*
*****************************************************************************/
#if defined(DEBUG_ENABLED)

void SysMemDisplayAllocations(void)
{
    SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
    u8 *endOfPool, *startOfBlock;
    u32 trueBlockSize, blockCount, len;
    pSysMemBlock thisBlock;
	int i;

/* For mutex based mem manager take all the pool mutexes */

	MUTEX_TAKE(&MemLocks[MEM_POOL_DL_DATA_UNIT]);
    MUTEX_TAKE(&MemLocks[MEM_POOL_DL_DATA]);
    MUTEX_TAKE(&MemLocks[MEM_POOL_UL_DATA_UNIT]);
    MUTEX_TAKE(&MemLocks[MEM_POOL_UL_DATA]);
	MUTEX_TAKE(&MemLocks[MEM_POOL_HI_PRIORITY_GEN]);
	MUTEX_TAKE(&MemLocks[MEM_POOL_MAC_TX_GEN]);
	MUTEX_TAKE(&MemLocks[MEM_POOL_MAC_RX_GEN]);
	MUTEX_TAKE(&MemLocks[MEM_POOL_LO_PRIORITY_GEN]);
	MUTEX_TAKE(&MemLocks[MEM_POOL_LOGGING]);

    for (i=0; i < SysMemConfigInfo.numMemPools ; i++)
    {
        trueBlockSize = SYS_CALC_BLOCK_SIZE(thisPool->blockSize);
        startOfBlock = (u8 *)thisPool->pFirstBlock;
        endOfPool = startOfBlock + thisPool->totalPoolSize;

        PRINT("\nPool %d: Block size = %d, Total blocks = %d \n", i+1, thisPool->blockSize, thisPool->totalBlocks);

        blockCount = 0;

        do
        {
            thisBlock = (pSysMemBlock)startOfBlock;

            startOfBlock += trueBlockSize;

            if ((thisBlock->memHeader.file != NULL)
                && (thisBlock->memHeader.numAllocations > 0))
            {

                len = strlen(thisBlock->memHeader.file);
                thisBlock->memHeader.file+=len;
                while (*thisBlock->memHeader.file != '\\' && (len > 0))
                {
                    len--;
                    thisBlock->memHeader.file--;
                }

				PRINT("Block %d Timestamp:%d, Size = %d: %s:%d\n", blockCount, thisBlock->memHeader.timestamp, thisBlock->memHeader.size,
                       thisBlock->memHeader.file, thisBlock->memHeader.line);
            }

            blockCount++;

        } while (startOfBlock < endOfPool);

        thisPool++;
    }

	MUTEX_GIVE(&MemLocks[MEM_POOL_DL_DATA_UNIT]);
    MUTEX_GIVE(&MemLocks[MEM_POOL_DL_DATA]);
    MUTEX_GIVE(&MemLocks[MEM_POOL_UL_DATA_UNIT]);
    MUTEX_GIVE(&MemLocks[MEM_POOL_UL_DATA]);
	MUTEX_GIVE(&MemLocks[MEM_POOL_HI_PRIORITY_GEN]);
	MUTEX_GIVE(&MemLocks[MEM_POOL_MAC_TX_GEN]);
	MUTEX_GIVE(&MemLocks[MEM_POOL_MAC_RX_GEN]);
	MUTEX_GIVE(&MemLocks[MEM_POOL_LO_PRIORITY_GEN]);
	MUTEX_GIVE(&MemLocks[MEM_POOL_LOGGING]);
}

/*****************************************************************************
*  Function:	SysMemLogAllocations
*
*  Parameters:	
*				summaryInfo	: TRUE or FALSE
*				outBuffer	: pointer to data
*
*  Returns:		None
*
*  Description:	Memory Allocations function
*
*****************************************************************************/
extern void SysMemLogAllocations(BOOL summaryInfo, char* outBuffer)
{
    SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
    u8 *endOfPool, *startOfBlock;
    u32 trueBlockSize, totalAllocated, blockCount, len;
    pSysMemBlock thisBlock;
	int i;
	MEM_POOL_TYPES_E poolType;

    for (i=0; i < SysMemConfigInfo.numMemPools ; i++)
    {
		poolType = thisPool->poolType;
		/* Acquire mutex/lock */
		MUTEX_TAKE(&MemLocks[poolType]);

        trueBlockSize = SYS_CALC_BLOCK_SIZE(thisPool->blockSize);
        startOfBlock = (u8 *)thisPool->pFirstBlock;
        endOfPool = startOfBlock + thisPool->totalPoolSize;

        sprintf(outBuffer + strlen(outBuffer),"Pool %d: Block size = %d, Total blocks = %d\n", i+1, thisPool->blockSize, thisPool->totalBlocks);

        blockCount = 0;
        totalAllocated = 0;
        do
        {
            thisBlock = (pSysMemBlock)startOfBlock;

            startOfBlock += trueBlockSize;

            if ((thisBlock->memHeader.file != NULL)
                && (thisBlock->memHeader.numAllocations > 0))
            {

                len = strlen(thisBlock->memHeader.file);
                thisBlock->memHeader.file+=len;
                while (*thisBlock->memHeader.file != '\\' && (len > 0))
                {
                    len--;
                    thisBlock->memHeader.file--;
                }
                totalAllocated += thisBlock->memHeader.size;

				if (!summaryInfo)
				{
				   sprintf(outBuffer + strlen(outBuffer),"Block %d Size = %d: %s:%d\n", blockCount, thisBlock->memHeader.size,
                       thisBlock->memHeader.file, thisBlock->memHeader.line);
				}
            }
            else
            {
                break;
            }

            blockCount++;

        } while (startOfBlock < endOfPool);

		sprintf(outBuffer + strlen(outBuffer),"Num blocks allocated: %d, Total allocated size: %d, Actual pool usage: %d\n", blockCount, totalAllocated, blockCount*thisPool->blockSize);

        thisPool++;

		/* We can release the mutex/lock now */
		MUTEX_GIVE(&MemLocks[poolType]);
	}

}

#else

void SysMemDisplayAllocations(void)
{
}
extern void SysMemLogAllocations(BOOL summaryInfo, char* outBuffer)
{

}

#endif /* DEBUG_ENABLED*/

/*****************************************************************************
*  Function:	CountMemAllocations
*
*  Parameters:	None
*
*  Returns:		None
*
*  Description:	Count total memory Allocations
*
*****************************************************************************/
#ifdef SYS_MEM_MONITOR_ENABLED

extern void CountMemAllocations(void)
{
    SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
    u8 *endOfPool, *startOfBlock;
    u32 trueBlockSize, blockCount;
    pSysMemBlock thisBlock;
	int index;

    for (index=0; index < SysMemConfigInfo.numMemPools ; index++)
    {
        trueBlockSize = SYS_CALC_BLOCK_SIZE(thisPool->blockSize);
        startOfBlock = (u8 *)thisPool->pFirstBlock;
        endOfPool = startOfBlock + thisPool->totalPoolSize;

        blockCount = 0;

        do
        {
            thisBlock = (pSysMemBlock)startOfBlock;

            startOfBlock += trueBlockSize;

#ifdef MEM_MON_BY_MODULE
            if ((thisBlock->memHeader.file != NULL)
                && (thisBlock->memHeader.numAllocations > 0))
            {
                SysMem_LogAlloc_Module(thisBlock->memHeader.file, thisBlock->memHeader.size);
            }
#endif

#ifdef MEM_MON_BY_THREAD
			if(thisBlock->memHeader.numAllocations > 0)
			{
				SysMem_LogAlloc_Thread(thisBlock->memHeader.threadName, thisBlock->memHeader.size);
			}
#endif


            blockCount++;
        } while (startOfBlock < endOfPool);

        //plLog(INF, "%s index:%d,poolType:%d,blockCount:%d.\n", __func__,index,thisPool->poolType,blockCount);

        thisPool++;
    }
}

/*****************************************************************************
*  Function:	CountPoolMemAllocations
*
*  Parameters:	None
*
*  Returns:		None
*
*  Description:	Count total pool memory Allocations
*
*****************************************************************************/
#ifdef MEM_MON_BY_POOL
extern void CountPoolMemAllocations(void)
{
	SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
	int i;
	
	for (i = 0; i < SysMemConfigInfo.numMemPools; i++)
	{
		SysMem_LogAlloc_Pool(thisPool->poolType, thisPool->totalBlocks, thisPool->numAllocBlocks,thisPool->blockSize, thisPool->maxNumAllocBlocks, thisPool->maxAllocSize);
		thisPool++;
	}
}
#endif /* MEM_MON_BY_POOL */


/*****************************************************************************
*  Function:	CheckMemOverflow
*
*  Parameters:	None
*
*  Returns:		None
*
*  Description:	Check Memory overflow
*
*****************************************************************************/
#ifdef MEM_CHECK_OVERFLOW

void CheckMemOverflow(void)
{
	SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
    u8 *endOfPool, *startOfBlock;
    u32 trueBlockSize;
    pSysMemBlock thisBlock;
	int i;
	MEM_POOL_TYPES_E poolType;

	BOOL isCorrupted = FALSE;
	u32* memProtectionFooter;

    for (i = 0; i < SysMemConfigInfo.numMemPools ; i++)
    {
		poolType = thisPool->poolType;
		/* Acquire mutex/lock */
		MUTEX_TAKE(&MemLocks[poolType]);

        trueBlockSize = SYS_CALC_BLOCK_SIZE(thisPool->blockSize);
        startOfBlock = (u8 *)thisPool->pFirstBlock;
        endOfPool = startOfBlock + thisPool->totalPoolSize;

        do
        {
            thisBlock = (pSysMemBlock)startOfBlock;
            startOfBlock += trueBlockSize;

			if (thisBlock->memHeader.numAllocations > 0)
            {
                if(thisBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
				{
					isCorrupted = TRUE;
				}
				
				memProtectionFooter = (u32*) ((u8*)thisBlock + SYS_MEM_HEADER_LENGTH + thisBlock->memHeader.link.top->blockSize);
				if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
				{
					isCorrupted = TRUE;
				}

				SYS_ASSERT(isCorrupted == FALSE);
			}
        } while (startOfBlock < endOfPool);

		/* We can release the mutex/lock now */
		MUTEX_GIVE(&MemLocks[poolType]);

        thisPool++;
    }
}

#endif /* MEM_CHECK_OVERFLOW */

#endif /* SYS_MEM_MONITOR_ENABLED */

/*****************************************************************************
*  Function:	SysDLDataBufUtilisation
*
*  Parameters:	None
*
*  Returns:		Percentage of used data buffer blocks
*
*  Description:	Returns the utilisation of DL data buffer in terms of
*				allocated blocks as a percentage of total blocks
*
*****************************************************************************/
u32 allocated[4]={0};
static u32 totalBlocks[4]={0};
extern u32 SysDLDataBufUtilisation()
{
    u32 utilisation=0;


	utilisation= (NUM_UL_DATA_TRAFFIC_BLKS / MEM_POOL_PAGE_SIZE) - allocated[0];

    return utilisation;
}


/*****************************************************************************
*  Function:	SysULDataBufUtilisation
*
*  Parameters:	None
*
*  Returns:		Percentage of used data buffer blocks
*
*  Description:	Returns the utilisation of UL data buffer in terms of
*				allocated blocks as a percentage of total blocks
*
*****************************************************************************/

extern u32 SysULDataBufUtilisation()
{
    u32 utilisation=0;


	utilisation= (NUM_UL_DATA_TRAFFIC_BLKS / MEM_POOL_PAGE_SIZE) - allocated[3];	


    return utilisation;
}



/*****************************************************************************
*  Function:	SysULGetNumFreeBlocks
*
*  Parameters:	None
*
*  Returns:		Percentage of used data buffer blocks
*
*  Description:	Returns the number of total Free Blocks of UL data buffer
*
*****************************************************************************/
extern u32 SysULGetNumFreeBlocks()
{
    u32 Numfreeblocks;

	SysMemPool *thisPool = SysMemConfigInfo.MemConfig;

    thisPool += (SysMemConfigInfo.numMemPools - 1);
    Numfreeblocks = thisPool->totalBlocks - thisPool->numAllocBlocks;

    return Numfreeblocks;
}

/*****************************************************************************
*  Function:	SysULGetTotalMemPages
*
*  Parameters:	None
*
*  Returns:		Percentage of used data buffer blocks
*
*  Description:	Returns the Priority Factor to be used in UL back pressure
*
*****************************************************************************/
extern u32 SysULGetTotalMemPages()
{
    u32 NumPages;

	NumPages =  NUM_UL_DATA_TRAFFIC_BLKS / MEM_POOL_PAGE_SIZE;

	return NumPages;
}


/***************************************************************************************
* Function:		SystemAllocateMemory
*
* Parameters:  
*				size	: Desired block size
*				poolType: Pool type to allocated from
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
* Returns:		Pointer to valid block if successful
*				NULL if no free block could be allocated
*
* Description:	Allocate memory of specified size from specific pool
***************************************************************************************/
extern void* SysAllocateMemoryWithoutMutex(u32 size, MEM_POOL_TYPES_E poolType)
{   
    SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
    pSysMemBlock newBlock = NULL;
    void *pMem = NULL;
	u32 sizeType;


	/* Translation of size and user-specified pool type to appropriate
	 * system pool type */
	sizeType = (size >> 10) && 1;
	poolType = poolTypeLUT[poolType][sizeType];

	/* Advance to start of desired pool type (we have multiple of same type
	 * in some cases) */
	thisPool += PoolIndexTable[poolType];

	/* Loop through all pools of desired type and find a block of
	 * preferably equivalent size (may allocate a higher size buffer
	 * in worst case i.e. smaller size pool is out of blocks)
	 */
	while(thisPool->poolType == poolType)
	{
		if((size <= thisPool->blockSize) && (thisPool->mem.freeList != NULL))
		{
			/* We found a free block, grab it and adjust the free list */
			newBlock = thisPool->mem.freeList;
            
			/* Remove newBlock from the free list */
			thisPool->mem.freeList = newBlock->memHeader.link.next;
			thisPool->numAllocBlocks++;

			/* Advance to block payload skipping info header */
			pMem = (void*) ((u8*)newBlock + SYS_MEM_HEADER_LENGTH);


#ifdef SYS_MEM_CNFG_PROTECTION
			newBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
			*((u32*) ((u8*)pMem + thisPool->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;
#endif

#ifdef SYS_MEM_MONITOR_ENABLED
			if(thisPool->numAllocBlocks > thisPool->maxNumAllocBlocks) thisPool->maxNumAllocBlocks = thisPool->numAllocBlocks;
			if(size > thisPool->maxAllocSize) thisPool->maxAllocSize = size;
#endif

			/* Update block header for future use */
		//	newBlock->memHeader.link.top = thisPool;
			newBlock->memHeader.numAllocations = 1;
			newBlock->memHeader.link.next = NULL;

			return(pMem);
		}
		/* Couldn't find a free block in this pool; continue searching in
		 * next pool of same type
		 */
		thisPool ++;
	}

	return NULL;
}


#ifdef DEBUG_ENABLED
extern void* SysAllocateMemory(u32 size, MEM_POOL_TYPES_E poolType, char* file, u32 line)
#else
extern void* SysAllocateMemory(u32 size, MEM_POOL_TYPES_E poolType)
#endif
{   
    SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
    pSysMemBlock newBlock = NULL;
    void *pMem = NULL;
	u32 sizeType;

	/* Translation of size and user-specified pool type to appropriate
	 * system pool type */
	sizeType = (size >> 10) && 1;
	poolType = poolTypeLUT[poolType][sizeType];

	/* Acquire mutex/lock */
	MUTEX_TAKE(&MemLocks[poolType]);

	/* Advance to start of desired pool type (we have multiple of same type
	 * in some cases) */
	thisPool += PoolIndexTable[poolType];

	/* Loop through all pools of desired type and find a block of
	 * preferably equivalent size (may allocate a higher size buffer
	 * in worst case i.e. smaller size pool is out of blocks)
	 */
	while(thisPool->poolType == poolType)
	{
		if((size <= thisPool->blockSize) && (thisPool->mem.freeList != NULL))
		{
			/* We found a free block, grab it and adjust the free list */
			newBlock = thisPool->mem.freeList;
            
			/* Remove newBlock from the free list */
			thisPool->mem.freeList = newBlock->memHeader.link.next;
			thisPool->numAllocBlocks++;
            if(poolType == MEM_POOL_HI_PRIORITY_GEN)
            {
                g_HI_Byte_Num += thisPool->blockSize;
            }

            if(poolType == MEM_POOL_LO_PRIORITY_GEN)
            {
                g_LO_Byte_Num += thisPool->blockSize;
            }

			/* Advance to block payload skipping info header */
			pMem = (void*) ((u8*)newBlock + SYS_MEM_HEADER_LENGTH);


#ifdef SYS_MEM_CNFG_PROTECTION
			newBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
			*((u32*) ((u8*)pMem + thisPool->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;
#endif

#ifdef SYS_MEM_MONITOR_ENABLED
			if(thisPool->numAllocBlocks > thisPool->maxNumAllocBlocks) thisPool->maxNumAllocBlocks = thisPool->numAllocBlocks;
			if(size > thisPool->maxAllocSize) thisPool->maxAllocSize = size;
#endif
#ifdef DEBUG_ENABLED
			if(newBlock->memHeader.numAllocations != 0)
			{
				plLog(INF, "num allocations should be 0 but is %x and pool type is %d size is %d %x %x %d %d %d\n",newBlock->memHeader.numAllocations,poolType,thisPool->blockSize,newBlock,newBlock->memHeader.link.next,
					thisPool->numAllocBlocks,thisPool->poolType,thisPool->mem.tag);
				newBlock->memHeader.numAllocations = 0xfffffff0;
				newBlock->memHeader.link.next = NULL;
				continue;
			}
#endif			
			/* We can release the mutex/lock now */
			MUTEX_GIVE(&MemLocks[poolType]);

			/* Update block header for future use */
			newBlock->memHeader.numAllocations = 1;
			newBlock->memHeader.link.next = NULL;

#ifdef DEBUG_ENABLED
			newBlock->memHeader.size = size;
			newBlock->memHeader.file = file;
			newBlock->memHeader.line = line;
			strncpy(newBlock->memHeader.threadName, get_CurrentTaskName(), MAX_THREAD_NAME - 1);
			newBlock->memHeader.threadName[MAX_THREAD_NAME - 1] = '\0';
			newBlock->memHeader.timestamp = osalTimeGet();
#endif


#ifdef MEM_MON_BY_THREAD
			SysMem_LogThreadStackUsage();
#endif

			return(pMem);
		}
		/* Couldn't find a free block in this pool; continue searching in
		 * next pool of same type
		 */
		thisPool ++;
	}

	/* We iterated through all pools of specified type and didn't find
	 * free block. Release the mutex/lock and report back to caller */
	MUTEX_GIVE(&MemLocks[poolType]);

	return NULL;
}


/* This implementation is only considering the UPLINK and DOWNALINK, DATA and DATA UNIT POOLS */
extern RET_STATUS_E SysAllocateMemoryPool(tSysMemPoolSecondary *pLocalPool,u32 numBlocks, MEM_POOL_TYPES_E poolType)
{
	SysMemDataPoolList *thisPool = NULL;
	u8 poolTYPE=poolType-GEN_PERPOSE_POOLS_NUMBER;
   
	if(numBlocks)
	{
		/* Acquire mutex/lock */
		MUTEX_TAKE(&MemLocks[poolType]);

		thisPool=pListCurrentDataPage[poolTYPE];

		pLocalPool->blockList = thisPool->freeList;
		thisPool->freeList = NULL;

		pListCurrentDataPage[poolTYPE]=thisPool->pPoolPageNext;
		thisPool->pPoolPageNext=pListEmptyDataPage[poolTYPE];
		pListEmptyDataPage[poolTYPE]=thisPool;

		allocated[poolTYPE]++;

        if(poolType == MEM_POOL_DL_DATA_UNIT)
        {
            g_DL_DATAUNIT_NUM += MEM_POOL_PAGE_SIZE;
        }
        else if(poolType == MEM_POOL_UL_DATA_UNIT)
        {
            g_UL_DATAUNIT_NUM += MEM_POOL_PAGE_SIZE;
        }
        else if(poolType == MEM_POOL_DL_DATA)
        {
            g_DL_DATA_NUM += MEM_POOL_PAGE_SIZE;
        }
        else if(poolType == MEM_POOL_UL_DATA)
        {
            g_UL_DATA_NUM += MEM_POOL_PAGE_SIZE;
        }
    #ifdef SECOND_MUTEX
        g_pLocalPoolMonitorAlloc[g_u32LocalPoolIndexAlloc] = pLocalPool;
        g_u32LocalPoolIndexAlloc++;
    #endif
		MUTEX_GIVE(&MemLocks[poolType]);

		pLocalPool->totalBlocks=MEM_POOL_PAGE_SIZE;	
		pLocalPool->poolType=poolType;
        pLocalPool->blocksAllocs = 0;
        pLocalPool->isAllocPool = 1;
    #ifdef SECOND_MUTEX
        MUTEX_CREATE(&pLocalPool->mutex);
    #endif
#ifdef PAGE_DEBUG_ENABLED
		pLocalPool->allocs++;
#endif
	}
	else
	{
		pLocalPool->poolType=poolType;
		pLocalPool->totalBlocks=0;
		pLocalPool->blockList=NULL;
        pLocalPool->blocksAllocs = 0;
        pLocalPool->isAllocPool = 0;
    #ifdef SECOND_MUTEX
        MUTEX_CREATE(&pLocalPool->mutex);
    
        g_pLocalPoolMonitorDealloc[g_u32LocalPoolIndexDealloc] = pLocalPool;
        g_u32LocalPoolIndexDealloc++;
    #endif
	}
	
	return RET_SUCCESS;
}


/* This implementation is only considering the UPLINK and DOWNALINK, DATA and DATA UNIT POOLS */
extern RET_STATUS_E SysAddBlocksfromMemoryPool(tSysMemPoolSecondary *pPool)
{
	SysMemDataPoolList *thisPool=NULL;
    
	u8 poolType=pPool->poolType-GEN_PERPOSE_POOLS_NUMBER;

	MUTEX_TAKE(&MemLocks[pPool->poolType]);

	thisPool=pListCurrentDataPage[poolType];
	if(thisPool)
	{
		pPool->blockList=thisPool->freeList;
		thisPool->freeList=NULL;

		pListCurrentDataPage[poolType]=thisPool->pPoolPageNext;
		thisPool->pPoolPageNext=pListEmptyDataPage[poolType];
		pListEmptyDataPage[poolType]=thisPool;

		allocated[poolType]++;

        if(pPool->poolType == MEM_POOL_DL_DATA_UNIT)
        {
            g_DL_DATAUNIT_NUM += MEM_POOL_PAGE_SIZE;
        }
        else if(pPool->poolType == MEM_POOL_UL_DATA_UNIT)
        {
            g_UL_DATAUNIT_NUM += MEM_POOL_PAGE_SIZE;
        }
        else if(pPool->poolType == MEM_POOL_DL_DATA)
        {
            g_DL_DATA_NUM += MEM_POOL_PAGE_SIZE;
        }
        else if(pPool->poolType == MEM_POOL_UL_DATA)
        {
            g_UL_DATA_NUM += MEM_POOL_PAGE_SIZE;
        }

		MUTEX_GIVE(&MemLocks[pPool->poolType]);

		pPool->totalBlocks=MEM_POOL_PAGE_SIZE;
#ifdef PAGE_DEBUG_ENABLED
		pPool->allocs++;
#endif
		return RET_SUCCESS;
	}
	
	MUTEX_GIVE(&MemLocks[pPool->poolType]);

    
	SYS_ASSERT(0);
	return RET_ERROR;
}
extern void SysFlushIntoMemoryPool(tSysMemPoolSecondary *pPool)
{
	SysMemDataPoolList *thisPool = NULL;
	u8 poolType=pPool->poolType-GEN_PERPOSE_POOLS_NUMBER;

	MUTEX_TAKE(&MemLocks[pPool->poolType]);

	thisPool=pListEmptyDataPage[poolType];

	if(thisPool)
	{
		thisPool->freeList=pPool->blockList;

		pListEmptyDataPage[poolType]=thisPool->pPoolPageNext;
		thisPool->pPoolPageNext=pListCurrentDataPage[poolType];
		pListCurrentDataPage[poolType]=thisPool;

		allocated[poolType]--;

        if(pPool->poolType == MEM_POOL_DL_DATA_UNIT)
        {
            g_DL_DATAUNIT_NUM -= MEM_POOL_PAGE_SIZE;
        }
        else if(pPool->poolType == MEM_POOL_UL_DATA_UNIT)
        {
            g_UL_DATAUNIT_NUM -= MEM_POOL_PAGE_SIZE;
        }
        else if(pPool->poolType == MEM_POOL_DL_DATA)
        {
            g_DL_DATA_NUM -= MEM_POOL_PAGE_SIZE;
        }
        else if(pPool->poolType == MEM_POOL_UL_DATA)
        {
            g_UL_DATA_NUM -= MEM_POOL_PAGE_SIZE;
        }

		MUTEX_GIVE(&MemLocks[pPool->poolType]);
		

#ifdef PAGE_DEBUG_ENABLED
		pPool->Deallocs++;
#endif

		pPool->totalBlocks=0;
		pPool->blockList=NULL;

		return;
	}

	MUTEX_GIVE(&MemLocks[pPool->poolType]);
	SYS_ASSERT(0);
}

/************************************************************************************************
* Function:		MemAllocAndCpyIntoBlks
*
* Parameters:  
*				size: Desired block size
*				IsUl: TRUE or FALSE
*				file: Caller file name to be logged (for debugging in debug mode only)
*				line: Caller file line number to be logged (for debugging only)
*
* Returns:		Pointer to valid block if successful
*				NULL if no free block could be allocated
*
* Description:	Allocate a memory block of specified size from specific pool and copy data into blocks
*******************************************************************************************************/
#ifdef DEBUG_ENABLED
extern tData_Unit * MemAllocAndCpyIntoBlks(s32 size, u8 *pData, BOOL IsUl, char* file, u32 line)
#else
extern tData_Unit * MemAllocAndCpyIntoBlks(s32 size, u8 *pData, BOOL IsUl)
#endif
{   
    MEM_POOL_TYPES_E poolType;
    SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
	SysMemPool *dataUnitPool = SysMemConfigInfo.MemConfig;
    pSysMemBlock newBlock, newDataUnitBlock = NULL;
	tData_Unit *pMem = NULL, head = {0}, *pPrev = NULL;

	u32 lastBlockSize;
	u32 lastPartialBlock;
	u32 numBlocks;
	/* Last partial block size */
	lastBlockSize = size & (DATA_TRAFFIC_BLOCK_LENGTH - 1);
	/* Is there really a last partial block? */
	lastPartialBlock = (lastBlockSize > 0);
	/* Total number of blocks to allocate */
	numBlocks = (size >> DATA_TRAFFIC_BLOCK_LENGTH_BITS) + lastPartialBlock;

	if(IsUl)
	{
		poolType = MEM_POOL_UL_DATA;
	}
	else
	{
		poolType = MEM_POOL_DL_DATA;
	}
	
	/* Caution: Following optimization is based on assumption that
	 * MEM_POOL_DL_DATA_UNIT and MEM_POOL_UL_DATA_UNIT
	 * are always defined earlier than MEM_POOL_DL_DATA
	 * and MEM_POOL_UL_DATA in enumeration list and offset
	 * between DATA and DATA_UNIT is always 2
	 */
	MUTEX_TAKE(&MemLocks[poolType - 2]);
	MUTEX_TAKE(&MemLocks[poolType]);
	/* Jump to pools to allocate from */
	dataUnitPool += PoolIndexTable[poolType - 2];
	thisPool += PoolIndexTable[poolType];
	pPrev = &head;

	/* Proceed only if calculated number of blocks can be allocated */
	if(((dataUnitPool->totalBlocks - dataUnitPool->numAllocBlocks) >= numBlocks) &&
		((thisPool->totalBlocks - thisPool->numAllocBlocks) >= numBlocks))
	{
		/* Allocate calculated number of blocks */
		while(numBlocks)
		{
			/* Get new blocks from top of list */
			newDataUnitBlock = dataUnitPool->mem.freeList;
			newBlock = thisPool->mem.freeList;

			/* Remove newBlock from the free list */

			dataUnitPool->mem.freeList = newDataUnitBlock->memHeader.link.next;
			dataUnitPool->numAllocBlocks++;

			thisPool->mem.freeList = newBlock->memHeader.link.next;
			thisPool->numAllocBlocks++;

			/* Skip header info */
			pMem = (tData_Unit*) ((u8*)newDataUnitBlock + SYS_MEM_HEADER_LENGTH);
			pMem->pDataSeg = (u8*) ((u8*)newBlock + SYS_MEM_HEADER_LENGTH);

			/* Set max block size. This will be overridden for last block below */
			pMem->length = DATA_TRAFFIC_BLOCK_LENGTH;

			pMem->Start = 0;
			pMem->pNext = NULL;

			memcpy(pMem->pDataSeg, pData, pMem->length);
			pData += pMem->length;

			pPrev->pNext = pMem;
			pPrev = pMem;

#ifdef SYS_MEM_CNFG_PROTECTION
			newDataUnitBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
			*((u32*) ((u8*)pMem + dataUnitPool->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;

			newBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
			*((u32*) ((u8*)pMem->pDataSeg + thisPool->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;
#endif

#ifdef SYS_MEM_MONITOR_ENABLED
			if(dataUnitPool->numAllocBlocks > dataUnitPool->maxNumAllocBlocks) dataUnitPool->maxNumAllocBlocks = dataUnitPool->numAllocBlocks;
			//if(size > thisPool->maxAllocSize) thisPool->maxAllocSize = size;

			if(thisPool->numAllocBlocks > thisPool->maxNumAllocBlocks) thisPool->maxNumAllocBlocks = thisPool->numAllocBlocks;
			//if(size > thisPool->maxAllocSize) thisPool->maxAllocSize = size;
#endif

	//		newDataUnitBlock->memHeader.link.top = dataUnitPool;
			newDataUnitBlock->memHeader.numAllocations = 1;

	//		newBlock->memHeader.link.top = thisPool;
			newBlock->memHeader.numAllocations = 1;

#ifdef DEBUG_ENABLED
			newDataUnitBlock->memHeader.size = sizeof(tData_Unit);
			newDataUnitBlock->memHeader.file = file;
			newDataUnitBlock->memHeader.line = line;
			strncpy(newDataUnitBlock->memHeader.threadName, get_CurrentTaskName(), MAX_THREAD_NAME - 1);
			newDataUnitBlock->memHeader.threadName[MAX_THREAD_NAME - 1] = '\0';
			newDataUnitBlock->memHeader.timestamp = osalTimeGet();

			newBlock->memHeader.size = DATA_TRAFFIC_BLOCK_LENGTH;
			newBlock->memHeader.file = file;
			newBlock->memHeader.line = line;
			strncpy(newBlock->memHeader.threadName, get_CurrentTaskName(), MAX_THREAD_NAME - 1);
			newBlock->memHeader.threadName[MAX_THREAD_NAME - 1] = '\0';
			newBlock->memHeader.timestamp = osalTimeGet();
#endif
			numBlocks --;
		}

        if (pMem != NULL)
        {
            /* Update last partial block length */
            pMem->length += (u16) lastBlockSize;
            pMem->length &= ~(lastPartialBlock << DATA_TRAFFIC_BLOCK_LENGTH_BITS);
        }
		
		pPrev = head.pNext;

		MUTEX_GIVE(&MemLocks[poolType]);
		MUTEX_GIVE(&MemLocks[poolType - 2]);



	#ifdef MEM_MON_BY_THREAD
		SysMem_LogThreadStackUsage();
	#endif
		/* Return pointer to the list of allocated blocks */
		return pPrev;
	}
		/* out of mem */
	MUTEX_GIVE(&MemLocks[poolType]);
	MUTEX_GIVE(&MemLocks[poolType - 2]);
#ifdef DEBUG_ENABLED
	SysMemDisplayAllocations();
#endif
	SYS_ASSERT(0);
	return NULL;
}

/********************************************************************************************
* Function:		SysMemoryAddAllocBlk
*
* Parameters:  
*				ppMem	: pointer to memory block
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	Increment reference count of all blocks in the list 
*********************************************************************************************/
extern RET_STATUS_E SysMemoryAddAllocBlk(void* pMem)
{
	//MEM_POOL_TYPES_E poolType;
    pSysMemBlock thisBlock, dataUnitBlock;
    //SysMemPool *pool;
	tData_Unit *pMemBlk = pMem, *ptempMemBlk = pMem;


    /* Move back to the real memory block start */
	thisBlock = (pSysMemBlock)(((u32)(pMemBlk->pDataSeg - pMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);

	//pool = thisBlock->memHeader.link.top;
	//poolType = pool->poolType;

	/* Caution: Following optimization is based on assumption that
	 * MEM_POOL_DL_DATA_UNIT and MEM_POOL_UL_DATA_UNIT
	 * are always defined earlier than MEM_POOL_DL_DATA
	 * and MEM_POOL_UL_DATA in enumeration list and offset
	 * between DATA and DATA_UNIT is always 2
	 */
	//MUTEX_TAKE&(MemLocks[poolType - 2]);
	//MUTEX_TAKE(&MemLocks[poolType]);

	while( (ptempMemBlk != NULL))
	{
		dataUnitBlock = (pSysMemBlock)(((u32)ptempMemBlk) - SYS_MEM_HEADER_LENGTH);
		thisBlock = (pSysMemBlock)(((u32)(ptempMemBlk->pDataSeg - ptempMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);
	
        SYS_ASSERT(dataUnitBlock->memHeader.numAllocations != 0);
        SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);
		/* increment the number of allocations */
		dataUnitBlock->memHeader.numAllocations++;
		thisBlock->memHeader.numAllocations++;

		ptempMemBlk = ptempMemBlk->pNext;
	}

	//MUTEX_GIVE(&MemLocks[poolType]);
	//MUTEX_GIVE(&MemLocks[poolType - 2]);

    return RET_SUCCESS;
}

/********************************************************************************************
* Function:		SysMemoryNoLockAddAllocBlk
*
* Parameters:  
*				ppMem	: pointer to memory block
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	Increment reference count of all blocks in the list without mutex
*********************************************************************************************/
extern RET_STATUS_E SysMemoryNoLockAddAllocBlk(void* pMem)
{
    pSysMemBlock thisBlock, dataUnitBlock;
	tData_Unit *pMemBlk = pMem;
	while( (pMemBlk != NULL))
	{
		dataUnitBlock = (pSysMemBlock)(((u32)pMemBlk) - SYS_MEM_HEADER_LENGTH);
		thisBlock = (pSysMemBlock)(((u32)(pMemBlk->pDataSeg - pMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);
        SYS_ASSERT(dataUnitBlock->memHeader.numAllocations != 0);
        SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);

		/* increment the number of allocations */
		dataUnitBlock->memHeader.numAllocations++;
		thisBlock->memHeader.numAllocations++;
		pMemBlk = pMemBlk->pNext;
	}
    return RET_SUCCESS;
}
/********************************************************************************************
* Function:		SysMemoryAddAllocBlkSeg
*
* Parameters:  
*				ppMem	: pointer to memory block
*				size	: Desired block size
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	Increment reference count of all blocks in the Memory segment 
*********************************************************************************************/
extern RET_STATUS_E SysMemoryAddAllocBlkSeg(void* pMem, s32 size)
{
	//MEM_POOL_TYPES_E poolType;
    pSysMemBlock thisBlock, dataUnitBlock;
    tData_Unit *pMemBlk = pMem, *ptempMemBlk = pMem;
	//SysMemPool *pool;


    /* Move back to the real memory block start */
	thisBlock = (pSysMemBlock)(((u32)(pMemBlk->pDataSeg - pMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);
	//pool = thisBlock->memHeader.link.top;
	//poolType = pool->poolType;

	/* Caution: Following optimization is based on assumption that
	 * MEM_POOL_DL_DATA_UNIT and MEM_POOL_UL_DATA_UNIT
	 * are always defined earlier than MEM_POOL_DL_DATA
	 * and MEM_POOL_UL_DATA in enumeration list and offset
	 * between DATA and DATA_UNIT is always 2
	 */
	//MUTEX_TAKE(&MemLocks[poolType - 2]);
	//MUTEX_TAKE(&MemLocks[poolType]);

	while( (ptempMemBlk != NULL)&&(size > 0) )
	{
		size -= ptempMemBlk->length;
		dataUnitBlock = (pSysMemBlock)(((u32)ptempMemBlk) - SYS_MEM_HEADER_LENGTH);
		thisBlock = (pSysMemBlock)(((u32)(ptempMemBlk->pDataSeg - ptempMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);
        SYS_ASSERT(dataUnitBlock->memHeader.numAllocations != 0);
        SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);

		/* increment the number of allocations */
		dataUnitBlock->memHeader.numAllocations++;
		thisBlock->memHeader.numAllocations++;

		ptempMemBlk = ptempMemBlk->pNext;
	}

	//MUTEX_GIVE(&MemLocks[poolType]);
	//MUTEX_GIVE(&MemLocks[poolType - 2]);

    return RET_SUCCESS;
}

/********************************************************************************************
* Function:		SysMemoryAddAllocBlkData
*
* Parameters:  
*				ppMem	: pointer to memory block
*				size	: Desired block size
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	Increment reference count of all blocks in the Data
*********************************************************************************************/
extern RET_STATUS_E SysMemoryAddAllocBlkData(void* pMem, s16 size)
{
    pSysMemBlock thisBlock;
    //SysMemPool *pool;
	tData_Unit *pDataUnit = pMem;
	//MEM_POOL_TYPES_E poolType;

    /* Move back to the real memory block start */
	thisBlock = (pSysMemBlock)(((u32)(pDataUnit->pDataSeg - pDataUnit->Start)) - SYS_MEM_HEADER_LENGTH);

	//pool = thisBlock->memHeader.link.top;
	//poolType = pool->poolType;


	/* Acquire mutex/lock */
	//MUTEX_TAKE(&MemLocks[poolType])

	while( (pDataUnit != NULL)&&(size > 0) )
	{
		thisBlock = (pSysMemBlock)(((u32)(pDataUnit->pDataSeg - pDataUnit->Start)) - SYS_MEM_HEADER_LENGTH);

        SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);
		/* increment the number of allocations */
		thisBlock->memHeader.numAllocations++;

		size -= pDataUnit->length;
		pDataUnit = pDataUnit->pNext;
	}

	/* We can release the mutex/lock now */
	//MUTEX_GIVE(&MemLocks[poolType]);

    return RET_SUCCESS;
}

/********************************************************************************************
* Function:		SysMemoryAddAlloc
*
* Parameters:  
*				ppMem	: pointer to memory block
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	Increment reference count of all memory blocks
*********************************************************************************************/
extern RET_STATUS_E SysMemoryAddAlloc(void* pMem)
{
    pSysMemBlock thisBlock;
    //SysMemPool *pool;
	//MEM_POOL_TYPES_E poolType;

    /* Move back to the real memory block start */
    thisBlock = (pSysMemBlock)(((u32)pMem) - SYS_MEM_HEADER_LENGTH);

    //pool = thisBlock->memHeader.link.top;
	//poolType = pool->poolType;

    SYS_ASSERT(thisBlock->memHeader.link.next == NULL);
    SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);
	/* Acquire mutex/lock */
	//MUTEX_TAKE(&MemLocks[poolType]);

    /* increment the number of allocations */
    thisBlock->memHeader.numAllocations++;

	/* We can release the mutex/lock now */
	//MUTEX_GIVE(&MemLocks[poolType]);

    return RET_SUCCESS;
}

/********************************************************************************************
* Function:		SysMemoryNoLockAddAlloc
*
* Parameters:  
*				ppMem	: pointer to memory block
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	Increment reference count of all no lock memory blocks
*********************************************************************************************/
extern RET_STATUS_E SysMemoryNoLockAddAlloc(void* pMem)
{
    pSysMemBlock thisBlock;

    /* Move back to the real memory block start */
    thisBlock = (pSysMemBlock)(((u32)pMem) - SYS_MEM_HEADER_LENGTH);

    SYS_ASSERT(thisBlock->memHeader.link.next == NULL);
    SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);
    /* increment the number of allocations */
    thisBlock->memHeader.numAllocations++;

    return RET_SUCCESS;
}

/********************************************************************************************
* Function:		SysMemoryNoLockAddAllocBlkSeg
*
* Parameters:  
*				ppMem	: pointer to memory block
*				size	: Desired block size
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	Increment reference count of all blocks in the Segment with No Lock 
*********************************************************************************************/
extern RET_STATUS_E SysMemoryNoLockAddAllocBlkSeg(void* pMem, s32 size)
{
    pSysMemBlock thisBlock, dataUnitBlock;
	//tData_Unit *pMemBlk = pMem;
	tData_Unit *ptempMemBlk = pMem;


	while( (ptempMemBlk != NULL)&&(size > 0) )
	{
		size -= ptempMemBlk->length;
		dataUnitBlock = (pSysMemBlock)(((u32)ptempMemBlk) - SYS_MEM_HEADER_LENGTH);
		thisBlock = (pSysMemBlock)(((u32)(ptempMemBlk->pDataSeg - ptempMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);
		
        SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);
        SYS_ASSERT(dataUnitBlock->memHeader.numAllocations != 0);

		/* increment the number of allocations */
		dataUnitBlock->memHeader.numAllocations++;
		thisBlock->memHeader.numAllocations++;

		ptempMemBlk = ptempMemBlk->pNext;
	}
    return RET_SUCCESS;
}

/********************************************************************************************
* Function:		SysDeallocateMemory
*
* Parameters:  
*				ppMem	: pointer to memory
*				file	: Caller file name to be logged (for debugging in debug mode only)
*				line	: Caller file line number to be logged (for debugging only)
*
*  Returns:		TRUE on success
*				FALSE on failure
*
* Description:	DeAllocate memory function
*********************************************************************************************/
extern RET_STATUS_E SysDeallocateMemory(void** ppMem)
{
    pSysMemBlock thisBlock;
    SysMemPool *pool;
	MEM_POOL_TYPES_E poolType = MEM_POOL_ANY;
	
#ifdef SYS_MEM_CNFG_PROTECTION
	u32* memProtectionFooter;
#endif
	
    if (*ppMem == NULL)
    {
        /* memory pointer is not valid */
        return RET_ERROR;
    }


    /* Move back to the real memory block start */
    thisBlock = (pSysMemBlock)(((u32)*ppMem) - SYS_MEM_HEADER_LENGTH);
    

#ifdef SYS_MEM_CNFG_PROTECTION

	if(thisBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
	{
	    plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,thisBlock->memHeader.memProtectionHeaderWord);
		return RET_INVALID;
	}

	memProtectionFooter = (u32*) ((u8*)thisBlock + SYS_MEM_HEADER_LENGTH + thisBlock->memHeader.link.top->blockSize);
	
	if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
	{
	    plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,*memProtectionFooter);
		return RET_INVALID;
	}

#endif /* SYS_MEM_CNFG_PROTECTION */

	pool = thisBlock->memHeader.link.top;
	poolType = pool->poolType;
#ifdef DEBUG_ENABLED
	if( poolType > MEM_POOL_ANY )
	{
		PRINT("dealloc memory error poolType %x %x %x %x\n",poolType,(u32)thisBlock,
			(u32)thisBlock->memHeader.link.top, (u32)thisBlock->memHeader.link.next);

		return RET_INVALID;
	}
#endif
	/* Acquire mutex/lock */
	MUTEX_TAKE(&MemLocks[poolType]);


#ifdef DEBUG_ENABLED
    if(thisBlock->memHeader.numAllocations == 0xfffffff0)
    {
    	plLog(INF, "dealloc a memory already in free list %x\n",thisBlock);
    }
#endif
    /* free the block if no more users */
    if (--thisBlock->memHeader.numAllocations == 0)
    {
#ifdef DEBUG_ENABLED
        if(thisBlock->memHeader.link.next != NULL)
        {
        	plLog(INF, "dealloc error it is already in list poolType %d block size %d\n",poolType,pool->blockSize);
		    *ppMem = NULL;
        }
	  else
#endif
	  {
	        thisBlock->memHeader.link.next = pool->mem.freeList;
	        pool->mem.freeList = thisBlock;
		    pool->numAllocBlocks--;

	        if(poolType == MEM_POOL_HI_PRIORITY_GEN)
	        {
	            g_HI_Byte_Num -= pool->blockSize;
	        }

	        if(poolType == MEM_POOL_LO_PRIORITY_GEN)
	        {
	            g_LO_Byte_Num -= pool->blockSize;
	        }


#ifdef DEBUG_ENABLED
	        thisBlock->memHeader.size = 0;
	        thisBlock->memHeader.file = NULL;
	        thisBlock->memHeader.line = 0;
			thisBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
			thisBlock->memHeader.memProtectionHeaderWord = 0;
#endif

	        *ppMem = NULL;
	  }
    }

	/* We can release the mutex/lock now */
	MUTEX_GIVE(&MemLocks[poolType]);

    return RET_SUCCESS;
}


extern RET_STATUS_E SysDeallocateMemoryBlkAllList(void** ppMem,u32 Size)
{
    void *pPMemBlk;
    u32 tempSize = Size;
    pSysMemBlock PthisBlock = NULL;
    pSysMemBlock Ptemplist[MAX_DEALLOC_BUFFER_LIST] = {0};
    SysMemPool *Ppool;
    MEM_POOL_TYPES_E PpoolType;

#ifdef SYS_MEM_CNFG_PROTECTION
      u32* memProtectionFooter;
#endif

	pPMemBlk = ppMem[0];
	PthisBlock = (pSysMemBlock)(((u32)pPMemBlk) - SYS_MEM_HEADER_LENGTH);
	Ppool = PthisBlock->memHeader.link.top;
	PpoolType = Ppool->poolType;
    if (*ppMem == NULL)
    {
        /* memory pointer is not valid */
      return RET_ERROR;
    }
    

#ifdef SYS_MEM_CNFG_PROTECTION

    if(PthisBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
    {
        plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,PthisBlock->memHeader.memProtectionHeaderWord);
        return RET_INVALID;
    }

    memProtectionFooter = (u32*) ((u8*)PthisBlock + SYS_MEM_HEADER_LENGTH + PthisBlock->memHeader.link.top->blockSize);

    if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
    {
        plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,*memProtectionFooter);
        return RET_INVALID;
    }

#endif /* SYS_MEM_CNFG_PROTECTION */
	

	while( Size--)
	{
		pPMemBlk = ppMem[Size];
		PthisBlock = (pSysMemBlock)(((u32)pPMemBlk) - SYS_MEM_HEADER_LENGTH);

		 /* free the block if no more users */
		 if (--PthisBlock->memHeader.numAllocations == 0)  
		 {
			 Ptemplist[Size]=PthisBlock;
			 Ptemplist[Size]->memHeader.link.next=Ptemplist[Size+1];

#ifdef SYS_MEM_CNFG_PROTECTION
			 PthisBlock->memHeader.memProtectionHeaderWord = 0;
#endif

			pPMemBlk = NULL;
		}
	}
	if(tempSize != 0 && Ptemplist[tempSize-1] != NULL)
	{

    	MUTEX_TAKE(&MemLocks[PpoolType]);
    	Ptemplist[tempSize-1]->memHeader.link.next = Ppool->mem.freeList;
    	Ppool->mem.freeList = Ptemplist[0];
    	Ppool->numAllocBlocks = Ppool->numAllocBlocks-tempSize;
     /* We can release the mutex/lock now */
    	MUTEX_GIVE(&MemLocks[PpoolType]);
	}
    return RET_SUCCESS;
}
/*Limitation Note: Only this function is written for Data Plane Pools*/
extern void SysCreatePoolPageList(MEM_POOL_TYPES_E poolType,u32 totalListBlocks)
{
	u32 i;
	SysMemPool *thisPool = SysMemConfigInfo.MemConfig;
	SysMemDataPoolList *nextPoolPage=NULL,*pHead=NULL;
    pSysMemBlock newBlock = NULL;
	/*-1 because the pool pointer will become the first page.*/
	u32 totalPages=(totalListBlocks/MEM_POOL_PAGE_SIZE)-1;
	 
	/* Advance to start of desired pool type (we have multiple of same type
	 * in some cases) */
	thisPool += PoolIndexTable[poolType];

	if( (totalPages+1)*MEM_POOL_PAGE_SIZE > thisPool->totalBlocks )
	{
		plLog(INF, "Pool Pages creation Failed, not enough memory blocks\n");
		SYS_ASSERT(0);
	}
	if(totalListBlocks & (MEM_POOL_PAGE_SIZE-1))
	{
		plLog(INF, "Pool Pages creation Failed, data pool blocks are not multiple of Page size\n");
		SYS_ASSERT(0);
	}

	totalBlocks[poolType-GEN_PERPOSE_POOLS_NUMBER]=totalPages+1;

	pHead=nextPoolPage= (SysMemDataPoolList*)osal_MemAlloc(sizeof(SysMemDataPoolList));
	while(totalPages)
	{
		nextPoolPage->freeList= thisPool->mem.freeList;
		
		newBlock=thisPool->mem.freeList;
		for(i=MEM_POOL_PAGE_SIZE-1; i>0; i--)
		{
			newBlock=newBlock->memHeader.link.next;
		}
		thisPool->mem.freeList=newBlock->memHeader.link.next;
		thisPool->totalBlocks-=MEM_POOL_PAGE_SIZE;

		newBlock->memHeader.link.next=NULL;
		
		nextPoolPage->pPoolPageNext= (SysMemDataPoolList*)osal_MemAlloc(sizeof(SysMemDataPoolList));
		nextPoolPage=nextPoolPage->pPoolPageNext;

		totalPages--;
	}
	nextPoolPage->freeList=thisPool->mem.freeList;
	thisPool->mem.freeList=NULL;

	nextPoolPage->pPoolPageNext=NULL;
	/*Keeping Track of First Free Data Plane Page*/
	pListCurrentDataPage[poolType-GEN_PERPOSE_POOLS_NUMBER]=pHead;//->pPoolPageNext;

	pListEmptyDataPage[poolType-GEN_PERPOSE_POOLS_NUMBER]=NULL;
	
}

/********************************************************************************************
* Function:		SysMemConfig
*
* Parameters:  
*				memCfg			: mem pools to configure
*				numberOfPools	: total number of pools
*
*  Returns:		None
*
* Description:	Configure memory pools
*********************************************************************************************/

extern void SysMemConfig(SysMemPool *memCfg, u32 numberOfPools)
{
    unsigned int i;
	int poolType;
    
    SysMemConfigInfo.MemConfig = memCfg;
    SysMemConfigInfo.numMemPools = numberOfPools;

    MUTEX_CREATE(&MUT_MEM_DL_DATA);
    MUTEX_CREATE(&MUT_MEM_UL_DATA);
	MUTEX_CREATE(&MUT_MEM_DL_DATA_UNIT);
	MUTEX_CREATE(&MUT_MEM_UL_DATA_UNIT);
	MUTEX_CREATE(&MUT_MEM_HIP_GEN);
	MUTEX_CREATE(&MUT_MEM_MAC_TX);
    MUTEX_CREATE(&MUT_MEM_LOGGING);
	MUTEX_CREATE(&MUT_MEM_MAC_RX);
	MUTEX_CREATE(&MUT_MEM_LOP_GEN);

	memset(PoolIndexTable, 0x00, sizeof(u8)*LAST_MEM_POOL);

	/* LUT to translate pool type and size to pool type in one go */
	memset(poolTypeLUT, 0, sizeof(poolTypeLUT));
	for(poolType = FIRST_MEM_POOL; poolType < LAST_MEM_POOL; poolType ++)
	{
		if(poolType == MEM_POOL_ANY)
		{
			poolTypeLUT[poolType][0] = MEM_POOL_HI_PRIORITY_GEN;
			poolTypeLUT[poolType][1] = MEM_POOL_LO_PRIORITY_GEN;
		}
		else
		{
			poolTypeLUT[poolType][0] = poolType;
			poolTypeLUT[poolType][1] = poolType;
		}
	}

    for (i = 0; i < numberOfPools; i++)
    {
        u8 *endOfPool, *startOfBlock;
        u32 trueBlockSize;
        pSysMemBlock thisBlock;

        trueBlockSize = SYS_CALC_BLOCK_SIZE(memCfg->blockSize);
        startOfBlock = (u8 *)memCfg->mem.startOfPhysicalMemory;
        memCfg->mem.freeList = (pSysMemBlock) memCfg->mem.startOfPhysicalMemory;
        memCfg->mem.tag = 0;
        endOfPool = startOfBlock + memCfg->totalPoolSize;

        memCfg->pFirstBlock = (pSysMemBlock)startOfBlock;
		memCfg->numAllocBlocks = 0;
		memCfg->pPoolPageNext=NULL;
		memCfg->mem.freeList->memHeader.link.top= (SysMemPool *)memCfg;
#ifdef SYS_MEM_MONITOR_ENABLED
		memCfg->maxNumAllocBlocks = 0;
		memCfg->maxAllocSize = 0;
#endif

        do
        {
            thisBlock = (pSysMemBlock)startOfBlock;

			/* startOfBlock is a u8*, so this is a byte address increment,
			   which points to next block in list */
            
			startOfBlock += trueBlockSize;

            thisBlock->memHeader.link.next = (pSysMemBlock)startOfBlock;
            thisBlock->memHeader.numAllocations = 0;

			thisBlock->memHeader.link.top=(SysMemPool *)memCfg;

#ifdef DEBUG_ENABLED
            thisBlock->memHeader.size = 0;
            thisBlock->memHeader.file = NULL;
            thisBlock->memHeader.line = 0;
			thisBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
			thisBlock->memHeader.memProtectionHeaderWord = 0;
#endif

        } while (startOfBlock < endOfPool);


        thisBlock->memHeader.link.next = NULL;   /* Mark last block as end of stack */
		thisBlock->memHeader.link.top=(SysMemPool *)memCfg;
		if( memCfg->poolType < (LAST_MEM_POOL-1) )
		{
			PoolIndexTable[1+(memCfg->poolType)]++;
			if(memCfg->poolType != (memCfg+1)->poolType)
			{
				PoolIndexTable[1+(memCfg->poolType)] += PoolIndexTable[(memCfg->poolType)];
			}
		}
        memCfg++;                                /* Move on to next pool */
    }

}

/********************************************************************************************
* Function:		SysMemConfig
*
* Parameters:  
*				memCfg			: mem pools to configure
*				numberOfPools	: total number of pools
*
*  Returns:		None
*
* Description:	Configure memory pools
*********************************************************************************************/

extern void SysMemRelease()
{
	u8 i;
	SysMemDataPoolList *pTemp;
	void * pDealloc;

#ifdef SECOND_MUTEX
    for(i = 0; i < g_u32LocalPoolIndexAlloc; i++)
    {
        MUTEX_DELETE(&g_pLocalPoolMonitorAlloc[i]->mutex);
    }
    for(i = 0; i < g_u32LocalPoolIndexDealloc; i++)
    {
        MUTEX_DELETE(&g_pLocalPoolMonitorDealloc[i]->mutex);
    }
#endif
    g_u32LocalPoolIndexAlloc = 0;
    g_u32LocalPoolIndexDealloc = 0;

    MUTEX_DELETE(&MUT_MEM_HIP_GEN);
    MUTEX_DELETE(&MUT_MEM_LOP_GEN);
    
    MUTEX_DELETE(&MUT_MEM_DL_DATA);
	MUTEX_DELETE(&MUT_MEM_UL_DATA);
	MUTEX_DELETE(&MUT_MEM_DL_DATA_UNIT);
	MUTEX_DELETE(&MUT_MEM_UL_DATA_UNIT);
	
	MUTEX_DELETE(&MUT_MEM_MAC_TX);
    MUTEX_DELETE(&MUT_MEM_MAC_RX);
    
	MUTEX_DELETE(&MUT_MEM_LOGGING);
	

	memset(MemLocks,0,sizeof(SYS_Mutex)*LAST_MEM_POOL);

    for(i = 0; i < MEM_POOL_SECOND_END - MEM_POOL_SECOND_START; i++)
    {
        MUTEX_DELETE(&gastSecondPoolMutex[i]);
    }

    allocated[0]=0;allocated[2]=0;allocated[1]=0;allocated[3]=0;
    g_HI_Byte_Num=0;
    g_LO_Byte_Num=0;
    g_UL_DU_Byte = 0;
    g_UL_Data_Byte = 0;
    
#ifdef SECOND_MUTEX
    for(i = 0; i < g_u32LocalPoolIndexAlloc; i++)
    {
        if(g_pLocalPoolMonitorAlloc[i]->poolType == MEM_POOL_UL_DATA_UNIT)
        {
            MUTEX_TAKE(&g_pLocalPoolMonitorAlloc[i]->mutex);
            g_UL_DU_Byte += g_pLocalPoolMonitorAlloc[i]->blocksAllocs;
            g_pLocalPoolMonitorAlloc[i]->blocksAllocs = 0;
            MUTEX_GIVE(&g_pLocalPoolMonitorAlloc[i]->mutex);
        }
        if(g_pLocalPoolMonitorAlloc[i]->poolType == MEM_POOL_UL_DATA)
        {
            MUTEX_TAKE(&g_pLocalPoolMonitorAlloc[i]->mutex);
            g_UL_Data_Byte += g_pLocalPoolMonitorAlloc[i]->blocksAllocs;
            g_pLocalPoolMonitorAlloc[i]->blocksAllocs = 0;
            MUTEX_GIVE(&g_pLocalPoolMonitorAlloc[i]->mutex);
        }
    }
    for(i = 0; i < g_u32LocalPoolIndexDealloc; i++)
    {
        if(g_pLocalPoolMonitorDealloc[i]->poolType == MEM_POOL_UL_DATA_UNIT)
        {
            MUTEX_TAKE(&g_pLocalPoolMonitorDealloc[i]->mutex);
            g_UL_DU_Byte -= g_pLocalPoolMonitorDealloc[i]->blocksAllocs;
            g_pLocalPoolMonitorDealloc[i]->blocksAllocs = 0;
            MUTEX_GIVE(&g_pLocalPoolMonitorDealloc[i]->mutex);
        }
        if(g_pLocalPoolMonitorDealloc[i]->poolType == MEM_POOL_UL_DATA)
        {
            MUTEX_TAKE(&g_pLocalPoolMonitorDealloc[i]->mutex);
            g_UL_Data_Byte -= g_pLocalPoolMonitorDealloc[i]->blocksAllocs;
            g_pLocalPoolMonitorDealloc[i]->blocksAllocs = 0;
            MUTEX_GIVE(&g_pLocalPoolMonitorDealloc[i]->mutex);
        }
    }
#endif
	for(i=0;i<NO_OF_DATA_PLANE_POOLS;i++)
	{
		pTemp =  pListCurrentDataPage[i];
		while(pTemp)
		{
			pDealloc = pTemp;
			pTemp = pTemp->pPoolPageNext;
			osal_MemFree(pDealloc);
			
		}
		pTemp =  pListEmptyDataPage[i];
		while(pTemp)
		{
			pDealloc = pTemp;
			pTemp = pTemp->pPoolPageNext;
			osal_MemFree(pDealloc);
			
		}
	}


}


