/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/********************************PROJECT INCLUDES***************************************/
#include   <stdio.h>
#include   <assert.h>
#include   "os_porting.h"
#include   "pl_log.h"
#include   "mac_common.h"
#include   "codec.h"
#include   "sysmem_second.h"
#ifndef PC_TEST
#include   "app_net_control.h"
#endif


/******************************** GLOBAL ***********************************************/
#undef THIS_MODULE
#define THIS_MODULE           MODULE_CODEC

tPdu_ul_dma_info gstPduUlDmaInfo = {0};

/**********************************PRIVATE FUNCTION PROTOYPES***************************/
/**********************************PRIVATE FUNCTION DEFINTIONS**************************/

#define STUB_FUNC_MAC
#define RX_MAC_SYSTEM_MALLOC 0

u8 selfNodeId = 1;  // Self node ID
u8 g_macSelfNodeIdStub = 1;  // MAC stub: Self node ID
u8 g_macNextHopIdStub = 2;   // MAC stub: Next hop node id
arqRptCtrl_t g_ArqRptCtrl;

extern BOOL gNodeInfoMacInjection;
extern BOOL g_TxMacSduDMA;
extern unsigned char cipherMode;       /*0 -- disable, 1 -- point to point mode, 2 -- end to end mode*/
u32 g_TotTxByteUm = 0;
u32 g_TotTxByteAm = 0;
u32 g_TotTxByteAmTot = 0;
extern txMacSduStatistics_t g_txMacSduStatistics;
reSegSduItem_t g_umReSegSduItem[MAX_RESEG_REASSEMBLE_UM_SDU_CNT] = {0};
reSegSduItem_t g_amReSegSduItem[MAX_RESEG_REASSEMBLE_AM_SDU_CNT] = {0};

reSegSduItemPool_t g_umReSegSduPool = {
    .capacity = MAX_RESEG_REASSEMBLE_UM_SDU_CNT,
    .sduElem  = g_umReSegSduItem,
};

reSegSduItemPool_t g_amReSegSduPool = {
    .capacity = MAX_RESEG_REASSEMBLE_AM_SDU_CNT,
    .sduElem  = g_amReSegSduItem,
};

//CRC8查表法  
static u8 R_CRCTABLE[] =  //reversed, 8-bit, poly=0x07 
{ 
    0x00, 0x91, 0xE3, 0x72, 0x07, 0x96, 0xE4, 0x75, 
    0x0E, 0x9F, 0xED, 0x7C, 0x09, 0x98, 0xEA, 0x7B, 
    0x1C, 0x8D, 0xFF, 0x6E, 0x1B, 0x8A, 0xF8, 0x69, 
    0x12, 0x83, 0xF1, 0x60, 0x15, 0x84, 0xF6, 0x67, 
    0x38, 0xA9, 0xDB, 0x4A, 0x3F, 0xAE, 0xDC, 0x4D, 
    0x36, 0xA7, 0xD5, 0x44, 0x31, 0xA0, 0xD2, 0x43, 
    0x24, 0xB5, 0xC7, 0x56, 0x23, 0xB2, 0xC0, 0x51, 
    0x2A, 0xBB, 0xC9, 0x58, 0x2D, 0xBC, 0xCE, 0x5F, 
    0x70, 0xE1, 0x93, 0x02, 0x77, 0xE6, 0x94, 0x05, 
    0x7E, 0xEF, 0x9D, 0x0C, 0x79, 0xE8, 0x9A, 0x0B, 
    0x6C, 0xFD, 0x8F, 0x1E, 0x6B, 0xFA, 0x88, 0x19, 
    0x62, 0xF3, 0x81, 0x10, 0x65, 0xF4, 0x86, 0x17, 
    0x48, 0xD9, 0xAB, 0x3A, 0x4F, 0xDE, 0xAC, 0x3D, 
    0x46, 0xD7, 0xA5, 0x34, 0x41, 0xD0, 0xA2, 0x33, 
    0x54, 0xC5, 0xB7, 0x26, 0x53, 0xC2, 0xB0, 0x21, 
    0x5A, 0xCB, 0xB9, 0x28, 0x5D, 0xCC, 0xBE, 0x2F, 
    0xE0, 0x71, 0x03, 0x92, 0xE7, 0x76, 0x04, 0x95, 
    0xEE, 0x7F, 0x0D, 0x9C, 0xE9, 0x78, 0x0A, 0x9B, 
    0xFC, 0x6D, 0x1F, 0x8E, 0xFB, 0x6A, 0x18, 0x89, 
    0xF2, 0x63, 0x11, 0x80, 0xF5, 0x64, 0x16, 0x87, 
    0xD8, 0x49, 0x3B, 0xAA, 0xDF, 0x4E, 0x3C, 0xAD, 
    0xD6, 0x47, 0x35, 0xA4, 0xD1, 0x40, 0x32, 0xA3, 
    0xC4, 0x55, 0x27, 0xB6, 0xC3, 0x52, 0x20, 0xB1, 
    0xCA, 0x5B, 0x29, 0xB8, 0xCD, 0x5C, 0x2E, 0xBF, 
    0x90, 0x01, 0x73, 0xE2, 0x97, 0x06, 0x74, 0xE5, 
    0x9E, 0x0F, 0x7D, 0xEC, 0x99, 0x08, 0x7A, 0xEB, 
    0x8C, 0x1D, 0x6F, 0xFE, 0x8B, 0x1A, 0x68, 0xF9, 
    0x82, 0x13, 0x61, 0xF0, 0x85, 0x14, 0x66, 0xF7, 
    0xA8, 0x39, 0x4B, 0xDA, 0xAF, 0x3E, 0x4C, 0xDD, 
    0xA6, 0x37, 0x45, 0xD4, 0xA1, 0x30, 0x42, 0xD3, 
    0xB4, 0x25, 0x57, 0xC6, 0xB3, 0x22, 0x50, 0xC1, 
    0xBA, 0x2B, 0x59, 0xC8, 0xBD, 0x2C, 0x5E, 0xCF,
};

