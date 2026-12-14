/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef __SYSMEM_H__
#define __SYSMEM_H__

#include   <stdio.h>
#include   "os_porting.h"
#include   "pl_log.h"
#ifndef WIN32
#include "global_types.h"
#endif
#define DATA_UNIT_BLOCK_LENGTH	        (12)
#define DATA_TRAFFIC_BLOCK_LENGTH       (512)	//512 64
#define DATA_TRAFFIC_BLOCK_LENGTH_BITS	(9)		//9 6


#define SYS_ASSERT(x) if(!(x)) {plLog(ERR,"Assert \"%s\" failed @ %s:%d", #x, __FILE__, __LINE__);}

#define SYS_MEM_PROTECTION_WORD_PATTERN (0xFEC8137F)

//#define SYS_MEM_CNFG_PROTECTION
//#define DEBUG_ENABLED
//#define SYS_MEM_MONITOR_ENABLED

#define MUTEX_DEFINE(_mutex) OSAL_MUTEX _mutex;

#define SYS_Mutex OSAL_MUTEX

#define MUTEX_CREATE(mutex)         \
{                                   \
    int rslt = 0;                   \
    rslt = osalMutexCreate(mutex,"fix");    \
    SYS_ASSERT(rslt == 0);          \
}

#define MUTEX_TAKE(_mutex)          \
{                                   \
    int rslt = 0;                   \
    rslt = osalMutexPend(_mutex);    \
    SYS_ASSERT(rslt == 0);          \
}

#define MUTEX_GIVE(_mutex)          \
{                                   \
    int rslt = 0;                   \
    rslt = osalMutexPose(_mutex);    \
    SYS_ASSERT(rslt == 0);          \
}


#define MUTEX_DELETE(_mutex)        \
{                                   \
    int rslt = 0;                   \
    rslt = osalMutexDelete(_mutex);    \
    SYS_ASSERT(rslt == 0);          \
}




#define NO_OF_DATA_PLANE_POOLS 4
#define MEM_POOL_PAGE_SIZE 512
#define MAX_DEALLOC_BUFFER_LIST 64


#define MAX_THREAD_NAME 32

#define EXPECTED_ULDATA_MEM_L2L 100


#define MAX_HI_ALLO  1024

typedef enum
{
	FIRST_MEM_POOL = 1,
	MEM_POOL_HI_PRIORITY_GEN = FIRST_MEM_POOL,
	MEM_POOL_LO_PRIORITY_GEN,
	MEM_POOL_MAC_TX_GEN,
	MEM_POOL_MAC_RX_GEN,
	MEM_POOL_LOGGING,
	MEM_POOL_SECOND_START,
	MEM_POOL_DL_DATA_UNIT = MEM_POOL_SECOND_START,
	MEM_POOL_UL_DATA_UNIT,
	MEM_POOL_DL_DATA,
	MEM_POOL_UL_DATA,
	MEM_POOL_SECOND_END,
	MEM_POOL_ANY,
	LAST_MEM_POOL = MEM_POOL_ANY
} MEM_POOL_TYPES_E;

typedef enum
{
	RET_SUCCESS =    0,  /* success */
	RET_ERROR   =   -1,  /* general error code */
	RET_TIMEOUT = -100,  /* requested operation timed-out */
	RET_NO_MEM,          /* memory could not be allocated */
	RET_INVALID,         /* invalid parameters */
	RET_SOCK_ERROR,       /* general error code for sockets */
	RET_NULL_PTR,
	RET_NOT_NULL_PTR
	
} RET_STATUS_E;

#define IS_VALID_MEM_POOL(poolType) ( (poolType >= FIRST_MEM_POOL)&&((poolType <= LAST_MEM_POOL)) )

typedef struct tSysMemBlock *pSysMemBlock;

typedef struct tSysMemPoolLink
{
   u32             *startOfPhysicalMemory;
   pSysMemBlock  freeList;
   u32 tag;

} SysMemPoolLink;

typedef struct tSysMemPool
{
	MEM_POOL_TYPES_E poolType;
	u32 blockSize;
	SysMemPoolLink mem;
	u32 totalPoolSize;
	u32 totalBlocks;
	pSysMemBlock pFirstBlock;
	u32 numAllocBlocks;
	struct tSysMemPool *pPoolPageNext;
#ifdef SYS_MEM_MONITOR_ENABLED
	u32 maxNumAllocBlocks;
	u32 maxAllocSize;
#endif
} SysMemPool;


