/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef __SYSMEM_SECOND_H__
#define __SYSMEM_SECOND_H__


#include "sysmem.h"


//#define SECOND_MUTEX
//#define PAGE_DEBUG_ENABLED




typedef struct tSysMemPoolSecondary
{
    MEM_POOL_TYPES_E poolType;
    pSysMemBlock blockList;
    u32 totalBlocks;
#ifdef PAGE_DEBUG_ENABLED
    u32 allocs;
    u32 Deallocs;
#endif
    u32 blocksAllocs;
    u32 isAllocPool;
#ifdef SECOND_MUTEX
    SYS_Mutex mutex;
#endif
} tSysMemPoolSecondary;


/*Mutex for Shared Local Pools*/
extern SYS_Mutex gastSecondPoolMutex[];

extern tSysMemPoolSecondary *pUlData;
extern tSysMemPoolSecondary *pUlDataUnit;

extern void SysLocalMemInit();


extern tSysMemPoolSecondary *pUlDataUnit;
extern tSysMemPoolSecondary *pUlData;
extern tSysMemPoolSecondary *pUlDataDealloc;
extern tSysMemPoolSecondary *pUlDataUnitDealloc;
extern tSysMemPoolSecondary *pDLData;
extern tSysMemPoolSecondary *pDLDataUnit;
extern tSysMemPoolSecondary *pDLDataDealloc;
extern tSysMemPoolSecondary *pDLDataUnitDealloc;



//@temp

/*Its not a local memory manager function its the main memory manager functions used by Local Memory Manager*/
extern RET_STATUS_E SysAllocateMemoryPool(tSysMemPoolSecondary *pLocalPool ,u32 numBlocks, MEM_POOL_TYPES_E poolType);
extern RET_STATUS_E SysAddBlocksfromMemoryPool(tSysMemPoolSecondary *pPool);
extern void SysFlushIntoMemoryPool(tSysMemPoolSecondary *pPool);


/*LOCAL*/
extern tSysMemPoolSecondary* SysLocalMemoryPoolCreate(MEM_POOL_TYPES_E poolType,u32 numOfBlocks);

#ifdef DEBUG_ENABLED
extern void* SysLocalAllocateMemory(tSysMemPoolSecondary *pPool,u32 size, MEM_POOL_TYPES_E poolType, char* file, u32 line);
extern tData_Unit* SysLocalAllocateMemoryBlk(tSysMemPoolSecondary *pPool,tSysMemPoolSecondary *pPoolDataUnit,u32 size, char* file, u32 line);
extern tData_Unit* MemLocalAllocAndCpyIntoBlks(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,u32 Size, u8 *pData, BOOL IsUL, char* file, u32 line);

#else
extern void* SysLocalAllocateMemory(tSysMemPoolSecondary *pPool,u32 size, MEM_POOL_TYPES_E poolType);
extern tData_Unit* SysLocalAllocateMemoryBlk(tSysMemPoolSecondary *pPool,tSysMemPoolSecondary *pPoolDataUnit,u32 size);
extern tData_Unit* MemLocalAllocAndCpyIntoBlks(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,u32 Size, u8 *pData, BOOL IsUL);

#endif

extern RET_STATUS_E SysLocalDeallocateMemory(tSysMemPoolSecondary *pool,void** ppMem);
extern RET_STATUS_E SysLocalDeallocateMemoryBlkAllList(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem,u32 numOfHdrToDealloc);
extern tData_Unit* SysLocalAllocateMemoryBlkLocked(tSysMemPoolSecondary *dataPool,tSysMemPoolSecondary *dataUnitPool,u32 size);
extern RET_STATUS_E SysLocalDeallocateMemoryBlkAll(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem);
extern RET_STATUS_E SysLocalDeallocateMemoryBlkPartial(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem, s32 size);
extern RET_STATUS_E SysLocalDeallocateMemoryBlkList(tSysMemPoolSecondary *pool,tSysMemPoolSecondary *dataUnitPool,void** ppMem, u32 ListSize);
extern RET_STATUS_E SysLocalDeallocateMemoryBlkHeader(tSysMemPoolSecondary *dataUnitPool,void** ppMem, BOOL all, s32 size);





#define SYS_LOCAL_MEMORY_POOL_CREATE(pMemPool,poolType,noOfBlocks)                              \
    pMemPool = SysLocalMemoryPoolCreate(poolType,noOfBlocks);               \
    SYS_ASSERT(pMemPool != NULL);

#ifdef DEBUG_ENABLED


#define SYS_LOCAL_DL_DATA_MEM_ALLOC(pool,pMem)                                                              \
pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_DL_DATA, __FILE__, __LINE__);  \
SYS_ASSERT(pMem != NULL);                                                                    