#ifndef WIN32
// 4组映射表，每组64个，每个表16个元素
const u16 cipher_mapping_tables[4][64][16] =
{
    // 第一组映射表 (group 0)
    {
        {5, 10, 0, 7, 15, 3, 9, 12, 2, 14, 8, 4, 1, 11, 6, 13},
        {12, 7, 11, 4, 15, 1, 9, 0, 13, 5, 14, 8, 2, 6, 3, 10},
        {3, 13, 10, 15, 6, 8, 0, 12, 14, 1, 9, 5, 4, 7, 2, 11},
        {8, 11, 5, 1, 0, 14, 10, 3, 15, 7, 4, 9, 6, 12, 2, 13},
        {14, 4, 9, 12, 2, 10, 6, 1, 5, 15, 13, 0, 8, 3, 7, 11},
        {7, 2, 13, 11, 9, 0, 12, 5, 4, 14, 1, 6, 15, 8, 10, 3},
        {11, 8, 1, 10, 13, 6, 7, 14, 3, 12, 5, 2, 0, 9, 15, 4},
        {4, 15, 8, 2, 10, 12, 1, 13, 7, 3, 0, 11, 9, 5, 6, 14},
        {10, 6, 14, 9, 3, 4, 11, 13, 2, 0, 8, 15, 7, 1, 5, 12},
        {6, 12, 4, 13, 1, 7, 15, 8, 11, 2, 3, 10, 14, 0, 9, 5},
        {13, 3, 2, 8, 12, 11, 5, 0, 10, 14, 6, 4, 15, 9, 7, 1},
        {2, 5, 15, 6, 14, 9, 3, 10, 1, 8, 12, 13, 4, 0, 11, 7},
        {9, 14, 7, 0, 11, 2, 8, 15, 6, 4, 13, 3, 10, 5, 1, 12},
        {0, 1, 15, 13, 5, 3, 11, 10, 7, 6, 4, 14, 8, 12, 2, 9},
        {15, 12, 6, 10, 8, 1, 4, 2, 5, 0, 11, 13, 9, 7, 14, 3},
        {1, 9, 13, 3, 7, 14, 2, 5, 12, 11, 0, 8, 10, 6, 4, 15},
        {13, 8, 11, 5, 1, 15, 10, 4, 0, 14, 6, 9, 3, 7, 12, 2},
        {8, 5, 1, 13, 14, 10, 15, 2, 6, 9, 3, 12, 4, 7, 0, 11},
        {5, 1, 14, 8, 10, 13, 2, 15, 9, 4, 7, 0, 12, 6, 11, 3},
        {14, 10, 8, 5, 1, 2, 13, 11, 4, 15, 0, 9, 7, 6, 3, 12},
        {10, 13, 1, 14, 2, 5, 8, 0, 15, 7, 11, 4, 6, 3, 12, 9},
        {13, 2, 10, 1, 5, 8, 14, 9, 0, 12, 4, 7, 11, 6, 15, 3},
        {2, 14, 5, 10, 8, 1, 13, 3, 12, 0, 9, 11, 4, 15, 7, 6},
        {14, 5, 2, 13, 1, 10, 8, 6, 3, 11, 12, 7, 0, 15, 9, 4},
        {5, 13, 14, 2, 10, 8, 1, 4, 11, 3, 7, 6, 15, 0, 12, 9},
        {13, 14, 5, 10, 8, 2, 1, 9, 4, 7, 6, 12, 11, 3, 15, 0},
        {14, 8, 13, 5, 2, 10, 1, 0, 7, 12, 4, 9, 6, 15, 3, 11},
        {8, 13, 14, 2, 5, 1, 10, 11, 7, 4, 9, 0, 15, 6, 12, 3},
        {13, 2, 8, 14, 1, 5, 10, 3, 0, 9, 12, 7, 11, 6, 4, 15},
        {2, 8, 13, 1, 14, 10, 5, 6, 9, 3, 0, 12, 7, 11, 15, 4},
        {8, 1, 2, 13, 10, 14, 5, 4, 3, 6, 7, 15, 9, 12, 11, 0},
        {1, 2, 8, 10, 13, 5, 14, 7, 4, 0, 15, 3, 12, 9, 6, 11},
        {2, 10, 1, 8, 5, 13, 14, 0, 7, 4, 3, 11, 9, 12, 15, 6},
        {10, 1, 2, 5, 8, 14, 13, 11, 0, 7, 4, 6, 3, 15, 9, 12},
        {1, 5, 10, 2, 13, 8, 14, 3, 7, 11, 0, 9, 6, 4, 12, 15},
        {5, 2, 1, 10, 8, 13, 14, 9, 11, 0, 7, 3, 4, 15, 12, 6},
        {2, 1, 5, 8, 10, 14, 13, 12, 0, 11, 9, 6, 4, 3, 15, 7},
        {1, 8, 2, 5, 14, 10, 13, 6, 0, 12, 11, 4, 3, 9, 7, 15},
        {8, 2, 1, 14, 5, 13, 10, 4, 12, 0, 6, 7, 11, 15, 9, 3},
        {2, 14, 8, 1, 13, 5, 10, 7, 12, 6, 0, 4, 9, 11, 15, 3},
        {14, 8, 2, 13, 1, 10, 5, 3, 6, 12, 7, 9, 0, 11, 4, 15},
        {8, 13, 14, 1, 2, 10, 5, 9, 12, 7, 6, 3, 11, 0, 15, 4},
        {13, 14, 8, 2, 1, 5, 10, 4, 7, 12, 9, 6, 3, 15, 0, 11},
        {14, 1, 13, 8, 5, 2, 10, 11, 6, 4, 3, 15, 0, 12, 9, 7},
        {1, 13, 14, 5, 8, 10, 2, 0, 4, 6, 11, 7, 15, 9, 12, 3},
        {13, 5, 1, 14, 10, 8, 2, 9, 6, 0, 4, 12, 7, 11, 15, 3},
        {5, 14, 13, 1, 2, 8, 10, 3, 0, 4, 11, 9, 12, 6, 15, 7},
        {14, 13, 5, 2, 1, 10, 8, 7, 0, 9, 12, 4, 6, 11, 3, 15},
        {13, 2, 14, 5, 10, 1, 8, 4, 9, 0, 7, 15, 6, 12, 11, 3},
        {2, 5, 13, 14, 1, 8, 10, 12, 9, 7, 0, 3, 4, 11, 15, 6},
        {5, 1, 2, 13, 8, 14, 10, 6, 7, 9, 12, 0, 11, 3, 15, 4},
        {1, 2, 5, 8, 13, 10, 14, 15, 7, 0, 3, 6, 4, 12, 9, 11},
        {2, 5, 1, 10, 8, 13, 14, 11, 0, 7, 6, 4, 15, 9, 12, 3},
        {5, 10, 2, 1, 13, 8, 14, 4, 7, 11, 9, 3, 12, 6, 15, 0},
        {10, 2, 5, 8, 1, 13, 14, 3, 11, 0, 7, 4, 9, 15, 12, 6},
        {2, 8, 10, 5, 13, 1, 14, 6, 0, 12, 4, 7, 11, 3, 15, 9},
        {8, 10, 2, 13, 5, 14, 1, 9, 12, 6, 0, 4, 3, 11, 15, 7}
    },
    
    // 第二组映射表 (group 1)
    {
        {12, 5, 10, 1, 14, 9, 6, 3, 2, 11, 0, 8, 13, 7, 4, 15},
        {8, 14, 15, 9, 3, 11, 6, 1, 12, 0, 7, 4, 2, 13, 10, 5},
        {4, 13, 10, 1, 7, 12, 15, 8, 5, 0, 14, 9, 6, 11, 3, 2},
        {11, 8, 14, 15, 10, 5, 1, 9, 3, 6, 13, 4, 2, 0, 7, 12},
        {7, 10, 4, 15, 12, 1, 8, 2, 11, 13, 5, 9, 0, 6, 3, 14},
        {15, 6, 11, 10, 4, 13, 2, 8, 5, 7, 12, 0, 9, 1, 14, 3},
        {3, 12, 8, 5, 0, 14, 9, 11, 1, 13, 6, 7, 10, 4, 15, 2},
        {9, 7, 2, 13, 11, 15, 6, 4, 10, 0, 8, 12, 5, 1, 3, 14},
        {5, 15, 12, 6, 10, 3, 0, 14, 9, 2, 13, 1, 8, 4, 7, 11},
        {14, 4, 1, 7, 13, 8, 11, 2, 6, 15, 5, 3, 9, 10, 12, 0},
        {2, 11, 9, 14, 4, 7, 13, 10, 0, 12, 8, 15, 6, 5, 3, 1},
        {13, 8, 1, 6, 10, 3, 5, 15, 7, 12, 4, 11, 9, 2, 0, 14},
        {6, 12, 9, 0, 11, 7, 14, 4, 2, 13, 8, 10, 15, 5, 3, 1},
        {0, 4, 14, 8, 15, 6, 1, 10, 12, 5, 3, 2, 11, 13, 7, 9},
        {10, 2, 5, 13, 3, 9, 6, 11, 0, 8, 14, 4, 7, 12, 15, 1},
        {1, 10, 7, 11, 4, 12, 2, 8, 13, 6, 15, 0, 9, 3, 5, 14},
        {12, 15, 10, 3, 7, 1, 9, 4, 5, 0, 8, 14, 13, 6, 2, 11},
        {8, 11, 4, 10, 1, 13, 14, 6, 9, 3, 7, 15, 2, 0, 5, 12},
        {4, 9, 15, 12, 6, 8, 2, 10, 1, 14, 5, 7, 13, 3, 0, 11},
        {11, 6, 13, 5, 14, 2, 0, 12, 8, 7, 15, 1, 9, 4, 3, 10},
        {7, 3, 1, 9, 12, 10, 15, 5, 4, 8, 6, 13, 0, 14, 2, 11},
        {15, 13, 8, 2, 5, 0, 11, 14, 3, 9, 4, 6, 1, 7, 10, 12},
        {3, 5, 11, 7, 13, 12, 9, 0, 10, 1, 15, 8, 4, 6, 2, 14},
        {9, 14, 6, 1, 8, 11, 7, 13, 0, 15, 2, 5, 10, 4, 12, 3},
        {5, 0, 13, 9, 2, 4, 8, 12, 14, 11, 1, 3, 7, 10, 15, 6},
        {14, 11, 4, 10, 8, 15, 3, 1, 6, 12, 0, 9, 5, 7, 13, 2},
        {2, 7, 10, 14, 1, 5, 12, 9, 11, 4, 13, 0, 8, 15, 6, 3},
        {13, 8, 1, 6, 10, 3, 5, 15, 7, 12, 4, 11, 9, 2, 0, 14},
        {6, 12, 9, 0, 11, 7, 14, 4, 2, 13, 8, 10, 15, 5, 3, 1},
        {0, 5, 14, 8, 15, 6, 1, 10, 12, 3, 9, 2, 11, 13, 7, 4},
        {10, 2, 3, 14, 7, 13, 12, 0, 11, 9, 1, 4, 5, 8, 15, 6},
        {1, 12, 15, 6, 2, 8, 3, 7, 14, 5, 0, 10, 4, 11, 9, 13},
        {12, 9, 5, 14, 1, 7, 10, 0, 8, 15, 3, 11, 6, 2, 13, 4},
        {8, 3, 11, 6, 15, 13, 4, 9, 10, 1, 7, 12, 0, 14, 5, 2},
        {4, 10, 14, 13, 8, 2, 15, 7, 12, 5, 0, 1, 9, 11, 6, 3},
        {11, 7, 6, 12, 3, 9, 1, 14, 5, 0, 15, 8, 13, 4, 2, 10},
        {7, 12, 2, 9, 10, 15, 8, 13, 11, 4, 6, 0, 5, 1, 3, 14},
        {15, 5, 0, 3, 4, 11, 13, 8, 2, 7, 14, 9, 10, 6, 1, 12},
        {3, 14, 9, 10, 13, 6, 7, 12, 1, 8, 4, 2, 15, 5, 0, 11},
        {9, 6, 13, 5, 7, 0, 2, 11, 15, 14, 8, 3, 4, 10, 12, 1},
        {5, 1, 12, 8, 0, 14, 3, 10, 13, 9, 11, 6, 2, 7, 15, 4},
        {14, 4, 11, 1, 9, 3, 5, 12, 6, 15, 2, 10, 8, 7, 13, 0},
        {2, 8, 7, 15, 6, 12, 10, 4, 0, 13, 1, 5, 14, 9, 3, 11},
        {13, 11, 4, 2, 5, 8, 0, 14, 9, 6, 12, 3, 7, 15, 10, 1},
        {6, 15, 10, 9, 14, 1, 11, 5, 7, 12, 4, 13, 3, 0, 8, 2},
        {0, 2, 5, 10, 11, 4, 9, 13, 14, 3, 8, 15, 1, 12, 6, 7},
        {10, 12, 8, 4, 2, 7, 14, 6, 3, 1, 5, 0, 15, 13, 11, 9},
        {1, 8, 15, 11, 12, 6, 4, 0, 2, 10, 13, 7, 9, 3, 5, 14},
        {12, 13, 8, 3, 1, 5, 0, 11, 9, 14, 6, 7, 10, 4, 15, 2},
        {8, 4, 14, 10, 5, 15, 7, 9, 2, 12, 1, 13, 6, 0, 11, 3},
        {4, 1, 10, 6, 13, 9, 15, 12, 8, 3, 5, 2, 0, 14, 11, 7},
        {11, 6, 2, 15, 0, 10, 14, 4, 13, 7, 9, 1, 5, 12, 3, 8},
        {7, 15, 5, 9, 14, 2, 11, 1, 4, 8, 12, 0, 13, 6, 3, 10},
        {15, 10, 13, 8, 3, 4, 6, 14, 1, 5, 0, 11, 2, 9, 7, 12},
        {3, 9, 1, 7, 12, 11, 8, 5, 15, 6, 14, 4, 2, 10, 0, 13},
        {9, 7, 12, 14, 8, 13, 4, 10, 6, 0, 15, 3, 1, 5, 2, 11}
    },
    
    // 第三组映射表 (group 2)
    {
        {12, 4, 10, 7, 1, 15, 9, 3, 5, 0, 14, 11, 8, 6, 2, 13},
        {8, 11, 6, 14, 13, 5, 2, 10, 0, 9, 7, 12, 4, 1, 15, 3},
        {4, 1, 14, 2, 9, 12, 11, 15, 8, 7, 5, 10, 3, 6, 0, 13},
        {11, 7, 3, 9, 6, 13, 0, 14, 1, 4, 15, 8, 12, 5, 2, 10},
        {7, 15, 1, 13, 10, 8, 4, 12, 6, 2, 9, 0, 14, 5, 3, 11},
        {15, 3, 8, 5, 4, 11, 10, 1, 13, 6, 2, 14, 9, 7, 0, 12},
        {3, 9, 12, 14, 2, 7, 15, 6, 10, 1, 8, 5, 13, 0, 4, 11},
        {9, 6, 5, 1, 14, 10, 7, 12, 3, 13, 0, 15, 8, 2, 11, 4},
        {5, 13, 0, 11, 8, 4, 14, 9, 1, 7, 15, 3, 6, 10, 2, 12},
        {14, 8, 11, 4, 6, 12, 3, 5, 7, 15, 1, 0, 13, 9, 10, 2},
        {2, 4, 7, 15, 12, 13, 6, 10, 0, 8, 11, 9, 5, 1, 3, 14},
        {13, 10, 9, 6, 5, 0, 12, 8, 14, 3, 4, 1, 7, 11, 2, 15},
        {6, 15, 4, 10, 1, 9, 11, 2, 13, 8, 0, 14, 7, 5, 3, 12},
        {0, 2, 13, 8, 11, 6, 5, 14, 4, 12, 9, 3, 10, 15, 7, 1},
        {10, 12, 15, 3, 7, 2, 8, 0, 14, 1, 11, 6, 5, 4, 9, 13},
        {1, 7, 2, 14, 15, 10, 9, 4, 12, 5, 3, 8, 6, 13, 0, 11},
        {12, 1, 15, 10, 4, 9, 6, 2, 11, 5, 0, 14, 7, 8, 13, 3},
        {8, 14, 5, 3, 13, 1, 11, 7, 0, 12, 9, 6, 2, 10, 4, 15},
        {4, 11, 13, 9, 1, 7, 2, 15, 8, 14, 5, 0, 12, 3, 10, 6},
        {11, 6, 8, 14, 10, 4, 12, 0, 15, 2, 7, 1, 9, 13, 5, 3},
        {7, 3, 1, 12, 15, 8, 14, 5, 6, 11, 9, 4, 2, 10, 13, 0},
        {15, 10, 4, 6, 5, 13, 0, 12, 3, 8, 14, 7, 1, 9, 2, 11},
        {3, 9, 7, 10, 14, 12, 11, 1, 5, 6, 8, 15, 4, 2, 0, 13},
        {9, 7, 14, 5, 2, 10, 8, 13, 12, 0, 1, 3, 6, 15, 4, 11},
        {5, 0, 12, 8, 13, 6, 15, 10, 1, 14, 3, 9, 4, 7, 2, 11},
        {14, 4, 9, 2, 8, 11, 1, 13, 7, 15, 0, 5, 6, 3, 10, 12},
        {2, 13, 11, 7, 9, 0, 10, 4, 14, 6, 15, 8, 5, 1, 3, 12},
        {13, 8, 2, 15, 6, 3, 4, 11, 0, 7, 12, 10, 1, 14, 5, 9},
        {6, 15, 13, 1, 11, 9, 7, 5, 14, 4, 2, 8, 10, 0, 3, 12},
        {0, 5, 8, 12, 4, 14, 3, 9, 10, 1, 6, 13, 15, 7, 11, 2},
        {10, 2, 3, 6, 7, 15, 5, 12, 9, 13, 4, 0, 14, 1, 8, 11},
        {1, 12, 11, 4, 10, 2, 9, 0, 15, 8, 7, 13, 3, 6, 5, 14},
        {12, 10, 6, 9, 5, 1, 14, 2, 0, 15, 11, 7, 4, 8, 13, 3},
        {8, 5, 15, 4, 13, 7, 3, 10, 12, 6, 2, 14, 1, 0, 11, 9},
        {4, 14, 2, 11, 9, 12, 8, 15, 10, 1, 7, 5, 3, 6, 0, 13},
        {11, 1, 9, 13, 6, 10, 4, 0, 7, 15, 8, 14, 2, 5, 3, 12},
        {7, 3, 13, 10, 0, 15, 11, 5, 14, 8, 4, 12, 6, 1, 2, 9},
        {15, 8, 5, 7, 1, 4, 12, 13, 9, 3, 14, 6, 10, 2, 0, 11},
        {3, 7, 10, 14, 12, 6, 0, 9, 5, 11, 13, 8, 15, 4, 2, 1},
        {9, 11, 4, 6, 14, 2, 13, 1, 8, 0, 15, 3, 10, 7, 5, 12},
        {5, 13, 1, 0, 15, 9, 7, 12, 11, 4, 2, 8, 6, 10, 14, 3},
        {14, 4, 12, 2, 8, 11, 6, 10, 3, 15, 0, 1, 13, 5, 9, 7},
        {2, 9, 8, 15, 4, 3, 10, 7, 14, 12, 5, 1, 0, 11, 6, 13},
        {13, 6, 3, 1, 11, 14, 9, 0, 12, 5, 8, 10, 7, 2, 15, 4},
        {6, 0, 11, 14, 2, 8, 15, 4, 1, 13, 9, 3, 10, 7, 5, 12},
        {0, 15, 9, 5, 10, 6, 4, 13, 7, 2, 14, 12, 1, 8, 3, 11},
        {10, 2, 5, 3, 1, 12, 8, 15, 6, 7, 13, 0, 14, 9, 4, 11},
        {1, 14, 7, 12, 13, 0, 3, 11, 2, 9, 6, 5, 10, 4, 15, 8},
        {12, 13, 8, 3, 1, 5, 0, 11, 9, 14, 6, 7, 10, 4, 15, 2},
        {8, 4, 14, 10, 5, 15, 7, 9, 2, 12, 1, 13, 6, 0, 11, 3},
        {4, 1, 10, 6, 13, 9, 15, 12, 8, 3, 5, 2, 0, 14, 11, 7},
        {11, 6, 2, 15, 0, 10, 14, 4, 13, 7, 9, 1, 5, 12, 3, 8},
        {7, 15, 5, 9, 14, 2, 11, 1, 4, 8, 12, 0, 13, 6, 3, 10},
        {15, 10, 13, 8, 3, 4, 6, 14, 1, 5, 0, 11, 2, 9, 7, 12},
        {3, 9, 1, 7, 12, 11, 8, 5, 15, 6, 14, 4, 2, 10, 0, 13},
        {9, 7, 12, 14, 8, 13, 4, 10, 6, 0, 15, 3, 1, 5, 2, 11}
    },
    
    // 第四组映射表 (group 3)
    {
        {12, 1, 15, 10, 4, 9, 6, 2, 11, 5, 0, 14, 7, 8, 13, 3},
        {8, 14, 5, 3, 13, 1, 11, 7, 0, 12, 9, 6, 2, 10, 4, 15},
        {4, 11, 13, 9, 1, 7, 2, 15, 8, 14, 5, 0, 12, 3, 10, 6},
        {11, 6, 8, 14, 10, 4, 12, 0, 15, 2, 7, 1, 9, 13, 5, 3},
        {7, 3, 1, 12, 15, 8, 14, 5, 6, 11, 9, 4, 2, 10, 13, 0},
        {15, 10, 4, 6, 5, 13, 0, 12, 3, 8, 14, 7, 1, 9, 2, 11},
        {3, 9, 7, 10, 14, 12, 11, 1, 5, 6, 8, 15, 4, 2, 0, 13},
        {9, 7, 14, 5, 2, 10, 8, 13, 12, 0, 1, 3, 6, 15, 4, 11},
        {5, 0, 12, 8, 13, 6, 15, 10, 1, 14, 3, 9, 4, 7, 2, 11},
        {14, 4, 9, 2, 8, 11, 1, 13, 7, 15, 0, 5, 6, 3, 10, 12},
        {2, 13, 11, 7, 9, 0, 10, 4, 14, 6, 15, 8, 5, 1, 3, 12},
        {13, 8, 2, 15, 6, 3, 4, 11, 0, 7, 12, 10, 1, 14, 5, 9},
        {6, 15, 13, 1, 11, 9, 7, 5, 14, 4, 2, 8, 10, 0, 3, 12},
        {0, 5, 8, 12, 4, 14, 3, 9, 10, 1, 6, 13, 15, 7, 11, 2},
        {10, 2, 3, 6, 7, 15, 5, 12, 9, 13, 4, 0, 14, 1, 8, 11},
        {1, 12, 11, 4, 10, 2, 9, 0, 15, 8, 7, 13, 3, 6, 5, 14},
        {12, 10, 6, 9, 5, 1, 14, 2, 0, 15, 11, 7, 4, 8, 13, 3},
        {8, 5, 15, 4, 13, 7, 3, 10, 12, 6, 2, 14, 1, 0, 11, 9},
        {4, 14, 2, 11, 9, 12, 8, 15, 10, 1, 7, 5, 3, 6, 0, 13},
        {11, 1, 9, 13, 6, 10, 4, 0, 7, 15, 8, 14, 2, 5, 3, 12},
        {7, 3, 13, 10, 0, 15, 11, 5, 14, 8, 4, 12, 6, 1, 2, 9},
        {15, 8, 5, 7, 1, 4, 12, 13, 9, 3, 14, 6, 10, 2, 0, 11},
        {3, 7, 10, 14, 12, 6, 0, 9, 5, 11, 13, 8, 15, 4, 2, 1},
        {9, 11, 4, 6, 14, 2, 13, 1, 8, 0, 15, 3, 10, 7, 5, 12},
        {3, 12, 8, 5, 0, 14, 9, 11, 1, 13, 6, 7, 10, 4, 15, 2},
        {9, 7, 2, 13, 11, 15, 6, 4, 10, 0, 8, 12, 5, 1, 3, 14},
        {5, 15, 12, 6, 10, 3, 0, 14, 9, 2, 13, 1, 8, 4, 7, 11},
        {14, 4, 1, 7, 13, 8, 11, 2, 6, 15, 5, 3, 9, 10, 12, 0},
        {2, 11, 9, 14, 4, 7, 13, 10, 0, 12, 8, 15, 6, 5, 3, 1},
        {13, 3, 7, 0, 5, 11, 10, 12, 14, 1, 9, 6, 8, 2, 15, 4},
        {6, 0, 12, 13, 8, 2, 4, 15, 11, 7, 1, 5, 10, 14, 9, 3},
        {0, 9, 5, 12, 2, 10, 14, 3, 7, 13, 1, 8, 11, 6, 4, 15},
        {10, 1, 3, 9, 15, 8, 7, 4, 13, 12, 2, 6, 5, 0, 14, 11},
        {8, 11, 4, 10, 1, 13, 14, 6, 9, 3, 7, 15, 2, 0, 5, 12},
        {4, 9, 15, 12, 6, 8, 2, 10, 1, 14, 5, 7, 13, 3, 0, 11},
        {11, 6, 13, 5, 14, 2, 0, 12, 8, 7, 15, 1, 9, 4, 3, 10},
        {7, 3, 1, 9, 12, 10, 15, 5, 4, 8, 6, 13, 0, 14, 2, 11},
        {15, 13, 8, 2, 5, 0, 11, 14, 3, 9, 4, 6, 1, 7, 10, 12},
        {3, 5, 11, 7, 13, 12, 9, 0, 10, 1, 15, 8, 4, 6, 2, 14},
        {9, 14, 6, 1, 8, 11, 7, 13, 0, 15, 2, 5, 10, 4, 12, 3},
        {5, 0, 13, 9, 2, 4, 8, 12, 14, 11, 1, 3, 7, 10, 15, 6},
        {14, 11, 4, 10, 8, 15, 3, 1, 6, 12, 0, 9, 5, 7, 13, 2},
        {2, 7, 10, 14, 1, 5, 12, 9, 11, 4, 13, 0, 8, 15, 6, 3},
        {13, 8, 1, 6, 10, 3, 5, 15, 7, 12, 4, 11, 9, 2, 0, 14},
        {6, 12, 9, 0, 11, 7, 14, 4, 2, 13, 8, 10, 15, 5, 3, 1},
        {0, 4, 14, 8, 15, 6, 1, 10, 12, 5, 3, 2, 11, 13, 7, 9},
        {10, 2, 5, 13, 3, 9, 6, 11, 0, 8, 14, 4, 7, 12, 15, 1},
        {8, 7, 14, 3, 1, 13, 10, 5, 0, 15, 6, 9, 12, 4, 2, 11},
        {4, 11, 1, 8, 13, 6, 15, 9, 2, 14, 7, 5, 10, 0, 12, 3},
        {11, 14, 9, 6, 0, 4, 3, 12, 7, 1, 13, 8, 5, 10, 2, 15},
        {7, 5, 13, 10, 15, 2, 8, 12, 6, 3, 1, 14, 9, 0, 4, 11},
        {15, 12, 5, 4, 8, 10, 1, 7, 11, 2, 0, 13, 6, 9, 14, 3},
        {3, 9, 12, 14, 4, 7, 11, 0, 5, 6, 8, 1, 15, 2, 10, 13},
        {9, 3, 7, 15, 11, 13, 0, 6, 14, 4, 2, 12, 8, 5, 1, 10},
        {5, 13, 2, 0, 14, 8, 12, 10, 1, 7, 9, 3, 6, 11, 4, 15},
        {14, 8, 0, 15, 6, 3, 5, 13, 4, 12, 11, 7, 2, 1, 9, 10},
        {2, 4, 11, 9, 1, 15, 13, 8, 10, 6, 3, 14, 5, 12, 7, 0},
        {13, 6, 8, 2, 10, 12, 7, 14, 3, 5, 0, 11, 1, 9, 15, 4},
        {6, 0, 15, 13, 5, 11, 9, 4, 8, 1, 14, 2, 12, 7, 10, 3},
        {0, 15, 4, 6, 12, 9, 2, 10, 7, 14, 13, 5, 11, 3, 8, 1},
        {10, 1, 3, 14, 7, 0, 12, 5, 15, 8, 4, 6, 9, 11, 2, 13},
        {8, 3, 11, 6, 15, 13, 4, 9, 10, 1, 7, 12, 0, 14, 5, 2},
        {4, 10, 14, 13, 8, 2, 15, 7, 12, 5, 0, 1, 9, 11, 6, 3},
        {11, 7, 6, 12, 3, 9, 1, 14, 5, 0, 15, 8, 13, 4, 2, 10}
    }
};

// CRC-16计算表
static const u16 cipher_crc_table[256] = {
    0x63, 0x7C, 0x77, 0x7B, 0xF2, 0x6B, 0x6F, 0xC5, 0x30, 0x01, 0x67, 0x2B, 0xFE, 0xD7, 0xAB, 0x76,
    0xCA, 0x82, 0xC9, 0x7D, 0xFA, 0x59, 0x47, 0xF0, 0xAD, 0xD4, 0xA2, 0xAF, 0x9C, 0xA4, 0x72, 0xC0,
    0xB7, 0xFD, 0x93, 0x26, 0x36, 0x3F, 0xF7, 0xCC, 0x34, 0xA5, 0xE5, 0xF1, 0x71, 0xD8, 0x31, 0x15,
    0x04, 0xC7, 0x23, 0xC3, 0x18, 0x96, 0x05, 0x9A, 0x07, 0x12, 0x80, 0xE2, 0xEB, 0x27, 0xB2, 0x75,
    0x09, 0x83, 0x2C, 0x1A, 0x1B, 0x6E, 0x5A, 0xA0, 0x52, 0x3B, 0xD6, 0xB3, 0x29, 0xE3, 0x2F, 0x84,
    0x53, 0xD1, 0x00, 0xED, 0x20, 0xFC, 0xB1, 0x5B, 0x6A, 0xCB, 0xBE, 0x39, 0x4A, 0x4C, 0x58, 0xCF,
    0xD0, 0xEF, 0xAA, 0xFB, 0x43, 0x4D, 0x33, 0x85, 0x45, 0xF9, 0x02, 0x7F, 0x50, 0x3C, 0x9F, 0xA8,
    0x51, 0xA3, 0x40, 0x8F, 0x92, 0x9D, 0x38, 0xF5, 0xBC, 0xB6, 0xDA, 0x21, 0x10, 0xFF, 0xF3, 0xD2,
    0xCD, 0x0C, 0x13, 0xEC, 0x5F, 0x97, 0x44, 0x17, 0xC4, 0xA7, 0x7E, 0x3D, 0x64, 0x5D, 0x19, 0x73,
    0x60, 0x81, 0x4F, 0xDC, 0x22, 0x2A, 0x90, 0x88, 0x46, 0xEE, 0xB8, 0x14, 0xDE, 0x5E, 0x0B, 0xDB,
    0xE0, 0x32, 0x3A, 0x0A, 0x49, 0x06, 0x24, 0x5C, 0xC2, 0xD3, 0xAC, 0x62, 0x91, 0x95, 0xE4, 0x79,
    0xE7, 0xC8, 0x37, 0x6D, 0x8D, 0xD5, 0x4E, 0xA9, 0x6C, 0x56, 0xF4, 0xEA, 0x65, 0x7A, 0xAE, 0x08,
    0xBA, 0x78, 0x25, 0x2E, 0x1C, 0xA6, 0xB4, 0xC6, 0xE8, 0xDD, 0x74, 0x1F, 0x4B, 0xBD, 0x8B, 0x8A,
    0x70, 0x3E, 0xB5, 0x66, 0x48, 0x03, 0xF6, 0x0E, 0x61, 0x35, 0x57, 0xB9, 0x86, 0xC1, 0x1D, 0x9E,
    0xE1, 0xF8, 0x98, 0x11, 0x69, 0xD9, 0x8E, 0x94, 0x9B, 0x1E, 0x87, 0xE9, 0xCE, 0x55, 0x28, 0xDF,
    0x8C, 0xA1, 0x89, 0x0D, 0xBF, 0xE6, 0x42, 0x68, 0x41, 0x99, 0x2D, 0x0F, 0xB0, 0x54, 0xBB, 0x16
};

