/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "at_common.h"

/* define the table of all at commands */
#define AT_CMD_DEF(cmd,ctrlFlag) {AT_CMD_CODE_##cmd, #cmd, AT_Handle_##cmd,ctrlFlag},

const tAT_Command_Def AT_Command_Table[AT_CMD_CODE_MAX] = {
#include "at_cmd_list.h"
};


#undef AT_CMD_DEF

/**
 * AT_Command_Name_Compare function compare the two input at commands
 * 
 * @param pInput			 contains the received at command
 *
 * @param pCmdName			 contains the at command to be compared with the received at command.
 *
 * @param extendedCommand    BOOLen to check whether its a extended atcommand or not
 */
static BOOL AT_Command_Name_Compare(const char *pInput, const char *pCmdName)
{
    const char *pInputName;
	u32 inputNameLength;


	pInputName = pInput;
	inputNameLength = 0;

	while (*pInputName && *pInputName != '=' && *pInputName != '?' && *pInputName != '\r' && *pInputName != '*')
	{
		pInputName++;
		inputNameLength++;
	}

	/* compare the lengths of the names */
	if (strlen(pCmdName) != inputNameLength || !inputNameLength)
	{
		return FALSE;
	}
    
	
    while ( inputNameLength-- )
    {
		if (toupper(*pInput++) != toupper(*pCmdName++))
		{
			return FALSE;
		}

    }

    return TRUE;
}

/**
 * AT_Command_Parse parse the input string and call the apporpriate handler for the inpur AT command.
 * 
 * @param pInputStr			 contains the received at command and its parameters
 */
extern void AT_Command_Parse(char *pInputStr, u32 *pNextState)
{
	char *pCmd = NULL;
	char *delimiter = ";\r";
	u32 i;
	tAT_Command_Action action;

	/* go past the 'AT' in the beginning of input */
	if (*pInputStr == '\n')
    {
        pInputStr+=3;
    }
    else
    {
        pInputStr+=2;
    }

	pCmd = strtok(pInputStr, delimiter);

	/* check for the leading '+' for extended commands */
	if (*pCmd == '+' || *pCmd == '%' || *pCmd == '^')
	{
		pCmd++;

		if (strstr(pCmd, "=?")) 
		{
			/* test command */
			action = AT_COMMAND_TEST;

		}
		else if (strstr(pCmd, "="))
		{
			/* read command */
			action = AT_COMMAND_EXECUTE;
		}
		else if (strstr(pCmd, "?")) 
		{
			/* execute/set command */
			action = AT_COMMAND_READ;
		}
		else
		{
			action = AT_COMMAND_EXECUTE;
			
		}
	}
	else
	{
		action = AT_COMMAND_EXECUTE;
	}

	/* find the command in the table */
	for (i=0; i < AT_CMD_CODE_MAX; i++)
	{
		if (AT_Command_Name_Compare(pCmd, AT_Command_Table[i].command_name))
		{
			/* command found, call the handler function */            
			AT_Command_Table[i].handler_fn(pCmd, pNextState, action);

			/* break from loop */
			break;
		}
	}

	if (i==AT_CMD_CODE_MAX)
	{

		char buffer[64] = {0};
			  
	    sprintf(buffer, "\r\nUNKNOWN\r\n");

	    buffer[strlen(buffer)] = '\0';
        
	    AT_send_text(buffer, strlen(buffer));
	}
}


