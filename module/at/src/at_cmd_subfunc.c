/**
 ****************************************************************************************
 *
 * @file at_cmd_subfunc.c
 *
 * @brief implementation of sub-function of at command.
 *
 * Copyright (C) Inspur Group. 2025-
 *
 ****************************************************************************************
 */
#include "at_cmd_subfunc.h"
#include "node_infos_base.h"
#include "intf_param_infos.h"
#include "app_task.h"
#include "l1_interface.h"
#include "l1crx_task.h"
#include "ps_sw_config.h"

#ifdef WIN32
#define XUARTPS_MAX_RATE	 6240000U
#define XUARTPS_MIN_RATE	 110U
#else
#include "xuartps.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define AT_CHECK_INT(pIn, pOutVar, destField) \
    do { \
        pIn = AT_get_int(pIn, (int*)&pOutVar); \
        if (NULL == pIn) { \
            AT_send_text("\r\nERROR\r\n", strlen("\r\nERROR\r\n")); \
            return; \
        } \
        destField = pOutVar; \
    } while(0)

#define AT_CHECK_TOKEN(pIn, cmdStr, sep) \
    do { \
        pIn = AT_find_token(cmdStr, sep); \
        if (NULL == pIn) { \
            AT_send_text("\r\nERROR\r\n", strlen("\r\nERROR\r\n")); \
            return; \
        } \
    } while(0)

extern void hexcopy(u8 *dest, u8 *src, u32 length);
extern void charcopy(u8 *dest, u8 *src, u32 length);
extern u8* charSegmentCopy(u8 *dest, u8 *src, u32 length);
extern char * AT_find_token(char * str, char *delimiter);
extern char AT_find_tokens(char * str, char *delimiter, char len);
extern char * AT_get_int(char *str, int *val);
extern char * AT_get_int_vld(char *str, int *val, int *vld);
extern u8 AT_judge_isDefault(char *str);
extern char * AT_get_source_mask(char *str, int *val);
extern char * AT_get_str(char *str, char *param);
extern void AT_send_text(char * pu8text, u32 u8len);
extern void AT_Send_Error(u32 error_code);
extern void AT_send_result(tAT_ResultCode result_code);

void AT_Handle_throughputMode_excute(char* pCmdStr, u32* pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    AT_CMD_START_THROUGHPUTMODE_MSG_S *pMsgBody;

    if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(AT_CMD_START_THROUGHPUTMODE_MSG_S), 0, __func__, __LINE__))
	{
        //set default value
    }else{
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    pParams = AT_find_token(pCmdStr, "=");
    if(pParams == NULL){
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    //get txOrRx
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if(pParams && (intPara >= 0 && intPara <= 1)){
        pMsgBody->txOrRx = (u8)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_ERROR_INVALID_PARA);
        return;
    }

    //get startOrEnd
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if((intPara >= 0 && intPara <= 1)){
        pMsgBody->startOrEnd = (u8)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_START_THROUGHPUTMODE, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_START_THROUGHPUTMODE_MSG_S));
    AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_throughputMode_other(tAT_Command_Action action)
{
    switch(action){
        case AT_COMMAND_READ:
            AT_Send_Error(AT_ERROR_NOCHECK_PARA);
        break;
        case AT_COMMAND_TEST:
            AT_Send_Error(AT_ERROR_NOSUPPORT_TEST);
        break;
        default:
            AT_send_result(AT_RESULT_ERROR);
        break;
    }
}

void AT_Handle_startChanQualityStatistics_excute(char* pCmdStr, u32* pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    int intVal;
    AT_CMD_START_CHANQUALITY_STATISTICS_MSG_S *pMsgBody;

    if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(AT_CMD_START_CHANQUALITY_STATISTICS_MSG_S), 0, __func__, __LINE__))
	{
        //set default value
    }else{
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    pParams = AT_find_token(pCmdStr, "=");
    if(pParams == NULL){
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    //get srcNodeIdMap
    pParams   = AT_get_int_vld(pParams,(int*)&intPara,(int *)&intVal);
    if(pParams && (intVal == 1)){
        pMsgBody->NodeIdMap = intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_ERROR_INVALID_PARA);
        return;
    }

    //get minStatisticInterval
    intPara = 65536;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if((intPara >= 10 && intPara <= 65535)){
        pMsgBody->minStatisticInterval = (u16)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_START_CHANQUALITY_STATISTICS, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_START_CHANQUALITY_STATISTICS_MSG_S));
    AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_startChanQualityStatistics_other(tAT_Command_Action action)
{
    switch(action){
        case AT_COMMAND_READ:
            AT_Send_Error(AT_ERROR_NOCHECK_PARA);
        break;
        case AT_COMMAND_TEST:
            AT_Send_Error(AT_ERROR_NOSUPPORT_TEST);
        break;
        default:
            AT_send_result(AT_RESULT_ERROR);
        break;
    }
}

