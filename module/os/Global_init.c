/*
 *                        _oo0oo_
 *                       o8888888o
 *                       88" . "88
 *                       (| -_- |)
 *                       0\  =  /0
 *                     ___/`---'\___
 *                   .' \\|     |// '.
 *                  / \\|||  :  |||// \
 *                 / _||||| -:- |||||- \
 *                |   | \\\  - /// |   |
 *                | \_|  ''\---/''  |_/ |
 *                \  .-\__  '-'  ___/-. /
 *              ___'. .'  /--.--\  `. .'___
 *           ."" '<  `.___\_<|>_/___.' >' "".
 *          | | :  `- \`.;`\ _ /`;.`/ - ` : | |
 *          \  \ `_.   \_ __\ /__ _/   .-` /  /
 *      =====`-.____`.___ \_____/___.-`___.-'=====
 *                        `=---='
 * 
 * 
 *      ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
 * 
 *            浣涚淇濅綉     姘镐笉瀹曟満     姘告棤BUG
 * 
 * @Copyright (C): 
 *          2022~2200, Inspur Inc
 * @FileName: 
 *          ${filename}
 * @FilePath: \Zynq_PHY\src\Global\Src\Global_Init.c
 * @Version: 
 *          1.0.0
 * @Author: 
 *          xiaojingcheng
 * @Date: 2024-07-30
 * @Description: 
 *          
 * @History: 
 *          1.Date:
 *            Author:
 *            Modification:
 * 
 */


/************************************************************************
  Copyright (C), 2006~2100, ASTRI&Innofidei Inc
  File name:
    Global_Init.c
  Author:
    Michael Cheung
  Version:
    v5.1.1.70
  Date:
    2011-08-30
  Description:
    This file contains the initialization function for DSP platform and HW registers
  Others:

  History:
    1. Date:
       Author:
       Version:
       Modification:
**************************************************************************/

/*************************************************************************
 * Include head files
 **************************************************************************/
#if 0
#include "string.h"
#include "Global_Typedef.h"
#include "Global_Func.h"
#endif
#include "string.h"
#include "Global_SOC.h"
#include "Global_Stru.h"
#include "Global_Reg_Stru.h"
#include "Global_Macro.h"
#if 0
#include "Global_Var.h"

#include "Hal.h"
#include "hal_misc.h"
#include "HL_Comm.h"
#include "UL_Common.h"
#include "DL_Common.h"
#include "Meas_RF.h"
#include "Meas_Common.h"
#include "CS_Type_Def.h"
#include "CS_Common.h"
#include "OamMeas_Dclr.h"
#include "RegTool.h"
#include "CS_FPGA_Only.h"
#include "Rtos.h"
#include "FPGA_Only_Test.h"
#define THIS_MODULE MODULE_DLMOD

#define PDSCH_INT_35_SYMBOL (1)

/*************************************************
  Function:
    void Import_RfTx_Data(void)
  Description:
    This function is used to send txdata from ddr to rf
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void Import_RfTx_Data(void)
{

    SET_BIT(ADDR_DUMP_MUX, TX_DATA_MUX); // 1:from ddr to RF

    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00000000);   // stop cmd
    SET_REG(ADDR_DMA_READ_SADDR, ADDR_DUMPDATA_START); // DDR start address
    SET_REG(ADDR_DMA_READ_EADDR, ADDR_DUMPDATA_END);   // DDR end address
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x80000000);   // tx fifo clr
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00000001);   // start dma read ant data
    Delay(100);
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00000005); // start dump ant data to rf tx port

    return;
}
/*************************************************
  Function:
    void Import_PhyRx_Data(void)
  Description:
    This function is used to send rxdata from ddr to rxcore
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void Import_PhyRx_Data(void)
{

    SET_BIT(ADDR_DUMP_MUX, RX_DATA_MUX); // debug_output -> phy core rx  2ant

    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00000000);   // stop cmd
    SET_REG(ADDR_DMA_READ_SADDR, ADDR_DUMPDATA_START); // DDR start address
    SET_REG(ADDR_DMA_READ_EADDR, ADDR_DUMPDATA_END);   // DDR end address
    SET_REG(ADDR_TX_FRAME_PERIOD, DATA_PERIOE);        // FRAME SIZE 10ms

    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x80020000); // tx fifo clr
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00020001); // start dma read ant data
    Delay(100);
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00020005); // start dump ant data to rx core port

    // DPRINTF("Import_PhyRx_Data Done!\r\n");
    // Delay(100);
    // DPRINTF("DL_TIMER :%llx GL_TIMER:%llx \r\n",GET_REG(ADDR_TPU_DL_TIMER),GET_REG(ADDR_TPU_GLB_TIMER));
    return;
}
// #if 0
// void Send_PhyRx_Data(void)
// {

//     SET_BIT(ADDR_CI_DUMP_MUX, RX_DATA_MUX); // debug_output -> phy core rx  2ant

//     SET_REG(ADDR_DUMP_CMD, 0x00000000);       // stop cmd
//     SET_REG(ADDR_DMA_READ_START, ADDR_READ_START);      // DDR start address
//     SET_REG(ADDR_DMA_READ_END, ADDR_READ_END);     // DDR end address
//     SET_REG(ADDR_TX_FRAME_PERIOD, FRAME_SIZE);     // FRAME SIZE 10ms
//     SET_REG(ADDR_DUMP_CMD, 0x80020000);       // tx fifo clr
//     SET_REG(ADDR_DUMP_CMD, 0x00020001);       // start dma read ant data
//     delay(100);
//     SET_REG(ADDR_DUMP_CMD, 0x00020005);       // start dump ant data to rx core port
//     while(!(GET_REG(ADDR_DUMP_CMD)&READ_DMA_DONE)); //wait write data to write end address
//     SET_REG(ADDR_DUMP_CMD, DUMP_ALL_CLR);       // stop cmd

//     return;
// }
// #endif
/*************************************************
  Function:
    void Export_RfRx_Data(void)
  Description:
    This function is used to capturu rxdata from ddr(rf to rxcore backup in ddr)
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void Export_RfRx_Data(char ant_num) // ant_num =1,2
{
    CLR_BIT(ADDR_DUMP_MUX, DUMP_DATA_MUX); // JESD RX data -> debug input

    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00000000);                              // stop cmd
    SET_REG(ADDR_DMA_WRITE_SADDR, ADDR_DUMPDATA_START);                           // DDR start address
    SET_REG(ADDR_DMA_WRITE_EADDR, ADDR_DUMPDATA_END);                             // DDR end address
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, (ant_num = 1) ? 0x40000100 : 0x80000300); // rx fifo clr
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, (ant_num = 1) ? 0x00000102 : 0x00000302); // start dma write ant data
    Delay(30);
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, (ant_num = 1) ? 0x0000010A : 0x0000030A); // start jesd ant data to buf

#if !DSPONLY_VC_PLATFORM
    Xil_DCacheFlush();
    Xil_DCacheInvalidate();
#endif

    return;
}

/*************************************************
  Function:
    void Export_PhyTx_Data(void)
  Description:
    This function is used to capturu txdata from ddr(txcore to rf backup in ddr)
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void Export_PhyTx_Data(void)
{
    memset((void *)(ADDR_DUMPDATA_START - 0x10), 1, 1024);
    SET_BIT(ADDR_DUMP_MUX, DUMP_DATA_MUX); //  PHYTX data -> debug controller

    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00000000);    // stop cmd
    SET_REG(ADDR_DMA_WRITE_SADDR, ADDR_DUMPDATA_START); // DDR start address
    SET_REG(ADDR_DMA_WRITE_EADDR, ADDR_DUMPDATA_END);   // DDR end address
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x80000100);    // tx fifo clr
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x00000102);    // start dma write ant data
    Delay(30);
    SET_REG(ADDR_DUMP_CONTROL_REGISTER, 0x0000010A); // start tx port data to buf

#if !DSPONLY_VC_PLATFORM
    // Xil_DCacheFlush();
#endif

    // Delay(100);
    // DPRINTF("DL_TIMER :%llx GL_TIMER:%llx \r\n",GET_REG(ADDR_TPU_DL_TIMER),GET_REG(ADDR_TPU_GLB_TIMER));

    return;
}

/*************************************************
  Function:
    void SetDataSource(void)
  Description:
    This function is used to select whether the DL data come from (DDR/RF)
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void SetDataSource(void)
{
#if (DATA_SOURCE_MODE == DATA_SOURCE_RF)
    CLR_BIT(ADDR_DUMP_MUX, RX_DATA_MUX); // RX: from RF to rxCore
    CLR_BIT(ADDR_DUMP_MUX, TX_DATA_MUX); // TX: from txCore to RF
#else
    SET_BIT(ADDR_DUMP_MUX, RX_DATA_MUX); // RX: from ddr to rxCore
    SET_BIT(ADDR_DUMP_MUX, TX_DATA_MUX); // TX: from ddr to RF
#endif

    SET_REG(ADDR_TPU_SYNC_MODE, FRAME_SYNC_MODE);
}

#define ADDR_RF_ADC_DAC_POWER_CONTROL ((RF_BASE_ADDR + (0x97 << 2)) >> (1 - ADDR_BUNDLE_SIZE))
#define ADDR_RF_SOFT_RESET ((RF_BASE_ADDR + (0x8F << 2)) >> (1 - ADDR_BUNDLE_SIZE))
/* SPI triger */
#define ADDR_RF_SPI_RADDR ((RF_BASE_ADDR + (0x80 << 2)) >> (1 - ADDR_BUNDLE_SIZE))
#define ADDR_RF_SPI_RDATA ((RF_BASE_ADDR + (0x81 << 2)) >> (1 - ADDR_BUNDLE_SIZE))
#define ADDR_RF_SPI_READ_EN ((RF_BASE_ADDR + (0x81 << 2)) >> (1 - ADDR_BUNDLE_SIZE))
#define ADDR_RF_SPI_WADDR ((RF_BASE_ADDR + (0x82 << 2)) >> (1 - ADDR_BUNDLE_SIZE))
#define ADDR_RF_SPI_WTRIGR ((RF_BASE_ADDR + (0x83 << 2)) >> (1 - ADDR_BUNDLE_SIZE))

