/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include <string.h>
#include <stdio.h>
#include "at_common.h"
#include "app_task.h"
#ifndef WIN32
#include "ux_device_cdc_acm.h"
#include "sleep.h"
#include "exception.h"
#include "sd_log_manager.h"
#include "hal_misc_drivers.h"
#include "wdt.h"
#include "pcap.h"
#include "fx_zynq_sd_driver.h"
#endif
#include "at_main.h"
#include "ps_sw_config.h"
#include "psinterface.h"
#include "mac_rlc_common.h"
#include "app_task.h"
#include "l1c_common.h"
#include "cipher.h"
#include "nw_nvm_struc.h"
#include "nw_access.h"
#include "trace.h"
#include "l1_interface.h"
#include "intf_param_infos.h"
#include "at_cmd_subfunc.h"
#ifndef WIN32
#include "app_net_control.h"
#endif

#undef  THIS_MODULE
#define THIS_MODULE           MODULE_AT

#if defined(WDT_ENABLE_SYS) || defined(WDT_ENABLE_RTL)
extern int wdt_type;
#endif

#ifndef WIN32
#if !defined(ZYNQ7S)
#define CRL_APB_BASEADDR      0XFF5E0000U
#define CRL_APB_RESET_CTRL    ((CRL_APB_BASEADDR) + 0X00000218U)
#define CRL_APB_RESET_CTRL_SOFT_RESET_MASK    0X00000010U
void SoftwareReset(void)
{
    u32 RegValue = Xil_In32(CRL_APB_RESET_CTRL);
    Xil_Out32(CRL_APB_RESET_CTRL, RegValue|CRL_APB_RESET_CTRL_SOFT_RESET_MASK);
}
#else

extern int flash_SetExtendedAddressRegister(u32 address);

#ifdef ZYNQ7035
extern int GpioSetPin(int pin, int value);
#endif

#define PSS_RST_CTRL_REG    0xF8000200
#define XSLCR_UNLOCK_ADDR   0xF8000008
#define UNLOCK_KEY          0xDF0D
#define PSS_RST_MASK        0x01

void Reboot_setResetCause(u8 cause)
{
    SlcrUnlock();
    dmb();
    
    u32 RegValue = Xil_In32(SLCR_REBOOT_STATUS_ADDR);
    RegValue = (RegValue&0x00FFFFFF) | (cause<<24);
    Xil_Out32(SLCR_REBOOT_STATUS_ADDR, RegValue);
    
    dmb();
    SlcrLock();
}

void SoftwareReset(void)
{    
    flash_SetExtendedAddressRegister(0); // the extended address register is not clear after reset. TODO: 4byte mode

	Reboot_setResetCause(BOOT_MAGIC_SOFT_RESET);
    
    #ifdef ZYNQ7035
    if (/*WDT_TYPE_RTL*/0 == wdt_type)
    {
        GpioSetPin(MIO_POR, 0);
	    usleep(10);
    }	
    #endif
    
	// workround for old zynq7035 board.
	SlcrUnlock();
    dmb();
    Xil_Out32(PSS_RST_CTRL_REG, PSS_RST_MASK);
}
#endif
#endif


void AT_Handle_interLayerMsg_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_interLayerMsg_other(tAT_Command_Action action);
void AT_activeReport_normalMsg(u16 msgId, void* pMsgBody);
void AT_activeReport_rxAppSduRxInd(u16 msgId, void* pMsgBody);

extern u8 app_configured_end;
extern u8 app_st;
extern u8 global_max_mcs;
#ifdef WIN32
extern u8 atCfgCmdSendAllowed;
#endif
extern uint16_t g_rfPlatform;

#define MIN_SDU_PACKET_LEN     (1)
#define MAX_SDU_PACKET_LEN     (MAX_SDU_SIZE)
#define MAX_RESULT_STRING_LEN  (512)
#define LOOP_COUNT_OF_MOVING_AVERAGE (10)

/* define the table of all at commands */
#define AT_CMD_SCFG_DEF(cmd,paramNum) {AT_CMD_SCFG_CODE_##cmd, #cmd, paramNum,AT_Handle_scfg_##cmd},

const tAT_Scfg_Command_Def AT_scfgCommand_Table[AT_CMD_SCFG_CODE_MAX] = {
#include "at_cmd_scfg_list.h"
};

#undef AT_CMD_SCFG_DEF

tAT_Scfg_Params_Def AT_scfgParams_Table[AT_CMD_SCFG_CODE_MAX] = {0};
u32 dspPrivateReg[8] = {0};
char dsplostreport[32]={0};
/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void hexcopy(u8 *dest, u8 *src, u32 length)
{
    u32 i;

    for (i=0; i< length/2; i++) 
    {
        HEX_TO_DECIMAL(src[i*2]);
        HEX_TO_DECIMAL(src[(i*2)+1]);
        dest[i] = src[i*2]<<4 | src[(i*2)+1] ;
    }
}

/*****************************************************************************
*  Function:   copy all symbols of the src to the dst,and convert int8 in src
*              to 0~F symbols
*  Parameters: ��1��u8 * dest: address of destination memory
*               (2) u8 * src : address of source memory
*              ��3��u32 length: length of u8 in src
*
*  Returns:
*
*  Description:
*
*****************************************************************************/
extern void charcopy(u8 *dest, u8 *src, u32 length)
{
    u32 i;
    char hexChar;

    for (i=0; i< length; i++)
    {
        HEX_TO_CHAR(((src[i]>>4)&0x0F), hexChar);
        dest[2*i] = hexChar;
        HEX_TO_CHAR((src[i] & 0x0F), hexChar);
        dest[2*i+1] = hexChar;
    }
}

/*****************************************************************************
*  Function:   copy partial contents of the src to the dst,and convert int8 in src
*              to 0~F symbols
*  Parameters: ��1��u8 * dest: address of destination memory
*               (2) u8 * src : address of source memory
*              ��3��u32 length: length to copy
*
*  Returns:    u8* ��the start address of the uncopied content in src
*
*  Description:
*
*****************************************************************************/
extern u8* charSegmentCopy(u8 *dest, u8 *src, u32 length)
{
    u32  i = 0;
    char hexChar;
    u8   *pCurrChar = src;

    while(i < length){
        if(src[i]){
            HEX_TO_CHAR((((*pCurrChar)>>4) & 0x0F), hexChar);
            dest[2*i]   = hexChar;
            HEX_TO_CHAR(((*pCurrChar) & 0x0F), hexChar);
            dest[2*i+1] = hexChar;
            pCurrChar++;
            i++;
        }
        else{
            pCurrChar = NULL;
        }
    }
    return pCurrChar;

}
/*****************************************************************************
*  Function:    Search for the required token(delimiter) in the input string(str). 
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern char * AT_find_token(char * str, char *delimiter)
{    
    char *substring = str;

    while(*substring )
    {
        if(*substring  != *delimiter)
        {
            substring++;
            continue;
        }
        else
        {
            substring++;
            return substring;
        }
    }    

    return NULL;

}
/*****************************************************************************
*  Function:   Gets the next parameter as a int
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern char * AT_get_int(char *str, int *val)
{
    //u8 numOfParams = 0;
    int flag0 = 0xff;
    int flag1 = 0xff;
    
    flag0=strncmp(str,"0X",2);
    flag1=strncmp(str,"0x",2);
    if(flag0==0||flag1==0)
    {
        //numOfParams = (u8)sscanf(str, "%x", val);
    	sscanf(str, "%x", val);
    }
    else
    {
        //numOfParams = (u8)sscanf(str, "%d", val);
    	sscanf(str, "%d", val);
    }

    /*
    if(numOfParams > 0){
        return (AT_find_token(str, ","));
    }else{
        return NULL;
    }*/ 
    return (AT_find_token(str, ","));
}


/*****************************************************************************
*  Function:   Gets the next parameter as a int and judge the value is valid
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern char * AT_get_int_vld(char *str, int *val, int *vld)
{
    u8 numOfParams = 0;
    int flag0 = 0xff;
    int flag1 = 0xff;
    
    flag0=strncmp(str,"0X",2);
    flag1=strncmp(str,"0x",2);
    if(flag0==0||flag1==0)
    {
        numOfParams = (u8)sscanf(str, "%x", val);
    	//sscanf(str, "%x", val);
    }
    else
    {
        numOfParams = (u8)sscanf(str, "%d", val);
    	//sscanf(str, "%d", val);
    }

 
    if(numOfParams > 0){
        *vld = 1;
    }else{
        *vld = 0;
    }
    return (AT_find_token(str, ","));
}

/*****************************************************************************
*  Function:   judege the next parameter whether is a default value
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern u8 AT_judge_isDefault(char *str)
{
    
    return (*str == '\0' || ((*str != '\0') && (str[0] == ',')));
}

/*****************************************************************************
*  Function:   Gets the next parameter as a string. It checks for NULL strings ("") or absent (optional) 
* parameters. Returns a string pointer to next parameter
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern char * AT_get_str(char *str, char *param)
{
    if (*str == '\"')
    {
        str++;    

        while (*str && *str != '\"')
        {
            *param++ = *str++;
        }    
    }

    *param = '\0';

    return (AT_find_token(str, ","));
}

/*****************************************************************************
*  Function:   Send the Response of the AT command. 
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void AT_send_text(char * pu8text, u32 u8len)
{
#ifdef WIN32
    char pu8text_ext[AT_CMD_BUFFER_SIZE + 1] = { 0 };
    memcpy(pu8text_ext, pu8text, u8len);
    pu8text_ext[u8len] = '\0';
    if (u8len < MAX_LOG_SIZE - LOG_PRINT_HEADER - 2) {
        //pu8text_ext[MAX_LOG_SIZE-1] = '\0';
        plLog(INF, pu8text_ext);
    }
    
    //printf("%s", pu8text_ext);
#else
    at_sendPushPkt((u8 *)pu8text,u8len); 
#endif
}
/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void AT_Send_Error(u32 error_code)
{
    char result_str[128]={0};

    sprintf(result_str,"\r\n+CME ERROR:%lu\r\n",error_code);

    result_str[strlen(result_str)] = '\0';
    AT_send_text(result_str, strlen(result_str));
}
/*****************************************************************************
*  Function:   Compute the equivalent string against the result code.
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void AT_send_result(tAT_ResultCode result_code)
{
    char result_str[128]={0};
    char s3 = '\r';
    char s4 = '\n';      

    switch (result_code)
    {
    case AT_RESULT_OK:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "OK", s3, s4);
        break;
    case AT_RESULT_CONNECT:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "CONNECT", s3, s4);
        break;
    case AT_RESULT_RING:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "RING", s3, s4);
        break;
    case AT_RESULT_NO_CARRIER:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "NO CARRIER", s3, s4);
        break;
    case AT_RESULT_ERROR:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "ERROR", s3, s4);
        break;
    case AT_RESULT_NO_DIALTONE:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "NO DIALTONE", s3, s4);
        break;
    case AT_RESULT_BUSY:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "BUSY", s3, s4);
        break;
    case AT_RESULT_NO_ANSWER:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "NO ANSWER", s3, s4);
        break;
    case AT_RESULT_CRING:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "CRING", s3, s4);
        break;
    default:
        sprintf(result_str, "%c%c%s%c%c", s3, s4, "UNKNOWN RESPONSE", s3, s4);
        break;
    }

    result_str[strlen(result_str)] = '\0';
    AT_send_text(result_str, strlen(result_str));
}

/*****************************************************************************
*  Function:   returns the manufacturer identity.
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void AT_Handle_CGMI(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    char cgmi_text[255] = {'\0'};
    #ifdef UART_MODE_TEST_EN
    char *pParams = pCmdStr;
	u32 intPara;
    #endif
    

    /* This Command does not contain any parameters.
    * It just requires manufacturer identity.*/
    
    
    switch (action) 
    {
    case AT_COMMAND_EXECUTE:
        #ifdef UART_MODE_TEST_EN
        pParams = AT_find_token(pCmdStr, "=");
        pParams = AT_get_int(pParams,(int*)&intPara);
        extern void uartMode_test(int mode);
        uartMode_test(intPara);
        #endif
        sprintf(cgmi_text, "\r\n+CGMI: Shandong Inspur Database Technology Co., Ltd\r\nOK\r\n");
        AT_send_text(cgmi_text, strlen(cgmi_text));


        break;

    case AT_COMMAND_READ:
        sprintf(cgmi_text, "\r\n+CGMI: Shandong Inspur Database Technology Co., Ltd\r\nOK\r\n");
        AT_send_text(cgmi_text, strlen(cgmi_text));
        break;

    case AT_COMMAND_TEST:
        AT_send_result(AT_RESULT_OK);
        break;
    }


}
/*****************************************************************************
*  Function:   returns SN.
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void AT_Handle_CGSN(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    char text[128] = {'\0'};    
    
    #ifdef ZYNQ7S
    extern char *get_serialno(void);
    snprintf(text, 128, "\r\n+CGSN: %s\r\nOK\r\n",get_serialno());
    #else
    extern board_config_info_t gstNvBoardConfigInfo;
    snprintf(text, 128, "\r\n+CGSN: %s\r\nOK\r\n",gstNvBoardConfigInfo.board_sn);
    #endif    

    AT_send_text(text, strlen(text));

}

/*****************************************************************************
*  Function:   
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void AT_Handle_E(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    AT_send_result(AT_RESULT_OK);
}

/*****************************************************************************
*  Function:   processing function of AT+interLayerMsg
*
*  Parameters:
*
*  Returns:    void
*
*  Description: simulate interlayer message passing, see section 3.2.1 of document
*               ��SON AT instrucntion description document�� for detail
*
*****************************************************************************/
extern void AT_Handle_interLayerMsg(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_interLayerMsg_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_interLayerMsg_other(action);
        break;
    }
}