// S盒用于非线性变换
static const u16 cipher_sbox[256] = {
    0x0000, 0xC0C1, 0xC181, 0x0140, 0xC301, 0x03C0, 0x0280, 0xC241,
     0xC601, 0x06C0, 0x0780, 0xC741, 0x0500, 0xC5C1, 0xC481, 0x0440,
     0xCC01, 0x0CC0, 0x0D80, 0xCD41, 0x0F00, 0xCFC1, 0xCE81, 0x0E40,
     0x0A00, 0xCAC1, 0xCB81, 0x0B40, 0xC901, 0x09C0, 0x0880, 0xC841,
     0xD801, 0x18C0, 0x1980, 0xD941, 0x1B00, 0xDBC1, 0xDA81, 0x1A40,
     0x1E00, 0xDEC1, 0xDF81, 0x1F40, 0xDD01, 0x1DC0, 0x1C80, 0xDC41,
     0x1400, 0xD4C1, 0xD581, 0x1540, 0xD701, 0x17C0, 0x1680, 0xD641,
     0xD201, 0x12C0, 0x1380, 0xD341, 0x1100, 0xD1C1, 0xD081, 0x1040,
     0xF001, 0x30C0, 0x3180, 0xF141, 0x3300, 0xF3C1, 0xF281, 0x3240,
     0x3600, 0xF6C1, 0xF781, 0x3740, 0xF501, 0x35C0, 0x3480, 0xF441,
     0x3C00, 0xFCC1, 0xFD81, 0x3D40, 0xFF01, 0x3FC0, 0x3E80, 0xFE41,
     0xFA01, 0x3AC0, 0x3B80, 0xFB41, 0x3900, 0xF9C1, 0xF881, 0x3840,
     0x2800, 0xE8C1, 0xE981, 0x2940, 0xEB01, 0x2BC0, 0x2A80, 0xEA41,
     0xEE01, 0x2EC0, 0x2F80, 0xEF41, 0x2D00, 0xEDC1, 0xEC81, 0x2C40,
     0xE401, 0x24C0, 0x2580, 0xE541, 0x2700, 0xE7C1, 0xE681, 0x2640,
     0x2200, 0xE2C1, 0xE381, 0x2340, 0xE101, 0x21C0, 0x2080, 0xE041,
     0xA001, 0x60C0, 0x6180, 0xA141, 0x6300, 0xA3C1, 0xA281, 0x6240,
     0x6600, 0xA6C1, 0xA781, 0x6740, 0xA501, 0x65C0, 0x6480, 0xA441,
     0x6C00, 0xACC1, 0xAD81, 0x6D40, 0xAF01, 0x6FC0, 0x6E80, 0xAE41,
     0xAA01, 0x6AC0, 0x6B80, 0xAB41, 0x6900, 0xA9C1, 0xA881, 0x6840,
     0x7800, 0xB8C1, 0xB981, 0x7940, 0xBB01, 0x7BC0, 0x7A80, 0xBA41,
     0xBE01, 0x7EC0, 0x7F80, 0xBF41, 0x7D00, 0xBDC1, 0xBC81, 0x7C40,
     0xB401, 0x74C0, 0x7580, 0xB541, 0x7700, 0xB7C1, 0xB681, 0x7640,
     0x7200, 0xB2C1, 0xB381, 0x7340, 0xB101, 0x71C0, 0x7080, 0xB041,
     0x5000, 0x90C1, 0x9181, 0x5140, 0x9301, 0x53C0, 0x5280, 0x9241,
     0x9601, 0x56C0, 0x5780, 0x9741, 0x5500, 0x95C1, 0x9481, 0x5440,
     0x9C01, 0x5CC0, 0x5D80, 0x9D41, 0x5F00, 0x9FC1, 0x9E81, 0x5E40,
     0x5A00, 0x9AC1, 0x9B81, 0x5B40, 0x9901, 0x59C0, 0x5880, 0x9841,
     0x8801, 0x48C0, 0x4980, 0x8941, 0x4B00, 0x8BC1, 0x8A81, 0x4A40,
     0x4E00, 0x8EC1, 0x8F81, 0x4F40, 0x8D01, 0x4DC0, 0x4C80, 0x8C41,
     0x4400, 0x84C1, 0x8581, 0x4540, 0x8701, 0x47C0, 0x4680, 0x8641,
     0x8201, 0x42C0, 0x4380, 0x8341, 0x4100, 0x81C1, 0x8081, 0x4040
};

const uint16_t cipher_node_base_map[32] = {
    0x4D9F, 0x2A3C, 0x7E1B, 0x5678, 0x1029, 0x38BC, 0x6F0A, 0x97DE,
    0xAF12, 0x83C5, 0x2760, 0xE194, 0xCD8B, 0xF4A7, 0x3056, 0x1E2D,
    0xB571, 0x624F, 0x9C83, 0x41AD, 0x7B3E, 0x0965, 0xD8FE, 0xA30C,
    0x59EB, 0x2074, 0xF618, 0xC2B9, 0x8D42, 0xE7A0, 0x3B5D, 0x1496
};

u16 cipher_generate_base(u16 a, u16 b)
{
    // 并行计算两个索引
    u8 idx1 = (a ^ b) & 0x1F;
    u8 idx2 = ((a >> 8) + (b & 0xFF)) & 0x1F;
    
    // 并行访问数组（减少依赖）
    u16 val1 = cipher_node_base_map[idx1];
    u16 val2 = cipher_node_base_map[idx2];
    
    // 快速位操作（减少临时变量）
    u16 merged = ((a >> 8) << 8) | (b & 0xFF);  // 合并a高8位和b低8位
    u16 cross = ((b >> 8) << 8) | (a & 0xFF);   // 合并b高8位和a低8位
    
    // 合并并简化位操作（减少指令数）
    u16 temp = ((val1 ^ merged) << 3) | ((val2 ^ cross) >> 5);
    
    // 使用循环移位（减少分支）
    u16 rotated = (temp << 7) | (temp >> 9);
    
    // 最终结果计算（减少冗余掩码）
    return (rotated ^ val1) ^ (a + b);
}  

// 计算CRC-16校验值
u16 cipher_calculate_crc(uint16_t value) {
    u16 crc = 0xFFFF;
    crc = (crc >> 8) ^ cipher_crc_table[(crc ^ (value >> 8)) & 0xFF];
    crc = (crc >> 8) ^ cipher_crc_table[(crc ^ (value & 0xFF)) & 0xFF];
    return crc;
}

// 复杂转换函数
u32 cipher_complex_convert(u16 base_value, u8 rule)
{
    // 步骤1: 使用规则的高2位选择映射表组
    int group = (rule >> 6) & 0x03;
    
    // 步骤2: 使用规则的中间4位选择映射表索引
    int table_index = (rule >> 2) & 0x3F;
    
    // 步骤3: 对基础值进行初始映射
    u16 mapped_value = 0;
    for (int i = 0; i < 4; i++) {
        u8 nibble = (base_value >> (i * 4)) & 0xF;
        mapped_value |= cipher_mapping_tables[group][table_index][nibble] << (i * 4);
    }
    
    // 步骤4: 计算基础值的CRC-16校验
    u16 crc = cipher_calculate_crc(base_value);
    
    // 步骤5: 使用规则的低2位决定变换路径
    u32 intermediate = 0;
    if ((rule & 0x03) == 0) {
        // 路径A: 组合映射值和CRC
        intermediate = ((u32)mapped_value << 16) | crc;
    } else if ((rule & 0x03) == 1) {
        // 路径B: 交叉组合映射值和CRC
        intermediate = ((u32)(mapped_value & 0xFF) << 24) | 
                       ((u32)(crc & 0xFF) << 16) | 
                       ((u32)(mapped_value >> 8) << 8) | 
                       (crc >> 8);
    } else if ((rule & 0x03) == 2) {
        // 路径C: 异或组合
        intermediate = ((u32)mapped_value << 16) ^ ((u32)crc << 8) ^ base_value;
    } else {
        // 路径D: 复杂组合
        intermediate = ((u32)(mapped_value ^ crc) << 16) | 
                       ((u32)(mapped_value & crc) << 8) | 
                       (mapped_value | crc);
    }
    
    // 步骤6: 使用规则字节生成掩码
    u32 mask = 0;
    for (int i = 0; i < 8; i++) {
        if (rule & (1 << i)) {
            mask |= 0xFFFFFFFF >> (i * 4);
        }
    }
    
    // 步骤7: 应用掩码
    intermediate &= mask;
    
    // 步骤8: 非线性变换
    u32 transformed = 0;
    for (int i = 0; i < 4; i++) {
        u8 byte = (intermediate >> (i * 8)) & 0xFF;
        transformed |= (u32)cipher_sbox[byte] << (i * 8);
    }
    
    // 步骤9: 最终混合
    u32 result = transformed;
    
    // 步骤10: 根据规则的奇偶性决定最终调整
    if (rule & 0x01) {
        result = (result >> 16) | (result << 16);
    }
    
    return result;
}    

#endif
/***************************************************************************************
* Function: 	get_crc8
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   u8 get_crc8(const void *Buf, u32 Len)
{
    u8 *input = (u8*)Buf;
    u8 fcs = (u8)0xFF;
    s32 i;
    for (i = 0; i < (s32)Len; i++)
        fcs = R_CRCTABLE[fcs ^ (u8)input[i]];

    return (u8) (0xFF - fcs);
}

/***************************************************************************************
* Function: 	checkFcsValue
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_    BOOL checkFcsValue(u8 *pSduHdr,u32 hdrlen,u8 fcsEpt)
{
	u8 crcValue = 0;

	crcValue = get_crc8(pSduHdr,hdrlen);

	return (fcsEpt == crcValue)?(TRUE):(FALSE); 
}


/***************************************************************************************
* Function: 	save_dmaInfo
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_  
int save_dmaInfo(u8 *pdata,u32 len)
{
	if (gstPduUlDmaInfo.pduUnitCnt >= PDU_DMA_UL_SEG_MAX_COUNT)
	{
		plLog(ERR, "%s error discard\n", __func__);
		return -1;
	}
	
	gstPduUlDmaInfo.astPduSegUnit[gstPduUlDmaInfo.pduUnitCnt].pDataSeg = pdata;
	gstPduUlDmaInfo.astPduSegUnit[gstPduUlDmaInfo.pduUnitCnt].dataSegLen = len;

	gstPduUlDmaInfo.pduUnitCnt++;

	return 0;
}
/***************************************************************************************
* Function: 	reset_dmaInfo
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_  
void reset_dmaInfo()
{
    gstPduUlDmaInfo.pduUnitCnt = 0;
}

/***************************************************************************************
* Function: 	get_macPduHdrFCS_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_    u8 get_macPduHdrFCS_lineMem(const u8* pData,u32 length)
{
    u8 crcValue = 0;

    crcValue = get_crc8(pData,length);
    plLog(TRC, "%s crcValue:%d\n", __func__, crcValue);
    
    return crcValue;
}
/***************************************************************************************
* Function: 	mac_packDataSduHdr_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		hdrlen //sdu data header
*
* Description:	
***************************************************************************************/
u32 mac_packDataSduHdr_lineMem(u8 sduType, tDataSduHeader *pDataSduHdr,u8 *pSduHdrBuffer,u32 bufferLen)
{
	//u32 sduHdrLen = 0;
	tCodec_Context encodetcodec_Context = {0};
	tCodec_Context *pContext = &encodetcodec_Context;
		
	codec_ContexInit( pContext, pSduHdrBuffer,bufferLen);

	codec_PutBits(pContext, 6,pDataSduHdr->initSrcID);
	codec_PutBits(pContext, 6,pDataSduHdr->initDestID);
	codec_PutBits(pContext, 10,pDataSduHdr->initSendSduSN);
	codec_PutBits(pContext, 5,pDataSduHdr->routeHopMax);
	codec_PutBits(pContext, 5,pDataSduHdr->routeHopRemains);
    codec_PutBits(pContext, 16,pDataSduHdr->sduSendSN);    
    codec_PutBits(pContext, 2,pDataSduHdr->sduFragTag);
    codec_PutBits(pContext, 1,pDataSduHdr->macIdOptFlag);
    codec_PutBits(pContext, 2,pDataSduHdr->priority);
    codec_PutBits(pContext, 1,pDataSduHdr->cipherFlag);
    codec_PutBits(pContext, 1,pDataSduHdr->reSegFI); 
    codec_PutBits(pContext, 1,pDataSduHdr->reSegLastFlag); 
    	
    if(pDataSduHdr->reSegFI)
    {
        codec_PutBits(pContext, 16, pDataSduHdr->reSegOffSet);
        codec_PutBits(pContext, 16, pDataSduHdr->reSegOrgSduPayLen);
    }
    if(pDataSduHdr->cipherFlag)
    {
        codec_PutBits(pContext, 8,pDataSduHdr->cipherInfo);
    }
	

	if (pDataSduHdr->macIdOptFlag)
	{
		codec_PutLongBits(pContext, MAC_ADDRESS_LENGTH*8, pDataSduHdr->initSrcNodeMacAddr);
		codec_PutLongBits(pContext, MAC_ADDRESS_LENGTH*8, pDataSduHdr->initDestNodeMacAddr);
	}

	return codec_getDataSize(pContext);
		
}

u32 mac_packDataSduHdr_lineMem_tx_opt(u8 sduType, tDataSduInfo *pDataSduHdr,u8 *pSduHdrBuffer,u32 bufferLen)
{
    u32 sduHdrBufferLen = 0;
    
    // 组合前5个字段为一个32位整数
    u32 header_high_32 = (pDataSduHdr->initSrcID << 26) |
                      (pDataSduHdr->initDestID << 20) |
                      (pDataSduHdr->initSendSduSN << 10) |
                      (pDataSduHdr->routeHopMax << 5) |
                      pDataSduHdr->routeHopRemains;
    
    // 按大端序写入32位头部
    pSduHdrBuffer[0] = (header_high_32 >> 24) & 0xFF;  // 字节0: srcID[5:0] + destID[5:4]
    pSduHdrBuffer[1] = (header_high_32 >> 16) & 0xFF;  // 字节1: destID[3:0] + sduSN[9:6]
    pSduHdrBuffer[2] = (header_high_32 >> 8)  & 0xFF;  // 字节2: sduSN[5:0] + routeHopMax[4:3]
    pSduHdrBuffer[3] = header_high_32 & 0xFF;          // 字节3: routeHopMax[2:0] + routeHopRemains[4:0]

    sduHdrBufferLen += 4;

    pSduHdrBuffer[4] = (pDataSduHdr->sduSendSN >> 8) & 0xFF;
    pSduHdrBuffer[5] = pDataSduHdr->sduSendSN & 0xFF;
    sduHdrBufferLen += 2;


	pSduHdrBuffer[6] = (pDataSduHdr->sduFragTag << 6) |
                       (pDataSduHdr->macIdOptFlag << 5) |
                       (pDataSduHdr->priority << 3) |
                       (pDataSduHdr->cipherFlag << 2) |
                       (pDataSduHdr->reSegFI << 1) |
                       (pDataSduHdr->reSegLastFlag);

    sduHdrBufferLen += 1;

    if(pDataSduHdr->reSegFI)
    {
        pSduHdrBuffer[sduHdrBufferLen] = (pDataSduHdr->reSegOffSet >> 8) & 0xFF;
        sduHdrBufferLen += 1;
        
        pSduHdrBuffer[sduHdrBufferLen] = pDataSduHdr->reSegOffSet & 0xFF;
        sduHdrBufferLen += 1;

        pSduHdrBuffer[sduHdrBufferLen] = (pDataSduHdr->reSegOrgSduPayLen >> 8) & 0xFF;
        sduHdrBufferLen += 1;
        
        pSduHdrBuffer[sduHdrBufferLen] = pDataSduHdr->reSegOrgSduPayLen & 0xFF;
        sduHdrBufferLen += 1;
    }

    if(pDataSduHdr->cipherFlag)
    {
        pSduHdrBuffer[sduHdrBufferLen] = pDataSduHdr->cipherInfo;
        sduHdrBufferLen += 1;
    }
        
	    // 复制MAC地址
		if (pDataSduHdr->macIdOptFlag)
		{	    
		    memcpy(pSduHdrBuffer + sduHdrBufferLen,  pDataSduHdr->initSrcNodeMacAddr, 6);
            sduHdrBufferLen += 6;

		    memcpy(pSduHdrBuffer + sduHdrBufferLen, pDataSduHdr->initDestNodeMacAddr, 6);
            sduHdrBufferLen += 6;
	}    

    return sduHdrBufferLen;

    
}
/***************************************************************************************
* Function: 	mac_packDataSduHdr_lineMem_tx
*
* Parameters:  
*				
*				
*
* Returns:		hdrlen //sdu data header
*
* Description:	
***************************************************************************************/
u32 mac_packDataSduHdr_lineMem_tx(u8 sduType, tDataSduInfo *pDataSduHdr,u8 *pSduHdrBuffer,u32 bufferLen)
{
	//u32 sduHdrLen = 0;
	tCodec_Context encodetcodec_Context = {0};
	tCodec_Context *pContext = &encodetcodec_Context;
		
	codec_ContexInit( pContext, pSduHdrBuffer,bufferLen);

	codec_PutBits(pContext, 6,pDataSduHdr->initSrcID);
	codec_PutBits(pContext, 6,pDataSduHdr->initDestID);
	codec_PutBits(pContext, 10,pDataSduHdr->initSendSduSN);
	codec_PutBits(pContext, 5,pDataSduHdr->routeHopMax);
	codec_PutBits(pContext, 5,pDataSduHdr->routeHopRemains);

    codec_PutBits(pContext, 16,pDataSduHdr->sduSendSN); 

    codec_PutBits(pContext, 2,pDataSduHdr->sduFragTag);
    codec_PutBits(pContext, 1,pDataSduHdr->macIdOptFlag);
    codec_PutBits(pContext, 2,pDataSduHdr->priority);
    codec_PutBits(pContext, 1,pDataSduHdr->cipherFlag);
    codec_PutBits(pContext, 1,pDataSduHdr->reSegFI);
    codec_PutBits(pContext, 1,pDataSduHdr->reSegLastFlag);
    	
    if(pDataSduHdr->reSegFI)
    {
        codec_PutBits(pContext, 16, pDataSduHdr->reSegOffSet);
        codec_PutBits(pContext, 16, pDataSduHdr->reSegOrgSduPayLen);
    }

    if(pDataSduHdr->cipherFlag)
    {
        codec_PutBits(pContext, 8, pDataSduHdr->cipherInfo);
    }

	if (pDataSduHdr->macIdOptFlag)
	{
		codec_PutLongBits(pContext, MAC_ADDRESS_LENGTH*8, pDataSduHdr->initSrcNodeMacAddr);
		codec_PutLongBits(pContext, MAC_ADDRESS_LENGTH*8, pDataSduHdr->initDestNodeMacAddr);
	}

	return codec_getDataSize(pContext);
		
}

