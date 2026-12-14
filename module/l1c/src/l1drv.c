/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include "l1c_common.h"
#include "l1drv.h"
#include "os_porting.h"
#include "mac_common.h"

#include "ps_sw_config.h"
#include "l1c_task.h"
#ifdef PC_TEST
#include "l1c_phyctrl.h"
#endif
#include "l1_interface.h"

#undef THIS_MODULE
#undef THIS_MODULE
#define THIS_MODULE               MODULE_L1C

l1drv_private_t l1drv_private;

#ifdef PC_TEST
u32 g_rxindbuffer[256];
u32 g_test_dsp_rx_reg = (DSP_RX_BUFF_OFFSET1<<16);
u32 g_test_dsp_rx_reg2 = 0;
u32 g_testsfn = 1;//L1C.sfn start from 0.0, so the sfn in reg should be 1 ms ahead, used to control the test step 
u32 g_apibuffer[256] = {0};
#endif


/*u8 l1drv_init_phy_reg(void)///?????
{
    u32 ulRegVal;
    u8 ucRetVal = L1DRV_SUCC;

    ulRegVal = l1drv_reg_read(PHY_CFG_REG_01);
    ulRegVal |= 0x00000004;

    l1drv_reg_write(PHY_CFG_REG_01, ulRegVal);
    delay(10);
    l1drv_reg_write(PHY_RX_ENDIAN_CFG_REG, PHY_RX_ENDIAN_MASK);

    return ucRetVal;
}*/

#ifndef PC_TEST
	extern u32 *l1drv_no_cache_malloc(U32 ulSize);
#endif
extern BOOL g_tlvDbg;
extern u16 g_tlvOffset;
extern pcch_tx_config_tlv_t g_pcch_tx_config_bak;
extern BOOL g_pcch_tx_config_bak_en;
/**/
u16 l1drv_buffer_init(void)
{
#ifndef PC_TEST
    /* TXFPGA buffer is point to g_sharedPduBuffer or harq now no need do here*/ 
    //clear dsp rx base, to do may let dsp do it later
    l1drv_reg_write(LTEUE_DSP_RX_BASE + DSP_RX_BUFF_OFFSET2, 0);
#endif

    /* TXDSP */
#ifdef PC_TEST
    pl_memset(g_apibuffer, 0, 256*sizeof(u32));
    l1drv_private.dspTxDmaBuff = g_apibuffer;
#else
    l1drv_private.dspTxDmaBuff = (u32*)l1drv_no_cache_malloc (DSP_TX_DMA_BUFF_SIZE);
    if (NULL == l1drv_private.dspTxDmaBuff)
    {
        return L1DRV_ERR_NOCACHE_MALLOC;
    }
#endif

    /* RXDSP */
#ifdef PC_TEST
    pl_memset(&g_rxindbuffer, 0, 256 * sizeof(u32));
    l1drv_private.dspRxDmaBuff = g_rxindbuffer;
#else
    l1drv_private.dspRxDmaBuff = (u32*)l1drv_no_cache_malloc (DSP_RX_DMA_BUFF_SIZE);
    if (NULL == l1drv_private.dspRxDmaBuff)
    {
        return L1DRV_ERR_NOCACHE_MALLOC;
    }
#endif
    return L1DRV_SUCC;
}

  _NO_INSTRUMENT_   
BUF_UNIT_S* get_dsp_tx_buf()
{
    l1drv_private.dspBuffUnit.pBufData = l1drv_private.dspTxDmaBuff;
    return (&l1drv_private.dspBuffUnit);
}

  _NO_INSTRUMENT_  
u32 l1drv_read_dsp_rx_reg2(u32 ulDspOffsetSize)
{
#ifndef PC_TEST
    return l1drv_reg_read(LTEUE_DSP_RX_BASE + ulDspOffsetSize);
#else
    return g_test_dsp_rx_reg2;
#endif
}

#ifdef PC_TEST
  _NO_INSTRUMENT_  
void l1drv_set_dsp_reg2(u32 dep_reg2)
{
     g_test_dsp_rx_reg2 = dep_reg2;
}
#endif

  _NO_INSTRUMENT_  