//subfunction of AT_Handle_interLayerMsg,used when action equal to AT_COMMAND_EXECUTE
void AT_Handle_interLayerMsg_excute(char *pCmdStr, u32 *pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    u16 dstId,srcId,msgId;
    u16 msgLen;
    u16 offSize;
    char strPara[2048];   //here
    char *pMsgBody  = NULL;
    u8   *pDataBody = NULL;
    u8   *pDataBodySet[5];
    //msg_header_struct_t msg = {0};
    int  i,j;
    int  status = TX_SUCCESS;

    pParams = AT_find_token(pCmdStr, "=");

    ////get dst task Id of interlayer message
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);
    if(pParams && (intPara >= L1C_TASK_ID && intPara < MAX_TASK_ID)){
        dstId = (u16)intPara;
    }else{
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ////get src task id of interlayer message
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);
    if(pParams && (intPara >= L1C_TASK_ID && intPara < MAX_TASK_ID)){
        srcId = (u16)intPara;
    }else{
        //todo,send error code
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ////get msg id of interlayer message
    intPara = BEGIN_MESSAGE;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);
    if(pParams && (intPara > BEGIN_MESSAGE && intPara < MODULE_MSG_INVALID)){
        msgId = (u16)intPara;
    }else{
        //todo,send error code
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ////get msg length of interlayer message
    pParams = AT_get_int(pParams,(int*)&intPara);
    if((pParams == NULL) && (intPara == 0)){   //no message body
        msgLen = 0;
    }else{
        if(pParams && (intPara > 0)){         //message body exist
            msgLen = intPara;
            ////get message body
            pParams = AT_get_str(pParams, strPara);
            if (msgLen * 2 == strlen(strPara)) {
                //generate interlayer message
				if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, msgLen, 0, __func__, __LINE__))	
				{
                    hexcopy((u8*)pMsgBody, (u8*)strPara, msgLen*2);
                    //msg.msgBody = (u32 *)pMsgBody;
                }
                else {
                    //todo,send error code
                    AT_Send_Error(AT_ERROR_MEMORY_FAIL);
                    return;
                }

            }
            else {
                //todo,send error code
                AT_Send_Error(AT_ERROR_INVALID_PARA);
                return;
            }
        }else{
            //todo,send error code
            AT_Send_Error(AT_ERROR_LOST_PARA);
            return;
        }
    }


    if(pParams){        //may exist point parameter in msgbody
        for(i = 0; i < 5; i++){   //A maximum of 5 pointer parameters are supported
            //get offSize
            pParams = AT_get_int(pParams,(int*)&intPara);
            if(pParams && ((u16)intPara <= msgLen - 4)){
                offSize = (u16)intPara;
                //get the ith dataBody
                pParams = AT_get_str(pParams,strPara);
				status  = osalBlockGetApi((void **)&pDataBody, SDU_BLOCK, MAX_SDU_SIZE, 0, __func__,__LINE__);
                if(status){
                    for(j = 0; j < i; j++){   //release the allocated block memory
                        osalBlockPutApi(pDataBodySet[j],__func__,__LINE__);
                    }
                    osalBlockPutApi((void*)pMsgBody,__func__,__LINE__);
                    //todo,send error code
                    AT_Send_Error(AT_ERROR_MEMORY_FAIL);
                    return;
                }else{
                    pDataBodySet[i] = pDataBody;    //record the allocated block memory
                    hexcopy((u8*)pDataBody, (u8*)strPara, strlen(strPara));
                    *((u32 *)(pMsgBody + offSize)) = (u32)pDataBody;
                    if (!pParams) {
                        break;
                    }
                }

            }else{                                       //offSize is a invalid number or no databody
                for(j = 0; j < i; j++){   //release the allocated block memory
                    osalBlockPutApi(pDataBodySet[j],__func__,__LINE__);
                }
                //release pMsgBody
				osalBlockPutApi((void*)pMsgBody,__func__,__LINE__);

                //todo,send error code
                AT_Send_Error(AT_ERROR_INVALID_PARA);
                return;
            }
        }
    }

    //send message
    ps_SendMsg(srcId, msgId, dstId, (u32*)pMsgBody,msgLen);
    AT_send_result(AT_RESULT_OK);
}

//subfunction of AT_Handle_interLayerMsg,called when action not equal to AT_COMMAND_EXECUTE
void AT_Handle_interLayerMsg_other(tAT_Command_Action action)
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


/*****************************************************************************
*  Function:   active report message to AT port, only support messages from
*              other layer to app layer
*  Parameters:
*
*  Returns:    void
*
*  Description: see section 3.2.2 of document
*               ��SON AT instrucntion description document�� for detail
*
*****************************************************************************/
extern void AT_activeReport_appMsg(u16 msgId, void *pMsgBody)
{
    switch(msgId){
        case L1C_APP_DSP_STARTED:
            AT_activeReport_normalMsg(msgId, pMsgBody);
        break;
        case L1C_APP_ERROR_REPORT:
            AT_activeReport_normalMsg(msgId, pMsgBody);
        break;
        case NW_APP_NODE_PARAM_CONFIG_RESULT:
            AT_activeReport_normalMsg(msgId, pMsgBody);
        break;
        case RX_APP_UM_SDU_RX_IND:
            AT_activeReport_rxAppSduRxInd(msgId, (RX_APP_DATA_SEND_IND_MSG_S*)pMsgBody);
        break;
        case RX_APP_AM_SDU_RX_IND:
            AT_activeReport_rxAppSduRxInd(msgId, (RX_APP_DATA_SEND_IND_MSG_S*)pMsgBody);
        break;
        default:

        break;
    }
}

//subfunction of AT_activeReport_appMsg, only used when msgbody not contain point parameter
void AT_activeReport_normalMsg(u16 msgId, void *pMsgBody)
{
    char result_str[512]={0};

    switch(msgId){
        case L1C_APP_DSP_STARTED:
            snprintf((char *)result_str, 512, "\r\nactiveReportMsgToApp:%s\r\n", "L1C_APP_DSP_STARTED");
            AT_send_text(result_str,strlen(result_str));
            snprintf((char *)result_str, 512, "\r\ndstId:%s;srcId:%s;msgBodyLen:%d\r\n", "L1C_TASK_ID","APP_TASK_ID",sizeof(L1C_APP_DSP_STARTED_IND_MSG_S));
            AT_send_text(result_str,strlen(result_str));
            memset(result_str,0,512);
            charcopy((u8*)result_str,(u8 *)pMsgBody,sizeof(L1C_APP_DSP_STARTED_IND_MSG_S));
            AT_send_text("\r\n",2);
            AT_send_text(result_str,strlen(result_str));
            AT_send_text("\r\n",2);
            snprintf((char *)result_str, 512, "\r\nactiveReportMsgToApp end:%s\r\n", "L1C_APP_DSP_STARTED");
            AT_send_text(result_str,strlen(result_str));
        break;
        case L1C_APP_ERROR_REPORT:
            snprintf((char *)result_str, 512, "\r\nactiveReportMsgToApp:%s\r\n", "L1C_APP_ERROR_REPORT");
            AT_send_text(result_str,strlen(result_str));
            snprintf((char *)result_str, 512, "\r\ndstId:%s;srcId:%s;msgBodyLen:%d\r\n", "L1C_TASK_ID","APP_TASK_ID",sizeof(L1C_APP_ERROR_REPORT_MSG_S));
            AT_send_text(result_str,strlen(result_str));
            memset(result_str,0,512);
            charcopy((u8 *)result_str,(u8 *)pMsgBody,sizeof(L1C_APP_ERROR_REPORT_MSG_S));
            AT_send_text("\r\n",2);
            AT_send_text(result_str,strlen(result_str));
            AT_send_text("\r\n",2);
            snprintf((char *)result_str, 512, "\r\nactiveReportMsgToApp end:%s\r\n", "L1C_APP_ERROR_REPORT");
            AT_send_text(result_str,strlen(result_str));
        break;
        case NW_APP_NODE_PARAM_CONFIG_RESULT:
            snprintf((char *)result_str, 512, "\r\nactiveReportMsgToApp:%s\r\n", "L1C_APP_ERROR_REPORT");
            AT_send_text(result_str,strlen(result_str));
            snprintf((char *)result_str, 512, "\r\ndstId:%s;srcId:%s;msgBodyLen:%d\r\n", "L1C_TASK_ID","APP_TASK_ID",sizeof(NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S));
            AT_send_text(result_str,strlen(result_str));
            memset(result_str,0,512);
            charcopy((u8 *)result_str,(u8 *)pMsgBody,sizeof(NW_APP_NODE_PARAM_CONFIG_RESULT_MSG_S));
            AT_send_text("\r\n",2);
            AT_send_text(result_str,strlen(result_str));
            AT_send_text("\r\n",2);
            snprintf((char *)result_str, 512, "\r\nactiveReportMsgToApp end:%s\r\n", "L1C_APP_ERROR_REPORT");
            AT_send_text(result_str,strlen(result_str));
        break;
        default:
        break;
    }
}