/***************************************************************************************
* Function: 	mac_unPackDataSduHdr_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		hdrLen
*
* Description:	
***************************************************************************************/
u32 mac_unPackDataSduHdr_lineMem(u8 sduType,tDataSduHeader *pDataSduHdr,u8 *pPayLoad,u32 payLoadLen)
{
	//u32 sduHdrLen = 0;
	//u32 unPackOffset = 0;

	tCodec_Context encodetcodec_Context = {0};
	tCodec_Context *pContext = &encodetcodec_Context;

	codec_ContexInit( pContext, pPayLoad,payLoadLen);

	pDataSduHdr->initSrcID = codec_GetBits(pContext, 6);
	pDataSduHdr->initDestID = codec_GetBits(pContext, 6);
	pDataSduHdr->initSendSduSN = codec_GetBits(pContext, 10);
	pDataSduHdr->routeHopMax = codec_GetBits(pContext, 5);
	pDataSduHdr->routeHopRemains = codec_GetBits(pContext, 5);
    pDataSduHdr->sduSendSN = codec_GetBits(pContext, 16);
    pDataSduHdr->sduFragTag = codec_GetBits(pContext, 2);
    pDataSduHdr->macIdOptFlag = codec_GetBits(pContext, 1);
    pDataSduHdr->priority = codec_GetBits(pContext, 2);
    pDataSduHdr->cipherFlag = codec_GetBits(pContext, 1);
    pDataSduHdr->reSegFI = codec_GetBits(pContext, 1);
    pDataSduHdr->reSegLastFlag = codec_GetBits(pContext, 1);

    if(pDataSduHdr->reSegFI)
    {
        pDataSduHdr->reSegOffSet = codec_GetBits(pContext, 16);        
        pDataSduHdr->reSegOrgSduPayLen = codec_GetBits(pContext, 16);
    }
    
    if(pDataSduHdr->cipherFlag)
    {
        pDataSduHdr->cipherInfo = codec_GetBits(pContext, 8);        
    }
    
	if (pDataSduHdr->macIdOptFlag)
	{
		codec_GetLongBits(pContext,MAC_ADDRESS_LENGTH*8,pDataSduHdr->initSrcNodeMacAddr);
		codec_GetLongBits(pContext,MAC_ADDRESS_LENGTH*8,pDataSduHdr->initDestNodeMacAddr);
	}

	return codec_getDataSize(pContext);
		
}
/***************************************************************************************
* Function: 	mac_packArqSdu_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
u16 mac_packArqSdu_lineMem(u8 sduType,void *pArqSduInfo,u8 *pArqBuffer,u16 bufferLen)
{
	//u32 sduLen = 0;
	tCodec_Context encodetcodec_Context = {0};
    tCodec_Context *pContext = &encodetcodec_Context;

	codec_ContexInit( pContext, pArqBuffer,bufferLen);
	
	switch(sduType)
	{
		case SDU_TYPE_ARQ_FEEDBACK:
        {
        	tArqFeedBackSduInfo *pFeedBackInfo = (tArqFeedBackSduInfo *)pArqSduInfo;
            int index = 0;

            codec_PutBits(pContext, 6,pFeedBackInfo->sendID);
            codec_PutBits(pContext, 6,pFeedBackInfo->receiveID);
            codec_PutBits(pContext, 10,pFeedBackInfo->sduSN);
            codec_PutBits(pContext, 10,pFeedBackInfo->receiveWindows);
            codec_PutBits(pContext, 6, pFeedBackInfo->sduFeedBackMapNumIdx);
            codec_PutBits(pContext, 6, pFeedBackInfo->rsv);
            codec_PutBits(pContext, 4, pFeedBackInfo->rsv1);
            plLog(TRC, "%s sduFeedBackMapNumIdx:%d,shiftRegisterLength:%d\n", __func__,pFeedBackInfo->sduFeedBackMapNumIdx,pContext->shiftRegisterLength);

            for (index = 0; index < pFeedBackInfo->sduFeedBackMapNumIdx+1; index++)
            {
                codec_PutBits(pContext, 16,pFeedBackInfo->feedBackMap[index]);
            }

            // hijack receiveWindows and rsv to represent arq token.


            codec_FlushBuffer(pContext);  // can be deleted if rsv is put into the data package.
            
        }break;
        
        case SDU_TYPE_ARQ_DISCARD:
        {
        	tArqDiscardSduInfo *pDiscardInfo = (tArqDiscardSduInfo *)pArqSduInfo;
            int index = 0;
            
            plLog(INF, "%s shiftRegisterLength:%d\n", __func__,pContext->shiftRegisterLength);
            codec_PutBits(pContext, 6,pDiscardInfo->sendID);
            codec_PutBits(pContext, 6,pDiscardInfo->receiveID);
            codec_PutBits(pContext, 10,pDiscardInfo->discardSduSN);
            codec_PutBits(pContext, 6,pDiscardInfo->sduDiscardMapNumIdx);
            codec_PutBits(pContext, 4,pDiscardInfo->rsv);
            plLog(INF, "%s sendID:%d,sduDiscardMapNumIdx:%d\n", __func__,pDiscardInfo->sendID,pDiscardInfo->sduDiscardMapNumIdx);

            for (index = 0; index < pDiscardInfo->sduDiscardMapNumIdx+1; index++)
            {
                codec_PutBits(pContext, 16,pDiscardInfo->discardMap[index]);
            }

        }break;
        case SDU_TYPE_ARQ_RESET:
        {
        	tArqResetSduInfo *pResetInfo = (tArqResetSduInfo *)pArqSduInfo;
			
            codec_PutBits(pContext, 6,pResetInfo->sendID);
            codec_PutBits(pContext, 6,pResetInfo->receiveID);
            codec_PutBits(pContext, 4,pResetInfo->resetReason);
        }break;
	}
 

	return codec_getDataSize(pContext);
        
}
/***************************************************************************************
* Function: 	mac_unPackArqSdu_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
u32 mac_unPackArqSdu_lineMem(u8 sduType,void *pArqSduInfo,u8 *pPayLoad,u32 payLoadLen)
{
	//u32 sduLen = 0;
	tCodec_Context encodetcodec_Context = {0};
	tCodec_Context *pContext = &encodetcodec_Context;

	codec_ContexInit( pContext, pPayLoad,payLoadLen);
	
	switch(sduType)
	{
		case SDU_TYPE_ARQ_FEEDBACK:
		{
			tArqFeedBackSduInfo *pFeedBackInfo = (tArqFeedBackSduInfo *)pArqSduInfo;
			int index = 0;
			
			pFeedBackInfo->sendID = codec_GetBits(pContext, 6);
			pFeedBackInfo->receiveID = codec_GetBits(pContext, 6);
			pFeedBackInfo->sduSN = codec_GetBits(pContext, 10);
			pFeedBackInfo->receiveWindows = codec_GetBits(pContext, 10);
            
			pFeedBackInfo->sduFeedBackMapNumIdx = codec_GetBits(pContext, 6);
			plLog(TRC, "%s sduFeedBackMapNumIdx:%d,shiftRegisterLength:%d\n", __func__,pFeedBackInfo->sduFeedBackMapNumIdx,pContext->shiftRegisterLength);
			pFeedBackInfo->rsv = codec_GetBits(pContext, 6);//rsv
			pFeedBackInfo->rsv1 = codec_GetBits(pContext, 4);//rsv

			for (index = 0; index < pFeedBackInfo->sduFeedBackMapNumIdx+1; index++)
			{
				pFeedBackInfo->feedBackMap[index] = codec_GetBits(pContext, 16);
			}

                   // Hijack receiveWindows and rsv for am arq resetting token.
                   // TODO: might need to review the hijack method. [Boris]

			
		}break;
		
		case SDU_TYPE_ARQ_DISCARD:
		{
			tArqDiscardSduInfo *pDiscardInfo = (tArqDiscardSduInfo *)pArqSduInfo;
			int index = 0;
			
			plLog(INF, "%s shiftRegisterLength:%d\n", __func__,pContext->shiftRegisterLength);
			pDiscardInfo->sendID = codec_GetBits(pContext, 6);
			pDiscardInfo->receiveID = codec_GetBits(pContext, 6);
			pDiscardInfo->discardSduSN = codec_GetBits(pContext, 10);
			pDiscardInfo->sduDiscardMapNumIdx = codec_GetBits(pContext, 6);
			pDiscardInfo->rsv = codec_GetBits(pContext, 4);
			plLog(INF, "%s sendID:%d,sduDiscardMapNumIdx:%d\n", __func__,pDiscardInfo->sendID,pDiscardInfo->sduDiscardMapNumIdx);

			for (index = 0; index < pDiscardInfo->sduDiscardMapNumIdx+1; index++)
			{
				pDiscardInfo->discardMap[index] = codec_GetBits(pContext, 16);
			}

		}break;
		case SDU_TYPE_ARQ_RESET:
		{
			tArqResetSduInfo *pResetInfo = (tArqResetSduInfo *)pArqSduInfo;
			
			pResetInfo->sendID = codec_GetBits(pContext, 6);
			pResetInfo->receiveID = codec_GetBits(pContext, 6);
			pResetInfo->resetReason = codec_GetBits(pContext, 4);
		}break;
	}
 

	return codec_getDataSize(pContext);
		
}
/***************************************************************************************
* Function: 	get_macPduHeaderLen_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
u32 get_macPduHeaderLen_lineMem(tMac_TB_Info *pstMacUlTbInfo)
{
	u32 macPduHeaderlen = 0;
	u32 sduCnt = 0;
	//u32 index = 0;

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH)
	{
		if (!pstMacUlTbInfo->netCfgValidFlag)
			plLog(ERR, "%s netCfgValidFlag:%d is invalid\n", __func__,pstMacUlTbInfo->netCfgValidFlag);
		sduCnt++;
	}
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH)
	{
		sduCnt += pstMacUlTbInfo->netCtrlSduCnt;
		sduCnt += pstMacUlTbInfo->netBtwDiffSduCnt;
	}

	//if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		sduCnt += pstMacUlTbInfo->arqSduCnt;
	}

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		sduCnt += pstMacUlTbInfo->dataSduCnt;
		//数据不需要重新申请内存
	}

	pstMacUlTbInfo->stMacPduHdrInfo.sduNum = sduCnt;
	

	macPduHeaderlen = 5;	//with fcs
	macPduHeaderlen += (sduCnt * (4 + 16)/8);
	if ((sduCnt * (4 + 16)) & 0x7)
	{
		macPduHeaderlen++;
	}

	macPduHeaderlen++;
	//with fcs

	plLog(TRC, "%s memoryNeedLen:%d,sduCnt:%d\n", __func__,macPduHeaderlen,sduCnt);

	return macPduHeaderlen;
}
/***************************************************************************************
* Function: 	mac_packPduHeader_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
u32 mac_packPduHeader_lineMem(tMac_TB_Info *pstMacUlTbInfo,u8 *pHeaderBuffer,u32 bufferLen)
{
	u32 index = 0;
	tCodec_Context encodetcodec_Context = {0};
	tCodec_Context *pContext = &encodetcodec_Context;
	u8 fcs = 0;

	codec_ContexInit( pContext, pHeaderBuffer,bufferLen);
	
	codec_PutBits( pContext, 4, pstMacUlTbInfo->stMacPduHdrInfo.protoVer);
	codec_PutBits( pContext, 4, pstMacUlTbInfo->stMacPduHdrInfo.netType);
	codec_PutBits( pContext, 8, pstMacUlTbInfo->stMacPduHdrInfo.netID);
	codec_PutBits( pContext, 6, pstMacUlTbInfo->stMacPduHdrInfo.srcID);
	codec_PutBits( pContext, 6, pstMacUlTbInfo->stMacPduHdrInfo.destID);
	codec_PutBits( pContext, 1, pstMacUlTbInfo->stMacPduHdrInfo.dataSduFlg);
	codec_PutBits( pContext, 3, pstMacUlTbInfo->stMacPduHdrInfo.rsv);
	
	codec_PutBits( pContext, 8, pstMacUlTbInfo->stMacPduHdrInfo.sduNum);

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH)
	{
		if (!pstMacUlTbInfo->netCfgValidFlag)
			plLog(ERR, "%s netCfgValidFlag:%d is invalid\n", __func__,pstMacUlTbInfo->netCfgValidFlag);

		codec_PutBits( pContext, 4, SDU_TYPE_NETWORK_CONFIG);
		codec_PutBits( pContext, 16, pstMacUlTbInfo->stNetCfgSduInfo.length);

	}
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH)
	{
		for (index = 0; index < pstMacUlTbInfo->netCtrlSduCnt; index++)
		{
			codec_PutBits( pContext, 4, SDU_TYPE_NETWORK);
			codec_PutBits( pContext, 16, pstMacUlTbInfo->astNetCtrlSduInfo[index].length);
		}

		for (index = 0; index < pstMacUlTbInfo->netBtwDiffSduCnt; index++)
		{
			codec_PutBits( pContext, 4, SDU_TYPE_BETWEEN_DIFF_NETWORKS);
			codec_PutBits( pContext, 16, pstMacUlTbInfo->astNetBtwDiffSduInfo[index].length);
		}
	}

	for (index = 0; index < pstMacUlTbInfo->arqSduCnt; index++)
	{
		codec_PutBits( pContext, 4, pstMacUlTbInfo->astArqSduInfo[index].sduType);
		codec_PutBits( pContext, 16, pstMacUlTbInfo->astArqSduInfo[index].length);
	}

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		for (index = 0; index < pstMacUlTbInfo->dataSduCnt; index++)
		{
			codec_PutBits( pContext, 4, pstMacUlTbInfo->astDataSduInfo[index].sduType);
			codec_PutBits( pContext, 16, pstMacUlTbInfo->astDataSduInfo[index].length);
		}
	}
	
	codec_FlushBuffer(pContext);

	//last byte is FCS

	fcs = get_macPduHdrFCS_lineMem(pHeaderBuffer,codec_getDataSize(pContext));
	codec_PutBits( pContext, 8, fcs);
	
	
	return codec_getDataSize(pContext);

}

u32 mac_packPduHeader_lineMem_tx_opt(macPduInfo_t* pMacPduInfo,u8 *pHeaderBuffer,u32 bufferLen)
{
	u32 index = 0;
	u8 fcs = 0;
	u8 start_id = 0;
	u8 bytesWritten = 0; 

    union convert {
        u8 output[4];
        u32 input;
    };

    union convert conv = {0};

    conv.input = pMacPduInfo->protoVer << 28 |
                    pMacPduInfo->netType << 24 |
                    pMacPduInfo->netID << 16 |
                    pMacPduInfo->srcID << 10 |
                    pMacPduInfo->destID << 4 |
                    pMacPduInfo->dataSduFlg << 3 |
                    pMacPduInfo->rsv;


	pHeaderBuffer[0] = conv.output[3];
	pHeaderBuffer[1] = conv.output[2];
	pHeaderBuffer[2] = conv.output[1];
	pHeaderBuffer[3] = conv.output[0];
	pHeaderBuffer[4] = pMacPduInfo->sduNum;

    u8 num_40bit = pMacPduInfo->sduNum >> 1;
    u8 sdu_id = 0;

    for(index = 0; index < num_40bit; index++)
    {
        start_id = 5 + index * 5;
        sdu_id = index * 2;
        pHeaderBuffer[start_id] = (pMacPduInfo->astMacSduInfo[sdu_id].sduType << 4) | ((pMacPduInfo->astMacSduInfo[sdu_id].sduLength >> 12) & 0x0F);
        pHeaderBuffer[start_id + 1] = (pMacPduInfo->astMacSduInfo[sdu_id].sduLength >> 4) & 0xFF;
        pHeaderBuffer[start_id + 2] = (pMacPduInfo->astMacSduInfo[sdu_id].sduLength << 4) & 0xF0;
        sdu_id++;
        
        pHeaderBuffer[start_id + 2] |= (pMacPduInfo->astMacSduInfo[sdu_id].sduType);
        pHeaderBuffer[start_id + 3] = pMacPduInfo->astMacSduInfo[sdu_id].sduLength >> 8;
        pHeaderBuffer[start_id + 4] = pMacPduInfo->astMacSduInfo[sdu_id].sduLength & 0xFF;  
        sdu_id++;
    }
    
    bytesWritten = 5 + 5 * num_40bit;

    if(pMacPduInfo->sduNum & 1)
    {
        pHeaderBuffer[bytesWritten] = (pMacPduInfo->astMacSduInfo[sdu_id].sduType << 4) | ((pMacPduInfo->astMacSduInfo[sdu_id].sduLength >> 12) & 0x0F);
        pHeaderBuffer[bytesWritten + 1] = (pMacPduInfo->astMacSduInfo[sdu_id].sduLength >> 4) & 0xFF;
        pHeaderBuffer[bytesWritten + 2] = (pMacPduInfo->astMacSduInfo[sdu_id].sduLength << 4) & 0xF0;
        sdu_id++;
        
        bytesWritten = bytesWritten + 3;
    }


    
	//last byte is FCS
	fcs = get_macPduHdrFCS_lineMem(pHeaderBuffer,bytesWritten);

	pHeaderBuffer[bytesWritten] = fcs;

	bytesWritten++;
	
	return bytesWritten;

}

/***************************************************************************************
* Function: 	mac_packPduHeader_lineMem_tx
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
u32 mac_packPduHeader_lineMem_tx(macPduInfo_t* pMacPduInfo,u8 *pHeaderBuffer,u32 bufferLen)
{
	u32 index = 0;
	tCodec_Context encodetcodec_Context = {0};
	tCodec_Context *pContext = &encodetcodec_Context;
	u8 fcs = 0;

	codec_ContexInit( pContext, pHeaderBuffer,bufferLen);
	
	codec_PutBits( pContext, 4, pMacPduInfo->protoVer);
	codec_PutBits( pContext, 4, pMacPduInfo->netType);
	codec_PutBits( pContext, 8, pMacPduInfo->netID);
	codec_PutBits( pContext, 6, pMacPduInfo->srcID);
	codec_PutBits( pContext, 6, pMacPduInfo->destID);
	codec_PutBits( pContext, 1, pMacPduInfo->dataSduFlg);
	codec_PutBits( pContext, 3, pMacPduInfo->rsv);
	
	codec_PutBits( pContext, 8, pMacPduInfo->sduNum);


	for (index = 0; index < pMacPduInfo->sduNum; index++)
	{
		codec_PutBits( pContext, 4, pMacPduInfo->astMacSduInfo[index].sduType);
		codec_PutBits( pContext, 16, pMacPduInfo->astMacSduInfo[index].sduLength);
	}
	
	codec_FlushBuffer(pContext);

	//last byte is FCS

	fcs = get_macPduHdrFCS_lineMem(pHeaderBuffer,codec_getDataSize(pContext));
	codec_PutBits( pContext, 8, fcs);
	
	
	return codec_getDataSize(pContext);

}



/***************************************************************************************
* Function: 	mac_unPackPduHeader_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
int mac_unPackPduHeader_lineMem(u8 *pPduData,u32 pduLen,tMac_TB_Info *pstMacDlTbInfo,u32 *parsLen)
{
	tCodec_Context decodetcodec_Context = {0};
	tCodec_Context *pContext = &decodetcodec_Context;
	u8 sduIdx = 0;
	u8 sduType = 0;
    u32 assertAryOob = 0;
	//u8 fcs = 0;
	//u32 unPackOffset = 0;

	codec_ContexInit( pContext, pPduData,pduLen);
    
	
	pstMacDlTbInfo->stMacPduHdrInfo.protoVer = codec_GetBits(pContext, 4);
	pstMacDlTbInfo->stMacPduHdrInfo.netType = codec_GetBits(pContext, 4);
	pstMacDlTbInfo->stMacPduHdrInfo.netID = codec_GetBits(pContext, 8);

	pstMacDlTbInfo->stMacPduHdrInfo.srcID = codec_GetBits(pContext, 6);
	pstMacDlTbInfo->stMacPduHdrInfo.destID =  codec_GetBits(pContext, 6);

	pstMacDlTbInfo->stMacPduHdrInfo.dataSduFlg = codec_GetBits(pContext, 1);
	pstMacDlTbInfo->stMacPduHdrInfo.rsv = codec_GetBits(pContext, 3);
	
	pstMacDlTbInfo->stMacPduHdrInfo.sduNum = codec_GetBits(pContext, 8);

	for (sduIdx = 0; sduIdx < pstMacDlTbInfo->stMacPduHdrInfo.sduNum; sduIdx++)
	{
		sduType = codec_GetBits(pContext, 4);

		switch(sduType)
		{
			case SDU_TYPE_NETWORK_CONFIG:
			{
				pstMacDlTbInfo->netCfgValidFlag = 1;
				pstMacDlTbInfo->stNetCfgSduInfo.length = codec_GetBits(pContext, 16);
				pstMacDlTbInfo->stNetCfgSduInfo.sduType = SDU_TYPE_NETWORK_CONFIG;
			}break;
			case SDU_TYPE_NETWORK:
			{
				pstMacDlTbInfo->astNetCtrlSduInfo[pstMacDlTbInfo->netCtrlSduCnt].sduType = SDU_TYPE_NETWORK;
				pstMacDlTbInfo->astNetCtrlSduInfo[pstMacDlTbInfo->netCtrlSduCnt].length = codec_GetBits(pContext, 16);
				pstMacDlTbInfo->netCtrlSduCnt++;
			}break;
			case SDU_TYPE_BETWEEN_DIFF_NETWORKS:
			{
				pstMacDlTbInfo->astNetBtwDiffSduInfo[pstMacDlTbInfo->netBtwDiffSduCnt].sduType = SDU_TYPE_BETWEEN_DIFF_NETWORKS;
				pstMacDlTbInfo->astNetBtwDiffSduInfo[pstMacDlTbInfo->netBtwDiffSduCnt].length = codec_GetBits(pContext, 16);
				pstMacDlTbInfo->netBtwDiffSduCnt++;
			}break;
			case SDU_TYPE_ARQ_FEEDBACK:
			case SDU_TYPE_ARQ_DISCARD:
			case SDU_TYPE_ARQ_RESET:	
			{
				
				pstMacDlTbInfo->astArqSduInfo[pstMacDlTbInfo->arqSduCnt].sduType = sduType;
				pstMacDlTbInfo->astArqSduInfo[pstMacDlTbInfo->arqSduCnt].length = codec_GetBits(pContext, 16);
				pstMacDlTbInfo->arqSduCnt++;
			}break;

			case SDU_TYPE_UM_DATA:
			case SDU_TYPE_AM_RE_DATA:
			case SDU_TYPE_AM_DATA:
			{
				pstMacDlTbInfo->astDataSduInfo[pstMacDlTbInfo->dataSduCnt].sduType = sduType;
				pstMacDlTbInfo->astDataSduInfo[pstMacDlTbInfo->dataSduCnt].length = codec_GetBits(pContext, 16);
				pstMacDlTbInfo->dataSduCnt++;
			}break; 
			default:
			{				
				plLog(ERR, "%s error type:%d\n", __func__,sduType);
				return -1;
			}
			
						
			
		}
	}

	if (pstMacDlTbInfo->stMacPduHdrInfo.sduNum & 0x1)
	{
		codec_GetBits(pContext,4);
	}

	pstMacDlTbInfo->stMacPduHdrInfo.FCS = codec_GetBits(pContext,8);

	*parsLen = codec_getDataSize(pContext);

#ifndef WIN32
    if(!cipherMode)
    {
        assertAryOob = (pstMacDlTbInfo->netCtrlSduCnt > NET_CONTROL_SDU_MAX_COUNT   ?  (u32)pstMacDlTbInfo->netCtrlSduCnt:0) + (pstMacDlTbInfo->netBtwDiffSduCnt > NET_CONTROL_SDU_MAX_COUNT? ((u32)pstMacDlTbInfo->netBtwDiffSduCnt)<<8:0) + (pstMacDlTbInfo->arqSduCnt > ARQ_SDU_MAX_COUNT ? ((u32)pstMacDlTbInfo->arqSduCnt)<<16:0) + (pstMacDlTbInfo->dataSduCnt > DATA_SDU_MAX_COUNT ? ((u32)pstMacDlTbInfo->dataSduCnt)<<24:0);
    }
    else
    {
        assertAryOob = (pstMacDlTbInfo->netCtrlSduCnt > NET_CONTROL_SDU_MAX_COUNT   ?  (u32)pstMacDlTbInfo->netCtrlSduCnt:0) + (pstMacDlTbInfo->netBtwDiffSduCnt > NET_CONTROL_SDU_MAX_COUNT? ((u32)pstMacDlTbInfo->netBtwDiffSduCnt)<<8:0) + (pstMacDlTbInfo->arqSduCnt > ARQ_SDU_MAX_COUNT ? ((u32)pstMacDlTbInfo->arqSduCnt)<<16:0) + (pstMacDlTbInfo->dataSduCnt > CIPHER_DATA_SDU_MAX_COUNT ? ((u32)pstMacDlTbInfo->dataSduCnt)<<24:0);
    }
#else
    assertAryOob = (pstMacDlTbInfo->netCtrlSduCnt > NET_CONTROL_SDU_MAX_COUNT   ?  (u32)pstMacDlTbInfo->netCtrlSduCnt:0) + (pstMacDlTbInfo->netBtwDiffSduCnt > NET_CONTROL_SDU_MAX_COUNT? ((u32)pstMacDlTbInfo->netBtwDiffSduCnt)<<8:0) + (pstMacDlTbInfo->arqSduCnt > ARQ_SDU_MAX_COUNT ? ((u32)pstMacDlTbInfo->arqSduCnt)<<16:0) + (pstMacDlTbInfo->dataSduCnt > DATA_SDU_MAX_COUNT ? ((u32)pstMacDlTbInfo->dataSduCnt)<<24:0);
#endif
    
    assert(assertAryOob == 0);
	return 0;
	
}

/***************************************************************************************
* Function: 	mac_ulMuxAsm_lineMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
int mac_ulMuxAsm_lineMem(tMac_TB_Info *pstMacUlTbInfo,u8 *pPduHdrBuffer,u32 bufferLen)
{
	u32 index = 0;
	//u32 currDataSeg = 0;
	u32 packLen = 0;

	reset_dmaInfo();

	packLen = mac_packPduHeader_lineMem(pstMacUlTbInfo,pPduHdrBuffer,bufferLen);
	if (packLen != bufferLen)
	{
		plLog(ERR, "%s pack pdu header error,len:%d,%d\n", __func__,packLen, bufferLen);
		return -1;
	}

	//add unit
	//pack data
	save_dmaInfo(pPduHdrBuffer,bufferLen);
	
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH && pstMacUlTbInfo->netCfgValidFlag)
	{
		save_dmaInfo(pstMacUlTbInfo->stNetCfgSduInfo.pData,pstMacUlTbInfo->stNetCfgSduInfo.length);
	}
	
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH)
	{
		for (index = 0; index < pstMacUlTbInfo->netCtrlSduCnt; index++)
		{
			save_dmaInfo(pstMacUlTbInfo->astNetCtrlSduInfo[index].pData,pstMacUlTbInfo->astNetCtrlSduInfo[index].length);
		}

		for (index = 0; index < pstMacUlTbInfo->netBtwDiffSduCnt; index++)
		{
			save_dmaInfo(pstMacUlTbInfo->astNetBtwDiffSduInfo[index].pData,pstMacUlTbInfo->astNetBtwDiffSduInfo[index].length);
		}
	}

	for (index = 0; index < pstMacUlTbInfo->arqSduCnt; index++)
	{
		save_dmaInfo(pstMacUlTbInfo->astArqSduInfo[index].pData,pstMacUlTbInfo->astArqSduInfo[index].length);
	}

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		for (index = 0; index < pstMacUlTbInfo->dataSduCnt; index++)
		{
			save_dmaInfo(pstMacUlTbInfo->astDataSduInfo[index].pSduHeader,pstMacUlTbInfo->astDataSduInfo[index].headerLen);

			save_dmaInfo(pstMacUlTbInfo->astDataSduInfo[index].pSduData,pstMacUlTbInfo->astDataSduInfo[index].dataLen);
		}
	}

	return 0;

}

int mac_ulMuxAsm_lineMem_tx_dmaEn(macPduInfo_t* pMacPduInfo,u8 *pPduHdrBuffer,u16 *payloadLen,u32 bufferLen, txMacPduDMACtrl_t* dmaCtrl)
{
	u32 index = 0;
	//u32 currDataSeg = 0;
	u32 packLen = 0;
	u32 addrOffset = bufferLen;
	SDU_TYPE_E sduType = 0;
	u16 sduLength = 0;
	u16 sduHeaderLength = 0;
    u8  localNodeId = get_own_node_id();

	*payloadLen = 0;

	packLen = mac_packPduHeader_lineMem_tx_opt(pMacPduInfo,pPduHdrBuffer,bufferLen);
	if (packLen != bufferLen)
	{
		plLog(ERR, "%s pack pdu header error,len:%d,%d\n", __func__,packLen, bufferLen);
		return -1;
	}

	for (index = 0; index < pMacPduInfo->sduNum; index++)
	{
	    sduType = pMacPduInfo->astMacSduInfo[index].sduType;
		sduLength = pMacPduInfo->astMacSduInfo[index].sduLength;
		sduHeaderLength = pMacPduInfo->astMacSduInfo[index].sduHeaderLength;
	    switch (sduType)
	    {
			case SDU_TYPE_NETWORK_CONFIG:
			{
			    tNetworkSduInfo* pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stNetworkInfo);
				memcpy(pPduHdrBuffer+addrOffset,pData->pPayLoad,pData->payLoadLen);
				addrOffset += pData->payLoadLen;
				*payloadLen += (u16) pData->payLoadLen;
				// free NETWORK_CONFIG payload once filling MPDU done
				osalBlockPutApi((void *)(pData->pPayLoad),__func__,__LINE__);
			}break;
			case SDU_TYPE_NETWORK:
			{
				tNetworkSduInfo* pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stNetworkInfo);
				memcpy(pPduHdrBuffer+addrOffset,pData->pPayLoad,pData->payLoadLen);
				addrOffset += pData->payLoadLen;
				*payloadLen += (u16) pData->payLoadLen;
				// free NETWORK payload once filling MPDU done
				osalBlockPutApi((void *)(pData->pPayLoad),__func__,__LINE__);
			}break;
			case SDU_TYPE_BETWEEN_DIFF_NETWORKS:
			{
				
			}break;
			case SDU_TYPE_ARQ_FEEDBACK:
			{
				tArqFeedBackSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stArqFeedBackInfo);
				mac_packArqSdu_lineMem(SDU_TYPE_ARQ_FEEDBACK,pData,pPduHdrBuffer+addrOffset,sduLength);
				addrOffset += sduLength;
			}break;
			case SDU_TYPE_ARQ_DISCARD:
			{
			    tArqDiscardSduInfo* pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stArqDiscardInfo);
				mac_packArqSdu_lineMem(SDU_TYPE_ARQ_DISCARD,pData,pPduHdrBuffer+addrOffset,sduLength);
				addrOffset += sduLength;
			}break;
			case SDU_TYPE_ARQ_RESET:	
			{
			    tArqResetSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stArqResetInfo);
				mac_packArqSdu_lineMem(SDU_TYPE_ARQ_RESET,pData,pPduHdrBuffer+addrOffset,sduLength);
				addrOffset += sduLength;
			}break;

			case SDU_TYPE_UM_DATA:
                      {
                          tDataSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo);
                          mac_packDataSduHdr_lineMem_tx_opt(sduType,pData,pPduHdrBuffer+addrOffset,sduHeaderLength);
                          addrOffset += sduHeaderLength;

                          // this ptr, dst, src, len
                          dmaCtrl->m_pDmaCfg->SrcData[dmaCtrl->m_pDmaCfg->SrcNum].Addr = (u32)pData->sduPayload;
                          dmaCtrl->m_pDmaCfg->SrcData[dmaCtrl->m_pDmaCfg->SrcNum].Size = pData->sduPayloadLen;
                          dmaCtrl->m_pDmaCfg->DstData[dmaCtrl->m_pDmaCfg->DstNum].Addr = (u32)(pPduHdrBuffer+addrOffset);
                          dmaCtrl->m_pDmaCfg->DstData[dmaCtrl->m_pDmaCfg->DstNum].Size = pData->sduPayloadLen;
                          dmaCtrl->m_pDmaCfg->SrcNum++;
                          dmaCtrl->m_pDmaCfg->DstNum++;

                          //print app sdu before pack to MPDU.
                          //plLog(INF,"pa %d\n",pData->initSendSduSN);
                          // disable data validate in normal running, enable it when mac data stream need to be debug.
#ifndef PC_TEST
                          plLog(DBG, "um pa: i-sid %d i-did %d isn %ld, sn %d, sduFrag %d priority %d realyReseg %d %d %d %d cipherInfo %d %d Len %d",
                              pData->initSrcID,  pData->initDestID, pData->initSendSduSN, pData->sduSendSN,
                              pData->sduFragTag, pData->priority, pData->reSegFI, pData->reSegLastFlag, pData->reSegOffSet, 
                              pData->reSegOrgSduPayLen, pData->cipherFlag, pData->cipherInfo, pData->sduPayloadLen);
#endif
                          g_TotTxByteUm += pData->sduPayloadLen;

                          g_txMacSduStatistics.totalSduTput[0].txL1cSduLen += pData->sduPayloadLen;


#if TX_MAC_HIGH_DEBUG
                          if(pData->priority == DATA_PRIORITY_LEVEL_0)
                          {
                              plLog(INF, "um pa i-src %d i-dst %d i-sduSn %d sdnSn % priority %d srcSdu: %d sdu:%d",
                                  pData->initSrcID, pData->initDestID, pData->initSendSduSN, pData->sduSendSN, pData->priority,
                                  pData->payloadLen, pData->sduPayloadLen);
                          }
#endif
#ifndef PC_TEST
                          if(pData->priority == DATA_PRIORITY_LEVEL_0)
                          {
                              plLog(DBG, "um sdu i-src %d i-dst %d i-sduSn %d sdnSn % priority %d srcSdu: %d sdu:%d",
                                  pData->initSrcID, pData->initDestID, pData->initSendSduSN, pData->sduSendSN, pData->priority,
                                  pData->payloadLen, pData->sduPayloadLen);
                              // check the app data is icmp data or not
                              packetAnalysisTxMacICMP(pData->sduPayload + sizeof(app_data_header_t));
                          }
#endif
#if 0
                          validateDataBuff(pPduHdrBuffer+addrOffset, pData->payloadLen);
#endif
                          *payloadLen += pData->sduPayloadLen;
                          addrOffset += pData->sduPayloadLen;
                          pMacPduInfo->dataSduNetSize += pData->sduPayloadLen;

                          // Free UM SDU once filling MPDU done
                          // Call osalBlockPut to free APP SDU
#ifndef PC_TEST
                          // this ptr, payload ptr
                          if(localNodeId == pData->initSrcID)
                          {
                              if(pData->sduFragTag == e_SDU_UNSPLIT || pData->sduFragTag == e_SDU_SPLIT_TAIL)
                              {
                                  dmaCtrl->m_addr2Rel[dmaCtrl->m_num2Rel] = pData->pucPayload;
                                  dmaCtrl->m_num2Rel++;                    
                                  g_txMacSduStatistics.sduStaticsCnt[0].dmaRelSduCnt++;
                              }                    
                          }
                          else
                          {
                              if(0 == pData->reSegFI)
                              {
                                  dmaCtrl->m_addr2Rel[dmaCtrl->m_num2Rel] = pData->pucPayload;
                                  dmaCtrl->m_num2Rel++;                    
                                  g_txMacSduStatistics.sduStaticsCnt[0].dmaRelSduCnt++;
                              }
                              else
                              {
                                  if(1 == pData->reSegLastFlag)
                                  {
                                      dmaCtrl->m_addr2Rel[dmaCtrl->m_num2Rel] = pData->pucPayload;
                                      dmaCtrl->m_num2Rel++;                    
                                      g_txMacSduStatistics.sduStaticsCnt[0].dmaRelSduCnt++;
                                  }
                              }
                          }
#endif
                      }break;
            
			case SDU_TYPE_AM_DATA:
				pMacPduInfo->dataSplit |= pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.sduFragTag & e_SDU_SPLIT_HEAD;
                /* fall-through */
            case SDU_TYPE_AM_RE_DATA:
			{
			    tDataSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo);
				mac_packDataSduHdr_lineMem_tx_opt(sduType,pData,pPduHdrBuffer+addrOffset,sduHeaderLength);
				addrOffset += sduHeaderLength;