typedef struct tSysMemDataPoolList
{
	pSysMemBlock  freeList;
	struct tSysMemDataPoolList *pPoolPageNext;
} SysMemDataPoolList;


extern SysMemDataPoolList *pListCurrentDataPage[NO_OF_DATA_PLANE_POOLS];
extern SysMemDataPoolList *pListEmptyDataPage[NO_OF_DATA_PLANE_POOLS];


typedef struct tSysBlockLink
{
   pSysMemBlock next;
   SysMemPool      * top;
} SysBlockLink;

#if defined(_WIN32) || defined(_MRI)
 #define ALIGNMENT_ATTRIB(x)
#else
 #define ALIGNMENT_ATTRIB(x) __attribute__((aligned(x)))
#endif

typedef struct tSysMemHeader
{
#ifdef SYS_MEM_CNFG_PROTECTION
	u32             memProtectionHeaderWord;
#endif

#if 0
	SysBlockLink    ALIGNMENT_ATTRIB(8) link;
	u32             ALIGNMENT_ATTRIB(8) numAllocations;
#else
    SysBlockLink    link;
    u32             numAllocations;
#endif
	u8*             pFirstBlock;

#ifdef DEBUG_ENABLED
        char            threadName[MAX_THREAD_NAME];
        u32             size;
        char*           file;
        u32             line;
        u32             timestamp;
#endif
}
SysMemHeader;

typedef struct tSysMemBlock
{
	SysMemHeader    memHeader;
} SysMemBlock;

typedef struct tSysMemInfo
{
   s32                     numMemPools;
   SysMemPool *            MemConfig;
} tSysMemInfo;

typedef struct tData_Unit
{
    u16 Start;
    u16 length;
    u8 *pDataSeg;
    struct tData_Unit *pNext;

}tData_Unit;


#define SYS_MEM_ALIGNMENT     4
#define SYS_MEM_HEADER_LENGTH (sizeof(SysMemHeader))

#ifdef SYS_MEM_CNFG_PROTECTION
 #define SYS_MEM_PROTECTION_WORD_LEN 4
#else
 #define SYS_MEM_PROTECTION_WORD_LEN 0
#endif

/* macro to calculate the size of a mem pool including mem header */
#define SYS_CALC_POOL_SIZE(BLOCK_SIZE,NUM_BLOCKS) \
  ((BLOCK_SIZE + SYS_MEM_HEADER_LENGTH + SYS_MEM_PROTECTION_WORD_LEN) * (NUM_BLOCKS))

#define SYS_CALC_BLOCK_SIZE(blockSize) (blockSize + SYS_MEM_HEADER_LENGTH + SYS_MEM_PROTECTION_WORD_LEN)

extern int System_memInit();


extern void SysMemConfig(SysMemPool *memCfg, u32 numberOfPools);
extern void SysCreatePoolPageList(MEM_POOL_TYPES_E poolType,u32 totalListBlocks);

extern tSysMemInfo SysMemConfigInfo;

void SysMemDisplayAllocations(void);

extern u32 SysDLDataBufUtilisation(void);
extern u32 SysULDataBufUtilisation(void);


extern u32 SysULGetNumFreeBlocks(void);
extern u32 SysULGetTotalMemPages(void);
extern void CountPoolMemAllocations(void);
void CheckMemOverflow(void);
extern void CountMemAllocations(void);


//@temp
#define SysDataBufUtilisation SysDLDataBufUtilisation

#define NWSimUlDataBufUtilisation SysULDataBufUtilisation



extern void SysMemLogHeapUsage(char *cmdBuffer);

#ifdef DEBUG_ENABLED
extern void* SysAllocateMemory(u32 size, MEM_POOL_TYPES_E poolType, char* file, u32 line);
extern tData_Unit * MemAllocAndCpyIntoBlks(s32 size, u8 *pData, BOOL IsUl, char* file, u32 line);

