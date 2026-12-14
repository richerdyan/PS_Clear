/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include "exception.h"
#include "lx_zynq_qspi_driver.h"
#include "xil_exception.h"
#include "os_porting.h"
#include "version.h"
#include "print_task.h"
#include   "pl_log.h"
#include "Global_Macro.h"
#include "l1_interface.h"

u32 gulPhyExceptionFlag = 0;

extern TX_THREAD *     _tx_thread_current_ptr;

/* 全局异常信息缓冲区 */
static ExceptionInfo g_exception_info;
static ExceptionInfo g_reset_exception_info = {{0x11}};//Must be initialized to a non-zero value, otherwise it will be overwritten at startup

static flash_PHY_exceptionInfo g_flash_phy_exception_info;

char g_ps_buffer[2048];
char g_ps_buffer_pre[2048];

int dumpPrintToPlLogFlag = 0;

extern char __abort_stack;
extern char __undef_stack;

static int g_exception_occurred = 0;

int g_error_reset_occurred = 0x1234;//Must be initialized to a non-zero value, otherwise it will be overwritten at startup

extern void SoftwareReset(void);

#if !defined(ZYNQ7S)
/* 分析MPU故障详情 */
/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void analyze_mpu_fault(cpuExceptionInfo* ctx) {
    uint32_t fault_address = ctx->dfar;
    int i = 0;

    /* 根据故障地址和MPU配置分析具体哪个区域被违反 */
    for (i = 0; i < ctx->mpu_region_count; i++) {
        uint32_t base_addr = ctx->mpu_regions[i].rbar & 0xFFFFFFE0;
        uint32_t size = 1 << (((ctx->mpu_regions[i].rasr >> 1) & 0x1F) + 1);
        uint32_t end_addr = base_addr + size - 1;
        
        if (fault_address >= base_addr && fault_address <= end_addr) {
            /* 找到发生故障的区域 */
            uint32_t access_type = (ctx->dfsr >> 10) & 0x03;  /* 访问类型 */
            uint32_t permission = ctx->mpu_regions[i].ctrl & 0x0F;  /* 权限配置 */
            
            ctx->mpu_fault_region = i;
            ctx->mpu_fault_access_type = access_type;
            ctx->mpu_fault_permission = permission;
            break;
        }
    }

    if (i >= ctx->mpu_region_count)
    {
        /* 未找到，说明该区域没有配置，表示不可以访问 */
        ctx->mpu_fault_region = 16; // max value
        ctx->mpu_fault_access_type = 0;
        ctx->mpu_fault_permission = 0;
    }
}
#endif