#if 0
                int cmpRst = 0;
                
                cmpRst = memcmp(g_txSduData, 
                                pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.pucPayload, 
                                pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.payloadLen);
                if(cmpRst)
                {
                    plLog(INF,"am muxAsm checkData dataCmpRes:%d isn %d sn %d fi %d len %d sdulen %d pucPayload %p",
                        cmpRst, 
                        pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.initSendSduSN,
                        pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.sduSendSN,
                        pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.sduFragTag,
                        pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.payloadLen,
                        pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.sduPayloadLen,
                        pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.pucPayload);
                }
#endif
				// this ptr, dst, src, len
				dmaCtrl->m_pDmaCfg->SrcData[dmaCtrl->m_pDmaCfg->SrcNum].Addr = (u32)pData->sduPayload;
				dmaCtrl->m_pDmaCfg->SrcData[dmaCtrl->m_pDmaCfg->SrcNum].Size = pData->sduPayloadLen;
				dmaCtrl->m_pDmaCfg->DstData[dmaCtrl->m_pDmaCfg->DstNum].Addr = (u32)(pPduHdrBuffer+addrOffset);
				dmaCtrl->m_pDmaCfg->DstData[dmaCtrl->m_pDmaCfg->DstNum].Size = pData->sduPayloadLen;
				dmaCtrl->m_pDmaCfg->SrcNum++;
				dmaCtrl->m_pDmaCfg->DstNum++;

				//print app sdu before pack to MPDU.
				//plLog(INF,"pa %d\n",pData->initSendSduSN);
				// disable data validate in normal running, enable it when mac data stream need to be debug.
#if 0
				validateDataBuff(pPduHdrBuffer+addrOffset, pData->payloadLen);
#endif
				*payloadLen += pData->sduPayloadLen;
				addrOffset += pData->sduPayloadLen;
				pMacPduInfo->dataSduNetSize += pData->sduPayloadLen;

                g_TotTxByteAmTot += pData->sduPayloadLen;
                
                if(SDU_TYPE_AM_DATA == sduType)
                {
                    g_TotTxByteAm += pData->sduPayloadLen;
                    g_txMacSduStatistics.totalSduTput[1].txL1cAmNewSduLen += pData->sduPayloadLen;
                }
                else
                {
                    g_txMacSduStatistics.totalSduTput[1].txL1cAmReSduLen += pData->sduPayloadLen;
                }

                g_txMacSduStatistics.totalSduTput[1].txL1cSduLen += pData->sduPayloadLen;

#ifndef PC_TEST
				plLog(INF, "am pa type %d initSrc %d initDst %d initSdnSn %d sdnSn %d fi %d payLen %d sduLen %d",
				    sduType, pData->initSrcID, pData->initDestID, pData->initSendSduSN, pData->sduSendSN, pData->sduFragTag,
				    pData->payloadLen, pData->sduPayloadLen);
#endif
			}break; 
			default:
			{				
				plLog(ERR, "%s error type:%d\n", __func__,sduType);
				return -1;
			}
	   }
	}



	return 0;

}

int mac_ulMuxAsm_lineMem_tx_dmaDis(macPduInfo_t* pMacPduInfo,u8 *pPduHdrBuffer,u16 *payloadLen,u32 bufferLen, txMacPduDMACtrl_t* dmaCtrl)
{
	u32 index = 0;
	//u32 currDataSeg = 0;
	u32 packLen = 0;
	u32 addrOffset = bufferLen;
	SDU_TYPE_E sduType;
	u16 sduLength;
	u16 sduHeaderLength;
	*payloadLen = 0;

	packLen = mac_packPduHeader_lineMem_tx_opt(pMacPduInfo,pPduHdrBuffer,bufferLen);
	if (packLen != bufferLen)
	{
		plLog(ERR, "%s pack pdu header error,len:%d,%d\n", __func__,packLen, bufferLen);
		return -1;
	}

	for (index = 0; index < pMacPduInfo->sduNum; index++)
	{
	    sduType = pMacPduInfo->astMacSduInfo[index].sduType;
		sduLength = pMacPduInfo->astMacSduInfo[index].sduLength;
		sduHeaderLength = pMacPduInfo->astMacSduInfo[index].sduHeaderLength;
	    switch (sduType)
	    {
			case SDU_TYPE_NETWORK_CONFIG:
			{
			    tNetworkSduInfo* pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stNetworkInfo);
				memcpy(pPduHdrBuffer+addrOffset,pData->pPayLoad,pData->payLoadLen);
				addrOffset += pData->payLoadLen;
				*payloadLen += (u16) pData->payLoadLen;
				// free NETWORK_CONFIG payload once filling MPDU done
				osalBlockPutApi((void*)pData->pPayLoad, __func__,__LINE__);
			}break;
			case SDU_TYPE_NETWORK:
			{
				tNetworkSduInfo* pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stNetworkInfo);
				memcpy(pPduHdrBuffer+addrOffset,pData->pPayLoad,pData->payLoadLen);
				addrOffset += pData->payLoadLen;
				*payloadLen += (u16) pData->payLoadLen;
				// free NETWORK payload once filling MPDU done
				osalBlockPutApi((void*)pData->pPayLoad, __func__,__LINE__);
			}break;
			case SDU_TYPE_BETWEEN_DIFF_NETWORKS:
			{
				
			}break;
			case SDU_TYPE_ARQ_FEEDBACK:
			{
				tArqFeedBackSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stArqFeedBackInfo);
				mac_packArqSdu_lineMem(SDU_TYPE_ARQ_FEEDBACK,pData,pPduHdrBuffer+addrOffset,sduLength);
				addrOffset += sduLength;
			}break;
			case SDU_TYPE_ARQ_DISCARD:
			{
			    tArqDiscardSduInfo* pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stArqDiscardInfo);
				mac_packArqSdu_lineMem(SDU_TYPE_ARQ_DISCARD,pData,pPduHdrBuffer+addrOffset,sduLength);
				addrOffset += sduLength;
			}break;
			case SDU_TYPE_ARQ_RESET:	
			{
			    tArqResetSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stArqResetInfo);
				mac_packArqSdu_lineMem(SDU_TYPE_ARQ_RESET,pData,pPduHdrBuffer+addrOffset,sduLength);
				addrOffset += sduLength;
			}break;

			case SDU_TYPE_UM_DATA:
            {
			    tDataSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo);
				mac_packDataSduHdr_lineMem_tx_opt(sduType,pData,pPduHdrBuffer+addrOffset,sduHeaderLength);
				addrOffset += sduHeaderLength;

			    memcpy(pPduHdrBuffer+addrOffset,pData->sduPayload,pData->sduPayloadLen);

				//print app sdu before pack to MPDU.
				//plLog(INF,"pa %d\n",pData->initSendSduSN);
				// disable data validate in normal running, enable it when mac data stream need to be debug.
