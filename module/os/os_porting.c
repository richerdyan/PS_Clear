/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/*
 * INCLUDE FILES
 ****************************************************************************************
 */

#include   <stdio.h>
#include   <string.h>
#include   <stdbool.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "psinterface.h"
#include    "l1_interface.h"
#include   "pl_log.h"
#include   "simu_common.h"
#include   "l1drv.h"               
#include    "Global_SOC.h"
#include    "Global_Reg_Stru.h"
#include    "l1c_sysctrl.h"
#include    "trace.h"
#include    "l1c_phyctrl.h"

#ifndef WIN32
#include    "hal_misc.h"
#include    "app_net_control.h"
#endif

#ifndef WIN32
#if !defined(ZYNQ7S)
#include    "tx_zynqmp.h"
#endif
#include   "osal.h"   
#include   "xuartps.h"
#include "osal_api.h"
#endif

#undef   THIS_MODULE
#define THIS_MODULE           MODULE_DBG

u8 g_subframe;

u32 logfailM384 = 0;
u32 logfail384 = 0;
u32 logfail256 = 0;
u32 logfail128 = 0;
u32 logfail64  = 0;
u32 logsucc384  = 0;
u32 logsucc256  = 0;
u32 logsucc128  = 0;
u32 logsucc64   = 0;
u32 logfail     = 0;

#ifdef MULTI_SIZE_BLOCK
extern mem_block_t     g_sduPool[MAX_SDU_POOL_NUM];
extern mem_block_t     g_logPool[MAX_LOG_POOL_NUM];
extern mem_block_t     g_msgPool[MAX_MSG_POOL_NUM];
extern mem_block_t     g_dmacNwDataPool[MAX_LOG_POOL_NUM];                   
#else
extern mem_block_t     g_logPool;
extern mem_block_t     g_sduPool;
extern mem_block_t     g_msgPool;
extern mem_block_t     g_dmacNwDataPool;
#endif

extern mem_block_t     g_rxRlcSduPool;

mem_stats_node_t       g_memStatsHashTable[MAX_MEM_STATS_HASH_NUM];

#define MEMORY_ALIGNMENT_SIZE (64)  //r5 cache_line:32 bytes, PL fpga DMA need 64bytes aligned



//#define SET_BIT(X,Y)         ((*((volatile unsigned int   *) (X)))|=(0x00000001<<(Y)))

void mem_block_init()
{
    int i = 0;

    memset(&g_memStatsHashTable, 0, sizeof(g_memStatsHashTable));
    
    for(i = 0; i < MAX_MEM_STATS_HASH_NUM; i++)
    {
        INIT_LIST_HEAD(&g_memStatsHashTable[i].listNode);
    }

    g_rxRlcSduPool.blockAlloclen = BLOCK_ALLOC_LEN(g_rxRlcSduPool.blocklen);
    g_rxRlcSduPool.blockThreshNum = (g_rxRlcSduPool.maxBlockNum * 9) / 10;    

    INIT_LIST_HEAD(&g_rxRlcSduPool.memStatsList);

#ifdef MULTI_SIZE_BLOCK

    for(i = 0; i < MAX_SDU_POOL_NUM; i++)
    {
        g_sduPool[i].blockAlloclen = BLOCK_ALLOC_LEN(g_sduPool[i].blocklen);
        g_sduPool[i].blockThreshNum = (g_sduPool[i].maxBlockNum * 9) / 10;    
        INIT_LIST_HEAD(&g_sduPool[i].memStatsList);
    }

    for(i = 0; i < MAX_LOG_POOL_NUM; i++)
    {
        g_logPool[i].blockAlloclen = BLOCK_ALLOC_LEN(g_logPool[i].blocklen);
        g_logPool[i].blockThreshNum = (g_logPool[i].maxBlockNum * 9) / 10;

        INIT_LIST_HEAD(&g_logPool[i].memStatsList);
    }

    for(i = 0; i < MAX_MSG_POOL_NUM; i++)
    {
        g_msgPool[i].blockAlloclen = BLOCK_ALLOC_LEN(g_msgPool[i].blocklen);
        g_msgPool[i].blockThreshNum = (g_msgPool[i].maxBlockNum * 9) / 10;
    
        INIT_LIST_HEAD(&g_msgPool[i].memStatsList);
    }

    for(i = 0; i < MAX_DMAC_NW_DATA_POOL_NUM; i++)
    {
        g_dmacNwDataPool[i].blockAlloclen = BLOCK_ALLOC_LEN(g_dmacNwDataPool[i].blocklen);
        g_dmacNwDataPool[i].blockThreshNum = (g_dmacNwDataPool[i].maxBlockNum * 9) / 10;
        
        INIT_LIST_HEAD(&g_dmacNwDataPool[i].memStatsList);
    }

#else
    g_sduPool.blockAlloclen = BLOCK_ALLOC_LEN(g_sduPool.blocklen);
    g_sduPool.blockThreshNum = (g_sduPool.maxBlockNum * 9) / 10;    
    INIT_LIST_HEAD(&g_sduPool.memStatsList);

    g_logPool.blockAlloclen = BLOCK_ALLOC_LEN(g_logPool.blocklen);
    g_logPool.blockThreshNum = (g_logPool.maxBlockNum * 9) / 10;    
    INIT_LIST_HEAD(&g_logPool.memStatsList);

    g_msgPool.blockAlloclen = BLOCK_ALLOC_LEN(g_msgPool.blocklen);
    g_msgPool.blockThreshNum = (g_msgPool.maxBlockNum * 9) / 10;
    INIT_LIST_HEAD(&g_msgPool.memStatsList);
    
    g_dmacNwDataPool.blockAlloclen = BLOCK_ALLOC_LEN(g_dmacNwDataPool.blocklen);
    g_dmacNwDataPool.blockThreshNum = (g_dmacNwDataPool.maxBlockNum * 9) / 10;    
    INIT_LIST_HEAD(&g_dmacNwDataPool.memStatsList);
#endif

}

