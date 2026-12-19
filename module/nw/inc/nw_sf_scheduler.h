#ifndef _NW_SF_SCHEDULER_H_
#define _NW_SF_SCHEDULER_H_
/**
 ****************************************************************************************
 *
 * @file nw_sf_scheduler.h
 *
 * @brief To define relative functions about subframe scheduler.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */

#include "data_type_def.h"
#include "nw_config.h"
#include "psinterface.h"
#include "node_infos_base.h"


#define NW_HARQ_ENABLE


#ifdef STATIC_SF_ALLOC

#define SCHDL_REGION_NUM                         (8)     //a super frame is divided into 4 regions for schedule
#define RF_NUM_IN_REGION                         (32 / SCHDL_REGION_NUM)  //rf number of a region

/*  Uncomment to enable a lightweight MfTDMA-like dynamic data-slot overlay.
 *  When disabled (default), the original static schedule is used unchanged. */
/* #define DYNAMIC_DATA_SLOT */

void nw_sf_schdl_table_calc(u8 max_num);
void nw_tx_rx_sf_schdl(u8 regionIdx, u8 rfNumInRegion, u8 isFirst);
#ifdef DYNAMIC_DATA_SLOT
void nw_dynamic_slot_get_tx_bitmap(u32 *bitmapOut, u8 rfNum);
void nw_dynamic_slot_rx_bitmap(u8 srcNodeId, u32 *bitmapIn, u8 rfNum);
#endif
#endif  //STATIC_SF_ALLOC


void nw_data_demand_req_hdl(TX_NW_DATA_BYTE_DEMAND_MSG_S * msgbody);  //handle tx sf request

u32 nw_sf_get_byte_num_of_2sfs(u8 mcs);
u32 nw_sf_get_byte_num_of_1sf(u8 mcs);
u32 nw_sf_get_ctrl_tb_bytes(u8 mcs);
u8 nw_rg_link_alloc_mcs(u8 peerNodeId);

void nw_get_sf_schdl_infos(u8 sfIdx, u8 rfIdx,sf_schdl_t* sf_schdl);
#ifndef RAND_M_SF_ALLOC
void nw_get_sf_schdl_infos_with_interfer(u8 sfIdx, u8 rfIdx, u16 supfIdx, sf_schdl_t* sf_schdl);
#else
void nw_get_sf_schdl_infos_with_interfer_opt(u8 sfIdx,u8 rfIdx,u16 supfIdx, sf_schdl_t* sf_schdl);
u8 nw_get_m_sf(u16 supf, u8 rfi, u8 sfi, sf_schdl_t* sfSchdl, u8 updFlag);
u8 is_mea_sf(u16 supf, u8 rf, u8 subf, u8 n);
#endif

#ifdef NW_HARQ_ENABLE
void nw_harq_retx_pdu_req_hdl(L1C_NW_RETX_PDU_DEMAND_MSG_S *msgbody);
void nw_harq_pdu_retx_finish_hdl(L1C_NW_PDUNUM_RETX_FINISH_MSG_S *msgBody);
#endif
void nw_data_tx_finish_hdl(TX_NW_DATA_BYTE_TX_FINISH_MSG_S * msgBody);
void update_snr_report(L1C_NW_CHANNEL_QUALITY_REPORT_MSG_S* msgBody);

//void nw_assigned_interfer_meas_sf(void);
void nw_alloc_sf_action_d2d_and_star_with_interfer(void);
void nw_tx_rx_sf_schdl_with_interfer(u8 regionIdx, u8 rfNumInRegion, u8 isFirst);

#ifdef WIN32
void debug_print_sf(void);
#endif

#endif