#if 0
				validateDataBuff(pPduHdrBuffer+addrOffset, pData->payloadLen);
#endif
				*payloadLen += pData->sduPayloadLen;
				addrOffset += pData->sduPayloadLen;
				pMacPduInfo->dataSduNetSize += pData->sduPayloadLen;
#ifdef PC_TEST
#if TX_MAC_DEBUG
                plLog(INF, "um pa i-src %d i-dst %d i-sduSn %d sdnSn % sduFragTag %d priority %d srcSdu: 0x%p-%d sdu:0x%p-%d",
                    pData->initSrcID, pData->initDestID, pData->initSendSduSN, pData->sduSendSN, pData->sduFragTag, pData->priority,
                    pData->pucPayload, pData->payloadLen, pData->sduPayload, pData->sduPayloadLen);
#else
                plLog(INF, "um pa i-src %d i-dst %d i-sduSn %d sdnSn %d cipherInfo %d sduFragTag %d  ",
                    pData->initSrcID, pData->initDestID, pData->initSendSduSN, pData->sduSendSN, pData->cipherInfo, pData->sduFragTag);
#endif
#endif

				// Free UM SDU once filling MPDU done
			    // Call osalBlockPut to free APP SDU
#ifndef PC_TEST
                if(pData->sduFragTag == e_SDU_UNSPLIT || pData->sduFragTag == e_SDU_SPLIT_TAIL)
                {
    				osalBlockPutApi((void*)pData->pucPayload, __func__,__LINE__);                  
                    g_txMacSduStatistics.sduStaticsCnt[0].relSduCnt++;                    
                }
#endif
            }break;
            
			case SDU_TYPE_AM_DATA:
				pMacPduInfo->dataSplit |= pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo.sduFragTag & e_SDU_SPLIT_HEAD;
                /* fall-through */
			case SDU_TYPE_AM_RE_DATA:
			{
			    tDataSduInfo * pData = &(pMacPduInfo->astMacSduInfo[index].sdu.stDataSduInfo);
				mac_packDataSduHdr_lineMem_tx_opt(sduType,pData,pPduHdrBuffer+addrOffset,sduHeaderLength);
				addrOffset += sduHeaderLength;

				memcpy(pPduHdrBuffer+addrOffset,pData->sduPayload,pData->sduPayloadLen);

				//print app sdu before pack to MPDU.
				//plLog(INF,"am pa  ISN %d, SN %d, priority %d, cipherFlag %d cipherInfo %d\n",
    			//	pData->initSendSduSN, pData->sduSendSN, pData->priority, pData->cipherFlag, pData->cipherInfo);
				// disable data validate in normal running, enable it when mac data stream need to be debug.
#if 0
				validateDataBuff(pPduHdrBuffer+addrOffset, pData->payloadLen);
#endif
				*payloadLen += pData->sduPayloadLen;
				addrOffset += pData->sduPayloadLen;
				pMacPduInfo->dataSduNetSize += pData->sduPayloadLen;
			}break; 
			default:
			{				
				plLog(ERR, "%s error type:%d\n", __func__,sduType);
				return -1;
			}
	   }
	}



	return 0;

}


/***************************************************************************************
* Function: 	mac_ulMuxAsm_lineMem_tx
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
int mac_ulMuxAsm_lineMem_tx(macPduInfo_t* pMacPduInfo,u8 *pPduHdrBuffer,u16 *payloadLen,u32 bufferLen, txMacPduDMACtrl_t* dmaCtrl)
{
    if ((g_TxMacSduDMA == TRUE) && (dmaCtrl != NULL))
    {
        return mac_ulMuxAsm_lineMem_tx_dmaEn(pMacPduInfo,pPduHdrBuffer,payloadLen,bufferLen, dmaCtrl);
    }
    else
    {
        return mac_ulMuxAsm_lineMem_tx_dmaDis(pMacPduInfo,pPduHdrBuffer,payloadLen,bufferLen, dmaCtrl);
    }
        
    return 0;
}

/***************************************************************************************
* Function: 	cpyDataToBlks
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
tData_Unit * cpyDataToBlks(tData_Unit *pDataUnitStart,u32 *currDataSeg,u8 *pdata,u32 dataLen)
{
	u32 currDataSegLocal = *currDataSeg;
	tData_Unit *pDataUnit = pDataUnitStart;
	//s32 cpyLen = 0;

	if (pDataUnit->length >  dataLen + currDataSegLocal)
	{
		memcpy(pDataUnit->pDataSeg + currDataSegLocal,pdata,dataLen);
		
		*currDataSeg += dataLen;
		
		return pDataUnit;
	}
	
	memcpy(pDataUnit->pDataSeg + currDataSegLocal,pdata,pDataUnit->length - currDataSegLocal);
	pdata += (pDataUnit->length - currDataSegLocal);

	dataLen -= (pDataUnit->length - currDataSegLocal);
	*currDataSeg += (pDataUnit->length - currDataSegLocal);
	
	if (dataLen == 0)
		return pDataUnit;

	pDataUnit = pDataUnit->pNext;

	while(pDataUnit && dataLen > 0)
	{
		if (pDataUnit->length > dataLen)
		{
			memcpy(pDataUnit->pDataSeg,pdata,dataLen);
			
			*currDataSeg = dataLen;
			return pDataUnit;
		}
		else
		{
			memcpy(pDataUnit->pDataSeg,pdata,pDataUnit->length);
			if (dataLen == pDataUnit->length)
				break;
			dataLen -= pDataUnit->length;
			pdata += pDataUnit->length;
			pDataUnit = pDataUnit->pNext;
			*currDataSeg = 0;
		}
	}

	return pDataUnit;
	
}
/***************************************************************************************
* Function: 	mac_parsSduDataBlk
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
tData_Unit* mac_parsSduDataBlk(tData_Unit * pPduSduStart,u32 sduLen)
{
	s32 len = (s32)sduLen;
	tData_Unit * pPduSduPre = pPduSduStart;
	tData_Unit * pPduSduCurr = pPduSduStart;
	tData_Unit * pSduNewDataUnit = NULL;
	u32 refAddFlag = 0;
	
	while(pPduSduCurr && len > 0)
	{
		if (pPduSduCurr->length > len)
		{
			SYS_LOCAL_DL_DATA_UNIT_MEM_ALLOC(pDLDataUnit,pSduNewDataUnit);

			SYS_MEM_ALLOC_INC_REF(pPduSduCurr->pDataSeg - pPduSduCurr->Start);
			
			pSduNewDataUnit->length = pPduSduCurr->length - len;
			pSduNewDataUnit->Start = pPduSduCurr->Start + len;
			pSduNewDataUnit->pDataSeg = pPduSduCurr->pDataSeg + len;

			pPduSduCurr->length = len;
			
			refAddFlag = 1;
			break;
		}

		len -= pPduSduCurr->length;
		pPduSduPre = pPduSduCurr;
		pPduSduCurr = pPduSduCurr->pNext;
		refAddFlag = 0;

	}

	if (refAddFlag)
	{
		pSduNewDataUnit->pNext = pPduSduCurr->pNext;
		pPduSduCurr->pNext = NULL;
		return pSduNewDataUnit;
	}
	else
	{
		pPduSduPre->pNext = NULL;
		return pPduSduCurr;
	}

	
}

/***************************************************************************************
* Function: 	mac_parsSduDataBlk
*
* Parameters:  
*				
*				
*
* Returns:		tData_Unit* //second part data header
*
* Description:	
***************************************************************************************/
tData_Unit* mac_dataSduSplit(tData_Unit *    pSduDataHeader,u32 sduDataLen,u32 splitFirstSduDataLen)
{
	tData_Unit *pDataUnit = pSduDataHeader;
	tData_Unit *pSduNewDataUnit = NULL;
	u32 length = 0;

	if (NULL == pSduDataHeader || splitFirstSduDataLen >= sduDataLen)
	{
		plLog(ERR, "%s data sdu input len is error,%d,%d\n", __func__,sduDataLen, splitFirstSduDataLen);
		return NULL;
	}

	while (pDataUnit)
	{
		length += pDataUnit->length;

		if (length >= splitFirstSduDataLen)
		{
			break;
		}
		
		pDataUnit = pDataUnit->pNext;
	}

	if (!pDataUnit)
	{
		plLog(ERR, "%s data sdu len is error,%d,%d\n", __func__,length, splitFirstSduDataLen);
		return NULL;
	}

	if (length == splitFirstSduDataLen)
	{
		return pDataUnit->pNext; 		 
	}

	//length > splitFirstSduDataLen
	SYS_LOCAL_UL_DATA_UNIT_MEM_ALLOC(pUlDataUnit,pSduNewDataUnit);

	SYS_MEM_ALLOC_INC_REF(pDataUnit->pDataSeg - pDataUnit->Start);

	//modify current node length
	pDataUnit->length = pDataUnit->length - (length - splitFirstSduDataLen);

	//set new node 
	pSduNewDataUnit->pNext = pDataUnit->pNext;
	pSduNewDataUnit->length = length - splitFirstSduDataLen;
	pSduNewDataUnit->Start = pDataUnit->length;
	pSduNewDataUnit->pDataSeg = pDataUnit->pDataSeg + pDataUnit->length;

	return pSduNewDataUnit;		
}

/***************************************************************************************
* Function: 	get_macPduHdrFCS_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
u8 get_macPduHdrFCS_linkMem(tData_Unit *pDataUnit,u32 start,u32 length)
{
    u8 crcValue = 0;
	u8 fcs = (u8)0xFF;
	u32 loop = 0;
	u32 size = 0;

	if (length <=  pDataUnit->length - start)
	{
		for (loop = 0; loop < length; loop++)
		{
			fcs = R_CRCTABLE[fcs ^ (u8)pDataUnit->pDataSeg[start+loop]];
		}
		
		return (u8) (0xFF - fcs);
	}

	for (loop = 0; loop < pDataUnit->length - start; loop++)
	{
		fcs = R_CRCTABLE[fcs ^ (u8)pDataUnit->pDataSeg[start+loop]];
	}
	length -= (pDataUnit->length - start);
	pDataUnit = pDataUnit->pNext;

	while(pDataUnit && length > 0)
	{
		size = (length > pDataUnit->length)?(pDataUnit->length):(length);
		
		for (loop = 0; loop < size; loop++)
		{
			fcs = R_CRCTABLE[fcs ^ (u8)pDataUnit->pDataSeg[loop]];
		}

		length -= size;
		pDataUnit = pDataUnit->pNext;
	}

    crcValue = (u8) (0xFF - fcs);
    plLog(TRC, "%s crcValue:%d\n", __func__, crcValue);
    
    return crcValue;
}


/***************************************************************************************
* Function: 	mac_packDataSduHdr_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		tData_Unit * //sdu data header
*
* Description:	
***************************************************************************************/
tData_Unit * mac_packDataSduHdr_linkMem(u8 sduType,tDataSduHeader *pDataSduHdr)
{
	u32 sduHdrLen = 0;
	tCodec_segMem_Context encodetcodec_Context = {0};
    tCodec_segMem_Context *pContext = &encodetcodec_Context;
	tData_Unit *pDataPktHeader = NULL;
	
	//malloc new memory
	sduHdrLen = (sduType == SDU_TYPE_AM_RE_DATA || sduType == SDU_TYPE_AM_DATA) ? (6) : (5);		
	sduHdrLen = (pDataSduHdr->macIdOptFlag) ? (sduHdrLen + 2 * MAC_ADDRESS_LENGTH) : (sduHdrLen);

	pDataPktHeader = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(sduHdrLen);
	if (NULL == pDataPktHeader)
	{
		return NULL;
	}
	    
    codec_segMem_ContexInit( pContext, pDataPktHeader,0);

	codec_segMem_PutBits(pContext, 6,pDataSduHdr->initSrcID);
    codec_segMem_PutBits(pContext, 6,pDataSduHdr->initDestID);
    codec_segMem_PutBits(pContext, 10,pDataSduHdr->initSendSduSN);
    codec_segMem_PutBits(pContext, 5,pDataSduHdr->routeHopMax);
    codec_segMem_PutBits(pContext, 5,pDataSduHdr->routeHopRemains);
   
    if (sduType == SDU_TYPE_AM_RE_DATA || sduType == SDU_TYPE_AM_DATA)
   	{
   		codec_segMem_PutBits(pContext, 2,pDataSduHdr->sduFragTag);
        codec_segMem_PutBits(pContext, 10,pDataSduHdr->sduSendSN);	
		codec_segMem_PutBits(pContext, 1,pDataSduHdr->macIdOptFlag);
		//codec_segMem_FlushBuffer(pContext);
		codec_segMem_PutBits(pContext, 3,0);//rsv3
    }
	else
	{
		codec_segMem_PutBits(pContext, 1,pDataSduHdr->macIdOptFlag);
		codec_segMem_PutBits(pContext, 7,0);//rsv3
	}
    

    if (pDataSduHdr->macIdOptFlag)
    {
        codec_segMem_PutLongBits(pContext, MAC_ADDRESS_LENGTH*8, pDataSduHdr->initSrcNodeMacAddr);
        codec_segMem_PutLongBits(pContext, MAC_ADDRESS_LENGTH*8, pDataSduHdr->initDestNodeMacAddr);
    }

	return pDataPktHeader;
        
}


/***************************************************************************************
* Function: 	mac_unPackDataSduHdr_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		tData_Unit * //next header
*
* Description:	
***************************************************************************************/
tData_Unit *mac_unPackDataSduHdr_linkMem(u8 sduType,tDataSduHeader *pDataSduHdr,tData_Unit *pDataPktHeader,u32 *pDataHdrLen)
{
	//u32 sduHdrLen = 0;
	u32 unPackOffset = 0;
	tData_Unit *pDataUnitCurr = NULL;
	tData_Unit *pDeallocDataUnit = NULL;
	tCodec_segMem_Context encodetcodec_Context = {0};
    tCodec_segMem_Context *pContext = &encodetcodec_Context;

    codec_segMem_ContexInit( pContext, pDataPktHeader,0);

	pDataSduHdr->initSrcID = codec_segMem_GetBits(pContext, 6);
    pDataSduHdr->initDestID = codec_segMem_GetBits(pContext, 6);
    pDataSduHdr->initSendSduSN = codec_segMem_GetBits(pContext, 10);
    pDataSduHdr->routeHopMax = codec_segMem_GetBits(pContext, 5);
    pDataSduHdr->routeHopRemains = codec_segMem_GetBits(pContext, 5);
    pDataSduHdr->sduSendSN = codec_segMem_GetBits(pContext, 16);        
    pDataSduHdr->sduFragTag = codec_segMem_GetBits(pContext, 2);
    pDataSduHdr->macIdOptFlag = codec_segMem_GetBits(pContext, 1);
    pDataSduHdr->priority = codec_segMem_GetBits(pContext, 2);
    pDataSduHdr->cipherFlag = codec_segMem_GetBits(pContext, 1);
    pDataSduHdr->reSegFI = codec_segMem_GetBits(pContext, 1);
    pDataSduHdr->reSegLastFlag = codec_segMem_GetBits(pContext, 1);
    
    if (pDataSduHdr->reSegFI)
    {
        pDataSduHdr->reSegOffSet = codec_segMem_GetBits(pContext, 16);
        pDataSduHdr->reSegOrgSduPayLen = codec_segMem_GetBits(pContext, 16);
    }

    if (pDataSduHdr->cipherFlag)
    {
        pDataSduHdr->cipherInfo = codec_segMem_GetBits(pContext, 8);
    }
           
    if (pDataSduHdr->macIdOptFlag)
    {
        codec_segMem_GetLongBits(pContext,MAC_ADDRESS_LENGTH*8,pDataSduHdr->initSrcNodeMacAddr);
        codec_segMem_GetLongBits(pContext,MAC_ADDRESS_LENGTH*8,pDataSduHdr->initDestNodeMacAddr);
    }

	pDataUnitCurr = codec_ContexGetCurrDataUnit(pContext);
	unPackOffset = codec_ContexGetCurrUnitDataOffset(pContext);

	if (pDataUnitCurr->length == unPackOffset)
	{
		pDeallocDataUnit = pDataUnitCurr;
		pDataUnitCurr = pDataUnitCurr->pNext;		
	}
	else
	{
		pDataUnitCurr->Start += unPackOffset;
		pDataUnitCurr->length -= unPackOffset;
		pDataUnitCurr->pDataSeg += unPackOffset;

		pDeallocDataUnit = codec_ContexGetPreDataUnit(pContext);
	}
	

	if (pDataPktHeader != pDataUnitCurr)
	{
		//释放pdu header占用的内存 pPduDataUnitHdr
		pDeallocDataUnit->pNext = NULL;
		SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pDataPktHeader);
	}
	
	*pDataHdrLen = codec_ContexGetLength(pContext);
	return pDataUnitCurr;
        
}




