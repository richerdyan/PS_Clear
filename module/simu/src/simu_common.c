/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

/*
 * INCLUDE FILES
 ****************************************************************************************
 */

/********************************STANDARD INCLUDES**************************************/
#include <stdio.h>
#include <string.h>

/********************************PROJECT INCLUDES***************************************/
//
//
/*************************************DATA STRUCTURE**************************************/
//
//
/*************************************GLOBAL********************************************/
//
//
/**********************************PUBLIC FUNCTION DEFINITIONS**************************/


#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "psinterface.h"
#include    "l1_interface.h"

#include    "simu_common.h"
#include "sysmem.h"
#include "sysmem_second.h"
#include "node_infos_base.h"
#include "routing.h"
#include "nw_buffer.h"
#include "nw_access.h"
#ifdef WIN32
//windows used
#include    <Windows.h>
#endif
#include    <stdbool.h>
#include    "pl_log.h"
#ifndef WIN32
u32 test_step = 0;
#endif
extern bool test_switch;
#undef  THIS_MODULE
#define THIS_MODULE           MODULE_SIMU

#ifdef PC_TEST
extern u32 g_rxindbuffer[256];
extern u32 g_rxind_offeset;
extern u32 g_testsfn;//L1C.sfn start from 0.0, so the sfn in reg should be 1 ms ahead, used to control the test step 
extern u32 g_test_dsp_rx_reg2;
//to declare variable for gtest case porting.
BOOL case_result = TRUE;
//#define SIMU_PRESS_TEST

volatile u32 gulSimuRunningFlag = 0;
FILE *gpSimuTraceFile = NULL;
volatile u32 gulLogFileCtrlFlag = 0;
int glLastCaseResult = 0;

char* CONST_INIT_STR = "Const-init";
char* CONST_SEND_MSG_STR = "Send-msg";
char* CONST_RECEIVE_MSG_STR = "Receive-msg";
char* CONST_CONST_MATCH_STR = "Const-match";
char* CONST_CALL_SUB_PROC_STR = "Call-Sub-Proc";
char* CONST_CALL_FUNC_STR = "Call-func";
char* CONST_TASK_CMD_STR = "Task-cmd";

/* */
tSimuTaskInfo gastSimuTaskInfo[MAX_TASK_ID] = {0};

u32 gulSimuCmdParaCnt = 0;
tSimuCmdParaInfo gastSimuCmdPara[SIMU_CMD_MAX_SUPPORT_CNT] = { 0 };

u32 gulTaskIdInfoCnt = 0;
tTaskIdInfo gastTaskIdInfo[TASK_ID_MAX];

u32 gulMsgIdInfoCnt = 0;
tMsgIdInfo gastMsgIdInfo[MSG_INFO_MAX_COUNT];


/***************added by zenglingyun by 2024/12/20: start********************/
char msgID_STR[MODULE_MSG_INVALID][MAX_NAME_STR_SIZE];
/***************added by zenglingyun by 2024/12/20: end********************/

#ifdef SIMU_EXAMPLE_ENABLE
simu_meas_item_t gstMeasItem = {0};
valueSet_stub_t gstvalueSet_stub = {0};

#endif
//log file
#define LOG_FILE_PATH_BUFFER_LEN    (256)
char gacLogfilePathOld[LOG_FILE_PATH_BUFFER_LEN] = {0};
char gacLogfilePath[LOG_FILE_PATH_BUFFER_LEN] = {0};

//ctrl flag
int glCaseFailContinueFlag = 0;
//ctrl flag
int glCaseFininsedExitFlag = 0;



#define isdigit(c)  (('0' <= (c) && (c) <= '9'))
#define isalpha(c)  ((('a' <= (c) && (c) <= 'z')) || (('A' <= (c) && (c) <= 'Z')))
#define toupper(x) ((((x) >= 'A') && ((x) <= 'Z')) ? (x) : ((x) - 'a' + 'A'))


simu_const_info_t gstSimuConstInfo = {0};
u32 simu_sleep_time = 500;   //timers in ticks
/***************************************************************************************
* Function:     saveGlobalValInfo
*
* Parameters:   name:   parameter name as string
*               addr:   parameter address
*               size:   parameter size
*
* Returns:      update gstSimuConstInfo array by adding one more item
*
* Description:  save Global Parameter info(name , addr, size) into gstSimuConstInfo array
***************************************************************************************/
void saveGlobalValInfo(char *name,u32 addr,u32 size)
{
    if (gstSimuConstInfo.constCount >= CONST_SUPPORT_MAX_COUNT)
    {
        plLog(ERR, "%s error return\n", __func__);
        return;
    }

    strcpy(gstSimuConstInfo.constName[gstSimuConstInfo.constCount],name);
    gstSimuConstInfo.constAddr[gstSimuConstInfo.constCount] = addr;
    gstSimuConstInfo.constSize[gstSimuConstInfo.constCount] = size;
    gstSimuConstInfo.constCount++;

    
}
/***************************************************************************************
* Function:     simu_constInfo_Init
*
* Parameters:  
*               
*               
*
* Returns:      update gstSimuConstInfo array
*
* Description:  Dev need update this func if expecting test platform to update global parameter value during run time
***************************************************************************************/
void simu_constInfo_Init()
{
    gstSimuConstInfo.constCount = 0;
    
    #ifdef SIMU_EXAMPLE_ENABLE
    GLOBAL_VAR_ADDRESS(gstMeasItem);
    GLOBAL_VAR_ADDRESS(gstvalueSet_stub);
    #endif

    extern u16 graph[32][32];
    GLOBAL_VAR_ADDRESS(graph);

    //match gtest case result
    extern BOOL case_result;
    GLOBAL_VAR_ADDRESS(case_result);

    saveGlobalValInfo("RoutingTableEntry",(u32)test_router_get_addr("RoutingTableEntry"),0);
    //belowing add tx_mac buffer global value.
    void* ptr = NULL;
    ENTER_TX_MAC_BUFF(ptr);
    saveGlobalValInfo("tx_mac_buff", (u32)ptr, 0);
    LEAVE_TX_MAC_BUFF;

    //belowing get the nw_st address.
    saveGlobalValInfo("nw_st",get_nw_ra_addr(), 4);
 
}

/***************************************************************************************
* Function:     simu_constMatchProc
*
* Parameters:   constName:  Global parameter name
*               pConstValue:    pointer  of Global parameter 
*               length:     size of Global parameter 
*
* Returns:      result compare result or -1(do not find this global parameter in gstSimuConstInfo)
*
* Description:  compare the the global parameter value (registered in gstSimuConstInfo) and value of that from test script/case
***************************************************************************************/
int simu_constCompare(char *constName,void *pConstValue,u32 length)
{
    u32 index = 0;

    for (index = 0; index < gstSimuConstInfo.constCount; index++)
    {
        if (0 == strcmp(constName,gstSimuConstInfo.constName[index]))
            break;
    }

    if (index >= gstSimuConstInfo.constCount)
    {
        plLog(ERR, "%s can not find const:%s info\n", __func__,constName);
        return -1;
    }

    if (length != gstSimuConstInfo.constSize[index])
    {
        plLog(WARN, "%s const:%s length:%d!=%d is error\n", __func__,constName,length, gstSimuConstInfo.constSize[index]);
    }

    return memcmp(pConstValue,(void*)gstSimuConstInfo.constAddr[index],length);
}

/***************************************************************************************
* Function:     simu_parsCmdType
*
* Parameters:  
*               pCmd_str:
*               
*
* Returns:      Cmd Type
*
* Description:  Get the Cmd type info from pCmd_str string and return Cmd Type
***************************************************************************************/

ACTION_CMD_TYPE_E simu_parsCmdType(const char* pCmd_str)
{
    if (0 == strcmp(pCmd_str, CONST_INIT_STR))
    {
        return CMD_CONST_INIT;
    }

    if (0 == strcmp(pCmd_str, CONST_SEND_MSG_STR))
    {
        return CMD_SEND_MSG;
    }

    if (0 == strcmp(pCmd_str, CONST_RECEIVE_MSG_STR))
    {
        return CMD_RECEIVE_MSG;
    }

    if (0 == strcmp(pCmd_str, CONST_CONST_MATCH_STR))
    {
        return CMD_CONST_MATCH;
    }
    
    if (0 == strcmp(pCmd_str, CONST_CALL_SUB_PROC_STR))
    {
        return CMD_CALL_SUB_PROC;
    }

    if (0 == strcmp(pCmd_str, CONST_CALL_FUNC_STR))
    {
        return CMD_CALL_FUNC_PROC;
    }
    
    if (0 == strcmp(pCmd_str, CONST_TASK_CMD_STR))
    {
        return CMD_TASK_CMD_PROC;
    }
        

    return CMD_INVALID;
}

/***************************************************************************************
* Function:     simu_getTaskIdValue
*
* Parameters:  
*               pId_str: should content the task name
*               
*
* Returns:      0 (get the name ID from its name string mapping successfully) or -1 (if no task name is same as pId_str )
*
* Description:  Get Task ID from its name (gastTaskIdInfo)
***************************************************************************************/
int simu_getTaskIdValue(char* pId_str)
{
    int index = 0;

    for (index = 0; index < TASK_ID_MAX; index++)
    {
        if (strlen(gastTaskIdInfo[index].taskIdStr) == 0)
            return -1;

        if (0 == strcmp(gastTaskIdInfo[index].taskIdStr, pId_str))
        {
            return gastTaskIdInfo[index].value;
        }
    }

    return -1;
}

/***************************************************************************************
* Function:     simu_saveTaskIdInfo
*
* Parameters:  
*               taskIdName: TASK ID name (string)
*               taskIdValue:TASK ID number
*
* Returns:      0 (save to gastTaskIdInfo array successfully) or -1 (task ID number is more than max TASK ID)
*
* Description:  Save SON Task ID info into gastTaskIdInfo with their ID name and ID value
***************************************************************************************/
int simu_saveTaskIdInfo(char *taskIdName,u32 taskIdValue)
{
    if (gulTaskIdInfoCnt >= TASK_ID_MAX)
        return -1;

    strcpy(gastTaskIdInfo[gulTaskIdInfoCnt].taskIdStr,taskIdName);

    gastTaskIdInfo[gulTaskIdInfoCnt].value = taskIdValue;

    gulTaskIdInfoCnt++;

    return 0;
}

/***************************************************************************************
* Function:     simu_saveMsgIdInfo
*
* Parameters:  
*               msgIdName: MSG ID name (string)
*               msgIdValue:MSG ID number
*
* Returns:      0 (save to gastMsgIdInfo array successfully) or -1 (MSG ID number is more than max MSG ID)
*
* Description:  Save SON Task ID info into gastMsgIdInfo with their ID name and ID value
***************************************************************************************/
int simu_saveMsgIdInfo(char *msgIdName,u32 msgIdValue)
{
    if (gulMsgIdInfoCnt >= MSG_INFO_MAX_COUNT)
        return -1;

    strcpy(gastMsgIdInfo[gulMsgIdInfoCnt].msgIdStr,msgIdName);

    gastMsgIdInfo[gulMsgIdInfoCnt].value = msgIdValue;

    gulMsgIdInfoCnt++;

    /***************added by zenglingyun by 2024/12/20: start********************/

    strcpy(msgID_STR[msgIdValue], msgIdName);
    /***************added by zenglingyun by 2024/12/20: start********************/

    return 0;
    
}

/***************************************************************************************
* Function:     simu_saveMsgIdInfo
*
* Parameters:  
*               pMsg_str:   should content the MSG name
*               
*
* Returns:      0 (get the name ID from its name string mapping successfully) or -1 (if no MSG name is same as pMsg_str )
*
* Description:  Get MSG ID from its name (gastMsgIdInfo)
***************************************************************************************/
int simu_getMsgIdValue(char* pMsg_str)
{
    int index = 0;

    for (index = 0; index < MSG_INFO_MAX_COUNT; index++)
    {
        if (strlen(gastMsgIdInfo[index].msgIdStr) == 0)
            return -1;

        if (0 == strcmp(gastMsgIdInfo[index].msgIdStr, pMsg_str))
        {
            return gastMsgIdInfo[index].value;
        }
    }

    return -1;
}

/***************************************************************************************
* Function:     saveCmdInfo
*
* Parameters:  
*               pstSimuCmdParaInfo:
*               
*
* Returns:      0 (save to gastSimuCmdPara successfully ) or -1 Cmd Parameter number is bigger than SIMU_CMD_MAX_SUPPORT_CNT)
*
* Description:  To save "pstSimuCmdParaInfo" content into "gastSimuCmdPara" array
***************************************************************************************/
int saveCmdInfo(tSimuCmdParaInfo* pstSimuCmdParaInfo)
{
    if (gulSimuCmdParaCnt >= SIMU_CMD_MAX_SUPPORT_CNT)
        return -1;

    memcpy(&gastSimuCmdPara[gulSimuCmdParaCnt], pstSimuCmdParaInfo, sizeof(tSimuCmdParaInfo));

    gulSimuCmdParaCnt++;

    return 0;
}

/***************************************************************************************
* Function:     hexToNum
*
* Parameters:  
*               ch:
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int hexToNum(char ch)
{
    ch = toupper(ch);

    if (isdigit(ch))
    {
        ch -= '0';
    }
    else if (isalpha(ch))
    {
        ch -= 'A';
        ch += 0x0A;
    }
    else
    {
        //printf("%02x is not a hex digit",ch);
    }

    return ch;
}

/***************************************************************************************
* Function:     convertHexStrToNum
*
* Parameters:   pHex_str:       hex number string with ASIIC format
*               hexStrLen:      length of pHex_str
*               pDataMemory:    the buffer to save the number stream aftgr converted
*


* Returns:      
*
* Description:  Convert hexadecimal strings with ASIIC format into number stream
***************************************************************************************/
void convertHexStrToNum(char* pHex_str, u32 hexStrLen, u8* pDataMemory)
{
    char* pstr = pHex_str;

    for (pstr = pHex_str; pstr < pHex_str + hexStrLen; pstr += 2)
    {
        *pDataMemory = ((hexToNum(*pstr) & 0xF) << 4);
        *pDataMemory |= (hexToNum(*(pstr + 1)) & 0xF);
        pDataMemory++;
    }
}

/***************************************************************************************
* Function:     convertHexStrToNum_linkMemory
*
* Parameters:   pHex_str:       hex number string with ASIIC format
*               hexStrLen:      length of pHex_str
*               pSduDataUnit:   the linkbuffer to save the number stream aftgr converted              
*               
*
* Returns:      
*
* Description:  Convert hexadecimal strings with ASIIC format into number stream and save into linkmemory
***************************************************************************************/
void convertHexStrToNum_linkMemory(char* pHex_str, u32 hexStrLen, tData_Unit *pSduDataUnit)
{
    char* pstr = pHex_str;
    u8 value = 0;
    tData_Unit *pDataUnit = pSduDataUnit;
    u32 len = 0;
    
    
    for (pstr = pHex_str; pstr < pHex_str + hexStrLen; pstr += 2)
    {
        value = ((hexToNum(*pstr) & 0xF) << 4);
        value |= (hexToNum(*(pstr + 1)) & 0xF);

        if (len >= pDataUnit->length)
        {
            pDataUnit = pDataUnit->pNext;
            len = 0;
        }

        if (NULL == pDataUnit)
        {
            plLog(ERR, "%s datauint is null\n", __func__);
            return;
        }
        pDataUnit->pDataSeg[len] = value;
        len++;
    }
}


/***************************************************************************************
* Function:     deleteChar
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  remove ch1/ch2/ch3 from string str
***************************************************************************************/
void deleteChar(char* str, char ch1, char ch2, char ch3) {
    char* src, * dst;

    for (src = dst = str; *src != '\0'; src++)
    {
        //if (*src != ch1 &&(ch2 != NULL && *src != ch2))
        if (*src != ch1 && *src != ch2 && *src != ch3)
        {
            *dst++ = *src;
        }
    }
    *dst = '\0';
}

/***************************************************************************************
* Function:     pras_CmdStr
*
* Parameters:   pcDataPars
*               
* Returns:      cmdType
*
* Description:  Get the Cmd type from pcDataPars string and return cmdType
***************************************************************************************/
int pras_CmdStr(char* pcDataPars)
{
    int cmdType = CMD_INVALID;
    char* pcDataCurr = NULL;

    //delete comment information 
    pcDataCurr = strstr(pcDataPars, "//");
    if (pcDataCurr)
        *pcDataCurr = '\0';

    //delete char
    deleteChar(pcDataPars, ' ', '\n', '\t');

    cmdType = simu_parsCmdType(pcDataPars);

    return cmdType;
}

