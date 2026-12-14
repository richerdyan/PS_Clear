/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _RX_MAC_TASK_H_
#define _RX_MAC_TASK_H_

#include "data_type_def.h"
#include "mac_rlc_common.h"

typedef struct
{
	u8    ucDmacState;      /*DMAC_STATE_E*/

	DRLC_CONTEXT_S rlcRxContext[MAX_NODE_NUM];

	REORDER_CONTEXT_S rlcLastReorderContext[MAX_NODE_NUM];
    RX_APP_SDU_RX_IND_S pendingSduToApp[MAX_NODE_NUM];
}dmacContext_t;
#define nodeIdToIndex(nodeId) ((nodeId)-1)

typedef struct 
{
    u32 l1c2MacSduLen;
    u32 l1c2MacErrSduLen;    
    u32 l1c2MacDataSduLen;
    u32 l1c2MacUmDataSduLen;
    u32 l1c2MacAmDataSduLen;
    u32 l1c2MacAmReDataSduLen;
    
    u32 macDataSduLen;
    u32 macDropDataSduLen;
    u32 mac2AppDataLen;
}rxMacTputInfo_t;


typedef struct
{
    u32 totalUmLossSduSn;
    u32 totalUmSduSn;
    u32 totalUmLossSduSrcSn;
    u32 totalUmSduSrcSn;
    u32 appTotalUmSduSrcSn;    

    u32 totalAmLossSduSn;
    u32 totalAmSduSn;
    u32 totalAmLossSduSrcSn;
    u32 totalAmSduSrcSn;
    u32 appTotalAmSduSrcSn;    
    
}rxMacSduStatistics_t;

void    rxMacTaskEntry(ul32 taskInPara);
int dmac_handle_pdu_data(void* pdata, u32 length,u32 subFrametype, tMac_TB_Info* pTbInfo, u8 frameIdx);
s32 mac_dlDeMuxAsm_lineMem(u8 *pPduData,u32 pduLen,tMac_TB_Info *pstMacDlTbInfo,u8 frameIdx);
void timer10ms_macRlcBootStrap();
void timer10ms_rxMacRlcKill();
void timer10ms_rxMacRlcDeactive();
void rx_mac_periodic_timer_hdl();
void rxMacPduDMACtrlCfgSduDMA(rxMacPduDMACtrl_t* pThis, u8* dst, u8* src, u16 len);
void rxMacPduDMACtrlFinSduDMA(rxMacPduDMACtrl_t* pThis);
void destructRxMacPduCtrl(rxMacPduCtrl_t* pThis);
void rlsPendingSduToApp(RX_APP_SDU_RX_IND_S *pstSduInfo);
void flush_um_reorder_list(UM_PDU_LIST_S*  p);

#endif
