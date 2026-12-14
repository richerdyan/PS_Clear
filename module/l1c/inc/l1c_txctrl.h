/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef L1C_TXRXCTRL_H
#define L1C_TXRXCTRL_H
#include "stdio.h"
#include "l1_interface.h"


#define MAX_CB_SIZE_Z      6144    /* Maximum code block size */
#define MAX_SIZE_Z  MAX_CB_SIZE_Z
#define MAX_TB_SIZE          10000   /* Maximum TB size, it should be 75376 bits */
#define CRC_LEN                 24      /* CRC length */
#define SB_INTRLVR_COL    32      /* Number of column in subblock interleaver */
#define SC_PER_RB               12      /* Number of subcarrier in a RB */
#define TC_TABLE_INDEX_LEN      188     /* Possible Turbo interleaver size */
#define TBS_TBALE_INDEX_LEN     27      /* Maximum number of TBS index */
#define UL_MSC_TABLE_INDEX_LEN  32      /* Maximum number of MCS index */
#define MAX_RB_SIZE             110     /* Maximun number of RB */

#define DEFAULT_CONTROL_MCS 0x6

#define GET_CEILING(a,b) (((a)%(b))?(a)/(b)+1:(a)/(b))
#define GET_FLOOR(a,b) ((a)/(b))

//static u8 bw_table[4]={25, 50, 100};/*5M,10M,15M*/
/* Table 7.1.7.1- in TS 36.213 */
static const u8 tx_mod_tbs_index[UL_MSC_TABLE_INDEX_LEN][2] =
{
    {2, 0},{2, 1},{2, 2},{2, 3},{2, 4},{2, 5},{2, 6},{2, 7},{2, 8},{2, 9},
    {4, 9},{4, 10},{4, 11},{4, 12},{4, 13},{4, 14},{4, 15},
    {6, 15}, {6, 16},{6, 17},{6, 18}, {6, 19},{6, 20},{6, 21},{6, 22},{6, 23},{6, 24},{6, 25},{6, 26},
    {2, 0},  {4, 0},  {6, 0}
};
static const u8 mod_tbs_index_mcs[UL_MSC_TABLE_INDEX_LEN] =
{0,1,2,3,4,5,6,7,8,9,9,10,11,12,13,14,15,15,16,17,18,19,20,21,22,23,24,25,26,0,0,0};
typedef struct {
    u16 K;
    u16 f1;
    u16 f2;
}tc_param_t;


//u8 getMaxMcs(u8 isDataSf);
u8 getMaxMcsSnr(u8 isDataSf, u8 targetNodeId);
u32 getMaxTbsize(u8 rb_num, u8 sfStrucType, u8 mcs, u8 maxRbNum);
void l1c_prepare_tx_to_fpga();
void l1c_prepare_fbonly_to_fpga();
void  configPschToFpga();
u8 getSpecialPschRbNum(u16 specialPschSize, u8 sfStrucType);
void determineNewHarqId(Harq_tx_table *harqTbl);//should check harqTbl valid before calling
void fillLocalizePrbBitmapType2(subframe_config_t* subframe_header, u8 rbStart, u8 rbLength);
void fillPrbBitmapType0(subframe_config_t* subframe_header, u8 P, u32 rbgBitmap);

#endif