void mem_block_stas_updateForAlloc(mem_block_t *memBlock, const char* func, u16 line)
{
    u32 hash = 0;
    
    hash = mem_stas_hash(func, line);

    if(g_memStatsHashTable[hash].used)
    {
        if(g_memStatsHashTable[hash].line != line)
        {
            printf("hash error: old_fun: %s %lu new_fun: %s %u\r\n",
                g_memStatsHashTable[hash].func, g_memStatsHashTable[hash].line, func, line);            
            return;
        }
        
        g_memStatsHashTable[hash].allocCnt++;
        
    }
    else
    {
        g_memStatsHashTable[hash].used = 1;
        g_memStatsHashTable[hash].func = func;
        g_memStatsHashTable[hash].line = line;
        g_memStatsHashTable[hash].blocklen = memBlock->blocklen;
        g_memStatsHashTable[hash].blockAlloclen = memBlock->blockAlloclen;
        g_memStatsHashTable[hash].blockThreshNum = memBlock->maxBlockNum >> 3;
        g_memStatsHashTable[hash].allocCnt = 1;
        g_memStatsHashTable[hash].freeCnt = 0;
        g_memStatsHashTable[hash].memBlock = memBlock;

        list_add_tail(&memBlock->memStatsList, &g_memStatsHashTable[hash].listNode);
    }
    
    memBlock->blockAllocNum++;

    return;
}


void mem_block_stas_updateForFree(const char* func, int line, u32 len)
{
    u32 hash = 0;
    
    if(NULL == func)
    {
        return;
    }

    hash = mem_stas_hash(func, line);

    if(!g_memStatsHashTable[hash].used)
    {
        return;
    }

    if(g_memStatsHashTable[hash].line != line)
    {
        return;
    }

    g_memStatsHashTable[hash].freeCnt++;

    if(g_memStatsHashTable[hash].memBlock)
    {
        g_memStatsHashTable[hash].memBlock->blockFreeNum++;    
    }

    return;
}