void AT_Handle_startPduRcvStatistics_excute(char* pCmdStr, u32* pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    int intVal;
    AT_CMD_START_PDU_RECV_STATISTICS_MSG_S *pMsgBody;

	if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(AT_CMD_START_PDU_RECV_STATISTICS_MSG_S), 0, __func__, __LINE__))	
	{
        //set default value
    }else{
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    pParams = AT_find_token(pCmdStr, "=");
    if(pParams == NULL){
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    //get NodeIdMap
    pParams   = AT_get_int_vld(pParams,(int*)&intPara,(int *)&intVal);
    if(pParams && (intVal == 1)){
        pMsgBody->NodeIdMap = intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_ERROR_INVALID_PARA);
        return;
    }

    //get minStatisticInterval
    intPara = 65536;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if((intPara >= 10 && intPara <= 65535)){
        pMsgBody->minStatisticInterval = (u16)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_START_PDU_RECV_STATISTICS, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_START_PDU_RECV_STATISTICS_MSG_S));
    AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_startPduRcvStatistics_other(tAT_Command_Action action)
{
    switch (action) {
    case AT_COMMAND_READ:
        AT_Send_Error(AT_ERROR_NOCHECK_PARA);
        break;
    case AT_COMMAND_TEST:
        AT_Send_Error(AT_ERROR_NOSUPPORT_TEST);
        break;
    default:
        AT_send_result(AT_RESULT_ERROR);
        break;
    }
}

void AT_Handle_fixMcsSet_excute(char* pCmdStr, u32* pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    AT_CMD_SET_FIX_MCS_MSG_S *pMsgBody;

	if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(AT_CMD_SET_FIX_MCS_MSG_S), 0, __func__, __LINE__))		
	{
        //set default value
    }else{
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    pParams = AT_find_token(pCmdStr, "=");
    if(pParams == NULL){
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    //get value1
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if(pParams && (intPara >= 0 && intPara <= 1)){
        pMsgBody->fixMcsEnable = intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_ERROR_INVALID_PARA);
        return;
    }

    //get minStatisticInterval
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if((intPara >= 0 && intPara <= 28)){
        pMsgBody->fixMcsVal = (u8)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_SET_FIX_MCS, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_SET_FIX_MCS_MSG_S));
    AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_fixMcsSet_other(tAT_Command_Action action)
{
    switch(action){
        case AT_COMMAND_READ:
            AT_Send_Error(AT_ERROR_NOCHECK_PARA);
        break;
        case AT_COMMAND_TEST:
            AT_Send_Error(AT_ERROR_NOSUPPORT_TEST);
        break;
        default:
            AT_send_result(AT_RESULT_ERROR);
        break;
    }
}

static u8 judge_valid_antiIntfChan(intfParamInfos_t *pIntfParams)
{
    u8 status = 0;
    // u32 chanIntervalBand;
    // u32 totFreqBand;
    //standard 1: hopBw <= maxDataBw
    if(pIntfParams->hopBw > pIntfParams->maxDataBw){
        status = 1;
        return status;
    }
    //standard 2: total frequency band <= 100MHz
#if 0
    chanIntervalBand = (pIntfParams->chanInterval+1)*2*180;
    totFreqBand = (1 << pIntfParams->maxDataBw)*5000 + (pIntfParams->chanNum-1)*chanIntervalBand;
    if(totFreqBand > 100000){
        status = 1;
        return status;
    }
#endif
    return status;
}