u16 l1drv_reg_write(u32 ulReg, u32 ulVal)
{
    VUINT32* pulVal;
    pulVal = (VUINT32*)ulReg;
    *pulVal = ulVal;
    return L1DRV_SUCC;
}

  _NO_INSTRUMENT_  
#ifndef PC_TEST
u32 l1drv_reg_read(u32 ulReg)
{
    VUINT32* pulVal;
    pulVal = (VUINT32*)ulReg;
    return *pulVal;
}
#endif

/*
{A, R, D, D, R, D, D, R, D, D, D, R, D, G},//0:1gpwAGC
{D, R, D, D, R, D, D, R, D, D, D, R, D, G},//1:1gpWOAGV
{A, R, D, D, R, D, D, R, D, D, D, R, G, G},
{D, R, D, D, R, D, D, R, D, D, D, R, G, G},
{A, R, D, D, R, D, D, R, G, G, G, G, G, G},
{D, R, D, D, R, D, D, R, G, G, G, G, G, G},
{A, R, D, D, R, D, D, R, D, D, D, R, D, D},//6:0gpwAGC
{D, R, D, D, R, D, D, R, D, D, D, R, D, D}//7:0gpWOAGC
 OneGPWithAGC = 0, OneGPWithOutAGC = 1, TwoGPWithAGC = 2, TwoGPWithOutAGC = 3,
   SixGPWithAGC = 4, SixGPWithOutAGC = 5, ZeroGPWithAGC = 6, ZeroGPWithOutAGC = 7 */
/*ADV 1sym, PCCH 2sym, PSCH 10sym, GAP 1sym */
static u32 sulPcchSymBitmap[8]={0x155555B, 0x1555559, 0x55555B, 0x555559,
                                                    0x555B, 0x5559, 0x555555B, 0x5555559};

u32 l1drv_prepare_fpga(u8 tbNum, u8 hasSpecialPsch, u8 sfStruType)
{
    l1c.stIFPUSCHCfg.ulPuschEncBaddrTb0 = (u32)l1drv_private.txfpgaBuffUnitTb[0].pBufData;
    l1c.stIFPUSCHCfg.ulPuschEncLengthTb0 = (u32)l1drv_private.txfpgaBuffUnitTb[0].ulLength;
    l1c.stIFPUSCHCfg.ulPuschEncBaddrTb1 = (u32)l1drv_private.txfpgaBuffUnitTb[1].pBufData;
    l1c.stIFPUSCHCfg.ulPuschEncLengthTb1 = (u32)l1drv_private.txfpgaBuffUnitTb[1].ulLength;
    l1c.stIFPUSCHCfg.sonPschTbNum = tbNum - 1;
    if (1 == l1c.stIFPUSCHCfg.sonPschTbNum)
    {
        l1c.stIFPUSCHCfg.sonPschTbType = hasSpecialPsch; //only valid when sonPschTbNum==1, 1: PSCH TB + HARQ TB, 0: other case;
    }
    else
    {
        l1c.stIFPUSCHCfg.sonPschTbType = 0;
    }
    l1c.stIFPUSCHCfg.ulRsv0 = 0;
    l1c.stIFPUSCHCfg.ulPuschEncDmaStart = 1;
    l1c.stIFPUSCHCfg.ulRsv1 = 0;
    l1c.stIFPUSCHCfg.sonPcchSymBitmap = sulPcchSymBitmap[sfStruType];//todo agc 1sym, pcch 2sym,psch 10sym, gap 1sym
    if ((l1drv_private.txfpgaBuffUnitTb[0].ulLength > TXFPGA_TX_DMA_BUFF_SIZE) 
        ||(l1drv_private.txfpgaBuffUnitTb[1].ulLength > TXFPGA_TX_DMA_BUFF_SIZE))
    {
        plLog(ERR, "Err: TXFPGA TX length = %d-%d",l1drv_private.txfpgaBuffUnitTb[0].ulLength, l1drv_private.txfpgaBuffUnitTb[1].ulLength);
        return L1DRV_ERR_TXFPGA_SIZE;
    }
    l1c.txFpgaFlag = 1;
    return L1DRV_SUCC;
}