/***************************************************************************************
* Function:     osalTaskCreate
*
* Parameters:  
*               TX_THREAD *thread_ptr, 
                CHAR *name_ptr,
                VOID (*entry_function)(ULONG id),
                ULONG taskId,
                VOID *stack_start, 
                ULONG stack_size,
                UINT priority
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
  _NO_INSTRUMENT_  
u32 osalTaskCreate(TX_THREAD *thread_ptr, CHAR *name_ptr,
                VOID (*entry_function)(ULONG id), ULONG taskId,
                VOID *stack_start, ULONG stack_size,
                UINT priority)
{
    tSimuTaskInfo stSimuTaskInfo = {0};

    UINT result = 0;
    
    stSimuTaskInfo.thread_ptr = thread_ptr;
    strcpy(stSimuTaskInfo.name_str,name_ptr);
    stSimuTaskInfo.entry_function = entry_function;
    stSimuTaskInfo.taskId = taskId;
    stSimuTaskInfo.stack_start = stack_start;
    stSimuTaskInfo.stack_size = stack_size;
    stSimuTaskInfo.priority = priority;
    
    printf("%s name:%s,stack_start:0x%x,stack_end:0x%lx\r\n",__func__,name_ptr,(unsigned int)stack_start,(unsigned int)stack_start + stack_size);
    result = tx_thread_create((thread_ptr), (name_ptr), (entry_function), (taskId), (stack_start), (stack_size), (priority), (priority), (TX_NO_TIME_SLICE), (TX_AUTO_START));  
#ifdef PC_TEST

    simu_saveTaskInfo(&stSimuTaskInfo);
#endif
    return result;
}
/***************************************************************************************
* Function:     osalBlockPoolCreate
*
* Parameters:  
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
UINT osalBlockPoolCreateAlign(TX_BLOCK_POOL *pool_ptr, CHAR *name_ptr, ULONG block_size,VOID *pool_start, ULONG pool_size)
{
    //tx_block_pool_create
    
    return osalBlockPoolCreate(pool_ptr,name_ptr,block_size + (MEMORY_ALIGNMENT_SIZE +sizeof(void*)) ,pool_start,pool_size);
}


/***************************************************************************************
* Function:     osalBlockGetAligned
*
* Parameters:  
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
UINT osalBlockGetAlign(TX_BLOCK_POOL *pool_ptr, VOID **block_ptr)
{
    void *addr = NULL;
    UINT status;


    status = osalBlockAllocate(pool_ptr, &addr, (TX_NO_WAIT));
    if (TX_SUCCESS == status)
    {
        *block_ptr = (VOID *)(((UINT)addr+MEMORY_ALIGNMENT_SIZE+sizeof(void*)) & ~(MEMORY_ALIGNMENT_SIZE-1));
        *((UINT *)((UINT)(*block_ptr) - sizeof(void*))) = (UINT)addr;
    }

    return status;
    
}
/***************************************************************************************
* Function:     osalBlockWaitGetAligned
*
* Parameters:  
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
UINT osalBlockWaitGetAligned(TX_BLOCK_POOL *pool_ptr, VOID **block_ptr,ULONG wait_option)
{
    void *addr = NULL;
    UINT status;
    
    status = osalBlockAllocate(pool_ptr, &addr, (wait_option));
    if (TX_SUCCESS == status)
    {
        *block_ptr = (VOID *)(((UINT)addr+MEMORY_ALIGNMENT_SIZE+sizeof(void*)) & ~(MEMORY_ALIGNMENT_SIZE-1));
        *((UINT *)((UINT)(*block_ptr) - sizeof(void*))) = (UINT)addr;
    }

    return status;
    
}


/***************************************************************************************
* Function:     osalBlockPut
*
* Parameters:  
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
UINT osalBlockPutAlign(VOID *block_ptr)
{
    UINT ret = 0;
    void *blockAddr = (VOID *)(*((UINT *)((UINT)block_ptr - sizeof(void*)))); 

#ifndef WIN32
    //osalBlockRelease
    ret = osalBlockRelease(blockAddr, __func__, __LINE__);
#else
    ret = osalBlockRelease(blockAddr);
#endif
    if (ret)
    {
        printf("%s error ret:%d\r\n",__func__,ret);
        //while(1);
    }

    return ret;
    
}
UINT osalBlockPutApi(void* ptr, const char *func, u32 line)
{
    u32 status = 0;  

#ifdef BLOCK_CHECK
    mem_block_head_t    *pMemBlockHead = NULL;
    mem_block_tail_t    *pMemBlocktail = NULL;

    if(ptr == NULL)
    {
        b_printf(ERR, "ptr is NULL, error! in func£º%s, line:%ld \n", func, line);
        return TX_PTR_ERROR;
    }

    pMemBlockHead = (mem_block_head_t *)((u8 *)ptr - BLOCK_HEAD_CHECK_SIZE);

    if(pMemBlockHead == NULL)
    {
        b_printf(ERR, "ptr is NULL, error! in func£º%s, line:%ld \n", func, line);
        return TX_PTR_ERROR;
    }

    if(pMemBlockHead->checkEnable)
    {
        pMemBlockHead->freeNum++;
    
        if(1 == pMemBlockHead->checkEnable)
        {
            if(pMemBlockHead->checkBits == BLOCK_CHECK_BITS)
            {
                pMemBlocktail = (mem_block_tail_t *)((u8 *)ptr + pMemBlockHead->size);
                if( pMemBlocktail->checkWord != BLOCK_CHECK_WORD)
                {
                    plLog(ERR, "FATAL1, block:%p has been violently rewrited!!!!!! \n", ((u8* )ptr + 4));
                    printf("FATAL1, block:%p has been violently rewrited!!!!!! \n", ((u8* )ptr + 4));
                }
                else
                {
                    mem_block_stas_updateForFree(pMemBlockHead->func, pMemBlockHead->line, pMemBlockHead->size);
                }
            }
            else
            {
                 plLog(ERR, "FATAL2, block:%p has been violently rewrited!!!!!! \n", ((u8*)ptr + 4));
                printf("FATAL2, block:%p has been violently rewrited!!!!!! \n", ((u8*)ptr + 4));
            }
            pMemBlockHead->freeFunc = func;
        }
        else
        {
            printf("FATAL23, block:%p has been violently rewrited!!!!!! \n", ((u8*)ptr + 4));
            plLog(ERR, "FATAL23, block:%p has been violently rewrited!!!!!! \n", ((u8*)ptr + 4));
        }
        pMemBlockHead->checkEnable = 0;
    }

#ifndef WIN32
    status = osalBlockRelease((void *)pMemBlockHead, func, line);
#else
    status = osalBlockRelease((void*)pMemBlockHead);
#endif

	if(status != TX_SUCCESS)
	{
	    //An exception has occurred, and the freeFunc pointer may have been overwritten
        plLog(ERR, "%s:%ld block release error, status:%ld addr %p freefunc xxx \r\n", 
            func, line, status, ptr/*, pMemBlockHead->freeFunc*/);

        printf("%s:%ld block release error, status:%ld addr %p freefunc xxx\r\n", 
            func, line, status, ptr/*, pMemBlockHead->freeFunc*/);

        printf("%s:%ld block release error, status:%ld addrHead %p addr %p\r\n", 
            func, line, status, pMemBlockHead, ptr);
	}
#else
    status = osalBlockRelease(ptr, func, line);
    if(status != TX_SUCCESS)
    {
        plLog(ERR, "%s:%ld block release error, status:%ld addr %p freefunc %s \r\n", 
            func, line, status, ptr, pMemBlockHead->freeFunc);
    }
#endif
    


    return status;
}