/***************************************************************************************
* Function:     pars_cmdPara
*
* Parameters:   cmdType:    Cmd type info
*               pcPara_str: String with CmdPara info
*               pstSimuCmdParaInfo: the parse result of CmdPara info will be saved in this parameter
*
* Returns:      0
*
* Description:  based on Cmd Type info "cmdType", parse CmdPara info "pcPara_str" and save them in "pstSimuCmdParaInfo"
***************************************************************************************/
int pars_cmdPara(u8 cmdType, char* pcPara_str, tSimuCmdParaInfo* pstSimuCmdParaInfo)
{
    char* pcDataPars = NULL;
    char* pCurrPart = pcPara_str;
    char* pcEnd = NULL;

    //delete comment information 
    pcDataPars = strstr(pCurrPart, "//");
    if (pcDataPars)
        *pcDataPars = '\0';

    if (CMD_CALL_FUNC_PROC == cmdType)
    {
        deleteChar(pCurrPart, ' ', '\t', '\n');

        //saveContInitCmdPara(pCurrPart,cmdType);
        strcpy(pstSimuCmdParaInfo->cmdPara.stSimuCallFunc.funcName, pCurrPart);
    }
    else if (CMD_CONST_INIT == cmdType)
    {
        deleteChar(pCurrPart, ' ', '\t', '\n');

        //saveContInitCmdPara(pCurrPart,cmdType);
        strcpy(pstSimuCmdParaInfo->cmdPara.stSimuContInit.constName, pCurrPart);
    }
    else if (CMD_SEND_MSG == cmdType)
    {
        tSimuSendMsg* pstSimuSendMsg = &pstSimuCmdParaInfo->cmdPara.stSimuSendMsg;

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');

        pstSimuSendMsg->srcId = simu_getTaskIdValue(pCurrPart);
        pCurrPart = pcDataPars + strlen(",");

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');

        pstSimuSendMsg->destId = simu_getTaskIdValue(pCurrPart);
        

        pCurrPart = pcDataPars + strlen(",");

        /*pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0
        */
        deleteChar(pCurrPart, ' ', '\t', '\n');

        pstSimuSendMsg->msgId = simu_getMsgIdValue(pCurrPart);
        /*
        pCurrPart = pcDataPars + strlen(",");
        
        pstSimuCmdParaInfo->length = (u16)strtol(pCurrPart, &pcEnd, 0);
        */
    }
    else if (CMD_RECEIVE_MSG == cmdType)
    {
        tSimuReveiveMsg* pstSimuReveiveMsg = &pstSimuCmdParaInfo->cmdPara.stSimuReveiveMsg;

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuReveiveMsg->msgId = simu_getMsgIdValue(pCurrPart);
        pCurrPart = pcDataPars + strlen(",");

        /*pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuReveiveMsg->length = strtol(pCurrPart, &pcEnd, 0);
        pCurrPart = pcDataPars + strlen(",");
        */

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuReveiveMsg->msgCnt = (u8)strtol(pCurrPart, &pcEnd, 0);
        pCurrPart = pcDataPars + strlen(",");

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuReveiveMsg->seqNum = (u8)strtol(pCurrPart, &pcEnd, 0);
        pCurrPart = pcDataPars + strlen(",");

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuReveiveMsg->failContinue = (u8)strtol(pCurrPart, &pcEnd, 0);
        pCurrPart = pcDataPars + strlen(",");

        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuReveiveMsg->waitTime = strtol(pCurrPart, &pcEnd, 0);

    }
    else if (CMD_CONST_MATCH == cmdType)
    {
        
        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        strcpy(pstSimuCmdParaInfo->cmdPara.stSimuConstMatch.constName, pCurrPart);
        pCurrPart = pcDataPars + strlen(",");
        
        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuCmdParaInfo->cmdPara.stSimuConstMatch.failContinue = (u8)strtol(pCurrPart, &pcEnd, 0);
        pCurrPart = pcDataPars + strlen(",");

        deleteChar(pCurrPart, ' ', '\t', '\n');
        pstSimuCmdParaInfo->cmdPara.stSimuConstMatch.waitTime = strtol(pCurrPart, &pcEnd, 0);
    }

    return 0;
}

/***************************************************************************************
* Function:     saveValueToStr
*
* Parameters:   pSaveData:  pointer where to save value
*               ValueType:  u32 or less than 32, which comes from test case
*               bitSize:    32 bit or less than 32, which comes from test case
*               value:      the data part which would be saved to pSaveData
*               bitOffSize: bit level offsize from test case
* Returns:      
*
* Description:  
***************************************************************************************/
u8* saveValueToStr(u8* pSaveData, char* ValueType, u32 bitSize, u32 value,u32 bitOffSize)
{
    u8 byteBitOffset = 0;
    static u32 moveBitSize = 0;
    u32 bitValue = value,clearMask,andMask;

    if (bitOffSize)
    {
        byteBitOffset = bitOffSize & 0x7;       
    }
    else
    {
        //old format
        byteBitOffset = moveBitSize;
    }
    
    if (bitSize == 32)
    {
        andMask = ~0;
    }
    else
    {
        andMask = ((1 << bitSize) - 1);
    }       

    bitValue = bitValue & andMask;
    clearMask = ~(andMask << byteBitOffset);

    if (bitSize + byteBitOffset <= 8)
    {
        //Process according to U8 type
        *((u8*)pSaveData) &= clearMask;

        *((u8*)pSaveData) |= (bitValue << byteBitOffset);

        moveBitSize += bitSize;
        
        if (byteBitOffset + bitSize == 8)
        {
            pSaveData += 1;
            moveBitSize = 0;
        }
    }
    else if (bitSize + byteBitOffset <= 16)
    {
        //Process according to U16 type
        *((u16*)pSaveData) &= clearMask;

        *((u16*)pSaveData) |= (bitValue << byteBitOffset);

        moveBitSize += bitSize;
        
        if (byteBitOffset + bitSize == 16)
        {
            pSaveData += 2;
            moveBitSize = 0;
        }
        else
        {
            pSaveData += 1;
            //Adjust the length of moveBitSize
            moveBitSize -= 8;
        }
    }
    else if (bitSize + byteBitOffset <= 32)
    {
        //Process according to U32 type
    
        *((u32*)pSaveData) &= clearMask;

        *((u32*)pSaveData) |= (bitValue << byteBitOffset);

        moveBitSize += bitSize;
        
        if (byteBitOffset + bitSize == 32)
        {
            pSaveData += 4;
            moveBitSize = 0;
        }
        else if (byteBitOffset + bitSize >= 24)
        {
            pSaveData += 3;
            //Adjust the length of moveBitSize
            moveBitSize -= 24;
        }
        else if (byteBitOffset + bitSize >= 16)
        {
            pSaveData += 2;
            //Adjust the length of moveBitSize
            moveBitSize -= 16;
        }
    }
    else 
    {
        plLog(ERR, "%s add bit size:%d,%d is error\n ",__func__,bitSize,byteBitOffset);
        return NULL;
    }
    
    return pSaveData;

}
/***************************************************************************************
* Function:     pars_taskCmdPara
*
* Parameters:   file:       test case file under executing
*               pstSimuTaskCmd: the structure to save the instructions for this Task Cmd handler from "file"
*               cmdCfgCnt:  instruction number for this Task Cmd handler
*               pOutBuffer: a buffer to save the next Cmd instruction which means the end of Task Cmd handler
* Returns:      
*
* Description:  To handle "Task-cmd" instruction from test case
*               Detail: Based on the number info from "cmdCfgCnt", capture this number of configuration of TaskCmd and save to "pstSimuTaskCmd". 
*                       Until reaching next Cmd instruction, saving this new Cmd instruction to "pOutBuffer" with which Master function will continue parsing case file
***************************************************************************************/
int pars_taskCmdPara(FILE* file,tSimuTaskCmd *pstSimuTaskCmd,u32 cmdCfgCnt,char *pOutBuffer)
{
    char* pcDataPars = NULL;
    char* pCurrPart = NULL;
    u32 u32Flag = 0;
    u32 hexFlag = 0;
    char* pcEnd = NULL;
    char buffer[256] = { 0 };
    u8 taskId,taskCmd;

    while (pCurrPart = fgets(buffer, 256, file))
    {

        if (strstr(buffer, "Cmd:"))
        {
            plLog(WARN, "%s pars task cmd end\n ",__func__);
            strcpy(pOutBuffer,buffer);
            break;
        }
        //delete comment information 
        pcDataPars = strstr(pCurrPart, "//");
        if (pcDataPars)
            *pcDataPars = '\0';

        pcDataPars = strstr(pCurrPart, "taskPara:");
        if (!pcDataPars)
        {
            continue;
        }

        pCurrPart = pcDataPars + strlen("taskPara:");

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');

        taskId = simu_getTaskIdValue(pCurrPart);


        pCurrPart = pcDataPars + strlen(",");

        taskCmd = (u8)strtol(pCurrPart, &pcEnd, 0);

        if (pstSimuTaskCmd->cmdCnt >= SIMU_TASK_CMD_MAX_SUPPORT)
        {
            plLog(ERR, "task cmd para count error, taskId:%d,taskCmd:%d",taskId,taskCmd);
            return -1;
        }
        
        pstSimuTaskCmd->taskId[pstSimuTaskCmd->cmdCnt] = taskId;
        pstSimuTaskCmd->taskCmd[pstSimuTaskCmd->cmdCnt] = taskCmd;
        pstSimuTaskCmd->cmdCnt++;

        if (pstSimuTaskCmd->cmdCnt >= cmdCfgCnt)
        {
            break;
        }

    }

    return 0;
}
/***************************************************************************************
* Function:     getMoveSizeByOffset
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int getMoveSizeByOffset(char *valueType,u32 bitOffSize,u32 currMoveByteSize)
{
    u32 byteOffSize = bitOffSize>>3;

    if (bitOffSize & 0x7) 
    {       
        return 0;
    }

    if (byteOffSize < currMoveByteSize)
    {
        plLog(ERR, "%s offsize is error,%d,%d  \n",__func__,byteOffSize,currMoveByteSize);
        return 0;
    }

    return byteOffSize - currMoveByteSize;

}
/***************************************************************************************
* Function:     pars_CmdBody
*
* Parameters:   file:       test case file
*               pBuffer:    Body content will be saved into this buffer
*               buffSize:   Size of pBuffer
*               pOutBuffer: will save the next "Cmd" instruction for next sub process if abnormal happens
*               pMemoryType:will save memory type for each link or line memory data from this Body content into this array
*               pMemoryNew: and also related memory address will be saved into this array. Target is to release these memory later               
*               pstSimuCmdParaInfo: pointer to stSimuCmdParaInfo
* Returns:      0 (success) or -1 (within "buffSize" if getting another "Cmd" )
*
* Description:  Parse Body content
*               
*               Per different "type:" ("hexStream"/"line_memory"/"link_memory"/"u32" or others), 
*               Convert the data after "Value:" into data stream.
*               Save stream into pBuffer per "offSize:" with "bitSize:"/8 bytes 
***************************************************************************************/
int pars_CmdBody(FILE* file, u8* pBuffer, u32 buffSize,char *pOutBuffer,u8 *pMemoryType,u32*pMemoryNew,tSimuCmdParaInfo* pstSimuCmdParaInfo )
{
    char* pcDataPars = NULL;
    char* pCurrPart = NULL;
    unsigned long value, bitSize,bitOffSize;
    u32 u32Flag = 0;
    u32 hexFlag = 0;
    char* pcEnd = NULL;
    char buffer[1024] = { 0 };
    u8* pSaveData = pBuffer;
    char valueType_str[32] = { 0 };
    u32 lineMemoryFlag = 0;
    u32 linkMemoryFlag = 0;
    int moveSize = 0;
    u8 memoryCnt = 0;

    while (pCurrPart = fgets(buffer, 1024, file))
    {
        bitOffSize = 0;
        
        if (strstr(buffer, "Cmd:"))
        {
            plLog(ERR, "pars body content is error,savelen:%d,buffSize:%d\n", pSaveData - pBuffer,buffSize);
            strcpy(pOutBuffer,buffer);
            return -1;
        }
        //delete comment information 
        pcDataPars = strstr(pCurrPart, "//");
        if (pcDataPars)
            *pcDataPars = '\0';

        pcDataPars = strstr(pCurrPart, "type:");
        if (!pcDataPars)
        {
            continue;
        }

        pCurrPart = pcDataPars + strlen("type:");

        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');

        strcpy(valueType_str, pCurrPart);

        u32Flag = (0 == strcmp(pCurrPart, "u32")) ? (1) : (0);

        hexFlag = (NULL != strstr(pCurrPart, "hexStream")) ? (1) : (0);

        lineMemoryFlag = (NULL != strstr(pCurrPart, "line_memory")) ? (1) : (0);
        if (0 == lineMemoryFlag)
        {
            linkMemoryFlag = (NULL != strstr(pCurrPart, "link_memory")) ? (1) : (0);
        }
         
        pCurrPart = pcDataPars + strlen(",");

        pcDataPars = strstr(pCurrPart, "bitSize:");
        if (!pcDataPars)
        {
            continue;
        }

        pCurrPart = pcDataPars + strlen("bitSize:");
        bitSize = strtol(pCurrPart, &pcEnd, 0);


        pcDataPars = strstr(pCurrPart, "offSize:");
        if (pcDataPars)
        {
            pCurrPart = pcDataPars + strlen("offSize:");
            bitOffSize = strtol(pCurrPart, &pcEnd, 0);

            moveSize = getMoveSizeByOffset(valueType_str,bitOffSize,pSaveData - pBuffer);

            pSaveData += moveSize;
        }
        /***************added by zenglingyun by 2024/10/24: start********************/
        if (lineMemoryFlag || linkMemoryFlag)
        {
            pstSimuCmdParaInfo->memoryOffsize[memoryCnt] =  bitOffSize;
            pstSimuCmdParaInfo->memorySize[memoryCnt] = bitSize;
        }
        else
        {
            if(0 == pstSimuCmdParaInfo->parametercount)
            {
                pstSimuCmdParaInfo->parametercount = 1;
                pstSimuCmdParaInfo->aBitSize[pstSimuCmdParaInfo->parametercount - 1] = bitSize;
                pstSimuCmdParaInfo->aOffsize[pstSimuCmdParaInfo->parametercount - 1] = bitOffSize;
                
            }else if(pstSimuCmdParaInfo->parametercount <= MAX_PARA_CNT)
            {
                if(bitOffSize == pstSimuCmdParaInfo->aBitSize[pstSimuCmdParaInfo->parametercount -1] + pstSimuCmdParaInfo->aOffsize[pstSimuCmdParaInfo->parametercount - 1])
                {
                    pstSimuCmdParaInfo->aBitSize[pstSimuCmdParaInfo->parametercount -1 ] += bitSize;
                }else
                {
                    pstSimuCmdParaInfo->parametercount++;
                    pstSimuCmdParaInfo->aBitSize[pstSimuCmdParaInfo->parametercount - 1] = bitSize;
                    pstSimuCmdParaInfo->aOffsize[pstSimuCmdParaInfo->parametercount - 1] = bitOffSize;
                }
            }else
            {
                plLog(ERR,"%s pstSimuCmdParaInfo->parametercount reach max \n", __func__);
                return -1;
            }
        }
        /***************added by zenglingyun by 2024/10/24: end********************/


        pcDataPars = strstr(pCurrPart, "value:");
        if (!pcDataPars)
        {
            continue;
        }

        pCurrPart = pcDataPars + strlen("value:");

        if (lineMemoryFlag || linkMemoryFlag)
        {
            void *pMemory = NULL;
            
            if (lineMemoryFlag)
            {
                //pMemory = malloc(bitSize/8);
                osalBlockGetApi((void**)&pMemory,SDU_BLOCK, MAX_SDU_SIZE, 0, __func__,__LINE__); //add by dengyiyun ,give a block memory up to 1024 at most.

                if (NULL == pMemory)
                {
                    plLog(ERR,"%s malloc line memory error \n", __func__);
                    return -1;
                }
                pMemoryType[memoryCnt] = TYPE_LINE_MEMORY;
                *((u32 *)pSaveData) = (u32)pMemory;
            }
            else
            {
                pMemory = SYS_LOCAL_MEM_ALLOC_UL_BLK_LOCK(bitSize/8);
                if (NULL == pMemory)
                {
                    plLog(ERR,"%s malloc link memory error \n", __func__);
                    return -1;
                }
                *pMemoryType = TYPE_LINK_MEMORY;
                *((u32 *)pSaveData) = (u32)pMemory;
            }

            pMemoryNew[memoryCnt] = (u32)pMemory;
            memoryCnt++;
            if (memoryCnt >= MAX_MALLOC_MEM_CNT)
            {
                plLog(ERR,"%s memoryCnt is error \n", __func__);
                return -1;
            }

            pSaveData += 4;
            
            deleteChar(pCurrPart, ' ', '\t', '\n');

            if (NULL != strstr(pCurrPart, "padding"))
            {
                plLog(INF,"%s data sud use padding data \n", __func__);
            }
            else
            {
                if (strlen(pCurrPart)/2 != (bitSize/8))
                {
                    plLog(ERR,"%s data sdu hex data len is error %d,%d \n", __func__,strlen(pCurrPart) , (bitSize/8));
                    return -1;
                }
                
                if (lineMemoryFlag) //Convert ASIIC into Binary stream from pCurrPart to pMemory
                {
                    convertHexStrToNum(pCurrPart, strlen(pCurrPart), pMemory);
                }
                else
                {
                    convertHexStrToNum_linkMemory(pCurrPart, strlen(pCurrPart), pMemory);
                }

            }

             //
            
            
        }
        else if (hexFlag)
        {
            deleteChar(pCurrPart, ' ', '\t', '\n');

            if (strlen(pCurrPart)/2 != (bitSize/8))
            {
                plLog(WARN,"%s hex data len is error %d,%d,use default value \n", __func__,strlen(pCurrPart) , (bitSize/8));
                //return -1;
            }
            else    //Convert ASIIC into Binary stream from pCurrPart to pSaveData
            {
                convertHexStrToNum(pCurrPart, strlen(pCurrPart), pSaveData);
            }
            
            pSaveData += (bitSize/8);
            
        }
        else
        {
            if (u32Flag)
                value = strtoul(pCurrPart, &pcEnd, 0);
            else
                value = strtol(pCurrPart, &pcEnd, 0);

            pSaveData = saveValueToStr(pSaveData, valueType_str, bitSize, value,bitOffSize);
            if (NULL == pSaveData)
            {
                plLog(ERR,"%s saveValueToStr is error \n", __func__);
                return -1;
            }
        }

        if (pSaveData >= pBuffer + buffSize)
        {
            break;
        }

        //
    }

    return 0;
}