/*!
 * @brief 
 */
void RF_Init()
{
    // set to rx default

    gstDspGlobalCfgInfo.u32UEType = UE_TYPE_P4A_ADI_BringUp_1F1T;
    gu16PlatformType = RF_PLATFORM_P4A_RF_ADI_BringUp_1F1T;
    gu32CarrierFrequencyKhz = 1000000;
    gu16AFCCtrlWord = 0x7bf;

    gu16RFTransceiverType = LTE_RF_TRANSCEIVER_ADI;
    // gstHlRfCalibrationPara.stRFCalibrationPara
    memset((void *)&gstHlRfCalibrationPara, 0, sizeof(gstHlRfCalibrationPara));

    DSP_RF_Initial(&gstHlRfCalibrationPara);
    RF_Driver_Delay(RF_ADI_INITIAL_DELAY);

    DSP_RF_TOOLS_SET_RX_Gain(0x25);
    // RF_Driver_Delay(RF_ADI_INITIAL_DELAY);
    xil_printf("Set RF default RX gain: %d ! \r\n", 0x25);

    DSP_RF_Soft_Set_Freq_with_PhysicalFreq(gu32CarrierFrequencyKhz * 1000);
    // RF_Driver_Delay(RF_ADI_INITIAL_DELAY);
    xil_printf("Set RF default Freq: %d Mhz! \r\n", 2600);

    // DSP_RF_Soft_Set_Freq(38900);//2.6Ghz Band38

    DSP_RF_Soft_Set_AFC(gu16AFCCtrlWord);
    xil_printf("Set RF default AFC: %d hz! \r\n", gu16AFCCtrlWord);

    // DSP_RF_Ctrl_State_Rx(0, srRFTRTiming);
    TDD_Set_Rx_State(ADI_ENSM_TDDRX);

    xil_printf("Set RF to RX default! \r\n");

    // Export_RfRx_Data(2);
}
#endif







void PHYRX_INIT_CFG_Proc(PHYRX_INIT_CFG_STRU* pstPhyRxInitCfg)
{
    pstPhyRxInitCfg->PDCCH_OK_OS = PDCCH_OK_OS_DEFAULT;
    pstPhyRxInitCfg->PDSCH_OK_OS = PDSCH_OK_OS_DEFAULT;

    pstPhyRxInitCfg->MAX_CAPACITY = 0x1FFF;

    pstPhyRxInitCfg->TURBO_EARLY_TERMINATE = 1;
    pstPhyRxInitCfg->TURBO_POWER_SAVE = 1;
    pstPhyRxInitCfg->HARQ_LB_BURST_LEN = 0;

    pstPhyRxInitCfg->DS_X1 = X1_SEQ_AFTER_1600;

    pstPhyRxInitCfg->ACL_LB_ARB_TO_SZ = 0;
    pstPhyRxInitCfg->ACL_LB_ARB_SR_EN = 0;

    pstPhyRxInitCfg->RX_COARSE_GATED_CLK_EN = 1;


    pstPhyRxInitCfg->RXFFT_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->RXPP_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->RAWRX_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->FCE_ACC_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->TCE_ACC_GATED_CLK_ENABLE = 0;
    pstPhyRxInitCfg->RXNV_GATED_CLK_ENABLE = 0;
    pstPhyRxInitCfg->CH_CAPACITY_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->DMUX_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->RXSP_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->PHICH_GATED_CLK_ENABLE = 0;
    pstPhyRxInitCfg->LLR_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->CFI_DETECT_GATED_CLK_ENABLE = 0;
    pstPhyRxInitCfg->PBCH_ACC_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->PDCCH_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->PDSCH_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->PDSCH_HARQ_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->TRUBO_DEC_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->RSSI_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->ML_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->CRS_FCE_BUF_GATED_CLK_ENABLE = 1;

    pstPhyRxInitCfg->PDCCH_CLK_GATING = 0xfff;
    pstPhyRxInitCfg->PBCH_CLK_GATING_EN = 3;
    pstPhyRxInitCfg->FCE_COEF_ACC_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->TCE_COEF_ACC_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->PDSCH_CLK_GATING_EN = 3;
    pstPhyRxInitCfg->RSSI_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->NV_FINE_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->ACL_LB_ARB_FINE_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->CCE_FINE_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->CELLRS_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->UERS_GATED_CLK_ENABLE = 1;
    pstPhyRxInitCfg->PHICH_FINE_GATED_CLK_ENABLE = 0;
    pstPhyRxInitCfg->DEMUX_FINE_CLK_GATING_EN = 3;
    pstPhyRxInitCfg->LLR_FINE_CLK_GATING_EN = 7;

    pstPhyRxInitCfg->PP_FINE_CLK_GATING_EN = 0xfff;
    pstPhyRxInitCfg->SP_FINE_CLK_GATING_EN = 0xff;
    pstPhyRxInitCfg->RAM_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->CFI_DETECT_FINE_CLK_GATING_EN = 1;
    pstPhyRxInitCfg->CRS_FCE_BUF_CLK_GATING_EN = 1;


    pstPhyRxInitCfg->PRESYNC_INTR_OS = 0x3370;
    pstPhyRxInitCfg->PRESYNC_DONE_OS = 0x0890;

    return;
}// end of "PHYRX_INIT_CFG_Proc()"