/***************************************************************************************
* Function: 	mac_packArqSdu_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
int mac_packArqSdu_linkMem(u8 sduType,void *pArqSduInfo,tData_Unit **pSduPktHeader)
{
	u32 sduLen = 0;
	tCodec_segMem_Context encodetcodec_Context = {0};
    tCodec_segMem_Context *pContext = &encodetcodec_Context;
	
	if (NULL == *pSduPktHeader)
	{
		//malloc new memory
		if (sduType == SDU_TYPE_ARQ_FEEDBACK)
		{
		    sduLen = 3 + (((tArqFeedBackSduInfo*)pArqSduInfo)->sduFeedBackMapNumIdx + 1)*sizeof(u16) + 2;
		}
			else if (sduType == SDU_TYPE_ARQ_DISCARD)
		{
		    sduLen = 3 + (((tArqDiscardSduInfo*)pArqSduInfo)->sduDiscardMapNumIdx + 1)*sizeof(u16);
		}
		else if (sduType == SDU_TYPE_ARQ_RESET)
		{
		   sduLen = 2;
		}
		*pSduPktHeader = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(sduLen);
		if (NULL == *pSduPktHeader)
		{
			return FAIL;
		}
	}

	codec_segMem_ContexInit( pContext, *pSduPktHeader,0);
	
	switch(sduType)
	{
		case SDU_TYPE_ARQ_FEEDBACK:
        {
        	tArqFeedBackSduInfo *pFeedBackInfo = (tArqFeedBackSduInfo *)pArqSduInfo;
            int index = 0;
			
            codec_segMem_PutBits(pContext, 6,pFeedBackInfo->sendID);
            codec_segMem_PutBits(pContext, 6,pFeedBackInfo->receiveID);
            codec_segMem_PutBits(pContext, 10,pFeedBackInfo->sduSN);
            codec_segMem_PutBits(pContext, 10,pFeedBackInfo->receiveWindows);
            codec_segMem_PutBits(pContext, 6, pFeedBackInfo->sduFeedBackMapNumIdx);
            codec_segMem_PutBits(pContext, 6, pFeedBackInfo->rsv);
            codec_segMem_PutBits(pContext, 4, pFeedBackInfo->rsv1);
            plLog(TRC, "%s sduFeedBackMapNumIdx:%d,shiftRegisterLength:%d\n", __func__,pFeedBackInfo->sduFeedBackMapNumIdx,pContext->shiftRegisterLength);

            for (index = 0; index < pFeedBackInfo->sduFeedBackMapNumIdx+1; index++)
            {
                codec_segMem_PutBits(pContext, 16,pFeedBackInfo->feedBackMap[index]);
            }

            
            codec_segMem_FlushBuffer(pContext);
            
        }break;
        
        case SDU_TYPE_ARQ_DISCARD:
        {
        	tArqDiscardSduInfo *pDiscardInfo = (tArqDiscardSduInfo *)pArqSduInfo;
            int index = 0;
            
            plLog(TRC, "%s shiftRegisterLength:%d\n", __func__,pContext->shiftRegisterLength);
            codec_segMem_PutBits(pContext, 6,pDiscardInfo->sendID);
            codec_segMem_PutBits(pContext, 6,pDiscardInfo->receiveID);
            codec_segMem_PutBits(pContext, 10,pDiscardInfo->discardSduSN);
            codec_segMem_PutBits(pContext, 2,pDiscardInfo->sduDiscardMapNumIdx);
            plLog(TRC, "%s sendID:%d,sduDiscardMapNumIdx:%d\n", __func__,pDiscardInfo->sendID,pDiscardInfo->sduDiscardMapNumIdx);

            for (index = 0; index < pDiscardInfo->sduDiscardMapNumIdx+1; index++)
            {
                codec_segMem_PutBits(pContext, 16,pDiscardInfo->discardMap[index]);
            }

        }break;
        case SDU_TYPE_ARQ_RESET:
        {
        	tArqResetSduInfo *pResetInfo = (tArqResetSduInfo *)pArqSduInfo;
			
            codec_segMem_PutBits(pContext, 6,pResetInfo->sendID);
            codec_segMem_PutBits(pContext, 6,pResetInfo->receiveID);
            codec_segMem_PutBits(pContext, 4,pResetInfo->resetReason);
        }break;
	}
 

	return SUCCESS;
        
}



/***************************************************************************************
* Function: 	mac_unPackArqSdu_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
int mac_unPackArqSdu_linkMem(u8 sduType,void *pArqSduInfo,tData_Unit *pSduPktHeader)
{
	//u32 sduLen = 0;
	tCodec_segMem_Context encodetcodec_Context = {0};
    tCodec_segMem_Context *pContext = &encodetcodec_Context;

	codec_segMem_ContexInit( pContext, pSduPktHeader,0);
	
	switch(sduType)
	{
		case SDU_TYPE_ARQ_FEEDBACK:
        {
        	tArqFeedBackSduInfo *pFeedBackInfo = (tArqFeedBackSduInfo *)pArqSduInfo;
            int index = 0;
			
            pFeedBackInfo->sendID = codec_segMem_GetBits(pContext, 6);
            pFeedBackInfo->receiveID = codec_segMem_GetBits(pContext, 6);
            pFeedBackInfo->sduSN = codec_segMem_GetBits(pContext, 10);
			pFeedBackInfo->receiveWindows = codec_segMem_GetBits(pContext, 10);
            
			pFeedBackInfo->sduFeedBackMapNumIdx = codec_segMem_GetBits(pContext, 6);
			pFeedBackInfo->rsv = codec_segMem_GetBits(pContext, 6);//rsv
			pFeedBackInfo->rsv1 = codec_segMem_GetBits(pContext, 4);//rsv
			
            plLog(TRC, "%s sduFeedBackMapNumIdx:%d,shiftRegisterLength:%d\n", __func__,pFeedBackInfo->sduFeedBackMapNumIdx,pContext->shiftRegisterLength);

            for (index = 0; index < pFeedBackInfo->sduFeedBackMapNumIdx+1; index++)
            {
                pFeedBackInfo->feedBackMap[index] = codec_segMem_GetBits(pContext, 16);
            }

            
        }break;
        
        case SDU_TYPE_ARQ_DISCARD:
        {
        	tArqDiscardSduInfo *pDiscardInfo = (tArqDiscardSduInfo *)pArqSduInfo;
            int index = 0;
            
            plLog(TRC, "%s shiftRegisterLength:%d\n", __func__,pContext->shiftRegisterLength);
            pDiscardInfo->sendID = codec_segMem_GetBits(pContext, 6);
            pDiscardInfo->receiveID = codec_segMem_GetBits(pContext, 6);
            pDiscardInfo->discardSduSN = codec_segMem_GetBits(pContext, 10);
            pDiscardInfo->sduDiscardMapNumIdx = codec_segMem_GetBits(pContext, 2);
            plLog(TRC, "%s sendID:%d,sduDiscardMapNumIdx:%d\n", __func__,pDiscardInfo->sendID,pDiscardInfo->sduDiscardMapNumIdx);

            for (index = 0; index < pDiscardInfo->sduDiscardMapNumIdx+1; index++)
            {
                pDiscardInfo->discardMap[index] = codec_segMem_GetBits(pContext, 16);
            }

        }break;
        case SDU_TYPE_ARQ_RESET:
        {
        	tArqResetSduInfo *pResetInfo = (tArqResetSduInfo *)pArqSduInfo;
			
            pResetInfo->sendID = codec_segMem_GetBits(pContext, 6);
            pResetInfo->receiveID = codec_segMem_GetBits(pContext, 6);
           	pResetInfo->resetReason = codec_segMem_GetBits(pContext, 4);
        }break;
	}
 

	return SUCCESS;
        
}




/***************************************************************************************
* Function: 	get_macPduHeaderLen_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
void get_macPduHeaderLen_linkMem(tMac_TB_Info *pstMacUlTbInfo,u32 *pMacPduHdrLen,u32 *pSduLen)
{
	u32 sduLen = 0;
	u32 macPduHeaderlen = 0;
	u32 sduCnt = 0;
	u32 index = 0;

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH)
	{
		if (!pstMacUlTbInfo->netCfgValidFlag)
			plLog(ERR, "%s netCfgValidFlag:%d is invalid\n", __func__,pstMacUlTbInfo->netCfgValidFlag);
		
		sduLen += pstMacUlTbInfo->stNetCfgSduInfo.length;
		sduCnt++;
	}
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH)
	{
		sduCnt += pstMacUlTbInfo->netCtrlSduCnt;
		for (index = 0; index < pstMacUlTbInfo->netCtrlSduCnt; index++)
		{
			sduLen += pstMacUlTbInfo->astNetCtrlSduInfo[index].length;
		}

		sduCnt += pstMacUlTbInfo->netBtwDiffSduCnt;
		for (index = 0; index < pstMacUlTbInfo->netBtwDiffSduCnt; index++)
		{
			sduLen += pstMacUlTbInfo->astNetBtwDiffSduInfo[index].length;
		}
	}

	//if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		sduCnt += pstMacUlTbInfo->arqSduCnt;
		for (index = 0; index < pstMacUlTbInfo->arqSduCnt; index++)
		{
			sduLen += pstMacUlTbInfo->astArqSduInfo[index].length;
		}
	}

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		sduCnt += pstMacUlTbInfo->dataSduCnt;
		//数据不需要重新申请内存
	}

	pstMacUlTbInfo->stMacPduHdrInfo.sduNum = sduCnt;
	

	macPduHeaderlen = 5;	//with fcs
	macPduHeaderlen += (sduCnt * (4 + 16)/8);
	if ((sduCnt * (4 + 16)) & 0x7)
	{
		macPduHeaderlen++;
	}

	macPduHeaderlen++;
	//with fcs

	*pMacPduHdrLen = macPduHeaderlen;
	*pSduLen = sduLen;

	plLog(TRC, "%s memoryNeedLen:%d,sduCnt:%d\n", __func__,macPduHeaderlen + sduLen,sduCnt);

	//return macPduHeaderlen + sduLen;
}



/***************************************************************************************
* Function: 	mac_packPduHeader_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
tData_Unit* mac_packPduHeader_linkMem(tMac_TB_Info *pstMacUlTbInfo,tData_Unit *pdataUnit,u32 *currDataSeg)
{
	u32 index = 0;
	tCodec_segMem_Context encodetcodec_Context = {0};
    tCodec_segMem_Context *pContext = &encodetcodec_Context;
	tData_Unit *pdataUnitStart = pdataUnit;
	u32 start = *currDataSeg;
	u8 fcs = 0;

	codec_segMem_ContexInit( pContext, pdataUnit,0);
	
	codec_segMem_PutBits( pContext, 4, pstMacUlTbInfo->stMacPduHdrInfo.protoVer);
	codec_segMem_PutBits( pContext, 4, pstMacUlTbInfo->stMacPduHdrInfo.netType);
	codec_segMem_PutBits( pContext, 8, pstMacUlTbInfo->stMacPduHdrInfo.netID);
	codec_segMem_PutBits( pContext, 6, pstMacUlTbInfo->stMacPduHdrInfo.srcID);
	codec_segMem_PutBits( pContext, 6, pstMacUlTbInfo->stMacPduHdrInfo.destID);
	codec_segMem_PutBits( pContext, 1, pstMacUlTbInfo->stMacPduHdrInfo.dataSduFlg);
	codec_segMem_PutBits( pContext, 3, pstMacUlTbInfo->stMacPduHdrInfo.rsv);
	
	codec_segMem_PutBits( pContext, 8, pstMacUlTbInfo->stMacPduHdrInfo.sduNum);

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH)
	{
		if (!pstMacUlTbInfo->netCfgValidFlag)
			plLog(ERR, "%s netCfgValidFlag:%d is invalid\n", __func__,pstMacUlTbInfo->netCfgValidFlag);

		codec_segMem_PutBits( pContext, 4, SDU_TYPE_NETWORK_CONFIG);
		codec_segMem_PutBits( pContext, 16, pstMacUlTbInfo->stNetCfgSduInfo.length);

	}
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH)
	{
		for (index = 0; index < pstMacUlTbInfo->netCtrlSduCnt; index++)
		{
			codec_segMem_PutBits( pContext, 4, SDU_TYPE_NETWORK);
			codec_segMem_PutBits( pContext, 16, pstMacUlTbInfo->astNetCtrlSduInfo[index].length);
		}

		for (index = 0; index < pstMacUlTbInfo->netBtwDiffSduCnt; index++)
		{
			codec_segMem_PutBits( pContext, 4, SDU_TYPE_BETWEEN_DIFF_NETWORKS);
			codec_segMem_PutBits( pContext, 16, pstMacUlTbInfo->astNetBtwDiffSduInfo[index].length);
		}
	}

	for (index = 0; index < pstMacUlTbInfo->arqSduCnt; index++)
	{
		codec_segMem_PutBits( pContext, 4, pstMacUlTbInfo->astArqSduInfo[index].sduType);
		codec_segMem_PutBits( pContext, 16, pstMacUlTbInfo->astArqSduInfo[index].length);
	}

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		for (index = 0; index < pstMacUlTbInfo->dataSduCnt; index++)
		{
			codec_segMem_PutBits( pContext, 4, pstMacUlTbInfo->astDataSduInfo[index].sduType);
			codec_segMem_PutBits( pContext, 16, pstMacUlTbInfo->astDataSduInfo[index].length);
		}
	}
	
	codec_segMem_FlushBuffer(pContext);

	//last byte is FCS

	fcs = get_macPduHdrFCS_linkMem(pdataUnitStart,start,pContext->length);
	codec_segMem_PutBits( pContext, 8, fcs);
	
	*currDataSeg = codec_ContexGetCurrUnitDataOffset(pContext);
	
	return codec_ContexGetCurrDataUnit(pContext);

}


/***************************************************************************************
* Function: 	mac_ulMuxAsm_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		tData_Unit * //mac pdu header after mux
*
* Description:	
***************************************************************************************/
tData_Unit *mac_ulMuxAsm_linkMem(tMac_TB_Info *pstMacUlTbInfo,u32 *pMacPduLen)
{
	tData_Unit *pMacPduDataUnitHeader = NULL;
	tData_Unit *pMacPduDataUnitCurr = NULL;
	u32 index = 0;
	u32 currDataSeg = 0;
	u32 macPduHdrLen = 0;
	u32 sduLen = 0;

	get_macPduHeaderLen_linkMem(pstMacUlTbInfo,&macPduHdrLen,&sduLen);

	pMacPduDataUnitHeader = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(macPduHdrLen+sduLen);
	*pMacPduLen = (macPduHdrLen+sduLen);

	pMacPduDataUnitCurr = mac_packPduHeader_linkMem(pstMacUlTbInfo,pMacPduDataUnitHeader,&currDataSeg);

	//pack data

	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH && pstMacUlTbInfo->netCfgValidFlag)
	{
		pMacPduDataUnitCurr = cpyDataToBlks(pMacPduDataUnitCurr,&currDataSeg,pstMacUlTbInfo->stNetCfgSduInfo.pData,pstMacUlTbInfo->stNetCfgSduInfo.length);
	}
	
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_BCH || pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_CCH)
	{
		for (index = 0; index < pstMacUlTbInfo->netCtrlSduCnt; index++)
		{
			pMacPduDataUnitCurr = cpyDataToBlks(pMacPduDataUnitCurr,&currDataSeg,pstMacUlTbInfo->astNetCtrlSduInfo[index].pData,pstMacUlTbInfo->astNetCtrlSduInfo[index].length);
		}
		
		for (index = 0; index < pstMacUlTbInfo->netBtwDiffSduCnt; index++)
		{
			pMacPduDataUnitCurr = cpyDataToBlks(pMacPduDataUnitCurr,&currDataSeg,pstMacUlTbInfo->astNetBtwDiffSduInfo[index].pData,pstMacUlTbInfo->astNetBtwDiffSduInfo[index].length);
		}
		
	}

	for (index = 0; index < pstMacUlTbInfo->arqSduCnt; index++)
	{
		pMacPduDataUnitCurr = cpyDataToBlks(pMacPduDataUnitCurr,&currDataSeg,pstMacUlTbInfo->astArqSduInfo[index].pData,pstMacUlTbInfo->astArqSduInfo[index].length);
	}

	
	if (pMacPduDataUnitCurr->pNext != NULL)
	{
		//数据不需要重新分配空间，所以next应该为空
		//error
	}
	if (pstMacUlTbInfo->subFrameType == SUB_FRAME_TYPE_DCH)
	{
		for (index = 0; index < pstMacUlTbInfo->dataSduCnt; index++)
		{
			*pMacPduLen += pstMacUlTbInfo->astDataSduInfo[index].length;

			pMacPduDataUnitCurr->pNext = pstMacUlTbInfo->astDataSduInfo[index].pSduHeader;
			if (pstMacUlTbInfo->astDataSduInfo[index].sduType != SDU_TYPE_UM_DATA)
			{
				//am for am retrans
				//SYS_MEM_ALLOC_INC_REF(pstMacUlTbInfo->astDataSduInfo[index].pSduHeader);
				SYS_MEM_ALLOC_INC_REF_BLK(pstMacUlTbInfo->astDataSduInfo[index].pSduHeader);
			}
			
			pMacPduDataUnitCurr = pstMacUlTbInfo->astDataSduInfo[index].pSduHeader;

			while(pMacPduDataUnitCurr->pNext)
			{
				pMacPduDataUnitCurr = pMacPduDataUnitCurr->pNext;
				if (pstMacUlTbInfo->astDataSduInfo[index].sduType != SDU_TYPE_UM_DATA)
				{
					//am for am retrans
					//SYS_MEM_ALLOC_INC_REF(pMacPduDataUnitCurr);
					SYS_MEM_ALLOC_INC_REF_BLK(pMacPduDataUnitCurr);
				}
					
			}

			pMacPduDataUnitCurr->pNext = pstMacUlTbInfo->astDataSduInfo[index].pSduData;
			pMacPduDataUnitCurr = pstMacUlTbInfo->astDataSduInfo[index].pSduData;
			while(pMacPduDataUnitCurr->pNext)
			{
				pMacPduDataUnitCurr = pMacPduDataUnitCurr->pNext;
			}

		}
	}

	return pMacPduDataUnitHeader;

}