/* 保存CP15系统控制寄存器 */
/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
static void save_system_registers(void) {

    uint32_t value;

    __asm__ volatile ("MRC p15, 0, %0, c5, c0, 0" : "=r" (value));  /* DFSR - Data Fault Status Register */
    g_exception_info.cpuInfo.dfsr = value;

    __asm__ volatile ("MRC p15, 0, %0, c5, c0, 1" : "=r" (value));  /* IFSR - Instruction Fault Status Register */
    g_exception_info.cpuInfo.ifsr = value;

    __asm__ volatile ("MRC p15, 0, %0, c6, c0, 0" : "=r" (value));  /* DFAR - Data Fault Address Register data?*/
    g_exception_info.cpuInfo.dfar = value;

    __asm__ volatile ("MRC p15, 0, %0, c6, c0, 2" : "=r" (value));  /* IFAR - Instruction Fault Address Register instruction?*/
    g_exception_info.cpuInfo.ifar = value;

#if defined(ZYNQ7S)

    __asm__ volatile ("MRC p15, 0, %0, c3, c0, 0" : "=r" (value));  /* DACR - Domain Access Control Register */
    g_exception_info.cpuInfo.dacr = value;

    __asm__ volatile ("MRC p15, 0, %0, c2, c0, 2" : "=r" (value));  /* TTBCR - Translation Table Base Control Register */
    g_exception_info.cpuInfo.ttbcr = value;

    __asm__ volatile ("MRC p15, 0, %0, c2, c0, 0" : "=r" (value));  /* TTBR0 - Translation Table Base Register 0 */
    g_exception_info.cpuInfo.ttbr0 = value;

    __asm__ volatile ("MRC p15, 0, %0, c2, c0, 1" : "=r" (value));  /* TTBR1 - Translation Table Base Register 1 */
    g_exception_info.cpuInfo.ttbr1 = value;

    __asm__ volatile ("MRC p15, 0, %0, c12, c0, 0" : "=r" (value));  /* VBAR - Vector Base Address Register */
    g_exception_info.cpuInfo.vbar = value;

    //this cmmand will cause UndefinedException
    //__asm__ volatile ("MRC p15, 2, %0, c10, c2, 0" : "=r" (value));  /* CPACR - Coprocessor Access Control Register */
    //g_exception_info.cpuInfo.cpacr = value;
#else

    /* 读取MPU相关信息 */
    __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r" (value) : : "memory");

    g_exception_info.cpuInfo.mpu_enabled = (value & 0x01);  /* MPU使能位 */
    
    if (g_exception_info.cpuInfo.mpu_enabled) 
    {
        uint32_t region_count = 0;
        uint32_t Temp = 0;
        
        /* 保存每个MPU区域的配置 */
        for (int Index = 0; Index < MAX_MPU_REGIONS; Index++) 
        {
            mtcp(XREG_CP15_MPU_MEMORY_REG_NUMBER,Index);  /* 选择区域 */

            Temp = mfcp(XREG_CP15_MPU_REG_SIZE_EN);
            if (Temp & REGION_EN)
            {
                g_exception_info.cpuInfo.mpu_regions[region_count].rbar = mfcp(XREG_CP15_MPU_REG_BASEADDR);
                g_exception_info.cpuInfo.mpu_regions[region_count].rasr = Temp;
                g_exception_info.cpuInfo.mpu_regions[region_count].ctrl = mfcp(XREG_CP15_MPU_REG_ACCESS_CTRL);

                region_count++;
            }
           
        }

        g_exception_info.cpuInfo.mpu_region_count = region_count;
    }

    analyze_mpu_fault(&g_exception_info.cpuInfo);
    
#endif
        
}
/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void save_exception_to_flash()
{
    static ExceptionInfo gstExceptionInfo;
    int ret = 0;

    //Cannot be called here, otherwise it will enter the exception again
    //ASSERT_ABORT(sizeof(ExceptionInfo) <= ZYNQ_NOR_SUBSECTOR_SIZE);
    
    if (sizeof(ExceptionInfo) > ZYNQ_NOR_SUBSECTOR_SIZE)
    {
        printf("%s, ExceptionInfo size is error\r\n",__func__);
        return;
    }
        
    ret = qspi_flash_read(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET,&gstExceptionInfo,sizeof(ExceptionInfo));

    if (gstExceptionInfo.stHeader.magicNumber != EXCEPTION_MAGIC_NUMBER)
    {
        //ex_header.exception_index = 1;
    	g_exception_info.stHeader.exception_index = 1;
        g_exception_info.totalCnt = 0;
    }
    else
    {
        g_exception_info.stHeader.exception_index = gstExceptionInfo.stHeader.exception_index;
        g_exception_info.stHeader.exception_index++;
        if (g_exception_info.stHeader.exception_index >= (ZYNQ_NOR_FLASH_EXCEPTION_INFO_SIZE/ZYNQ_NOR_SUBSECTOR_SIZE))
        {
            g_exception_info.stHeader.exception_index = 1;
        }
        g_exception_info.totalCnt = gstExceptionInfo.totalCnt;
    }

    printf("%s exception_index:%lu,magicNumber:0x%lx \r\n",__func__,g_exception_info.stHeader.exception_index,gstExceptionInfo.stHeader.magicNumber);

    //strcpy(g_exception_info.stHeader.version,SW_PLATFORM_VERSION);
    g_exception_info.stHeader.magicNumber = EXCEPTION_MAGIC_NUMBER;
    g_exception_info.totalCnt++;


    ret = qspi_flash_erase(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET,sizeof(ExceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);
    
    ret = qspi_flash_write(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET,&g_exception_info,sizeof(ExceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);

    ret = qspi_flash_erase(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET + g_exception_info.stHeader.exception_index * ZYNQ_NOR_SUBSECTOR_SIZE,sizeof(ExceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);
    ret = qspi_flash_write(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET + g_exception_info.stHeader.exception_index * ZYNQ_NOR_SUBSECTOR_SIZE,&g_exception_info,sizeof(ExceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);
    
}

/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void dump_flash_exception_info()
{
    uint32_t index = 0;
    uint32_t exception_index;

    
    printf("..................PS.....begin.................\r\n");
    plLog(ERR, "..................PS.....begin.................\r\n");
    ASSERT_ABORT(sizeof(ExceptionInfo) <= ZYNQ_NOR_SUBSECTOR_SIZE);
    
    qspi_flash_read(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET,&g_exception_info,sizeof(ExceptionInfo));
    if (g_exception_info.stHeader.magicNumber != EXCEPTION_MAGIC_NUMBER)
    {
        printf("%s there are no exceptions,magicNumber:0x%08lx\r\n",__func__,g_exception_info.stHeader.magicNumber);
        plLog(ERR, "%s there are no exceptions,magicNumber:0x%08lx\r\n",__func__,g_exception_info.stHeader.magicNumber);
        return;
    }

    dumpPrintToPlLogFlag = 1;
    
    printf("-------last exception-size:%d,exception_index:%lu--begin---\r\n",sizeof(ExceptionInfo),g_exception_info.stHeader.exception_index);
    plLog(ERR, "-------last exception-size:%d,exception_index:%lu--begin---\r\n",sizeof(ExceptionInfo),g_exception_info.stHeader.exception_index);
    print_exception_info(&g_exception_info,1);
    printf("-------last exception---end-----\r\n");
    plLog(ERR, "-------last exception---end-----\r\n");

    exception_index = g_exception_info.stHeader.exception_index + 1;
   
    for(index = 0; index < (ZYNQ_NOR_FLASH_EXCEPTION_INFO_SIZE/ZYNQ_NOR_SUBSECTOR_SIZE) -1; index++)
    {
        if (exception_index >= (ZYNQ_NOR_FLASH_EXCEPTION_INFO_SIZE/ZYNQ_NOR_SUBSECTOR_SIZE))
        {
            exception_index = 1;
        }

        memset(&g_exception_info,0,sizeof(ExceptionInfo));
        qspi_flash_read(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET + exception_index * ZYNQ_NOR_SUBSECTOR_SIZE,&g_exception_info,sizeof(ExceptionInfo));

        if (g_exception_info.stHeader.magicNumber == EXCEPTION_MAGIC_NUMBER)
        {
            printf("-------history exception---index:%lu---\r\n",exception_index);
            plLog(ERR, "-------history exception---index:%lu---\r\n",exception_index);
            print_exception_info(&g_exception_info,1);
            printf("-------history exception---end----------\r\n");
            plLog(ERR, "-------history exception---end----------\r\n");
        }

         exception_index++;
        
    }

    dumpPrintToPlLogFlag = 0;
    
    printf("..................PS.....end.................\r\n");
    plLog(ERR, "..................PS.....end.................\r\n");
}

u16 getTotalExceptionCnt(int psFlag)
{
    if (psFlag)
    {
        //qspi_flash_read(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET,&g_exception_info,sizeof(ExceptionInfo));
        if (g_exception_info.stHeader.magicNumber == EXCEPTION_MAGIC_NUMBER)
        {
            return g_exception_info.totalCnt;
        }
        return 0;
    }

    //qspi_flash_read(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET,&g_flash_phy_exception_info,sizeof(flash_PHY_exceptionInfo));
    if (g_flash_phy_exception_info.stHeader.magicNumber == EXCEPTION_MAGIC_NUMBER)
    {
        return g_flash_phy_exception_info.totalCnt;
    }
    return 0;
    
}

void save_errorResetInfoToFlash()
{
    //if (*((volatile unsigned int*)(0xFFFFFFF8)) == 0xaa)
    if (1 == g_error_reset_occurred)
    {
        ExceptionInfo *pstExceptionInfo = &g_reset_exception_info;//(ExceptionInfo *)(0xFFFFE000);

        g_exception_info.type = pstExceptionInfo->type;
        g_exception_info.timestamp = pstExceptionInfo->timestamp;
        

        memcpy(&g_exception_info.cpuInfo,&pstExceptionInfo->cpuInfo,sizeof(cpuExceptionInfo));
        
        save_exception_to_flash();
        
        g_error_reset_occurred = 0;
        
        //*((volatile unsigned int*)(0xFFFFFFF8)) = 0; //need delete
    }
}

void flashLoadExceptionsInfo()
{
    qspi_flash_read(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET,&g_exception_info,sizeof(ExceptionInfo));

    save_errorResetInfoToFlash();
    
    qspi_flash_read(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET,&g_flash_phy_exception_info,sizeof(flash_PHY_exceptionInfo));
}
/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void clear_flash_exception_info(int flag)
{
    if (flag)
    {
        qspi_flash_erase(ZYNQ_NOR_FLASH_EXCEPTION_INFO_OFFSET,ZYNQ_NOR_FLASH_EXCEPTION_INFO_SIZE);
    }        
    
    memset(&g_exception_info,0,sizeof(ExceptionInfo));
}

void clear_phy_flash_exception_info()
{
    qspi_flash_erase(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET,ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_SIZE);
    
    memset(&g_flash_phy_exception_info,0,sizeof(flash_PHY_exceptionInfo));
}

/* 保存栈信息 */
static void save_stack(uint32_t stack_pointer) {
    u8 *stack = (u8 *)stack_pointer;
    
    memcpy(g_exception_info.stackInfo.stack_dump, stack - BEFORE_SP_DUMP_SIZE, BEFORE_SP_DUMP_SIZE);
    
    memcpy(&g_exception_info.stackInfo.stack_dump[BEFORE_SP_DUMP_SIZE], stack, /*sizeof(g_exception_info.stack_dump)*/STACK_DUMP_SIZE - BEFORE_SP_DUMP_SIZE);
}


void save_ps_pendingHashLog(pending_log_info_t *pstPendingLog)
{
    u8 *pRecvBuff = (u8 *)g_ps_buffer;
    u32 retLen = 0;    
    u32 pendingCnt = 0;
    
    pstPendingLog->count = 0;
    while(1)
    {        
        retLen = log_getPrintTraceNoPending((u8*)pRecvBuff,2048,&pendingCnt);
        if (retLen > 0 && pendingCnt <= MAX_PENDING_LOG_CNT)
        {
            printf("last log len = %lu\r\n",retLen);

            if (retLen > MAX_PENDING_LOG_LEN)
                retLen = MAX_PENDING_LOG_LEN;
            pstPendingLog->astLogLen[pstPendingLog->count] = retLen;
            memcpy(pstPendingLog->astLogData[pstPendingLog->count],pRecvBuff,retLen);

            pstPendingLog->count++;

            if (pstPendingLog->count >= MAX_PENDING_LOG_CNT)
            {
                return;
            }            
        }        
            
        if (retLen == 0 || pendingCnt == 0)
        {
            return;
        }
        
    }
}

u32 save_pending_phy_log(char *pbuffer,u32 bufferLen)
{
    //to do
    return 0;
}

void analyze_current_stack(uint32_t sp,uint32_t fp,TX_THREAD *tx_ptr,fun_call_trace_t *pstFunCallTrace)
{
    TX_THREAD *currentTx_ptr = tx_ptr;
    uint32_t *sp_ptr = (u32 *)sp;
    uint32_t *sp_ptr_last = NULL;
    uint32_t *pos_ptr = (u32 *)sp;
    //u32 pre_spAddr = 0;
    uint32_t check_start = 0;

    if (currentTx_ptr == NULL)
        return;

    if (pstFunCallTrace) 
    {
        pstFunCallTrace->count = 0;
    }

    if (fp > 0 &&
        (fp > (u32)currentTx_ptr->tx_thread_stack_start && fp < (u32)currentTx_ptr->tx_thread_stack_end))
    {       
        printf("===== Call Stack =====\n");
        int i = 0;
        while ((fp > (u32)currentTx_ptr->tx_thread_stack_start && fp < (u32)currentTx_ptr->tx_thread_stack_end)
                && (fp & 3) == 0) 
        {
            uint32_t lr = *(uint32_t *)fp;        // ? LR
            uint32_t old_fp = *(uint32_t *)(fp - 4); // ? 上一层 FP

            printf(" [%d] lr:0x%08lX\n", i++, lr);

            if (pstFunCallTrace) 
            {
                pstFunCallTrace->type[pstFunCallTrace->count] = 1;
                pstFunCallTrace->lr_ptr[pstFunCallTrace->count] = lr;
                pstFunCallTrace->count++;
                if (pstFunCallTrace->count >= MAX_CALLBACK_CNT)
                {
                    break;
                }
            }

            fp = old_fp;
        }

        if (pstFunCallTrace && pstFunCallTrace->count > 0) 
        {
            return;
        }
    }
    
    check_start = (sp < (u32)currentTx_ptr->tx_thread_stack_start)?(sp):((u32)currentTx_ptr->tx_thread_stack_start);
    
    printf("%s entry,task:%s,SP:0x%08lx,check_start:0x%08lx\r\n",__func__,currentTx_ptr->tx_thread_name,sp,check_start);
    printf("tx_thread_stack_start:0x%08lx,tx_thread_stack_end:0x%08lx\r\n",(u32)currentTx_ptr->tx_thread_stack_start,(u32)currentTx_ptr->tx_thread_stack_end);
    while(sp_ptr < (u32 *)currentTx_ptr->tx_thread_stack_end)
    {
        if (*sp_ptr > check_start/*(u32)currentTx_ptr->tx_thread_stack_start*/ && *sp_ptr < (u32)currentTx_ptr->tx_thread_stack_end)
        {
            
            int findFlag = 0;

            pos_ptr = (u32 *)check_start;
            while(pos_ptr < sp_ptr)
            {
                if ((u32)(sp_ptr+1) == *(pos_ptr))
                {
                    //printf("may be call stack");
                    findFlag = 1;
                    break;
                }
                pos_ptr++;
            }
            if (NULL == sp_ptr_last || 1 == findFlag)
            {
                printf("++++ ptr:0x%08lx,pre_sp:0x%08lx,pre_lr:0x%08lx\r\n",(u32)(sp_ptr+1),*sp_ptr,*(sp_ptr+1));
                if (pstFunCallTrace) 
                {
                    pstFunCallTrace->type[pstFunCallTrace->count] = 1;
                    pstFunCallTrace->lr_ptr[pstFunCallTrace->count] = *(sp_ptr+1);
                    pstFunCallTrace->count++;
                    if (pstFunCallTrace->count >= MAX_CALLBACK_CNT)
                    {
                        break;
                    }
                }
            }
            else
            {
                printf("---- ptr:0x%08lx,pre_sp:0x%08lx,pre_lr:0x%08lx\r\n",(u32)(sp_ptr+1),*sp_ptr,*(sp_ptr+1));
                if (0)//(pstFunCallTrace) 
                {
                    pstFunCallTrace->type[pstFunCallTrace->count] = 0;
                    pstFunCallTrace->lr_ptr[pstFunCallTrace->count] = *(sp_ptr+1);
                    pstFunCallTrace->count++;
                    if (pstFunCallTrace->count >= MAX_CALLBACK_CNT)
                    {
                        break;
                    }
                }
            }            
            
            sp_ptr_last = sp_ptr;
        }

        sp_ptr++;
    }
    printf("%s exit\r\n",__func__);
}

/* C语言实现的异常处理逻辑 */
/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void save_exception_registers(ExceptionType type) 
{
    ExceptionInfo *pstExceptionInfo = NULL;

    if (type == EXCEPTION_RESET)
    {
        pstExceptionInfo = &g_reset_exception_info;
    }
    else
    {
        pstExceptionInfo = &g_exception_info;
    }    
    

    ExceptionRegisters *regs = &pstExceptionInfo->cpuInfo.regs;
    uint32_t *stack;
    uint32_t sp = (uint32_t)&__abort_stack;//default value
    uint32_t pc_minus;
    uint32_t sp_offset = 64;//r0~r14,svc:sp
    

    if (g_exception_occurred)
    {
        while(1);
    }

    if (type != EXCEPTION_RESET)
    {
        /* 标记异常已发生 */
        g_exception_occurred = 1;
    }    

    switch (type) {
        case EXCEPTION_RESET:
            sp = 0xFFFFFFF0 - sp_offset;
            pc_minus = 4;  /* PC = LR - 4 */
            break;
        case EXCEPTION_UNDEFINED_INSTRUCTION:
            sp = (uint32_t)&__undef_stack - sp_offset;
            pc_minus = 4;  /* PC = LR - 4 */
            break;
        case EXCEPTION_SWI:
            pc_minus = 4;  /* PC = LR - 4 */
            break;
        case EXCEPTION_PREFETCH_ABORT:
            sp = (uint32_t)&__abort_stack - sp_offset; //used data abort stack
            pc_minus = 8;  /* PC = LR - 8 */
            break;
        case EXCEPTION_DATA_ABORT:
            sp = (uint32_t)&__abort_stack - sp_offset;
            pc_minus = 8;  /* PC = LR - 8 */
            break;
        case EXCEPTION_IRQ:
            pc_minus = 4;  /* PC = LR - 4 */
            break;
        case EXCEPTION_FIQ:
            pc_minus = 4;  /* PC = LR - 4 */
            break;
        default:
            pc_minus = 0;
            break;
    }

    
    /* 保存异常类型和时间戳 */
    pstExceptionInfo->type = type;
    pstExceptionInfo->timestamp = getLogRefTimestamp();//osalTimeGet();  /* 这里应获取实际时间戳 */

    
    stack = (uint32_t *)sp;
    int index = 0;
    
    regs->svc_sp  = stack[index++];
    
    regs->cpsr = stack[index++];     
    
    regs->r0  = stack[index++];   
    regs->r1  = stack[index++];
    regs->r2  = stack[index++];
    regs->r3  = stack[index++];
    regs->r4  = stack[index++];
    regs->r5  = stack[index++];
    regs->r6  = stack[index++];
    regs->r7  = stack[index++];
    regs->r8  = stack[index++];
    regs->r9  = stack[index++];
    regs->r10 = stack[index++];
    regs->r11 = stack[index++];
    regs->r12 = stack[index++];
    regs->lr  = stack[index++];    
    
    regs->pc = regs->lr - pc_minus;

    if (type == EXCEPTION_RESET)
    {
         uint32_t temp;
        //复位处理时使用了临时栈
        temp = regs->svc_sp;
        regs->svc_sp = regs->r0;
        regs->r0 = temp;
    }

    
    /* 保存系统寄存器 */
    save_system_registers(); 

    memset(pstExceptionInfo->stackInfo.stack_dump, 0x0, sizeof(pstExceptionInfo->stackInfo.stack_dump));
    strcpy(pstExceptionInfo->stHeader.version,SW_PLATFORM_VERSION);
    
    if (type != EXCEPTION_RESET)
    {
        /* 保存栈信息 */
        save_stack(regs->svc_sp);  /* 跳过已保存的寄存器 */

        analyze_current_stack(pstExceptionInfo->cpuInfo.regs.svc_sp,pstExceptionInfo->cpuInfo.regs.r11,_tx_thread_current_ptr,&pstExceptionInfo->stFunCallTrace);
        
        save_ps_pendingHashLog(&pstExceptionInfo->stPsPendingLog);

        if (pstExceptionInfo->stPsPendingLog.count <= 0)
        {
            extern void save_ps_pendingHashLogInBuffer(pending_log_info_t *pstPendingLog);
            save_ps_pendingHashLogInBuffer(&pstExceptionInfo->stPsPendingLog);
        }        
        
        //save_pending_phy_log(pstExceptionInfo->dsp_pendingLog,DSP_PENDING_LOG_BUFFER_LEN);        

        /* 可以在这里添加代码将异常信息写入非易失性存储 */
        save_exception_to_flash(); 
        
        print_exception_info(pstExceptionInfo,0);
        
        //should call restart

        SoftwareReset();    
        
        while(1);
    }
    else
    {
        /*
        After entering the subsequent startup code processing, the values of global variables will be overwritten with default values
        */
        g_error_reset_occurred = 1;
        //*((volatile unsigned int*)(0xFFFFFFF8)) = 0xaa;

    }
    
}

void reset_save_exception_registers() 
{
    ExceptionInfo *pstExceptionInfo = NULL;
    uint32_t temp;

    pstExceptionInfo = &g_exception_info;

    ExceptionRegisters *regs = &pstExceptionInfo->cpuInfo.regs;
    uint32_t *stack;
    uint32_t sp = (uint32_t)&__abort_stack;//default value
    uint32_t pc_minus;
    uint32_t sp_offset = 64;//r0~r14,svc:sp
    //uint32_t logLen = 0;

    sp = 0xFFFFFFF0 - sp_offset;
    pc_minus = 4;  /* PC = LR - 4 */

    
    /* 保存异常类型和时间戳 */
    pstExceptionInfo->type = EXCEPTION_RESET;
    pstExceptionInfo->timestamp = getLogRefTimestamp();//osalTimeGet();  /* 这里应获取实际时间戳 */

    
    stack = (uint32_t *)sp;
    int index = 0;
    
    regs->svc_sp  = stack[index++];
    
    regs->cpsr = stack[index++];     
    
    regs->r0  = stack[index++];   
    regs->r1  = stack[index++];
    regs->r2  = stack[index++];
    regs->r3  = stack[index++];
    regs->r4  = stack[index++];
    regs->r5  = stack[index++];
    regs->r6  = stack[index++];
    regs->r7  = stack[index++];
    regs->r8  = stack[index++];
    regs->r9  = stack[index++];
    regs->r10 = stack[index++];
    regs->r11 = stack[index++];
    regs->r12 = stack[index++];
    regs->lr  = stack[index++];    
    
    regs->pc = regs->lr - pc_minus;

    
    //复位处理时使用了临时栈
    temp = regs->svc_sp;
    regs->svc_sp = regs->r0;
    regs->r0 = temp;
    
    /* 保存系统寄存器 */
    save_system_registers(); 

    strcpy(pstExceptionInfo->stHeader.version,SW_PLATFORM_VERSION);    

    strcpy(pstExceptionInfo->stHeader.version,SW_PLATFORM_VERSION);
    
    /* 可以在这里添加代码将异常信息写入非易失性存储 */
    save_exception_to_flash();
    
    print_exception_info(pstExceptionInfo,0);    

    //should call restart
    SoftwareReset();
    
    while(1);
    
}

void stack_overflow_saveFlash(TX_THREAD *thread_ptr) 
{
    ExceptionInfo *pstExceptionInfo = &g_exception_info;
    stack_overflow_info_t *pstOverflowInfo = &pstExceptionInfo->stackInfo.stOverflowInfo;

    
    /* 保存异常类型和时间戳 */
    pstExceptionInfo->type = EXCEPTION_STACK_OVERFLOW;
    pstExceptionInfo->timestamp = getLogRefTimestamp();//osalTimeGet();  /* 这里应获取实际时间戳 */

    strncpy(pstOverflowInfo->thread_name,thread_ptr->tx_thread_name,MAX_THREAD_NAME_LEN - 1);
    pstOverflowInfo->thread_stack_ptr = (uint32_t)thread_ptr->tx_thread_stack_ptr;
    pstOverflowInfo->thread_stack_highest_ptr = (uint32_t)thread_ptr->tx_thread_stack_highest_ptr;
    pstOverflowInfo->tx_thread_stack_start = (uint32_t)thread_ptr->tx_thread_stack_start;
    pstOverflowInfo->tx_thread_stack_end = (uint32_t)thread_ptr->tx_thread_stack_end;
    pstOverflowInfo->stack_start_value = *((ULONG *) (thread_ptr)->tx_thread_stack_start);
    pstOverflowInfo->stack_end_value = *((ULONG *) (((UCHAR *) (thread_ptr)->tx_thread_stack_end) + 1));

    analyze_current_stack((u32)thread_ptr->tx_thread_stack_ptr,0,thread_ptr,&pstExceptionInfo->stFunCallTrace);

    strcpy(pstExceptionInfo->stHeader.version,SW_PLATFORM_VERSION);
    
    /* 可以在这里添加代码将异常信息写入非易失性存储 */
    save_exception_to_flash();   
}


#include <stdio.h>

//void __stack_chk_fail(void)
void __wrap___stack_chk_fail(void)
{
    // 触发未定义指令异常
    asm volatile("udf #0");
    while(1);
}

//void __chk_fail(void)
void __wrap___chk_fail(void)
{
    // 触发未定义指令异常
    asm volatile("udf #0");
    while(1);
}



#if 0
/* 异常向量表 */
__attribute__((section(".vectors")))
void (* const vector_table[])(void) = {
    [EXCEPTION_RESET]                 = reset_handler,
    [EXCEPTION_UNDEFINED_INSTRUCTION] = undefined_instruction_handler,
    [EXCEPTION_SWI]                   = swi_handler,
    [EXCEPTION_PREFETCH_ABORT]        = prefetch_abort_handler,
    [EXCEPTION_DATA_ABORT]            = data_abort_handler,
    [0]                               = 0,  /* 保留 */
    [EXCEPTION_IRQ]                   = irq_handler,
    [EXCEPTION_FIQ]                   = fiq_handler
};

/* 异常处理函数 - 通用入口 */
__attribute__((naked)) void exception_handler(ExceptionType type) {
    /* 保存寄存器 */
    __asm__ volatile(
        "stmdb sp!, {r0-r12,lr}          \n"  /* 保存通用寄存器 */
        "mrs r0, cpsr                    \n"  /* 保存CPSR */
        "stmdb sp!, {r0}                 \n"
        "bl save_exception_registers     \n"  /* 调用C函数保存寄存器 */
        "ldmia sp!, {r0}                 \n"  /* 恢复CPSR */
        "msr cpsr_cxsf, r0               \n"
        "ldmia sp!, {r0-r12,pc}^         \n"  /* 恢复寄存器并返回，^表示恢复SPSR到CPSR */
    );
}

/* 各个异常处理函数 */
void reset_handler(void) { exception_handler(EXCEPTION_RESET); }
void swi_handler(void) { exception_handler(EXCEPTION_SWI); }

void irq_handler(void) { exception_handler(EXCEPTION_IRQ); }
void fiq_handler(void) { exception_handler(EXCEPTION_FIQ); }
#endif
void undefined_instruction_handler(void) { save_exception_registers(EXCEPTION_UNDEFINED_INSTRUCTION); }
void prefetch_abort_handler(void) { save_exception_registers(EXCEPTION_PREFETCH_ABORT); }
void data_abort_handler(void) { save_exception_registers(EXCEPTION_DATA_ABORT); }
void exception_reset_handler(void) { save_exception_registers(EXCEPTION_RESET); }
void exception_reset_save_flash_handler(void) { reset_save_exception_registers(); }



/* 获取异常信息 */
ExceptionInfo* get_exception_info(void) {
    return &g_exception_info;
}

/* 检查是否发生过异常 */
uint8_t exception_occurred(void) {
    return g_exception_occurred;
}



void print_stack_dump_info(u32 sp,u32 *stack,u32 size,int flag)
{
    u32 infoAddr = sp - BEFORE_SP_DUMP_SIZE;
    
    printf("----%s---begin----\r\n",__func__);
    if (flag) plLog(ERR, "----%s---begin----\r\n",__func__);
    for(int i = 0;i < size; i++)
    {        
        if (i == BEFORE_SP_DUMP_SIZE/4)
        {            
            printf("SP-stack[0x%lx]=0x%08lx\r\n",i*4+infoAddr,stack[i]);
                if (flag) plLog(ERR, "SP-stack[0x%lx]=0x%08lx\r\n",i*4+infoAddr,stack[i]);
        }
        else
        {
            
            printf("stack[0x%lx]=0x%08lx\r\n",i*4+infoAddr,stack[i]);
                if (flag) plLog(ERR, "stack[0x%lx]=0x%08lx\r\n",i*4+infoAddr,stack[i]);
        }
    }
    printf("\r\n----%s---end----\r\n",__func__);
    if (flag) plLog(ERR, "\r\n----%s---end----\r\n",__func__);
}


/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void print_cpu_info(cpuExceptionInfo       *pstCpuInfo,int flag) 
{

    printf("Registers:\n");
    if (flag) plLog(ERR, "Registers:\n");
    printf("  R0:  0x%08lX  R1:  0x%08lX  R2:  0x%08lX  R3:  0x%08lX\n", 
           pstCpuInfo->regs.r0, pstCpuInfo->regs.r1, pstCpuInfo->regs.r2, pstCpuInfo->regs.r3);
    if (flag) plLog(ERR, "  R0:  0x%08lX  R1:  0x%08lX  R2:  0x%08lX  R3:  0x%08lX\n", 
        pstCpuInfo->regs.r0, pstCpuInfo->regs.r1, pstCpuInfo->regs.r2, pstCpuInfo->regs.r3);
    printf("  R4:  0x%08lX  R5:  0x%08lX  R6:  0x%08lX  R7:  0x%08lX\n", 
           pstCpuInfo->regs.r4, pstCpuInfo->regs.r5, pstCpuInfo->regs.r6, pstCpuInfo->regs.r7);
    if (flag) plLog(ERR, "  R4:  0x%08lX  R5:  0x%08lX  R6:  0x%08lX  R7:  0x%08lX\n", 
           pstCpuInfo->regs.r4, pstCpuInfo->regs.r5, pstCpuInfo->regs.r6, pstCpuInfo->regs.r7);
    printf("  R8:  0x%08lX  R9:  0x%08lX  R10: 0x%08lX  R11: 0x%08lX\n", 
           pstCpuInfo->regs.r8, pstCpuInfo->regs.r9, pstCpuInfo->regs.r10, pstCpuInfo->regs.r11);
    if (flag) plLog(ERR, "  R8:  0x%08lX  R9:  0x%08lX  R10: 0x%08lX  R11: 0x%08lX\n", 
           pstCpuInfo->regs.r8, pstCpuInfo->regs.r9, pstCpuInfo->regs.r10, pstCpuInfo->regs.r11);
    printf("  R12: 0x%08lX  SVC_SP:  0x%08lX  LR:  0x%08lX  PC:  0x%08lX\n",
           pstCpuInfo->regs.r12, pstCpuInfo->regs.svc_sp, pstCpuInfo->regs.lr, pstCpuInfo->regs.pc);
    if (flag) plLog(ERR, "  R12: 0x%08lX  SVC_SP:  0x%08lX  LR:  0x%08lX  PC:  0x%08lX\n",
           pstCpuInfo->regs.r12, pstCpuInfo->regs.svc_sp, pstCpuInfo->regs.lr, pstCpuInfo->regs.pc);
    printf("  CPSR: 0x%08lX\n", pstCpuInfo->regs.cpsr);
    if (flag) plLog(ERR, "  CPSR: 0x%08lX\n", pstCpuInfo->regs.cpsr);
    
    printf("System Registers:\n");
    if (flag) plLog(ERR, "System Registers:\n");
    printf("  DFSR:  0x%08lX  IFSR:  0x%08lX  IFAR:   0x%08lX DFAR:   0x%08lX\n",
           pstCpuInfo->dfsr, pstCpuInfo->ifsr, pstCpuInfo->ifar, pstCpuInfo->dfar);
    if (flag) plLog(ERR, "  DFSR:  0x%08lX  IFSR:  0x%08lX  IFAR:   0x%08lX DFAR:   0x%08lX\n",
           pstCpuInfo->dfsr, pstCpuInfo->ifsr, pstCpuInfo->ifar, pstCpuInfo->dfar);

#if defined(ZYNQ7S)
    printf("  DACR:  0x%08lX  TTBCR: 0x%08lX  TTBR0: 0x%08lX\n", 
           pstCpuInfo->dacr, pstCpuInfo->ttbcr, pstCpuInfo->ttbr0);
    if (flag) plLog(ERR, "  DACR:  0x%08lX  TTBCR: 0x%08lX  TTBR0: 0x%08lX\n", 
           pstCpuInfo->dacr, pstCpuInfo->ttbcr, pstCpuInfo->ttbr0);

    printf("  TTBR1: 0x%08lX  VBAR:  0x%08lX  CPACR: 0x%08lX\n", 
           pstCpuInfo->ttbr1, pstCpuInfo->vbar, pstCpuInfo->cpacr);
    if (flag) plLog(ERR, "  TTBR1: 0x%08lX  VBAR:  0x%08lX  CPACR: 0x%08lX\n", 
           pstCpuInfo->ttbr1, pstCpuInfo->vbar, pstCpuInfo->cpacr);
#else
   printf("mpu_enabled:%lu,mpu_region_count:%lu,mpu_fault_region:%lu,mpu_fault_access_type:%lu,mpu_fault_permission:%lu\r\n",
            pstCpuInfo->mpu_enabled,pstCpuInfo->mpu_region_count,pstCpuInfo->mpu_fault_region,
            pstCpuInfo->mpu_fault_access_type,pstCpuInfo->mpu_fault_permission);
if (flag) plLog(ERR, "mpu_enabled:%lu,mpu_region_count:%lu,mpu_fault_region:%lu,mpu_fault_access_type:%lu,mpu_fault_permission:%lu\r\n",
            pstCpuInfo->mpu_enabled,pstCpuInfo->mpu_region_count,pstCpuInfo->mpu_fault_region,
            pstCpuInfo->mpu_fault_access_type,pstCpuInfo->mpu_fault_permission);

#endif


}



/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void print_exception_info(ExceptionInfo *exception_info,int flag) {
    ExceptionInfo *info = exception_info;
    
    printf("Exception type: %d\r\n", info->type);
    if (flag) plLog(ERR, "Exception type: %d\r\n", info->type);
    printf("Timestamp: %lu\r\n", info->timestamp);
    if (flag) plLog(ERR, "Timestamp: %lu\r\n", info->timestamp);
    printf("version:%s\r\n", info->stHeader.version);
    if (flag) plLog(ERR, "version:%s\r\n", info->stHeader.version);

    if (info->type != EXCEPTION_STACK_OVERFLOW)
    {
        print_cpu_info(&exception_info->cpuInfo,flag);
    }    

    if (info->type != EXCEPTION_RESET 
        && info->type != EXCEPTION_STACK_OVERFLOW
        && info->type < INVALID_EXCEPTION_TYPE)
    {
        print_stack_dump_info(exception_info->cpuInfo.regs.svc_sp,(u32*)info->stackInfo.stack_dump,STACK_DUMP_SIZE/4,flag);
    }

    if (info->type == EXCEPTION_STACK_OVERFLOW)
    {
        stack_overflow_info_t *pstOverflowInfo = &info->stackInfo.stOverflowInfo;
        
        printf("thread_nam:%s\r\n",pstOverflowInfo->thread_name);
        if (flag) plLog(ERR, "thread_nam:%s\r\n",pstOverflowInfo->thread_name);
        printf("thread_stack_ptr:0x%lx\r\n",pstOverflowInfo->thread_stack_ptr);
        if (flag) plLog(ERR, "thread_stack_ptr:0x%lx\r\n",pstOverflowInfo->thread_stack_ptr);
        printf("thread_stack_highest_ptr:0x%lx\r\n",pstOverflowInfo->thread_stack_highest_ptr);
        if (flag) plLog(ERR, "thread_stack_highest_ptr:0x%lx\r\n",pstOverflowInfo->thread_stack_highest_ptr);
        printf("tx_thread_stack_start:0x%lx\r\n",pstOverflowInfo->tx_thread_stack_start);
        if (flag) plLog(ERR, "tx_thread_stack_start:0x%lx\r\n",pstOverflowInfo->tx_thread_stack_start);
        printf("tx_thread_stack_end:0x%lx\r\n",pstOverflowInfo->tx_thread_stack_end);
        if (flag) plLog(ERR, "tx_thread_stack_end:0x%lx\r\n",pstOverflowInfo->tx_thread_stack_end);
        printf("stack_start_value:0x%lx == 0xEFEFEFEFUL\r\n",pstOverflowInfo->stack_start_value);
        if (flag) plLog(ERR, "stack_start_value:0X%lX == 0xEFEFEFEFUL\r\n",pstOverflowInfo->stack_start_value);
        printf("stack_end_value:0X%lX == 0xEFEFEFEFUL\r\n",pstOverflowInfo->stack_end_value);
        if (flag) plLog(ERR, "stack_end_value:0X%lX == 0xEFEFEFEFUL\r\n",pstOverflowInfo->stack_end_value);
         
    }

    printf("--------call trace----count:%lu---------begin\r\n",info->stFunCallTrace.count);
    if (flag) plLog(ERR, "--------call trace----count:%lu---------begin\r\n",info->stFunCallTrace.count);
    if (info->stFunCallTrace.count > 0 && info->stFunCallTrace.count <= MAX_CALLBACK_CNT)
    {
        for (int i = 0; i < info->stFunCallTrace.count; i++)
        {
            printf("[%d] lr_ptr:0x%lx\r\n",i,info->stFunCallTrace.lr_ptr[i]); 
            if (flag) plLog(ERR, "[%d] lr_ptr:0x%lx\r\n",i,info->stFunCallTrace.lr_ptr[i]); 
        }
        
    }
    printf("--------call trace-------------end\r\n");
    if (flag) plLog(ERR, "--------call trace-------------end\r\n");

    printf("--------ps pending log----count:%lu---------begin\r\n",info->stPsPendingLog.count);
    if (flag) plLog(ERR, "--------ps pending log----count:%lu---------begin\r\n",info->stPsPendingLog.count);
    if (info->stPsPendingLog.count <= MAX_PENDING_LOG_CNT)
    {
        for (int i = 0; i < info->stPsPendingLog.count; i++)
        {        
            PrintInfo *pstInfo = (PrintInfo *)(info->stPsPendingLog.astLogData[i] + sizeof(print_msg_head_struct_t));
            printf("ps pending log[%d] len:%lu hashCode:0x%lX\r\n",i,info->stPsPendingLog.astLogLen[i],pstInfo->hashId);
            if (flag) plLog(ERR, "ps pending log[%d] len:%lu hashCode:0x%lX\r\n",i,info->stPsPendingLog.astLogLen[i],pstInfo->hashId);
        }
    }
    
    printf("%s endTick:%lu\r\n",__func__,osalTimeGet());
    if (flag) plLog(ERR, "%s endTick:%lu\r\n",__func__,osalTimeGet());
    
}    

void analyze_call_trace(uint8_t* stack_data,int len,uint32_t sp,uint32_t fp,uint32_t stack_start,uint32_t stack_end)
{
    if (fp > 0 &&(fp > stack_start && fp < stack_end) && (fp > sp && fp < sp + len))
    {       
       plLog(ERR, "===== Call Stack =====\n");
        int i = 0;
        while ((fp > stack_start && fp < stack_end) 
                && (fp > sp && fp < sp + len)
                && (fp & 3) == 0) 
        {
            //uint32_t lr = *(uint32_t *)fp;        // ? LR
            uint32_t lr = *(uint32_t *)(stack_data + (fp - sp));        // ? LR
            uint32_t old_fp = *(uint32_t *)(stack_data + (fp - sp) - 4); // ? 上一层 FP

            plLog(ERR, " [%d] lr:0x%08lX\n", i++, lr);

            fp = old_fp;
        }
    }    
    
}

/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void print_phy_exception_info(flash_PHY_exceptionInfo *exception_info) {
    flash_PHY_exceptionInfo *info = exception_info;
    
    printf("Exception type: %d\n", info->phyExceptInfo.type);
    plLog(ERR, "Exception type: %d\n", info->phyExceptInfo.type);
    
    printf("stack overflow flag: %d\n", info->stackOverFlowFlag);
    plLog(ERR, "stack overflow flag: %d\n", info->stackOverFlowFlag);
    
    printf("Timestamp: %lu\n", info->phyExceptInfo.timestamp);
    plLog(ERR, "Timestamp: %lu\n", info->phyExceptInfo.timestamp);
    printf("version:%s\n", info->stHeader.version);
    plLog(ERR, "version:%s\n", info->stHeader.version);
    
    print_cpu_info(&info->phyExceptInfo.info.armExceptionInfo.cpuInfo,1);
    
    print_stack_dump_info(info->phyExceptInfo.info.armExceptionInfo.cpuInfo.regs.svc_sp+BEFORE_SP_DUMP_SIZE,(u32*)info->phyExceptInfo.info.armExceptionInfo.stack_dump,STACK_DUMP_SIZE/4,1);

    info->phyExceptInfo.info.armExceptionInfo.taskName[TASK_NAME_LEN - 1] = '\0';
        plLog(ERR, "taskName:%s,tx_current_stack_start:0x%x tx_current_stack_end:0x%x\r\n",
            info->phyExceptInfo.info.armExceptionInfo.taskName,
            info->phyExceptInfo.info.armExceptionInfo.tx_current_stack_start,
            info->phyExceptInfo.info.armExceptionInfo.tx_current_stack_end);
        
    analyze_call_trace(info->phyExceptInfo.info.armExceptionInfo.stack_dump,
                        STACK_DUMP_SIZE,
                        info->phyExceptInfo.info.armExceptionInfo.cpuInfo.regs.svc_sp,
                        info->phyExceptInfo.info.armExceptionInfo.cpuInfo.regs.r11,
                        info->phyExceptInfo.info.armExceptionInfo.tx_current_stack_start,
                        info->phyExceptInfo.info.armExceptionInfo.tx_current_stack_end);

    if (info->dsp_pendingLogFlag == 1)
    {
        printf("ps pending log:\r\n %s\r\n",info->dsp_pendingLog);
        plLog(ERR, "ps pending log:\r\n %s\r\n",info->dsp_pendingLog);
    }
        
    
}    

/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void print_phy_stackOverFlow_info(flash_PHY_exceptionInfo *exception_info) {
    flash_PHY_exceptionInfo *info = exception_info;
    
    printf("stack overflow Timestamp: %lu\n", info->phyExceptInfo.timestamp);
    plLog(ERR, "stack overflow Timestamp: %lu\n", info->phyExceptInfo.timestamp);
    printf("version:%s\n", info->stHeader.version);
    plLog(ERR, "version:%s\n", info->stHeader.version); 

    printf("exception info:\r\n %s \r\n",exception_info->phyExceptInfo.info.stackExceptionInfo.stackStr);
    plLog(ERR, "exception info:\r\n %s \r\n",exception_info->phyExceptInfo.info.stackExceptionInfo.stackStr);
    
    if (info->dsp_pendingLogFlag == 1)
    {
        printf("ps pending log:\r\n %s\r\n",info->dsp_pendingLog);
        plLog(ERR, "ps pending log:\r\n %s\r\n",info->dsp_pendingLog);
    }
        
    
}    


/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/

void exception_handler_undefined(void *data)
{
    save_exception_registers(EXCEPTION_UNDEFINED_INSTRUCTION);
}

void exception_handler_prefetch_abort(void *data)
{
    save_exception_registers(EXCEPTION_PREFETCH_ABORT);
}

void exception_handler_data_abort(void *data)
{
    save_exception_registers(EXCEPTION_DATA_ABORT);
}

/***************************************************************************************
* Function:     register_exceptionCallback
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void register_exceptionCallback()

{
     Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_UNDEFINED_INT,
            exception_handler_undefined,
            0);

    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_PREFETCH_ABORT_INT,
            exception_handler_prefetch_abort,
            0);
    
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_DATA_ABORT_INT,
            exception_handler_data_abort,
            0);
}

/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void dump_flash_phy_exception_info()
{
    uint32_t index = 0;
    uint32_t exception_index;
    flash_PHY_exceptionInfo *pstExceptionInfo = &g_flash_phy_exception_info;

    printf("..................PHY.....begin.................\r\n");
    plLog(ERR, "..................PHY.....begin.................\r\n");
    
    ASSERT_ABORT(sizeof(flash_PHY_exceptionInfo) <= ZYNQ_NOR_SUBSECTOR_SIZE);
    
    qspi_flash_read(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET,pstExceptionInfo,sizeof(flash_PHY_exceptionInfo));
    if (pstExceptionInfo->stHeader.magicNumber != EXCEPTION_MAGIC_NUMBER)
    {
        printf("%s there are no exceptions,magicNumber:0x%08lx\r\n",__func__,pstExceptionInfo->stHeader.magicNumber);
        plLog(ERR, "%s there are no exceptions,magicNumber:0x%08lx\r\n",__func__,pstExceptionInfo->stHeader.magicNumber);
        return;
    }

    dumpPrintToPlLogFlag = 1;
    
    printf("DSP last exception-size:%d,exception_index:%lu--begin---\r\n",sizeof(flash_PHY_exceptionInfo),pstExceptionInfo->stHeader.exception_index);
    plLog(ERR, "DSP last exception-size:%d,exception_index:%lu--begin---\r\n",sizeof(flash_PHY_exceptionInfo),pstExceptionInfo->stHeader.exception_index);
    if (pstExceptionInfo->stackOverFlowFlag == 1)
    {
        print_phy_stackOverFlow_info(pstExceptionInfo);
    }
    else
    {
        print_phy_exception_info(pstExceptionInfo);
    }
    printf("DSP last exception---end-----\r\n");
    plLog(ERR, "DSP last exception---end-----\r\n");

    exception_index = pstExceptionInfo->stHeader.exception_index + 1;
   
    for(index = 0; index < (ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_SIZE/ZYNQ_NOR_SUBSECTOR_SIZE) -1; index++)
    {
        if (exception_index >= (ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_SIZE/ZYNQ_NOR_SUBSECTOR_SIZE))
        {
            exception_index = 1;
        }

        memset(pstExceptionInfo,0,sizeof(flash_PHY_exceptionInfo));
        qspi_flash_read(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET + exception_index * ZYNQ_NOR_SUBSECTOR_SIZE,pstExceptionInfo,sizeof(flash_PHY_exceptionInfo));

        if (pstExceptionInfo->stHeader.magicNumber == EXCEPTION_MAGIC_NUMBER)
        {           
            printf("PHY history exception---index:%lu\r\n",exception_index);
            plLog(ERR, "PHY history exception---index:%lu\r\n",exception_index);
            
            if (pstExceptionInfo->stackOverFlowFlag == 1)
            {
                print_phy_stackOverFlow_info(pstExceptionInfo);
            }
            else
            {
                print_phy_exception_info(pstExceptionInfo);
            }
            
            printf("PHY history exception---end\r\n");
            plLog(ERR, "PHY history exception---end\r\n");
            
        }

         exception_index++;
        
    }

    dumpPrintToPlLogFlag = 0;

    
    printf("..................PHY....end..................\r\n");
    plLog(ERR, "..................PHY....end..................\r\n");
    
}


/***************************************************************************************
* Function:     
*
* Parameters:                 
*
* Returns:      
* Description:  
***************************************************************************************/
void save_phy_exception_to_flash(PHY_exceptionInfo *pstPhyExceptInfo,int Flag)
{
    static flash_PHY_exceptionInfo gstExceptionInfo;
    int ret = 0;
    
    if (sizeof(flash_PHY_exceptionInfo) > ZYNQ_NOR_SUBSECTOR_SIZE)
    {
        printf("%s, flash_PHY_exceptionInfo size is error\r\n",__func__);
        return;
    }
        
    ret = qspi_flash_read(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET,&gstExceptionInfo,sizeof(flash_PHY_exceptionInfo));

    if (gstExceptionInfo.stHeader.magicNumber != EXCEPTION_MAGIC_NUMBER)
    {
    	g_flash_phy_exception_info.stHeader.exception_index = 1;
        g_flash_phy_exception_info.totalCnt = 0;
    }
    else
    {
        g_flash_phy_exception_info.stHeader.exception_index = gstExceptionInfo.stHeader.exception_index;
        g_flash_phy_exception_info.stHeader.exception_index++;
        if (g_flash_phy_exception_info.stHeader.exception_index >= (ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_SIZE/ZYNQ_NOR_SUBSECTOR_SIZE))
        {
            g_flash_phy_exception_info.stHeader.exception_index = 1;
        }
    }

    printf("%s exception_index:%lu,magicNumber:0x%lx\r\n",__func__,g_flash_phy_exception_info.stHeader.exception_index,gstExceptionInfo.stHeader.magicNumber);

    if (Flag)
    {
        printf("receive stack str:%s\r\n",pstPhyExceptInfo->info.stackExceptionInfo.stackStr);
    }

    pstPhyExceptInfo->version[DSP_VER_NAME_MAX_LEN - 1] = '\0';
    
    printf("%s receive dspVer:<%s>\r\n",__func__,pstPhyExceptInfo->version);
    if (strlen(pstPhyExceptInfo->version))
    {
        strcpy(g_flash_phy_exception_info.stHeader.version,pstPhyExceptInfo->version);
    }        
    else
    {
        if (get_l1_param()->curr_start_confirm)
        {
            unsigned short *pDspVersion = get_l1_param()->curr_start_confirm->version_number;

            snprintf(g_flash_phy_exception_info.stHeader.version,128,"%lu.%04u-%02u-%02u", ((u32)pDspVersion[1] << 16) | (u32)pDspVersion[0], pDspVersion[2], pDspVersion[3], pDspVersion[4]);
        }
        else
        {
            snprintf(g_flash_phy_exception_info.stHeader.version,128,"0000.0000-00-00");
        }
    }
    g_flash_phy_exception_info.stHeader.magicNumber = EXCEPTION_MAGIC_NUMBER;

    memcpy(&g_flash_phy_exception_info.phyExceptInfo,pstPhyExceptInfo,sizeof(PHY_exceptionInfo));
    
    g_flash_phy_exception_info.stackOverFlowFlag = Flag;

    g_flash_phy_exception_info.totalCnt++;

    ret = qspi_flash_erase(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET,sizeof(flash_PHY_exceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);
    
    ret = qspi_flash_write(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET,&g_flash_phy_exception_info,sizeof(flash_PHY_exceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);

    ret = qspi_flash_erase(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET + g_flash_phy_exception_info.stHeader.exception_index * ZYNQ_NOR_SUBSECTOR_SIZE,sizeof(flash_PHY_exceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);
    ret = qspi_flash_write(ZYNQ_NOR_FLASH_PHY_EXCEPTION_INFO_OFFSET + g_flash_phy_exception_info.stHeader.exception_index * ZYNQ_NOR_SUBSECTOR_SIZE,&g_flash_phy_exception_info,sizeof(flash_PHY_exceptionInfo));
    if(ret) printf("%s,error line:%d\r\n",__func__,__LINE__);
    
}


extern void SoftwareReset(void);

void PHY_exceptionCtrl()
{
    u32 logLen;
    static int stackOverflowFlag = 0;
    static int waitStartCnt = 0;
    
    PHY_exceptionInfo *pstPhyExptInfo = (PHY_exceptionInfo *)(ADR_HL_PHY_EXCEPTION_INFO_ADDR);

    //plLog(ERR, "ADR_HL_PHY_EXCEPTION_FLAG_ADDR value:0x%x\r\n",GET_REG(ADR_HL_PHY_EXCEPTION_FLAG_ADDR));
    
    if ((GET_REG(ADR_HL_PHY_EXCEPTION_FLAG_ADDR) != EXCEPTION_MAGIC_NUMBER)
        && (GET_REG(ADR_HL_PHY_EXCEPTION_FLAG_ADDR) != OVERFLOW_MAGIC_NUMBER)) 
    {
        return;
    }

    if (1 == gulPhyExceptionFlag)
    {
        if (stackOverflowFlag)
        {
            printf("......ERROR...phy exception stack overflow........\r\n");
            plLog(ERR, "...ERROR.....phy exception stack overflow.......\r\n");
        }
        else
        {
            printf("......ERROR...phy exception system crash........\r\n");
            plLog(ERR, "...ERROR.....phy exception system crash.......\r\n");
        }

        if (waitStartCnt++ > 6)
        {
            SoftwareReset();
        }        
        
        return;
    }

    gulPhyExceptionFlag = 1;

    if (GET_REG(ADR_HL_PHY_EXCEPTION_FLAG_ADDR) == OVERFLOW_MAGIC_NUMBER)
    {
        printf("......ERROR...phy exception stack overflow........\r\n");
        plLog(ERR, "...ERROR.....phy exception stack overflow.......\r\n");
        stackOverflowFlag = 1;
    }  
    

    logLen = save_pending_phy_log(g_flash_phy_exception_info.dsp_pendingLog,DSP_PENDING_LOG_BUFFER_LEN);
    if (logLen)
        g_flash_phy_exception_info.dsp_pendingLogFlag = 1;
    
    save_phy_exception_to_flash(pstPhyExptInfo,stackOverflowFlag);


    if (0 == stackOverflowFlag)
    {   
        print_cpu_info(&pstPhyExptInfo->info.armExceptionInfo.cpuInfo,1);        
        print_stack_dump_info(pstPhyExptInfo->info.armExceptionInfo.cpuInfo.regs.svc_sp+BEFORE_SP_DUMP_SIZE,(u32*)pstPhyExptInfo->info.armExceptionInfo.stack_dump,STACK_DUMP_SIZE/4,1);

        pstPhyExptInfo->info.armExceptionInfo.taskName[TASK_NAME_LEN - 1] = '\0';
        plLog(ERR, "taskName:%s,tx_current_stack_start:0x%x tx_current_stack_end:0x%x\r\n",
            pstPhyExptInfo->info.armExceptionInfo.taskName,
            pstPhyExptInfo->info.armExceptionInfo.tx_current_stack_start,
            pstPhyExptInfo->info.armExceptionInfo.tx_current_stack_end);
        
        analyze_call_trace(pstPhyExptInfo->info.armExceptionInfo.stack_dump,
            STACK_DUMP_SIZE,
            pstPhyExptInfo->info.armExceptionInfo.cpuInfo.regs.svc_sp,
            pstPhyExptInfo->info.armExceptionInfo.cpuInfo.regs.r11,
            pstPhyExptInfo->info.armExceptionInfo.tx_current_stack_start,
            pstPhyExptInfo->info.armExceptionInfo.tx_current_stack_end);
    }
    else
    {
        printf("exception info:\r\n %s \r\n",pstPhyExptInfo->info.stackExceptionInfo.stackStr);
        plLog(ERR, "exception info len:%d \r\n",strlen(pstPhyExptInfo->info.stackExceptionInfo.stackStr));
        plLog(ERR, "exception info:\r\n %s \r\n",pstPhyExptInfo->info.stackExceptionInfo.stackStr);
    }
    
    if (g_flash_phy_exception_info.dsp_pendingLogFlag == 1)
    {
        printf("ps pending log:\r\n %s\r\n",g_flash_phy_exception_info.dsp_pendingLog);
        plLog(ERR, "ps pending log:\r\n %s\r\n",g_flash_phy_exception_info.dsp_pendingLog);
    }    
    
    
}