#define SYS_LOCAL_DL_DATA_MEM_ALLOC_LOCK(pool,pMem)                                                              \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_DL_DATA, __FILE__, __LINE__);  \
    SYS_ASSERT(pMem != NULL);     \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

#define SYS_LOCAL_UL_DATA_MEM_ALLOC_LOCK(pool,pMem)                                                              \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_UL_DATA, __FILE__, __LINE__);  \
    SYS_ASSERT(pMem != NULL);     \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

#define SYS_LOCAL_UL_DATA_MEM_ALLOC(pool,pMem)                                                              \
pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_UL_DATA, __FILE__, __LINE__);  \
SYS_ASSERT(pMem != NULL);                                                                      \

#define SYS_LOCAL_UL_DATA_UNIT_MEM_ALLOC(pool,pMem)                                                       \
pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_UL_DATA_UNIT, __FILE__, __LINE__);  \
SYS_ASSERT(pMem != NULL);

#define SYS_LOCAL_UL_DATA_UNIT_MEM_ALLOC_LOCK(pool,pMem)                                   \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_UL_DATA_UNIT, __FILE__, __LINE__);  \
    SYS_ASSERT(pMem != NULL);                                                   \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

#define SYS_LOCAL_DL_DATA_UNIT_MEM_ALLOC(pool,pMem)                                                       \
pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_DL_DATA_UNIT, __FILE__, __LINE__);  \
SYS_ASSERT(pMem != NULL);

#define SYS_LOCAL_DL_DATA_UNIT_MEM_ALLOC_LOCK(pool,pMem)                                   \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_DL_DATA_UNIT, __FILE__, __LINE__);  \
    SYS_ASSERT(pMem != NULL);                               \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

    
#define SYS_LOCAL_MEM_ALLOC_BLK(pool,dataUnitPool,size)  \
    SysLocalAllocateMemoryBlk(pool,dataUnitPool,size, __FILE__, __LINE__);
    
    


#define SYS_LOCAL_UL_MEM_ALLOC_AND_CPY_INTO_BLKS(pool,dataUnitPool,Size, pData) MemLocalAllocAndCpyIntoBlks(pool,dataUnitPool,Size, pData, TRUE, __FILE__, __LINE__);
#define SYS_LOCAL_DL_MEM_ALLOC_AND_CPY_INTO_BLKS(pool,dataUnitPool,Size, pData) MemLocalAllocAndCpyIntoBlks(pool,dataUnitPool,Size, pData, FALSE, __FILE__, __LINE__); 



#else
#define SYS_LOCAL_DL_DATA_MEM_ALLOC(pool,pMem)                                                              \
pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_DL_DATA);  \
SYS_ASSERT(pMem != NULL);                                                                    

#define SYS_LOCAL_DL_DATA_MEM_ALLOC_LOCK(pool,pMem)                                                              \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_DL_DATA);  \
    SYS_ASSERT(pMem != NULL);     \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

#define SYS_LOCAL_UL_DATA_MEM_ALLOC_LOCK(pool,pMem)                                                              \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_UL_DATA);  \
    SYS_ASSERT(pMem != NULL);     \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

#define SYS_LOCAL_UL_DATA_MEM_ALLOC(pool,pMem)                                                              \
pMem = SysLocalAllocateMemory(pool,DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_UL_DATA);  \
SYS_ASSERT(pMem != NULL);                                                                      \


#define SYS_LOCAL_UL_DATA_UNIT_MEM_ALLOC(pool,pMem)                                                       \
pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_UL_DATA_UNIT);  \
SYS_ASSERT(pMem != NULL);

#define SYS_LOCAL_UL_DATA_UNIT_MEM_ALLOC_LOCK(pool,pMem)                                   \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_UL_DATA_UNIT);  \
    SYS_ASSERT(pMem != NULL);                                                   \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

#define SYS_LOCAL_DL_DATA_UNIT_MEM_ALLOC(pool,pMem)                                                       \
pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_DL_DATA_UNIT);  \
SYS_ASSERT(pMem != NULL);

#define SYS_LOCAL_DL_DATA_UNIT_MEM_ALLOC_LOCK(pool,pMem)                                   \
    MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
    pMem = SysLocalAllocateMemory(pool,sizeof(tData_Unit), MEM_POOL_DL_DATA_UNIT);  \
    SYS_ASSERT(pMem != NULL);                               \
    MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);

#define SYS_LOCAL_MEM_ALLOC_BLK(pool,dataUnitPool,size)  \
    SysLocalAllocateMemoryBlk(pool,dataUnitPool,size);
    

