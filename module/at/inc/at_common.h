/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#if !defined(AT_COMMON_H)
#define AT_COMMON_H

#include <stdio.h>
#include "os_porting.h"
#include "data_type_def.h"
#include "pl_log.h"
#ifndef WIN32
#include "global_types.h"
#include "wdt.h"
#endif


#define AT_MAX_STR_LEN (1024)
#define CHAR_TO_HEX 0x30


/* Contains the types of actions that can be perfromed by an AT command. */
typedef enum
{
	AT_COMMAND_EXECUTE,
	AT_COMMAND_READ,
	AT_COMMAND_TEST

} tAT_Command_Action;

typedef void (*tAT_CommandHandlerFn)(char *pCmdStr, u32 *pNextState, tAT_Command_Action action);

#define AT_CMD_HANDLER(cmd) extern void AT_Handle_##cmd(char *pCmdStr, u32 *pNextState, tAT_Command_Action action)

/* define the command enumeration type of all commands */
#define AT_CMD_DEF(cmd,ctrlFlag) AT_CMD_CODE_##cmd,

typedef enum
{
#include "at_cmd_list.h"
   AT_CMD_CODE_MAX

} tAT_Command_Id;

#undef AT_CMD_DEF

/* declaration of command handler fucntions for all at commands */
#define AT_CMD_DEF(cmd,ctrlFlag) extern void AT_Handle_##cmd(char *pCmdStr, u32 *pNextState, tAT_Command_Action action);

#include "at_cmd_list.h"

/* define the subcommand enumeration type of all subcommands of SCFG */
#undef AT_CMD_DEF

#define AT_CMD_SCFG_DEF(cmd,paramNum) AT_CMD_SCFG_CODE_##cmd,
typedef enum{
    #include "at_cmd_scfg_list.h"
    AT_CMD_SCFG_CODE_MAX
}tAT_Scfg_Command_Id;
#undef AT_CMD_SCFG_DEF

typedef struct
{
	tAT_Command_Id command_id;
	char *command_name;
	tAT_CommandHandlerFn handler_fn;
	u32 ctrlFlag;
} tAT_Command_Def;

typedef char * (*tAT_scfgCmdHandlerFn)(char *str,  u8 *paramVld);
typedef struct
{
	tAT_Scfg_Command_Id commandId;   //sub command id
	char *commandName;               //sub command name
	u8   paramNum;                   //number of parameters
    tAT_scfgCmdHandlerFn handler_fn;
}tAT_Scfg_Command_Def;

typedef struct
{
	u8 subCommandVal    :1;               //sub command flag,0:not valid 1:valid
    u8 subCommandType   :1;               //sub command type,0:write 1:read
    u8 reserved         :6;               //reserved
    u32 commandParams[8];                 //sub command parameters
}tAT_Scfg_Params_Def;


#define AT_CMD_SCFG_DEF(cmd,paramNum) extern char* AT_Handle_scfg_##cmd(char *str, u8 *paramVld);

#include "at_cmd_scfg_list.h"

// define the subcommand enumeration type of all subcommands of SCFG 
#undef AT_CMD_SCFG_DEF


/* Contain the results of the execution of the at command. */
typedef enum
{
   AT_RESULT_OK = 0,
   AT_RESULT_CONNECT = 1,
   AT_RESULT_RING = 2,
   AT_RESULT_NO_CARRIER = 3,
   AT_RESULT_ERROR = 4,
   AT_RESULT_NO_DIALTONE = 6,
   AT_RESULT_BUSY = 7,
   AT_RESULT_NO_ANSWER = 8,
   AT_RESULT_CRING
} tAT_ResultCode;

/* Contain the error code of the at command. */
typedef enum
{
   AT_ERROR_INVALID_PARA = 0,
   AT_ERROR_LOST_PARA = 1,
   AT_ERROR_MEMORY_FAIL = 2,
   AT_ERROR_NOSUPPORT_TEST = 3,
   AT_ERROR_NOCHECK_PARA = 4,
   AT_ERROR_STARTREQUEST_EARLY = 5,
   AT_ERROR_SENDSDU_INERRORSTATUS = 6,
   AT_ERROR_SDUSTATISTIC_INERRORSTATUS = 7,
   AT_ERROR_TM_TXATENNA_NOMATCH = 8,
   AT_ERROR_DSPLOG_SETFAIL = 9,
   AT_ERROR_DSP_PRIVATE_REG_SETFAIL = 10
} tAT_ErrorCode;


extern void AT_Send_Error(u32 error_code);
extern void AT_Command_Parse(char *pInputStr, u32 *pNextState);
extern void AT_send_result(tAT_ResultCode result_code);
extern void AT_send_text(char * pU8text, u32 U8len);
extern void AT_Command_Parse(char *pInputStr, u32 *pNextState);


/* Define Macros for conversion from HEX to Decimal. */
#define IS_HEX_DIGIT(c)  \
	((( c>= '0' ) && (c<= '9')) || ((c >= 'A') && (c <= 'F')))

#define HEX_TO_DECIMAL(c)   \
	c = toupper(c); \
	(c >= 'A') ? (c = c + 10 - 'A') : (c = c - '0') ;


#define HEX_TO_CHAR(a,dest)\
{\
    if(a>=0xa && a<=0xf)\
    {\
        dest = (a-10+'a');\
    }\
    else\
    {\
        dest = a+CHAR_TO_HEX;\
    }\
}

#endif /* AT_COMMON_H */