//subfunction of AT_activeReport_appMsg, only used when msgbody contain point parameter
void AT_activeReport_rxAppSduRxInd(u16 msgId, void *pMsgBody)
{
    char result_str[AT_CMD_BUFFER_SIZE]={0};
    u8 *pDataBody;
    int dataBodyLen;

    switch(msgId){
        case RX_APP_UM_SDU_RX_IND:
            snprintf((char *)result_str, AT_CMD_BUFFER_SIZE, "\r\nactiveReportMsgToApp:%s\r\n", "RX_APP_UM_SDU_RX_IND");
            AT_send_text(result_str,strlen(result_str));
            snprintf((char *)result_str, AT_CMD_BUFFER_SIZE, "\r\ndstId:%s;srcId:%s;msgBodyLen:%d\r\n", "MAC_RX_TASK_ID","APP_TASK_ID",sizeof(RX_APP_DATA_SEND_IND_MSG_S));
            AT_send_text(result_str,strlen(result_str));
            memset(result_str,0,AT_CMD_BUFFER_SIZE);
            charcopy((u8 *)result_str,(u8 *)pMsgBody,sizeof(RX_APP_DATA_SEND_IND_MSG_S));
            AT_send_text("\r\n",2);
            AT_send_text(result_str,strlen(result_str));
            AT_send_text("\r\n",2);
            pDataBody = ((RX_APP_DATA_SEND_IND_MSG_S *)pMsgBody)->pData;
            AT_send_text("\r\n",2);
            dataBodyLen = ((RX_APP_DATA_SEND_IND_MSG_S *)pMsgBody)->ulReqDataLen;
            while(dataBodyLen > 0){
                if(dataBodyLen > (AT_CMD_BUFFER_SIZE/2 - 1)){
                    memset(result_str,0,AT_CMD_BUFFER_SIZE);
                    charcopy((u8 *)result_str,(u8 *)pDataBody,(AT_CMD_BUFFER_SIZE/2 - 1));
                    AT_send_text(result_str,strlen(result_str));
                    pDataBody = pDataBody + (AT_CMD_BUFFER_SIZE/2 - 1);
                    dataBodyLen = dataBodyLen - (AT_CMD_BUFFER_SIZE/2 - 1); 
                }else{
                    memset(result_str,0,AT_CMD_BUFFER_SIZE);
                    charcopy((u8 *)result_str,(u8 *)pDataBody,dataBodyLen);
                    AT_send_text(result_str,strlen(result_str));
                    pDataBody = pDataBody + dataBodyLen;
                    dataBodyLen = 0; 
                }
            }
            osalBlockPutApi(((RX_APP_DATA_SEND_IND_MSG_S *)pMsgBody)->pData,__func__,__LINE__);
            AT_send_text("\r\n",2);
            snprintf((char *)result_str, AT_CMD_BUFFER_SIZE, "\r\nactiveReportMsgToApp end:%s\r\n", "L1C_APP_ERROR_REPORT");
            AT_send_text(result_str,strlen(result_str));
        break;
        case RX_APP_AM_SDU_RX_IND:
            snprintf((char *)result_str, AT_CMD_BUFFER_SIZE, "\r\nactiveReportMsgToApp:%s\r\n", "RX_APP_AM_SDU_RX_IND");
            AT_send_text(result_str,strlen(result_str));
            snprintf((char *)result_str, AT_CMD_BUFFER_SIZE, "\r\ndstId:%s;srcId:%s;msgBodyLen:%d\r\n", "MAC_RX_TASK_ID","APP_TASK_ID",sizeof(RX_APP_DATA_SEND_IND_MSG_S));
            AT_send_text(result_str,strlen(result_str));
            memset(result_str,0,AT_CMD_BUFFER_SIZE);
            charcopy((u8 *)result_str,(u8 *)pMsgBody,sizeof(RX_APP_DATA_SEND_IND_MSG_S));
            AT_send_text("\r\n",2);
            AT_send_text(result_str,strlen(result_str));
            AT_send_text("\r\n",2);
            pDataBody = ((RX_APP_DATA_SEND_IND_MSG_S *)pMsgBody)->pData;
            AT_send_text("\r\n",2);
            dataBodyLen = ((RX_APP_DATA_SEND_IND_MSG_S *)pMsgBody)->ulReqDataLen;
            while(dataBodyLen > 0){
                if(dataBodyLen > (AT_CMD_BUFFER_SIZE/2 - 1)){
                    memset(result_str,0,AT_CMD_BUFFER_SIZE);
                    charcopy((u8 *)result_str,(u8 *)pDataBody,AT_CMD_BUFFER_SIZE/2 - 1);  //reserve space for \0
                    AT_send_text(result_str,strlen(result_str));
                    pDataBody = pDataBody + (AT_CMD_BUFFER_SIZE/2 - 1);
                    dataBodyLen = dataBodyLen - (AT_CMD_BUFFER_SIZE/2 - 1); 
                }else{
                    memset(result_str,0,AT_CMD_BUFFER_SIZE);
                    charcopy((u8 *)result_str,(u8 *)pDataBody,dataBodyLen);
                    AT_send_text(result_str,strlen(result_str));
                    pDataBody = pDataBody + dataBodyLen;
                    dataBodyLen = 0; 
                }
            }
            osalBlockPutApi(((RX_APP_DATA_SEND_IND_MSG_S *)pMsgBody)->pData,__func__,__LINE__);
            AT_send_text("\r\n",2);
            snprintf((char *)result_str, AT_CMD_BUFFER_SIZE, "\r\nactiveReportMsgToApp end:%s\r\n", "L1C_APP_ERROR_REPORT");
            AT_send_text(result_str, strlen(result_str));
        break;
        default:
        break;
    }
}

/*****************************************************************************
*  Function:   processing function of AT+appL1cStartRequest
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger App layer to send APP_L1C_START_REQUEST message
*
*****************************************************************************/
void AT_Handle_appL1cStartRequest_excute(char *pCmdStr, u32 *pNextState);   
void AT_Handle_appL1cStartRequest_other(tAT_Command_Action action);

extern void AT_Handle_appL1cStartRequest(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_appL1cStartRequest_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_appL1cStartRequest_other(action);
        break;
    }
}

void AT_Handle_appL1cStartRequest_excute(char *pCmdStr, u32 *pNextState)
{
    
    if (0)//(app_configured_end == 0)
    {      //nw layer has not configured parameters to dsp layer
        AT_Send_Error(AT_ERROR_STARTREQUEST_EARLY);
    }else{
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_L1C_START_REQUEST, APP_TASK_ID, NULL, 0);
        AT_send_result(AT_RESULT_OK);
    }
}

void AT_Handle_appL1cStartRequest_other(tAT_Command_Action action)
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


/*****************************************************************************
*  Function:   processing function of AT+appNwNodeParamConfig
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger App layer to send APP_NW_NODE_PARAM_CONFIG message
*
*****************************************************************************/
void AT_Handle_appNwNodeParamConfig_excute(char *pCmdStr, u32 *pNextState);
void AT_Handle_appNwNodeParamConfig_other(tAT_Command_Action action);

extern void AT_Handle_appNwNodeParamConfig(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_appNwNodeParamConfig_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_appNwNodeParamConfig_other(action);
        break;
    }
}


void AT_Handle_appNwNodeParamConfig_excute(char *pCmdStr, u32 *pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    u8  isDefault;
    APP_NW_NODE_PARAM_CONFIG_MSG_S *pMsgBody;
	if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S), 0, __func__, __LINE__))	
	{
        //set default value
        pMsgBody->nodeIdBit = 0;
        pMsgBody->nwTypeBit = 0;
        pMsgBody->nwIdBit   = 0;
        pMsgBody->freqBandBit = 0;
        pMsgBody->bandwidthBit= 0;
        pMsgBody->txPowerBit  = 0;
        pMsgBody->gapTypeBit  = 0;
        pMsgBody->taSyncPerdBit = 0;
        pMsgBody->categoryBit   = 0;
        pMsgBody->tx_ante_bit   = 0;
        pMsgBody->rx_ante_bit   = 0;
        pMsgBody->nodeId        = 1;  
        pMsgBody->nwType        = 1;   //default: star network
        pMsgBody->nwId          = 1;
        pMsgBody->freqBand      = (u16)1000000;  //default: freq = 1GHz
        pMsgBody->bw            = 2;     //default: bw = 20MHz
        pMsgBody->txPower       = 0;     //default: txPowerAtten = 0dB
        pMsgBody->gapType       = 2;     //default: 2 gap ofdm sym
        pMsgBody->taSyncPerd    = 931;   //default: 29 superframe + 3 frame
        pMsgBody->category      = 4;     //default: UE category = 4
        pMsgBody->tx_ante_bitmap = 1;    //default: 1 tx antenna
        pMsgBody->rx_ante_bitmap = 3;    //default: 2 rx antenna
    }else{
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    pParams = AT_find_token(pCmdStr, "=");
    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get nodeId
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 0;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara > 0 && intPara <= MAX_NODE_ID){  //valid nodeid
            pMsgBody->nodeIdBit = 1;
            pMsgBody->nodeId    = (u8)intPara;
        }else{                             //invalid nodeId
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody,__func__,__LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get nwType
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 255;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 1 && intPara <= 4){  //valid nwType
            pMsgBody->nwTypeBit = 1;
            pMsgBody->nwType    = (u8)intPara;
        }else{                             //invalid nwType
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get nwId
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 256;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 255){  //valid nwId
            pMsgBody->nwIdBit = 1;
            pMsgBody->nwId    = (u8)intPara;
        }else{                             //invalid nwId
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get freq
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 0;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara > 30000 && intPara <= 6000000){  //valid freq
            pMsgBody->freqBandBit = 1;
            pMsgBody->freqBand    = (u32)intPara;
        }else{                                  //invalid freq
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get bw
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 255;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 2){       //valid bw
            pMsgBody->bandwidthBit = 1;
            pMsgBody->bw    = (u8)intPara;
        }else{                                  //invalid bw
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get txPowerAtten
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 359){       //valid txPowerAtten
            pMsgBody->txPowerBit = 1;
            pMsgBody->txPower    = (u16)intPara;
        }else{                                  //valid txPowerAtten
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get gapType
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 1 && intPara <= 3){       //valid gapType
            pMsgBody->gapTypeBit = 1;
            pMsgBody->gapType    = (u8)intPara;
        }else{                                  //valid gapType
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }


    //get taSyncPerd
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if (intPara <= 0xFFFF) {       //valid taSyncPerd
            pMsgBody->taSyncPerdBit = 1;
            pMsgBody->taSyncPerd = (u16)intPara;       }
        else {                                  //invalid taSyncPerd
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }

    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get category
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 255){       //valid category
            pMsgBody->categoryBit = 1;
            pMsgBody->category    = (u8)intPara;
        }else{                                    //valid category
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get txAntBitMap
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 3){       //valid txAntBitMap
            pMsgBody->tx_ante_bit = 1;
            pMsgBody->tx_ante_bitmap    = (u8)intPara;
        }else{                                  //valid txAntBitMap
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get rxAntBitMap
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 3){       //valid rxAntBitMap
            pMsgBody->rx_ante_bit = 1;
            pMsgBody->rx_ante_bitmap    = (u8)intPara;
        }else{                                  //valid rxAntBitMap
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_NW_NODE_PARAM_CONFIG, APP_TASK_ID, (u32*)pMsgBody, sizeof(APP_NW_NODE_PARAM_CONFIG_MSG_S));
    AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_appNwNodeParamConfig_other(tAT_Command_Action action)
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