static void copy_antiIntfChan(intfParamInfos_t *pDestIntfParams,intfParamInfos_t *pSrcIntfParams)
{
    pDestIntfParams->initChanFreq = pSrcIntfParams->initChanFreq;
    pDestIntfParams->chanNum = pSrcIntfParams->chanNum;
    pDestIntfParams->chanInterval = pSrcIntfParams->chanInterval;
    pDestIntfParams->maxDataBw = pSrcIntfParams->maxDataBw;
    pDestIntfParams->hopBw = pSrcIntfParams->hopBw;
    memcpy(pDestIntfParams->chanMask,pSrcIntfParams->chanMask,16);
}
//subfunction of AT_Handle_antiIntfChan,used when action equal to AT_COMMAND_EXECUTE
void AT_Handle_antiIntfChan_excute(char *pCmdStr, u32 *pNextState)
{
    
    char *pParams = pCmdStr;
    u32 intPara;
    char strPara[64];   //here
    //msg_header_struct_t msg = {0};
    int  status = TX_SUCCESS;
    u8   isDefault;

    intfParamInfos_t newIntfParams;
    intfParamInfos_t *pIntfParams = get_intf_param_infos();

    //default value
    newIntfParams.initChanFreq = pIntfParams->initChanFreq; //
    newIntfParams.chanNum      = pIntfParams->chanNum;  
    newIntfParams.chanInterval = pIntfParams->chanInterval;       //
    newIntfParams.maxDataBw    = pIntfParams->maxDataBw;       //
    newIntfParams.hopBw        = pIntfParams->hopBw;       //
    memcpy(newIntfParams.chanMask,pIntfParams->chanMask,16);

    pParams = AT_find_token(pCmdStr, "=");

    //get init chan frequency
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 0;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 30000 && intPara <= 6000000){  //valid freq
            newIntfParams.initChanFreq  = (u32)intPara;
        }else{                                      //invalid freq
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_antiIntfChan(&newIntfParams);
        if(status == 0){   //params valid
            //memcpy(pIntfParams,&newIntfParams,sizeof(intfParamInfos_t));
            copy_antiIntfChan(pIntfParams,&newIntfParams);
            update_intf_param_infos();
            AT_send_result(AT_RESULT_OK);
        }else{             //params invalid
            AT_Send_Error(AT_ERROR_INVALID_PARA);
        }        
        return;
    }

    //get chan number
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara > 0 && intPara <= 128){  //valid chanNum
            newIntfParams.chanNum  = (u8)intPara;
        }else{                                      //invalid chanNum
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_antiIntfChan(&newIntfParams);
        if(status == 0){   //params valid
            //memcpy(pIntfParams,&newIntfParams,sizeof(intfParamInfos_t));
            copy_antiIntfChan(pIntfParams,&newIntfParams);
            update_intf_param_infos();
            AT_send_result(AT_RESULT_OK);
        }else{             //params invalid
            AT_Send_Error(AT_ERROR_INVALID_PARA);
        }        
        return;
    }

    //get chan interval
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 4){  //valid chanInterval
            newIntfParams.chanInterval  = (u8)intPara;
        }else{                                      //invalid chanInterval
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_antiIntfChan(&newIntfParams);
        if(status == 0){   //params valid
            //memcpy(pIntfParams,&newIntfParams,sizeof(intfParamInfos_t));
            copy_antiIntfChan(pIntfParams,&newIntfParams);
            update_intf_param_infos();
            AT_send_result(AT_RESULT_OK);
        }else{             //params invalid
            AT_Send_Error(AT_ERROR_INVALID_PARA);
        }        
        return;
    }

    //get maxDataBw
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 2){  //valid maxDataBw
            newIntfParams.maxDataBw  = (u8)intPara;
        }else{                                      //invalid maxDataBw
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_antiIntfChan(&newIntfParams);
        if(status == 0){   //params valid
            //memcpy(pIntfParams,&newIntfParams,sizeof(intfParamInfos_t));
            copy_antiIntfChan(pIntfParams,&newIntfParams);
            update_intf_param_infos();
            AT_send_result(AT_RESULT_OK);
        }else{             //params invalid
            AT_Send_Error(AT_ERROR_INVALID_PARA);
        }        
        return;
    }

    //get hopBw  
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 2){  //valid hopBw
            newIntfParams.hopBw  = (u8)intPara;
        }else{                                      //invalid hopBw
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_antiIntfChan(&newIntfParams);
        if(status == 0){   //params valid
            //memcpy(pIntfParams,&newIntfParams,sizeof(intfParamInfos_t));
            copy_antiIntfChan(pIntfParams,&newIntfParams);
            update_intf_param_infos();
            AT_send_result(AT_RESULT_OK);
        }else{             //params invalid
            AT_Send_Error(AT_ERROR_INVALID_PARA);
        }        
        return;
    }

    //get chanMask
    isDefault = AT_judge_isDefault(pParams);
    pParams   = AT_get_str(pParams, strPara);
    if(!isDefault){   //not default value
        if(strlen(strPara) == 32){  //valid length of chanMask
            hexcopy(newIntfParams.chanMask,(u8*)strPara,32);
        }else{                                      //invalid length
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }
    //memcpy(pIntfParams,&newIntfParams,sizeof(intfParamInfos_t));
    status = judge_valid_antiIntfChan(&newIntfParams);
    if (status == 0) {
        copy_antiIntfChan(pIntfParams, &newIntfParams);
        update_intf_param_infos();
        AT_send_result(AT_RESULT_OK);
    }
    else {
        AT_Send_Error(AT_ERROR_INVALID_PARA);
    }

    return;
}

//subfunction of AT_Handle_antiIntfChan,called when action not equal to AT_COMMAND_EXECUTE
void AT_Handle_antiIntfChan_other(tAT_Command_Action action)
{
    switch(action){
        case AT_COMMAND_READ:
            AT_Send_Error(AT_ERROR_NOCHECK_PARA);
        break;
        case AT_COMMAND_TEST:
            AT_Send_Error(AT_ERROR_NOSUPPORT_TEST);
        break;
        default:
            AT_send_result(AT_RESULT_ERROR);
        break;
    }
}

static void copy_intfDecPeriod(intfParamInfos_t *pDestIntfParams,intfParamInfos_t *pSrcIntfParams)
{
    pDestIntfParams->idxOfIntfAdj = pSrcIntfParams->idxOfIntfAdj;
    pDestIntfParams->numOfDectPerSupFrm = pSrcIntfParams->numOfDectPerSupFrm;
    pDestIntfParams->intfAdjParaFlag = 1;
}