#ifdef MULTI_SIZE_BLOCK
UINT osalBlockGetApi(void **blkPtr, unsigned char blockType, unsigned int len, ULONG waitOption, const char *funcN, u32 line)
{
    u32  memBlockStartIdx = 0;
    u32  memBlockIdx = 0;
    UINT status = TX_NO_MEMORY;
	*blkPtr = TX_NULL;
	if(len == 0)
	{
	    status = TX_NO_MEMORY;
		*blkPtr = TX_NULL; //ptr;
		return status;
	}
	switch(blockType)
    {
        case SDU_BLOCK:		
			if(len > (MAX_SDU_SIZE))
			{
				//d_printf("func:%s, line:%d, Len:%d, Exceeding the maximum sdu size! \n",funcN, line, len);
			    printf("ERR, func:%s, line:%d, Len:%d, Exceeding the maximum sdu size! \n",funcN, line, len);
				status = TX_NO_MEMORY;
			}
            else
            {
                if(SDU_SIZE_512 >= len)
                {
                    memBlockStartIdx = 0;
                }
                else
                {
                    memBlockStartIdx = 2;
                }
            
                for(memBlockIdx = memBlockStartIdx; memBlockIdx < MAX_SDU_POOL_NUM; memBlockIdx++)
                {
                    if(g_sduPool[memBlockIdx].blocklen < len)
                    {
                        continue;
                    }
                    
                    status = osalBlockAllocate(g_sduPool[memBlockIdx].memBlockPool, blkPtr, waitOption);
                    if(status == TX_SUCCESS)
                    {
#ifdef BLOCK_CHECK
                        mem_block_check_set(&g_sduPool[memBlockIdx], blkPtr, funcN, line);
#endif
                        break;
                    }
                    else
                    {
                        continue;
                    }
                }
            }

			break;
		case LOG_BLOCK:
			if(len > (MAX_LOG_SIZE))
			{
				d_printf("Exceeding the maximum log size! \n");
				status = TX_NO_MEMORY;
			}
            else
            {
                if(LOG_SIZE_128 >= len)
                {
                    memBlockStartIdx = 0;
                }
                else
                {
                    memBlockStartIdx = 2;
                }
                
                for(memBlockIdx = memBlockStartIdx; memBlockIdx < MAX_LOG_POOL_NUM; memBlockIdx++)
                {
                    if(g_logPool[memBlockIdx].blocklen < len)
                    {
                        continue;
                    }
                    
                    status = osalBlockAllocate(g_logPool[memBlockIdx].memBlockPool, blkPtr, waitOption);
                    if(status == TX_SUCCESS)
                    {
#ifdef BLOCK_CHECK
                        mem_block_check_set(&g_logPool[memBlockIdx], blkPtr, funcN, line);
#endif
                        break;
                    }
                    else
                    {
                        continue;
                    }
                }
            }
			break;
		case MSG_BLOCK:
			if(len > (MAX_PS_MSG_SIZE))
			{
				status = TX_NO_MEMORY;
			}
            else
            {

                if(PS_MSG_64 >= len)
                {
                    memBlockStartIdx = 0;
                }
                else
                {
                    memBlockStartIdx = 3;
                }
                
                for(memBlockIdx = memBlockStartIdx; memBlockIdx < MAX_MSG_POOL_NUM; memBlockIdx++)
                {
                    if(g_msgPool[memBlockIdx].blocklen < len)
                    {
                        continue;
                    }
                    
                    status = osalBlockAllocate(g_msgPool[memBlockIdx].memBlockPool, blkPtr, waitOption);
                    if(status == TX_SUCCESS)
                    {
#ifdef BLOCK_CHECK 
                        mem_block_check_set(&g_msgPool[memBlockIdx], blkPtr, funcN, line);
#endif
                        break;
                    }
                    else
                    {
                        continue;
                    }
                }
            
            }
			break;
		case NW_SDU_BLOCK :
			if(len > (NW_SDU_SIZE_4800))
			{
				d_printf("Exceeding the maximum log size! \n");
				status = TX_NO_MEMORY;
			}
            else
            {

                if(NW_SDU_SIZE_1200 >= len)
                {
                    memBlockStartIdx = 0;
                }
                else
                {
                    memBlockStartIdx = 2;
                }
                
                for(memBlockIdx = memBlockStartIdx; memBlockIdx < MAX_DMAC_NW_DATA_POOL_NUM; memBlockIdx++)
                {
                    if(g_dmacNwDataPool[memBlockIdx].blocklen < len)
                    {
                        continue;
                    }
                    
                    status = osalBlockAllocate(g_dmacNwDataPool[memBlockIdx].memBlockPool, blkPtr, waitOption);
                    if(status == TX_SUCCESS)
                    {
#ifdef BLOCK_CHECK
                        mem_block_check_set(&g_dmacNwDataPool[memBlockIdx], blkPtr, funcN, line);
#endif
                        break;
                    }
                    else
                    {
                        continue;
                    }
                }
            }

			break;
            case RXMAC_RLC_BLOCK:           
                if(len > (MAX_RX_RLC_SIZE))
                {
                    printf("ERR, func:%s, line:%d, Len:%d, Exceeding the maximum sdu size! \n",funcN, line, len);
                    status = TX_NO_MEMORY;
                }
                else
                {
                    status = osalBlockAllocate(g_rxRlcSduPool.memBlockPool, blkPtr, waitOption);
                    if(status == TX_SUCCESS)
                    {
#ifdef BLOCK_CHECK  
                        mem_block_check_set(&g_rxRlcSduPool, blkPtr, funcN, line);
#endif
                    }
                }           
                break;
		default:			
			d_printf("Type %d of Req Buff is error! \n", blockType);
			status = TX_NO_MEMORY;
			*blkPtr = TX_NULL;
		    break;
    }

    if(status != TX_SUCCESS)
    {
        status = TX_NO_MEMORY;
        *blkPtr = TX_NULL;
    }    
   
	return status;
}
#else
UINT osalBlockGetApi(void **blkPtr, unsigned char blockType, unsigned int len, ULONG waitOption, const char* funcN, u32 line)
{
    UINT status = TX_NO_MEMORY;
	*blkPtr = TX_NULL;
	switch(blockType)
    {
        case SDU_BLOCK:
			if(len > (MAX_SDU_SIZE))
			{
				status = TX_NO_MEMORY;
			}
			else
			{
                status = osalBlockAllocate(g_sduPool.memBlockPool, blkPtr, waitOption);
                if(status == TX_SUCCESS)
                {
#ifdef BLOCK_CHECK 
                    mem_block_check_set(&g_sduPool, blkPtr, funcN, line);
#endif
                }
			}
			break;
		case LOG_BLOCK:
			if(len > (MAX_LOG_SIZE))
			{
				status = TX_NO_MEMORY;
			}
			else
			{
                status = osalBlockAllocate(g_logPool.memBlockPool, blkPtr, waitOption);
                if(status == TX_SUCCESS)
                {
#ifdef BLOCK_CHECK 
                    mem_block_check_set(&g_logPool, blkPtr, funcN, line);
#endif
                }
			}			
			break;
	    case MSG_BLOCK:
			if(len > (MAX_PS_MSG_SIZE))
			{
				status = TX_NO_MEMORY;
			}
			else 
			{
				status = osalBlockAllocate(g_msgPool.memBlockPool, blkPtr, waitOption);
                if(status == TX_SUCCESS)
                {
#ifdef BLOCK_CHECK
                    mem_block_check_set(&g_msgPool, blkPtr, funcN, line);
#endif
                }
			}
			break;
		case NW_SDU_BLOCK:
			if(len > (NW_SDU_SIZE_4800))
			{
				status = TX_NO_MEMORY;
			}
			else
			{
				status = osalBlockAllocate(g_dmacNwDataPool.memBlockPool, blkPtr, waitOption);
                if(status == TX_SUCCESS)
                {
#ifdef BLOCK_CHECK
                    mem_block_check_set(&g_dmacNwDataPool, blkPtr, funcN, line);
#endif
                }
			}
			break;
        case RXMAC_RLC_BLOCK:			
            if(len > (MAX_RX_RLC_SIZE))
			{
				status = TX_NO_MEMORY;
			}
			else
			{
                status = osalBlockAllocate(g_rxRlcSduPool.memBlockPool, blkPtr, waitOption);
                if(status == TX_SUCCESS)
                {
#ifdef BLOCK_CHECK
                    mem_block_check_set(&g_rxRlcSduPool, blkPtr, funcN, line);
#endif
                }
			}			
			break;            
		default:
			status = TX_NO_MEMORY;
			*blkPtr = TX_NULL;
		    break;
    }

    if(status != TX_SUCCESS)
    {
        status = TX_NO_MEMORY;
        *blkPtr = TX_NULL;
    }

	return status;
}
#endif