#define SYS_LOCAL_UL_MEM_ALLOC_AND_CPY_INTO_BLKS(pool,dataUnitPool,Size, pData) MemLocalAllocAndCpyIntoBlks(pool,dataUnitPool,Size, pData, TRUE);
#define SYS_LOCAL_DL_MEM_ALLOC_AND_CPY_INTO_BLKS(pool,dataUnitPool,Size, pData) MemLocalAllocAndCpyIntoBlks(pool,dataUnitPool,Size, pData, FALSE); 
#endif
#define SYS_LOCAL_MEM_ALLOC_BLK_LOCK(pool,dataUnitPool,size)  \
        SysLocalAllocateMemoryBlkLocked(pool,dataUnitPool,size);

#define SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(size)  \
        SysLocalAllocateMemoryBlkLocked(pUlData,pUlDataUnit,size);    

#define SYS_LOCAL_MEM_ALLOC_DL_BLK_LOCK(size,pMem)  \
    {\
        pMem = SysLocalAllocateMemoryBlkLocked(pDLData,pDLDataUnit,size);\
        SYS_ASSERT(pMem  != NULL);\
    }
                

#define SYS_LOCAL_MEM_DEALLOC_BLK_ALL(pool,dataUnitPool,pMem,numOfHdrToDealloc) \
    {\
        int ttemp=SysLocalDeallocateMemoryBlkAllList(pool,dataUnitPool,(void **)&(pMem),numOfHdrToDealloc);\
        SYS_ASSERT(ttemp == RET_SUCCESS);\
    }


#define SYS_LOCAL_MEM_DEALLOC(pool,pMem)                                                              \
    {\
        int ttemp=SysLocalDeallocateMemory(pool,(void **)&(pMem));\
        SYS_ASSERT(ttemp == RET_SUCCESS);\
    }

#define SYS_LOCAL_MEM_DEALLOC_LOCK(pool,pMem)                                                              \
    {\
        int ttemp=0;\
        MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
        ttemp=SysLocalDeallocateMemory(pool,(void **)&(pMem));\
        SYS_ASSERT(ttemp == RET_SUCCESS);   \
        MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);\
    }


#define SYS_LOCAL_MEM_DEALLOC_BLK(pool,dataUnitPool,pMem) \
    {\
        int ttemp=SysLocalDeallocateMemoryBlkAll(pool,dataUnitPool,(void **)&(pMem));\
        SYS_ASSERT(ttemp == RET_SUCCESS);\
    }
#if 0
#define SYS_LOCAL_MEM_DEALLOC_BLK_LOCK(pool,dataUnitPool,pMem)              \
    {\
        int ttemp=0;\
        MUTEX_TAKE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);                       \
        ttemp=SysLocalDeallocateMemoryBlkAll(pool,dataUnitPool,(void **)&(pMem));\
        SYS_ASSERT(ttemp == RET_SUCCESS);   \
        MUTEX_GIVE(&gastSecondPoolMutex[pool->poolType - MEM_POOL_SECOND_START]);\
    }
#else
#define SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pMem)             \
    {\
        int ttemp=0;                        \
        ttemp=SysLocalDeallocateMemoryBlkAll(pDLDataDealloc,pDLDataUnitDealloc,(void **)&(pMem));\
        SYS_ASSERT(ttemp == RET_SUCCESS);   \
    }

#endif

#define SYS_LOCAL_MEM_DEALLOC_UL_BLK_LOCK(pMem)             \
    {\
        int ttemp=0;\
        MUTEX_TAKE(&gastSecondPoolMutex[pUlDataDealloc->poolType - MEM_POOL_SECOND_START]);                     \
        ttemp=SysLocalDeallocateMemoryBlkAll(pUlDataDealloc,pUlDataUnitDealloc,(void **)&(pMem));\
        SYS_ASSERT(ttemp == RET_SUCCESS);   \
        MUTEX_GIVE(&gastSecondPoolMutex[pUlDataDealloc->poolType - MEM_POOL_SECOND_START]);\
    }
#define SYS_LOCAL_MEM_DEALLOC_BLK_LIST(pool,dataUnitPool,ppMem, ListSize) \
    {\
        int ttemp=SysLocalDeallocateMemoryBlkList(pool,dataUnitPool,(void **)&(ppMem),ListSize);\
        SYS_ASSERT(ttemp == RET_SUCCESS);\
    }

#define SYS_LOCAL_MEM_DEALLOC_BLK_SHORT(pool,dataUnitPool,pMem, size)\
    {\
        int ttemp=SysLocalDeallocateMemoryBlkPartial(pool,dataUnitPool,(void **)&(pMem),size);\
        SYS_ASSERT(ttemp == RET_SUCCESS);\
    }


#define SYS_LOCAL_MEM_DEALLOC_BLK_HEADER(pool,pMem, size)\
    {\
        int ttemp=SysLocalDeallocateMemoryBlkHeader(pool,(void **)&(pMem), FALSE, size);\
        SYS_ASSERT(ttemp == RET_SUCCESS);\
    }


#endif /* __SYSMEM_SECOND_H__ */