#else
extern void* SysAllocateMemory(u32 size, MEM_POOL_TYPES_E poolType);
extern tData_Unit * MemAllocAndCpyIntoBlks(s32 size, u8 *pData, BOOL IsUl);

#endif


extern RET_STATUS_E SysMemoryNoLockAddAlloc(void* pMem);
extern void* SysAllocateMemoryWithoutMutex(u32 size, MEM_POOL_TYPES_E poolType);


extern RET_STATUS_E SysMemoryAddAlloc(void* pMem);
extern RET_STATUS_E SysDeallocateMemory(void** ppMem);
extern RET_STATUS_E SysDeallocateMemoryBlkAllList(void** ppMem,u32 Size);
extern RET_STATUS_E SysMemoryAddAllocBlkSeg(void* pMem, s32 size);
extern RET_STATUS_E SysMemoryNoLockAddAllocBlkSeg(void* pMem, s32 size);
extern RET_STATUS_E SysMemoryAddAllocBlk(void* pMem);
extern RET_STATUS_E SysMemoryNoLockAddAllocBlk(void* pMem);
extern RET_STATUS_E SysMemoryAddAllocBlkSeg(void* pMem, s32 size);
extern RET_STATUS_E SysMemoryAddAllocBlkData(void* pMem, s16 size);

#if 1
int get_CurrentStackUsage(char *name);
char* get_CurrentTaskName();
void* osal_MemAllocAligned(u32 size, u32 alignment, MEM_POOL_TYPES_E poolType);
#endif

#ifdef DEBUG_ENABLED

#define SYS_DL_DATA_MEM_ALLOC(pMem)                                                              \
pMem = SysAllocateMemory(DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_DL_DATA, __FILE__, __LINE__);  \
if (NULL == pMem) SysMemDisplayAllocations();                                                    \
SYS_ASSERT(pMem != NULL);                                                                        \

#define SYS_UL_DATA_MEM_ALLOC(pMem)                                                              \
pMem = SysAllocateMemory(DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_UL_DATA, __FILE__, __LINE__);  \
if (NULL == pMem) SysMemDisplayAllocations();                                                    \
SYS_ASSERT(pMem != NULL);                                                                        \

#define SYS_HIP_GEN_MEM_ALLOC(pMem, size)                                               \
pMem = SysAllocateMemory(size, MEM_POOL_HI_PRIORITY_GEN, __FILE__, __LINE__);      \
if(NULL == pMem)                                                                        \
{                                                                                       \
	pMem = SysAllocateMemory(size, MEM_POOL_LO_PRIORITY_GEN, __FILE__, __LINE__);  \
	if (NULL == pMem) SysMemDisplayAllocations();                                       \
	SYS_ASSERT(pMem != NULL);                                                           \
}                                                                                       

#define SYS_LOP_GEN_MEM_ALLOC(pMem, size)                                           \
pMem = SysAllocateMemory(size, MEM_POOL_LO_PRIORITY_GEN, __FILE__, __LINE__);

#define SYS_LOG_MEM_ALLOC(pMem, size)                                       \
pMem = SysAllocateMemory(size, MEM_POOL_LOGGING, __FILE__, __LINE__);

#define SYS_DL_MEM_ALLOC_AND_CPY_INTO_BLKS(Size, pData) MemAllocAndCpyIntoBlks(Size, pData, FALSE, __FILE__, __LINE__);
#define SYS_UL_MEM_ALLOC_AND_CPY_INTO_BLKS(Size, pData) MemAllocAndCpyIntoBlks(Size, pData, TRUE, __FILE__, __LINE__);

#else

#define SYS_DL_DATA_MEM_ALLOC(pMem)                                       \
	pMem = SysAllocateMemory(DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_DL_DATA);  \
	SYS_ASSERT(pMem != NULL);                                                 \

#define SYS_UL_DATA_MEM_ALLOC(pMem)                                       \
	pMem = SysAllocateMemory(DATA_TRAFFIC_BLOCK_LENGTH, MEM_POOL_UL_DATA);  \
	SYS_ASSERT(pMem != NULL);                                                 \