#ifndef WIN32           
  _NO_INSTRUMENT_  
s32 XUartPs_CfgInitialize_ext(XUartPs *InstancePtr,
                   XUartPs_Config * Config, u32 EffectiveAddr,u32 SetBaudRate)
{
    s32 Status;
    u32 ModeRegister;
    u32 BaudRate;

    /* Assert validates the input arguments */
    Xil_AssertNonvoid(InstancePtr != NULL);
    Xil_AssertNonvoid(Config != NULL);

    /* Setup the driver instance using passed in parameters */
    InstancePtr->Config.BaseAddress = EffectiveAddr;
    InstancePtr->Config.InputClockHz = Config->InputClockHz;
#if defined  (XCLOCKING)
    InstancePtr->Config.RefClk = Config->RefClk;
#endif
    InstancePtr->Config.ModemPinsConnected = Config->ModemPinsConnected;

    /* Initialize other instance data to default values */
    //InstancePtr->Handler = (XUartPs_Handler)XUartPs_StubHandler;

    InstancePtr->SendBuffer.NextBytePtr = NULL;
    InstancePtr->SendBuffer.RemainingBytes = 0U;
    InstancePtr->SendBuffer.RequestedBytes = 0U;

    InstancePtr->ReceiveBuffer.NextBytePtr = NULL;
    InstancePtr->ReceiveBuffer.RemainingBytes = 0U;
    InstancePtr->ReceiveBuffer.RequestedBytes = 0U;

    /* Initialize the platform data */
    InstancePtr->Platform = XGetPlatform_Info();

    InstancePtr->is_rxbs_error = 0U;

    /* Flag that the driver instance is ready to use */
    InstancePtr->IsReady = XIL_COMPONENT_IS_READY;

    /*
     * Set the default baud rate here, can be changed prior to
     * starting the device
     */
    BaudRate = (u32)SetBaudRate;
    Status = XUartPs_SetBaudRate(InstancePtr, BaudRate);
    if (Status != (s32)XST_SUCCESS) {
        InstancePtr->IsReady = 0U;
    } else {

        /*
         * Set up the default data format: 8 bit data, 1 stop bit, no
         * parity
         */
        ModeRegister = XUartPs_ReadReg(InstancePtr->Config.BaseAddress,
                      XUARTPS_MR_OFFSET);

        /* Mask off what's already there */
        ModeRegister &= (~((u32)XUARTPS_MR_CHARLEN_MASK |
                         (u32)XUARTPS_MR_STOPMODE_MASK |
                         (u32)XUARTPS_MR_PARITY_MASK));

        /* Set the register value to the desired data format */
        ModeRegister |= ((u32)XUARTPS_MR_CHARLEN_8_BIT |
                         (u32)XUARTPS_MR_STOPMODE_1_BIT |
                         (u32)XUARTPS_MR_PARITY_NONE);

        /* Write the mode register out */
        XUartPs_WriteReg(InstancePtr->Config.BaseAddress, XUARTPS_MR_OFFSET,
                   ModeRegister);

        /* Set the RX FIFO trigger at 8 data bytes. */
        XUartPs_WriteReg(InstancePtr->Config.BaseAddress,
                   XUARTPS_RXWM_OFFSET, 0x08U);

        /* Set the RX timeout to 1, which will be 4 character time */
        XUartPs_WriteReg(InstancePtr->Config.BaseAddress,
                   XUARTPS_RXTOUT_OFFSET, 0x01U);

        /* Disable all interrupts, polled mode is the default */
        XUartPs_WriteReg(InstancePtr->Config.BaseAddress, XUARTPS_IDR_OFFSET,
                   XUARTPS_IXR_MASK);

        Status = XST_SUCCESS;
    }
    return Status;
}
#if !defined(ZYNQ7S)
  _NO_INSTRUMENT_  
