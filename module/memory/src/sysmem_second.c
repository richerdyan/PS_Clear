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

/**********************************TYPE DEFINITIONS*************************************/

#define MEM_POOL_DEF(x, y, z)
#include "sys_mem_pools.h"

#define THIS_MODULE           MODULE_MEMORY

SYS_Mutex gastSecondPoolMutex[MEM_POOL_SECOND_END - MEM_POOL_SECOND_START]={0};

tSysMemPoolSecondary *pUlData=NULL;
tSysMemPoolSecondary *pUlDataUnit=NULL;
tSysMemPoolSecondary *pUlDataDealloc=NULL;
tSysMemPoolSecondary *pUlDataUnitDealloc=NULL;
tSysMemPoolSecondary *pDLData=NULL;
tSysMemPoolSecondary *pDLDataUnit=NULL;
tSysMemPoolSecondary *pDLDataDealloc=NULL;
tSysMemPoolSecondary *pDLDataUnitDealloc=NULL;


volatile u32 g_UL_Data_Byte = 0;
volatile u32 g_UL_DU_Byte = 0;

tSysMemPoolSecondary *g_pLocalPoolMonitorAlloc[50];
u32 g_u32LocalPoolIndexAlloc = 0;
tSysMemPoolSecondary *g_pLocalPoolMonitorDealloc[50];
u32 g_u32LocalPoolIndexDealloc = 0;

extern void SysLocalMemoryCount()
{
#ifdef SECOND_MUTEX
	u8 i = 0;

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
}

extern tSysMemPoolSecondary* SysLocalMemoryPoolCreate(MEM_POOL_TYPES_E poolType,u32 numOfBlocks)
{
	tSysMemPoolSecondary *pPool=NULL;

	SYS_HIP_GEN_MEM_ALLOC(pPool,sizeof(tSysMemPoolSecondary));
    if (NULL == pPool)
    {
        return NULL;
    }

	if(SysAllocateMemoryPool(pPool,numOfBlocks,poolType) != RET_SUCCESS)
	{
		SYS_MEM_DEALLOC(pPool);
		return NULL;
	}


#ifdef PAGE_DEBUG_ENABLED
	pPool->allocs=0;
	pPool->Deallocs=0;
#endif


	return pPool;
}

extern void SysLocalMemInit()
{
    int i = 0;
    
    for(i = 0; i < MEM_POOL_SECOND_END - MEM_POOL_SECOND_START; i++)
    {
        MUTEX_CREATE(&gastSecondPoolMutex[i]);
    }

    SYS_LOCAL_MEMORY_POOL_CREATE(pUlDataUnit,MEM_POOL_UL_DATA_UNIT,MEM_POOL_PAGE_SIZE);
    SYS_LOCAL_MEMORY_POOL_CREATE(pUlData,MEM_POOL_UL_DATA,MEM_POOL_PAGE_SIZE);

    SYS_LOCAL_MEMORY_POOL_CREATE(pUlDataUnitDealloc,MEM_POOL_UL_DATA_UNIT,0);
    SYS_LOCAL_MEMORY_POOL_CREATE(pUlDataDealloc,MEM_POOL_UL_DATA,0);

    SYS_LOCAL_MEMORY_POOL_CREATE(pDLDataUnit,MEM_POOL_DL_DATA_UNIT,MEM_POOL_PAGE_SIZE);
    SYS_LOCAL_MEMORY_POOL_CREATE(pDLData,MEM_POOL_DL_DATA,MEM_POOL_PAGE_SIZE);

    SYS_LOCAL_MEMORY_POOL_CREATE(pDLDataUnitDealloc,MEM_POOL_DL_DATA_UNIT,0);
    SYS_LOCAL_MEMORY_POOL_CREATE(pDLDataDealloc,MEM_POOL_DL_DATA,0);
}

