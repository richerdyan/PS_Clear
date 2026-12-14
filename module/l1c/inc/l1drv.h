/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef L1DRV_H
#define L1DRV_H
#include "data_type_def.h"

typedef volatile int    VINT32;
typedef volatile short  VINT16;
typedef volatile char   VINT8;
typedef volatile unsigned int   VUINT32;
typedef volatile unsigned short VUINT16;
typedef volatile unsigned char  VUINT8;


#define PDSCH_PAYLOAD_OFFSET 64 /* starting from general_head, 4 + sizeof(pdsch_data_head_t) + PDSCH_RESERVED*/
#define IF_PUSCH_CFG 0x9000C000
#define TXFPGA_TX_DMA_BUFF_SIZE 10240
#define TXFPGA_RX_DMA_BUFF_SIZE 10240
#define RXFPGA_TX_DMA_BUFF_SIZE 10240
#define RXFPGA_RX_DMA_BUFF_SIZE 25600
#define DSP_TX_DMA_BUFF_SIZE 512 //for TLVs send to DSP
#define DSP_RX_DMA_BUFF_SIZE 1024 //for rxinds from dsp

#if defined(ZYNQ7S)
#define LTEUE_DSP_TX_BASE 0xFFFFF000
#else
#define LTEUE_DSP_TX_BASE 0xFFFFC000
#endif
#define LTEUE_DSP_RX_BASE (LTEUE_DSP_TX_BASE + DSP_TX_BUFF_OFFSET + (2 * (DSP_TX_BUFF_DATA_LEN+ DSP_TX_DMA_BUFF_SIZE)))

#define RX_FPGA_PHICH_REG 0x9030A000 //psch node id
#define RX_FPGA_PDSCH_REG 0x9030A004 // PSCH CTRL
#define RX_FPGA_SEG_REG  0x90307004 //start addr for FPGA write payload
#define DSP_TX_BUFF_DATA_LEN 4 
#define DSP_TX_BUFF_OFFSET 4 

#define DSP_RX_BUFF_OFFSET 4 
#define DSP_RX_BUFF_DATA_LEN 4
#define DSP_RX_BUFF_OFFSET1 DSP_RX_BUFF_OFFSET
#define DSP_RX_BUFF_OFFSET2 (DSP_RX_DMA_BUFF_SIZE+DSP_RX_BUFF_OFFSET+DSP_RX_BUFF_DATA_LEN)
#define LTEUE_SYS_SUBFRAME_REG 0x9010F018

#define NO_CACHE_BUFF_LEN 192*1024

#define PSCH_PAYLOAD_START 56

typedef enum
{
    L1DRV_PING,
    L1DRV_PONG,
    L1DRV_PING_PONG_INVALID
}L1DRV_PING_PONG_E;

typedef enum
{
    L1DRV_SUCC = 0,
    L1DRV_ERR_NOCACHE_MALLOC,
    L1DRV_ERR_DMA_STATUS,
    L1DRV_ERR_WRITE_TYPE,
    L1DRV_ERR_TXFPGA_SIZE,
    L1DRV_ERR_WRITE_DSP_SIZE,
    L1DRV_ERR_READ_TYPE,
    L1DRV_ERR_RXFPGA_SIZE,
    L1DRV_ERR_READ_DSP_SIZE,
    L1DRV_ERR_DSP_LOG_OFFSET,
    L1DRV_ERR_DSP_LOG_SIZE,
    L1DRV_ERR_BUFF_FLAG,
    L1DRV_ERR_MAX_VALUE //max error code
}L1DRV_RETURN_VALUE_E;

typedef struct
{
    void* pBufData; /*This is the real data address give to fpga*/
    u32 ulLength;   /*This is the real data length*/
}BUF_UNIT_S;

typedef struct
{
   //1
    u32 ulPuschEncBaddrTb0;
    //2
    u32 ulPuschEncLengthTb0 : 16;
    u32 ulPuschEncLengthTb1 : 16;
    
    u32 ulPuschEncBaddrTb1;
    //3
    u32 sonPcchSymBitmap : 28;//14 symbols, each symbol 2bit. 1:PSCH,2:PCCH,3:AGC  0:GAP (bit[2i+1:2i] is for symbol i)
    u32 sonPschTbNum : 1;//0: one TB  1: two TBs
    u32 sonPschTbType : 1;//only valid when sonPschTbNum==1, 1: PSCH TB + HARQ TB, 0: other case;
    u32 ulRsv0 : 2;
    //4
    u32 ulPuschEncDmaStart : 1;//set by l1c clear by phy
    u32 ulRsv1 : 31;
}IF_PUSCH_CFG_S;

/*this struct is l1c record the buffer addr for current TX/RX buffers to give to DMA*/
typedef struct
{
    u32* rxForfpgaWriteAddr;//point to buffer which fpga will fill rx data next pdsch tti

    u32* dspTxDmaBuff;
    u32* dspRxDmaBuff;
    u32 dspRxDmaBytes;
    BUF_UNIT_S txfpgaBuffUnitTb[2];//for 2 tb
    BUF_UNIT_S dspBuffUnit;
}l1drv_private_t;

BUF_UNIT_S* get_dsp_tx_buf();
u32 l1drv_prepare_fpga(u8 tbNum,u8 isSpecialPschWithData,u8 sfStruType);
u32 l1drv_write_dsp();

u32 l1drv_reg_read(u32 ulReg);
u32 l1drv_get_sys_subframe(void);
u16 l1drv_buffer_init(void);
u32 l1drv_read_dsp_rx_reg2(u32 ulDspOffsetSize);

u16 l1drv_reg_write(u32 ulReg, u32 ulVal);

#ifdef PC_TEST
extern u32 g_testsfn;
extern u32 g_rxindbuffer[256];
void l1drv_set_dsp_reg2(u32 dep_reg2);
void l1drv_update_dsp_reg2(u32 add_to_reg2);//FOR RX_IND
#endif

extern l1drv_private_t l1drv_private;

#endif 
