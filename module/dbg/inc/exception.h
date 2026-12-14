/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _EXCEPTION_H_
#define _EXCEPTION_H_

#include   <stdio.h>
#include "tx_api.h"
#include "l1drv.h"

#define ADR_HL_PHY_EXCEPTION_FLAG_ADDR (0xFFFFFFFC)
#define SLCR_REBOOT_STATUS_ADDR 0xF8000258
#define BOOT_MAGIC_NORMAL      0x1
#define BOOT_MAGIC_SOFT_RESET  0x2


#define ADR_HL_PHY_EXCEPTION_INFO_ADDR LTEUE_DSP_RX_BASE //(0xFFFFF800)


#define  BEFORE_SP_DUMP_SIZE  (64) // < STACK_DUMP_SIZE
#define STACK_DUMP_SIZE (512)
#define TASK_NAME_LEN (32)

#define EXCEPTION_MAGIC_NUMBER  (0x5a5a5a5a)
#define OVERFLOW_MAGIC_NUMBER   (0x5b5b5b5b)

#define DSP_PENDING_LOG_BUFFER_LEN (1024)

/* 定义异常类型 */
typedef enum {
    EXCEPTION_RESET = 0,
    EXCEPTION_UNDEFINED_INSTRUCTION = 1,
    EXCEPTION_SWI = 2,
    EXCEPTION_PREFETCH_ABORT = 3,
    EXCEPTION_DATA_ABORT = 4,
    EXCEPTION_IRQ = 5,
    EXCEPTION_FIQ = 6,
    EXCEPTION_STACK_OVERFLOW = 7,
    /* 添加其他异常类型 */
    INVALID_EXCEPTION_TYPE
} ExceptionType;

/* 保存的寄存器结构 */
typedef struct {
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
    uint32_t r3;
    uint32_t r4;
    uint32_t r5;
    uint32_t r6;
    uint32_t r7;
    uint32_t r8;
    uint32_t r9;
    uint32_t r10;
    uint32_t r11;
    uint32_t r12;
    uint32_t svc_sp;
    uint32_t lr;
    uint32_t pc;
    uint32_t cpsr;
} ExceptionRegisters;

typedef struct {
    uint32_t magicNumber;       //0x5a5a5a5a
    uint32_t exception_index;
    char version[128];
}exceptionHeader_t;

/* 定义MPU相关寄存器地址 */

#define MAX_MPU_REGIONS 16

/* 定义MPU区域配置结构 */
typedef struct {
    uint32_t rbar;  /* 区域基址寄存器 */
    uint32_t rasr;  /* 区域大小和使能寄存器      bit0:en, bit1~bit :size   */
    uint32_t ctrl;    
} MpuRegion;

typedef struct {
    ExceptionRegisters regs;   /* 寄存器值 */
    uint32_t dfsr;             /* 数据异常状态寄存器 */
    uint32_t ifsr;             /* 指令异常状态寄存器 */
    uint32_t dfar;              /* 数据异常地址寄存器 */
    uint32_t ifar;              /* 指令异常地址寄存器 */
    #if defined(ZYNQ7S)
    uint32_t dacr;             /* 数据访问控制寄存器 */
    uint32_t ttbcr;            /* 页表基址控制寄存器 */
    uint32_t ttbr0;            /* 页表基址寄存器0 */
    uint32_t ttbr1;            /* 页表基址寄存器1 */
    uint32_t vbar;             /* 向量基址寄存器 */
    uint32_t cpacr;            /* 协处理器访问控制寄存器 */
    #else
    uint32_t mpu_enabled;       /* MPU启用状态 */
    uint32_t mpu_region_count;  /* MPU区域数量 */
    MpuRegion mpu_regions[MAX_MPU_REGIONS];  /* MPU区域配置 */

    /* MPU故障详细信息 */
    uint32_t mpu_fault_region;      /* 发生故障的区域号 */
    uint32_t mpu_fault_access_type; /* 访问类型 */
    uint32_t mpu_fault_permission;  /* 权限配置 */
    #endif
}cpuExceptionInfo;