//subfunction of AT_Handle_intfDecPeriod,used when action equal to AT_COMMAND_EXECUTE
void AT_Handle_intfDecPeriod_excute(char *pCmdStr, u32 *pNextState)
{
    
    char *pParams = pCmdStr;
    u32 intPara;
    u8  isDefault;
    //msg_header_struct_t msg = {0};
    //int  status = TX_SUCCESS;

    intfParamInfos_t newIntfParams;
    intfParamInfos_t *pIntfParams = get_intf_param_infos();

    //default value
    newIntfParams.idxOfIntfAdj = pIntfParams->idxOfIntfAdj; // 
    newIntfParams.numOfDectPerSupFrm      = pIntfParams->numOfDectPerSupFrm; //
    newIntfParams.intfAdjParaFlag = 1;       //


    pParams = AT_find_token(pCmdStr, "=");

    //get idxOfIntfAdj
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 31){  //valid idxOfIntfAdj
            newIntfParams.idxOfIntfAdj  = (u32)intPara;
        }else{                                      //invalid idxOfIntfAdj
            //error ,return
            newIntfParams.intfAdjParaFlag = 0;
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        copy_intfDecPeriod(pIntfParams,&newIntfParams);
        update_intf_param_infos();
        AT_send_result(AT_RESULT_OK);      
        return;
    }

    //get numOfDectPerSupFrm
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 5){  //valid numOfDectPerSupFrm
            newIntfParams.numOfDectPerSupFrm  = (u32)intPara;
        }else{                                      //invalid numOfDectPerSupFrm
            //error ,return
            newIntfParams.intfAdjParaFlag = 0;
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }
   
    copy_intfDecPeriod(pIntfParams,&newIntfParams);
    update_intf_param_infos();
    AT_send_result(AT_RESULT_OK);      
    return;
      
}

//subfunction of AT_Handle_intfDecPeriod,called when action not equal to AT_COMMAND_EXECUTE
void AT_Handle_intfDecPeriod_other(tAT_Command_Action action)
{
    switch(action){
        case AT_COMMAND_READ:
            AT_Send_Error(AT_ERROR_NOCHECK_PARA);
        break;
        case AT_COMMAND_TEST:
            AT_Send_Error(AT_ERROR_NOSUPPORT_TEST);
        break;
        default:
            AT_send_result(AT_RESULT_ERROR);
        break;
    }
}


static u8 judge_valid_intfDecNetwork(u8 nodeId,u8 nwSize,u8 nwType,u8 upDownResRatio)
{
    u8 status = 0;
    if(nodeId > nwSize || (nwType == 1 && nwSize != 2) || (nwType == 2 && upDownResRatio > 4)){
        status = 1;
    }
    return status;
}