/*****************************************************************************
*  Function:   processing function of AT+appTxNewDataTxRequest
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger App layer to send APP_TX_NEW_DATA_TX_REQUEST message
*
*****************************************************************************/
void AT_Handle_appTxNewDataTxRequest_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_appTxNewDataTxRequest_other(tAT_Command_Action action);

extern void AT_Handle_appTxNewDataTxRequest(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_appTxNewDataTxRequest_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_appTxNewDataTxRequest_other(action);
        break;
    }
}


void AT_Handle_appTxNewDataTxRequest_excute(char *pCmdStr, u32 * pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    u8  isDefault;
    AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S *pMsgBody;

    if(app_st != APP_ONLINE){     //not allow send sdu packets in status except APP_ONLINE
        AT_Send_Error(AT_ERROR_SENDSDU_INERRORSTATUS);
        return;
    }

	if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S), 0, __func__, __LINE__))	
	{
        //set default value
        pMsgBody->sduType = 1;  //UM
        pMsgBody->dataGenMethod = 2; //incremented integers
        pMsgBody->dstNodeId = 10;
        pMsgBody->amUmRatio = 5;     //UM:AM = 5:5
        pMsgBody->sduLength = 500;   //sdu length = 500 bytes
        pMsgBody->sendPeriod = 100;  //send interval time = 100ms
        pMsgBody->sendNum    = 1;
        pMsgBody->packetNumPerSend = 1;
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

    //get dstNodeId
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if(pParams && (intPara > 0 && intPara <= MAX_NODE_ID)){
        pMsgBody->dstNodeId = (u8)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_ERROR_INVALID_PARA);
        return;
    }

    //get sduLength
    intPara = 0;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if(intPara >= MIN_SDU_PACKET_LEN && intPara <= MAX_SDU_PACKET_LEN){
        pMsgBody->sduLength = (u16)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_TX_NEW_DATA_TX_REQUEST, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get sduType
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 3){       //valid sduType
            pMsgBody->sduType  = (u8)intPara;
        }else{                                    //invalid sduType
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_TX_NEW_DATA_TX_REQUEST, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get dataGenMethod
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 3){       //valid dataGenMethod
            pMsgBody->dataGenMethod  = (u8)intPara;
        }else{                                    //invalid dataGenMethod
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_TX_NEW_DATA_TX_REQUEST, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get sendNum
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 0xFFFFF;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 0xFFFF){       //valid sendNum
            pMsgBody->sendNum  = (u16)intPara;
        }else{                                    //invalid sendNum
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_TX_NEW_DATA_TX_REQUEST, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get packetNumPerSend
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 0xFFFFF;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 20){       //valid packetNumPerSend
            if(intPara == 0){
                pMsgBody->packetNumPerSend = 1;
            }else{
                pMsgBody->packetNumPerSend  = (u8)(intPara*10);
            }           
        }else{                                    //invalid packetNumPerSend
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_TX_NEW_DATA_TX_REQUEST, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }
    //get sendPeriod
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 0xFFFFF;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 1 && intPara <= 0xFFFF){       //valid sendPeriod
            pMsgBody->sendPeriod  = (u8)intPara;
        }else{                                    //invalid sendPeriod
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    if(pParams == NULL){
        ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_TX_NEW_DATA_TX_REQUEST, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S));
        AT_send_result(AT_RESULT_OK);
        return;
    }

    //get amUmRatio
    isDefault = AT_judge_isDefault(pParams);       //judge next parameter wether is default value
    intPara = 0xFFFFF;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(!isDefault){   //not default value
        if(intPara >= 0 && intPara <= 10){       //valid amUmRatio
            pMsgBody->amUmRatio  = (u8)intPara;
        }else{                                    //invalid amUmRatio
            //release pMsgBody
			osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_APP_TX_NEW_DATA_TX_REQUEST, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_APP_TX_NEW_DATA_TX_REQUEST_MSG_S));
    AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_appTxNewDataTxRequest_other(tAT_Command_Action action)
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

/*****************************************************************************
*  Function:   processing function of AT+startSduRecvStatistics
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger rx to start sdu receiving statistis
*
*****************************************************************************/
void AT_Handle_startSduRecvStatistics_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_startSduRecvStatistics_other(tAT_Command_Action action);
extern void AT_Handle_startSduRecvStatistics(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_startSduRecvStatistics_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_startSduRecvStatistics_other(action);
        break;
    }
}