void uart_init()
{
    XUartPs_Config *pStUartCfg = NULL;
    XUartPs stUartPs = {0};

    pStUartCfg = XUartPs_LookupConfig(XPAR_PSU_UART_1_DEVICE_ID);

    XUartPs_CfgInitialize_ext(&stUartPs,pStUartCfg,XPAR_PSU_UART_1_BASEADDR,921600);

}

extern int      tx_ttc_id;

  _NO_INSTRUMENT_   void initBsp()
{
    u32 gicCtrlValue = 0;
    uart_init();
    printf("after uart1 init succ print \r\n");
    //xil_printf("after uart1 init succ xil_printf,tx_ttc_id:%d\r\n",tx_ttc_id);


    /* initialize global interrupt controller */
    gicCtrlValue = *((volatile u32 *)(0xf9000000u));
    if (0 == (gicCtrlValue&0x1))
    {
        xil_printf("%s,call gic init\r\n",__func__);
        tx_zynqmp_gic_init();
    }
   

}
#endif
//#define CLR_BIT(X,Y)         ((*((volatile unsigned int   *) (X)))&=(~(0x00000001<<(Y))))
#if defined(ZYNQ7S)
#define PDSCH_INTR_NUM          84 /* zynq700 intr number*///(136)   //to do DT??
#define SUB_FRAME_INTR_NUM      86//(138)
#else
#define PDSCH_INTR_NUM          (136)   //to do DT??
#define SUB_FRAME_INTR_NUM      (138)
#endif
/*
    ï¿½ï¿½Ö·ï¿½ï¿½0x9010_0080, bit[1]ï¿½ï¿½ï¿½ï¿½armï¿½ï¿½ï¿½Ð¶Ï£ï¿½bit[0]ï¿½ï¿½ï¿½ï¿½dspï¿½ï¿½ï¿½Ð¶Ï¡ï¿½
    
    ï¿½ï¿½Ó¦ï¿½Ð¶ï¿½Îªrefer_timer_subframe_int

    ï¿½ï¿½Ö·ï¿½ï¿½0x9030_2200
bit[1]: psch_rdy_int_clr_arm0
bit[2]: psch_rdy_int_clr_dsp0
*/
static volatile u32 sfCnt = 0;
static volatile u32 sfCnt_msater = 0;

u32 schCnt = 0;
bool work_st = false;  //to judge whether 1ms interrupt has occurred.
u32 g_isrLocalTtcSnapShot = 0;
extern l1c_phyctrl_t   l1c_phyctrl;
extern BOOL g_L1cTaskOn;
_NO_INSTRUMENT_  
void isr_sub_frame_proc(void *para)
{
    sfCnt++;
    
    if (sfCnt_msater > 0) sfCnt_msater++;
    
    //clear
    SET_BIT(0x90100080,1);
    g_subframe = l1drv_get_sys_subframe();
    // add code
    l1c_sem_give();
    
    #ifdef TRACE_TO_ETH_NEW
    dspLogReadTrigger();
    #else
    cal_log_count();
    #endif
    if(work_st==false)
        work_st = true;
    // boris add code
    if (g_L1cTaskOn && (l1c_phyctrl.phyctrl_mode >= PHY_CTRL_DL_SYNC))
        g_isrLocalTtcSnapShot = (u32)TTC_getCounterValue();
		
}