static inline u32 safe_read_u32(const void* ptr) {
    u32 val;
    pl_memcpy(&val, ptr, sizeof(val));
    return val;
}

static inline void checkTlvPcchTx(u8* base){
    if(g_tlvDbg){
        // u16 totalOffset =4 /*api_msg_header*/ + 4 /*num of tlv*/ +  g_tlvOffset /* tlv offset */+ 4 /* sub header*/;
        u16 totalOffset =4 + 4 + g_tlvOffset + 4;
        u8* addrTlvDbg = (u8*)(base + totalOffset);
        if(g_pcch_tx_config_bak_en){
            pcch_tx_config_tlv_t tmpDst = {0};
            pl_memcpy(&tmpDst, addrTlvDbg, sizeof(pcch_tx_config_tlv_t));
            int cmpFlg = memcmp(&tmpDst, &g_pcch_tx_config_bak, sizeof(pcch_tx_config_tlv_t));
            if(cmpFlg != 0){
                plLog(WARN, "Error, pcchTx mem corruption detected. Restoring backup. Check point 0, CMP: %d", cmpFlg);
#if 0
                pl_memcpy(addrTlvDbg, &g_pcch_tx_config_bak, sizeof(pcch_tx_config_tlv_t));
#endif
            }
        }
    }
    g_pcch_tx_config_bak_en = FALSE;
    memset(&g_pcch_tx_config_bak, 0, sizeof(pcch_tx_config_tlv_t));
}

static inline void debugDspMsgMem(u8* base){
    if(g_tlvDbg){
        // u16 totalOffset =4 /*api_msg_header*/ + 4 /*num of tlv*/ +  g_tlvOffset /* tlv offset */+ 4 /* sub header*/;
        u16 totalOffset =4 + 4 + g_tlvOffset + 4;
        u8* addrTlvDbg = (u8*)(base + totalOffset);

        // pcch_tx_config_tlv_t* pTxCfg = (pcch_tx_config_tlv_t*)addrTlvDbg;
        // pcch_tx_config_tlv_t;
        // dci_para_tlv_t;
        plLog(INF, "TxConfTlv %u %u %u %u | 0x%08X 0x%08X 0x%08X 0x%08X", addrTlvDbg[0], addrTlvDbg[1], addrTlvDbg[2], addrTlvDbg[3], 
            safe_read_u32(base), 
            safe_read_u32(base+4),
            safe_read_u32(base+4+4),
            safe_read_u32(base+4+4+g_tlvOffset)); 

        u8* pDci0 = addrTlvDbg + 8;
        u32 map = (u32)pDci0[7] << 24 | (u32)pDci0[6] << 16 | (u32)pDci0[5] << 8 | (u32)pDci0[4];
        u16 start = (u16)pDci0[9] << 8 | (u16)pDci0[8]; 
        u16 end  = (u16)pDci0[11] << 8 | (u16)pDci0[10];

        plLog(INF, "TlvDci-0-p0 %u %u %u %u 0x%08X %u %u", pDci0[0], pDci0[1], pDci0[2], pDci0[3],map,start,end); 
        plLog(INF, "TlvDci-0-p1 %u %u %u %u %u %u %u %u",  pDci0[12], pDci0[13], pDci0[14], pDci0[15],pDci0[16], pDci0[17], pDci0[18], pDci0[19]); 

        if(addrTlvDbg[2] == 2){
            u8* pDci1 = pDci0 + sizeof(dci_para_tlv_t);
            map = (u32)pDci1[7] << 24 | (u32)pDci1[6] << 16 | (u32)pDci1[5] << 8 | (u32)pDci1[4];
            start = (u16)pDci1[9] << 8 | (u16)pDci1[8]; 
            end  = (u16)pDci1[11] << 8 | (u16)pDci1[10];
            plLog(INF, "TlvDci-1-p0 %u %u %u %u 0x%08X %u %u", pDci1[0], pDci1[1], pDci1[2], pDci1[3],map,start,end); 
            plLog(INF, "TlvDci-1-p1 %u %u %u %u %u %u %u %u",  pDci1[12], pDci1[13], pDci1[14], pDci1[15],pDci1[16], pDci1[17], pDci1[18], pDci1[19]); 
        }
        g_tlvDbg = FALSE;
        g_tlvOffset = 0;
    }
}