void AT_Handle_startSduRecvStatistics_excute(char *pCmdStr, u32* pNextState)
{
    char *pParams = pCmdStr;
    u32 intPara;
    AT_CMD_START_SDURECV_STATISTICS_MSG_S *pMsgBody;

    if(app_st != APP_ONLINE){     //not allow send sdu packets in status except APP_ONLINE
        AT_Send_Error(AT_ERROR_SDUSTATISTIC_INERRORSTATUS);
        return;
    }

    if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(AT_CMD_START_SDURECV_STATISTICS_MSG_S), 0, __func__, __LINE__))	
	{
        //set default value
        pMsgBody->sduType = 1;  //UM
        pMsgBody->dataGenMethod = 2; //incremented integers
        pMsgBody->srcNodeId = 10;
        pMsgBody->sduLength = 500;   //sdu length = 500 bytes
        pMsgBody->sendPeriod = 100;  //send interval time = 100ms
        pMsgBody->statisticSduNum    = 1000;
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

    //get srcNodeId
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if(pParams && (intPara > 0 && intPara <= MAX_NODE_ID)){
        pMsgBody->srcNodeId = (u8)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_send_result(AT_ERROR_INVALID_PARA);
        return;
    }

    //get sduLength
    intPara = 0;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL
    if(pParams && (intPara >= MIN_SDU_PACKET_LEN && intPara <= MAX_SDU_PACKET_LEN)){
        pMsgBody->sduLength = (u16)intPara;
    }else{
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    //get sduType
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(pParams && (intPara >= 0 && intPara <= 2)){       //valid sduType
        pMsgBody->sduType  = (u8)intPara;
    }else{                                               //invalid sduType
        //release pMsgBody
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }


    //get dataGenMethod
    intPara = 1000;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(pParams && (intPara >= 0 && intPara <= 3)){       //valid dataGenMethod
        pMsgBody->dataGenMethod  = (u8)intPara;
    }else{                                    //invalid dataGenMethod
        //release pMsgBody
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    //get statisticSduNum
    intPara = 0xFFFFF;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(pParams && (intPara >= 0 && intPara <= 0xFFFF)){       //valid statisticSduNum
        pMsgBody->statisticSduNum  = (u16)intPara;
    }else{                                    //invalid statisticSduNum
        //release pMsgBody
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    //get sendPeriod
    intPara = 0xFFFFF;  //note: set a invalid value before getting real value from string
    pParams = AT_get_int(pParams,(int*)&intPara);  //get next parameter as a int, if next parameter is not a int, pPrarams return NULL

    if(intPara >= 1 && intPara <= 0xFFFF){       //valid sendPeriod
        pMsgBody->sendPeriod  = (u8)intPara;
    }else{                                    //invalid sendPeriod
        //release pMsgBody
		osalBlockPutApi((void*)pMsgBody, __func__, __LINE__);
        AT_Send_Error(AT_ERROR_INVALID_PARA);
        return;
    }

    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_START_SDURECV_STATISTICS, APP_TASK_ID, (u32*)pMsgBody, sizeof(AT_CMD_START_SDURECV_STATISTICS_MSG_S));
    AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_startSduRecvStatistics_other(tAT_Command_Action action)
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
/*****************************************************************************
*  Function:   active report sdu statistics to AT channel
*
*  Parameters:
*
*  Returns:    void
*
*  Description: 
*
*****************************************************************************/

u32 nominalRcvWin[MAX_NODE_NUM][LOOP_COUNT_OF_MOVING_AVERAGE] = { 0 };  //Sliding window for storing the number of received packets
u32 realRcvWin[MAX_NODE_NUM][LOOP_COUNT_OF_MOVING_AVERAGE] = { 0 };     //sliding window for storing the number of real received packets
u32 loopTimeWin[MAX_NODE_NUM][LOOP_COUNT_OF_MOVING_AVERAGE] = { 0 };    //sliding window for storing the times of receiving period

void AT_activeReport_sduStatistics(node_rx_info_t *pRxInfo)
{
    char result_str[AT_CMD_BUFFER_SIZE]={0};
    u32 tpOfCurLoop;            //unit: kbps
    u32 tpOfTotal;              //unit: kbps
    u8  blerOfCurLoop;          //bler*100
    u8  blerOfTotal;            //bler*100
    u32 deltaTimeOfCurLoop;     //unit:tick  1 tick = 10ms
    u32 deltaTimeOfTotal;       //unit:tick
    u32 tpOfMoveAvg;            //unit: kbps
    u8  blerOfMoveAvg;          //bler*100


    //calculate delta time
    if(pRxInfo->statisticEndTime >= pRxInfo->statisticStartTime){
        deltaTimeOfTotal = pRxInfo->statisticEndTime - pRxInfo->statisticStartTime;
    }else{
        deltaTimeOfTotal = (0xFFFFFFFF - pRxInfo->statisticStartTime + pRxInfo->statisticEndTime + 1);
    }

    if(pRxInfo->statisticEndTime >= pRxInfo->statisticStartTimeOfCurrLoop){
        deltaTimeOfCurLoop = pRxInfo->statisticEndTime - pRxInfo->statisticStartTimeOfCurrLoop;
    }else{
        deltaTimeOfCurLoop = (0xFFFFFFFF -  pRxInfo->statisticStartTimeOfCurrLoop + pRxInfo->statisticEndTime + 1);
    }
    
    //moving average
    if(pRxInfo->statisticMovingAverageCnt < LOOP_COUNT_OF_MOVING_AVERAGE){
    	pRxInfo->statisticNominalSduNumOfMoveAvg += pRxInfo->statisticNominalSduNumOfCurrLoop;
    	pRxInfo->statisticRealSduNumOfMoveAvg   += pRxInfo->statisticRealSduNumOfCurrLoop;
    	pRxInfo->statisticTimeOfMoveAvg         += deltaTimeOfCurLoop;
    }else{   
    	pRxInfo->statisticNominalSduNumOfMoveAvg += (int)(pRxInfo->statisticNominalSduNumOfCurrLoop - nominalRcvWin[pRxInfo->rcvSduSrcNodeId-1][pRxInfo->statisticMovingAverageCnt % LOOP_COUNT_OF_MOVING_AVERAGE]);
    	pRxInfo->statisticRealSduNumOfMoveAvg    += (int)(pRxInfo->statisticRealSduNumOfCurrLoop - realRcvWin[pRxInfo->rcvSduSrcNodeId-1][pRxInfo->statisticMovingAverageCnt % LOOP_COUNT_OF_MOVING_AVERAGE]);
    	pRxInfo->statisticTimeOfMoveAvg          += (int)(deltaTimeOfCurLoop - loopTimeWin[pRxInfo->rcvSduSrcNodeId-1][pRxInfo->statisticMovingAverageCnt % LOOP_COUNT_OF_MOVING_AVERAGE]);
    }
    loopTimeWin[pRxInfo->rcvSduSrcNodeId-1][pRxInfo->statisticMovingAverageCnt % LOOP_COUNT_OF_MOVING_AVERAGE] = deltaTimeOfCurLoop;
    nominalRcvWin[pRxInfo->rcvSduSrcNodeId-1][pRxInfo->statisticMovingAverageCnt % LOOP_COUNT_OF_MOVING_AVERAGE] = pRxInfo->statisticNominalSduNumOfCurrLoop;
    realRcvWin[pRxInfo->rcvSduSrcNodeId-1][pRxInfo->statisticMovingAverageCnt % LOOP_COUNT_OF_MOVING_AVERAGE]    = pRxInfo->statisticRealSduNumOfCurrLoop;
    pRxInfo->statisticMovingAverageCnt        += 1;

    //calculate throughtput
    if(deltaTimeOfCurLoop == 0){    //
        tpOfCurLoop = 0;
    }else{
        tpOfCurLoop = (pRxInfo->statisticRealSduNumOfCurrLoop * pRxInfo->rcvSduLength * 8)/(deltaTimeOfCurLoop * 10);
    }

    if(deltaTimeOfTotal == 0){
        tpOfTotal  = 0;
    }else{
    	if(pRxInfo->statisticSduNumRealRcved < (1 << 18)){
    		tpOfTotal = (pRxInfo->statisticSduNumRealRcved * pRxInfo->rcvSduLength * 8)/(deltaTimeOfTotal * 10);
    	}else{
    		tpOfTotal = (u32)(pRxInfo->statisticSduNumRealRcved/((float)deltaTimeOfTotal * 10/8) * pRxInfo->rcvSduLength);
    	}

    }

    if(pRxInfo->statisticTimeOfMoveAvg == 0){
        tpOfMoveAvg = 0;
    }else{
        tpOfMoveAvg = (pRxInfo->statisticRealSduNumOfMoveAvg * pRxInfo->rcvSduLength * 8)/(pRxInfo->statisticTimeOfMoveAvg * 10);
    }

    //calculate bler
    if(pRxInfo->statisticNominalSduNumOfCurrLoop == 0){
        blerOfCurLoop = 0;
    }else{
        blerOfCurLoop = pRxInfo->statisticRealSduNumOfCurrLoop * 100 / pRxInfo->statisticNominalSduNumOfCurrLoop;
        blerOfCurLoop = 100 - blerOfCurLoop;
    }

    if(pRxInfo->statisticSduNumNominalRcved == 0){
        blerOfTotal = 0;
    }else{
    	blerOfTotal = (u8)(pRxInfo->statisticSduNumRealRcved/(float)pRxInfo->statisticSduNumNominalRcved * 100);
        blerOfTotal = 100 - blerOfTotal;
    }
    
    if(pRxInfo->statisticNominalSduNumOfMoveAvg == 0){
        blerOfMoveAvg = 0;
    }else{
        blerOfMoveAvg = pRxInfo->statisticRealSduNumOfMoveAvg * 100 / pRxInfo->statisticNominalSduNumOfMoveAvg;
        blerOfMoveAvg = 100 - blerOfMoveAvg;
    }

    //send to at channel
    snprintf((char *)result_str, AT_CMD_BUFFER_SIZE, "\r\n[NODE %u] moving average receive statistic:rcvPacket/sendPacket(%u/%u) Bler(%u%%%%) Tp(%ukbps),current loop receive statistic:rcvPacket/sendPacket(%u/%u) Bler(%u%%%%) Tp(%ukbps),total receive statistic:rcvPacket/sendPacket(%u/%u) Bler(%u%%%%) Tp(%ukbps)\r\n",
                                                     pRxInfo->rcvSduSrcNodeId, (unsigned int)pRxInfo->statisticRealSduNumOfMoveAvg,(unsigned int)pRxInfo->statisticNominalSduNumOfMoveAvg,(unsigned int)blerOfMoveAvg,(unsigned int)tpOfMoveAvg,
                                                     (unsigned int)pRxInfo->statisticRealSduNumOfCurrLoop,(unsigned int)pRxInfo->statisticNominalSduNumOfCurrLoop,(unsigned int)blerOfCurLoop,(unsigned int)tpOfCurLoop,
                                                     (unsigned int)pRxInfo->statisticSduNumRealRcved,(unsigned int)pRxInfo->statisticSduNumNominalRcved,(unsigned int)blerOfTotal,(unsigned int)tpOfTotal);
    
    AT_send_text(result_str,strlen(result_str));

    plLog(WARN, "[NODE %u] current loop receive statistic:rcvPacket/sendPacket(%u/%u) Bler(%u%%%%) Tp(%ukbps)\r\n",
                                                     pRxInfo->rcvSduSrcNodeId, (unsigned int)pRxInfo->statisticRealSduNumOfCurrLoop,(unsigned int)pRxInfo->statisticNominalSduNumOfCurrLoop,(unsigned int)blerOfCurLoop,(unsigned int)tpOfCurLoop);

}

/*****************************************************************************
*  Function:   processing function of AT+throughputMode
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger node to open or close max throughput measurement mode
*
*****************************************************************************/
extern void AT_Handle_throughputMode(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_throughputMode_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_throughputMode_other(action);
        break;
    }
}

/*****************************************************************************
*  Function:   processing function of AT+SCFG
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger node to run scfg control command
*
*****************************************************************************/
void AT_Handle_SCFG_excute(char* pCmdStr, u32* pNextState);
void AT_Handle_SCFG_other(tAT_Command_Action action);
extern void AT_Handle_SCFG(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_SCFG_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_SCFG_other(action);
        break;
    }
}

void AT_Handle_SCFG_excute(char* pCmdStr, u32* pNextState)
{
    char *pParams = pCmdStr;
    u32 i;
    u8  paramVld = 0;
    char subCommand[50];
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def1;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def2;
    u8 tx_antenna_bitmap;
    u8 tm;
    localNodeInfos_t* pLocalNodeInfos = get_local_node_infos();
    memset(AT_scfgParams_Table, 0, sizeof(AT_scfgParams_Table));


    pParams = AT_find_token(pCmdStr, "=");
    if(pParams == NULL){
        AT_send_result(AT_RESULT_ERROR);
        return;
    }

    //get subcommand
    while(pParams){
        //get subcommand name
        pParams = AT_get_str(pParams,subCommand);
        if(pParams == NULL){
            AT_send_result(AT_RESULT_ERROR);
            return;
        }
        /* find the subcommand in the table */
        for (i=0; i < AT_CMD_SCFG_CODE_MAX; i++){
            if (strcmp(subCommand, AT_scfgCommand_Table[i].commandName) == 0){
                /* subcommand found, call the handler function */            
                pParams = AT_scfgCommand_Table[i].handler_fn(pParams, &paramVld);
                /* break from loop */
                break;
            }
        }

        //subcommand is invalid or subcommand parameter is invalid
        if((i == AT_CMD_SCFG_CODE_MAX) || (paramVld == 0)){
            AT_Send_Error(AT_ERROR_INVALID_PARA);
            return;
        }
    }

    //check validation of relevant parameters
    //check tm
    pAT_Scfg_Params_Def1 = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_tm];
    pAT_Scfg_Params_Def2 = &AT_scfgParams_Table[AT_CMD_SCFG_CODE_antenna];
    if((pAT_Scfg_Params_Def1->subCommandVal == 1) && (pAT_Scfg_Params_Def1->subCommandType == 0)){
        tm = pAT_Scfg_Params_Def1->commandParams[0];
        if((pAT_Scfg_Params_Def2->subCommandVal == 1) && (pAT_Scfg_Params_Def2->subCommandType == 0)){
            tx_antenna_bitmap = pAT_Scfg_Params_Def2->commandParams[0];
        }else{
            tx_antenna_bitmap = pLocalNodeInfos->tx_ante_bitmap;
        }
        if((tm > 0 && tx_antenna_bitmap < 3) || (tm == 0 && tx_antenna_bitmap == 3)){
            AT_Send_Error(AT_ERROR_TM_TXATENNA_NOMATCH);
            return;
        }
    }
#ifdef WIN32
    atCfgCmdSendAllowed = 0;
#endif
    ps_SendMsg(AT_CMD_TASK_ID, AT_CMD_SCFG, APP_TASK_ID, NULL, 0);
    //AT_send_result(AT_RESULT_OK);
    return;
}

void AT_Handle_SCFG_other(tAT_Command_Action action)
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