void PHYTX_INIT_CFG_Proc(PHYTX_INIT_CFG_STRU *pstPhyTxInitCfg)
{
    pstPhyTxInitCfg->PUSCH_SCR_OS = 0x6205;
    pstPhyTxInitCfg->PUCCH_SCR_OS = 0x690D;

    pstPhyTxInitCfg->PREAM03_OS = 0x0F0D;
    pstPhyTxInitCfg->PREAM4_OS = 0x4E7D;

    pstPhyTxInitCfg->TX_SHADOW_OS = 0x1920;
    pstPhyTxInitCfg->DFT_LATENCY = 0x07C7;

    pstPhyTxInitCfg->AN_LATCH_OS = 0x0011; //0x19C0;  // 3symb
    pstPhyTxInitCfg->TA_SAMPLE_OS = 0x0000; //0x2250; // 4symb

    pstPhyTxInitCfg->SRS_SCR_OS = 0;

    pstPhyTxInitCfg->PUSCH_ENCODER_GCLK_EN = 1;
    pstPhyTxInitCfg->PUSCH_CH_INTRLVR_WRT_GCLK_EN = 1;
    pstPhyTxInitCfg->PUSCH_CH_INTRLVR_RD_GCLK_EN = 1;
    pstPhyTxInitCfg->PUSCH_SCRAMBLER_GCLK_EN = 1;
    pstPhyTxInitCfg->PUSCH_DFT_GCLK_EN = 1;
    pstPhyTxInitCfg->PUSCH_DMRS_GEN_GCLK_EN = 1;
    pstPhyTxInitCfg->PREAMBLE_GEN_GCLK_EN = 1;
    pstPhyTxInitCfg->ACK_NACK_GEN_GCLK_EN = 1;
    pstPhyTxInitCfg->PUCCH_MOD_SPREAD_GCLK_EN = 1;
    pstPhyTxInitCfg->SRS_GEN_GCLK_EN = 0;
    pstPhyTxInitCfg->RSE_MAPPER_WRT_GCLK_EN = 1;
    pstPhyTxInitCfg->RSE_MAPPER_RD_GCLK_EN = 1;
    pstPhyTxInitCfg->IFFT_GDC_GCLK_EN = 1;

    pstPhyTxInitCfg->PUSCH_ENCODER_DMA_START_CHK_OS = 0x2AD0;
    pstPhyTxInitCfg->PUSCH_ENCODER_DMA_END_CHK_OS = 0x3360;
    pstPhyTxInitCfg->CH_INTRLVR_WRT_END_OS = 0x19ED;
    pstPhyTxInitCfg->CH_INTRLVR_RD_PERIOD = 0x71D2;
}







/*************************************************
  Function:
    void Miscellaneous_Register_Init(void)
  Description:
    This function is used to reset the HW
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void Miscellaneous_Register_Init(void)
{
    /* MR_8774 jiayajun 20130627 begin */
    // SET_REG(ADDR_PMU_COLD_WARM_RESET_INIDICATOR_TO_TPU,0);
    /* MR_8774 jiayajun 20130627 end */
#if 1
    volatile Uint32 u32Reg;
    u32Reg = 0x0;
    /*RX Software Reset閿涙瓬itmap:
    0-RX_SYS_RST(ALL),1-RX_RRSB_RST,2-RX_NVE_RST,3-RX_FCA_RST,
    4-RX_TCA_RST,5-RX_CCE_RST,6-RX_PBCH_RST,7-RX_CFI_RST,
    8-RX_PDCCH_RST,9-RX_PDSCH_HARQ_RST,10-RX_PDSCH_DEC_RST,11-RX_PDSCH_MEMIF_RST,
    12-RX_CFG_RST,13-RX_RSSI_RST,14-RSV,15-RSV,
    16-RX_G_PDSCH_DEC_RST,17-RX_ACL_LB_ARB_RST,18~31-RSV*/
    u32Reg = GET_REG(ADDR_RX_SFT_RESET);
    u32Reg |= 0x3FFFL; // reset active
    SET_REG(ADDR_RX_SFT_RESET, u32Reg);
    asm volatile("nop");
    u32Reg = 0x0; // disable
    SET_REG(ADDR_RX_SFT_RESET, u32Reg);

    /*TX Software Reset閿涙瓬itmap:
    0-TX_SFT_RST(ALL),1-TX_SFT_NOCFG_RST,2-TX_SFT_ENCODER_RST,3~31-RSV*/
    u32Reg = GET_REG(ADDR_TX_SFT_RESET);
    u32Reg |= 0x1;
    SET_REG(ADDR_TX_SFT_RESET, u32Reg);
    asm volatile("nop");
    u32Reg = 0x0;
    SET_REG(ADDR_TX_SFT_RESET, u32Reg);

    /*CS Software Reset閿涙瓬itmap:
    0-CS_SYS_RST(ALL),1-CS_PSS_RST,2-CS_SSS_RST,3-CS_RS_RST,
    4-CS_PBCH_RST,5-CS_PBCH_RST,6-AGC_RST,7-DUMP_RST,8~31-RSV*/
    u32Reg = GET_REG(ADDR_CS_SFT_RESET);
    u32Reg |= 0xFF;
    SET_REG(ADDR_CS_SFT_RESET, u32Reg);
    asm volatile("nop");
    u32Reg = 0x0;
    SET_REG(ADDR_CS_SFT_RESET, u32Reg);

    /*LTE subsystem top module software reset:
    0-DEBUG_RST,1-RSV,2-RF_CFG_RST,3-RF_CTRL_RST,
    4-RF_RX_RST,5-RF_TX_RST,6-RF_RST,7-RSV,
    8-TPU_RST,31-LTE_ALL_RST*/
    u32Reg = GET_REG(ADDR_TOP_SFT_RESET);
    u32Reg |= 0x8000017DL;
    SET_REG(ADDR_TOP_SFT_RESET, u32Reg);
    asm volatile("nop");
    u32Reg = 0x0;
    SET_REG(ADDR_TOP_SFT_RESET, u32Reg);

    /* CPU_IF soft-reset,0-CPI_IF_RST*/
    SET_REG(ADDR_CPU_IF_SFT_RESET, 0x1);
    asm volatile("nop");
    SET_REG(ADDR_CPU_IF_SFT_RESET, 0); // CPU IF REST
#endif
    /*phy clk enable*/
    SET_REG(ADDR_RX_CLK_CFG, 0x1);
    SET_REG(ADDR_TX_CLK_CFG, 0x1);
    SET_REG(ADDR_CS_CLK_CFG, 0x1);
    SET_REG(ADDR_RF_CLK_CFG, 0x1);
    SET_REG(ADDR_LTE_TOP_CLK_CFG, 0xFFFFFFFF);
    SET_REG(ADDR_LTE_CLK_DIVCOEF, 0x0);

} // end of "Miscellaneous_Register_Init()"

/*!
 * @brief 
 */
/**
 * @name: 
 * @brief: 
 * @return {*}
 */
/**
 * @name: &{}
 * @brief: 
 * @return {*}
 */