//MSG send to DSP include all config TLVs and start/stop req
u32 l1drv_write_dsp()
{
    u32 ulDspPingPongFlag = l1c.subframe & 0x1;// L1DRV_PING==0, L1DRV_PONG ==1 sf (0/2/4/6/8) write PING
    u32 ulDspOffsetSize = 0;
           
     if ((l1drv_private.dspBuffUnit.ulLength > DSP_TX_DMA_BUFF_SIZE)
        || (0 != (l1drv_private.dspBuffUnit.ulLength % 4)))
    {
        plLog(ERR, "Err: check DSP TX length %d err", l1drv_private.dspBuffUnit.ulLength);
        return L1DRV_ERR_WRITE_DSP_SIZE;
    }
    if (0 == l1drv_private.dspBuffUnit.ulLength)
    {
        //plLog(TRC, "no data send to dsp\r\n");
        return L1DRV_SUCC;
    }
    /* ping pang buffer support*/
    if (L1DRV_PING == ulDspPingPongFlag)
    {
        ulDspOffsetSize = 4/* offset */;
    }
    else
    {
        ulDspOffsetSize = 4/* offset */ + 4/* length */ + DSP_TX_DMA_BUFF_SIZE;
    }
#ifndef PC_TEST
    l1drv_reg_write(LTEUE_DSP_TX_BASE, ulDspOffsetSize << 16);
    l1drv_reg_write(LTEUE_DSP_TX_BASE + ulDspOffsetSize, (l1drv_private.dspBuffUnit.ulLength) << 16);
#ifdef L1_DSP_MSG_BUFF_CONSISTENCY
    u8* base = (u8*)(LTEUE_DSP_TX_BASE + ulDspOffsetSize + 4);
    checkMemConsistencyL12Dsp((void*)l1drv_private.dspTxDmaBuff, 0x0B);
#endif
/* Enter Critical Area */
    TX_INTERRUPT_SAVE_AREA
    TX_DISABLE
    memcpy((void*)(LTEUE_DSP_TX_BASE + ulDspOffsetSize + 4/* length */), (const void*)l1drv_private.dspTxDmaBuff, l1drv_private.dspBuffUnit.ulLength);
    TX_RESTORE
/* Exit Critical Area */
#endif

#ifdef L1_DSP_MSG_BUFF_CONSISTENCY
    checkMemConsistencyL12Dsp(base, 0x0C);
    // boris debug
    plLog(INF, "dspBuffOffset %d sysTime %u.%u l1cBuff2Dsp 0x%08X length = %d", 
        ulDspOffsetSize,
        l1c.frame,  l1c.subframe, 
        (u32)(l1drv_private.dspTxDmaBuff), 
        (u32)l1drv_private.dspBuffUnit.ulLength);

    checkTlvPcchTx(base);
    
    debugDspMsgMem(base);
#endif
    // plLog(INF, "l1cBuff2Dsp 0x%08X, length = %d", (u32)(l1drv_private.dspTxDmaBuff), (u32)l1drv_private.dspBuffUnit.ulLength);
    return L1DRV_SUCC;
}


typedef union
{    
    u32 st;
    struct{
    u32 Sample_Number : 15; 
    u32 Sub_Frame_Index : 4;    
    u32 Frame_Index : 10;   
    u32 Rsv : 3;
    };
} DL_TIMER_STRU;

  _NO_INSTRUMENT_  
u32 l1drv_get_sys_subframe(void)
{
#ifdef PC_TEST
    return g_testsfn % MAX_SUBFRAME_NUM;
#else
    DL_TIMER_STRU dltimer = {0};
    dltimer.st = l1drv_reg_read(LTEUE_SYS_SUBFRAME_REG);
    return dltimer.Sub_Frame_Index;
#endif
}