void AT_process_scfg_params()
{
    u32 i,j;
    u32 strTotalLen;
    u32 strSegLen;
    tAT_Scfg_Params_Def *pAT_Scfg_Params_Def;
    void *pMsgBody;
    rbResourceAlloc_t *pRbResourceAlloc;
    char result_str[MAX_RESULT_STRING_LEN]={0};
    char macAddr[13] = {0};
    localNodeInfos_t* pLocalNodeInfos = get_local_node_infos();
    tAT_ResultCode ret = AT_RESULT_OK;
#ifndef WIN32
    RF_Calibration_STRU_t rf_calibration;
#endif
    //read and write scfg parameters
    for(i = 0; i < AT_CMD_SCFG_CODE_MAX; i++){
        pAT_Scfg_Params_Def = &AT_scfgParams_Table[i];
        switch(i){
            case AT_CMD_SCFG_CODE_networkSize:                
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write networkSize
                        max_node_cnt = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        g_nw_sched_reinit_req = 1;   //rebuild schedule on next period boundary
                        //todo,write networkSize to EEPROM and reset
                    }else{
                        //read networkSize
                        pAT_Scfg_Params_Def->commandParams[0] = max_node_cnt;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nnetworkSize is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));
                    }
                }
                break;
            break;
            case AT_CMD_SCFG_CODE_nodeID:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write nodeID
                        pLocalNodeInfos->nodeId = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write nodeID to EEPROM and reset
                    }else{
                        //read nodeID
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->nodeId;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nnodeID is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));
                    }
                }
            break;
            case AT_CMD_SCFG_CODE_networkID:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write networkID
                        pLocalNodeInfos->networkId = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write networkID to EEPROM and reset
                    }else{
                        //read networkID
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->networkId;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nnetworkID is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                }
            break;
            case AT_CMD_SCFG_CODE_gapType:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write gapType
                        pLocalNodeInfos->gapType = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write gapType to EEPROM and reset
                    }else{
                        //read gapType
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->gapType;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\ngapType is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                }
            break;
            case AT_CMD_SCFG_CODE_bandwidth:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write bandWidth
                        pLocalNodeInfos->bw = (u8)pAT_Scfg_Params_Def->commandParams[0];
						switch (pLocalNodeInfos->bw)
                        {
                            case 0: // 5M
                                pLocalNodeInfos->rbResourceAlloc.rbTypeHasHarq = 3; //type0,localize,5M
                                pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfHarq = 0;
                                pLocalNodeInfos->rbResourceAlloc.rbLenOfHarq = 10;
                                pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfDataHasHarq = 10;
                                pLocalNodeInfos->rbResourceAlloc.rbLenOfDataHasHarq = 15;
                                pLocalNodeInfos->rbResourceAlloc.rbTypeNoHarq = 2; //type0
                                break;
                            case 1: // 10M
                                pLocalNodeInfos->rbResourceAlloc.rbTypeHasHarq = 4; //type0,localize,10M
                                pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfHarq = 0;
                                pLocalNodeInfos->rbResourceAlloc.rbLenOfHarq = 15;
                                pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfDataHasHarq = 15;
                                pLocalNodeInfos->rbResourceAlloc.rbLenOfDataHasHarq = 35;
                                pLocalNodeInfos->rbResourceAlloc.rbTypeNoHarq = 2; //type0
                                break;
                            default: // 20M
                                pLocalNodeInfos->rbResourceAlloc.rbTypeHasHarq = 5; //type2,localize,20M
                                pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfHarq = 0;
                                pLocalNodeInfos->rbResourceAlloc.rbLenOfHarq = 50;
                                pLocalNodeInfos->rbResourceAlloc.rbStartIdxOfDataHasHarq = 50;
                                pLocalNodeInfos->rbResourceAlloc.rbLenOfDataHasHarq = 50;
                                pLocalNodeInfos->rbResourceAlloc.rbTypeNoHarq = 2;  //type0,20M
                                break;                                 
                        }
                        //todo,write bandWidth to EEPROM and reset
                    }else{
                        //read bandWidth
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->bw;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nbandWidth is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                          
                    }
                }
            break;
            case AT_CMD_SCFG_CODE_macAddr:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write macAddr
                        memcpy(pLocalNodeInfos->mac, pAT_Scfg_Params_Def->commandParams, 6);
                        //todo,write macAddr to EEPROM and reset
                    }else{
                        //read macAddr
                        memcpy(pAT_Scfg_Params_Def->commandParams, pLocalNodeInfos->mac, 6);
                        //send to at channel
                        charcopy((u8 *)macAddr, (u8 *)pAT_Scfg_Params_Def->commandParams, 6);
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nmacAddr is \"%s\"\r\n",macAddr);                        
                        AT_send_text(result_str,strlen(result_str));  
                    }
                }
            break;
            case AT_CMD_SCFG_CODE_rfPowerAtten:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write rfPowerAtten
                        pLocalNodeInfos->txPower = (u16)pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write rfPowerAtten to EEPROM and reset
                    }else{
                        //read rfPowerAtten
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->txPower;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nrfPowerAtten is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str)); 
                    }
                }            
            break;
            case AT_CMD_SCFG_CODE_rfFreq:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write rfFreq
                        pLocalNodeInfos->freqBand = pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write rfFreq to EEPROM and reset
                    }else{
                        //read rfFreq
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->freqBand;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nrfFreq is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                         
                    }
                } 
            break;
            case AT_CMD_SCFG_CODE_antenna:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write antenna
                        pLocalNodeInfos->tx_ante_bitmap = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        pLocalNodeInfos->rx_ante_bitmap = (u8)pAT_Scfg_Params_Def->commandParams[1];
                        //todo,write antenna to EEPROM and reset
                    }else{
                        //read antenna
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->tx_ante_bitmap;
                        pAT_Scfg_Params_Def->commandParams[1] = pLocalNodeInfos->rx_ante_bitmap;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\ntx antenna is %d, rx antenna is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0],(int)pAT_Scfg_Params_Def->commandParams[1]);                        
                        AT_send_text(result_str,strlen(result_str)); 
                    }
                } 
            break;
            case AT_CMD_SCFG_CODE_mcs:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write mcs
                        global_max_mcs = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write mcs to EEPROM and reset
                    }else{
                        //read mcs
                        pAT_Scfg_Params_Def->commandParams[0] = global_max_mcs;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nmcs is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));
                    }
                }  
            break;
            case AT_CMD_SCFG_CODE_tm:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write tm
                        l1c.tm = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        //pLocalNodeInfos->tm = (u8)pAT_Scfg_Params_Def->commandParams[0];						
                        //l1c.tm = pLocalNodeInfos->tm;
                        //todo,write tm to EEPROM and reset
                    }else{
                        //read tm
                        //pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->tm;
						pAT_Scfg_Params_Def->commandParams[0] = l1c.tm;

                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\ntm is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                }             
            break;
            case AT_CMD_SCFG_CODE_agcRefLevel:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write agcRefLevel
                        //agcRefLevel = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        pLocalNodeInfos->agcRefLevel = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write tm to EEPROM and reset
                    }else{
                        //read agcRefLevel
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->agcRefLevel;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nagcRefLevel is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                }             
            break;
            case AT_CMD_SCFG_CODE_psLogLevel:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write psLogLevel
                        if(pAT_Scfg_Params_Def->commandParams[0] == MODULE_MAX){  //set all module log level
                            memset(logModuleCfg, pAT_Scfg_Params_Def->commandParams[1], MODULE_MAX);
                        }else{
                            logModuleCfg[pAT_Scfg_Params_Def->commandParams[0]] = pAT_Scfg_Params_Def->commandParams[1];
                        }
                    }else{
                        //read psLogLevel
                        strTotalLen = 0;
                        for(j = MODULE_TXMAC; j < MODULE_MAX; j++){
                            if(j == MODULE_TXMAC){
                                strSegLen = snprintf((char *)(result_str + strTotalLen), MAX_RESULT_STRING_LEN, "\r\n%s:%d",moduleId[j-1],logModuleCfg[j]);
                            }else{
                                strSegLen = snprintf((char *)(result_str + strTotalLen), MAX_RESULT_STRING_LEN, ",%s:%d",moduleId[j-1],logModuleCfg[j]);
                            }
                            strTotalLen = strTotalLen + strSegLen;
                        }
                        //send to at channel
                        snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, "\r\n");                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                } 

            break;
            case AT_CMD_SCFG_CODE_dspLogLevel:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write dspLogLevel
                        if(pAT_Scfg_Params_Def->commandParams[0] == DSP_MODULE_LAST){  //set all module log level
                            memset(dspLogModuleCfg, pAT_Scfg_Params_Def->commandParams[1], DSP_MODULE_LAST);
                        }else{
                            dspLogModuleCfg[pAT_Scfg_Params_Def->commandParams[0]] = pAT_Scfg_Params_Def->commandParams[1];
                        }
                        
                        //send message to L1c
                        if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(APP_L1C_DSPLOG_CONFIG_MSG_S), 0, __func__, __LINE__))
						{
                            memcpy(((APP_L1C_DSPLOG_CONFIG_MSG_S *)pMsgBody)->dspLogLevel,dspLogModuleCfg, DSP_MODULE_LAST);
                            ps_SendMsg(APP_TASK_ID, APP_L1C_DSPLOG_CONFIG, L1C_TASK_ID, (u32*)pMsgBody, sizeof(APP_L1C_DSPLOG_CONFIG_MSG_S));
                        }else{
                            AT_Send_Error(AT_ERROR_DSPLOG_SETFAIL);
                            //return;
                        }

                    }else{
                        //read dspLogLevel
                        strTotalLen = 0;
                        for(j = DSP_MODULE_GLMOD; j < DSP_MODULE_LAST; j++){
                            if(j == DSP_MODULE_GLMOD){
                                strSegLen = snprintf((char *)(result_str + strTotalLen), MAX_RESULT_STRING_LEN, "\r\n%s:%d",dspModuleId[j],dspLogModuleCfg[j]);
                            }else{
                                strSegLen = snprintf((char *)(result_str + strTotalLen), MAX_RESULT_STRING_LEN, ",%s:%d",dspModuleId[j],dspLogModuleCfg[j]);
                            }
                            strTotalLen = strTotalLen + strSegLen;
                        }
                        //send to at channel
                        snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, "\r\n");                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                }             

            break;
            case AT_CMD_SCFG_CODE_dspPrivateCfg:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write dspPrivateReg                        
                        memcpy(dspPrivateReg, pAT_Scfg_Params_Def->commandParams, sizeof(u32)*8);                            
                        //send message to L1c
                        if(TX_SUCCESS == osalBlockGetApi((void**)&pMsgBody, MSG_BLOCK, sizeof(APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S), 0, __func__, __LINE__))
						{
                            memcpy(((APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S *)pMsgBody)->dspPrivateReg, dspPrivateReg, sizeof(u32) * 8);
                            ps_SendMsg(APP_TASK_ID, APP_L1C_DSP_PRIVATE_REG_CONFIG, L1C_TASK_ID, (u32*)pMsgBody, sizeof(APP_L1C_DSP_PRIVATE_REG_CONFIG_MSG_S));
                        }else{
                            AT_Send_Error(AT_ERROR_DSP_PRIVATE_REG_SETFAIL);
                            //return;
                        }

                    }else{
                        //read dspPrivateReg
                        strTotalLen = 0;
                        for(j = 0; j < 8; j++){
                            if(j == 0){
                                strSegLen = snprintf((char *)(result_str + strTotalLen), MAX_RESULT_STRING_LEN, "\r\nREG%ld:0X%08lX",j,dspPrivateReg[j]);
                            }else{
                                strSegLen = snprintf((char *)(result_str + strTotalLen), MAX_RESULT_STRING_LEN, ",REG%ld:0X%08lX",j,dspPrivateReg[j]);
                            }
                            strTotalLen = strTotalLen + strSegLen;
                        }
                        //send to at channel
                        snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, "\r\n");                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                } 
            break;
            case AT_CMD_SCFG_CODE_rbResourceCfg:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write rbResouceAllocation
                        pRbResourceAlloc = (&(pLocalNodeInfos->rbResourceAlloc));
                        pRbResourceAlloc->rbTypeHasHarq    = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        pRbResourceAlloc->rbStartIdxOfHarq = (u8)pAT_Scfg_Params_Def->commandParams[1];
                        pRbResourceAlloc->rbLenOfHarq      = (u8)pAT_Scfg_Params_Def->commandParams[2];
                        pRbResourceAlloc->rbStartIdxOfDataHasHarq = (u8)pAT_Scfg_Params_Def->commandParams[3];
                        pRbResourceAlloc->rbLenOfDataHasHarq = (u8)pAT_Scfg_Params_Def->commandParams[4];
                        pRbResourceAlloc->rbTypeNoHarq       = (u8)pAT_Scfg_Params_Def->commandParams[5];
                        if(pRbResourceAlloc->rbTypeNoHarq < 3){  //type0
                            pRbResourceAlloc->rbAllocOfDataNoHarq.rbgBitMap = pAT_Scfg_Params_Def->commandParams[6];
                        }else{                                   //type2
                            pRbResourceAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbStartIdxOfDataNoHarq = (u8)pAT_Scfg_Params_Def->commandParams[6];
                            pRbResourceAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbLenOfDataNoHarq      = (u8)pAT_Scfg_Params_Def->commandParams[7];
                        }
                        
                        //bw must be match with rb allocaiton
                        pLocalNodeInfos->bw = (pRbResourceAlloc->rbTypeNoHarq % 3);
                        //todo,write tm to EEPROM and reset
                    }else{
                        //read rbResourceAllocation
                        pRbResourceAlloc = (&(pLocalNodeInfos->rbResourceAlloc));
                        //reg1
                        strTotalLen = 0; 
                        strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, "\r\nRB resource configuation:rbTypeHasHarq:%d",(int)pRbResourceAlloc->rbTypeHasHarq);
                        strTotalLen = strTotalLen + strSegLen;
                        //reg2
                        strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbStartIdxOfHarq:%d",(int)pRbResourceAlloc->rbStartIdxOfHarq);
                        strTotalLen = strTotalLen + strSegLen;
                        //reg3
                        strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbLenOfHarq:%d",(int)pRbResourceAlloc->rbLenOfHarq);
                        strTotalLen = strTotalLen + strSegLen;
                        //reg4
                        strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbStartIdxOfDataHasHarq:%d",(int)pRbResourceAlloc->rbStartIdxOfDataHasHarq);
                        strTotalLen = strTotalLen + strSegLen;
                        //reg5
                        strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbLenOfDataHasHarq:%d",(int)pRbResourceAlloc->rbLenOfDataHasHarq);
                        strTotalLen = strTotalLen + strSegLen;
                        //reg6
                        strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbTypeNoHarq:%d",(int)pRbResourceAlloc->rbTypeNoHarq);
                        strTotalLen = strTotalLen + strSegLen;
                        if(pRbResourceAlloc->rbTypeNoHarq < 3){
                            //reg7
                            strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbgBitMap:0X%08X",(int)pRbResourceAlloc->rbAllocOfDataNoHarq.rbgBitMap);
                            strTotalLen = strTotalLen + strSegLen;
                        }else{
                            //reg7
                            strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbStartIdxOfDataNoHarq:%d",(int)pRbResourceAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbStartIdxOfDataNoHarq);
                            strTotalLen = strTotalLen + strSegLen;
                            //reg8
                            strSegLen = snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, ",rbLenOfDataNoHarq:%d",(int)pRbResourceAlloc->rbAllocOfDataNoHarq.rbType2Alloc.rbLenOfDataNoHarq);
                            strTotalLen = strTotalLen + strSegLen;
                        }
                        snprintf((char *)result_str+strTotalLen, MAX_RESULT_STRING_LEN, "\r\n");                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                } 
            break;
            case AT_CMD_SCFG_CODE_harqCfg:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write harqProcessNum
                        pLocalNodeInfos->harqProcessNum = (u8)pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write harqProcessNum to EEPROM and reset
                    }else{
                        //read harqProcessNum
                        pAT_Scfg_Params_Def->commandParams[0] = pLocalNodeInfos->harqProcessNum;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nmax harq process number is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                } 
            break;
            case AT_CMD_SCFG_CODE_cipherMode:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
                    if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
                        //write cipherMode
                        cipherMode = pAT_Scfg_Params_Def->commandParams[0];
                        //todo,write cipherMode to EEPROM and reset
                    }else{
                        //read harqProcessNum
                        pAT_Scfg_Params_Def->commandParams[0] = cipherMode;
                        //send to at channel
                        snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\ncipherMode is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);                        
                        AT_send_text(result_str,strlen(result_str));                        
                    }
                } 
            break;