//subfunction of AT_Handle_intfDecNetwork,used when action equal to AT_COMMAND_EXECUTE
void AT_Handle_intfDecNetwork_excute(char *pCmdStr, u32 *pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    int  status = TX_SUCCESS;
    u8 isDefault;
    u8 nodeId;
    u8 networkType;
    u8 networkSize;
    u8 upDownResRatio;

    //default value
    localNodeInfos_t* pLocalNodeInfos = get_local_node_infos();
    nodeId = pLocalNodeInfos->nodeId;
    //networkType = pLocalNodeInfos->netType;
    networkType = default_nw_type;
    networkSize = max_node_cnt;
    upDownResRatio = 0;
    switch(networkType){
        case 1:                  //D2D
            upDownResRatio = default_d2d_sf_config;
            break;
        case 2:                  //star
            upDownResRatio = default_star_sf_config;
            break;
        break;
        default:
            upDownResRatio = default_d2d_sf_config;
            break;
        break;
    }


    pParams = AT_find_token(pCmdStr, "=");

    //get nodeId
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 1 && intPara <= 32){  //valid nodeId
            nodeId  = (u8)intPara;
        }else{                                      //invalid nodeId
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_intfDecNetwork(nodeId,networkSize,networkType,upDownResRatio);
        if(status == 0){
            pLocalNodeInfos->nodeId = nodeId;
            //pLocalNodeInfos->netType = networkType;
            default_nw_type = networkType;
            max_node_cnt = networkSize;
            g_nw_sched_reinit_req = 1;
            switch(networkType){
                case 1:                  //D2D
                    default_d2d_sf_config  = upDownResRatio;
                    break;
                case 2:                  //star
                    default_star_sf_config = upDownResRatio;
                    break;
                break;
                default:
                    default_d2d_sf_config  = upDownResRatio;
                    break;
                break;
            }
            AT_send_result(AT_RESULT_OK);      
            return;
        }else{
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }

    }

    //get networkSize
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara == 2 || intPara == 4 || intPara == 8){  //valid networkSize
            networkSize  = (u8)intPara;
        }else{                                      //invalid networkSize
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_intfDecNetwork(nodeId,networkSize,networkType,upDownResRatio);
        if(status == 0){
            pLocalNodeInfos->nodeId = nodeId;
            //pLocalNodeInfos->netType = networkType;
            default_nw_type = networkType;
            max_node_cnt = networkSize;
            g_nw_sched_reinit_req = 1;
            switch(networkType){
                case 1:                  //D2D
                    default_d2d_sf_config  = upDownResRatio;
                    break;
                case 2:                  //star
                    default_star_sf_config = upDownResRatio;
                    break;
                break;
                default:
                    default_d2d_sf_config  = upDownResRatio;
                    break;
                break;
            }
            AT_send_result(AT_RESULT_OK);      
            return;
        }else{
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    //get networkType
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara == 1 || intPara == 2){  //valid networkType
            networkType = (u8)intPara;
        }else{                                      //invalid networkType
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        status = judge_valid_intfDecNetwork(nodeId,networkSize,networkType,upDownResRatio);
        if(status == 0){
            pLocalNodeInfos->nodeId = nodeId;
            //pLocalNodeInfos->netType = networkType;
            default_nw_type = networkType;
            max_node_cnt = networkSize;
            g_nw_sched_reinit_req = 1;
            switch(networkType){
                case 1:                  //D2D
                    default_d2d_sf_config  = upDownResRatio;
                    break;
                case 2:                  //star
                    default_star_sf_config = upDownResRatio;
                    break;
                break;
                default:
                    default_d2d_sf_config  = upDownResRatio;
                    break;
                break;
            }
            AT_send_result(AT_RESULT_OK);      
            return;
        }else{
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    //get upDownResRatio
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if((intPara >= 0) && (intPara <= 11) && (default_nw_type == NW_D2D)){  //valid upDownResRatio
            upDownResRatio  = (u8)intPara;
        }else if((intPara >= 0) && (intPara <= 10) && (default_nw_type == NW_MESH_D2D)){
            upDownResRatio  = (u8)intPara;
        }else{                                      //invalid upDownResRatio
            //error ,return
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    status = judge_valid_intfDecNetwork(nodeId,networkSize,networkType,upDownResRatio);
    if(status == 0){
        pLocalNodeInfos->nodeId = nodeId;
        //pLocalNodeInfos->netType = networkType;
        default_nw_type = networkType;
        max_node_cnt = networkSize;
        g_nw_sched_reinit_req = 1;
        switch(networkType){
            case 1:                  //D2D
                default_d2d_sf_config  = upDownResRatio;
                break;
            case 2:                  //star
                default_star_sf_config = upDownResRatio;
                break;
            break;
            default:
                default_d2d_sf_config  = upDownResRatio;
                break;
            break;
        }
        AT_send_result(AT_RESULT_OK);      
        return;
    }else{
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }
       
}

//subfunction of AT_Handle_intfDecPeriod,called when action not equal to AT_COMMAND_EXECUTE
void AT_Handle_intfDecNetwork_other(tAT_Command_Action action)
{
    switch(action){
        case AT_COMMAND_READ:
            AT_Send_Error(AT_ERROR_NOCHECK_PARA);
        break;
        case AT_COMMAND_TEST:
            AT_Send_Error(AT_ERROR_NOSUPPORT_TEST);
        break;
        default:
            AT_send_result(AT_RESULT_ERROR);
        break;
    }
}

int AT_Handle_devConfig_excute(char *pCmdStr, u32 *pNextState)
{
    char text[128] = {'\0'};
    char cmd_str[32] = {'\0'};
    char *pParams = pCmdStr;
    u32 para1,para2;
    int ret = -1;

    pParams = AT_find_token(pCmdStr, "=");
    if (NULL == pParams) return ret;
    pParams = AT_get_str(pParams,cmd_str);
    if (NULL == pParams) return ret;

    if (0 == strcmp(cmd_str,"sn"))
    {
        pParams = AT_get_str(pParams,text);
        updateBoardConfigInfo(UPDATE_TYPE_SN,text,0,0,NULL);
    }
    else if (0 == strcmp(cmd_str,"hwVer"))
    {
        pParams = AT_get_str(pParams,text);
        updateBoardConfigInfo(UPDATE_TYPE_HWVER,text,0,0,NULL);
    }else if (0 == strcmp(cmd_str,"freqScope"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        updateBoardConfigInfo(UPDATE_TYPE_FREQ_SCOPE,NULL,para1,para2,NULL);
    }else if (0 == strcmp(cmd_str,"maxPower"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateBoardConfigInfo(UPDATE_TYPE_MAXPOWER,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"maxTput"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        updateBoardConfigInfo(UPDATE_TYPE_TPUT,NULL,para1,para2,NULL);
    }
    else if (0 == strcmp(cmd_str,"interfaceType"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateBoardConfigInfo(UPDATE_TYPE_CH_TYPE,NULL,para1,0,NULL);
    }
    else if (0 == strcmp(cmd_str,"baudRate"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > XUARTPS_MAX_RATE || para1 < XUARTPS_MIN_RATE)
		{
			printf("Invalid baudrate:%lu\r\n",para1);
			return -1;
		}
        updateBoardConfigInfo(UPDATE_TYPE_BUARD_RATE,NULL,para1,0,NULL);
    }
    else if (0 == strcmp(cmd_str,"uartType"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 != 0 && para1 != 1)
		{
			printf("Invalid socket type:%lu\r\n",para1);
			return -1;
		}
        updateBoardConfigInfo(UPDATE_TYPE_UART_TYPE,NULL,para1,0,NULL);
    }
    else if (0 == strcmp(cmd_str,"uartPort"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		if (para1 != 0 && (para1 == nv_getUart1Port() || para1 == nv_getSbusPort() || para1 == 4444 || para1 == 5555)) /*4444: AT, 5555: trace*/
		{
			printf("Invalid port:%lu\r\n",para1);
			return -1;
		}
		updateBoardConfigInfo(UPDATE_TYPE_UART0_PORT,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"uartTx"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		updateBoardConfigInfo(UPDATE_TYPE_UART0_TX,NULL,para1,0,NULL);
	}
    else if (0 == strcmp(cmd_str,"uart1BaudRate"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		 if (para1 > XUARTPS_MAX_RATE || para1 < XUARTPS_MIN_RATE)
		{
			printf("Invalid baudrate:%lu\r\n",para1);
			return -1;
		}
		updateBoardConfigInfo(UPDATE_TYPE_UART1_BUARD_RATE,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"uart1Type"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		if (para1 != 0 && para1 != 1)
		{
			printf("Invalid socket type:%lu\r\n",para1);
			return -1;
		}
		updateBoardConfigInfo(UPDATE_TYPE_UART1_TYPE,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"uart1Port"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		if (para1 != 0 && (para1 == nv_getUart0Port() || para1 == nv_getSbusPort() || para1 == 4444 || para1 == 5555)) /*4444: AT, 5555: trace*/
		{
			printf("Invalid port:%lu\r\n",para1);
			return -1;
		}
		updateBoardConfigInfo(UPDATE_TYPE_UART1_PORT,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"uart1Tx"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		updateBoardConfigInfo(UPDATE_TYPE_UART1_TX,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"sbusType"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		if (para1 != 0 && para1 != 1)
		{
			printf("Invalid socket type:%lu\r\n",para1);
			return -1;
		}
		updateBoardConfigInfo(UPDATE_TYPE_SBUS_TYPE,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"sbusPort"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		if (para1 == 0 || para1 == nv_getUart0Port() || para1 == nv_getUart1Port() || para1 == 4444 || para1 == 5555) /*4444: AT, 5555: trace*/
		{
			printf("Invalid port:%lu\r\n",para1);
			return -1;
		}
		updateBoardConfigInfo(UPDATE_TYPE_SBUS_PORT,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"sbusTx"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		updateBoardConfigInfo(UPDATE_TYPE_SBUS_TX,NULL,para1,0,NULL);
	}
	else if (0 == strcmp(cmd_str,"uartMode"))
	{
		pParams = AT_get_int(pParams,(int*)&para1);
		if (para1 != 0 && para1 != 1 && para1 != 2)
		{
			printf("Invalid uart mode:%lu\r\n",para1);
			return -1;
		}
		updateBoardConfigInfo(UPDATE_TYPE_UART0_MODE,NULL,para1,0,NULL);
	}   
    else if (0 == strcmp(cmd_str,"gpioMode"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateBoardConfigInfo(UPDATE_TYPE_GPIO_MODE,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"autoStart"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateBoardConfigInfo(UPDATE_TYPE_SON_AUTO_START,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"dspLogChannel"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > TRACE_CHANNEL_TO_UART_PS || para1 < TRACE_CHENNEL_TO_UART)
        {
            printf("dspLogChannel:%lu is error\r\n",para1);            
            return -1;
        }
        updateBoardConfigInfo(UPDATE_TYPE_DSP_LOG_CHANNEL,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"harqNumCfg"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > MAX_HARQ_PROC_NUM/4 || para1 < 0)
        {
            printf("harqNumCfg:%lu is error\r\n",para1);            
            return -1;
        }
        updateBoardConfigInfo(UPDATE_TYPE_HARQ_NUM_CFG,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"layerMsgSwitch"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > 1 || para1 < 0)
        {
            printf("layerMsgSwitch:%lu is error\r\n",para1);            
            return -1;
        }
        updateBoardConfigInfo(UPDATE_TYPE_LAYER_MSG_SWITCH,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"sdLogCtrlBitMap"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > 7 || para1 < 0)
        {
            printf("sdLogCtrlBitMap:%lu is error\r\n",para1);            
            return -1;
        }
        updateBoardConfigInfo(UPDATE_TYPE_SD_LOG_CTRL_BITMAP,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"tm"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (tmModeIsValid(para1) == 1)
        {
            updateBoardConfigInfo(UPDATE_TYPE_TM,NULL,para1,0,NULL);
        }
        else
        {
            printf("tm:%lu is error\r\n",para1);            
            return -1;
        }
    }else if (0 == strcmp(cmd_str,"lockFreq"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        updateBoardConfigInfo(UPDATE_TYPE_LOCK_FREQ,NULL,para1,para2,NULL);
    }else if (0 == strcmp(cmd_str,"networkSize"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > 32 || para1 < 2)
        {
            printf("networkSize:%lu is error\r\n",para1);            
            return -1;
        }
        updateBoardConfigInfo(UPDATE_TYPE_NETWORK_SIZE,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"fixTxPower"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        updateBoardConfigInfo(UPDATE_TYPE_FIX_TX_POWER,NULL,para1,para2,NULL);
    }else if (0 == strcmp(cmd_str,"fixMcs"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        updateBoardConfigInfo(UPDATE_TYPE_FIX_MCS,NULL,para1,para2,NULL);
    }else if (0 == strcmp(cmd_str,"chanMask"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;

        if (para1 > 4 || para1 < 1)
        {
            printf("chanMask count:%lu is error\r\n",para1);            
            return -1;
        }

        int pValue[4];
        
        for (u32 i = 0;i < para1 && i < 4; i++)
        {
            if (NULL == pParams) return ret;
            pParams = AT_get_int(pParams,(int*)&pValue[i]);
        }
        
        updateBoardConfigInfo(UPDATE_TYPE_CHANNEL_MASK,NULL,para1,0,pValue);
        
    }else if (0 == strcmp(cmd_str,"idxOfIntfAdj"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);

        updateBoardConfigInfo(UPDATE_TYPE_IDX_ADJ,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"numOfDectPerSupFrm"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);

        if (para1 < 0 || para1 > 5)
        {
            printf("numOfDectPerSupFrm:%lu is error\r\n",para1);            
            return -1;
        }

        updateBoardConfigInfo(UPDATE_TYPE_NUM_PER_SUP_FRM,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"chanNum"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);

        if (para1 < 1 || para1 > 128)
        {
            printf("chanNum:%lu is error\r\n",para1);            
            return -1;
        }

        updateBoardConfigInfo(UPDATE_TYPE_CHANNEL_NUM,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"chanInterval"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);

        if (para1 < 0 || para1 > 4)
        {
            printf("chanInterval:%lu is error\r\n",para1);            
            return -1;
        }

        updateBoardConfigInfo(UPDATE_TYPE_CHANNEL_INTERVAL,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"hopBw"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);

        #ifndef WIN32
        if (para1 > gst_nw_flash_mirror.nodeConfigInfo.bw)
        {
            printf("hopBw:%lu,bw:%d is error\r\n",para1,gst_nw_flash_mirror.nodeConfigInfo.bw);
            return -1;
        }
        #endif

        updateBoardConfigInfo(UPDATE_TYPE_HOP_BW,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"power3db"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);

        if (para1 > 1 || para1 < 0)
        {
            printf("power3db:%lu is error\r\n",para1);            
            return -1;
        }

        updateBoardConfigInfo(UPDATE_TYPE_POWER3DB,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"mcsAdaMode"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);

        if (para1 > ADA_SCHEME_MAX || para1 < ADA_SCHEME_NONE)
        {
            printf("mcsAdaMode:%lu is error\r\n",para1);            
            return -1;
        }

        updateBoardConfigInfo(UPDATE_TYPE_MCS_ADA_MODE,NULL,para1,0,NULL);
    }else if (0 == strcmp(cmd_str,"nodeId"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateNodeConfigInfo(UPDATE_TYPE_NODE_ID,para1,0);
    }
    else if (0 == strcmp(cmd_str,"ipAddr"))
    {
        char ipBuffer[128] = {0};
        AT_get_str(pParams,ipBuffer);
        para1 = ip_str_to_little_endian_u32(ipBuffer);
        printf("ipaddr = 0x%08lx\r\n",para1);
        updateNodeConfigInfo(UPDATE_TYPE_NODE_IPADDR,para1,0);
    }
    else if (0 == strcmp(cmd_str,"destIpAddr"))
    {
        char ipBuffer[128] = {0};
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > 3 || para1 < 0)
        {
            printf("para Index:%lu is error\r\n",para1);            
            return -1;
        }
        
        if (NULL == pParams) return ret;
        
        AT_get_str(pParams,ipBuffer);
        para2 = ip_str_to_little_endian_u32(ipBuffer);
        printf("ipaddr = 0x%08lx\r\n",para2);
        updateNodeConfigInfo(UPDATE_TYPE_DEST_NODE_IPADDR,para1,para2);
    }
    else if (0 == strcmp(cmd_str,"networkId"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateNodeConfigInfo(UPDATE_TYPE_NETWORK_ID,para1,0);
    }
    else if (0 == strcmp(cmd_str,"bw"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > 2 || para1 < 0)
        {
            printf("bw:%lu is error\r\n",para1);            
            return -1;
        }
        updateNodeConfigInfo(UPDATE_TYPE_BW,para1,0);
    }
    else if (0 == strcmp(cmd_str,"anteBitMap"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        updateNodeConfigInfo(UPDATE_TYPE_ANTE_BITMAP,para1,para2);
    }
    else if (0 == strcmp(cmd_str,"tddRatio"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateNodeConfigInfo(UPDATE_TYPE_TDD_RATIO,para1,0);
    }else if (0 == strcmp(cmd_str,"traceport"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (para1 > 1 || para1 < 0)
        {
            printf("traceport:%lu is error\r\n",para1);            
            return -1;
        }
        updateNodeConfigInfo(UPDATE_TYPE_TRACE_PORT,para1,0);
    }else if (0 == strcmp(cmd_str,"freq"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateNodeConfigInfo(UPDATE_TYPE_FREQ,para1,0);
    }else if (0 == strcmp(cmd_str,"gapType"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        updateNodeConfigInfo(UPDATE_TYPE_GAP_TYPE,para1,0);
    }
    else
    {
        //error type
        return -1;
    }
        
    return 0;
    
}

void AT_Handle_devConfig_query(char *buffer,u32 bufferLen)
{
    queryBoardConfigInfo(buffer,bufferLen,"\r\n");

    if (bufferLen > strlen(buffer))
    {
        queryNodeConfigInfo(buffer + strlen(buffer),bufferLen - strlen(buffer),"\r\n");
    }
}

int AT_Handle_caliConfig_excute(char *pCmdStr, u32 *pNextState)
{
    char cmd_str[32] = {'\0'};
    char *pParams = pCmdStr;
    int para1,para2,para3;
    int ret = -1;

    pParams = AT_find_token(pCmdStr, "=");
    if (NULL == pParams) return ret;
    
    pParams = AT_get_str(pParams,cmd_str);
    if (NULL == pParams) return ret;

    if (0 == strcmp(cmd_str,"afcSlop"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        ret = updateCaliConfigInfo(UPDATE_TYPE_AFC_SLOP,para1,0);
    }
    else if (0 == strcmp(cmd_str,"afcInit"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        ret = updateCaliConfigInfo(UPDATE_TYPE_AFC_INIT,para1,0);
    }
    else if (0 == strcmp(cmd_str,"afc"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);

        afc_info_t stAFC;
        stAFC.u16AfcInitCtrlWord = para1;
        stAFC.u16AfcSlop = para2;
        
        ret = updateCaliConfigInfo(UPDATE_TYPE_AFC_ALL,(int)&stAFC,0);
    }
    else if (0 == strcmp(cmd_str,"apc"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para3);

        RF_POWERADJUST_STRU stRfPower;
        stRfPower.u16Highgain = para1;
        stRfPower.u16Midgain = para2;
        stRfPower.u16Lowgain = para3;
        
        ret = updateCaliConfigInfo(UPDATE_TYPE_APC,(int)&stRfPower,0);
    }
    else if (0 == strcmp(cmd_str,"rxGain"))
    {
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para3);

        rx_gainOffset_t stRxGain = {0};
        stRxGain.high = para1;
        stRxGain.middle = para2;
        stRxGain.low = para3;
        
        ret = updateCaliConfigInfo(UPDATE_TYPE_RXGAIN,(int)&stRxGain,0);
    }
    else if (0 == strcmp(cmd_str,"IQANT0") || 0 == strcmp(cmd_str,"IQANT1"))
    {
        int para4;
        int antIdx = 0;

        antIdx = (0 == strcmp(cmd_str,"IQANT0"))?(0):(1);
        
        pParams = AT_get_int(pParams,(int*)&para1);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para2);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para3);
        if (NULL == pParams) return ret;
        pParams = AT_get_int(pParams,(int*)&para4);

        RF_IQAJUST_STRU stIQAdj = {0};
        stIQAdj.u16LeakageI = para1;
        stIQAdj.u16LeakageQ = para2;
        stIQAdj.u16ImageI = para3;
        stIQAdj.u16ImageQ = para4;
        
        ret = updateCaliConfigInfo(UPDATE_TYPE_IQ_OFFSET,(int)&stIQAdj,antIdx);
    }
    else if (0 == strcmp(cmd_str,"platform"))
    {
        para2 = 1;
        pParams = AT_get_int(pParams,(int*)&para1);
        if (pParams)
            AT_get_int(pParams,(int*)&para2);

        if (para1 < RF_PLATFORM_ZYNQ_ULTRA || para1 >= RF_PLATFORM_ZYNQ_MAX) return -1;
        
        ret = updateCaliConfigInfo(UPDATE_TYPE_PLATFORM,para1,para2);
    }
    else
    {
        //error type
        return -1;
    }
        
    return ret;

}    

void AT_Handle_caliConfig_query(char *buffer,u32 bufferLen)
{
   queryCaliConfigInfo(buffer + strlen(buffer),bufferLen - strlen(buffer),"\r\n");
}

void AT_Handle_serialBusConfig_excute(char *pCmdStr, u32 *pNextState)
{
    char *pParams = pCmdStr;
    char text[1024] = {'\0'};     
    serial_config_cmd_t stConfigCmd = {0};    
    u32 para1;
    char ipBuffer[128];
    int ret = 0;
    
    AT_CHECK_TOKEN(pParams,pCmdStr, "=");
    if (NULL == pParams) 
    {
        AT_send_text("\r\nERROR\r\n", strlen("\r\nERROR\r\n"));
        return;
    }
    
    AT_CHECK_INT(pParams, para1, stConfigCmd.serialBusType);
    AT_CHECK_INT(pParams, para1, stConfigCmd.busChannel);
    AT_CHECK_INT(pParams, para1, stConfigCmd.busMode);
    AT_CHECK_INT(pParams, para1, stConfigCmd.workMode);
    AT_CHECK_INT(pParams, para1, stConfigCmd.baudRate);
    AT_CHECK_INT(pParams, para1, stConfigCmd.networkPort);

    AT_get_str(pParams,ipBuffer);

    stConfigCmd.destIpAddr = ip_str_to_little_endian_u32(ipBuffer);
    ret = serialConfigCmd_proc(&stConfigCmd);
    if (ret)
    {
        sprintf(text, "\r\nERROR\r\n");
    }
    else
    {
        sprintf(text, "\r\nOK\r\n");
    }
    
    AT_send_text(text, strlen(text));
}


#ifdef __cplusplus
}
#endif /* __cplusplus */

