#include <stdio.h>
#include <string.h>
#include "Global_Macro.h"
#include "Global_Reg_Stru.h"
#include "rf_data_capture.h"

#ifdef ZYNQ7S

#define TPU_BASE                    (0x90100000)
#define ADDR_TPU_GPT_CFG_B6         (TPU_BASE + 0xA0C8)
#define DEBUG_CONTRL_BASE           (0x90800000)//DUMP registers
#define ADDR_DUMP_CONTROL_REGISTER  (DEBUG_CONTRL_BASE + 0x0000)
#define ADDR_DMA_WRITE_SADDR        (DEBUG_CONTRL_BASE + 0x000C)
#define ADDR_DMA_WRITE_EADDR        (DEBUG_CONTRL_BASE + 0x0010)


//DUMP MUX CONFIG bit position
#define RX_DATA_MUX    (0) //0:from RF to rxCore; 1:from ddr(test mode) to rxCore
#define TX_DATA_MUX    (1) //0:from txCore to RF; 1:from ddr to RF
#define DUMP_DATA_MUX  (2)
#define FROM_DDR_DMA_EN (1 << 0)
#define TO_DDR_DMA_EN (1 << 1)
#define FROM_DDR_EN (1 << 2)
#define TO_DDR_EN (1 << 3)
#define TO_DDR_SOURCE (1 << 8)
#define TO_DDR_2ANT (1 << 9)
#define TO_DDR_TRIGGER_MODE (1 << 10)
#define DUMP_FOR_CSOFFLINE_EN (1 << 14)
#define FROM_DDR_TRIGGER_MODE (1 << 16)
#define FROM_DDR_2ANT (1 << 17)
#define CLR_FIFO_ADDR (1 << 19)
#define READ_DMA_DONE    (1<<24)  //READ  DMA  DONE
#define WRITE_DMA_DONE   (1<<25)  //WRITE DMA  DONE


//  done:   (GET_REG(ADDR_DUMP_CONTROL_REGISTER) & (WRITE_DMA_DONE)
#if 0
typedef struct
{
    u32 SUBF_CNT : 15; // subframe counter
    u32 SUBF_IDX : 4;  // subframe index
    u32 Rsv : 11;
    u32 EDGE_TRIGGER : 1;
    u32 TIMER_REF : 1; // set 0
} TPU_GPT_CFG_DL_STRU;
#endif

int CaptureRxDataOnce(u16 subf, u16 subfNum)
{
    TPU_GPT_CFG_DL_STRU stDLTPUCfg = {0};

    /*****Set TPU search cfg parameter*********/

    stDLTPUCfg.SUBF_CNT = 0;
    stDLTPUCfg.SUBF_IDX = subf;

    stDLTPUCfg.Rsv = 0;
    stDLTPUCfg.EDGE_TRIGGER = 1;
    stDLTPUCfg.TIMER_REF = 0;
    memcpy((void *)ADDR_TPU_GPT_CFG_B6, (void *)&stDLTPUCfg, sizeof(TPU_GPT_CFG_DL_STRU));

    // cfg dump addr
    SET_REG(ADDR_DMA_WRITE_SADDR, ADDR_DUMPDATA_START);
    SET_REG(ADDR_DMA_WRITE_EADDR, (ADDR_DUMPDATA_START + 30720 * 2 /*(ant)*/ * 4 /*(sizeof(I+Q))*/ * subfNum /*(SBF)*/));

    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0xF0040000);//
    // start DMA
    // bit1:Start DMA,
    // bit3:enable Dump Controller start to capture data from RX port
    // bit8:Capture data from ADC or TX core
    // bit9:two antenna, capture data (RX_AI,RX_AQ,RX_BI,RX_BQ
    // bit10:wait for trigger.ADDR_TPU_GPT_CFG_B6
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, TO_DDR_TRIGGER_MODE | TO_DDR_2ANT | TO_DDR_SOURCE | TO_DDR_EN | TO_DDR_DMA_EN);
    return 0;
}

int PollCaptureRxDataStatus(void)
{
	if (GET_REG(ADDR_DUMP_CONTROL_REGISTER) & WRITE_DMA_DONE)
	{
		return 1; // dump completed;
	}
	return 0;
}
#endif
