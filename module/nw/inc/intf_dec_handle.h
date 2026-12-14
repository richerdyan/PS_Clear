/**
 ****************************************************************************************
 *
 * @file intf_dec_handle.h
 *
 * @brief Definitions of inteference detection handle function and parameters.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */

#ifndef _INTF_DEC_HANDLE_H_
#define _INTF_DEC_HANDLE_H_

#include "data_type_def.h"
#ifndef WIN32
#include "global_types.h"
#endif
#include "psinterface.h"

#ifdef __cplusplus
extern "C" {
#endif

void trig_intf_dec_extEvent(u16 supFrmNo,u8 frmNo, u8 subFrmNo);
void intf_dec_feedback_handle(L1C_NW_INTERFERENCE_DECISION_FEEDBACK_MSG_S* pMsgBody);
void intf_dec_beacon_handle(u8 nodeId, u8 bw, u8 chan, u8 mcs, u8* pPrbMask, u8 uptNum, u8 isUptNow);
void intf_dec_joinNwReq_handle(u8 nodeId,u8 bw,u8 chan,u8 mcs,u8* pPrbMask);
void intf_dec_timeTrig_handle(u16 supFrmNo,u8 frmNo, u8 subFrmNo);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