#define MAX_CALLBACK_CNT    (32)
typedef struct {
    uint32_t count;
    uint32_t type[MAX_CALLBACK_CNT];
    uint32_t lr_ptr[MAX_CALLBACK_CNT];
}fun_call_trace_t;

#define MAX_THREAD_NAME_LEN (32)
typedef struct 
{
    char thread_name[MAX_THREAD_NAME_LEN];
    uint32_t thread_stack_ptr;
    uint32_t thread_stack_highest_ptr;
    uint32_t tx_thread_stack_start;
    uint32_t tx_thread_stack_end;
    uint32_t stack_start_value;
    uint32_t stack_end_value;
    
}stack_overflow_info_t;

#define MAX_PENDING_LOG_CNT    (4)
#define MAX_PENDING_LOG_LEN    (96)

typedef struct {
    uint32_t count;
    uint32_t astLogLen[MAX_PENDING_LOG_CNT];
    u8 astLogData[MAX_PENDING_LOG_CNT][MAX_PENDING_LOG_LEN];
}pending_log_info_t;



/* 异常信息结构 */
typedef struct {
    exceptionHeader_t stHeader;
    u16 type;
    u16 totalCnt;
    uint32_t timestamp;        /* 异常发生时间戳 */
    cpuExceptionInfo    cpuInfo;
    union
    {
        uint8_t stack_dump[STACK_DUMP_SIZE];   /* 栈转储 */
        stack_overflow_info_t stOverflowInfo;
        
    }stackInfo;
    fun_call_trace_t stFunCallTrace;
    pending_log_info_t stPsPendingLog;
    pending_log_info_t stDspPendingLog;
    
} ExceptionInfo;

typedef struct {
    cpuExceptionInfo    cpuInfo;
    uint8_t stack_dump[STACK_DUMP_SIZE];   /* 栈转储 */
    char taskName[TASK_NAME_LEN];
    uint32_t tx_current_stack_start;
    uint32_t tx_current_stack_end;
    uint8_t otherData[256 - 40];         /* 其它有用信息*/
}arm_exception_t;

#define STACK_OVER_FLOW_BUFFER_SIZE    (512)
typedef struct {
    char stackStr[STACK_OVER_FLOW_BUFFER_SIZE];
}stack_exception_t;


#define DSP_VER_NAME_MAX_LEN (128)
typedef struct {
    char version[DSP_VER_NAME_MAX_LEN];
    ExceptionType type;
    uint32_t timestamp;        /* 异常发生时间戳 */
    union
    {
        arm_exception_t armExceptionInfo;
        stack_exception_t stackExceptionInfo;
    }info;
} PHY_exceptionInfo;

typedef struct {
    exceptionHeader_t stHeader;
    PHY_exceptionInfo phyExceptInfo;
    uint32_t dsp_pendingLogFlag;
    u16 stackOverFlowFlag;
    u16 totalCnt;
    char dsp_pendingLog[DSP_PENDING_LOG_BUFFER_LEN];
} flash_PHY_exceptionInfo;


void save_exception_to_flash();
void exception_handler_undefined(void *data);
void exception_handler_prefetch_abort(void *data);
void exception_handler_data_abort(void *data);
void print_exception_info(ExceptionInfo *exception_info,int flag);
u16 getTotalExceptionCnt(int psFlag);

void register_exceptionCallback();
void dump_flash_exception_info();
void dump_flash_phy_exception_info();

void clear_flash_exception_info(int flag);
void clear_phy_flash_exception_info();

void PHY_exceptionCtrl();
void analyze_current_stack(uint32_t sp,uint32_t fp,TX_THREAD *tx_ptr,fun_call_trace_t *pstFunCallTrace);
void stack_overflow_saveFlash(TX_THREAD *thread_ptr);

#endif