_NO_INSTRUMENT_  
u32 getLogRefTimestamp()
{
    return(sfCnt_msater > 0)?(sfCnt_msater):(sfCnt);
}

void setLogRefTimestamp(u32 clock_master)
{
    TX_INTERRUPT_SAVE_AREA

    TX_DISABLE
    sfCnt_msater = clock_master + 3/*path past 3ms*/;
    TX_RESTORE
}



  _NO_INSTRUMENT_  
void isr_pdsch_proc(void *para)
{
    schCnt++;
    
    //clear
    SET_BIT(0x90302200,1);
     
    //update sub frame at start of interrupt
//    g_subframe = l1drv_get_sys_subframe();
 #ifndef PC_TEST
    //notice new address to FPGA, FPGA will write pdu to this rxForfpgaWriteAddr 3 tti later 
    l1drv_reg_write(RX_FPGA_SEG_REG, (u32)l1drv_private.rxForfpgaWriteAddr);
 #endif

    //add code
    osalSemPost(&psch_rx_sem);                //set pschrx interrupt

}

  _NO_INSTRUMENT_  
void fpga_intr_init()
{
    OSAL_STATUS status;
        
   status =  OSALIsrCreate(SUB_FRAME_INTR_NUM,isr_sub_frame_proc,NULL,NULL);
   if (status!= OS_SUCCESS)
   {
         printf(" SUB_FRAME_INTR_NUM create error \r\n");
   }

   OSALIsrEnable(SUB_FRAME_INTR_NUM);

   status =  OSALIsrCreate(PDSCH_INTR_NUM,isr_pdsch_proc,NULL,NULL);
   if (status!= OS_SUCCESS)
   {
         printf(" PDSCH_INTR_NUM create error \r\n");
   }

   OSALIsrEnable(PDSCH_INTR_NUM);
   
}


u8 g_aucL1drvBuff[NO_CACHE_BUFF_LEN] __attribute__((section(".no_cache")));
#define NO_CACHE_BUFF_BEGIN (g_aucL1drvBuff)
#define NO_CACHE_BUFF_END (g_aucL1drvBuff+NO_CACHE_BUFF_LEN)

  _NO_INSTRUMENT_  
u32 *l1drv_no_cache_malloc(U32 ulSize)
{
    static u32 pulTotalUsedSize = 0;
    u32 *pulAddress;

    if ((ulSize == 0) || ((pulTotalUsedSize + ulSize) > NO_CACHE_BUFF_LEN))
    {
        pulAddress = NULL;
    }
    
    pulAddress = (u32 *)(NO_CACHE_BUFF_BEGIN + pulTotalUsedSize);
    pulTotalUsedSize += ulSize;

    return pulAddress;
}
#else
u32 getLogRefTimestamp()
{
    return osalTimeGet();
}

void setLogRefTimestamp(u32 clock_master)
{
   return;
}