/***************************************************************************************
* Function:     compare_CmdBody
*
* Parameters:   pstSimuCmdParaInfo: pointer to stSimuCmdParaInfo              
*               msg:    msg received from mailbox
* Returns:      0 (success) or -1 (within "buffSize" if getting another "Cmd" )
*
* Description:  Compare Body content base on bitsize/offsize
*               
***************************************************************************************/
int compare_CmdBody(tSimuCmdParaInfo* pstSimuCmdParaInfo, msg_head_struct_t msg )
{
    u32 ByteOffsizeStart;
    u32 ParameterCount = pstSimuCmdParaInfo->parametercount;
    u32 i;
    u32 result;
    u8* pdata = (u8*)pstSimuCmdParaInfo->pdata;
    char* msgContent = (char*) msg.msgBody;

    
    for (i = 0; i<ParameterCount;i++)
    {       
        if ((pstSimuCmdParaInfo->aOffsize[i]&0x07) > 0 || (pstSimuCmdParaInfo->aBitSize[i] & 0x07) >0)
        {
            //plLog(ERR,"%s receive msg msg.msgId:%d. parameter Offsize (%d) or BitSzie: (%d) of this msg in test case is not Byte unit\r\n", __func__, msg.msgId,pstSimuCmdParaInfo->aOffsize[i],pstSimuCmdParaInfo->aBitSize[i]);
            plLog(ERR,"%s receive msg msg.msgId:%s. parameter Offsize (%d) or BitSzie: (%d) of this msg in test case is not Byte unit\r\n", __func__, msgID_STR[msg.msgId],pstSimuCmdParaInfo->aOffsize[i],pstSimuCmdParaInfo->aBitSize[i]);
            
            return -1;
        }
        ByteOffsizeStart = pstSimuCmdParaInfo->aOffsize[i]>>3;
        result = memcmp(pdata + ByteOffsizeStart,msgContent + ByteOffsizeStart, pstSimuCmdParaInfo->aBitSize[i] >> 3);
        if (0 != result)
        {
            //plLog(ERR,"%s receive msg msg.msgId:%d. parameter compare fail\r\n", __func__, msg.msgId);
            plLog(ERR,"%s receive msg msg.msgId:%s. parameter compare fail\r\n", __func__, msgID_STR[msg.msgId]);
                        
            return -1;
        }
    }
    for(i =  0; i < MAX_MALLOC_MEM_CNT; i++)
    {
        if (0 !=pstSimuCmdParaInfo->pMemory[i])
        {
            ByteOffsizeStart = pstSimuCmdParaInfo->memoryOffsize[i] >> 3;
            result = memcmp((void*)(*(u32*)(pdata + ByteOffsizeStart)), (void*)(*(u32*)(msgContent + ByteOffsizeStart)), pstSimuCmdParaInfo->memorySize[i] >> 3);
            if (0 != result)
            {
                //plLog(ERR,"%s receive msg msg.msgId:%d. memory compare fail\r\n", __func__, msg.msgId);
                plLog(ERR,"%s receive msg msg.msgId:%s. memory compare fail\r\n", __func__, msgID_STR[msg.msgId]);
                return -1;
            }
        }else
        {
            break;
        }
    }
        
        
    
    return 0;
}

/***************************************************************************************
* Function:     msg_fillPre
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void msg_fillPre(u32 cmdType,u32 msgId,u8 *pMsgBody,u32 msgLen)
{
    if (CMD_SEND_MSG == cmdType)
    {
        if (APP_TX_DATA_SDU_SEND_REQ == msgId)
        {
            //fix init
        }

        if (L1C_NW_NODE_INFO_RECEIVED == msgId)
        {
            //initial NW status.
            plLog(INF, "NODE_INFO SEND \r\n");
        }

        if (RX_NW_BEACON_RX_IND == msgId)
        {
            plLog(INF, "beacon info SEND \r\n");
        }
        return;
    }

    if (CMD_RECEIVE_MSG == cmdType)
    {
        if (APP_TX_DATA_SDU_SEND_REQ == msgId)
        {
            //fix init
        }

        return;
    }
    

}
/***************************************************************************************
* Function:     const_fillPre
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void const_fillPre(u32 cmdType,char *constName,u8 *pConstBody,u32 constLen)
{
    if (CMD_CONST_INIT == cmdType)
    {
    #ifdef SIMU_EXAMPLE_ENABLE
        if (0 == strcmp(constName,"gstMeasItem"))
        {
            //copy init
            //memcpy();
            gstMeasItem.cqi = -3;

            if (constLen != sizeof(gstMeasItem))
            {
                plLog(ERR,"%s gstMeasItem length is error,%d,%d\r\n", __func__,constLen,sizeof(gstMeasItem));
            }

            memcpy(pConstBody,&gstMeasItem,constLen);
            
            return;
        }
        
    #endif

        return;
    }

    if (CMD_CONST_MATCH == cmdType)
    {

#ifdef SIMU_EXAMPLE_ENABLE

        if (0 == strcmp(constName,"gstvalueSet_stub"))
        {
            /*
            sdu_sn,type:u8_bit,bitSize: 5 ,offSize:3,value:2
            sdu_sn,type:u8_bit,bitSize: 3 ,offSize:5,value:0x11
            sdu_sn,type:u8,bitSize: 8 ,offSize:8,value:0x81
            sdu_sn,type:u16,bitSize: 16 ,offSize:16,value:0x8181
            sdu_sn,type:u16_bit,bitSize: 2,offSize:32,value:2
            sdu_sn,type:u16_bit,bitSize: 10,offSize:34,value:0x281
            sdu_sn,type:u16_bit,bitSize: 4,offSize:44,value:0x9
            sdu_sn,type:u32,bitSize: 32 ,offSize:48,value:0x81818181
            sdu_sn,type:u32_bit,bitSize: 8 ,offSize:80,value:0x81
            sdu_sn,type:u32_bit,bitSize: 2 ,offSize:88,value:0x3
            sdu_sn,type:u32_bit,bitSize: 6 ,offSize:90,value:0x21
            sdu_sn,type:u32_bit,bitSize: 12 ,offSize:96,value:0x981
            sdu_sn,type:u32_bit,bitSize: 4 ,offSize:108,value:0x9
            */
            gstvalueSet_stub.u8_bit_5 = 2;
            gstvalueSet_stub.u8_bit_3 = 0x11;
            gstvalueSet_stub.u8_8 = 0x81;
            gstvalueSet_stub.u16_16 = 0x8181;
            gstvalueSet_stub.u16_bit_2 = 2;
            gstvalueSet_stub.u16_bit_10 = 0x281;
            gstvalueSet_stub.u16_bit_4 = 9;
            gstvalueSet_stub.u32_32 = 0x81818181;
            gstvalueSet_stub.u32_bit_8 = 0x81;
            gstvalueSet_stub.u32_bit_2 = 3;
            gstvalueSet_stub.u32_bit_6 = 0x21;
            gstvalueSet_stub.u32_bit_12 = 0x981;
            gstvalueSet_stub.u32_bit_4 = 9;
        return;
    }
#endif
        return;
}
}
/***************************************************************************************
* Function:     simu_parsCaseCfgFile
*
* Parameters:   pCasePath: test case file address            
*
* Returns:      0 (success) or -1 (fail to open test case file)
*
* Description:  Parse test case file and save info into gastSimuCmdPara
***************************************************************************************/
int simu_parsCaseCfgFile(char* pCasePath)
{
    FILE* file = NULL;
    int result = 0;
    char buffer[512] = { 0 };
    char* pcDataPars = NULL;
    char* pcDataCurr = NULL;
    char* pcCmdEnd = NULL;
    char *pcDataComment = NULL;
    char strBuff[64] = { 0 };
    u8* bodyMemory = NULL;
    static tSimuCmdParaInfo stSimuCmdParaInfo = { 0 };

    file = fopen(pCasePath, "r");
    if (!file)
    {
        //open file fail
        return -1;
    }

    while (1)
    {
        if (strlen(buffer) <= 0)
        {//read test case file
         //tell if reach the end of test case with flag "<CmdEnd>"
            pcDataPars = fgets(buffer, 512, file);
            if (NULL == pcDataPars)
                break;

            pcDataComment = strstr(pcDataPars, "//");
            pcCmdEnd = strstr(pcDataPars, "<CmdEnd>");
            if (pcCmdEnd)
            {
                if (pcDataComment == NULL)
                {
                    break;
                }
                else if (pcDataComment < pcCmdEnd)
                {
                    continue;
                }
            }
        }
        else
        {
            pcDataPars = &buffer[0];
        }
        //handle "Cmd" instruction (maybe with annotators together)
        pcDataComment = strstr(pcDataPars, "//");
        pcDataPars = strstr(pcDataPars, "Cmd:");
        if (pcDataComment && pcDataPars && pcDataComment < pcDataPars)
        {
            buffer[0] = '\0';
            continue;
        }   
        
        if (pcDataPars) // "Cmd" instruction is the first instruction for sub process, only with it, Simu task will handle other instructions
        {
            //capture Cmd string and check Cmd type
            int cmdType = CMD_INVALID;
            
            memset(&stSimuCmdParaInfo,0x0,sizeof(tSimuCmdParaInfo));
            pcDataPars += strlen("Cmd:");

            cmdType = pras_CmdStr(pcDataPars);
            if (CMD_INVALID == cmdType) //if the Cmd type is not what we predefined, goto next Cmd instruction
            {
                buffer[0] = '\0';
                continue;
            }
                
            stSimuCmdParaInfo.cmdType = cmdType;

            //pars cmd paras
            pcDataPars = fgets(buffer, 512, file);
            if (!pcDataPars)
            {
                buffer[0] = '\0';
                continue;
            }

            pcDataComment = strstr(pcDataPars, "//");
            pcDataPars = strstr(pcDataPars, "CmdPara:");    //"CmdPara" is the 2nd instruction after "Cmd"

            if (pcDataComment && pcDataPars && pcDataComment < pcDataPars)
            {
                buffer[0] = '\0';
                continue;
            }   
            
            if (!pcDataPars)
            {
                buffer[0] = '\0';
                continue;
            }

            if (CMD_CALL_SUB_PROC == cmdType)//if Cmd instruction is Call-Sub-Proc, next is to get sub case name from CmdPara instruction and execute case parse
            {
                char subProcFilePath[128] = {0};
                char *pCurr_str = pcDataPars + strlen("CmdPara:");
                
                pcDataPars = strstr(pCurr_str, "//");
                if (pcDataPars)
                *pcDataPars = '\0';

                deleteChar(pCurr_str, ' ', '\t', '\n');
                //char dirpath[MAX_PATH];
                //GetCurrentDirectoryA(MAX_PATH, dirpath);
                strcpy(subProcFilePath,"../../case/");
                strcpy(&subProcFilePath[strlen(subProcFilePath)],pCurr_str);
                simu_parsCaseCfgFile(subProcFilePath);
                
                // sub proc no body
                buffer[0] = '\0';
                continue;
            }

            if (CMD_TASK_CMD_PROC == cmdType)   //save "Task-cmd" instruction and para into gastSimuCmdPara
            {
                u32 cmdCnt = 0;
                char *pcEnd = NULL;

                cmdCnt = strtol(pcDataPars + strlen("CmdPara:"), &pcEnd, 0);
                
                buffer[0] = '\0';
                
                pars_taskCmdPara(file,&stSimuCmdParaInfo.cmdPara.stSimuTaskCmd,cmdCnt,buffer);
                
                saveCmdInfo(&stSimuCmdParaInfo);
                
                continue;
            }

            pars_cmdPara(cmdType, pcDataPars + strlen("CmdPara:"), &stSimuCmdParaInfo); //save "CmdPara" info into stSimuCmdParaInfo based on cmdType

            if (CMD_CALL_FUNC_PROC == cmdType)  //save "Call-func" into gastSimuCmdPara
            {
                //no body
                saveCmdInfo(&stSimuCmdParaInfo);
                buffer[0] = '0';
                continue;
            }

            //pars cmd paras
            pcDataPars = fgets(buffer, 512, file);
            if (!pcDataPars)
            {
                buffer[0] = '\0';
                continue;
            }
            
            pcDataComment = strstr(pcDataPars, "//");
            if (pcDataComment && pcDataPars && pcDataComment < pcDataPars)
            {
                buffer[0] = '\0';
                continue;
            }
                
            if (pcDataPars = strstr(pcDataPars, "Body:"))   //"Body" is the 3rd instruction for left sub processes
            {
                char* pcEnd = NULL;
                long bodyLen;
                int result = 0;
                u8 memoryType[MAX_MALLOC_MEM_CNT] = {0};
                u32 memoryAddr[MAX_MALLOC_MEM_CNT] = {0};

                pcDataPars += strlen("Body:");
                bodyLen = strtol(pcDataPars, &pcEnd, 0);    //get "Body" length
                bodyMemory = NULL;

                //bodylen is 0
                if (0 == bodyLen)
                {   //only "Send-msg" and "Receive-msg" might have zero body length
                    if (CMD_SEND_MSG == cmdType || CMD_RECEIVE_MSG == cmdType)
                    {
                        plLog(WARN,"%s msg body len is 0,cmdType:%d \r\n", __func__,cmdType);
                        saveCmdInfo(&stSimuCmdParaInfo);
                    }
                    else
                    {
                        plLog(ERR,"%s body len is ERROR 0,cmdType:%d\r\n", __func__,cmdType);
                        return -1;
                    }

                    //just continue
                    continue;
                }

                if (CMD_SEND_MSG == cmdType)// "Send-msg" will send the msg to mailbox, so need malloc buffer from msg pool
                {
                    //malloc send msg buffer
					if(TX_SUCCESS == osalBlockGetApi((void**)&bodyMemory, MSG_BLOCK, bodyLen, 0, __func__, __LINE__))
                    {
                        stSimuCmdParaInfo.pdata = bodyMemory;
                        stSimuCmdParaInfo.length = (u16)bodyLen;
                    }
                    else
                    {
                        plLog(ERR,"%s malloc msg error cmdType:%d\r\n", __func__,cmdType);
                        buffer[0] = '\0';
                        return -1;
                    }
                }
                else //other sub process just need normal malloc
                {
                    bodyMemory = (u8*)malloc(bodyLen);
                    stSimuCmdParaInfo.pdata = bodyMemory;
                    stSimuCmdParaInfo.length = (u16)bodyLen;
                }
                
                if (bodyLen > 0 && bodyMemory)
                {
                    memset(bodyMemory,0x0, bodyLen);
                }

                if ((CMD_SEND_MSG == cmdType) || (CMD_RECEIVE_MSG == cmdType))
                {
                    u16 msgId = (CMD_SEND_MSG == cmdType)?(stSimuCmdParaInfo.cmdPara.stSimuSendMsg.msgId):(stSimuCmdParaInfo.cmdPara.stSimuReveiveMsg.msgId);
                    //call msg pre fill
                    msg_fillPre(cmdType,msgId,bodyMemory,bodyLen);
                }
                
                if ((CMD_CONST_INIT == cmdType) || (CMD_CONST_MATCH == cmdType))
                {
                    char *constName = (CMD_CONST_INIT == cmdType)?(stSimuCmdParaInfo.cmdPara.stSimuContInit.constName):(stSimuCmdParaInfo.cmdPara.stSimuConstMatch.constName);

                    //call const pre fill
                    const_fillPre(cmdType,constName,bodyMemory,bodyLen);
                }

                //set buffer null
                buffer[0] = '\0';
                /***************updated by zenglingyun by 2024/10/24: start********************/

                result = pars_CmdBody(file, bodyMemory, bodyLen,buffer,&memoryType[0],&memoryAddr[0],&stSimuCmdParaInfo);
                /***************updated by zenglingyun by 2024/10/24: end********************/
                if (-1 == result)
                {
                    plLog(ERR, "call pars_CmdBody fail \n");
                    return -1;
                }

                if (CMD_SEND_MSG == cmdType)
                {
                    for (int i = 0; i < MAX_MALLOC_MEM_CNT; i++)
                    {
                        if(memoryAddr[i] != 0)
                        {
                            stSimuCmdParaInfo.cmdPara.stSimuSendMsg.memoryType[i] = memoryType[i];
                            stSimuCmdParaInfo.cmdPara.stSimuSendMsg.pMemory[i] = memoryAddr[i];
                        }else
                        {
                            break;
                        }
                    }
                }
                /***************updated by zenglingyun by 2024/10/24: start********************/
                else if (CMD_CONST_MATCH == cmdType || CMD_RECEIVE_MSG == cmdType)
                {
                    for (int i = 0; i < MAX_MALLOC_MEM_CNT; i++)    //  we might have "line_memory" or "link_memory" type in "Body". Need save those type/addr info into stSimuSendMsg
                    {
                        if(memoryAddr[i] != 0)
                        {
                            stSimuCmdParaInfo.memoryType[i] = memoryType[i];
                            stSimuCmdParaInfo.pMemory[i] = memoryAddr[i];
                        }
                        else
                        {
                            break;
                        }
                    }
                }
                /***************updated by zenglingyun by 2024/10/24: end********************/

                saveCmdInfo(&stSimuCmdParaInfo);    //save "stSimuCmdParaInfo" content into "gastSimuCmdPara" array

            }

        }
        else
        {
            buffer[0] = '\0';
        }

        //file end check

    }

    fclose(file);
    return 0;


}