/***************************************************************************************
* Function: 	mac_unPackPduHeader_linkMem
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
tData_Unit *mac_unPackPduHeader_linkMem(tData_Unit * pPduDataUnit,tMac_TB_Info *pstMacDlTbInfo)
{
	tData_Unit *pPduDataUnitHdr = pPduDataUnit;
	tData_Unit *pDeallocDataUnit = NULL;
	tData_Unit *pDataUnitCurr = NULL;
	//tData_Unit *pDataUnitPre = NULL;
	tCodec_segMem_Context decodetcodec_Context = {0};
    tCodec_segMem_Context *pContext = &decodetcodec_Context;
	u8 sduIdx = 0;
	u8 sduType = 0;
	//u8 fcs = 0;
	u32 unPackOffset = 0;

	codec_segMem_ContexInit( pContext, pPduDataUnitHdr,0);
	
	
    pstMacDlTbInfo->stMacPduHdrInfo.protoVer = codec_segMem_GetBits(pContext, 4);
    pstMacDlTbInfo->stMacPduHdrInfo.netType = codec_segMem_GetBits(pContext, 4);
    pstMacDlTbInfo->stMacPduHdrInfo.netID = codec_segMem_GetBits(pContext, 8);

    pstMacDlTbInfo->stMacPduHdrInfo.srcID = codec_segMem_GetBits(pContext, 6);
    pstMacDlTbInfo->stMacPduHdrInfo.destID =  codec_segMem_GetBits(pContext, 6);

    pstMacDlTbInfo->stMacPduHdrInfo.dataSduFlg = codec_segMem_GetBits(pContext, 1);
    pstMacDlTbInfo->stMacPduHdrInfo.rsv = codec_segMem_GetBits(pContext, 3);
    
    pstMacDlTbInfo->stMacPduHdrInfo.sduNum = codec_segMem_GetBits(pContext, 8);

    for (sduIdx = 0; sduIdx < pstMacDlTbInfo->stMacPduHdrInfo.sduNum; sduIdx++)
    {
        sduType = codec_segMem_GetBits(pContext, 4);

		switch(sduType)
		{
			case SDU_TYPE_NETWORK_CONFIG:
			{
				pstMacDlTbInfo->netCfgValidFlag = 1;
				pstMacDlTbInfo->stNetCfgSduInfo.length = codec_segMem_GetBits(pContext, 16);
				pstMacDlTbInfo->stNetCfgSduInfo.sduType = SDU_TYPE_NETWORK_CONFIG;
			}break;
			case SDU_TYPE_NETWORK:
			{
				pstMacDlTbInfo->astNetCtrlSduInfo[pstMacDlTbInfo->netCtrlSduCnt].sduType = SDU_TYPE_NETWORK;
				pstMacDlTbInfo->astNetCtrlSduInfo[pstMacDlTbInfo->netCtrlSduCnt].length = codec_segMem_GetBits(pContext, 16);
				pstMacDlTbInfo->netCtrlSduCnt++;
			}break;
			case SDU_TYPE_BETWEEN_DIFF_NETWORKS:
			{
				pstMacDlTbInfo->astNetBtwDiffSduInfo[pstMacDlTbInfo->netBtwDiffSduCnt].sduType = SDU_TYPE_BETWEEN_DIFF_NETWORKS;
				pstMacDlTbInfo->astNetBtwDiffSduInfo[pstMacDlTbInfo->netBtwDiffSduCnt].length = codec_segMem_GetBits(pContext, 16);
				pstMacDlTbInfo->netBtwDiffSduCnt++;
			}break;
			case SDU_TYPE_ARQ_FEEDBACK:
			case SDU_TYPE_ARQ_DISCARD:
			case SDU_TYPE_ARQ_RESET:	
			{
				
				pstMacDlTbInfo->astArqSduInfo[pstMacDlTbInfo->arqSduCnt].sduType = sduType;
				pstMacDlTbInfo->astArqSduInfo[pstMacDlTbInfo->arqSduCnt].length = codec_segMem_GetBits(pContext, 16);
				pstMacDlTbInfo->arqSduCnt++;
			}break;

			case SDU_TYPE_UM_DATA:
			case SDU_TYPE_AM_RE_DATA:
			case SDU_TYPE_AM_DATA:
			{
				pstMacDlTbInfo->astDataSduInfo[pstMacDlTbInfo->dataSduCnt].sduType = sduType;
				pstMacDlTbInfo->astDataSduInfo[pstMacDlTbInfo->dataSduCnt].length = codec_segMem_GetBits(pContext, 16);
				pstMacDlTbInfo->dataSduCnt++;
			}break;	
			default:
			{				
				plLog(ERR, "%s error type:%d\n", __func__,sduType);
			}
			
						
			
		}
    }

    if (pstMacDlTbInfo->stMacPduHdrInfo.sduNum & 0x1)
    {
        codec_segMem_GetBits(pContext,4);
    }

	pstMacDlTbInfo->stMacPduHdrInfo.FCS = codec_segMem_GetBits(pContext,8);
#if 0
	pDataUnitCurr = codec_ContexGetCurrDataUnit(pContext);
	pDataUnitCurr->Start = codec_ContexGetCurrUnitDataOffset(pContext);
	pDataUnitCurr->pDataSeg += pDataUnitCurr->Start;
	pDataUnitCurr->length -= pDataUnitCurr->Start;
	
	pDataUnitPre = codec_ContexGetPreDataUnit(pContext);

	if (pDataUnitPre != pDataUnitCurr)
	{
		pDataUnitPre->pNext = NULL;
		//释放pdu header占用的内存 pPduDataUnitHdr
		SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pPduDataUnit);
	}

#else
	pDataUnitCurr = codec_ContexGetCurrDataUnit(pContext);
	unPackOffset = codec_ContexGetCurrUnitDataOffset(pContext);

	if (pDataUnitCurr->length == unPackOffset)
	{
		pDeallocDataUnit = pDataUnitCurr;
		pDataUnitCurr = pDataUnitCurr->pNext;
	}
	else
	{
		pDataUnitCurr->Start += unPackOffset;
		pDataUnitCurr->length -= unPackOffset;
		pDataUnitCurr->pDataSeg += unPackOffset;

		pDeallocDataUnit = codec_ContexGetPreDataUnit(pContext);
	}
	
	if (pPduDataUnit != pDataUnitCurr)
	{
		//释放pdu header占用的内存 pPduDataUnitHdr
		pDeallocDataUnit->pNext = NULL;
		SYS_LOCAL_MEM_DEALLOC_DL_BLK_LOCK(pPduDataUnit);
	}
	#endif

	

	return pDataUnitCurr;
	
}

void getOfflineNode(u32 preNbrMap, u32 newNbrMap, u8* offlineNodeList, u8* offlineNodeNum)
{
    if (offlineNodeList == NULL || offlineNodeNum == NULL)
    {
        return;
    }

    *offlineNodeNum = 0;
    
    memset(offlineNodeList, 0, CONFIG_MAX_NODE_NUM);

    u32 offlineBitmap = preNbrMap & (~newNbrMap);
    
    if (offlineBitmap == 0)
    {
        return;
    }

    for (u8 bitIdx = 0; bitIdx < CONFIG_MAX_NODE_NUM; bitIdx++)
    {
        if ((offlineBitmap & (1U << bitIdx)) != 0)
        {
            offlineNodeList[*offlineNodeNum] = bitIdx + 1;
            (*offlineNodeNum)++;
        }
    }

    return;
}


void nbrNodeOfflineCheck(void)
{
    static u32 preNbrMap = 0;
    u32        newNbrMap = query_1hop_neighbor_map();
    
    if(preNbrMap == newNbrMap)
    {
        return;
    }
    
    if(0 == preNbrMap){
        preNbrMap = newNbrMap;
        return;
    }

    u8 offlineNodeList[CONFIG_MAX_NODE_NUM] = {0};
    u8 offlineNodeNum = 0;

    getOfflineNode(preNbrMap, newNbrMap, offlineNodeList, &offlineNodeNum);

    preNbrMap = newNbrMap;

    if((0 == offlineNodeNum) || (CONFIG_MAX_NODE_NUM < offlineNodeNum))
    {
        return;
    }

    for(u8 i = 0; i < offlineNodeNum; i++)
    {
        nbrNodeOfflineRstTxMac(offlineNodeList[i]);
        nbrNodeOfflineRstRxMac(offlineNodeList[i]);
        nbrNodeOfflineRstCipher(offlineNodeList[i]);

        plLog(ERR, "nbrNodeOfflineCheck: offline nodeId: %d", offlineNodeList[i]);
    }

    return;
}

/*
*  getNextHopNodeId
*/
  _NO_INSTRUMENT_    u8 getNextHopNodeId(u8 nodeId)
{
    u8 nextHopId;
#ifdef PC_TEST
    nextHopId = g_macNextHopIdStub;
#else
    nextHopId = find_nexthop(nodeId);
#endif
    return nextHopId;
}

/*
*  getSelfNodeId
*/
  _NO_INSTRUMENT_    u8 getSelfNodeId()
{
#ifdef PC_TEST
    return g_macSelfNodeIdStub;
#else
    return get_own_node_id();

#endif
}

/*
*  system_data_free
*/
  _NO_INSTRUMENT_    void system_data_free(void* ptr)
{
    // Free AM SDU at here
    // Call osalBlockPut to free APP SDU
#ifndef PC_TEST
    osalBlockPutApi((void *)ptr,__func__,__LINE__);
#endif
    return;
}

/*
*  current injection is only for node id
*  integration test only
*/
  _NO_INSTRUMENT_    void nodeInfoMacInjection(u32* param0)
{
#ifdef PC_TEST
    if(gNodeInfoMacInjection == FALSE){
        return;
    }
    *param0 = 0x03;
#endif
}

// data validate func
#if 0
void validateDataBuff(u8* pData, u16 length){
    if(length<4){
        return;
    }
	// compare first 4 bytes with last 4 bytes.
    int res = memcmp(pData, (pData + length-4), 4);
    // assert when not same
    assert(res==0);
}
#endif
  // this is for sdu data.
u8* rxMacMemoryAlloc(u16 byteLen, const char *func, u32 line)
{
	  void* p = NULL;
#if RX_MAC_SYSTEM_MALLOC
	  p = pl_l2_malloc_dl(byteLen);
	  return (u8*)p;
#else
	  int status = TX_SUCCESS;
      status = osalBlockGetApi((void **)&p, SDU_BLOCK, byteLen, 0, func, line);
	  return (status == TX_SUCCESS) ? ((u8*)p) : NULL;
#endif
  }
  
  // this is for sdu data.
void rxMacMemoryFree(u8* p, const char *func, u32 line)
{
#if RX_MAC_SYSTEM_MALLOC
		  pl_l2_free_dl((void*)p);
#else
	if ((void*)p != TX_NULL) {
		osalBlockPutApi((void*)p, func, line);
	}
#endif
  }
// init rx-tx-arq instance
void initArqReportCtrl(){
    memset(&g_ArqRptCtrl, 0, sizeof(arqRptCtrl_t));
}

  _NO_INSTRUMENT_   void packDataSduHdr_UT0()
{
	tDataSduHeader DataSduHdr = {0};
	tDataSduHeader DataSduHdr_unpack = {0};
	tData_Unit *pDataPktHeader = NULL;
	tData_Unit *pDataUnitCurr = NULL;
	u32 dataHdrLen = 0;

	DataSduHdr.initDestID = 5;
	DataSduHdr.macIdOptFlag = 1;
	DataSduHdr.sduFragTag = 2;
	DataSduHdr.sduSendSN = 100;
	DataSduHdr.initDestNodeMacAddr[5] = 0xaa;
	DataSduHdr.initSrcNodeMacAddr[5] = 0xbb;

	pDataPktHeader = mac_packDataSduHdr_linkMem(SDU_TYPE_AM_DATA,&DataSduHdr);

	pDataUnitCurr = mac_unPackDataSduHdr_linkMem(SDU_TYPE_AM_DATA,&DataSduHdr_unpack,pDataPktHeader,&dataHdrLen);

	memset(&DataSduHdr_unpack,0x0,sizeof(tDataSduHeader));
	pDataPktHeader = NULL;

	pDataPktHeader = mac_packDataSduHdr_linkMem(SDU_TYPE_UM_DATA,&DataSduHdr);

	pDataUnitCurr = mac_unPackDataSduHdr_linkMem(SDU_TYPE_UM_DATA,&DataSduHdr_unpack,pDataPktHeader,&dataHdrLen);

	pDataUnitCurr = pDataUnitCurr;//for compile warning

	return;
}

  _NO_INSTRUMENT_   void packArqSduHdr_UT0()
{
	tArqFeedBackSduInfo stFeedBackInfo = {0};
	tArqFeedBackSduInfo stFeedBackInfo_unPack = {0};
	tArqDiscardSduInfo stDiscardInfo = {0};
	tArqDiscardSduInfo stDiscardInfo_unPack = {0};
	tArqResetSduInfo stResetInfo = {0};
	tArqResetSduInfo stResetInfo_unPack = {0};
	tData_Unit *pDataPktHeader = NULL;
	//u32 length = 0;

	stFeedBackInfo.receiveID = 5;
	stFeedBackInfo.sendID = 6;
	stFeedBackInfo.receiveWindows = 100;
	stFeedBackInfo.sduSN = 10;
	stFeedBackInfo.sduFeedBackMapNumIdx = 1;
	stFeedBackInfo.feedBackMap[0] = 0xaa;
	stFeedBackInfo.feedBackMap[1] = 0xbb;
	mac_packArqSdu_linkMem(SDU_TYPE_ARQ_FEEDBACK,&stFeedBackInfo,&pDataPktHeader);
	mac_unPackArqSdu_linkMem(SDU_TYPE_ARQ_FEEDBACK,&stFeedBackInfo_unPack,pDataPktHeader);

	pDataPktHeader = NULL;
	stDiscardInfo.receiveID = 5;
	stDiscardInfo.sendID = 6;
	stDiscardInfo.discardSduSN = 100;
	stDiscardInfo.sduDiscardMapNumIdx = 1;
	stDiscardInfo.discardMap[0] = 0xaa;
	stDiscardInfo.discardMap[1] = 0xbb;
	mac_packArqSdu_linkMem(SDU_TYPE_ARQ_DISCARD,&stDiscardInfo,&pDataPktHeader);
	mac_unPackArqSdu_linkMem(SDU_TYPE_ARQ_DISCARD,&stDiscardInfo_unPack,pDataPktHeader);

	pDataPktHeader = NULL;
	stResetInfo.receiveID = 5;
	stResetInfo.sendID = 6;
	stResetInfo.resetReason = 1;
	mac_packArqSdu_linkMem(SDU_TYPE_ARQ_RESET,&stResetInfo,&pDataPktHeader);
	mac_unPackArqSdu_linkMem(SDU_TYPE_ARQ_RESET,&stResetInfo_unPack,pDataPktHeader);
	
}

  _NO_INSTRUMENT_   void mac_dataSduSplit_UT0()
{
	tData_Unit *pSduDataHeader = NULL;
	
	pSduDataHeader = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(30);
	mac_dataSduSplit(pSduDataHeader,30,15);

	pSduDataHeader = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(40);
	mac_dataSduSplit(pSduDataHeader,40,32);

	pSduDataHeader = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(40);
	mac_dataSduSplit(pSduDataHeader,40,30);

	pSduDataHeader = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(40);
	mac_dataSduSplit(pSduDataHeader,40,36);
	
}

void reSegReassembleInit(void)
{
    memset(&g_umReSegSduItem, 0, sizeof(g_umReSegSduItem));
    memset(&g_amReSegSduItem, 0, sizeof(g_amReSegSduItem));

    g_umReSegSduPool.capacity = MAX_RESEG_REASSEMBLE_UM_SDU_CNT;
    g_umReSegSduPool.sduElem  = g_umReSegSduItem;
    INIT_LIST_HEAD(&g_umReSegSduPool.sduReasmList);

    g_amReSegSduPool.capacity = MAX_RESEG_REASSEMBLE_AM_SDU_CNT;
    g_amReSegSduPool.sduElem  = g_amReSegSduItem;
    INIT_LIST_HEAD(&g_amReSegSduPool.sduReasmList);

}

static reSegSduItem_t *findReSegSduItem(reSegSduItemPool_t *pool, tDataSduHeader *pHeader)
{
    u32 capacity = pool->capacity;
    reSegSduItem_t *elem = pool->sduElem;
    u32 index = pHeader->sduSendSN % capacity;

    for (u32 i = 0; i < capacity; i++)
    {
        reSegSduItem_t *item = &elem[index];

        if (!item->used)
        {
            return NULL;
        }

        if (item->sduhead.initSrcID  == pHeader->initSrcID && 
            item->sduhead.initDestID == pHeader->initDestID && 
            item->sduhead.initSendSduSN  == pHeader->initSendSduSN &&
            item->sduhead.sduSendSN  == pHeader->sduSendSN)
        {
            return item;
        }

        index = (index + 1) % capacity;
    }

    return NULL;
}

static reSegSduItem_t *allocReSegSduItem(reSegSduItemPool_t *pool, tDataSduHeader *pHeader)
{
    u32 capacity = pool->capacity;
    reSegSduItem_t *elem = pool->sduElem;
    u32 index = pHeader->sduSendSN % capacity;

    for (u32 i = 0; i < capacity; i++)
    {
        reSegSduItem_t *item = &elem[index];

        if (!item->used)
        {
            memset(item, 0, sizeof(reSegSduItem_t));
            item->used = 1;
            return item;
        }

        index = (index + 1) % capacity;
    }

    return NULL;
}

void freeReSegSduItem(reSegSduItem_t *item)
{
    if (item && item->used)
    {
        list_del_init(&item->listNode);
        memset(item, 0, sizeof(reSegSduItem_t));
    }
}

#ifndef WIN32

void reSegSduReassembleTimeoutCheck(void)
{
    u32 curTtcCounter = TTC_getCounterValue();
    const u32 reSegReassembleSdu_TH   = MAX_RESEG_REASSEMBLE_SDU_TH * TTC_counterPerMs();

    reSegSduItem_t *item = NULL;
    reSegSduItem_t *nextItem = NULL;

    // ====================
    // 清理 UM 超时链表
    // ====================
    list_for_each_entry_safe(item, nextItem, &g_umReSegSduPool.sduReasmList, listNode)
    {
        if ((curTtcCounter - item->timestamp) >= reSegReassembleSdu_TH)
        {
            rxMacMemoryFree(item->pSduData, __func__, __LINE__);
            freeReSegSduItem(item);
        }
        else
        {
            break;
        }
    }

    // ====================
    // 清理 AM 超时链表
    // ====================
    list_for_each_entry_safe(item, nextItem, &g_amReSegSduPool.sduReasmList, listNode)
    {
        if ((curTtcCounter - item->timestamp) >= reSegReassembleSdu_TH)
        {
            rxMacMemoryFree(item->pSduData, __func__, __LINE__);        
            freeReSegSduItem(item);
        }
        else
        {
            break;
        }        
    }
}
#endif

 BOOL isRangeOverlap(u32 s1, u32 e1, u32 s2, u32 e2)
{
    return (s1 < e2) && (s2 < e1);
}

reSegSduItem_t *reSegSduReassembleData(tDataSduHeader *pHeader, u8 *pData, u32 dataLen, BOOL isUm)
{
    reSegSduItemPool_t  *pool = NULL;
    reSegSduItem_t      *item = NULL;
    u16     offset = 0;

    if (pHeader == NULL || pData == NULL || dataLen == 0)
    {
        return NULL;
    }

    pool = isUm ? &g_umReSegSduPool : &g_amReSegSduPool;
        
    item = findReSegSduItem(pool, pHeader);

    plLog(INF, "umck relay reseg: i-sid %d i-did %d isn %d, sn %d, realyReseg %d %d %d %d Len %d dataLen %d pData %p",
        pHeader->initSrcID,  pHeader->initDestID, pHeader->initSendSduSN, pHeader->sduSendSN,
        pHeader->reSegFI,    pHeader->reSegLastFlag, pHeader->reSegOffSet, pHeader->reSegOrgSduPayLen, 
        pHeader->sduDataLen, dataLen, pData);

    if (NULL == item)
    {
        item = allocReSegSduItem(pool, pHeader);
        if (NULL == item)
        {
            rxMacMemoryFree(pData, __func__, __LINE__);
            return NULL;
        }

        item->used      = 1;        
        item->totalLen  = pHeader->reSegOrgSduPayLen;
#ifndef WIN32
        item->timestamp = TTC_getCounterValue();
#endif
		item->lastFlag  = 0;
        item->recvLen   = 0;
        item->sduhead   = *pHeader;
        item->sduhead.reSegFI   = 0;
        item->sduhead.reSegLastFlag = 0;
        item->sduhead.reSegOffSet   = 0;
        item->sduhead.sduDataLen    = item->sduhead.reSegOrgSduPayLen;
        item->sduhead.reSegOrgSduPayLen   = 0;
        
        offset          = pHeader->reSegOffSet;

        if (offset == 0)
        {
            item->pSduData = pData;
            item->recvLen  = dataLen;
        }
        else
        {
            item->pSduData = rxMacMemoryAlloc(item->totalLen, __func__, __LINE__);
            if (item->pSduData == NULL)
            {
                rxMacMemoryFree(pData, __func__, __LINE__);
                freeReSegSduItem(item);
                return NULL;
            }
            
            memcpy(item->pSduData + offset, pData, dataLen);
            item->recvLen = dataLen;

            rxMacMemoryFree(pData, __func__, __LINE__);
        }

        list_add_tail(&item->listNode, &pool->sduReasmList);

        plLog(INF, "um reseg item: lastFlag %d totalLen %d recvLen %d sduAddr %p", 
            item->lastFlag, item->totalLen, item->recvLen, item->pSduData);

    }
    else
    {
        offset = pHeader->reSegOffSet;

        if (offset + dataLen > item->totalLen)
        {
            plLog(ERR, "%s reseg offset %d dataLen %d totalLen %d \n", __func__, offset, dataLen, item->totalLen);
            rxMacMemoryFree(pData, __func__, __LINE__);
            return NULL;
        }

        if (isRangeOverlap(0, item->recvLen, offset, offset + dataLen))
        {
            plLog(INF, "Duplicate fragment! offset=%d len=%d (recvLen=%d)\n", offset, dataLen, item->recvLen);
            rxMacMemoryFree(pData, __func__, __LINE__);
            return NULL;
        }

        memcpy(item->pSduData + offset, pData, dataLen);
        item->recvLen += dataLen;

        if (pHeader->reSegLastFlag)
        {
            item->lastFlag = 1;
        }

        rxMacMemoryFree(pData, __func__, __LINE__);

        plLog(INF, "um reseg item: lastFlag %d totalLen %d recvLen %d sduAddr %p ", 
            item->lastFlag, item->totalLen, item->recvLen, item->pSduData);
        
        if (item->lastFlag && (item->recvLen == item->totalLen))
        {            
            return item;
        }
    }

    return NULL;
}


/**
  ****************************************************************************************
  * @brief  to do with radio link clear in mac layer based on node_list before radio link establish
  
  * @param node_list : the node lists to those  links established , now need to clear. bitmaps
  *
  * @return   void   
  * 
  * @note  
  *      
  ****************************************************************************************
  */

void mac_rlf_clear(u32 node_list)
{
	u8 i=0;
    //clear am ENTITY or UM ENTITY
    for(i=0;i<MAX_NODE_NUM;i++)
	{
		if(node_list & (1<<i))
		{
			nbrNodeOfflineRstTxMac(i+1);
        	nbrNodeOfflineRstRxMac(i+1);
        	nbrNodeOfflineRstCipher(i+1);
		}
	}
}