#ifndef WIN32
            case AT_CMD_SCFG_CODE_whiteBoxFlag:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){
                    if(pAT_Scfg_Params_Def->subCommandType == 0){
                        #ifndef NO_FILTER_FOR_WHITE_BOX
                        whiteBoxFlag = pAT_Scfg_Params_Def->commandParams[0];
                        #endif
                    
                        plLog(INF, "whiteBoxFlag is %u", whiteBoxFlag);
                    }
                }
            break;
            case AT_CMD_SCFG_CODE_rfPlatform:
                if(pAT_Scfg_Params_Def->subCommandVal == 1){
                    if(pAT_Scfg_Params_Def->subCommandType == 0){
                        int rsult = ps_nvm_read(AT_CMD_TASK_ID,NVM_RF_CALIBRATION,&rf_calibration,sizeof(RF_Calibration_STRU_t));
                        if (rsult){
                            plLog(ERR, "rfPlatform nvm read Error %u", rsult);
                            ret = AT_RESULT_ERROR;
                        }else{
                            g_rfPlatform = (uint16_t)pAT_Scfg_Params_Def->commandParams[0];
                            if(rf_calibration.u16RFPlatform != g_rfPlatform){
                                rf_calibration.u16RFPlatform = pAT_Scfg_Params_Def->commandParams[0];
                                rsult = ps_nvm_write(AT_CMD_TASK_ID,NVM_RF_CALIBRATION,&rf_calibration,sizeof(RF_Calibration_STRU_t),1);
                            }
                            if(rsult){
                                plLog(ERR, "rfPlatform nvm write Error %u", rsult);
                                ret = AT_RESULT_ERROR;
                            }else{
                                plLog(INF, "rfPlatform is %u, write back OK", g_rfPlatform);
                            }
                        }
                    }
                }
            break;
            case AT_CMD_SCFG_CODE_tmMode:
				if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
					if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
						//write tmMode
						tmMode = (u8)pAT_Scfg_Params_Def->commandParams[0];
					}else{
						//read tmMode
						pAT_Scfg_Params_Def->commandParams[0] = tmMode;
						//send to at channel
						snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\ntmMode is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);
						AT_send_text(result_str,strlen(result_str));
					}
				}
				break;
#endif
#if defined(WDT_ENABLE_SYS) || defined(WDT_ENABLE_RTL)
            case AT_CMD_SCFG_CODE_wdtType:
				if(pAT_Scfg_Params_Def->subCommandVal == 1){  //subcommand is valid
					if(pAT_Scfg_Params_Def->subCommandType == 0){  //subcommand is write
						int type = pAT_Scfg_Params_Def->commandParams[0];
						if (wdt_type != type)
						{
							WatchdogStop();
							WatchdogStart(type);
						}
					}else{
						//read wdtType
						pAT_Scfg_Params_Def->commandParams[0] = wdt_type;
						//send to at channel
						snprintf((char *)result_str, MAX_RESULT_STRING_LEN, "\r\nwdtType is %d\r\n",(int)pAT_Scfg_Params_Def->commandParams[0]);
						AT_send_text(result_str,strlen(result_str));
					}
				}
				break;
#endif
            default:
            break;
        }
    }

    //
    AT_send_result(ret);
}
/*****************************************************************************
*  Function:   processing function of AT+startChanQualityStatistics
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger node to open or close chan quality statistics
*
*****************************************************************************/
extern void AT_Handle_startChanQualityStatistics(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_startChanQualityStatistics_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_startChanQualityStatistics_other(action);
        break;
    }
}


/*****************************************************************************
*  Function:   processing function of AT+startPduRecvStatistics
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger node to open or close pdu receiving statistics
*
*****************************************************************************/
extern void AT_Handle_startPduRcvStatistics(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_startPduRcvStatistics_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_startPduRcvStatistics_other(action);
        break;
    }
}

/*****************************************************************************
*  Function:   processing function of AT+fixMcsSet
*
*  Parameters:
*
*  Returns:    void
*
*  Description: AT trigger node to set fix mcs value
*
*****************************************************************************/

extern void AT_Handle_fixMcsSet(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_fixMcsSet_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_fixMcsSet_other(action);
        break;
    }
}

/*****************************************************************************
*  Function:  
*
*  Parameters: 
*
*  Returns:    
*              
*  Description:
*
*****************************************************************************/
extern void AT_Handle_AFC(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
#ifndef WIN32
    char cgmi_text[128] = {'\0'};
    char *pParams = pCmdStr;
    u32 para1;
    RF_Calibration_STRU_t rf_calibration = { 0 };
    int rsult = 0;

    switch (action) 
    {
    case AT_COMMAND_EXECUTE:
        //read config and update afc
        rsult = ps_nvm_read(AT_CMD_TASK_ID,NVM_RF_CALIBRATION,&rf_calibration,sizeof(RF_Calibration_STRU_t));
        if (rsult)
        {
            sprintf(cgmi_text, "\r\nread rf_calibration ERROR\r\n");
        }
        else
        {
            if(rf_calibration.u16RFPlatform >= RF_PLATFORM_ZYNQ_MAX){ //set a safe value if necessary
#if defined(ZYNQ7S)
                rf_calibration.u16RFPlatform = RF_PLATFORM_ZYNQ_7100_2_Band;
#else
                rf_calibration.u16RFPlatform = RF_PLATFORM_ZYNQ_ULTRA;
#endif
            }else{
#ifndef ZYNQ7035
#if defined(ZYNQ7S)
                rf_calibration.u16RFPlatform = RF_PLATFORM_ZYNQ_7100_2_Band;
#else
                rf_calibration.u16RFPlatform = RF_PLATFORM_ZYNQ_ULTRA;
#endif
#endif
            // if platform is ZYNQ7035 defined and value is not illegal. just leave it there.
            }
            pParams = AT_find_token(pCmdStr, "=");
            pParams = AT_get_int(pParams,(int*)&para1);
            rf_calibration.u16AfcInitCtrlWord = para1;
            rsult = ps_nvm_write(AT_CMD_TASK_ID,NVM_RF_CALIBRATION,&rf_calibration,sizeof(RF_Calibration_STRU_t),1);
            if (rsult)
                sprintf(cgmi_text, "\r\nERROR\r\n");
            else
            {
                sprintf(cgmi_text, "\r\nOK\r\n");
                extern RF_Calibration_STRU_t *g_pRfConfig;
                g_pRfConfig->u16AfcInitCtrlWord = para1;
            }
        }
        AT_send_text(cgmi_text, strlen(cgmi_text));

        break;

    case AT_COMMAND_READ:
        rsult = ps_nvm_read(AT_CMD_TASK_ID,NVM_RF_CALIBRATION,&rf_calibration,sizeof(RF_Calibration_STRU_t));
        sprintf(cgmi_text, "\r\n+AFC: %x\r\n",rf_calibration.u16AfcInitCtrlWord);
        AT_send_text(cgmi_text, strlen(cgmi_text));
        break;

    case AT_COMMAND_TEST:
        AT_send_result(AT_RESULT_OK);
        break;
    }

#endif
}

/*****************************************************************************
*  Function:  AT_Handle_RST
*
*  Parameters:
*
*  Returns:
*
*  Description:
*
*****************************************************************************/
void AT_Handle_RST(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
#ifndef WIN32
	char text[32] = {'\0'};

    switch (action)
    {
    case AT_COMMAND_EXECUTE:
    	sprintf(text, "\r\nOK\r\nReboot......\r\n");
    	AT_send_text(text, strlen(text));
    	tx_thread_sleep(100);
    	SoftwareReset();
        break;

    case AT_COMMAND_READ:
        break;

    case AT_COMMAND_TEST:
        AT_send_result(AT_RESULT_OK);
        break;
    }
#endif
}
/*****************************************************************************
*  Function:  AT_Handle_DUMPE
*
*  Parameters:
*
*  Returns:
*
*  Description:
*
*****************************************************************************/
void AT_Handle_DUMPE(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
#ifndef WIN32
	char text[64] = {'\0'};
    char *pParams = pCmdStr;
    u32 para1;
   
    
    switch (action)
    {
    case AT_COMMAND_EXECUTE:
        
        pParams = AT_find_token(pCmdStr, "=");
        pParams = AT_get_int(pParams,(int*)&para1);

        sprintf(text, "\r\nOK\r\n dump exceptions......\r\n");
        AT_send_text(text, strlen(text));

        if (para1 == 99)
        {
            clear_flash_exception_info(1);

            clear_phy_flash_exception_info();
                 
            sprintf(text, "\r\nOK\r\n clear exceptions......\r\n");
            AT_send_text(text, strlen(text));
            break;
        }
        #if 1
        u32 value;
        if (para1 == 11)
        {
            //clear_flash_exception_info(0);
            //EXCEPTION_DATA_ABORT
            *((u32*)(0x1000000)) = 0xaa;
            break;
        }
        if (para1 == 12)
        {
            int para2 = 0x10100000;
            if (pParams)
                pParams = AT_get_int(pParams,(int*)&para2);
            *((u32*)(para2)) = 0x55aa;
            sprintf(text, "\r\nOK\r\n reg:0x%lx......\r\n",*((u32*)(para2)));
            AT_send_text(text, strlen(text));
            return;
        }
        if (para1 == 22)
        {
            //clear_flash_exception_info(0);
            //EXCEPTION_PREFETCH_ABORT

            
            //Error: invalid literal constant: pool needs to be closer
            //__asm__ volatile ("ldr r0, =0xDEADBEEF");
            //__asm__ volatile ("bx r0"); 

            
            asm volatile ("ldr pc, =0x00000000");
            break;
        }
        if (para1 == 33)
        {   
            //clear_flash_exception_info(0);
            //EXCEPTION_UNDEFINED_INSTRUCTION
            __asm__ volatile ("MRC p15, 2, %0, c10, c2, 0" : "=r" (value));
            break;
        }
        if (para1 == 44)
        {   
            //EXCEPTION_RESET
            ((void(*)())0x10000000)();
        }

        if ((para1 == 55))
        {
           extern unsigned int glWatchDogRebootFlag;
           glWatchDogRebootFlag = 0x5a5a5a5a; 
        }
        if ((para1 == 77))
        {
            char buffer[32];
            int len = 96;

            if (pParams)
            pParams = AT_get_int(pParams,(int*)&len);            

            memset(buffer,'5',len);

            printf("buffer:%s\r\n",buffer);           
        }

        extern void printTaskStackInfo();
        printTaskStackInfo();

        #endif
        dump_flash_exception_info();
        dump_flash_phy_exception_info();
        
        break;

    case AT_COMMAND_READ:
    {
        u16 psExceptionTotalCnt = getTotalExceptionCnt(1);
        u16 dspExceptionTotalCnt = getTotalExceptionCnt(0);

        sprintf(text, "total exceptions:%d,%d",psExceptionTotalCnt,dspExceptionTotalCnt);
        AT_send_text(text, strlen(text));
        AT_send_result(AT_RESULT_OK);

        plLog(INF, "total exceptions:%d,%d\r\n",psExceptionTotalCnt,dspExceptionTotalCnt);
    }break;

    case AT_COMMAND_TEST:
        AT_send_result(AT_RESULT_OK);
        break;
    }
#endif
}