/***************************************************************************************
* Function:     simu_loadTaskIdInfo
*
* Parameters:  
*               
**              
*               
**              
*               
**              
*               
**              
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int simu_loadTaskIdInfo(char* pFilePath)
{
    FILE* file = NULL;
    int result = 0;
    char* pcDataComment = NULL;
    char* pcCommentP1 = NULL;
    char* pcCommentP2 = NULL;
    char* pcDataPars = NULL;
    char* pcDataCurr = NULL;
    char strBuff[512] = { 0 };
    long enumStartPos = 0;
    long enumEndPos = 0;
    unsigned long enumValue = 0;

    file = fopen(pFilePath, "r");
    if (!file)
    {
        //open file fail
        return -1;
    }

    while (1)
    {
        pcDataCurr = fgets(strBuff, 512, file);
        if (!pcDataCurr)
        {
            fclose(file);
            return -1;
        }

        pcDataPars = strstr(pcDataCurr, "typedef enum");
        if (pcDataPars)
        {
            enumStartPos = ftell(file);
        }
        
        pcDataPars = strstr(pcDataCurr, "}TASK_ID_T;");
        if (pcDataPars)
        {
            enumEndPos = ftell(file);
            break;
        }
    }

    fseek(file, enumStartPos, SEEK_SET);

    
    while (1)
    {
        pcDataCurr = fgets(strBuff, 512, file);
        if (!pcDataCurr)
        {
            break;
        }

        pcDataPars = strstr(pcDataCurr, ",");
        if (pcDataPars)
        {
            char *pcEnd = NULL;

            //deleteChar(pcDataCurr, ' ', '\t', '\n');
            
            pcDataComment = strstr(pcDataCurr, "//");
            if (pcDataComment && pcDataComment < pcDataPars)
            {
                continue;
            }

            pcCommentP2 = NULL;
            pcCommentP1 = strstr(pcDataCurr, "/*");
            if (pcCommentP1)
            {
                pcCommentP2 = strstr(pcDataCurr, "*/");
                
            }
            
            if (pcCommentP2 && (pcDataPars > pcCommentP1 && pcDataPars < pcCommentP2))
            {
                continue;
            }
            
            deleteChar(pcDataCurr, ' ', '\t', '\n');
            
            pcDataPars = strstr(pcDataCurr, "=");
            if (pcDataPars)
            {
                *pcDataPars = '\0'; 
                enumValue = strtoul(pcDataPars + 1, &pcEnd, 0);
            }
            else
            {
                pcDataPars = strstr(pcDataCurr, ",");
                *pcDataPars = '\0'; 
                enumValue++;
            }
            

            simu_saveTaskIdInfo(pcDataCurr,enumValue);
        }

        if (ftell(file) >= enumEndPos)
        {
            break;
        }
        
        

    }

    fclose(file);
    
    return 0;
    

}
/***************************************************************************************
* Function:     simu_loadMsgIdInfo
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int simu_loadMsgIdInfo(char* pFilePath)
{
    FILE* file = NULL;
    int result = 0;
    char* pcDataPars = NULL;
    char* pcDataComment = NULL;
    char* pcCommentP1 = NULL;
    char* pcCommentP2 = NULL;
    char* pcDataCurr = NULL;
    char strBuff[512] = { 0 };
    long enumStartPos = 0;
    long enumEndPos = 0;
    unsigned long enumValue = 0;

    file = fopen(pFilePath, "r");
    if (!file)
    {
        //open file fail
        return -1;
    }

    while (1)
    {
        pcDataCurr = fgets(strBuff, 512, file);
        if (!pcDataCurr)
        {
            fclose(file);
            return -1;
        }

        pcDataPars = strstr(pcDataCurr, "typedef enum");
        if (pcDataPars)
        {
            enumStartPos = ftell(file);
        }
        
        pcDataPars = strstr(pcDataCurr, "}module_messages;");
        if (pcDataPars)
        {
            enumEndPos = ftell(file);
            break;
        }
    }

    fseek(file, enumStartPos, SEEK_SET);

    
    while (1)
    {
        pcDataCurr = fgets(strBuff, 512, file);
        if (!pcDataCurr)
        {
            break;
        }

        pcDataPars = strstr(pcDataCurr, ",");
        if (pcDataPars)
        {
            char *pcEnd = NULL;

            //deleteChar(pcDataCurr, ' ', '\t', '\n');
            
            pcDataComment = strstr(pcDataCurr, "//");
            if (pcDataComment && pcDataComment < pcDataPars)
            {
                continue;
            }

            pcCommentP2 = NULL;
            pcCommentP1 = strstr(pcDataCurr, "/*");
            if (pcCommentP1)
            {
                pcCommentP2 = strstr(pcDataCurr, "*/");
                
            }
            
            if (pcCommentP2 && (pcDataPars > pcCommentP1 && pcDataPars < pcCommentP2))
            {
                continue;
            }
            
            deleteChar(pcDataCurr, ' ', '\t', '\n');
            
            pcDataPars = strstr(pcDataCurr, "=");
            if (pcDataPars)
            {
                *pcDataPars = '\0'; 
                enumValue = strtoul(pcDataPars + 1, &pcEnd, 0);
            }
            else
            {
                pcDataPars = strstr(pcDataCurr, ",");
                *pcDataPars = '\0'; 
                enumValue++;
            }

            simu_saveMsgIdInfo(pcDataCurr,enumValue);
        }

        if (ftell(file) >= enumEndPos)
        {
            break;
        }
        
    }
    
    fclose(file);

    return 0;
}

/***************************************************************************************
* Function:     simu_constInitProc
*
* Parameters:   pstSimuCmdParaInfo: union structure which has stSimuContInit cfg
*               
*               
*
* Returns:      0
*
* Description:  Dev need add code here to fill related new global parameter value with data from stSimuContInit
***************************************************************************************/
int simu_constInitProc(tSimuCmdParaInfo *pstSimuCmdParaInfo)
{
    tSimuConstInit *pstSimuContInit = &pstSimuCmdParaInfo->cmdPara.stSimuContInit;
    u8 *pConstData = (u8*)(pstSimuCmdParaInfo->pdata);
    u16 datalen = pstSimuCmdParaInfo->length;
    plLog(INF, "constInit:%s\n", pstSimuContInit->constName);
    if (0 == strcmp(pstSimuContInit->constName,"gstAAA"))
    {
        return 0;
    }

    if (0 == strcmp(pstSimuContInit->constName,"gstBBB"))
    {
        return 0;
    }

    if (0 == strcmp(pstSimuContInit->constName, "topo"))
    {
        extern topo_t topo;
        topo_t* temp = NULL;
        temp = (topo_t*)pConstData;
        u32 size = sizeof(topo);
        printf("topo 0x%x 0x%x 0x%x ", temp->connectMap[0], temp->connectMap[1], temp->connectMap[2]);
        memcpy((u8*)&topo, pConstData, datalen);
        plLog(INF,"topo cpy\n");
        return 0;
    }

    if (0 == strcmp(pstSimuContInit->constName, "graph"))
    {
        test_router_memcpy(pConstData, "graph");
        return 0;
    }

    //initialize  reset_mac_buff
    // copy the const data to the first item in array.
    if (0 == strcmp(pstSimuContInit->constName, "tx_mac_buff"))
    {
        extern u32 get_mac_buff(void** ptr);
        tx_mac_buff_t* addr = NULL;
        get_mac_buff(&addr);
        memcpy(addr, pConstData,sizeof(tx_mac_buff_t));
        //to release the semaphore.
        reset_mac_buff();
        return 0;
    }

    //to setup current subframe 
    if (0 == strcmp(pstSimuContInit->constName, "sframe_set"))
    {
        memcpy(&GET_ELEMENT_FROM_NODEINFO(localNodeInfos, subframe), pConstData, datalen);
        return 0;
    }

    if (0== strcmp(pstSimuContInit->constName,"rframe_set"))
    {
        memcpy(&GET_ELEMENT_FROM_NODEINFO(localNodeInfos, radioFrame), pConstData, datalen);
        return 0;
    }
    //to setup global TA adjust timing
    if (0 == strcmp(pstSimuContInit->constName,"clk_adjust_conf"))
    {
        extern u16 nextSuperFrameAdj;          //superframe value of next system clk updation time
        extern u8  nextRadioFrameAdj;          //raidoframe value of next system clk updation time
        GET_ELEMENT_FROM_NODEINFO(localNodeInfos, superFrame) = nextSuperFrameAdj;
        GET_ELEMENT_FROM_NODEINFO(localNodeInfos, radioFrame) = nextRadioFrameAdj;
        return 0;
    }
    //to configre nw_ra state, support modify network layer status dynamically
    if (0 == strcmp(pstSimuContInit->constName, "nw_st"))
    {
        memcpy((void*)get_nw_ra_addr(), pConstData, datalen);
        return 0;
    }

    //use this switch to control whether send msg to real task or simulate task.
    //test_switch =1, then simluate task works otherwise real task works.
    if (0 == strcmp(pstSimuContInit->constName, "test_switch"))
    {
        extern bool test_switch;
        memcpy(&test_switch, pConstData, datalen);
        return 0;
    }

    //use this parameter to cache the sleep time.
    if (0 == strcmp(pstSimuContInit->constName, "sleep"))
    {
        memcpy(&simu_sleep_time,pConstData,datalen);
        return 0;
    }

    //use below parameter to set test data in L1C
    if (0 == strcmp(pstSimuContInit->constName, "l1c_cnf"))
    {
        extern void test_l1c_param_set(u8 * data);
        test_l1c_param_set(pConstData);
        return 0;
    }

    if (0 == strcmp(pstSimuContInit->constName, "timer_duration"))
    {
        extern u32 node_search_w_time_dura;
        node_search_w_time_dura = *(u32*)pConstData;
        return 0;
    }

    if (0 == strcmp(pstSimuContInit->constName, "load_mac_pdu"))
    {
        extern u8 set_mac_pdu;
        set_mac_pdu = *(u32*)pConstData;
    }

    if (0 == strcmp(pstSimuContInit->constName,"timer_expand"))
    {
        extern u32 node_search_w_time_dura;
        extern u32 bea_recv_time_dura;
        extern u32 w_join_cnf_time_dura;
        extern u8 tick_expand;
        if (*(u32*)pConstData == 1)
        {
            node_search_w_time_dura = NODE_SEARCH_TMR_DURA * tick_expand;
           // bea_recv_time_dura = NODE_RECV_BEACON_TMR_DURA* tick_expand;
            w_join_cnf_time_dura = JOIN_NW_DURA * tick_expand;
        }
        else
        {
            node_search_w_time_dura = NODE_SEARCH_TMR_DURA;
            //bea_recv_time_dura = NODE_RECV_BEACON_TMR_DURA;
            w_join_cnf_time_dura = JOIN_NW_DURA;
        }
    }

    if (0 == strcmp(pstSimuContInit->constName, "father_map"))
    {
        topo_t* topo = get_topology();
        u8* father_map = topo->fatherNodeId;
        u8* data = (u8*)pConstData;
        for (u8 i = 0; i < MAX_NODE_NUM; i++)
        {
            if (data[i] != 0)
                father_map[i] = data[i];
        }
    }
    return 0;
}


//used for add more msgtype in one rxind
void l1drv_update_dsp_reg2(u32 add_to_reg2)
{
    g_test_dsp_rx_reg2 += add_to_reg2;
}

void test_add_dsp_rxind_startconfirm()
{
    u8* data = (u8*)g_rxindbuffer + g_rxind_offeset;

    api_msg_header_t msgheader = {0};
    sub_msg_header_t submsg_head ={0};
    rxind_start_confirm_t start_confirm = {0};
    
    msgheader.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
    msgheader.length = sizeof(rxind_start_confirm_t) + sizeof(sub_msg_header_t);
    
    submsg_head.sf = 1;
    submsg_head.sfn = 2;
    submsg_head.sub_msgtype = ENUM_IND_START_CONFIRM;
    
    start_confirm.node_category = 3;
    start_confirm.version_number[0] =  '3';
    start_confirm.version_number[1] =  '4';
    start_confirm.version_number[2] =  '5';
    start_confirm.version_number[3] =  '6';
    start_confirm.version_number[4] =  '7';

    l1drv_update_dsp_reg2((msgheader.length + sizeof(api_msg_header_t)) << 16);
    //pl_memset(data, 0, 128 * sizeof(u32));
    pl_memcpy(data, &msgheader, sizeof(api_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t)),  &submsg_head, sizeof(sub_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t) + sizeof(sub_msg_header_t)), &start_confirm, sizeof(rxind_start_confirm_t));
    g_rxind_offeset += msgheader.length + sizeof(api_msg_header_t);

}


void test_add_dsp_rxind_rf_config_status()
{
    u8* data = (u8*)g_rxindbuffer + g_rxind_offeset;

    api_msg_header_t msgheader = {0};
    sub_msg_header_t submsg_head ={0};
    rxind_rf_state_check_confirm_t rf_confirm = {0};
    
    msgheader.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
    msgheader.length = sizeof(rxind_rf_state_check_confirm_t) + sizeof(sub_msg_header_t);
    
    submsg_head.sf = 1;
    submsg_head.sfn = 2;
    submsg_head.sub_msgtype = ENUM_IND_RF_STATUS;
    
    rf_confirm.rf_state_check_confirm = 1;

    l1drv_update_dsp_reg2((msgheader.length + sizeof(api_msg_header_t)) << 16);
    pl_memcpy(data, &msgheader, sizeof(api_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t)),  &submsg_head, sizeof(sub_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t) + sizeof(sub_msg_header_t)), &rf_confirm, sizeof(rxind_rf_state_check_confirm_t));
    g_rxind_offeset += msgheader.length + sizeof(api_msg_header_t);
    plLog(INF, "test_add_dsp_rxind_rf_config_status\r\n");

}


void test_add_dsp_rxind_nodesinfo()
{
    u8* data = (u8*)g_rxindbuffer + g_rxind_offeset;

    api_msg_header_t msgheader = {0};
    sub_msg_header_t submsg_head ={0};
    rxind_nodeinfo_t nodesinfo = {0};
    
    msgheader.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
    msgheader.length = sizeof(rxind_nodeinfo_t) + sizeof(sub_msg_header_t);

    submsg_head.sf = 1;
    submsg_head.sfn = 2;
    submsg_head.sub_msgtype = ENUM_IND_NODE_INFO;
    nodesinfo.node_num= 3;
    nodesinfo.nodeinfo[0].pci = 3;
    nodesinfo.nodeinfo[0].pbch_crc = 0;
    nodesinfo.nodeinfo[0].ant_num = 2;
    nodesinfo.nodeinfo[0].norm_rssi = 10;
    nodesinfo.nodeinfo[0].norm_noise = 10;
    nodesinfo.nodeinfo[0].celltiming = 10;
    nodesinfo.nodeinfo[0].mib_field.bandwidth = 2;//node type 0, subframe type 0
    nodesinfo.nodeinfo[0].mib_field.nodetype = 1;
    nodesinfo.nodeinfo[0].mib_field.sfn = 3;//same as pci

    nodesinfo.nodeinfo[1].pci = 4;
    nodesinfo.nodeinfo[1].pbch_crc = 0;
    nodesinfo.nodeinfo[1].ant_num = 2;
    nodesinfo.nodeinfo[1].norm_rssi = 10;
    nodesinfo.nodeinfo[1].norm_noise = 10;
    nodesinfo.nodeinfo[1].celltiming = 10;
    nodesinfo.nodeinfo[1].mib_field.bandwidth = 2;
    nodesinfo.nodeinfo[1].mib_field.nodetype = 1;
    nodesinfo.nodeinfo[1].mib_field.sfn = 4;//same as pci
    
    nodesinfo.nodeinfo[2].pci = 5;
    nodesinfo.nodeinfo[2].pbch_crc = 0;
    nodesinfo.nodeinfo[2].ant_num = 2;
    nodesinfo.nodeinfo[2].norm_rssi = 10;
    nodesinfo.nodeinfo[2].norm_noise = 10;
    nodesinfo.nodeinfo[2].celltiming = 10;
    nodesinfo.nodeinfo[2].mib_field.bandwidth = 2;
    nodesinfo.nodeinfo[2].mib_field.nodetype = 1;
    nodesinfo.nodeinfo[2].mib_field.sfn = 5;//same as pci
    l1drv_update_dsp_reg2((msgheader.length + sizeof(api_msg_header_t))<<16);
   // pl_memset(data, 0, 128 * sizeof(u32));
    pl_memcpy(data, &msgheader, sizeof(api_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t)),  &submsg_head, sizeof(sub_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t) + sizeof(sub_msg_header_t)), &nodesinfo, sizeof(rxind_nodeinfo_t));
    g_rxind_offeset += msgheader.length + sizeof(api_msg_header_t);
}


void test_add_dsp_rxind_nodesync()
{
    plLog(INF,"test_add_dsp_rxind_nodesync\r\n");

    u8* data = (u8*)g_rxindbuffer + g_rxind_offeset;

    api_msg_header_t msgheader = {0};
    sub_msg_header_t submsg_head ={0};
    rxind_node_syn_status_t nodesync = {0};
    
    msgheader.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
    msgheader.length = sizeof(rxind_node_syn_status_t) + sizeof(sub_msg_header_t);

    submsg_head.sf = 1;
    submsg_head.sfn = 3;
    submsg_head.sub_msgtype = ENUM_IND_NODE_SYN_STATUS;
    
    nodesync.result = 0;
    nodesync.node_id = 1;
    nodesync.sfn = 3;
    nodesync.sf = 1;

    l1drv_update_dsp_reg2((msgheader.length + sizeof(api_msg_header_t))<<16);
   // pl_memset(data, 0, 128 * sizeof(u32));
    pl_memcpy(data, &msgheader, sizeof(api_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t)),  &submsg_head, sizeof(sub_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t) + sizeof(sub_msg_header_t)), &nodesync, sizeof(rxind_node_syn_status_t));
    g_rxind_offeset += msgheader.length + sizeof(api_msg_header_t);
}

void test_add_dsp_rxind_sfn_sf_report()
{
    u8* data = (u8*)g_rxindbuffer + g_rxind_offeset;

    api_msg_header_t msgheader = {0};
    sub_msg_header_t submsg_head = {0};
    rxind_sfn_sf_report_t sfn_sf_report = {0};
    
    msgheader.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
    msgheader.length = sizeof(rxind_sfn_sf_report_t) + sizeof(sub_msg_header_t);

    submsg_head.sf =  (g_testsfn-1) % MAX_SUBFRAME_NUM;
    submsg_head.sfn = ((g_testsfn-1) / MAX_SUBFRAME_NUM) % MAX_FRAME_NUM;
    submsg_head.sub_msgtype = ENUM_IND_SFN_SF_REPORT;

    sfn_sf_report.subframe = submsg_head.sf;
    sfn_sf_report.frame =  (u8)submsg_head.sfn;
    sfn_sf_report.superframe = 1;//todo

    l1drv_update_dsp_reg2((msgheader.length + sizeof(api_msg_header_t))<<16);
    //pl_memset(data, 0, 128 * sizeof(u32));
    pl_memcpy(data, &msgheader, sizeof(api_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t)),  &submsg_head, sizeof(sub_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t) + sizeof(sub_msg_header_t)), &sfn_sf_report, sizeof(rxind_sfn_sf_report_t));

    g_rxind_offeset += msgheader.length + sizeof(api_msg_header_t);
}

