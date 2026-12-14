/**
 ****************************************************************************************
 *
 * @file at_cmd_subfunc.h
 *
 * @brief Definitions of inteference detection handle function and parameters.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */

#ifndef _AT_CMD_SUBFUNC_H_
#define _AT_CMD_SUBFUNC_H_

#include "data_type_def.h"
#ifndef WIN32
#include "global_types.h"
#endif
#include "psinterface.h"
#include "at_common.h"
#include "at_main.h"

#ifdef __cplusplus
extern "C" {
#endif
void AT_Handle_throughputMode_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_throughputMode_other(tAT_Command_Action action);
void AT_Handle_startChanQualityStatistics_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_startChanQualityStatistics_other(tAT_Command_Action action);
void AT_Handle_startPduRcvStatistics_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_startPduRcvStatistics_other(tAT_Command_Action action);
void AT_Handle_fixMcsSet_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_fixMcsSet_other(tAT_Command_Action action);
void AT_Handle_antiIntfChan_excute(char *pCmdStr, u32 *pNextState);
void AT_Handle_antiIntfChan_other(tAT_Command_Action action);
void AT_Handle_intfDecPeriod_excute(char *pCmdStr, u32 *pNextState);
void AT_Handle_intfDecPeriod_other(tAT_Command_Action action);
void AT_Handle_intfDecNetwork_excute(char *pCmdStr, u32 *pNextState);
void AT_Handle_intfDecNetwork_other(tAT_Command_Action action);
int AT_Handle_devConfig_excute(char *pCmdStr, u32 *pNextState);
void AT_Handle_devConfig_query(char *buffer,u32 bufferLen);
int AT_Handle_caliConfig_excute(char *pCmdStr, u32 *pNextState);
void AT_Handle_caliConfig_query(char *buffer,u32 bufferLen);
void AT_Handle_serialBusConfig_excute(char *pCmdStr, u32 *pNextState);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