#define SYS_HIP_GEN_MEM_ALLOC(pMem, size)                           \
	pMem = SysAllocateMemory(size, MEM_POOL_HI_PRIORITY_GEN);      \
	if(NULL == pMem)                                                    \
	{                                                                   \
	    pMem = SysAllocateMemory(size, MEM_POOL_LO_PRIORITY_GEN);  \
        SYS_ASSERT(pMem != NULL);                                                           \
    }                                                                                       \
	

#define SYS_LOP_GEN_MEM_ALLOC(pMem, size)                       \
	pMem = SysAllocateMemory(size, MEM_POOL_LO_PRIORITY_GEN);  \
	SYS_ASSERT(pMem != NULL); 

#define SYS_LOG_MEM_ALLOC(pMem, size)                                       \
    pMem = SysAllocateMemory(size, MEM_POOL_LOGGING);               \
    SYS_ASSERT(pMem != NULL); 


#define SYS_DL_MEM_ALLOC_AND_CPY_INTO_BLKS(Size, pData) MemAllocAndCpyIntoBlks(Size, pData, FALSE);
#define SYS_UL_MEM_ALLOC_AND_CPY_INTO_BLKS(Size, pData) MemAllocAndCpyIntoBlks(Size, pData, TRUE);

#endif

#define SYS_MAC_TX_GEN_MEM_ALLOC(pMem, size)				\
	pMem = SysAllocateMemoryWithoutMutex(size, MEM_POOL_MAC_TX_GEN);	\
	if(NULL == pMem)												\
	{																\
	    SYS_HIP_GEN_MEM_ALLOC(pMem, size)							\
	}

#define SYS_MAC_RX_GEN_MEM_ALLOC(pMem, size)				\
	pMem = SysAllocateMemoryWithoutMutex(size, MEM_POOL_MAC_RX_GEN);	\
	if(NULL == pMem)												\
	{																\
	    SYS_HIP_GEN_MEM_ALLOC(pMem, size)							\
	}


#define SYS_MEM_LOCK_FREE_INC_REF_BLK_SHORT(pMem, size)\
	{\
    	int ttemp=SysMemoryNoLockAddAllocBlkSeg((void *)pMem, size);\
    	SYS_ASSERT(ttemp == RET_SUCCESS);\
	}

#define SYS_MEM_LOCK_FREE_INC_REF(pMem)                                                  \
	{\
    	int ttemp=SysMemoryNoLockAddAlloc((void *)pMem);\
    	SYS_ASSERT(ttemp == RET_SUCCESS);\
	}
#define SYS_MEM_DEALLOC_PDU_SDU_BULK(pMem,size)                                                              \
  {\
    int ttemp=SysDeallocateMemoryBlkAllList((void **)&(pMem),size);\
    SYS_ASSERT(ttemp == RET_SUCCESS);\
  }


#define SYS_MEM_DEALLOC(pMem)                                           \
	{\
	    int ttemp=SysDeallocateMemory((void **)&(pMem));\
	    SYS_ASSERT(ttemp == RET_SUCCESS);  \
	}

#define SYS_MEM_ALLOC_INC_REF(pMem)                               \
	{\
		int ttemp = SysMemoryAddAlloc((void *)(pMem));\
		SYS_ASSERT( ttemp == RET_SUCCESS);\
	}

#define SYS_MEM_ALLOC_INC_REF_BLK(pMem)\
	{\
	    int ttemp=SysMemoryAddAllocBlk((void *)pMem);\
	    SYS_ASSERT(ttemp == RET_SUCCESS);\
	}

#define SYS_MEM_LOCK_FREE_INC_REF_BLK(pMem)\
	{\
	    int ttemp=SysMemoryNoLockAddAllocBlk((void *)pMem);\
	    SYS_ASSERT(ttemp == RET_SUCCESS);\
	}

#define SYS_MEM_ALLOC_INC_REF_BLK_SHORT(pMem, size)\
	{\
	    int ttemp=SysMemoryAddAllocBlkSeg((void *)pMem, size);\
	    SYS_ASSERT(ttemp == RET_SUCCESS);\
	}

#define SYS_MEM_ALLOC_INC_REF_BLK_DATA(pMem, size)\
	{\
	    int ttemp=SysMemoryAddAllocBlkData((void *)pMem, size);\
	    SYS_ASSERT(ttemp == RET_SUCCESS);\
	}



#endif /* __SYSMEM_H__ */