void test_add_dsp_rxind_meas_report()
{
    u8* data = (u8*)g_rxindbuffer + g_rxind_offeset;

    api_msg_header_t msgheader = {0};
    sub_msg_header_t submsg_head = {0};
    rxind_meas_report_t meas_report = {0};
    
    msgheader.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
    msgheader.length = sizeof(rxind_meas_report_t) + sizeof(sub_msg_header_t);

    submsg_head.sf =  g_testsfn % MAX_SUBFRAME_NUM;
    submsg_head.sfn = (g_testsfn / MAX_SUBFRAME_NUM) % MAX_FRAME_NUM;
    submsg_head.sub_msgtype = ENUM_IND_MEASUREMENT_REPORT;

    meas_report.nodeId = 6;
    meas_report.subframe= g_testsfn % MAX_SUBFRAME_NUM;
    meas_report.frame = (g_testsfn / MAX_SUBFRAME_NUM) % MAX_FRAME_NUM;
    meas_report.cqi =  111;
    meas_report.snr = 222;
    meas_report.rxWinAdj = -123;
    meas_report.itemBitmap.cqi_ri= 1;
    meas_report.itemBitmap.snr = 1;
    meas_report.itemBitmap.rxWinAdj = 1;

    l1drv_update_dsp_reg2((msgheader.length + sizeof(api_msg_header_t))<<16);
    //pl_memset(data, 0, 128 * sizeof(u32));
    pl_memcpy(data, &msgheader, sizeof(api_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t)),  &submsg_head, sizeof(sub_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t) + sizeof(sub_msg_header_t)), &meas_report, sizeof(rxind_meas_report_t));

    g_rxind_offeset += msgheader.length + sizeof(api_msg_header_t);
}

/*
void test_add_dsp_rxind_ta_report()
{
    u8* data = (u8*)g_rxindbuffer + g_rxind_offeset;

    api_msg_header_t msgheader = {0};
    sub_msg_header_t submsg_head = {0};
    rxind_ta_report_t ta_report = {0};
    
    msgheader.msg_type_id = ENUM_L1API_UE_RX_INDICATION;
    msgheader.length = sizeof(rxind_ta_report_t) + sizeof(sub_msg_header_t);

    submsg_head.sf =  g_testsfn % MAX_SUBFRAME_NUM;
    submsg_head.sfn = (g_testsfn / MAX_SUBFRAME_NUM) % MAX_FRAME_NUM;
    submsg_head.sub_msgtype = ENUM_IND_TA_REPORT;

    ta_report.node_id = 6;
    ta_report.ta =  111;

    l1drv_update_dsp_reg2((msgheader.length + sizeof(api_msg_header_t))<<16);
    pl_memcpy(data, &msgheader, sizeof(api_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t)),  &submsg_head, sizeof(sub_msg_header_t));
    pl_memcpy((data + sizeof(api_msg_header_t) + sizeof(sub_msg_header_t)), &ta_report, sizeof(rxind_ta_report_t));

    g_rxind_offeset += msgheader.length + sizeof(api_msg_header_t);
}
*/


//void stub_fill_dsp_rxind()
//{
    //clear all test rx ind buffer first
    //g_rxind_offeset =0;
    //pl_memset(&g_rxindbuffer, 0, 128 * sizeof(u32));
    
    //start to fill rx ind for current tti
    
    //start comfirm after start req
    //if(g_testsfn == 3)//(isWaitForMsg(PHY_WAIT_START_CFM))
    //{
 //       test_add_dsp_rxind_startconfirm();
    //}
    //else if(g_testsfn == 5)//(isWaitForMsg(PHY_WAIT_INIT_NODE_INFO))
   // {    
        //node info after node req
  //      test_add_dsp_rxind_nodesinfo();
    //}
    //dsp report sfn every tti
//    if (isDlSync())
//    {
 //       test_add_dsp_rxind_sfn_sf_report();
        //licrx ut, suppose recv dl data at 012,ta & measure report are with DL data
//        if (g_testsfn%10 == 1)
//        {
            //test_add_dsp_rxind_ta_report();
//        }
//    }            
//}



/***************************************************************************************
* Function:     simu_callFuncProc
*
* Parameters:   funcName:   the func which need to be triggered
*               
*               
*
* Returns:      0(pass)
*
* Description:  Dev need add code to trigger the func here which is added into test case
***************************************************************************************/
int simu_callFuncProc(char *funcName)
{
    plLog(INF, "callfunc %s \n", funcName);
    if (0 == strcmp(funcName,"mac_init")) {
        return 0;
    }

    if (0 == strcmp(funcName,"nw_init")) {
        return 0;
    }

    if (0 == strcmp(funcName, "create_adjacent_table")) {
        extern topo_t  topo;
        create_adjacent_table(topo.connectMap);
        return 0;
    }

    if (0 == strcmp(funcName, "dijkstra")) {
        extern u16 graph[32][32];
        dijkstra(graph,0);
        return 0;
    }

    if (0 == strcmp(funcName, "est_route_table")) {
        est_route_table();
        return 0;
    }

    //to set the compare data in case :tx_mac_buff.case
    if (0 == strcmp(funcName, "put_ctlmsg_inbuff")) {
        extern void put_ctlmsg_inbuff(nw_sdu_type_t msgid, void* msg, u16 size);
        u8* ppmsgbody = NULL;
		u32 status = osalBlockGetApi((void **)&ppmsgbody, SDU_BLOCK, 128, 0, __func__,__LINE__);
        NW_ASSERT(status==0);
        ctrl_msg_t*  clt_msg = (ctrl_msg_t*)ppmsgbody;
        clt_msg->msg_type = 1;
        put_ctlmsg_inbuff(1,clt_msg,4);
        return 0;
    }

    //to start a process:father node receive a join network request.
    if (0 == strcmp(funcName, "father_recv_access_msg")) {
        extern u32 test_step;   
        test_step = 5;  //TEST_W_JOIN_NW_REQ,
        access_message_contruct();
        return 0;
    }

    if (0 == strcmp(funcName, "reviseSysClkUpdatePeriod")) {
        extern void reviseSysClkUpdatePeriod(void);
        reviseSysClkUpdatePeriod();
        return 0;
    }

    if (0 == strcmp(funcName, "test_context_reset")) {
        extern void deactive_all_nw_timers(void);
        deactive_all_nw_timers();
        return 0;
    }    

    if (0 == strcmp(funcName, "dsp_start")) {
        test_add_dsp_rxind_startconfirm();
        return 0;
    }

    if (0 == strcmp(funcName, "dsp_rf_config_done")) {
        test_add_dsp_rxind_rf_config_status();
        return 0;
    }

    if (0 == strcmp(funcName,"node_info_get")) {
        test_add_dsp_rxind_nodesinfo();
        return 0;
    }
    
    if (0 == strcmp(funcName,"sfn_rxind_sync")) {
        test_add_dsp_rxind_nodesync();
        return 0;
    }
    
    if (0 == strcmp(funcName,"meas_report")) {
        test_add_dsp_rxind_meas_report();
        return 0;
    }

    if (0 == strcmp(funcName,"sleep")) {
        extern void simu_task_sleep(u32 timer_ticks);
        simu_task_sleep(simu_sleep_time);
        return 0;
    }
#ifndef GTEST
    if (0 == strcmp(funcName, "find_network")) {
        extern u8 start_find_net(reset_cause reason);
        bool result = false;
        start_find_net(NORMAL_RESET);
#ifdef PS_TEST
        extern bool test_switch;
        if (test_switch)
        {
            extern bool test_w_msg(u32 w_msg, u32 tick);
            result = test_w_msg(NW_L1C_NODE_SEARCH_START, NODE_SEARCH_TMR_DURA + 10);
        }
#endif
        return 0;
    }

    if (0 == strcmp(funcName, "node_access_process_node_search")) {
        extern void node_access_process_node_search(void);
        node_access_process_node_search();
        return 0;
    }
    
    if (0 == strcmp(funcName, "SduHeaderTest_Header_Pack01")) {
       extern void SduHeaderTest_Header_Pack01(void);
       SduHeaderTest_Header_Pack01();
       return 0;
      
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test000")) {
        extern void RxAmDataTest_DL_AM_Test000(void);
        RxAmDataTest_DL_AM_Test000();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test000a")) {
        extern void RxAmDataTest_DL_AM_Test000a(void);
        RxAmDataTest_DL_AM_Test000a();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test001")) {
        extern void RxAmDataTest_DL_AM_Test001(void);
        RxAmDataTest_DL_AM_Test001();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test002")) {
        extern void RxAmDataTest_DL_AM_Test002(void);
        RxAmDataTest_DL_AM_Test002();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test003")) {
        extern void RxAmDataTest_DL_AM_Test003(void);
        RxAmDataTest_DL_AM_Test003();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test004")) {
        extern void RxAmDataTest_DL_AM_Test004(void);
        RxAmDataTest_DL_AM_Test004();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test005")) {
        extern void RxAmDataTest_DL_AM_Test005(void);
        RxAmDataTest_DL_AM_Test005();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test006")) {
        extern void RxAmDataTest_DL_AM_Test006(void);
        RxAmDataTest_DL_AM_Test006();
        return 0;
    }
#if 1
    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test007")) {
        extern void RxAmDataTest_DL_AM_Test007(void);
        RxAmDataTest_DL_AM_Test007();
    }
#endif

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test008")) {
        extern void RxAmDataTest_DL_AM_Test008(void);
        RxAmDataTest_DL_AM_Test008();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test009")) {
        extern void RxAmDataTest_DL_AM_Test009(void);
        RxAmDataTest_DL_AM_Test009();
        return 0;
    }

    
    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test010")) {
        extern void RxAmDataTest_DL_AM_Test010(void);
        RxAmDataTest_DL_AM_Test010();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test011")) {
        extern void RxAmDataTest_DL_AM_Test011(void);
        RxAmDataTest_DL_AM_Test011();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test012")) {
        extern void RxAmDataTest_DL_AM_Test012(void);
        RxAmDataTest_DL_AM_Test012();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test013")) {
        extern void RxAmDataTest_DL_AM_Test013(void);
        RxAmDataTest_DL_AM_Test013();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test014")) {
        extern void RxAmDataTest_DL_AM_Test014(void);
        RxAmDataTest_DL_AM_Test014();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test015")) {
        extern void RxAmDataTest_DL_AM_Test015(void);
        RxAmDataTest_DL_AM_Test015();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test016")) {
        extern void RxAmDataTest_DL_AM_Test016(void);
        RxAmDataTest_DL_AM_Test016();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test017")) {
        extern void RxAmDataTest_DL_AM_Test017(void);
        RxAmDataTest_DL_AM_Test017();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test018")) {
        extern void RxAmDataTest_DL_AM_Test018(void);
        RxAmDataTest_DL_AM_Test018();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test019")) {
        extern void RxAmDataTest_DL_AM_Test019(void);
        RxAmDataTest_DL_AM_Test019();
        return 0;
    }

    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_Test020")) {
        extern void RxAmDataTest_DL_AM_Test020(void);
        RxAmDataTest_DL_AM_Test020();
        return 0;
    }


    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_DMA_Test000")) {
        extern void RxAmDataTest_DL_AM_DMA_Test000(void);
        RxAmDataTest_DL_AM_DMA_Test000();
        return 0;
    }
	
    if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_DMA_Test001")) {
        extern void RxAmDataTest_DL_AM_DMA_Test001(void);
        RxAmDataTest_DL_AM_DMA_Test001();
        return 0;
    }

	if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_MAC_RESET_Test000")) {
        extern void RxAmDataTest_DL_AM_MAC_RESET_Test000(void);
        RxAmDataTest_DL_AM_MAC_RESET_Test000();
        return 0;
    }

	if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_MAC_RESET_Test001")) {
        extern void RxAmDataTest_DL_AM_MAC_RESET_Test001(void);
        RxAmDataTest_DL_AM_MAC_RESET_Test001();
        return 0;
    }
    
	if (0 == strcmp(funcName, "RxAmDataTest_DL_AM_ARQ_Test000")) {
        extern void RxAmDataTest_DL_AM_ARQ_Test000(void);
        RxAmDataTest_DL_AM_ARQ_Test000();
        return 0;
    }    
    
#if 1
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test000")) {
        extern void RxUmDataTest_DL_UM_Test000(void);
        RxUmDataTest_DL_UM_Test000();
        return 0;
    }

    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test001")) {
        extern void RxUmDataTest_DL_UM_Test001(void);
        RxUmDataTest_DL_UM_Test001();
        return 0;
    }

    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test002")) {
        extern void RxUmDataTest_DL_UM_Test002(void);
        RxUmDataTest_DL_UM_Test002();
        return 0;
    }

    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test003")) {
        extern void RxUmDataTest_DL_UM_Test003(void);
        RxUmDataTest_DL_UM_Test003();
        return 0;
    }
    
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test004")) {
        extern void RxUmDataTest_DL_UM_Test004(void);
        RxUmDataTest_DL_UM_Test004();
        return 0;
    }   
    
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test005")) {
        extern void RxUmDataTest_DL_UM_Test005(void);
        RxUmDataTest_DL_UM_Test005();
        return 0;
    }   
    
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test006")) {
        extern void RxUmDataTest_DL_UM_Test006(void);
        RxUmDataTest_DL_UM_Test006();
        return 0;
    }   
    
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test006a")) {
        extern void RxUmDataTest_DL_UM_Test006a(void);
        RxUmDataTest_DL_UM_Test006a();
        return 0;
    }       
    
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test007")) {
        extern void RxUmDataTest_DL_UM_Test007(void);
        RxUmDataTest_DL_UM_Test007();
        return 0;
    }   
    
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test008")) {
        extern void RxUmDataTest_DL_UM_Test008(void);
        RxUmDataTest_DL_UM_Test008();
        return 0;
    }

    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test009")) {
        extern void RxUmDataTest_DL_UM_Test009(void);
        RxUmDataTest_DL_UM_Test009();
        return 0;
    }

    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test010")) {
        extern void RxUmDataTest_DL_UM_Test010(void);
        RxUmDataTest_DL_UM_Test010();
        return 0;
    }

    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test011")) {
        extern void RxUmDataTest_DL_UM_Test011(void);
        RxUmDataTest_DL_UM_Test011();
        return 0;
    }

    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test012")) {
        extern void RxUmDataTest_DL_UM_Test012(void);
        RxUmDataTest_DL_UM_Test012();
        return 0;
    }
    
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test013")) {
        extern void RxUmDataTest_DL_UM_Test013(void);
        RxUmDataTest_DL_UM_Test013();
        return 0;
    }
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_Test014")) {
        extern void RxUmDataTest_DL_UM_Test014(void);
        RxUmDataTest_DL_UM_Test014();
        return 0;
    }
    if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_DMA_Test000")) {
        extern void RxUmDataTest_DL_UM_DMA_Test000(void);
        RxUmDataTest_DL_UM_DMA_Test000();
        return 0;
    }
	
	if (0 == strcmp(funcName, "RxUmDataTest_DL_UM_DMA_Test001")) {
        extern void RxUmDataTest_DL_UM_DMA_Test001(void);
        RxUmDataTest_DL_UM_DMA_Test001();
        return 0;
    }
#endif

#if 1
    if (0 == strcmp(funcName, "CalcTxSf_Test001")) 
    {
        extern void CalcTxSf_Test001(void);
        CalcTxSf_Test001();
        return 0;
    }
	if (0 == strcmp(funcName, "CalcTxSf_Test002")) 
    {
        extern void CalcTxSf_Test002(void);
        CalcTxSf_Test002();
        return 0;
    }
#ifdef RAND_M_SF_ALLOC
    if (0 == strcmp(funcName, "CalcTxSf_Test003")) 
    {
        extern void CalcTxSf_Test003(void);
        CalcTxSf_Test003();
        return 0;
    }
#endif

#ifdef DYN_SF_SCHDL
	if (0 == strcmp(funcName, "Sf_Dyn_Schdler_Test001")) 
    {
        extern void Sf_Dyn_Schdler_Test001(void);
        Sf_Dyn_Schdler_Test001();
        return 0;
    }
