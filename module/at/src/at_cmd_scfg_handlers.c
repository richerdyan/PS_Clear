/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "at_common.h"
#include "sys_common.h"
#include "pl_log.h"
#include "nw_access.h"
#include "l1_interface.h"

#undef  THIS_MODULE
#define THIS_MODULE           MODULE_AT


extern tAT_Scfg_Params_Def AT_scfgParams_Table[AT_CMD_SCFG_CODE_MAX];
extern tAT_Scfg_Command_Def AT_scfgCommand_Table[AT_CMD_SCFG_CODE_MAX];
extern void hexcopy(u8* dest, u8* src, u32 length);
extern char* AT_get_int(char* str, int* val);
extern char * AT_get_int_vld(char *str, int *val, int *vld);
extern u8 AT_judge_isDefault(char* str);
extern char* AT_get_str(char* str, char* param);

#define MAX_NETWORKSZIE         (32)
#define MIN_NETWORKSZIE         (2)
#define NETWORKSIZE_DEFAULT     (32)
#define MAX_NETWORK_ID          (255)
#define NETWORKID_DEFAULT       (0)
#define NODEID_DEFAULT          (1)
#define GAPTYPE_DEFAULT         (2)
#define MAX_MCS                 (28)
#define MIN_MCS                 (0)
#define MCS_DEFAULT             (20)
#define MAX_TM                  (2)
#define MIN_TM                  (0)
#define TM_DEFAULT              (1)
#define AGCREFLEVEL_DEFAULT     (0)
#define MAX_AGCREFLEVEL         (3)
#define MIN_AGCREFLEVEL         (0)
/*****************************************************************************
*  Function:   get parameters of networkSize subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of networkSize subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_networkSize(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_networkSize];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"networkSize",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"networkSize",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams = AT_get_int(pParams,(int*)&intPara);

        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = NETWORKSIZE_DEFAULT;
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= MIN_NETWORKSZIE && intPara <= MAX_NETWORKSZIE)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }

    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of nodeID subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of nodeID subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_nodeID(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_nodeID];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"nodeID",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"nodeID",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams = AT_get_int(pParams,(int*)&intPara);

        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = NODEID_DEFAULT;
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 1 && intPara <= MAX_NODE_NUM)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of networkID subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of networkID subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_networkID(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_networkID];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"networkID",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"networkID",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = NETWORKID_DEFAULT;
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 0 && intPara <= MAX_NETWORK_ID)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of gapType subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of gapType subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_gapType(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_gapType];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"gapType",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"gapType",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = GAPTYPE_DEFAULT;
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 1 && intPara <= 3)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of bandwidth subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of bandwidth subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_bandwidth(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_bandwidth];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"bandwidth",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"bandwidth",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 2;  //20Mhz
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 0 && intPara <= 2)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}


/*****************************************************************************
*  Function:   get parameters of macAddr subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of macAddr subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
u8 isMacAddrValid(char *pMacAddr);
char* AT_Handle_scfg_macAddr(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_macAddr];
    u8    isDefault;
    char  macAddr[20] = {0};
    *paramVld      = 1;

    //"macAddr",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"macAddr",<value>
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_str(pParams, macAddr);
        if(isDefault){
            //pAT_Scfg_Params_Def->commandParams[0] = 2;  //
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if(isMacAddrValid(macAddr)){
            hexcopy((u8*)pAT_Scfg_Params_Def->commandParams, (u8*)macAddr, 12);
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

u8 isMacAddrValid(char *pMacAddr)
{
    u8 i;
    u8 valid = 1;
    int len;
    char *p = pMacAddr;
    len = strlen(p);
    if (len != 12) {
        valid = 0;
    }
    else {
        for (i = 0; i < 12; i++) {
            if ((toupper(*p) >= '0' && toupper(*p) <= '9') || (toupper(*p) >= 'A' && toupper(*p) <= 'F')) {
                p++;
            }
            else {
                valid = 0;
                break;
            }
        }
    }
    return valid;
}

/*****************************************************************************
*  Function:   get parameters of rfPowerAtten subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of rfPowerAtten subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_rfPowerAtten(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_rfPowerAtten];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"rfPowerAtten",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"rfPowerAtten",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 0;  //0dB
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 0 && intPara <= 359)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of rfFreq subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of rfFreq subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_rfFreq(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_rfFreq];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"rfFreq",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"rfFreq",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 1000000;  //1GHz
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 300000 && intPara <= 6000000)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of mcs subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of mcs subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_mcs(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_mcs];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"mcs",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"mcs",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = MCS_DEFAULT;  //20
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= MIN_MCS && intPara <= MAX_MCS)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of tm subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of tm subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_tm(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_tm];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"tm",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"tm",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = TM_DEFAULT;  //TM1
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= MIN_TM && intPara <= MAX_TM)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of antenna subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of antenna subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_antenna(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_antenna];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"antenna",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal  = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"antenna",<value1>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);

        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 1;  //transmit antenna0 open, transmit antenna1 close
        }else if((intPara >= 0 && intPara <= 3)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
        }else{
            *paramVld  = 0;
        }

        //"antenna",<value1>,<value2>
        if(((*paramVld) == 1) && pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);

            if(isDefault){
                pAT_Scfg_Params_Def->commandParams[1] = 3;  //receive antenna0 open, receive antenna1 open
                pAT_Scfg_Params_Def->subCommandVal = 1;
                pAT_Scfg_Params_Def->subCommandType = 0;
            }else if((intPara >= 0 && intPara <= 3)){
                pAT_Scfg_Params_Def->commandParams[1] = intPara;
                pAT_Scfg_Params_Def->subCommandVal  = 1;
                pAT_Scfg_Params_Def->subCommandType = 0;
            }else{
                *paramVld  = 0;
            }
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of agcRefLevel subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of agcRefLevel subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_agcRefLevel(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_agcRefLevel];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"agcRefLevel",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"agcRefLevel",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = AGCREFLEVEL_DEFAULT;  //0
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= MIN_AGCREFLEVEL && intPara <= MAX_AGCREFLEVEL)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of psLogLevel subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of psLogLevel subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_psLogLevel(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_psLogLevel];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"psLogLevel",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal  = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"psLogLevel",<value1>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);

        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = MODULE_MAX;  //set all ps module log level
        }else if((intPara >= 1 && intPara <= MODULE_MAX)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
        }else{
            *paramVld  = 0;
        }

        //"psLogLevel",<value1>,<value2>
        if(((*paramVld) == 1) && pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);

            if(isDefault){
                pAT_Scfg_Params_Def->commandParams[1] = 0;  //set all ps module log level to off
                pAT_Scfg_Params_Def->subCommandVal = 1;
                pAT_Scfg_Params_Def->subCommandType = 0;
            }else if((intPara >= 0 && intPara <= TRC)){
                pAT_Scfg_Params_Def->commandParams[1] = intPara;
                pAT_Scfg_Params_Def->subCommandVal  = 1;
                pAT_Scfg_Params_Def->subCommandType = 0;
            }else{
                *paramVld  = 0;
            }
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of dspLogLevel subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of dspLogLevel subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_dspLogLevel(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_dspLogLevel];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"dspLogLevel",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal  = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"dspLogLevel",<value1>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);

        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = DSP_MODULE_LAST;  //set all dsp module log level
        }else if((intPara >= DSP_MODULE_GLMOD && intPara <= DSP_MODULE_LAST)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
        }else{
            *paramVld  = 0;
        }

        //"dspLogLevel",<value1>,<value2>
        if(((*paramVld) == 1) && pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);

            if(isDefault){
                pAT_Scfg_Params_Def->commandParams[1] = 0;  //set all dsp module log level to off
                pAT_Scfg_Params_Def->subCommandVal = 1;
                pAT_Scfg_Params_Def->subCommandType = 0;
            }else if((intPara >= 0 && intPara <= DSP_LogLevelLast)){
                pAT_Scfg_Params_Def->commandParams[1] = intPara;
                pAT_Scfg_Params_Def->subCommandVal  = 1;
                pAT_Scfg_Params_Def->subCommandType = 0;
            }else{
                *paramVld  = 0;
            }
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of dspPrivateCfg subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of dspPrivateCfg subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_dspPrivateCfg(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_dspPrivateCfg];
    u32   intPara;
    u8    paramCnt = 0;
    u8    isDefault;
    int   intVal = 0;
    *paramVld      = 1;

    //"dspPrivateCfg",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal  = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        while((paramCnt < 8) && (pParams != NULL)){
            //get <value_paramCnt>
            isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int_vld(pParams,(int*)&intPara,&intVal);

            if(isDefault){
                pAT_Scfg_Params_Def->commandParams[paramCnt] = 0;
            }else if(intVal == 1){                        // int is valid 
                pAT_Scfg_Params_Def->commandParams[paramCnt] = intPara;
            }else{
                *paramVld  = 0;
                break;
            }
            paramCnt++;
        }

        if(paramCnt == 8){   //all 8 parameters are valid
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else {
            *paramVld = 0;
        }

    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of rbResourceCfg subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of rbResourceCfg subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
//bw|Nrb|Nvrb_local|Ngap1|Nvrb1_distribute|Ngap2|Nvrb2_distribute;
const u8 rbAllocationPara[3][7] = { {0,25,25,12,24,0,0},
                                    {1,50,50,27,46,9,36},
                                    {2,100,100,48,96,16,96} };
char* AT_Handle_scfg_rbResourceCfg(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_rbResourceCfg];
    u32   intPara;
    //u8    isDefault;
    u8    bw;
    u8    NvrbIdx1;
    u8    Nvrb1;
    int   intVal = 0;
    *paramVld      = 1;

    //"rbResourceCfg",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal  = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //<value1>: rb allocation type of data with harq feedback
        intPara = 1000;//note: set a invalid value before getting real value from string
        //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);

        if((intPara >= 3 && intPara <= 11 && intPara != 9)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            bw = (intPara % 3);
            NvrbIdx1 = (intPara / 3) * 2;
            Nvrb1 = rbAllocationPara[bw][NvrbIdx1];
        }else{
            *paramVld  = 0;
            return pParams;
        }

        //<value2>: rb start index of harq feedback
        if(pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);
            
            if((intPara >= 0 && intPara < Nvrb1)){  //RB_start_harq < Nrb_local
                pAT_Scfg_Params_Def->commandParams[1] = intPara;
            }else{
                *paramVld  = 0;
                return pParams;
            }
        }else{
            *paramVld  = 0;
            return pParams;
        }


        //<value3>: rb length of harq feedback
        if(pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);

            if((intPara + pAT_Scfg_Params_Def->commandParams[1] <= Nvrb1)){  //value2+value3<=Nvrb
                pAT_Scfg_Params_Def->commandParams[2] = intPara;
            }else{
                *paramVld  = 0;
                return pParams;
            }            
        }else{
            *paramVld  = 0;
            return pParams;
        }
        
        //<value4>: rb index of data with harq feedback
        if(pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);

            if(intPara >= pAT_Scfg_Params_Def->commandParams[1] && 
            intPara < (pAT_Scfg_Params_Def->commandParams[1] + pAT_Scfg_Params_Def->commandParams[2])){
                *paramVld  = 0;
                return pParams;
            }else{
                pAT_Scfg_Params_Def->commandParams[3] = intPara;
            }            
        }else{
            *paramVld  = 0;
            return pParams;
        }


        //<value5>: rb length of data with harq feedback
        if(pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);

            if(pAT_Scfg_Params_Def->commandParams[3] >= pAT_Scfg_Params_Def->commandParams[1] + pAT_Scfg_Params_Def->commandParams[2]){
                if(pAT_Scfg_Params_Def->commandParams[3] + intPara <= Nvrb1){
                    pAT_Scfg_Params_Def->commandParams[4] = intPara;
                }else{
                    *paramVld  = 0;
                    return pParams;
                }
            }else{
                if(intPara + pAT_Scfg_Params_Def->commandParams[3] <= pAT_Scfg_Params_Def->commandParams[1]){
                    pAT_Scfg_Params_Def->commandParams[4] = intPara;
                }else{
                    *paramVld  = 0;
                    return pParams;
                }
            }            
        }else{
            *paramVld  = 0;
            return pParams;
        }


        //<value6>: rb allocation type of data without harq feedback
        if(pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int(pParams,(int*)&intPara);

            if((intPara >= 0 && intPara <= 11 && intPara != 9 && bw == (intPara % 3))){
                pAT_Scfg_Params_Def->commandParams[5] = intPara;
                bw = (intPara % 3);
                NvrbIdx1 = (intPara / 3) * 2;
                if(NvrbIdx1 == 0){
                    NvrbIdx1 = 2;
                }
                Nvrb1 = rbAllocationPara[bw][NvrbIdx1];
            }else{
                *paramVld  = 0;
                return pParams;
            }
        }else{
            *paramVld  = 0;
            return pParams;
        }


        //<value7>: rb start index of data without harq feedback
        if(pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int_vld(pParams,(int*)&intPara,&intVal);
            
            if(pAT_Scfg_Params_Def->commandParams[5] <= 2){    //type0
                if(intVal == 1){    //is interger              
                    pAT_Scfg_Params_Def->commandParams[6] = intPara;
                }else{
                    *paramVld  = 0;
                    return pParams;
                }            
            }else{                                             //type2
                if((intPara >= 0 && intPara < Nvrb1)){  //RB_start < Nvrb
                    pAT_Scfg_Params_Def->commandParams[6] = intPara;
                }else{
                    *paramVld  = 0;
                    return pParams;
                }
            }            
        }else{
            *paramVld  = 0;
            return pParams;
        }

        //<value8>: rb length of harq feedback
        if(pParams){
            intPara = 1000;//note: set a invalid value before getting real value from string
            //isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
            pParams   = AT_get_int_vld(pParams,(int*)&intPara,&intVal);

            if(pAT_Scfg_Params_Def->commandParams[5] <= 2){   //type0
                if(intVal == 1){    //is interger
                    pAT_Scfg_Params_Def->commandParams[7] = intPara;
                }else{
                    *paramVld  = 0;
                    return pParams;
                }
            }else{                                            //type2
                if((intPara + pAT_Scfg_Params_Def->commandParams[6] <= Nvrb1)){  //value2+value3<=Nvrb
                    pAT_Scfg_Params_Def->commandParams[7] = intPara;
                }else{
                    *paramVld  = 0;
                    return pParams;
                }
            }
        }else{
            *paramVld  = 0;
            return pParams;
        }

        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 0;
    }

    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of harqCfg subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of harqCfg subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_harqCfg(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_harqCfg];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"harqCfg",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"harqCfg",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 0;  //0
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 0 && intPara <= 16)){
            pAT_Scfg_Params_Def->commandParams[0] = 4*intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

/*****************************************************************************
*  Function:   get parameters of cipherMode subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of cipherMode subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_cipherMode(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_cipherMode];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"cipherMode",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"cipherMode",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 0;  //0
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 0 && intPara <= 2)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}
#ifndef WIN32

char* AT_Handle_scfg_whiteBoxFlag(char *str, u8 *paramVld)
{
    char *pParams = str;
    // 注意：替换 AT_CMD_SCFG_CODE_whiteBoxFlag 为你实际的枚举值
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_whiteBoxFlag];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;  // 默认参数有效，验证失败后置0

    // 仅支持写功能，无查询(?）逻辑，直接解析数值参数
    // 初始化无效值，防御性编程：若解析失败则触发参数无效
    intPara = 1000;
    // 判断参数是否为默认值（比如AT指令中省略参数/填默认标识）
    isDefault = AT_judge_isDefault(pParams);
    // 从字符串解析整数参数到intPara，并更新指针到下一个子命令位置
    pParams   = AT_get_int(pParams,(int*)&intPara);

    // 处理默认值场景
    if(isDefault){
        // 默认值设为0（可根据你的需求修改，比如改为1）
        pAT_Scfg_Params_Def->commandParams[0] = 0;
        pAT_Scfg_Params_Def->subCommandVal = 1;      // 子命令值有效
        pAT_Scfg_Params_Def->subCommandType = 0;     // 0=设置模式（无查询模式）
    }
    // 验证参数合法性：whiteBoxFlag仅支持0/1（标志位）
    else if((intPara >= 0 && intPara <= 1)){
        // 核心要求：输入值直接赋值给commandParams[0]
        pAT_Scfg_Params_Def->commandParams[0] = intPara;
        pAT_Scfg_Params_Def->subCommandVal  = 1;     // 子命令值有效
        pAT_Scfg_Params_Def->subCommandType = 0;     // 0=设置模式
    }
    // 参数超出0-1范围，标记为无效
    else{
        *paramVld  = 0;
    }

    // 返回下一个子命令的指针（无后续则pParams为NULL）
    return pParams;
}

char* AT_Handle_scfg_rfPlatform(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_rfPlatform];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"rfPlatform",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }  
    }else{
        //"rfPlatform",<value>
        intPara = 1000;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
#if defined(ZYNQ7S) || defined(ZYNQ7035) 
            pAT_Scfg_Params_Def->commandParams[0] = 1;
#else
            pAT_Scfg_Params_Def->commandParams[0] = 0;
#endif
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 0 && intPara < RF_PLATFORM_ZYNQ_MAX)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}

#endif


/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    
*
*
*  Description: 
*
*****************************************************************************/
char* AT_Handle_scfg_nodeBasicCfgSave(char *str, u8 *paramVld)
{

    //delete
    //nw_saveNodeConfigInfo();

    *paramVld = 1;//just for call procedure
    
    return NULL;
}