void DSP_HW_Interface_Default_Set()
{
    //<DSP_HW_Interface_SON> 4.5 Miscellaneous
    Miscellaneous_Register_Init();

    //<DSP_HW_Interface_SON> 4.1
    RX_RG_CFG_STRU stRxRgCfg = {0};
    stRxRgCfg.PHYRX_INIT_CFG = ENABLE;
    stRxRgCfg.UE_SPEC_CFG = ENABLE;
    stRxRgCfg.PCFICH_CFG = DISABLE;
    stRxRgCfg.PHY_CH_CFG = ENABLE;
    stRxRgCfg.PDCCH_CFG = DISABLE;
    stRxRgCfg.PHICH_CFG = DISABLE;
    stRxRgCfg.RX_AGC_CFG = DISABLE;
    stRxRgCfg.POST_CS_CFG = DISABLE;
    memcpy((void *)ADDR_RX_RG_CFG, &stRxRgCfg, sizeof(RX_RG_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_RX_RG_CFG, GET_REG(ADDR_RX_RG_CFG));

    TX_RG_CFG_STRU stTxRgCfg = {0};
    stTxRgCfg.PHYTX_INIT_CFG = ENABLE;
    stTxRgCfg.PRACH_CFG = DISABLE;
    stTxRgCfg.PUCCH_CFG = DISABLE;
    stTxRgCfg.PUSCH_CFG = DISABLE;
    stTxRgCfg.UCI_CFG = DISABLE;
    stTxRgCfg.SRS_CFG = DISABLE;
    stTxRgCfg.UL_PWR_CFG = DISABLE;
    stTxRgCfg.POST_CS_CFG = DISABLE; // not use
    stTxRgCfg.TPU_CFG = ENABLE;
    stTxRgCfg.RF_TX_FLT_DFC_REG_UPDATE_EN = DISABLE; ////閿涚噦绱甸敍锟�
    memcpy((void *)ADDR_TX_RG_CFG, &stTxRgCfg, sizeof(TX_RG_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_TX_RG_CFG, GET_REG(ADDR_TX_RG_CFG));

    RX_TC_CFG_STRU stRxTcCfg = {0};
    stRxTcCfg.PDSCH_CFG = DISABLE;
    stRxTcCfg.GRNTI_CFG = DISABLE;
    memcpy((void *)ADDR_RX_TC_CFG, (void *)&stRxTcCfg, sizeof(RX_TC_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_RX_TC_CFG, GET_REG(ADDR_RX_TC_CFG));

    TX_TC_CFG_STRU stTxTcCfg = {0};
    stTxTcCfg.UL_TIME_ADJUST_CFG = DISABLE;
    memcpy((void *)ADDR_TX_TC_CFG, (void *)&stTxTcCfg, sizeof(TX_TC_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_TX_TC_CFG, GET_REG(ADDR_TX_TC_CFG));

    RX_RF_CFG_STRU stRxRfCfg = {0};
    stRxRfCfg.TCE_COEF_CFG = DISABLE;
    stRxRfCfg.ECH_NV_CFG = DISABLE;
    stRxRfCfg.CQIPMIRI_NV_CFG = DISABLE;
    stRxRfCfg.FCE_COEF_CFG = DISABLE;
    stRxRfCfg.TCE_COEF_UE_CFG = DISABLE;
    memcpy((void *)ADDR_RX_RF_CFG, (void *)&stRxRfCfg, sizeof(RX_RF_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_RX_RF_CFG, GET_REG(ADDR_RX_RF_CFG));

    TX_RF_CFG_STRU stTxRfCfg = {0};
    stTxRfCfg.TX_COMM_CFG = DISABLE;
    memcpy((void *)ADDR_TX_RF_CFG, (void *)&stTxRfCfg, sizeof(TX_RF_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_TX_RF_CFG, GET_REG(ADDR_TX_RF_CFG));

    //<DSP_HW_Interface_SON> 4.2
    PHYRX_INIT_CFG_STRU stPhyRxInitCfg = {0};
    PHYRX_INIT_CFG_Proc(&stPhyRxInitCfg);
    memcpy((void *)ADDR_PHYRX_INIT_CFG, (void *)&stPhyRxInitCfg, sizeof(PHYRX_INIT_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_PHYRX_INIT_CFG, GET_REG(ADDR_PHYRX_INIT_CFG));

    PHYTX_INIT_CFG_STRU stPhyTxInitCfg = {0};
    PHYTX_INIT_CFG_Proc(&stPhyTxInitCfg);
    memcpy((void *)ADDR_PHYTX_INIT_CFG, (void *)&stPhyTxInitCfg, sizeof(PHYTX_INIT_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_PHYTX_INIT_CFG, GET_REG(ADDR_PHYTX_INIT_CFG));

    UE_SPEC_CFG_STRU stUeSpecCfg = {0};
    stUeSpecCfg.UE_RX_ANTE = 0b11;
    stUeSpecCfg.LTE_SON_SEL = 1;
    memcpy((void *)ADDR_UE_SPEC_CFG, (void *)&stUeSpecCfg, sizeof(UE_SPEC_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_UE_SPEC_CFG, GET_REG(ADDR_UE_SPEC_CFG));

    TX_TA_CFG_STRU stTxTaCfg = {0};
    stTxTaCfg.UL_TIM_OS = 0;
    stTxTaCfg.TA_METHOD = 1;
    memcpy((void *)ADDR_UL_TA_CFG, (void *)&stTxTaCfg, sizeof(TX_TA_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_UL_TA_CFG, GET_REG(ADDR_UL_TA_CFG));

    TX_DL_TIMING_STRU stDlTiming = {0};
    stDlTiming.DL_TIME_DELTA = 0;
    memcpy((void *)ADDR_TX_DL_TIMING_CFG, (void *)&stDlTiming, sizeof(TX_DL_TIMING_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_TX_DL_TIMING_CFG, GET_REG(ADDR_TX_DL_TIMING_CFG));

    RX_COMM_CFG_STRU stRxCommCfg = {0};
    stRxCommCfg.DL_BW = 100; // rb
    // stRxCommCfg.CP_SHIFT = 144 / 8;
    stRxCommCfg.CP_SHIFT = 18;
    stRxCommCfg.SPEC_FLAG = 0;
    stRxCommCfg.PBCH_SS_SC = (Uint32)(-5 - 31 + 6 * 100);
    stRxCommCfg.SFN = 0;
    stRxCommCfg.DS_X1 = 0x0A9A45E4;
    stRxCommCfg.CENTER_RB_START = 47;
    stRxCommCfg.CENTER_RB_LEN = 6;
    stRxCommCfg.FFT_SIZE = 1;
    stRxCommCfg.FFT_SCALAR = 0;
    memcpy((void *)ADDR_RX_COMM_CFG, (void *)&stRxCommCfg, sizeof(RX_COMM_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_RX_COMM_CFG, GET_REG(ADDR_RX_COMM_CFG));

    Uint32 u32RbScale_20M[25] = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,
                                 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,
                                 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,
                                 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
    TX_COMM_CFG_STRU stTxCommCfg;
    stTxCommCfg.UL_BW = 1200; // sc
    stTxCommCfg.SFN = 0;
    stTxCommCfg.UL_DL_CFG = 0;
    stTxCommCfg.CP_LEN = 0;
    stTxCommCfg.DIVISION_MODE = 0;
    memcpy((void *)&(stTxCommCfg.RB_SCALE[0]), &u32RbScale_20M[0], sizeof(u32RbScale_20M));
    memcpy((void *)ADDR_TX_COMM_CFG, (void *)&stTxCommCfg, sizeof(TX_COMM_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_TX_COMM_CFG, GET_REG(ADDR_TX_COMM_CFG));

    PHY_CH_CFG_STRU stPhyCHCfg = {0};
    stPhyCHCfg.TRANS_MODE = 3;
    stPhyCHCfg.ENB_TX_ANT_NUM = 2;
    memcpy((void *)ADDR_PHY_CH_CFG, (void *)&stPhyCHCfg, sizeof(PHY_CH_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_PHY_CH_CFG, GET_REG(ADDR_PHY_CH_CFG));

    TX_REG_UPDATE_STRU stTxRegUpdate = {0};
    stTxRegUpdate.FORCE_EN = 0;
    memcpy((void *)ADDR_TX_REG_UPDATE_CFG, (void *)&stTxRegUpdate, sizeof(TX_REG_UPDATE_STRU));

    RX_REG_UPDATE_STRU stRxRegUpdate = {0};
    stRxRegUpdate.FORCE_EN = 0;
    memcpy((void *)ADDR_RX_REG_UPDATE_CFG, (void *)&stRxRegUpdate, sizeof(RX_REG_UPDATE_STRU));

    DL_SUBF_CFG_STRU stDlSubfCfg = {0};
    stDlSubfCfg.SUBF_TYPE = 0;
    stDlSubfCfg.DWPTS_LEN = 0b0100;
    stDlSubfCfg.RS_SYM_BM = 0b1111;
    stDlSubfCfg.SUBF_FLAG01 = 0;
    stDlSubfCfg.SUBF_FLAG23 = 0;
    stDlSubfCfg.CCH_WHITENING_EN = DISABLE;
    stDlSubfCfg.CCH_SUBF_FLAG01 = 0b11;
    stDlSubfCfg.CCH_SUBF_FLAG23 = 0b11;
    stDlSubfCfg.CELL_RS_SD[0] = 0x60DEE577;
    stDlSubfCfg.CELL_RS_SD[1] = 0x60BDEF88;
    stDlSubfCfg.CELL_RS_SD[2] = 0x60AAAC2E;
    stDlSubfCfg.CELL_RS_SD[3] = 0x17F3AB72;
    stDlSubfCfg.CELL_RS_SD[4] = 0;
    stDlSubfCfg.CELL_RS_SD[3] = 0;
    memcpy((void *)ADDR_DL_SUBF_CFG, (void *)&stDlSubfCfg, sizeof(DL_SUBF_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_DL_SUBF_CFG, GET_REG(ADDR_DL_SUBF_CFG));

    POST_CS_CFG_STRU stPostCsCfg = {0};
    stPostCsCfg.CELL_ID_MOD6 = 0;
    stPostCsCfg.CP_LEN = 0;
    stPostCsCfg.DIVISION_MODE = 0;
    memcpy((void *)ADDR_POST_CS_CFG, (void *)&stPostCsCfg, sizeof(POST_CS_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_POST_CS_CFG, GET_REG(ADDR_POST_CS_CFG));

    CAPACITY_CAL_CFG_STRU stCapacityCalCfg = {0};
    stCapacityCalCfg.SUBBAND_SIZE = 4;
    stCapacityCalCfg.PMIRI_REPORT_EN = DISABLE;
    stCapacityCalCfg.SUBBAND_NUM = 25;
    stCapacityCalCfg.IRC_EN = DISABLE;
    memcpy((void *)ADDR_CAPACITY_CAL_CFG, (void *)&stCapacityCalCfg, sizeof(CAPACITY_CAL_CFG_STRU));

    RX_ENABLE_CFG_STRU stRxEnableCfg = {0};
    stRxEnableCfg.RSSI_PWR_EN = DISABLE;
    stRxEnableCfg.NV_EN = DISABLE;
    stRxEnableCfg.CAPACITY_EN = DISABLE;
    stRxEnableCfg.CELL_RS_EN = DISABLE;
    stRxEnableCfg.FREQ_COR_EN = DISABLE;
    stRxEnableCfg.TIME_COR_EN = DISABLE;
    stRxEnableCfg.UE_RS_EN = DISABLE;
    stRxEnableCfg.CN_CRS_EST_EN = DISABLE;
    stRxEnableCfg.CN_DMRS_EST_EN = DISABLE;
    memcpy((void *)ADDR_RX_ENABLE_CFG, (void *)&stRxEnableCfg, sizeof(RX_ENABLE_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_RX_ENABLE_CFG, GET_REG(ADDR_RX_ENABLE_CFG));

    PUSCH_CFG_STRU stPUSCHCfg = {0};
    stPUSCHCfg.SWAP_SWITCH = 0x1;
    memcpy((void *)ADDR_PUSCH_CFG, (void *)&stPUSCHCfg, sizeof(PUSCH_CFG_STRU));
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_PUSCH_CFG, GET_REG(ADDR_PUSCH_CFG));

    //<DSP_HW_Interface_SON> 4.3 CS
    // CS_Init();

    //<DSP_HW_Interface_SON> 4.4 Interface register
    // PDSCH_DATA_ENDIAN,[1:0]:Endian select for header,[3:2]:Endian select for payload.
    SET_REG(ADDR_IF_INIT_CFG, 0b0000);
    // DPRINTF("0x%llX 0x%x \r\n", ADDR_IF_INIT_CFG, GET_REG(ADDR_IF_INIT_CFG));

    //<DSP_HW_Interface_SON> 4.6 TPU
#if 1
    // shoule align/reset dl&gl in normal mode
    SET_REG(ADDR_TPU_SWRSTN, 0x7);
    SET_REG(ADDR_TPU_SWRSTN, 0x0);
#endif
    // SET_REG(ADDR_PHY_RX_SWITCH_REG0, 0x40000003L);  //RX on
    // SET_REG(ADDR_TPU_VLD_GEN_CFG, 0x4);// enable timing adjustment in external mode
    SET_REG(ADDR_TPU_MISC_0_CFG, 0b0); // default,

    // RX timing adjust compared with reference timer
    SET_REG(TPU_RX_ADJUST_CFG, 0); // Default value:0x00

    // Hardware load RX_ADJUST_CFG time, ranged in [0:30719],
    SET_REG(TPU_RX_ADJUST_TIMER, 0x55c0); // Default time is at subframe boundray postpone about 10-symbols tim
    // SET_REG(TPU_RX_ADJUST_TIMER, 0);

    // Fixed offset between reference timer based subframe boundary and REF_TIMER_SF_INT.
    SET_REG(TPU_REFTIMER_INT_OS, 0); // Default value:0x00
    //<DSP_HW_Interface_SON> 4.7 RF
#if 1
    // SET_REG(ADDR_RF_SPI_CLK_DIV, 0x00100010);  //hangang

    // SET_REG(ADDR_PHY_TX_SWITCH_REG0, 0x0000);
    // SET_REG(ADDR_PHY_RX_SWITCH_REG0, 0x0000);
    // SET_REG(ADDR_PHY_TX_SWITCH_REG1, 0x0000);
    // SET_REG(ADDR_PHY_RX_SWITCH_REG1, 0x0000);
    // SET_REG(ADDR_PHY_TX_SWITCH_REG2, 0x0000);
    // SET_REG(ADDR_PHY_RX_SWITCH_REG2, 0x0000);
    // SET_REG(ADDR_PHY_TX_SWITCH_REG3, 0x0000);
    // SET_REG(ADDR_PHY_RX_SWITCH_REG3, 0x0000);

    // SET_REG(ADDR_RF_CLK_GATE_CTRL, 0x38); // RF clock gating enable,0x38
    // Delay(RF_ADI_INITIAL_DELAY);
    // xil_printf("0x%llX 0x%x \r\n", ADDR_RF_CLK_GATE_CTRL, GET_REG(ADDR_RF_CLK_GATE_CTRL));
#if 0

    SET_REG(ADDR_DATA_INTERFACE_CTRL, 0x20002183);
    // Delay(RF_ADI_INITIAL_DELAY);
    // xil_printf("0x%llX 0x%x \r\n", ADDR_DATA_INTERFACE_CTRL, GET_REG(ADDR_DATA_INTERFACE_CTRL));
#endif

    // SET_REG(ADDR_IQ_MODE_CTRL, 0x102);
    //  Delay(RF_ADI_INITIAL_DELAY);
    //  xil_printf("0x%llX 0x%x \r\n", ADDR_IQ_MODE_CTRL, GET_REG(ADDR_IQ_MODE_CTRL));
    //   IQ balance ,note by xujingquan, take care
    // SET_REG(ADDR_IQ_BALANCE_CTRL, 0x7); // P4A register bypass
    //  Delay(RF_ADI_INITIAL_DELAY);
    // xil_printf("0x%llX 0x%x \r\n", ADDR_IQ_BALANCE_CTRL, GET_REG(ADDR_IQ_BALANCE_CTRL));
#endif
    //<DSP_HW_Interface_SON> 4.8 Dump

    //<DSP_HW_Interface_SON> 4.9 Error handle
    SET_REG(ADDR_TX_ERROR_CFG, 0x7F);
    // xil_printf("0x%llX 0x%x \r\n", ADDR_TX_ERROR_CFG, GET_REG(ADDR_TX_ERROR_CFG));
    SET_REG(ADDR_RX_ERROR_CFG, 0xC0000002);
    // xil_printf("0x%llX 0x%x \r\n", ADDR_RX_ERROR_CFG, GET_REG(ADDR_RX_ERROR_CFG));
}
/*************************************************
  Function:
    void FPGA_Initial(void)
  Description:
    This function is used to initialize the RX/TX HW parameters
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void FPGA_Initial(void)
{

    //DSP_HW_Interface_Default_Set();
    Miscellaneous_Register_Init();
    CLR_BIT(0x90a08000, 0); // RX: from RF to rxCore
	CLR_BIT(0x90a08000, 1); // TX: from txCore to RF
	SET_REG(0x90100028, 1);
#if 0
    RF_Init();
#endif
} // end of "FPGA_Initial()"

#if 0
/*************************************************
  Function:
    void Interrupt_Initial(void)
  Description:
    This function is used to do interrupt-related initialization
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void malloc_tst(const char *func, const Uint32 line)
{
    void *buff = malloc(4);
    DPRINTF("func:%s %d addr:0x%x\r\n", func, line, (unsigned int)buff);
}

///
///

/*!
 * @brief
 * @param
 */
void Interrupt_Initial(void)
{
#ifdef OSAL_USED
    // Dump Interrupt
    // OSALIsrCreate(121, (void *)DumpPost_Interrupt, NULL_PTR, NULL_PTR);
    // OSALIsrEnable(121);

    // Cell Search Interrupt
    OSALIsrCreate(122, (void *)Cell_Search_Interrupt, NULL_PTR, NULL_PTR);
    OSALIsrEnable(122);

    // PDSCH Ready Interrupt
    OSALIsrCreate(123, (void *)PDSCH_Ready_Interrupt, NULL_PTR, NULL_PTR);
    OSALIsrEnable(123);

    // PDCCH Ready Interrupt
    OSALIsrCreate(124, (void *)PDCCH_Ready_Interrupt, NULL_PTR, NULL_PTR);
    OSALIsrEnable(124);

    // PreSync Ready Interrupt
    OSALIsrCreate(125, (void *)PreSync_Ready_Interrupt, NULL_PTR, NULL_PTR);
    OSALIsrEnable(125);

    // RefTimer(NewSubFrame) Ready Interrupt
    OSALIsrCreate(126, (void *)Refer_Timer_Interrupt, NULL_PTR, NULL_PTR);
    OSALIsrEnable(126);

#else
    // tx_zynqmp_irq_config(122,1);
    tx_zynqmp_irq_enable(122, Cell_Search_Interrupt, NULL);
    // tx_zynqmp_irq_config(123,1);
    tx_zynqmp_irq_enable(123, PDSCH_Ready_Interrupt, NULL);
    // tx_zynqmp_irq_config(124,1);
    tx_zynqmp_irq_enable(124, PDCCH_Ready_Interrupt, NULL);
    // tx_zynqmp_irq_config(125,1);
    tx_zynqmp_irq_enable(125, PreSync_Ready_Interrupt, NULL);
    tx_zynqmp_irq_enable(126, Refer_Timer_Interrupt, NULL);
#endif
} // end of "Interrupt_Initial()"


/*************************************************
  Function:
    void System_Initial(void)
  Description:
    This function is used to initialize the platform-related parameters
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void System_Initial(void)
{
    /*disable data cache*/
    // malloc_tst(__FUNCTION__, __LINE__);
    // CortexR5DisableDCache();
#if !DSPONLY_VC_PLATFORM

    // hal_DCacheDisable();
    // malloc_tst(__FUNCTION__, __LINE__);
    // DPRINTF("DisableDCache done !\r\n");

    TTC_counterInit();
    DPRINTF("TTC_counterInit done !\r\n");
#endif
    /*DSP Global variable initial*/
    Variable_Initial();
    DPRINTF("Variable_Initial done !\r\n");

    /*DSP memory initial*/
    // InterChipMemPoolInit();
    // DPRINTF("InterChipMemPoolInit done !\r\n");

    /*Mailbox related interrupt and memory initial*/
    // Mailbox_Init();
    // DPRINTF("Mailbox_Init done !\r\n");

    /*DMA related interrupt and memory initial*/
    // Dma_Init();
    // DPRINTF("Dma_Init done !\r\n");

#if FPGA_ONLY_AUTO_TEST || FPGA_ONLY_TEST || DSPFPGA_ONLY_TEST
    // FPGA test Init: cfg GLB_test_reg to PCTool and resolve Interface
    FPGA_Only_Test_Init();
    DPRINTF("FPGA_Only_Test_Init done\n\r");
#endif

    // Delay(5000);
    /*initialize the RX/TX HW parameters*/
    FPGA_Initial();
    DPRINTF("FPGA_Initial done !\r\n");

    /*select whether the DL data come from DDR or RF*/
    SetDataSource();
    // DPRINTF("%s:%d line\r\n",__FUNCTION__,__LINE__);

    /* Enter the ThreadX kernel.  */
    tx_kernel_enter();

    return;
} // end of "System_Initial()"

/*************************************************
  Function:
    void Variable_Initial(void)
  Description:
    This function is used to initialize the global variables
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void Variable_Initial(void)
{

    /* High Layer Variable Initial */
    SET_REG(ADR_HL_REQUEST_HEADER, 0); // clear request message offset
    HL_Ind_Share_Buffer_Init();

    /* Common Variable Initial */
    gs32SNR = 30;
    memset((void *)&gstRxRgCfgBitmap, 0, (Uint32)(sizeof(gstRxRgCfgBitmap)));
    memset((void *)&gstTxRgCfgBitmap, 0, (Uint32)(sizeof(gstTxRgCfgBitmap)));
    memset((void *)&gstRxRfCfgBitmap, 0, (Uint32)(sizeof(gstRxRfCfgBitmap)));
    memset((void *)&gstTxRfCfgBitmap, 0, (Uint32)(sizeof(gstTxRfCfgBitmap)));
    memset((void *)&gstTpuDlAdjustRsp, 0, (Uint32)(sizeof(gstTpuDlAdjustRsp)));
    memset((void *)&gstTpuSWTSTN, 0, (Uint32)(sizeof(gstTpuSWTSTN)));

    gu16SFN = 30;                    /*System frame number counter, ranging in [0, 1023].*/
    gstMIBCfgTLV.rx_bw_rb_num = 100; /*Downlink bandwidth in the number of RBs,ranging in [0,110].*/
    gu16TXBWRBNum = 100;             /*Uplink bandwidth in the number of RBs,ranging in [0,110].*/
    gu16DLBWRBNumPrev = 100;

    gu16ULDLConfig = 1;                 /*UL/DL configuration, ranging in [0,6].we assume it's 1 before SIB1 received*/
    gu16ENBTxAntNum = 2;                /*ENB transmission antenna number, {1,2,4}*/
    gstNodeSPCfgTLV.ante_bitmap = 0b11; /*UE reception antenna number with bitmap format.[0]:port 0;[1]:port 1*/
    gu16TxMode = TRANS_MODE_DIVERSITY;  /*Transmission mode*/

    gu16SIRNTI = 0xFFFF;       /*Fixed value*/
    gu16PRNTI = 0xFFFE;        /*Fixed value*/
    gu16TPCPUCCHRNTI = 0xFFE2; /*One shot configuration For DEMO1*/
    gu16TPCPUSCHRNTI = 0xFFE1; /*One shot configuration For DEMO1*/
    gu16CellID = 0x0000;       /*One shot configuration For DEMO1*/
    gstNodeSPCfgTLV.node_category = 0x0003;

    gu16Prev2SubfIndex = 7;
    gu16Prev1SubfIndex = 8;
    gu16CurrSubfIndex = 9;
    gu16Next1SubfIndex = 0;
    gu16Next2SubfIndex = 1;

    gu16SelfNodeId = 0xFF;
    /* High Layer Variable Initial */
    gstChannelCtrlTLV.mode_control = DSP_STATE_DETACHED;
    gstChannelCtrlTLV.detach_cause = DETACH_CAUSE_NO_REASON;
    gstSubfTypeTLV.subframe_tr_type = D;
    gstSubfTypeTLV.subframe_structure_type = OneGPWithAGC;
    gstTACfgTLV.ta_type = INVALID_TA;
    gu16PCCHTXEnable = 0;
    gu16SSBTXEnable = 0;
    gu16HarqFeedbackCfg = 0;

    gu16UESpecEn = DISABLE;
    gu16CommCfgEn = DISABLE;

    gu16IndicationMsgLen = 0;
    gu16TraceMsgLen = 0;
    gu16DetachInitFlag = ENABLE;

    gu16RAState = RA_STATE_IDLE;
    gu16RATrigger = DISABLE;

    gu16PCCHRXEnable = 0;
    gu16TPCPUCCHChoic = 0;

    gu16F3PUCCHTPC = 0;
    gu16F3PUSCHTPC = 0;
    gu16F3APUCCHTPC = 0;
    gu16F3APUSCHTPC = 0;

    gu16UETxAntSelMode = UETXANTSEL_NOT_SUPPORT;

    /* Downlink Variable Initial */
    guwToHL_SNR = 0;

    PDSCHCounter = 0;

    gu16PDCCHPingPangFlag = 0;

    gu16NumRB_step = 0;
    gu16Num_gap1_VRB = 0;
    gu16Num_gap1_VRB_DL = 0;

    memset((void *)gastDCIFIFO, (Uint32)0, (Uint32)((sizeof(gastDCIFIFO))));
    memset((void *)gastPDCCHCfgInfo, (Uint32)0, (Uint32)((sizeof(gastPDCCHCfgInfo))));
    memset((void *)&gstRxCommCfg, (Uint32)0, sizeof(gstRxCommCfg));
    memset((void *)&gstPostCSCfg, (Uint32)0, sizeof(gstPostCSCfg));

    memset((void *)&gstSPSCtrlPara, (Uint32)0, sizeof(gstSPSCtrlPara));
    memset((void *)&gstTESTHARQCfg, (Uint32)0, sizeof(gstTESTHARQCfg));

    gstSPSCtrlPara.u16SPSCFIValue = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16StartSFN = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16StartSubf = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16NextSFN = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16NextSubf = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16DeActSFN = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16DeActSubf = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16PUCCHResIndex = INVALID_VALUE_FOR_UINT16;
    gstSPSCtrlPara.u16TBEnableFlag = TB_DISABLE;

    gs16CurrFifoIdx = -1;

    memset((void *)gau16PDCCHCfgBitmap, (Uint32)0, (Uint32)sizeof(gau16PDCCHCfgBitmap));
    gu16DCIErrorFlag = DLDCIERR_TYPE_NOERR;

    memset((void *)gau16HARQStateTB0, 0, (Uint32)sizeof(gau16HARQStateTB0));
    memset((void *)gau16HARQStateTB1, 0, (Uint32)sizeof(gau16HARQStateTB1));
    memset16((void *)gau16NID0History, NDI_INVALID, (Uint32)sizeof(gau16NID0History));
    memset16((void *)gau16NID1History, NDI_INVALID, (Uint32)sizeof(gau16NID1History));
    memset((void *)gau32PrevTBS0, 0, (Uint32)sizeof(gau32PrevTBS0));
    memset((void *)gau32PrevTBS1, 0, (Uint32)sizeof(gau32PrevTBS1));

    memset((void *)gstHarqInfo, 0, (Uint32)sizeof(gstHarqInfo));

    /* Uplink Variable Initial */
    gu16NumSymPerSlot = MAXNUM_SYM_PER_SLOT;

    gu16SubbandNum = 1;
    gu16SubBandSize = 100; // wideband

    gu16TDDFDDSelect = MODE_TDD;

    gs16N_TA_Offset = BASEBAND_TDD_TA;

    gs16PSCHTxPower = 0;

    /********** Cell Search Variable Initial ***********/
    gstCSProc.u16CsState = CS_STOP;
    gstCSProc.u16PSSIndex = 0;
    gstCSProc.u16SSSIndex = 0;
    gstCSProc.u16PSSNum = 0;
    gstCSProc.u16SSSNum = 0;
    gstCSProc.u16TargetCellNum = 0;
    gstCSResult.u16CellSearchDone = CS_CELL_SEARCH_DONE_INVALID;
    gstCSResult.u16CellNum = 0;

    memset(&gstNeighborNodeParaList, 0, sizeof(gstNeighborNodeParaList));

    gstCSRSOutGapProc.u16CSRSState = CS_RS_STOP;
    gstCSRSOutGapProc.u16CellRSDone = CS_CELL_RS_DONE_INVALID;

    gu16PSSRspTimer = HL_CS_INTERRUPT_TIMER_STOP;
    gu16SSSRspTimer = HL_CS_INTERRUPT_TIMER_STOP;
    gu16RSRspTimer = HL_CS_INTERRUPT_TIMER_STOP;

    gstPBCHProc.u16PBCHCellID = 0;
    gstPBCHProc.u16PBCHAntTryInd = 0;
    gstPBCHProc.u16PBCHRFTryInd = 0;
    gstPBCHProc.u16PBCHState = PBCH_STOP;

    gs32DLTiming = 0;
    /********** Cell Search Variable Initial ***********/

    HL_Cell_Meas_Var_Init();

    gu16AmpScalerFactorIdx = 30;

    gstDspGlobalCfgInfo.u32UEType = UE_TYPE_P4A_PT2;
    gu16UeDefaultType = UE_TYPE_P4A_PT2;

    gu16UseDefaultCalParaFlg = FALSE;

    gu16AllTskRunFlg = FALSE;

    gu16RcvInitReqFlg = FALSE;
    gu16HLSemCnt = 0;
    gu16DspHaltFlg = DISABLE;

    gu16UEStartForAFCflg = TRUE;
    gu16Msg4DCIFlg = FALSE;

    CS_RS_Init_Variable();

    memset((void *)&gstInGapDetectRpt, 0, (Uint32)(sizeof(gstInGapDetectRpt)));
    memset((void *)&gstOutGapDetectRpt, 0, (Uint32)(sizeof(gstOutGapDetectRpt)));

    memset((void *)&gstPDCCHBlindDecInfo, 0, (Uint32)(sizeof(gstPDCCHBlindDecInfo)));

    gstPDCCHBlindDecInfo.u16ULDLCfg = 1;

    gu16DLHARQRst = TRUE; // reset DL HARQ parameter when starting the program

#if OPEN_TR_12US
    SET_REG(RF_ANT_CTRL_ADDR, 0x2);
#endif

    /* Measurement Variable Initial */
#if OPEN_AGC
    // Meas_AGC_Init();
#endif
    Meas_Finetiming_Init();

    gu16TPCPUCCHCfg = DISABLE;
    gs32CoefCQIPMIRINVCfg = 4096;
    gs16CQIPDSCHRSEPREOffset = 0;
    gs16RecULPCP0UEPUCCH = 0xFF;

    NeighborNodeParaInit();

    OamMeas_Close_and_Reset_All();
    OamMeas_API_Init_Uci_Collect_Para();
    OamMeas_API_Init_SbCqi_Collect_Para();

    return;
} // end of "Variable_Initial()"

/*************************************************
  Function:
    void HL_Global_HW_Var_Reset(void)
  Description:
    This function is used to reset the global variable and HW for HL Module
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void HL_Global_HW_Var_Reset(void)
{

    /////////////////////////////////////////
    // Global variable Reset
    /////////////////////////////////////////

    gu16CommCfgEn = DISABLE;

    gu16TxMode = TRANS_MODE_DEFAULT; /*Transmission mode*/

    gu16UESpecEn = ENABLE; // set UE_SPEC_CFG register after global reset

    // random access produce
    // gu16RATrigger = DISABLE;
    // RA_Var_Init();
    gu16PCCHRXEnable = 0;
    gu16TPCPUCCHChoic = 0;
}

/*************************************************
  Function:
    void DL_Global_HW_Var_Reset(void)
  Description:
    This function is used to reset the global variable and HW for DL Module
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void DL_Global_HW_Var_Reset(void)
{
    /////////////////////////////////////////
    // Global variable Reset
    /////////////////////////////////////////
    Uint16 u16i;

    memset((void *)gastDCIFIFO, (Uint32)0, (Uint32)((sizeof(gastDCIFIFO))));

    for (u16i = 0; u16i < DCIFIFO_MAXSIZE; u16i++)
    {
        gastDCIFIFO[u16i].PUCCH_TPC = 0x01; // No adjustment
    }
    memset((void *)gastPDCCHCfgInfo, (Uint32)0, (Uint32)((sizeof(gastPDCCHCfgInfo))));

    memset((void *)&gstRxCommCfg, (Uint32)0, sizeof(gstRxCommCfg));

    memset((void *)gau16PDCCHCfgBitmap, (Uint32)0, (Uint32)sizeof(gau16PDCCHCfgBitmap));

    gs16CurrFifoIdx = -1;

    gu16DLHARQRst = TRUE; // reset DL HARQ parameter when starting the program
}

/*************************************************
  Function:
    void UL_Global_HW_Var_Reset(void)
  Description:
    This function is used to reset the global variable and HW for UL Module
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void UL_Global_HW_Var_Reset(void)
{
    // Uint32 u32Reg;

    Uint32 u32Reg = 0;

    PUSCH_CFG_STRU stPUSCHCfg;

    // Hardware Reset,Reset TX HW
    if (ENABLE == gu16DetachRstTxCoreFlag)
    {
        u32Reg = 0x1;
        SET_REG(ADDR_TX_SFT_RESET, u32Reg);
        Delay(1000);

        // release Tx reset
        u32Reg = 0;
        SET_REG(ADDR_TX_SFT_RESET, u32Reg);
        Delay(100);

        gu16DetachRstTxCoreFlag = DISABLE;

        pl_log(THIS_MODULE, WARN, "RstTxFPGA", u32Reg);
    }

    // Reset PHYTX_INIT_CFG
    memcpy((void *)ADDR_PHYTX_INIT_CFG, (void *)&gstPhyTxInitCfg, sizeof(PHYTX_INIT_CFG_STRU));

    // Reset TX_ERROR_CFG
    SET_REG(ADDR_TX_ERROR_CFG, 0);

    // Enable the authentication scheme on PUSCH PDU header
    SET_REG(ADDR_TX_ERROR_CFG, TX_ERROR_CFG_DEFAULT_SETTING); // Default value: 0x7F

    // Reset PUSCH_CFG
    stPUSCHCfg.SWAP_SWITCH = PUSCH_SWAP_SWITCH;
    memcpy((void *)ADDR_PUSCH_CFG, (void *)&stPUSCHCfg, sizeof(PUSCH_CFG_STRU));

    /////////////////////////////////////////
    // Global variable Reset
    /////////////////////////////////////////
    gu16UETxAntSelMode = UETXANTSEL_NOT_SUPPORT;

    gu16TPCPUCCHCfg = DISABLE;

    gu16F3PUCCHTPC = 0;
    gu16F3PUSCHTPC = 0;
    gu16F3APUCCHTPC = 0;
    gu16F3APUSCHTPC = 0;

    gu16SubbandNum = 1;
    gu16SubBandSize = 100; // wideband

    gs16PSCHTxPower = 0;

    gu16PUSCHTrigFlag = FALSE;
}

/*************************************************
  Function:
    void CS_Global_HW_Var_Reset(void)
  Description:
    This function is used to reset the global variable and HW for CS Module
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void CS_Global_HW_Var_Reset(void)
{

    /////////////////////////////////////////
    // Global variable Reset
    /////////////////////////////////////////

    // gu16CSDlTiming cannot be reset so we need to save it and then restore after CS_Init()

    Uint32 u32HW_DLTiming;
    Uint32 u32Tmp2, u32Tmp3;

    /* read difference of GL timing and DL timing from hardware, DSP do not keep this value */
    u32HW_DLTiming = GET_REG(ADDR_TPU_PRES_RSP);

    pl_log(THIS_MODULE, WARN, "DLTiming", (Uint32)gs32DLTiming);

    pl_log(THIS_MODULE, WARN, "HW DLTiming", u32HW_DLTiming);

    u32Tmp2 = (u32HW_DLTiming >> 15) & 0xF;
    u32Tmp3 = (u32HW_DLTiming) & 0x7FFF;

    u32HW_DLTiming = u32Tmp2 * SAMPLES_IN_SUBFRAME + u32Tmp3;

    // Reset DL timing for CS & Fine timing
    u32Tmp2 = ((Uint32)SAMPLES_IN_SUBFRAME * (Uint32)SUBFRAMES_IN_RADIOFRAME) - u32HW_DLTiming;

    gs32DLTiming = (Int32)(u32Tmp2 % SAMPLES_IN_RADIOFRAME);

    /* read difference of GL timing and DL timing from hardware, DSP do not keep this value */

    pl_log(THIS_MODULE, WARN, "New DLTiming", (Uint32)gs32DLTiming);
}

/*************************************************
  Function:
    void MEAS_Global_HW_Var_Reset(void)
  Description:
    This function is used to reset the global variable for MEAS Module
  Input:
    1.
  Output:
    1.
  Return:

  Others:
*************************************************/
void MEAS_Global_HW_Var_Reset(void)
{
    Meas_Initial_GlobalVar();
}

void NeighborNodeParaInit(void)
{
    uint16 u16Nodeid;
    for (u16Nodeid = 0; u16Nodeid < 32; u16Nodeid++)
    {
        gstNeighborNodeParaList.u16BW[u16Nodeid] = 100;
        gstNeighborNodeParaList.u16AntNum[u16Nodeid] = 2;
    }
}

void SwitchNodeParaInit(Uint16 u16Nodeid)
{
    giq18CTOTotal[u16Nodeid] = 0;
    giq18CFOAdjust[u16Nodeid] = 0;
    giq14SNRHistory[u16Nodeid] = 163840;

    memset(&gaiq7TCRHistory[u16Nodeid][0], 0, 20);
    memset(&gaiq15FreqCorrHistory[u16Nodeid][0][0], 0, 32);

    memset32((void *)&(gstECHNVCfgInfo[u16Nodeid].au32ECHNV_RB[0]), 0x00010001, 100);
}

void DisableAllIrqDebug()
{
    OSALIsrDisable(121);
    OSALIsrDisable(122);
    OSALIsrDisable(123);
    OSALIsrDisable(124);
    OSALIsrDisable(125);
    OSALIsrDisable(126);
}

#endif