#endif
#endif


    if (0 == strcmp(funcName, "mac_mux_UT_001"))
    {
        extern void mac_mux_UT_001();
        mac_mux_UT_001();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_001"))
    {
        extern void mac_tx_ut_001();
        mac_tx_ut_001();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_0011"))
    {
        extern void mac_tx_ut_0011();
        mac_tx_ut_0011();
        return 0;
    }
    if (0 == strcmp(funcName, "mac_tx_ut_002"))
    {
        extern void mac_tx_ut_002();
        mac_tx_ut_002();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_002_subFrag"))
    {
        extern void mac_tx_ut_002_subFrag();
        mac_tx_ut_002_subFrag();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_003"))
    {
        extern void mac_tx_ut_003();
        mac_tx_ut_003();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_004"))
    {
        extern void mac_tx_ut_004();
        mac_tx_ut_004();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_101"))
    {
        extern void mac_tx_ut_101();
        mac_tx_ut_101();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_102"))
    {
        extern void mac_tx_ut_102();
        mac_tx_ut_102();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_201"))
    {
        extern void mac_tx_ut_201();
        mac_tx_ut_201();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_202"))
    {
        extern void mac_tx_ut_202();
        mac_tx_ut_202();
        return 0;
    }

    
    if (0 == strcmp(funcName, "mac_tx_ut_403"))
    {
        extern void mac_tx_ut_403();
        mac_tx_ut_403();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_403_1"))
    {
        extern void mac_tx_ut_403_1();
        mac_tx_ut_403_1();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_404"))
    {
        extern void mac_tx_ut_404();
        mac_tx_ut_404();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_407"))
    {
        extern void mac_tx_ut_407();
        mac_tx_ut_407();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_408"))
    {
        extern void mac_tx_ut_408();
        mac_tx_ut_408();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_501"))
    {
        extern void mac_tx_ut_501();
        mac_tx_ut_501();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_502"))
    {
        extern void mac_tx_ut_502();
        mac_tx_ut_502();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_503"))
    {
        extern void mac_tx_ut_503();
        mac_tx_ut_503();
        return 0;
    }
	
    if (0 == strcmp(funcName, "mac_tx_ut_601"))
    {
        extern void mac_tx_ut_601();
        mac_tx_ut_601();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_602"))
    {
        extern void mac_tx_ut_602();
        mac_tx_ut_602();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_603"))
    {
        extern void mac_tx_ut_603();
        mac_tx_ut_603();
        return 0;
    }
    
    if (0 == strcmp(funcName, "mac_tx_ut_604"))
    {
        extern void mac_tx_ut_604();
        mac_tx_ut_604();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_604_1"))
    {
        extern void mac_tx_ut_604_1();
        mac_tx_ut_604_1();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_1001"))
    {
        extern void mac_tx_ut_1001();
        mac_tx_ut_1001();
        return 0;
    }

    if (0 == strcmp(funcName, "mac_tx_ut_2001"))
    {
        extern void mac_tx_ut_2001();
        mac_tx_ut_2001();
        return 0;
    }
    
    if (0 == strcmp(funcName, "mac_tx_ut_2002"))
    {
        extern void mac_tx_ut_2002();
        mac_tx_ut_2002();
        return 0;
    }
    
    if (0 == strcmp(funcName, "mac_tx_ut_2003"))
    {
        extern void mac_tx_ut_2003();
        mac_tx_ut_2003();
        return 0;
    }
    
    if (0 == strcmp(funcName, "mac_tx_ut_2004"))
    {
        extern void mac_tx_ut_2004();
        mac_tx_ut_2004();
        return 0;
    }
    if (0 == strcmp(funcName, "tx_mac_data_ut_001"))
    {
        extern void tx_mac_data_ut_001();
        tx_mac_data_ut_001();
        return 0;
    }
    if (0 == strcmp(funcName, "tx_mac_data_ut_002"))
    {
        extern void tx_mac_data_ut_002();
        tx_mac_data_ut_002();
        return 0;
    }
    if (0 == strcmp(funcName, "tx_mac_data_ut_003"))
    {
        extern void tx_mac_data_ut_003();
        tx_mac_data_ut_003();
        return 0;
    }
    if (0 == strcmp(funcName, "tx_mac_data_ut_004"))
    {
        extern void tx_mac_data_ut_004();
        tx_mac_data_ut_004();
        return 0;
    }

#endif
    if (0 == strcmp(funcName, "nw_resource_grant_start_001"))
    {
        extern void nw_resource_grant_start_001();
        nw_resource_grant_start_001();
        return 0;
    }

    if (0 == strcmp(funcName, "init_sfType_constant_001"))
    {
        extern void init_sfType_constant_001();
        init_sfType_constant_001();
        return 0;
    }

    if (0 == strcmp(funcName, "generate_resourceUnitMapTable_001"))
    {
        extern void generate_resourceUnitMapTable_001();
        generate_resourceUnitMapTable_001();
        return 0;
    }

    if (0 == strcmp(funcName, "init_frameInformation_001"))
    {
        extern void init_frameInformation_001();
        init_frameInformation_001();
        return 0;
    }

    if (0 == strcmp(funcName, "update_frameInformation_001"))
    {
        extern void update_frameInformation_001();
        update_frameInformation_001();
        return 0;
    }

    if (0 == strcmp(funcName, "init_resourceAllocateTable_001"))
    {
        extern void init_resourceAllocateTable_001();
        init_resourceAllocateTable_001();
        return 0;
    }

    if (0 == strcmp(funcName, "update_resourceAllocateTable_001"))
    {
        extern void update_resourceAllocateTable_001();
        update_resourceAllocateTable_001();
        return 0;
    }

    if (0 == strcmp(funcName, "update_frameInformation_002"))
    {
        extern void update_frameInformation_002();
        update_frameInformation_002();
        return 0;
    }

    if (0 == strcmp(funcName, "update_frameInformation_003"))
    {
        extern void update_frameInformation_003();
        update_frameInformation_003();
        return 0;
    }

    if (0 == strcmp(funcName, "update_frameInformation_004"))
    {
        extern void update_frameInformation_004();
        update_frameInformation_004();
        return 0;
    }

    if (0 == strcmp(funcName, "update_frameInformation_005"))
    {
        extern void update_frameInformation_005();
        update_frameInformation_005();
        return 0;
    }

    if (0 == strcmp(funcName, "update_frameInformation_006"))
    {
        extern void update_frameInformation_006();
        update_frameInformation_006();
        return 0;
    }

    if (0 == strcmp(funcName, "update_frameInformation_007"))
    {
        extern void update_frameInformation_007();
        update_frameInformation_007();
        return 0;
    }

    if (0 == strcmp(funcName, "init_tx_rx_sf_schdl_001"))
    {
        extern void init_tx_rx_sf_schdl_001();
        init_tx_rx_sf_schdl_001();
        return 0;
    }

    if (0 == strcmp(funcName, "update_tx_rx_sf_schdl_001"))
    {
        extern void update_tx_rx_sf_schdl_001();
        update_tx_rx_sf_schdl_001();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_resource_grant_stop_001"))
    {
        extern void nw_resource_grant_stop_001();
        nw_resource_grant_stop_001();
        return 0;
    }

    if (0 == strcmp(funcName, "AT_Command_Parse_001"))
    {
        extern void AT_Command_Parse_001();
        AT_Command_Parse_001();
        return 0;
    }

    if (0 == strcmp(funcName, "AT_activeReport_appMsg_001"))
    {
        extern void AT_activeReport_appMsg_001();
        AT_activeReport_appMsg_001();
        return 0;
    }

    if (0 == strcmp(funcName, "sdu_rcv_statistic_update_001"))
    {
        extern void sdu_rcv_statistic_update_001();
        sdu_rcv_statistic_update_001();
        return 0;
    }

    if (0 == strcmp(funcName, "AT_activeReport_pduRcvStatistic_001"))
    {
        extern void AT_activeReport_pduRcvStatistic_001();
        AT_activeReport_pduRcvStatistic_001();
        return 0;
    }

    if (0 == strcmp(funcName, "AT_activeReport_chanQuality_001"))
    {
        extern void AT_activeReport_chanQuality_001();
        AT_activeReport_chanQuality_001();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_mtc_ut_Topo_nodeCnt_2"))
    {
        extern void nw_mtc_ut_Topo_nodeCnt_2();
        nw_mtc_ut_Topo_nodeCnt_2();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_mtc_ut_Topo_nodeCnt_3"))
    {
        extern void nw_mtc_ut_Topo_nodeCnt_3();
        nw_mtc_ut_Topo_nodeCnt_3();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_mtc_ut_Topo_nodeCnt_5"))
    {
        extern void nw_mtc_ut_Topo_nodeCnt_5();
        nw_mtc_ut_Topo_nodeCnt_5();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_mtc_ut_Topo_nodeCnt_16"))
    {
        extern void nw_mtc_ut_Topo_nodeCnt_16();
        nw_mtc_ut_Topo_nodeCnt_16();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_mtc_ut_mtc_route"))
    {
        extern void nw_mtc_ut_mtc_route();
        nw_mtc_ut_mtc_route();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_mtc_ut_rx_node_congestion_ind"))
    {
        extern void nw_mtc_ut_rx_node_congestion_ind();
        nw_mtc_ut_rx_node_congestion_ind();
        return 0;
    }    
    if (0 == strcmp(funcName, "nw_mtc_ut_rx_net_congestion_ind"))
    {
        extern void nw_mtc_ut_rx_net_congestion_ind();
        nw_mtc_ut_rx_net_congestion_ind();
        return 0;
    }
    if (0 == strcmp(funcName, "nw_mtc_ut_topo_3node_route_nego"))
    {
        extern void nw_mtc_ut_topo_3node_route_nego();
        nw_mtc_ut_topo_3node_route_nego();
        return 0;
    }

    if (0 == strcmp(funcName, "update_intf_param_infos_001"))
    {
        extern void update_intf_param_infos_001();
        update_intf_param_infos_001();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_intf_decision_001"))
    {
        extern void nw_intf_decision_001();
        nw_intf_decision_001();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_intf_decision_002"))
    {
        extern void nw_intf_decision_002();
        nw_intf_decision_002();
        return 0;
    }

    if (0 == strcmp(funcName, "nw_intf_decision_003"))
    {
        extern void nw_intf_decision_003();
        nw_intf_decision_003();
        return 0;
    }

    if (0 == strcmp(funcName, "AT_antiIntf_cmd_001"))
    {
        extern void AT_antiIntf_cmd_001();
        AT_antiIntf_cmd_001();
        return 0;
    }
    
    return 0;
}

/***************************************************************************************
* Function:     simu_saveTaskInfo
*
* Parameters:   pstSimuTaskInfo:    task info
*               
*               
*
* Returns:      0 (success) or -1 (Task ID is not expected)
*
* Description:  save task info into gastSimuTaskInfo
***************************************************************************************/
int simu_saveTaskInfo(tSimuTaskInfo *pstSimuTaskInfo )
{
    if (pstSimuTaskInfo->taskId >= MAX_TASK_ID)
        return -1;

    gastSimuTaskInfo[pstSimuTaskInfo->taskId].thread_ptr = pstSimuTaskInfo->thread_ptr;
    strcpy(gastSimuTaskInfo[pstSimuTaskInfo->taskId].name_str,pstSimuTaskInfo->name_str);
    gastSimuTaskInfo[pstSimuTaskInfo->taskId].entry_function = pstSimuTaskInfo->entry_function;
    gastSimuTaskInfo[pstSimuTaskInfo->taskId].taskId = pstSimuTaskInfo->taskId;
    gastSimuTaskInfo[pstSimuTaskInfo->taskId].stack_start = pstSimuTaskInfo->stack_start;
    gastSimuTaskInfo[pstSimuTaskInfo->taskId].stack_size = pstSimuTaskInfo->stack_size;
    gastSimuTaskInfo[pstSimuTaskInfo->taskId].priority = pstSimuTaskInfo->priority;

    return 0;
}

/***************************************************************************************
* Function:     simu_TaskCmdProc
*
* Parameters:   pstSimuTaskCmd: pointer of current Task sub process info            
*
* Returns:      0 (success) or -1(abnormal during suspend/resume/delete/create task)
*
* Description:  set taskStatus per taskCmd for all cmdIndex of task command in pstSimuTaskCmd.
*               
*               Current supporting taskStatus:
*                   CMD_SEND_DISABLE      
*                   CMD_SEND_ENABLE
*                   CMD_RECEIVE_DISABLE      
*                   CMD_RECEIVE_ENABLE
*                   CMD_TASK_SUSPEND      
*                   CMD_TASK_RESUME
*                   CMD_TASK_DELETE      
*                   CMD_TASK_CREATE
***************************************************************************************/
int simu_TaskCmdProc(tSimuTaskCmd *pstSimuTaskCmd)
{
    u32 cmdIndex = 0;
    unsigned int result = 0;
    
    for (cmdIndex = 0; cmdIndex < pstSimuTaskCmd->cmdCnt; cmdIndex++)
    {       
        plLog(INF,"%s task:%d,cmd:%d\n", __func__,pstSimuTaskCmd->taskId[cmdIndex],pstSimuTaskCmd->taskCmd[cmdIndex]);
        
        switch(pstSimuTaskCmd->taskCmd[cmdIndex])
        {
            case CMD_SEND_DISABLE:
            {
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus |= (1 << SIMU_MSG_SEND_BIT);
            }break;
            case CMD_SEND_ENABLE:
            {
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus &= ~(1 << SIMU_MSG_SEND_BIT);
            }break;
            case CMD_RECEIVE_DISABLE:
            {
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus |= (1 << SIMU_MSG_RECEIVE_BIT);
            }break;
            case CMD_RECEIVE_ENABLE:
            {
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus &= ~(1 << SIMU_MSG_RECEIVE_BIT);
            }break;
            case CMD_TASK_SUSPEND:
            {
                result = osalTaskSuspend(gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr);
                if (result != TX_SUCCESS)
                {
                    plLog(ERR,"%s task suspend errorr result:%d\n", __func__,result);
                    return -1;
                }
                
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus |= (1 << SIMU_TASK_SUSPEND_BIT);

            }break;
            case CMD_TASK_RESUME:
            {
                result = osalTaskResume(gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr);
                if (result != TX_SUCCESS)
                {
                    plLog(ERR,"%s task resume error,result:%d,thread_state:%d,delayed_suspend:%d\n", __func__,result,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr->tx_thread_state,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr->tx_thread_delayed_suspend);
                    return -1;
                }
                
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus &= ~(1 << SIMU_TASK_SUSPEND_BIT);
            }break;
            case CMD_TASK_DELETE:
            {

                if (gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus & (1 << SIMU_TASK_DELETE_BIT))
                {
                    plLog(ERR,"%s task has been deleted\n", __func__);
                    return -1;
                }
            
                if (gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr)
                {
                    result = osalTaskTerminate(gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr);
                    if (result != TX_SUCCESS)
                    {
                        plLog(ERR,"%s task terminate error\n", __func__);
                        return -1;
                    }
                    
                    result = osalTaskDelete(gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr);
                    if (result != TX_SUCCESS)
                    {
                        plLog(ERR,"%s task detele error\n", __func__);
                        return -1;
                    }
                    
                    //gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr = NULL;
                    
                }
                    
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus |= (1 << SIMU_TASK_DELETE_BIT);
            }break;
            case CMD_TASK_CREATE:
            {
                if (!(gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus & (1 << SIMU_TASK_DELETE_BIT)))
                {
                    plLog(ERR,"%s task has been created\n", __func__);
                    return -1;
                }
                
                //if (NULL == gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr)
                {
                    result = osalTaskCreate(gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].thread_ptr,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].name_str,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].entry_function,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskId,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].stack_start,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].stack_size,
                        gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].priority);
                    
                    if (result != TX_SUCCESS)
                    {
                        plLog(ERR,"%s task create error\n", __func__);
                        return -1;
                    }
                }
                
                gastSimuTaskInfo[pstSimuTaskCmd->taskId[cmdIndex]].taskStatus &= ~(1 << SIMU_TASK_DELETE_BIT);
            }break;         
        }
    }

    return 0;
}

/***************************************************************************************
* Function:     simu_checkMsgSendEnable
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
BOOL simu_checkMsgSendEnable(u32 taskId)
{
    if (taskId >= MAX_TASK_ID)
        return FALSE;

    if (SIMU_TEST_ID == taskId)
        return TRUE;

    return (gastSimuTaskInfo[taskId].taskStatus & (1<<SIMU_MSG_SEND_BIT))?(FALSE):(TRUE);
}

/***************************************************************************************
* Function:     simu_checkMsgReceiveEnable
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
BOOL simu_checkMsgReceiveEnable(u32 taskId)
{
    if (taskId >= MAX_TASK_ID)
        return FALSE;
    
    if (SIMU_TEST_ID == taskId)
        return TRUE;

    return (gastSimuTaskInfo[taskId].taskStatus & (1<<SIMU_MSG_RECEIVE_BIT))?(FALSE):(TRUE);
}

/***************************************************************************************
* Function:     simu_sendMsgToSimuTask
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void simu_sendMsgToSimuTask(const msg_head_struct_t *pstMsg)
{
    extern volatile u32 gulSimuRunningFlag;
    void *pSendSimuMsg = NULL;
    int result = TX_NO_MEMORY;
    int status;
    msg_head_struct_t stMsgHdr = {0};
    
    //if (gulSimuRunningFlag && SIMU_MAGIC_NUMBER != *((u32*)((u32)msgBodyPtr + len)))
    if (gulSimuRunningFlag && pstMsg->srcId != SIMU_TEST_ID)
    {
        if (pstMsg->length > 0)
        {
            result = osalBlockGetApi((void**)&pSendSimuMsg, MSG_BLOCK, pstMsg->length, 0, __func__, __LINE__);
        }

        //if (pSendSimuMsg != NULL || 0 == pstMsg->length)
        if (((pSendSimuMsg != NULL) && (result == TX_SUCCESS)) || (0 == pstMsg->length))
        {
            memcpy(pSendSimuMsg,pstMsg->msgBody,pstMsg->length);
            memcpy(&stMsgHdr,pstMsg,sizeof(msg_head_struct_t));
            
            stMsgHdr.msgBody = (u32*)pSendSimuMsg;
            status = osalQueuePost(&simuMsgQ, (void*)&stMsgHdr);
            if (status != TX_SUCCESS)
            {
                plLog(TRC, "%s send msg to simu task error \n", __func__);
                if (pstMsg->length > 0 && TX_SUCCESS == result)
                {
                    status = osalBlockPutApi((void *)pSendSimuMsg,__func__, __LINE__);
                    if(TX_SUCCESS == status)
                    {
                        plLog(TRC, "%s Free msgBody status",__func__);
                        pSendSimuMsg = TX_NULL;
                    }
                    else
                    {
                        plLog(ERR, "%s Free msgBody status:%u", __func__,status);
                    }
                }
            }
        }
        else
        {
            plLog(ERR, "%s,line:%d send simu msg error,result:%d \n", __func__,__LINE__,result);
        }

    }

#if 0
    if (SIMU_MAGIC_NUMBER == *((u32*)((u32)msgBodyPtr + len)))
    {
    *((u32*)((u32)msgBodyPtr + len)) = 0;
    }
#endif

}


/***************************************************************************************
* Function:     simu_sendMsgProc
*
* Parameters:   pstSimuCmdParaInfo: gastSimuCmdPara cfg
*               
*               
*
* Returns:      
*
* Description:  Change the src ID with Simu Test ID and send the msg to original destination ID by OS
***************************************************************************************/
void simu_sendMsgProc(tSimuCmdParaInfo *pstSimuCmdParaInfo)
{
    tSimuSendMsg *pstSimuSendMsg = &pstSimuCmdParaInfo->cmdPara.stSimuSendMsg;
#if 0   
    *((u32*)((u32)pstSimuCmdParaInfo->pdata + pstSimuCmdParaInfo->length)) = SIMU_MAGIC_NUMBER;
    ps_SendMsg(pstSimuSendMsg->srcId, pstSimuSendMsg->msgId, pstSimuSendMsg->destId, (u32 *)pstSimuCmdParaInfo->pdata, pstSimuCmdParaInfo->length);
#else
    //modify srcid
    pstSimuSendMsg->srcId = SIMU_TEST_ID;
    ps_SendMsg(pstSimuSendMsg->srcId, pstSimuSendMsg->msgId, pstSimuSendMsg->destId, (u32 *)pstSimuCmdParaInfo->pdata, pstSimuCmdParaInfo->length);
#endif  
    
}

/***************************************************************************************
* Function:     simu_sendMsgProc
*
* Parameters:   pstSimuCmdParaInfo: array of gastSimuCmdPara
*               
*               
*
* Returns:      
*
* Description:  Receive Msgs from MsgQueue based on waitTime from pstSimuCmdParaInfo,
*               Compare Msg ID and pdata
***************************************************************************************/
int simu_receiveMsgProc(tSimuCmdParaInfo *pstSimuCmdParaInfo)
{   
    tSimuReveiveMsg *pstSimuReveiveMsg = &pstSimuCmdParaInfo[0].cmdPara.stSimuReveiveMsg;
    u32 needRcvMsgCnt = pstSimuReveiveMsg->msgCnt;
    msg_head_struct_t msg = { 0 };
    u32 waitTimeTicks = 0;
    u32 loop = 0;
    u32 status;
    u32 startTick = 0;
    u32 currTick = 0;
    u32 endTick = 0;
    u8 receivedCnt = 0;

    for (loop = 0; loop < needRcvMsgCnt; loop++)
    {
        pstSimuReveiveMsg = &pstSimuCmdParaInfo[loop].cmdPara.stSimuReveiveMsg;
        waitTimeTicks += pstSimuReveiveMsg->waitTime/(TX_TIMER_TICKS_PER_SECOND); // TX_TIMER_PERIODIC
    }

    if (pstSimuCmdParaInfo[needRcvMsgCnt-1].cmdPara.stSimuReveiveMsg.seqNum != pstSimuReveiveMsg->msgCnt)
    {
        plLog(ERR,"%s receive msg count is error:%d,%d\n", __func__, pstSimuReveiveMsg->seqNum, pstSimuReveiveMsg->msgCnt);
        return -1;
    }
    

    currTick = startTick = osalTimeGet();
    while (1)
    {
        //modify wait time ticks
        if (waitTimeTicks <= (osalTimeGet() - currTick))
        {
            plLog(ERR,"%s receive  msg expired.receivedCnt:%d,waitTick:%d,startTick:%d,endTick:%d\n", __func__,receivedCnt,waitTimeTicks,startTick,osalTimeGet());
            return -1;
        }
            
        waitTimeTicks -= (osalTimeGet() - currTick);

        plLog(INF,"%s waitTimeTicks:%d,currTick:%d\n", __func__,waitTimeTicks,osalTimeGet());

        currTick = osalTimeGet();

        //aaa
        status = osalQueueReceive(&simuMsgQ, &msg,waitTimeTicks);
        if (status != TX_SUCCESS)
        {
            plLog(INF,"%s receive msg fail,status:%d, receivedCnt:%d,startTick:%d,endTick:%d\n", __func__,status,receivedCnt,startTick,osalTimeGet());
            //return -1;
            break;
        }
        
        //plLog(INF,"%s receive msgid:%d,startTick:%d,waitTimeTicks:%d,currTick:%d\n", __func__,msg.msgId,startTick,waitTimeTicks,osalTimeGet());
        //plLog(INF,"%s receive msgid:%s,startTick:%d,waitTimeTicks:%d,currTick:%d\n", __func__,msgID_STR[msg.msgId],startTick,waitTimeTicks,osalTimeGet());
        
        //pstSimuReveiveMsg = &pstSimuCmdParaInfo->cmdPara.stSimuReveiveMsg;
        for (loop = 0; loop < needRcvMsgCnt; loop++)
        {
            u16 compareLen = 0;
            
            pstSimuReveiveMsg = &pstSimuCmdParaInfo[loop].cmdPara.stSimuReveiveMsg;

            //plLog(WARN,"%s receive expMsgId:%d msg.msgId:%d\n", __func__, pstSimuReveiveMsg->msgId,msg.msgId);
            plLog(INF,"%s receive msg.msgId:%s\n", __func__, msgID_STR[msg.msgId]);

            //if (pstSimuReveiveMsg->msgId == msg.msgId && pstSimuCmdParaInfo[loop].length == msg.length)
            if (pstSimuReveiveMsg->msgId == msg.msgId && 0 == pstSimuReveiveMsg->receiveSucc)   
            {   
                //Compare data only according to the expected length
                if (pstSimuCmdParaInfo[loop].length != msg.length)
                {
                    plLog(WARN,"%s >>>>expectLen:%d,msgLen:%d\n", __func__, pstSimuCmdParaInfo[loop].length, msg.length);
                }
                
                compareLen = pstSimuCmdParaInfo[loop].length;

                //if (0 == msg.length || 0 == memcmp(pstSimuCmdParaInfo[loop].pdata,msg.msgBody,compareLen))
                if (0 == msg.length || 0 == compare_CmdBody(&pstSimuCmdParaInfo[loop],msg))
                {
                    if (pstSimuReveiveMsg->receiveSucc)
                    {
                        //plLog(WARN,"%s receive same msg msg.msgId:%d\n", __func__, msg.msgId);
                        plLog(WARN,"%s receive same msg msg.msgId:%s\n", __func__, msgID_STR[msg.msgId]);
                    }
                    else
                    {
                        //plLog(INF,"%s receive the msg[%d of %d] msgId:%d,len:%d succ\n", __func__, pstSimuReveiveMsg->seqNum,needRcvMsgCnt,msg.msgId,msg.length);
                        plLog(INF,"%s receive the msg[%d of %d] msgId:%s,len:%d succ\n", __func__, pstSimuReveiveMsg->seqNum,needRcvMsgCnt,msgID_STR[msg.msgId],msg.length);
                        pstSimuReveiveMsg->receiveSucc = 1;
                        receivedCnt++;
                        break;
                    }
                }
                
                
            }
            
        }

        /*needs decide to free the msgBody block   */
        if (msg.msgBody)
        {
    #ifdef MEMORY_POOL_USED
                SYS_MEM_DEALLOC((void *)msg.msgBody);
    #else
                status = osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
                if(TX_SUCCESS == status)
                {
                    //plLog(TRC, "%s rxMac Free msgBody",__func__);
                    plLog(INF, "%s Free msgBody OK",__func__);
                    msg.msgBody = TX_NULL;
                }
                else
                {
                plLog(ERR, "%s  Free msgBody error status:%u", __func__,status);
                }
    #endif        
        
        }
        if (receivedCnt >= needRcvMsgCnt)
        {
            break;
        }
        
    }


    if (receivedCnt >= needRcvMsgCnt)
    {
        plLog(INF,"%s receive msg succ,startTick:%d,endTick:%d\n", __func__,startTick,osalTimeGet());
        
        return 0;
    }
    plLog(INF,"%s receive msg fail ,receivedCnt:%d,startTick:%d,endTick:%d\n", __func__,receivedCnt,startTick,osalTimeGet());
    return -1;
}

/***************************************************************************************
* Function:     simu_constMatchProc
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int simu_constMatchProc(tSimuCmdParaInfo *pstSimuCmdParaInfo)
{
    #define WAIT_TICKS_ONCE (100)
    
    tSimuConstMatch *pstSimuConstMatch = &pstSimuCmdParaInfo->cmdPara.stSimuConstMatch;
    u32 waitLoop = (pstSimuConstMatch->waitTime/TX_TIMER_PERIODIC)/ WAIT_TICKS_ONCE;
    waitLoop++;
    u32 len = 0;
    u32 index = 0;
    
    for (index = 0; index < gstSimuConstInfo.constCount; index++)
    {
        if (0 == strcmp(pstSimuConstMatch->constName,gstSimuConstInfo.constName[index]))
            break;
    }

    if (index >= gstSimuConstInfo.constCount)
    {
        plLog(ERR, "%s can not find const:%s info\n", __func__,pstSimuConstMatch->constName);
        return -1;
    }
    
    //pstSimuCmdParaInfo->pdata,pstSimuCmdParaInfo->length
    if (pstSimuCmdParaInfo->length != gstSimuConstInfo.constSize[index])
    {
        plLog(WARN, "%s const:%s length:%d!=%d is error\n", __func__,pstSimuConstMatch->constName,pstSimuCmdParaInfo->length, gstSimuConstInfo.constSize[index]);
    }
    
    while(waitLoop--)
    {
        if (0 == (len = memcmp((void*)gstSimuConstInfo.constAddr[index],(u8*)pstSimuCmdParaInfo->pdata,pstSimuCmdParaInfo->length)))
        {
            return 0;
        }
        osalTaskSleep(WAIT_TICKS_ONCE);
    }

    return -1;
    
}
/*
int simu_constMatchProc(tSimuCmdParaInfo *pstSimuCmdParaInfo)
{
    #define WAIT_TICKS_ONCE (100)
    tSimuConstMatch *pstSimuConstMatch = &pstSimuCmdParaInfo->cmdPara.stSimuConstMatch;
    u8* pConstMatch = NULL;
    u32 waitLoop = (pstSimuConstMatch->waitTime/TX_TIMER_PERIODIC)/ WAIT_TICKS_ONCE;
    waitLoop++;
    u32 len = 0;
#ifdef SIMU_EXAMPLE_ENABLE
    if (0 == strcmp("gstMeasItem", pstSimuConstMatch->constName))
    {
        //match check 
        pConstMatch = (u8*)&gstMeasItem;
    }

    if (0 == strcmp("gstvalueSet_stub", pstSimuConstMatch->constName))
    {
        //match check 
        pConstMatch = (u8*)&gstvalueSet_stub;
    }
#endif


    if (0 == strcmp("graph", pstSimuConstMatch->constName))
    {
        //match check
        extern u16 graph[32][32];
        pConstMatch = (u8*)graph;
    }

    if (0 == strcmp("test_result", pstSimuConstMatch->constName))
    {
        //match gtest case result
        extern BOOL case_result;
        pConstMatch =(u8*) &case_result;
    }
    if (0 == strcmp("RoutingTableEntry", pstSimuConstMatch->constName))
    {
        pConstMatch = test_router_get_addr("RoutingTableEntry");
    }

    if (!pConstMatch)
    {
        plLog(WARN,"%s can not find const:%s match \n", __func__,pstSimuConstMatch->constName);
        return -1;
    }
    

    while(waitLoop--)
    {
        osalTaskSleep(WAIT_TICKS_ONCE);
        if (0 == (len = memcmp(pConstMatch,(u8*)pstSimuCmdParaInfo->pdata,pstSimuCmdParaInfo->length)))
        {
            return 0;
        }
    }

    return -1;
    
}

*/

/***************************************************************************************
* Function:     clearPenddingMsg
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void clearPenddingMsg()
{
    int status;
    msg_head_struct_t msg = { 0 };
    
    while(1)
    {
        //osalQueueReceive
        status = osalQueueAccept(&simuMsgQ, &msg);
        if (status != TX_SUCCESS)
        {
            plLog(INF,"%s clear success \n", __func__);
            return;
        }

        plLog(INF,"%s release msg \n", __func__);

        /*needs decide to free the msgBody block   */
        if (msg.msgBody)
        {
#ifdef MEMORY_POOL_USED
                SYS_MEM_DEALLOC((void *)msg.msgBody);
#else
                status = osalBlockPutApi((void *)msg.msgBody,__func__,__LINE__);
                if(TX_SUCCESS == status)
                {
                    plLog(INF, "%s Free msgBody OK",__func__);
                    msg.msgBody = TX_NULL;
                }
                else
                {
                    plLog(ERR, "%s Free msgBody error status:%u", __func__,status);
                }
#endif        
        
        }
    }

}

/***************************************************************************************
* Function:     simu_doCase
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int simu_doCase(char *pCasePatch)
{
    msg_head_struct_t msg = { 0 };
    u32 cmdIdx = 0;
    u32 simuMsgCnt = 0;
    tSimuCmdParaInfo *pstSimuCmdParaInfo = NULL;
    u8 failEndFlag = 0;
    int result = 0;
    
    plLog(INF, "simu_doCase:%s", pCasePatch);
    
    result = simu_parsCaseCfgFile(pCasePatch);  //parse test case file and save cfg info into gastSimuCmdPara array
    if (-1 == result)
    {
        plLog(ERR, "call simu_parsCaseCfgFile fail \n");
        return -1;
    }

    for (cmdIdx = 0; cmdIdx < gulSimuCmdParaCnt; cmdIdx++)
    {
        pstSimuCmdParaInfo = &gastSimuCmdPara[cmdIdx];

        plLog(INF, "do cmd[%d of %d]:%d \n", cmdIdx,gulSimuCmdParaCnt,pstSimuCmdParaInfo->cmdType);

        switch(pstSimuCmdParaInfo->cmdType)
        {
            case CMD_TASK_CMD_PROC:
            {
                result = simu_TaskCmdProc(&pstSimuCmdParaInfo->cmdPara.stSimuTaskCmd);
                if (-1 == result)
                {
                    plLog(ERR, "task cmd execution failed, no further steps will be taken\n");
                    return -1;
                }
            }break;
            
            case CMD_CALL_FUNC_PROC:
            {
                simu_callFuncProc(pstSimuCmdParaInfo->cmdPara.stSimuCallFunc.funcName);
            }break;
            
            case CMD_CONST_INIT:
            {
                simu_constInitProc(pstSimuCmdParaInfo);
            }break;

            case CMD_SEND_MSG:
            {
                simu_sendMsgProc(pstSimuCmdParaInfo);
                //set null
                pstSimuCmdParaInfo->pdata = NULL;
            }break;
            case CMD_RECEIVE_MSG:
            {
                
                result = simu_receiveMsgProc(pstSimuCmdParaInfo);

                //clearPenddingMsg();

                //move to next cmd info
                cmdIdx += (pstSimuCmdParaInfo->cmdPara.stSimuReveiveMsg.msgCnt - 1);
                if (-1 == result)
                {
                    //plLog(ERR, "%s receive msg:%d is error\n",__func__, pstSimuCmdParaInfo->cmdPara.stSimuReveiveMsg.msgId);                  
                    plLog(ERR, "%s receive msg:%s is error\n",__func__, msgID_STR[pstSimuCmdParaInfo->cmdPara.stSimuReveiveMsg.msgId]);

                    if (0 == pstSimuCmdParaInfo->cmdPara.stSimuReveiveMsg.failContinue)
                    {
                        //Case execution failed, no further steps will be taken
                        plLog(ERR, "Case execution failed, no further steps will be taken\n");
                        return -1;
                    }
                }
                
            }break;
            case CMD_CONST_MATCH:
            {
                result = simu_constMatchProc(pstSimuCmdParaInfo);
                if (-1 == result)
                {
                    plLog(ERR, "match const:%s is error\n", pstSimuCmdParaInfo->cmdPara.stSimuConstMatch.constName);

                    if (0 == pstSimuCmdParaInfo->cmdPara.stSimuConstMatch.failContinue)
                    {
                        //Case execution failed, no further steps will be taken
                        plLog(ERR, "match Case execution failed, no further steps will be taken\n");
                        return -1;
                    }
                }
                else 
                    plLog(INF, "match const:%s is OK\n", pstSimuCmdParaInfo->cmdPara.stSimuConstMatch.constName);
            }break;
            default:
            {

            }break;
        }
    }
    return 0;
}

/***************************************************************************************
* Function:     releaseSimuCmdMemory
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void releaseSimuCmdMemory()
{
    u32 cmdIdx = 0;
    tSimuCmdParaInfo *pstSimuCmdParaInfo = NULL;
    int status;
    
    for (cmdIdx = 0; cmdIdx < gulSimuCmdParaCnt; cmdIdx++)
    {
        pstSimuCmdParaInfo = &gastSimuCmdPara[cmdIdx];

        if (CMD_SEND_MSG == pstSimuCmdParaInfo->cmdType)
        {
            for (int i = 0; i < MAX_MALLOC_MEM_CNT; i++)
            {
                if (pstSimuCmdParaInfo->cmdPara.stSimuSendMsg.pMemory[i] != 0)
                {
                    if (TYPE_LINE_MEMORY == pstSimuCmdParaInfo->cmdPara.stSimuSendMsg.memoryType[i])
                    {
                        //free((void*)pstSimuCmdParaInfo->cmdPara.stSimuSendMsg.pMemory[i]);
                        //TODO: currently for SDU payload.
                        osalBlockPutApi((void*)pstSimuCmdParaInfo->cmdPara.stSimuSendMsg.pMemory[i],__func__,__LINE__);  //add by dengyiyun ,only for SDU payload
                    }
                    else if (TYPE_LINK_MEMORY == pstSimuCmdParaInfo->cmdPara.stSimuSendMsg.memoryType[i])
                    {
                        void *deAllocPtr = (void*)pstSimuCmdParaInfo->cmdPara.stSimuSendMsg.pMemory[i];
                        SYS_LOCAL_MEM_DEALLOC_UL_BLK_LOCK(deAllocPtr);
                    }
                }
            }
            
        
            if (pstSimuCmdParaInfo->pdata)
            {
                #ifdef MEMORY_POOL_USED
                    SYS_MEM_DEALLOC((void *)pstSimuCmdParaInfo->pdata);
                #else
                    status = osalBlockPutApi((void *)pstSimuCmdParaInfo->pdata,__func__,__LINE__);
                    if(TX_SUCCESS == status)
                    {
                        plLog(TRC, "%s Free msgBody",__func__);
                        //plLog(INF, "%s Free msgBody",__func__);
                    }
                    else
                    {
                        plLog(ERR, "%s Free msgBody status:%u", __func__,status);
                    }
                #endif        
            }
            else
            {
                //the target task release memory
                //plLog(INF, "%s send cmd[%d] body  null",__func__,cmdIdx);
            }
        }
        else
        {
            /***************added by zenglingyun by 2024/10/24: start********************/

            for (int i = 0; i < MAX_MALLOC_MEM_CNT; i++)
            {
                if (0 != pstSimuCmdParaInfo->pMemory[i])
                {
                    if (TYPE_LINE_MEMORY == pstSimuCmdParaInfo->memoryType[i])
                    {
                        //free((void*)pstSimuCmdParaInfo->cmdPara.stSimuSendMsg.pMemory[i]);
                        //TODO: currently for SDU payload.
                        osalBlockPutApi((void*)pstSimuCmdParaInfo->pMemory[i],__func__,__LINE__);  //add by dengyiyun ,only for SDU payload
                    }
                    else if (TYPE_LINK_MEMORY == pstSimuCmdParaInfo->memoryType[i])
                    {
                        void *deAllocPtr = (void*)pstSimuCmdParaInfo->pMemory[i];
                        SYS_LOCAL_MEM_DEALLOC_UL_BLK_LOCK(deAllocPtr);
                    }
                }
            }
            /***************added by zenglingyun by 2024/10/24: end********************/
            if (pstSimuCmdParaInfo->pdata != NULL)
            {
                free(pstSimuCmdParaInfo->pdata);
            }
            
        }
    }

    memset(gastSimuCmdPara,0x0,sizeof(gastSimuCmdPara));
    gulSimuCmdParaCnt = 0;
}


/***************************************************************************************
* Function:     get_timeStr
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void get_timeStr(char *timeBuffer,u32 size)
{
#ifdef WIN32
    SYSTEMTIME time;
    GetLocalTime(&time);
    snprintf(timeBuffer, size - 1, "_%04d_%02d_%02d_%02d_%02d_%02d", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
#else
    snprintf(timeBuffer, size - 1, "no_date");
#endif
}

/***************************************************************************************
* Function:     print_currTime
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void print_currTime()
{
#ifdef WIN32
    SYSTEMTIME time;
    GetLocalTime(&time);

    plLog(INF, "_%04d_%02d_%02d_%02d_%02d_%02d", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
#endif
}

/***************************************************************************************
* Function:     set_traceLogFile
*
* Parameters:  
*               
*               
*
*               
*               
*
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int set_traceLogFile(char *caseName)
{
    char name[128] = {0};
    char *p_str = NULL;
    char *filePath = gacLogfilePath;

    if (strlen(gacLogfilePath))
    {
        strcpy(gacLogfilePathOld,gacLogfilePath);
    }
    memset(gacLogfilePath,0x0,LOG_FILE_PATH_BUFFER_LEN);
    
    strcpy(name,caseName);
    strcpy(filePath,"../../case/log/");
    if (p_str = strstr(name,"."))
    {
        *p_str = '\0';
    }
    strcpy(&filePath[strlen(filePath)],name);
    get_timeStr(&filePath[strlen(filePath)],256 - strlen(filePath));

    //strcpy(&filePath[strlen(filePath)],".log");

    plLog(INF, "trace log name:%s \n",filePath);

    gulLogFileCtrlFlag = 1;

    osalTaskSleep(100);
            
    return 0;
}
/***************************************************************************************
* Function:     simu_logFileCtrl
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void simu_logFileCtrl(u32 openFlag)
{
    int result = 0;
    char newLogfileName[LOG_FILE_PATH_BUFFER_LEN] = {0};
    char *filePathStr = NULL;
    
    if (gpSimuTraceFile)
    {
        plLog(INF, "%s close last case log file\n",__func__);
        
        fflush(gpSimuTraceFile);
        
        fclose(gpSimuTraceFile);
        gpSimuTraceFile = NULL;

        filePathStr = (0 == openFlag)?(gacLogfilePath):(gacLogfilePathOld);
        if (strlen(filePathStr))
        {
            strcpy(newLogfileName,filePathStr);
            if (-1 == glLastCaseResult)
            {
                strcpy(&newLogfileName[strlen(newLogfileName)],"_fail.log");
            }
            else
            {
                strcpy(&newLogfileName[strlen(newLogfileName)],"_succ.log");
            }

            #ifdef WIN32
            result = rename(filePathStr,newLogfileName);
            #else
                /*
       //vitis compile link error. 
    c:/xilinx/vitis/2021.1/gnu/armr5/nt/gcc-arm-none-eabi/x86_64-oesdk-mingw32/usr/bin/arm-xilinx-eabi/../../libexec/arm-xilinx-eabi/gcc/arm-xilinx-eabi/10.2.0/real-ld.exe: C:/Xilinx/Vitis/2021.1/gnu/armr5/nt/gcc-arm-none-eabi/bin//../armrm-xilinx-eabi/usr/lib/thumb/v7+fp/hard\libc.a(lib_a-unlinkr.o): in function `_unlink_r':(.text+0x12): undefined reference to `_unlink'
    c:/xilinx/vitis/2021.1/gnu/armr5/nt/gcc-arm-none-eabi/x86_64-oesdk-mingw32/usr/bin/arm-xilinx-eabi/../../libexec/arm-xilinx-eabi/gcc/arm-xilinx-eabi/10.2.0/real-ld.exe: C:/Xilinx/Vitis/2021.1/gnu/armr5/nt/gcc-arm-none-eabi/bin//../armrm-xilinx-eabi/usr/lib/thumb/v7+fp/hard\libc.a(lib_a-linkr.o): in function `_link_r':(.text+0x18): undefined reference to `_link'
    */
    
            #endif
            plLog(INF, "%s rename:%s,To:%s,result:%d\n",__func__,filePathStr,newLogfileName,result);
        }
        
    }

    if (0 == openFlag)
        return;

    gpSimuTraceFile = fopen(gacLogfilePath, "w");
    
    if (NULL == gpSimuTraceFile)
    {
        plLog(INF, "%s simu_openLogFile fail filePatch:%s\n",__func__,gacLogfilePath);
        return;
    }

    plLog(INF, "%s simu_openLogFile succ filePatch:%s\n",__func__,gacLogfilePath);
    return;
}
/***************************************************************************************
* Function:     parsCasePara
*
* Parameters:  
*               
*
*               
*               
*
*               
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void parsCasePara()
{
    FILE *file = NULL;
    char buffer[512] = { 0 };
    char* pcDataPars = NULL;
    char *pCurrPart = NULL;
    char *pcEnd = NULL;
    char* pcDataCurr = NULL;
    char *pcDataComment = NULL;
    int findFlag = 0;

    file = fopen("../../case/useCase_list.run", "r");

    if (!file)
    {
        plLog(ERR, "%s simu_loadTaskIdInfo error\n",__func__);
        return;
    }
    
    while (pcDataCurr = fgets(buffer, 512, file))
    {
        pcDataComment = strstr(pcDataCurr, "//");
        //get para str
        pcDataPars = strstr(pcDataCurr, "CasePara:");
        if (pcDataComment && pcDataPars && pcDataComment < pcDataPars)
        {
            continue;
        }   

        if (!pcDataPars)
        {
            continue;
        }

        pCurrPart = pcDataPars + strlen("CasePara:");
        
        pcDataPars = strstr(pCurrPart, ",");
        *pcDataPars = '\0';
        deleteChar(pCurrPart, ' ', '\t', '\n');
        glCaseFailContinueFlag = strtol(pCurrPart, &pcEnd, 0);
        pCurrPart = pcDataPars + strlen(",");

        glCaseFininsedExitFlag = strtol(pCurrPart, &pcEnd, 0);

        findFlag = 1;
        break;
        
    }

    fclose(file);

    if (0 == findFlag)
    {
        plLog(ERR, "%s can not find case para ,use default value\n",__func__);
    }
}

/***************************************************************************************
* Function:     SimuTaskEntry
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void SimuTaskEntry(ul32 taskInPara)
{
    FILE* file = NULL;
    FILE* resultFile = NULL;
    char buffer[512] = { 0 };
    char* pcDataPars = NULL;
    char* pcDataCurr = NULL;
    char *pcDataComment = NULL;
    char filePatchBuff[128] = { 0 };
    int result = 0;
    u32 caseCnt = 0;
    u32 waitExitCnt = 0;
    u16 totalCnt = 0;
    u16 succCnt = 0;
    u16 failCnt = 0;

    simu_constInfo_Init();

    if ( -1 == simu_loadTaskIdInfo("../../include/ps_sw_config.h"))
    {
        plLog(ERR, "simu_loadTaskIdInfo error\n");
        return;
    }
    
    if ( -1 == simu_loadMsgIdInfo("../../module/l1c/inc/psinterface.h"))
    {
        plLog(ERR, "simu_loadMsgIdInfo error\n");
        return;
    }

    parsCasePara();

    plLog(INF, "glCaseFailContinueFlag:%d,glCaseFininsedExitFlag:%d\n",glCaseFailContinueFlag,glCaseFininsedExitFlag);

    file = fopen("../../case/useCase_list.run", "r");
    if (!file)
    {
        //open file fail
        plLog(ERR, "open useCase_list.run error\n");
        
        goto caseEnd;
    }

    resultFile = fopen("../../case/useCase.result", "w");
    if (!file)
    {
        //open file fail
        plLog(ERR, "open useCase.resultn error\n");
        
        goto caseEnd;
    }

#ifdef SIMU_PRESS_TEST
fclose(file);
for (int i = 0; i < 20; i++)
{
    file = fopen("../../case/useCase_list.run", "r");
    if (!file)
    {
        //open file fail
        plLog(ERR, "open useCase_list.run error\n");
        
        goto caseEnd;
    }
#endif  


    gulSimuRunningFlag = 1;
    gulLogFileCtrlFlag = 0;
    //configure test_switch  for running simlulated TASK.
    test_switch = true;
    while (pcDataCurr = fgets(buffer, 512, file))
    {
        pcDataComment = strstr(pcDataCurr, "//");
        pcDataPars = strstr(pcDataCurr, "case:");
        if (pcDataComment && pcDataPars && pcDataComment < pcDataPars)
        {
            continue;
        }   

        if (!pcDataPars)
        {
            continue;
        }

        totalCnt++;
        
        if (-1 == glLastCaseResult && 0 == glCaseFailContinueFlag)
        {
            continue;
        }
        
        pcDataCurr = pcDataPars + strlen("case:");
        pcDataPars = strstr(pcDataCurr, "//");
        if (pcDataPars)
        *pcDataPars = '\0';
        deleteChar(pcDataCurr, ' ', '\t', '\n');
        set_traceLogFile(pcDataCurr);

        memset(filePatchBuff,0x0,128);
        strcpy(filePatchBuff,"../../case/");
        strcpy(&filePatchBuff[strlen(filePatchBuff)],pcDataCurr);

        caseCnt++;

        clearPenddingMsg();

        //fprintf(resultFile, "[%4u]case:%+30s    is running,  tick:%ul\r\n", caseCnt,pcDataCurr,osalTimeGet());
        fprintf(resultFile, "[%4u]case:%+30s    beginTick:%ul    ", caseCnt,pcDataCurr,osalTimeGet());
        fflush(resultFile);
        glLastCaseResult = result = simu_doCase(filePatchBuff);
        
        releaseSimuCmdMemory();

        if (-1 == result)
        {
            //fprintf(resultFile, "[%4u]case:%+30s    result:%s  tick:%ul\r\n", caseCnt,pcDataCurr,"fail",osalTimeGet());
            fprintf(resultFile, "endTick:%ul    result:%s\r\n", osalTimeGet(),"fail");
        }
        else
        {
            //fprintf(resultFile, "[%4u]case:%+30s    result:%s  tick:%ul\r\n", caseCnt,pcDataCurr,"succ",osalTimeGet());
            fprintf(resultFile, "endTick:%ul    result:%s\r\n", osalTimeGet(),"succ");
        }
            

        fflush(resultFile);
        
        if ( -1 == result)
        {
            failCnt++;
            
            plLog(ERR, "<<<<<<<<<<<-------------case:%s fail........>>>>>>>>\n",pcDataCurr);
            /*
            if (0 == glCaseFailContinueFlag)
            {
                goto caseEnd;
            }
            */
            
        }
        else
        {
            succCnt++;
            plLog(INF, "<<<<<<<<<<<-------------case:%s succ........>>>>>>>>\n",pcDataCurr);
        }
        
    }
    
    gulLogFileCtrlFlag = 2;
    
    gulSimuRunningFlag = 0;

    osalTaskSleep(200);
    
#ifdef SIMU_PRESS_TEST  
    fclose(file);
    file = NULL;

}
#endif
caseEnd:
    //when case running finished, then disable test_switch. 
#ifndef GTEST
    test_switch = false;
#endif
    gulSimuRunningFlag = 0;
    gulLogFileCtrlFlag = 2;

    clearPenddingMsg();
    if (file)
        fclose(file);

    fprintf(resultFile, "\n\n\ntotalCnt:%d\r\n", totalCnt);
    fprintf(resultFile, "runCnt:%d\r\n", failCnt + succCnt);
    fprintf(resultFile, "succCnt:%d\r\n", succCnt);
    fprintf(resultFile, "failCnt:%d\r\n",  failCnt);
    
    if (resultFile)
        fclose(resultFile);
    while(1)
    {
        if (caseCnt > 0)
        {
            plLog(INF, "case finished runCnt:%d,succCnt:%d,failCnt:%d........currTick:%d....\n",failCnt + succCnt,succCnt,failCnt,osalTimeGet());
        }
        //print_currTime();
        osalTaskSleep(500);
        //plLog(INF, "-------------\n");
        //print_currTime();

        if (waitExitCnt++ >=4)
        {
            if (glCaseFininsedExitFlag)
            {
                exit(failCnt);
            }
        }
            
        
    }

}

void simu_task_sleep(u32 sleep_in_ms)
{
    osalTaskSleep(sleep_in_ms);
}

#ifdef SIMU_EXAMPLE_ENABLE

/***************************************************************************************
* Function:     init_RxNwJoinInReqMsg
*
* Parameters:  
*
*               
*               
*
*               
*               
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void init_RxNwJoinInReqMsg(simu_RX_NW_JOIN_IN_NW_REQUEST_RX_MSG_S *pstRxNwJoinInReqMsg)
{
    memset(pstRxNwJoinInReqMsg,0x0,sizeof(simu_RX_NW_JOIN_IN_NW_REQUEST_RX_MSG_S));
    
    pstRxNwJoinInReqMsg->tempfatherNodeId = 9;
    pstRxNwJoinInReqMsg->neighbor_num = 0xf;

    pstRxNwJoinInReqMsg->meas[1][0].item.snr = -3;

    pstRxNwJoinInReqMsg->meas[1][2].node_id = 5;
    pstRxNwJoinInReqMsg->meas[1][2].item.cqi = -6;
}

/***************************************************************************************
* Function:     SimuStub_TaskEntry
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void SimuStub_TaskEntry(ul32 taskInPara)
{
    void *pmsg = NULL;
    simu_RX_NW_JOIN_IN_NW_REQUEST_RX_MSG_S stRxNwJoinInReqMsg = {0};
    u32 struLen = sizeof(simu_RX_NW_JOIN_IN_NW_REQUEST_RX_MSG_S);

    init_RxNwJoinInReqMsg(&stRxNwJoinInReqMsg);

    gstMeasItem.rssi = 0xff;
    gstMeasItem.snr = -2;
    gstMeasItem.cqi = -3;

    
    while(1)
    {
        
        //print_currTime();
        osalTaskSleep(100);
        //print_currTime();

        if (0 == gulSimuRunningFlag)
        {
            continue;
        }
        
        pmsg = NULL;
		if(TX_SUCCESS == osalBlockGetApi((void**)&pmsg, MSG_BLOCK, struLen, 0, __func__, __LINE__))
        {
            memcpy(pmsg,&stRxNwJoinInReqMsg,struLen);
            ps_SendMsg(L1C_TASK_ID, RX_NW_BEACON_RX_IND, APP_TASK_ID, (u32 *)pmsg, struLen);

            //body is null
            //ps_SendMsg(L1C_TASK_ID, RX_NW_BEACON_RX_IND, APP_TASK_ID, NULL, 0);
        }
        else
        {
            plLog(INF, "%s msg malloc is error 000000\n",__func__);
        }

        pmsg = NULL;
		if(TX_SUCCESS == osalBlockGetApi((void**)&pmsg, MSG_BLOCK, 2, 0, __func__, __LINE__))
        {
            *((u8*)pmsg) = 0xaa;
            *((u8*)pmsg+1) = 32;
            
            ps_SendMsg(L1C_TASK_ID, RX_NW_RANDOM_ACCESS_RESPONSE_RX_IND, APP_TASK_ID, (u32 *)pmsg, 2);
        }
        else
        {
            plLog(INF, "%s msg malloc is error 1111\n",__func__);
        }
    }
}
#endif

#endif