#ifndef WIN32
/*****************************************************************************
*  Function:   get parameters of Transmission Mode subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of Transmission Mode subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_tmMode(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_tmMode];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"tmMode",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }
    }else{
        //"tmMode",<value>
        intPara = 1;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 1;  //0
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= 0 && intPara <= 1)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}
#endif

#if defined(WDT_ENABLE_SYS) || defined(WDT_ENABLE_RTL)
/*****************************************************************************
*  Function:   get parameters of Transmission Mode subcommand from at+scfg command line
*
*  Parameters: char *str   :start position of prameters of Transmission Mode subcommand
*              u8 *paramVld:pointer to store the validity of parameters
*
*  Returns:    char *:position of next subcommand
*
*
*  Description: called by AT_Handle_SCFG_excute() and parameters strored in
*               AT_scfgParams_Table
*
*****************************************************************************/
char* AT_Handle_scfg_wdtType(char *str, u8 *paramVld)
{
    char *pParams = str;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_wdtType];
    u32   intPara;
    u8    isDefault;
    *paramVld      = 1;

    //"wdtType",?
    if(pParams[0] == '?' && (pParams[1] == ',' || pParams[1] == '\0')){
        pAT_Scfg_Params_Def->subCommandVal = 1;
        pAT_Scfg_Params_Def->subCommandType = 1;
        if(pParams[1] == '\0'){
            pParams = NULL;
        }else{
            pParams += 2;
        }
    }else{
        //"wdtType",<value>
        intPara = 1;//note: set a invalid value before getting real value from string
        isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
        pParams   = AT_get_int(pParams,(int*)&intPara);
        if(isDefault){
            pAT_Scfg_Params_Def->commandParams[0] = 0;
            pAT_Scfg_Params_Def->subCommandVal = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else if((intPara >= WDT_TYPE_MIN && intPara <= WDT_TYPE_MAX)){
            pAT_Scfg_Params_Def->commandParams[0] = intPara;
            pAT_Scfg_Params_Def->subCommandVal  = 1;
            pAT_Scfg_Params_Def->subCommandType = 0;
        }else{
            *paramVld  = 0;
        }
    }
    return pParams;
}
#endif