/***************************************************************************************
* Function:		SysLocaltemAllocateMemory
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
/*Optimizing Keeping in Mind this Function only allocated Data Unit memory blocks*/
#if defined(DEBUG_ENABLED)
extern void* SysLocalAllocateMemory(tSysMemPoolSecondary *thisPool,u32 size, MEM_POOL_TYPES_E poolType, char* file, u32 line)
#else
extern void* SysLocalAllocateMemory(tSysMemPoolSecondary *thisPool,u32 size, MEM_POOL_TYPES_E poolType)
#endif
{   
    pSysMemBlock newBlock = NULL;
    void *pMem = NULL;
#ifdef SYS_MEM_MONITOR_ENABLED
	SysMemPool      *pSysMemPool = NULL;
#endif

#ifdef SECOND_MUTEX
    MUTEX_TAKE(&thisPool->mutex);
#endif
	if(!thisPool->blockList)
	{
		SYS_ASSERT(thisPool->totalBlocks == 0);

		if(SysAddBlocksfromMemoryPool(thisPool) != RET_SUCCESS)
        {
        #ifdef SECOND_MUTEX
            MUTEX_GIVE(&thisPool->mutex);
        #endif
            return NULL;
        }      
	}

	/* We found a free block, grab it and adjust the free list */
	newBlock = thisPool->blockList;

	/* Remove newBlock from the free list */
	thisPool->blockList = newBlock->memHeader.link.next;
	thisPool->totalBlocks--;
    thisPool->blocksAllocs++;

    SYS_ASSERT(thisPool->isAllocPool==1);

	/* Advance to block payload skipping info header */
	pMem = (void*) ((u8*)newBlock + SYS_MEM_HEADER_LENGTH);

#ifdef SYS_MEM_CNFG_PROTECTION
	newBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
	*((u32*) ((u8*)pMem + newBlock->memHeader.link.top->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;
#endif
#ifdef SYS_MEM_MONITOR_ENABLED
        pSysMemPool = newBlock->memHeader.link.top;
        pSysMemPool->numAllocBlocks++;

        if(pSysMemPool->numAllocBlocks > pSysMemPool->maxNumAllocBlocks) pSysMemPool->maxNumAllocBlocks = pSysMemPool->numAllocBlocks;
        if(size > pSysMemPool->maxAllocSize) pSysMemPool->maxAllocSize = size;
#endif


	SYS_ASSERT(newBlock->memHeader.numAllocations == 0);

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
#ifdef SECOND_MUTEX
    MUTEX_GIVE(&thisPool->mutex);
#endif
	return(pMem);
}

/***************************************************************************************
* Function:		SysLocalAllocateMemoryBlkLocked
*
* Parameters:  
*				dataPool		: UL Data Pool Pointer
*				dataUnitPool	: UL Data Unit Pool Pointer
*				size			: Desired block size
*				file			: Caller file name to be logged (for debugging in debug mode only)
*				line			: Caller file line number to be logged (for debugging only)
*
* Returns:		Pointer to valid block if successful
*				NULL if no free block could be allocated
*
* Description:	Allocate Uplink memory block of specified size from specific pool with lock
***************************************************************************************/
extern tData_Unit* SysLocalAllocateMemoryBlkLocked(tSysMemPoolSecondary *dataPool,tSysMemPoolSecondary *dataUnitPool,u32 size)
{
	tData_Unit*pMem;

	MUTEX_TAKE(&gastSecondPoolMutex[dataPool->poolType - MEM_POOL_SECOND_START]);
    
	pMem=SYS_LOCAL_MEM_ALLOC_BLK(dataPool,dataUnitPool,size);

	MUTEX_GIVE(&gastSecondPoolMutex[dataPool->poolType - MEM_POOL_SECOND_START]);				

	return pMem;
}

/***************************************************************************************
* Function:		SysLocalAllocateMemoryBlk
*
* Parameters:  
*				dataPool		: UL Data Pool Pointer
*				dataUnitPool	: UL Data Unit Pool Pointer
*				size			: Desired block size
*				file			: Caller file name to be logged (for debugging in debug mode only)
*				line			: Caller file line number to be logged (for debugging only)
*
* Returns:		Pointer to valid block if successful
*				NULL if no free block could be allocated
*
* Description:	Allocate Uplink memory block of specified size from specific pool
***************************************************************************************/
#ifdef DEBUG_ENABLED
extern tData_Unit* SysLocalAllocateMemoryBlk(tSysMemPoolSecondary *dataPool,tSysMemPoolSecondary *dataUnitPool,u32 size, char* file, u32 line)
#else
extern tData_Unit* SysLocalAllocateMemoryBlk(tSysMemPoolSecondary *dataPool,tSysMemPoolSecondary *dataUnitPool,u32 size)
#endif
{   
    pSysMemBlock newBlock, newDataUnitBlock,temp = NULL;
    tData_Unit* pMem = NULL, head = { 0 }, * pPrev = NULL;
	u32 lastBlockSize;
	u32 lastPartialBlock;
	u32 numBlocks;

#ifdef SECOND_MUTEX
    MUTEX_TAKE(&dataUnitPool->mutex);
    MUTEX_TAKE(&dataPool->mutex);
#endif


	/* Last partial block size */
	lastBlockSize = size & (DATA_TRAFFIC_BLOCK_LENGTH - 1);
	/* Is there really a last partial block? */
	lastPartialBlock = (lastBlockSize > 0)?(1):(0);
	/* Total number of blocks to allocate */
	numBlocks = (size >> DATA_TRAFFIC_BLOCK_LENGTH_BITS) + lastPartialBlock;

	pPrev = &head;	

	if(!dataUnitPool->blockList)
	{
	    SYS_ASSERT(dataUnitPool->totalBlocks == 0);
        if(SysAddBlocksfromMemoryPool(dataUnitPool) != RET_SUCCESS)
        {
        #ifdef SECOND_MUTEX
            MUTEX_GIVE(&dataUnitPool->mutex);
            MUTEX_GIVE(&dataPool->mutex);
        #endif

            return NULL;
        }      
            
	}
	if(!dataPool->blockList)
	{
	    SYS_ASSERT(dataPool->totalBlocks == 0);
		if(SysAddBlocksfromMemoryPool(dataPool) != RET_SUCCESS)
        {
        #ifdef SECOND_MUTEX
            MUTEX_GIVE(&dataUnitPool->mutex);
            MUTEX_GIVE(&dataPool->mutex);
        #endif
            return NULL;
        }      
	}

    SYS_ASSERT(dataUnitPool->isAllocPool==1);
    SYS_ASSERT(dataPool->isAllocPool==1);

	/* Get new blocks from top of list */
	newDataUnitBlock = dataUnitPool->blockList;
	newBlock = dataPool->blockList;
	while(numBlocks)
	{
		/* Skip header info */
		pMem = (tData_Unit*) ((u8*)newDataUnitBlock + SYS_MEM_HEADER_LENGTH);
		pMem->pDataSeg = (u8*) ((u8*)newBlock + SYS_MEM_HEADER_LENGTH);
		/* Set max block size. This will be overridden for last block below */
		pMem->length = DATA_TRAFFIC_BLOCK_LENGTH;
		pMem->Start = 0;
		pPrev->pNext = pMem;
		pPrev = pMem;
        
		/* Block is now ready to use with use count = 1 */
		SYS_ASSERT(newDataUnitBlock->memHeader.numAllocations == 0);
        SYS_ASSERT(newBlock->memHeader.numAllocations == 0);
		/*this check is for main memory Pool*/
		newDataUnitBlock->memHeader.numAllocations = 1;

		/*this check is for main memory Pool*/
		newBlock->memHeader.numAllocations = 1;

#ifdef SYS_MEM_CNFG_PROTECTION
        newDataUnitBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
        *((u32*) ((u8*)pMem + newDataUnitBlock->memHeader.link.top->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;

        newBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
        *((u32*) ((u8*)pMem->pDataSeg + newBlock->memHeader.link.top->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;
#endif

#ifdef SYS_MEM_MONITOR_ENABLED
    {
        SysMemPool      *pSysMemPool = NULL;
        pSysMemPool = newBlock->memHeader.link.top;
        pSysMemPool->numAllocBlocks++;
        if(pSysMemPool->numAllocBlocks > pSysMemPool->maxNumAllocBlocks) pSysMemPool->maxNumAllocBlocks = pSysMemPool->numAllocBlocks;
        if(size > pSysMemPool->maxAllocSize) pSysMemPool->maxAllocSize = size;

        pSysMemPool = newDataUnitBlock->memHeader.link.top;
        pSysMemPool->numAllocBlocks++;
        if(pSysMemPool->numAllocBlocks > pSysMemPool->maxNumAllocBlocks) pSysMemPool->maxNumAllocBlocks = pSysMemPool->numAllocBlocks;
        if(size > pSysMemPool->maxAllocSize) pSysMemPool->maxAllocSize = size;
    }
#endif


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
		temp = newDataUnitBlock;
		newDataUnitBlock = newDataUnitBlock->memHeader.link.next;
		temp->memHeader.link.next = NULL;
		temp = newBlock;
		newBlock = newBlock->memHeader.link.next;
		temp->memHeader.link.next = NULL;
		numBlocks --;

        dataPool->totalBlocks--;
        dataUnitPool->totalBlocks--;
        dataPool->blocksAllocs++;
        dataUnitPool->blocksAllocs++;


		if(!newDataUnitBlock)
		{
			if(SysAddBlocksfromMemoryPool(dataUnitPool) != RET_SUCCESS)
            {
            #ifdef SECOND_MUTEX
                MUTEX_GIVE(&dataUnitPool->mutex);
                MUTEX_GIVE(&dataPool->mutex);     
            #endif
                return NULL;
            }         
			newDataUnitBlock=dataUnitPool->blockList;
		}
		if(!newBlock)
		{
			if(SysAddBlocksfromMemoryPool(dataPool)!= RET_SUCCESS)
            {
            #ifdef SECOND_MUTEX
                MUTEX_GIVE(&dataUnitPool->mutex);
                MUTEX_GIVE(&dataPool->mutex);
            #endif
                return NULL;
            }         
			newBlock=dataPool->blockList;
		}
	}
	
	/* Update Free List free list */
	dataUnitPool->blockList = newDataUnitBlock;
	dataPool->blockList = newBlock;

	/* Update last partial block length */
	pMem->length += (u16) lastBlockSize;
	pMem->length &= ~(lastPartialBlock << DATA_TRAFFIC_BLOCK_LENGTH_BITS);
	pMem->pNext=NULL;
	pPrev = head.pNext;

#ifdef MEM_MON_BY_THREAD
	SysMem_LogThreadStackUsage();
#endif
	/* Return pointer to the list of allocated blocks */
#ifdef SECOND_MUTEX
    MUTEX_GIVE(&dataUnitPool->mutex);
    MUTEX_GIVE(&dataPool->mutex);
#endif
	return pPrev;
}

/************************************************************************************************
* Function:     MemLocalAllocAndCpyIntoBlks
*
* Parameters:  
*               dataPool        : UL Data Pool Pointer
*               dataUnitPool    : UL Data Unit Pool Pointer
*               size: Desired block size
*               IsUl: TRUE or FALSE
*               file: Caller file name to be logged (for debugging in debug mode only)
*               line: Caller file line number to be logged (for debugging only)
*
* Returns:      Pointer to valid block if successful
*               NULL if no free block could be allocated
*
* Description:  Allocate a memory block of specified size from specific Local pool and copy data into blocks
*******************************************************************************************************/
#ifdef DEBUG_ENABLED
extern tData_Unit* MemLocalAllocAndCpyIntoBlks(tSysMemPoolSecondary *dataPool,tSysMemPoolSecondary *dataUnitPool,u32 size, u8 *pData, BOOL IsUL, char* file, u32 line)
#else
extern tData_Unit* MemLocalAllocAndCpyIntoBlks(tSysMemPoolSecondary *dataPool,tSysMemPoolSecondary *dataUnitPool,u32 size, u8 *pData, BOOL IsUl)
#endif
{   
    pSysMemBlock newBlock, newDataUnitBlock ,temp= NULL;
    tData_Unit *pMem = NULL, head = { 0 }, *pPrev = NULL;
#ifdef SYS_MEM_MONITOR_ENABLED
	SysMemPool      *pSysMemPool = NULL;
#endif
    u32 lastBlockSize;
    u32 lastPartialBlock;
    u32 numBlocks;

    /* Last partial block size */
    lastBlockSize = size & (DATA_TRAFFIC_BLOCK_LENGTH - 1);
    /* Is there really a last partial block? */
    lastPartialBlock = (lastBlockSize > 0);
    /* Total number of blocks to allocate */
    numBlocks = (size >> DATA_TRAFFIC_BLOCK_LENGTH_BITS) + lastPartialBlock;

    MUTEX_TAKE(&gastSecondPoolMutex[dataPool->poolType - MEM_POOL_SECOND_START]);

    if(!dataUnitPool->blockList)
    {
        SYS_ASSERT(dataUnitPool->totalBlocks == 0);
        if(SysAddBlocksfromMemoryPool(dataUnitPool)!= RET_SUCCESS)
        {
            return NULL;
        }      
    }
    if(!dataPool->blockList)
    {
        SYS_ASSERT(dataPool->totalBlocks == 0);
        if(SysAddBlocksfromMemoryPool(dataPool)!= RET_SUCCESS)
        {
            return NULL;
        }      
    }

    pPrev = &head;

    /* Get new blocks from top of list */
    newDataUnitBlock = dataUnitPool->blockList;
    newBlock = dataPool->blockList;

    SYS_ASSERT(dataUnitPool->isAllocPool==1);
    SYS_ASSERT(dataPool->isAllocPool==1);

    /* Allocate calculated number of blocks */
    while(numBlocks)
    {
        /* Skip header info */
        pMem = (tData_Unit*) ((u8*)newDataUnitBlock + SYS_MEM_HEADER_LENGTH);
        pMem->pDataSeg = (u8*) ((u8*)newBlock + SYS_MEM_HEADER_LENGTH);

        /* Set max block size. This will be overridden for last block below */
        pMem->length = DATA_TRAFFIC_BLOCK_LENGTH;
        pMem->Start = 0;

        memcpy(pMem->pDataSeg, pData, pMem->length);
        pData += pMem->length;

        pPrev->pNext = pMem;
        pPrev = pMem;

#ifdef SYS_MEM_CNFG_PROTECTION
        newDataUnitBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
        *((u32*) ((u8*)pMem + newDataUnitBlock->memHeader.link.top->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;

        newBlock->memHeader.memProtectionHeaderWord = SYS_MEM_PROTECTION_WORD_PATTERN;
        *((u32*) ((u8*)pMem->pDataSeg + newBlock->memHeader.link.top->blockSize) ) = SYS_MEM_PROTECTION_WORD_PATTERN;
#endif

#ifdef SYS_MEM_MONITOR_ENABLED
                pSysMemPool = newBlock->memHeader.link.top;
                pSysMemPool->numAllocBlocks++;
                if(pSysMemPool->numAllocBlocks > pSysMemPool->maxNumAllocBlocks) pSysMemPool->maxNumAllocBlocks = pSysMemPool->numAllocBlocks;
                if(size > pSysMemPool->maxAllocSize) pSysMemPool->maxAllocSize = size;

                pSysMemPool = newDataUnitBlock->memHeader.link.top;
                pSysMemPool->numAllocBlocks++;
                if(pSysMemPool->numAllocBlocks > pSysMemPool->maxNumAllocBlocks) pSysMemPool->maxNumAllocBlocks = pSysMemPool->numAllocBlocks;
                if(size > pSysMemPool->maxAllocSize) pSysMemPool->maxAllocSize = size;
#endif

    

        SYS_ASSERT(newDataUnitBlock->memHeader.numAllocations == 0);
        SYS_ASSERT(newBlock->memHeader.numAllocations == 0);

        newDataUnitBlock->memHeader.numAllocations = 1;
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
        dataPool->totalBlocks--;
        dataUnitPool->totalBlocks--;
        dataPool->blocksAllocs++;
        dataUnitPool->blocksAllocs++;
        
        /* Remove newBlock from the free list */
        temp = newDataUnitBlock;
        newDataUnitBlock = newDataUnitBlock->memHeader.link.next;
        temp->memHeader.link.next = NULL;
        temp = newBlock;
        newBlock = newBlock->memHeader.link.next;
        temp->memHeader.link.next = NULL;

        if(!newDataUnitBlock)
        {
            if(SysAddBlocksfromMemoryPool(dataUnitPool)!= RET_SUCCESS)
            {
                return NULL;
            }         
            newDataUnitBlock=dataUnitPool->blockList;
        }
        if(!newBlock)
        {
            if(SysAddBlocksfromMemoryPool(dataPool)!= RET_SUCCESS)
            {
                return NULL;
            }         
            newBlock=dataPool->blockList;
        }
    }
    /* Remove newBlock from the free list */
    dataUnitPool->blockList = newDataUnitBlock;
    dataPool->blockList = newBlock;

    /* Update last partial block length */
    pMem->length += (u16) lastBlockSize;
    pMem->length &= ~(lastPartialBlock << DATA_TRAFFIC_BLOCK_LENGTH_BITS);
    pMem->pNext=NULL;

    pPrev = head.pNext;


#ifdef MEM_MON_BY_THREAD
	SysMem_LogThreadStackUsage();
#endif
    MUTEX_GIVE(&gastSecondPoolMutex[dataPool->poolType - MEM_POOL_SECOND_START]);    

    /* Return pointer to the list of allocated blocks */
    return pPrev;
}

/********************************************************************************************
* Function:     SysLocalDeallocateMemoryBlkList
*
* Parameters:  
*               ppMem       : pointer to memory block
*               ListSize    : No of data list that need to be deallocated
*
*  Returns:     TRUE on success
*               FALSE on failure
*
* Description:  DeAllocates list of SDUs-PDUs
*********************************************************************************************/
extern RET_STATUS_E SysLocalDeallocateMemoryBlkList(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem, u32 ListSize)
{
    //tData_Unit *pMemBlk = ppMem[ListSize-1];
    pSysMemBlock thisBlock, dataUnitBlock;
    tData_Unit *ptempMemBlk = NULL; 

#ifdef SYS_MEM_CNFG_PROTECTION
        u32* memProtectionFooter;
#endif
#ifdef SECOND_MUTEX
    MUTEX_TAKE(&dataUnitPool->mutex);

    MUTEX_TAKE(&pool->mutex);
#endif


    SYS_ASSERT(dataUnitPool->isAllocPool==0);
    SYS_ASSERT(pool->isAllocPool==0);
    while (ListSize--)
    {
        tData_Unit *pMemBlk = ppMem[ListSize];

        while(pMemBlk != NULL)
        {
            ptempMemBlk = pMemBlk->pNext;
            dataUnitBlock = (pSysMemBlock)(((u32)pMemBlk) - SYS_MEM_HEADER_LENGTH);
            thisBlock = (pSysMemBlock)(((u32)(pMemBlk->pDataSeg - pMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);
#ifdef SYS_MEM_CNFG_PROTECTION

            if(dataUnitBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
            {
                plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,dataUnitBlock->memHeader.memProtectionHeaderWord);

                return RET_INVALID;
            }

            memProtectionFooter = (u32*) ((u8*)dataUnitBlock + SYS_MEM_HEADER_LENGTH + dataUnitBlock->memHeader.link.top->blockSize);

            if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
            {
                plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,*memProtectionFooter);
                return RET_INVALID;
            }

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

#ifdef ENABLE_MEMMAN_ERROR_CHECKING
            /* check this looks like a memory block */
            if ((dataUnitPool < SysMemConfigInfo.MemConfig) ||
                (dataUnitPool >= SysMemConfigInfo.MemConfig + SysMemConfigInfo.numMemPools))
            {


                /* return failure here as pool is not valid */
                return RET_ERROR;
            }

            if ((pool < SysMemConfigInfo.MemConfig) ||
                (pool >= SysMemConfigInfo.MemConfig + SysMemConfigInfo.numMemPools))
            {


                /* return failure here as pool is not valid */
                return RET_ERROR;
            }
#endif

            /* free the block if no more users */
            if (--dataUnitBlock->memHeader.numAllocations == 0)
            {
                dataUnitBlock->memHeader.link.next = dataUnitPool->blockList;
                dataUnitPool->blockList = dataUnitBlock;

                dataUnitPool->totalBlocks++;
                dataUnitPool->blocksAllocs++;

#ifdef DEBUG_ENABLED
				dataUnitBlock->memHeader.size = 0;
				dataUnitBlock->memHeader.file = NULL;
				dataUnitBlock->memHeader.line = 0;
				dataUnitBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
                dataUnitBlock->memHeader.memProtectionHeaderWord = 0;
#endif

#ifdef SYS_MEM_MONITOR_ENABLED
                {
                    SysMemPool      *pSysMemPool = NULL;
                    pSysMemPool = dataUnitBlock->memHeader.link.top;
                    pSysMemPool->numAllocBlocks--;
                }
#endif

                SYS_ASSERT(dataUnitPool->totalBlocks <= MEM_POOL_PAGE_SIZE);
                if(dataUnitPool->totalBlocks == MEM_POOL_PAGE_SIZE)
                {
                    SysFlushIntoMemoryPool(dataUnitPool);
                }
            }

            /* free the block if no more users */
            if (--thisBlock->memHeader.numAllocations == 0)
            {
                thisBlock->memHeader.link.next = pool->blockList;
                pool->blockList = thisBlock;
                pool->totalBlocks++;
                pool->blocksAllocs++;
                

#ifdef DEBUG_ENABLED
				thisBlock->memHeader.size = 0;
				thisBlock->memHeader.file = NULL;
				thisBlock->memHeader.line = 0;
				thisBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
                thisBlock->memHeader.memProtectionHeaderWord = 0;
#endif
                
#ifdef SYS_MEM_MONITOR_ENABLED
                {
                    SysMemPool      *pSysMemPool = NULL;
    
                    pSysMemPool = thisBlock->memHeader.link.top;
                    pSysMemPool->numAllocBlocks--;
                }
#endif
                SYS_ASSERT(pool->totalBlocks <= MEM_POOL_PAGE_SIZE);
                if(pool->totalBlocks == MEM_POOL_PAGE_SIZE)
                {
                    SysFlushIntoMemoryPool(pool);
                }
            }
            pMemBlk = ptempMemBlk;
        }
    }
#ifdef SECOND_MUTEX
    MUTEX_GIVE(&dataUnitPool->mutex);
    MUTEX_GIVE(&pool->mutex);
#endif
    return RET_SUCCESS;
}

/********************************************************************************************
* Function:     SysLocalDeallocateMemoryBlk
*
* Parameters:  
*               ppMem   : pointer to memory block
*               size    : Desired block size
*               all     : TRUE or FALSE
*               file    : Caller file name to be logged (for debugging in debug mode only)
*               line    : Caller file line number to be logged (for debugging only)
*
*  Returns:     TRUE on success
*               FALSE on failure
*
* Description:  DeAllocate a memory block function 
*********************************************************************************************/
extern RET_STATUS_E SysLocalDeallocateMemoryBlkAll(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem)
{
    tData_Unit *pMemBlk = *ppMem;
    pSysMemBlock thisBlock, dataUnitBlock;
    tData_Unit *ptempMemBlk = NULL; 
#ifdef SECOND_MUTEX   
    MUTEX_TAKE(&dataUnitPool->mutex);

    MUTEX_TAKE(&pool->mutex);
#endif
    
    
#ifdef SYS_MEM_CNFG_PROTECTION
    u32* memProtectionFooter;
#endif


    SYS_ASSERT(dataUnitPool->isAllocPool==0);
    SYS_ASSERT(pool->isAllocPool==0);
    

    while(pMemBlk != NULL)
    {
        ptempMemBlk = pMemBlk->pNext;
        dataUnitBlock = (pSysMemBlock)(((u32)pMemBlk) - SYS_MEM_HEADER_LENGTH);
        thisBlock = (pSysMemBlock)(((u32)(pMemBlk->pDataSeg - pMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);

#ifdef SYS_MEM_CNFG_PROTECTION

        if(dataUnitBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
        {
            plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,dataUnitBlock->memHeader.memProtectionHeaderWord);
            return RET_INVALID;
        }

        memProtectionFooter = (u32*) ((u8*)dataUnitBlock + SYS_MEM_HEADER_LENGTH + dataUnitBlock->memHeader.link.top->blockSize);

        if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
        {
            plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,*memProtectionFooter);
            return RET_INVALID;
        }

        if(thisBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
        {
            /* exit critical region as we are about to assert */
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

#ifdef SYS_MEM_MONITOR_ENABLED
            {
                SysMemPool      *pSysMemPool = NULL;
                pSysMemPool = dataUnitBlock->memHeader.link.top;
                pSysMemPool->numAllocBlocks--;

                pSysMemPool = thisBlock->memHeader.link.top;
                pSysMemPool->numAllocBlocks--;
            }
#endif


#ifdef ENABLE_MEMMAN_ERROR_CHECKING
        /* check this looks like a memory block */
        if ((dataUnitPool < SysMemConfigInfo.MemConfig) ||
            (dataUnitPool >= SysMemConfigInfo.MemConfig + SysMemConfigInfo.numMemPools))
        {


            /* return failure here as pool is not valid */
            return RET_ERROR;
        }

        if ((pool < SysMemConfigInfo.MemConfig) ||
            (pool >= SysMemConfigInfo.MemConfig + SysMemConfigInfo.numMemPools))
        {


            /* return failure here as pool is not valid */
            return RET_ERROR;
        }
#endif
#ifdef DEBUG_ENABLED
        SYS_ASSERT(dataUnitBlock->memHeader.numAllocations != 0);
#endif

        /* free the block if no more users */
        if (--dataUnitBlock->memHeader.numAllocations == 0)
        {
            dataUnitBlock->memHeader.link.next = dataUnitPool->blockList;
            dataUnitPool->blockList = dataUnitBlock;
            dataUnitPool->totalBlocks++;
            dataUnitPool->blocksAllocs++;

#ifdef DEBUG_ENABLED
			dataUnitBlock->memHeader.size = 0;
			dataUnitBlock->memHeader.file = NULL;
			dataUnitBlock->memHeader.line = 0;
			dataUnitBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
            dataUnitBlock->memHeader.memProtectionHeaderWord = 0;
#endif
            SYS_ASSERT(dataUnitPool->totalBlocks <= MEM_POOL_PAGE_SIZE);
            if(dataUnitPool->totalBlocks == MEM_POOL_PAGE_SIZE)
            {
                SysFlushIntoMemoryPool(dataUnitPool);
            }
        }
#ifdef DEBUG_ENABLED
        SYS_ASSERT(thisBlock->memHeader.numAllocations != 0);
#endif

        /* free the block if no more users */
        if (--thisBlock->memHeader.numAllocations == 0)
        {
            thisBlock->memHeader.link.next = pool->blockList;
            pool->blockList = thisBlock;

            pool->totalBlocks++;
            pool->blocksAllocs++;

#ifdef DEBUG_ENABLED
			thisBlock->memHeader.size = 0;
			thisBlock->memHeader.file = NULL;
			thisBlock->memHeader.line = 0;
			thisBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
            thisBlock->memHeader.memProtectionHeaderWord = 0;
#endif
            SYS_ASSERT(pool->totalBlocks <= MEM_POOL_PAGE_SIZE);
            if(pool->totalBlocks == MEM_POOL_PAGE_SIZE)
            {
                SysFlushIntoMemoryPool(pool);
            }
        }
        
        pMemBlk = ptempMemBlk;
    }

    *ppMem = pMemBlk;
#ifdef SECOND_MUTEX 
    MUTEX_GIVE(&dataUnitPool->mutex);
    MUTEX_GIVE(&pool->mutex);
#endif
    return RET_SUCCESS;
}
/********************************************************************************************
* Function:     SysLocalDeallocateMemoryBlkAllList
*
* Parameters:  
*               ppMem   : pointer to memory block
*               size    : Desired block size
*               all     : TRUE or FALSE
*               file    : Caller file name to be logged (for debugging in debug mode only)
*               line    : Caller file line number to be logged (for debugging only)
*
*  Returns:     TRUE on success
*               FALSE on failure
*
* Description:  DeAllocate a memory block function 
*********************************************************************************************/
extern RET_STATUS_E SysLocalDeallocateMemoryBlkAllList(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem,u32 numOfHdrToDealloc)
{
    tData_Unit *pMemBlk = NULL;
    pSysMemBlock thisBlock,dataUnitBlock;
    tData_Unit *ptempMemBlk = NULL; 
#ifdef SECOND_MUTEX    
    MUTEX_TAKE(&dataUnitPool->mutex);

    MUTEX_TAKE(&pool->mutex);
#endif
    

#ifdef SYS_MEM_CNFG_PROTECTION
    u32* memProtectionFooter;
#endif


    SYS_ASSERT(dataUnitPool->isAllocPool==0);
    SYS_ASSERT(pool->isAllocPool==0);
    while(numOfHdrToDealloc)
    {
        pMemBlk = ppMem[numOfHdrToDealloc-1];
        while(pMemBlk != NULL)
        {
            ptempMemBlk = pMemBlk->pNext;
            dataUnitBlock = (pSysMemBlock)(((u32)pMemBlk) - SYS_MEM_HEADER_LENGTH);
            thisBlock = (pSysMemBlock)(((u32)(pMemBlk->pDataSeg - pMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);

#ifdef SYS_MEM_CNFG_PROTECTION

            if(dataUnitBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
            {
                plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,dataUnitBlock->memHeader.memProtectionHeaderWord);
                return RET_INVALID;
            }

            memProtectionFooter = (u32*) ((u8*)dataUnitBlock + SYS_MEM_HEADER_LENGTH + dataUnitBlock->memHeader.link.top->blockSize);

            if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
            {
                plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,*memProtectionFooter);
                return RET_INVALID;
            }

            if(thisBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
            {
                /* exit critical region as we are about to assert */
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
#ifdef SYS_MEM_MONITOR_ENABLED
            {
                SysMemPool      *pSysMemPool = NULL;
                pSysMemPool = dataUnitBlock->memHeader.link.top;
                pSysMemPool->numAllocBlocks--;

                pSysMemPool = thisBlock->memHeader.link.top;
                pSysMemPool->numAllocBlocks--;
            }
#endif


            /* free the block if no more users */
            if (--dataUnitBlock->memHeader.numAllocations == 0)
            {
                dataUnitBlock->memHeader.link.next = dataUnitPool->blockList;
                dataUnitPool->blockList = dataUnitBlock;
                dataUnitPool->totalBlocks++;
                dataUnitPool->blocksAllocs++;

#ifdef DEBUG_ENABLED
    			dataUnitBlock->memHeader.size = 0;
    			dataUnitBlock->memHeader.file = NULL;
    			dataUnitBlock->memHeader.line = 0;
    			dataUnitBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
                dataUnitBlock->memHeader.memProtectionHeaderWord = 0;
#endif
                SYS_ASSERT(dataUnitPool->totalBlocks <= MEM_POOL_PAGE_SIZE);
                if(dataUnitPool->totalBlocks == MEM_POOL_PAGE_SIZE)
                {
                    SysFlushIntoMemoryPool(dataUnitPool);
                }
            }

            /* free the block if no more users */
            if (--thisBlock->memHeader.numAllocations == 0)
            {
                thisBlock->memHeader.link.next = pool->blockList;
                pool->blockList = thisBlock;

                pool->totalBlocks++;
                pool->blocksAllocs++;

#ifdef DEBUG_ENABLED
    			thisBlock->memHeader.size = 0;
    			thisBlock->memHeader.file = NULL;
    			thisBlock->memHeader.line = 0;
    			thisBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
                thisBlock->memHeader.memProtectionHeaderWord = 0;
#endif
                SYS_ASSERT(pool->totalBlocks <= MEM_POOL_PAGE_SIZE);
                if(pool->totalBlocks == MEM_POOL_PAGE_SIZE)
                {
                    SysFlushIntoMemoryPool(pool);
                }
            }
            
            pMemBlk = ptempMemBlk;
        
        }
        numOfHdrToDealloc--;
    }

    *ppMem = pMemBlk;
#ifdef SECOND_MUTEX
    MUTEX_GIVE(&dataUnitPool->mutex);
    MUTEX_GIVE(&pool->mutex);
#endif
    
    return RET_SUCCESS;
}

extern RET_STATUS_E SysLocalDeallocateMemoryBlkPartial(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem, s32 size)
{
    tData_Unit *pMemBlk = *ppMem;
    pSysMemBlock thisBlock, dataUnitBlock;
    tData_Unit *ptempMemBlk = NULL; 
#ifdef SECOND_MUTEX 
    MUTEX_TAKE(&dataUnitPool->mutex);

    MUTEX_TAKE(&pool->mutex);
#endif
    

#ifdef SYS_MEM_CNFG_PROTECTION
    u32* memProtectionFooter;
#endif

    SYS_ASSERT(dataUnitPool->isAllocPool==0);
    SYS_ASSERT(pool->isAllocPool==0);

    while(size && pMemBlk->length <= size)
    {
        size -= pMemBlk->length;
        ptempMemBlk = pMemBlk->pNext;
        dataUnitBlock = (pSysMemBlock)(((u32)pMemBlk) - SYS_MEM_HEADER_LENGTH);
        thisBlock = (pSysMemBlock)(((u32)(pMemBlk->pDataSeg - pMemBlk->Start)) - SYS_MEM_HEADER_LENGTH);

#ifdef SYS_MEM_CNFG_PROTECTION

        if(dataUnitBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
        {
	        plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,dataUnitBlock->memHeader.memProtectionHeaderWord);
            return RET_INVALID;
        }

        memProtectionFooter = (u32*) ((u8*)dataUnitBlock + SYS_MEM_HEADER_LENGTH + dataUnitBlock->memHeader.link.top->blockSize);

        if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
        {
            plLog(ERR, "%s line:%d memProtectionHeaderWord:0x%x.\n", __func__,__LINE__,*memProtectionFooter);
            return RET_INVALID;
        }

        if(thisBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
        {
            /* exit critical region as we are about to assert */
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
#ifdef SYS_MEM_MONITOR_ENABLED
        {
            SysMemPool      *pSysMemPool = NULL;
            pSysMemPool = dataUnitBlock->memHeader.link.top;
            pSysMemPool->numAllocBlocks--;

            pSysMemPool = thisBlock->memHeader.link.top;
            pSysMemPool->numAllocBlocks--;
        }
#endif


        /* free the block if no more users */
        if (--dataUnitBlock->memHeader.numAllocations == 0)
        {
            dataUnitBlock->memHeader.link.next = dataUnitPool->blockList;
            dataUnitPool->blockList = dataUnitBlock;
            dataUnitPool->totalBlocks++;
            dataUnitPool->blocksAllocs++;

#ifdef DEBUG_ENABLED
			dataUnitBlock->memHeader.size = 0;
			dataUnitBlock->memHeader.file = NULL;
			dataUnitBlock->memHeader.line = 0;
			dataUnitBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
            dataUnitBlock->memHeader.memProtectionHeaderWord = 0;
#endif
            SYS_ASSERT(dataUnitPool->totalBlocks <= MEM_POOL_PAGE_SIZE);
            if(dataUnitPool->totalBlocks == MEM_POOL_PAGE_SIZE)
            {
                SysFlushIntoMemoryPool(dataUnitPool);
            }
        }

        /* free the block if no more users */
        if (--thisBlock->memHeader.numAllocations == 0)
        {
            thisBlock->memHeader.link.next = pool->blockList;
            pool->blockList = thisBlock;

            pool->totalBlocks++;
            pool->blocksAllocs++;

#ifdef DEBUG_ENABLED
			thisBlock->memHeader.size = 0;
			thisBlock->memHeader.file = NULL;
			thisBlock->memHeader.line = 0;
			thisBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
            thisBlock->memHeader.memProtectionHeaderWord = 0;
#endif
            SYS_ASSERT(pool->totalBlocks <= MEM_POOL_PAGE_SIZE);
            if(pool->totalBlocks == MEM_POOL_PAGE_SIZE)
            {
                SysFlushIntoMemoryPool(pool);
            }
        }
        pMemBlk = ptempMemBlk;
    }

    if(size)
    {
        pMemBlk->Start += (u16) (size);
        pMemBlk->length -= (u16) (size);
        pMemBlk->pDataSeg += (u16) (size);
        size = 0;
    }
    *ppMem = pMemBlk;
#ifdef SECOND_MUTEX
    MUTEX_GIVE(&dataUnitPool->mutex);
    MUTEX_GIVE(&pool->mutex);
#endif
    return RET_SUCCESS;
}

/********************************************************************************************
* Function:     SysLocalDeallocateMemoryBlkHeader
*
* Parameters:  
*               ppMem   : pointer to memory block
*               size    : Desired block size
*               all     : TRUE or FALSE
*               file    : Caller file name to be logged (for debugging in debug mode only)
*               line    : Caller file line number to be logged (for debugging only)
*
*  Returns:     TRUE on success
*               FALSE on failure
*
* Description:  DeAllocate memory block header function 
*********************************************************************************************/
extern RET_STATUS_E SysLocalDeallocateMemoryBlkHeader(tSysMemPoolSecondary *dataUnitPool,void** ppMem, BOOL all, s32 size)
{
    tData_Unit *pMemBlk = *ppMem;
    pSysMemBlock dataUnitBlock;
    tData_Unit *ptempMemBlk = NULL;

    //RET_STATUS_E status = RET_SUCCESS;
#ifdef SECOND_MUTEX
    MUTEX_TAKE(&dataUnitPool->mutex);
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
    u32* memProtectionFooter;
#endif
    

    SYS_ASSERT(dataUnitPool->isAllocPool==0);

    while(pMemBlk != NULL && size>0)    
    {
        size -= pMemBlk->length;        
        ptempMemBlk = pMemBlk->pNext;
        dataUnitBlock = (pSysMemBlock)(((u32)pMemBlk) - SYS_MEM_HEADER_LENGTH);
#ifdef SYS_MEM_CNFG_PROTECTION

        if(dataUnitBlock->memHeader.memProtectionHeaderWord != SYS_MEM_PROTECTION_WORD_PATTERN)
        {

            return RET_INVALID;
        }

        memProtectionFooter = (u32*) ((u8*)dataUnitBlock + SYS_MEM_HEADER_LENGTH + dataUnitBlock->memHeader.link.top->blockSize);

        if(*memProtectionFooter != SYS_MEM_PROTECTION_WORD_PATTERN)
        {
            return RET_INVALID;
        }

#endif /* SYS_MEM_CNFG_PROTECTION */

        /* free the block if no more users */
        if (--dataUnitBlock->memHeader.numAllocations == 0)
        {
            dataUnitBlock->memHeader.link.next = dataUnitPool->blockList;
            dataUnitPool->blockList = dataUnitBlock;
            dataUnitPool->totalBlocks++;
            dataUnitPool->blocksAllocs++;

#ifdef DEBUG_ENABLED
			dataUnitBlock->memHeader.size = 0;
			dataUnitBlock->memHeader.file = NULL;
			dataUnitBlock->memHeader.line = 0;
			dataUnitBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
            dataUnitBlock->memHeader.memProtectionHeaderWord = 0;
#endif
#ifdef SYS_MEM_MONITOR_ENABLED
            {
                SysMemPool      *pSysMemPool = NULL;
                pSysMemPool = dataUnitBlock->memHeader.link.top;
                pSysMemPool->numAllocBlocks--;
            }
#endif

            SYS_ASSERT(dataUnitPool->totalBlocks <= MEM_POOL_PAGE_SIZE);
            if(dataUnitPool->totalBlocks == MEM_POOL_PAGE_SIZE)
            {
                SysFlushIntoMemoryPool(dataUnitPool);
            }
        }

        pMemBlk = ptempMemBlk;
    }

    *ppMem = NULL;
#ifdef SECOND_MUTEX
    MUTEX_GIVE(&dataUnitPool->mutex);
#endif
    return RET_SUCCESS;
}

/********************************************************************************************
* Function:     SysLocalDeallocateMemory
*
* Parameters:  
*               ppMem   : pointer to memory
*               file    : Caller file name to be logged (for debugging in debug mode only)
*               line    : Caller file line number to be logged (for debugging only)
*
*  Returns:     TRUE on success
*               FALSE on failure
*
* Description:  DeAllocate memory function
*********************************************************************************************/
extern RET_STATUS_E SysLocalDeallocateMemory(tSysMemPoolSecondary *pool,void** ppMem)
{
    pSysMemBlock thisBlock;
#ifdef SECOND_MUTEX
    MUTEX_TAKE(&pool->mutex);
#endif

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


#ifdef DEBUG_ENABLED
    if(thisBlock->memHeader.numAllocations == 0xfffffff0)
    {
        plLog(INF,"num alloc is 0xfffffff0 when dealloc second\n");
    }
#endif

    SYS_ASSERT(pool->isAllocPool==0);

    /* free the block if no more users */
    if (--thisBlock->memHeader.numAllocations == 0)
    {
        thisBlock->memHeader.link.next = pool->blockList;
        pool->blockList = thisBlock;
        pool->totalBlocks++;
        pool->blocksAllocs++;

#ifdef DEBUG_ENABLED
        thisBlock->memHeader.size = 0;
        thisBlock->memHeader.file = NULL;
        thisBlock->memHeader.line = 0;
		thisBlock->memHeader.threadName[0] = '\0';
#endif

#ifdef SYS_MEM_CNFG_PROTECTION
        thisBlock->memHeader.memProtectionHeaderWord = 0;
#endif
#ifdef SYS_MEM_MONITOR_ENABLED
        {
            SysMemPool      *pSysMemPool = NULL;

            pSysMemPool = thisBlock->memHeader.link.top;
            pSysMemPool->numAllocBlocks--;
        }
#endif

        *ppMem = NULL;
        SYS_ASSERT(pool->totalBlocks <= MEM_POOL_PAGE_SIZE);
        if(pool->totalBlocks == MEM_POOL_PAGE_SIZE)
        {
            SysFlushIntoMemoryPool(pool);
        }
    }
#ifdef SECOND_MUTEX
    MUTEX_GIVE(&pool->mutex);
#endif
    return RET_SUCCESS;
}