/*****************************************************************************
*  Function:  AT_Handle_traceport
*
*  Parameters:
*
*  Returns:
*
*  Description:
*
*****************************************************************************/
#ifndef ZYNQ7035
void AT_Handle_traceport(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    char *pParams = pCmdStr;
    u32 para1;
    char buffer[64]={0};

    switch (action)
    {
    case AT_COMMAND_EXECUTE:
        pParams = AT_find_token(pCmdStr, "=");
        pParams = AT_get_int(pParams,(int*)&para1);
        if(para1>1 && para1<0)
        {
            AT_send_result(AT_RESULT_ERROR);
        }
        else
        {
            updateNodeConfigInfo(UPDATE_TYPE_TRACE_PORT,para1,0);
            AT_send_result(AT_RESULT_OK);
        }

        break;
    case AT_COMMAND_READ:
    {
#ifndef WIN32
        sprintf(buffer, "\r\n+traceport: %d\r\n",gst_nw_flash_mirror.nodeConfigInfo.trace_port);
        AT_send_text(buffer, strlen(buffer));
#endif
    }
        break;

    case AT_COMMAND_TEST:
        sprintf(buffer, "\r\n value=(0~1)");
        AT_send_text(buffer, strlen(buffer));
        AT_send_result(AT_RESULT_OK);
        break;
    }
}
#endif

/*****************************************************************************
*  Function:  AT_Handle_logpendctrl
*
*  Parameters:
*  Returns:
*
*  Description:
*
*****************************************************************************/
void AT_Handle_logpendctrl(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
	char text[64] = {'\0'};
    char *pParams = pCmdStr;
    u32 moduleBitMap,cmdBitMap;

    
    switch (action)
    {
    case AT_COMMAND_EXECUTE:
        
        pParams = AT_find_token(pCmdStr, "=");
        pParams = AT_get_int(pParams,(int*)&moduleBitMap);
        pParams = AT_get_int(pParams,(int*)&cmdBitMap);

        trace_control_init();
        trace_cmdPorc(moduleBitMap,cmdBitMap);

        sprintf(text, "\r\nOK\r\n");
        AT_send_text(text, strlen(text));
        
        break;

    case AT_COMMAND_READ:
        break;

    case AT_COMMAND_TEST:
        AT_send_result(AT_RESULT_OK);
        break;
    }

}

/*****************************************************************************
*  Function:  AT_Handle_EXPORT
*
*  Parameters:
*
*  Returns:
*
*  Description:
*
*****************************************************************************/
extern u32 gul_fxErrorBitmapValue;
extern int glSdWriteSpeedRate;
void AT_Handle_exportSdLog(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
#ifndef WIN32
#if defined(ZYNQ7S) || defined(ZYNQ7035)
	char text[64] = {'\0'};
    char *pParams = pCmdStr;
    u32 para1;
    

    switch (action)
    {
    case AT_COMMAND_EXECUTE:
        
        pParams = AT_find_token(pCmdStr, "=");
        pParams = AT_get_int(pParams,(int*)&para1);

        AT_send_text(text, strlen(text));
       

        if(1 == para1)
        {
            int filesCnt;
            pParams = AT_get_int(pParams,(int*)&filesCnt);
            sd_exportHistoryLogFiles(filesCnt);
        }
        
        if (2 == para1)
        {
            sd_exportCurrLog();
        }

        if (3 == para1)
        {
            int ret = 0;
            ret = clearSdLogFileSystem();
            if(ret)
                AT_send_result(AT_RESULT_ERROR);
            else
                AT_send_result(AT_RESULT_OK);
            
            return;
        }
        if (9 == para1)
            sd_printLogFilesInfo();

         AT_send_result(AT_RESULT_OK);
        
        break;

    case AT_COMMAND_READ:
        sprintf(text, "\r\nErrorBitMap:0x%lx,speedRate:%dKB/s\r\n",gul_fxErrorBitmapValue,glSdWriteSpeedRate);
        AT_send_text(text, strlen(text));
        break;

    case AT_COMMAND_TEST:
        AT_send_result(AT_RESULT_OK);
        break;
    }
#endif    
#endif
}

/*****************************************************************************
*  Function:   processing function of AT+antiIntfChan
*
*  Parameters:
*
*  Returns:    void
*
*  Description: set anti interference channel parameters
*
*****************************************************************************/
extern void AT_Handle_antiIntfChan(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_antiIntfChan_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_antiIntfChan_other(action);
        break;
    }
}


/*****************************************************************************
*  Function:   processing function of AT+intfDecParams
*
*  Parameters:
*
*  Returns:    void
*
*  Description: set the parameters of interference decision period
*
*****************************************************************************/


extern void AT_Handle_intfDecPeriod(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_intfDecPeriod_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_intfDecPeriod_other(action);
        break;
    }
}


/*****************************************************************************
*  Function:   processing function of AT+intfDecNetwork
*
*  Parameters:
*
*  Returns:    void
*
*  Description: set the parameters about network type and resource ratio of up-down link
*
*****************************************************************************/
extern void AT_Handle_intfDecNetwork(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{

    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
            AT_Handle_intfDecNetwork_excute(pCmdStr, pNextState);
        break;
        default:
            AT_Handle_intfDecNetwork_other(action);
        break;
    }
}


/*****************************************************************************
*  Function:   processing function of AT+getBoardBasicInfo
*
*  Parameters:
*
*  Returns:    void
*
*  Description: 
*
*****************************************************************************/
extern void AT_Handle_getBoardBasicInfo(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    char text[64] = {'\0'}; 
    char *pParams = pCmdStr;
    u32 para1;
    int para2 = 0;
    
    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
        pParams = AT_find_token(pCmdStr, "=");
        pParams = AT_get_int(pParams,(int*)&para1);

        if(pParams)
        {
            pParams = AT_get_int(pParams,(int*)&para2);
        }

        app_sendBasicInfoToHost(para1,para2);

        sprintf(text, "\r\nOK\r\n");
        AT_send_text(text, strlen(text));
        
        break;
        default:
            
        break;
    }
}
extern void AT_Handle_devConfig(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    char text[2048] = {'\0'}; 
    int ret = 0;

    
    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
        {
            ret = AT_Handle_devConfig_excute(pCmdStr,pNextState);
            if (ret)
            {
                sprintf(text, "\r\nERROR\r\n");
            }
            else
            {
                sprintf(text, "\r\nOK\r\n");
            }
            
            AT_send_text(text, strlen(text));
        }break;
        case AT_COMMAND_READ:
        {
            sprintf(text, "\r\nOK\r\n");
            AT_Handle_devConfig_query(&text[strlen(text)], sizeof(text)-strlen(text));
            AT_send_text(text, strlen(text));
        }break;
        default:
        {
            sprintf(text, "\r\nERROR\r\n");
            AT_send_text(text, strlen(text));
        }break;
    }
}

/*****************************************************************************
*  Function:
*
*  Parameters:
*
*  Returns:
*
*  Description:
*
*****************************************************************************/
extern void AT_Handle_sbus(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
#ifndef WIN32
    char cgmi_text[128] = {'\0'};
    char *pParams = pCmdStr;
    u32 para1;
    nvmSbus_t nvmSbus = { 0 };
    int rsult = 0;

    switch (action)
    {
    case AT_COMMAND_EXECUTE:
        //read config and update sbus
        rsult = ps_nvm_read(AT_CMD_TASK_ID, NVM_SBUS, &nvmSbus, sizeof(nvmSbus_t));
        if (rsult)
        {
            sprintf(cgmi_text, "\r\nread sbus ERROR\r\n");
        }
        else
        {
            pParams = AT_find_token(pCmdStr, "=");
            pParams = AT_get_int(pParams,(int*)&para1);
            nvmSbus.mode = para1;
            rsult = ps_nvm_write(AT_CMD_TASK_ID,NVM_SBUS, &nvmSbus, sizeof(nvmSbus_t), 1);
            if (rsult)
                sprintf(cgmi_text, "\r\nERROR\r\n");
            else
                sprintf(cgmi_text, "\r\nOK\r\n");
        }
        AT_send_text(cgmi_text, strlen(cgmi_text));
        break;

    case AT_COMMAND_READ:
        rsult = ps_nvm_read(AT_CMD_TASK_ID, NVM_SBUS, &nvmSbus,sizeof(nvmSbus_t));
        sprintf(cgmi_text, "\r\n+sbus: %ld\r\n", nvmSbus.mode);
        AT_send_text(cgmi_text, strlen(cgmi_text));
        
        break;

    case AT_COMMAND_TEST:
        AT_send_result(AT_RESULT_OK);
        break;
    }

#endif
}

extern void AT_Handle_caliConfig(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    char text[128] = {'\0'}; 
    int ret = 0;

    
    //processing according to action
    switch(action){
        case AT_COMMAND_EXECUTE:
        {
            ret = AT_Handle_caliConfig_excute(pCmdStr,pNextState);
            if (ret)
            {
                sprintf(text, "\r\nERROR\r\n");
            }
            else
            {
                sprintf(text, "\r\nOK\r\n");
            }
            
            AT_send_text(text, strlen(text));
        }break;
        case AT_COMMAND_READ:
        {
            sprintf(text, "\r\nOK\r\n");
            AT_Handle_caliConfig_query(&text[strlen(text)], sizeof(text)-strlen(text));
            AT_send_text(text, strlen(text));
        }break;
        default:
        {
            sprintf(text, "\r\nERROR\r\n");
            AT_send_text(text, strlen(text));
        }break;
    }
}


extern void AT_Handle_serialBusConfig(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)
{
    char text[1024] = {'\0'}; 

    switch(action)
    {
        case AT_COMMAND_EXECUTE:
        {
            AT_Handle_serialBusConfig_excute(pCmdStr,pNextState);
        }break;
        case AT_COMMAND_READ:
        {
            querySerialConfigInfo(text,sizeof(text));
            sprintf(&text[strlen(text)], "\r\nOK\r\n");
            AT_send_text(text, strlen(text));
        }break;
        default:
        {
            sprintf(text, "\r\nERROR\r\n");
            AT_send_text(text, strlen(text));
        }break;
    }    
   
}