#endif
/***************************************************************************************
* Function:     osalBlockPoolCreate_cacheLineAligned
*
* Parameters:  
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
#ifdef BLOCK_POOL_HEADER_ENABLE
#define BLOCK_POOL_HEADER_SIZE  (4 + sizeof(pool_block_header_t))
#else
#define BLOCK_POOL_HEADER_SIZE  (4)
#endif
UINT osalBlockPoolCreate_cacheLineAligned(TX_BLOCK_POOL *pool_ptr, CHAR *name_ptr, ULONG block_size,VOID *pool_start, ULONG pool_size,ULONG left_off_size)
{
    ULONG blockUseSize = 0;
    ULONG addr_aligned_size = 32;
    //ULONG blockBufEnd_safe_pad;
    int alignedLeftSize;
    char *pool_start_new = pool_start;
    

    alignedLeftSize = BLOCK_POOL_HEADER_SIZE + left_off_size;

    if (addr_aligned_size & 0x3) 
    {
        printf("%s,error addr_aligned_size:%lu\r\n",__func__,addr_aligned_size);
        return -1;
    }

    if ((ULONG)alignedLeftSize > addr_aligned_size || left_off_size > block_size)
    {
        printf("%s,left_off_size:%lu is more than maxValue\r\n",__func__,left_off_size);
        return -1;
    }

    if (left_off_size >= block_size)
    {
        printf("%s,error left_off_size:%lu block_size:%lu\r\n",__func__,left_off_size,block_size);
        return -1;
    }

    //blockBufEnd_safe_pad = addr_aligned_size - alignedLeftSize;

    //blockUseSize = ((block_size + blockBufEnd_safe_pad + BLOCK_POOL_HEADER_SIZE + (addr_aligned_size - 1))/addr_aligned_size) * addr_aligned_size;

    //The expected starting address needs to be aligned and the length£¨the begin of aligned addr£© should be a multiple of the cache line
    blockUseSize = ((block_size - left_off_size + (addr_aligned_size - 1))/addr_aligned_size) * addr_aligned_size;

    //blokc header 4bytes and left_off_size occupy one cache line
    blockUseSize += addr_aligned_size;

    while(1)
    {
        if ((u32)pool_start_new & (addr_aligned_size - 1))
        {
            pool_start_new++;
        }
        else
        {
            if (pool_start_new - (char *)pool_start < alignedLeftSize)
            {
                pool_start_new++;
            }
            else
            {
                break;
            }
        }
    }

    pool_start_new = pool_start_new - alignedLeftSize;

    printf("block size:%lu,blockUseSize:%lu,pool_start:0x%lx,0x%lx,rsvBytes:%lu\r\n",block_size,blockUseSize,(u32)pool_start,(u32)pool_start_new,(u32)pool_start_new - (u32)pool_start);

    return osalBlockPoolCreate(pool_ptr,name_ptr,blockUseSize - BLOCK_POOL_HEADER_SIZE,pool_start_new,pool_size - (pool_start_new - (char *)pool_start));


}


void osaMemBlockPoolStatsDebug(u32 debugAllFlag)
{
#ifdef BLOCK_CHECK
    int i = 0;
    int diff = 0;

    for(i = 0; i < MAX_MEM_STATS_HASH_NUM; i++)
    {
        if(g_memStatsHashTable[i].used)
        {
            diff = g_memStatsHashTable[i].allocCnt - g_memStatsHashTable[i].freeCnt;
        
            if(debugAllFlag)
            {
                if(diff)
                {
                    plLog(INF, "mem hatshtable : fun %s line %lu, allocNum %lu freeNum %lu diff %lu threshNum %u blockLen %u\r\n",
                        g_memStatsHashTable[i].func, g_memStatsHashTable[i].line, 
                        g_memStatsHashTable[i].allocCnt, g_memStatsHashTable[i].freeCnt,
                        diff, g_memStatsHashTable[i].blockThreshNum, g_memStatsHashTable[i].blocklen);
                }
            }
            else
            {
                if(diff >= g_memStatsHashTable[i].blockThreshNum)
                {
                    plLog(INF, "mem hatshtable : fun %s line %lu, allocNum %lu freeNum %lu diff2 %lu threshNum %u blockLen %u\r\n",
                        g_memStatsHashTable[i].func, g_memStatsHashTable[i].line, 
                        g_memStatsHashTable[i].allocCnt, g_memStatsHashTable[i].freeCnt,
                        diff, g_memStatsHashTable[i].blockThreshNum, g_memStatsHashTable[i].blocklen);
                }
            }
        }
    }
#endif    

}

void osaMemStatsDebug(void* ptr)
{
#ifdef BLOCK_CHECK
        mem_block_head_t    *pMemBlockHead = NULL;
    
        if(ptr == NULL)
        {
            return;
        }
    
        pMemBlockHead = (mem_block_head_t *)((u8 *)ptr - BLOCK_HEAD_CHECK_SIZE);
    
        if(pMemBlockHead == NULL)
        {
            return;
        }

        plLog(INF, "mem addr %p : allocNum %u freeNum %u\r\n",ptr, pMemBlockHead->allocNum, pMemBlockHead->freeNum);
        
#endif
        return;

}


#ifdef BLOCK_POOL_HEADER_ENABLE
UINT    osalBlockPoolCreate(TX_BLOCK_POOL *pool_ptr, CHAR *name_ptr, ULONG block_size,VOID *pool_start, ULONG pool_size)
{
    return tx_block_pool_create(pool_ptr,name_ptr,block_size + sizeof(pool_block_header_t),pool_start,pool_size);
}

UINT    osalBlockAllocate(TX_BLOCK_POOL *pool_ptr, VOID **block_ptr, ULONG wait_option)
{
    UINT status;
    pool_block_header_t *pHeader = NULL;
    
    status = tx_block_allocate(pool_ptr,(VOID **)&pHeader,wait_option);
    *block_ptr = (char *)pHeader + sizeof(pool_block_header_t);
    pHeader->refCount = 1;
    return status;
}

UINT    osalBlockAddRef(VOID *block_ptr)
{ 
    TX_INTERRUPT_SAVE_AREA
#ifdef BLOCK_CHECK
    pool_block_header_t *pHeader = (pool_block_header_t *)((u8 *)block_ptr - sizeof(pool_block_header_t) - BLOCK_HEAD_CHECK_SIZE);
#else
    pool_block_header_t *pHeader = (pool_block_header_t *)((u8 *)block_ptr - sizeof(pool_block_header_t));
#endif
    TX_DISABLE
    if (0 == pHeader->refCount)
    {
        printf(" %s error ,block has been release \r\n",__func__);
        TX_RESTORE
        return TX_DELETED;
    }

    pHeader->refCount++;
    TX_RESTORE
            
    return TX_SUCCESS;
}

UINT    osalBlockRelease(VOID *block_ptr, const char *func, u32 line)
{
    TX_INTERRUPT_SAVE_AREA
        
    UINT status;
    pool_block_header_t *pHeader = (pool_block_header_t *)((u8 *)block_ptr - sizeof(pool_block_header_t));

    TX_DISABLE
    pHeader->refCount--;

    if (pHeader->refCount > 0)
    {
        //The inter layer message log is not open, and the value of this variable should not be non-zero
        plLog(ERR, "%s %ld refcount:%d \r\n",func,line,pHeader->refCount);
        TX_RESTORE
            
        return TX_NOT_AVAILABLE;
    }
  
    status = tx_block_release(pHeader);
    if (status) printf("%s %ld error status:%u\r\n",func,line,status);

    TX_RESTORE
    return status;
    
}


#endif
