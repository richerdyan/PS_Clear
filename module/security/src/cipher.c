/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include "sys_types.h"
#include "cipher.h"
#include "cipher_reg.h"
#include "pl_log.h"

#ifndef WIN32
#include "osal_api.h"
#include "hal_misc_drivers.h"
#endif

/*! Define semaphore for mutually access cipher phy */
OSAL_SEMAPHORE          cipherCmdSem;
OSAL_SEMAPHORE          threadCmdSemAES;
OSAL_SEMAPHORE          threadCmdSemZUC;
OSAL_SEMAPHORE          threadCmdSemSNOW;
unsigned char cipherMode = 1;       /*0 -- disable, 1 -- point to point mode, 2 -- end to end mode*/

#ifndef WIN32
Cipher_Err_code_E cipher_init(void);
Cipher_Err_code_E cipher_intrrupt_init(void);
Cipher_Err_code_E cipher_intrrupt_mask(Cipher_Intr_E nIntr);
Cipher_Err_code_E cipher_intrrupt_maskall(void);
Cipher_Err_code_E cipher_intrrupt_unmask(Cipher_Intr_E nIntr);
Cipher_Err_code_E cipher_intrrupt_clear(Cipher_Intr_E nIntr);
Cipher_Err_code_E cipher_set_timeout(unsigned int ThresID, unsigned int Value);
Cipher_Err_code_E cipher_set_key(KeyAlgorithmId_E AlgID, unsigned int keyTypeIndex, unsigned char* key, unsigned int keyLength);
Cipher_Err_code_E cipher_set_threshold(KeyAlgorithmId_E AlgID, unsigned int ThresID, unsigned char HoldValue);
Cipher_Err_code_E cipher_aes_crypto(CipherCommand CipherCmd,unsigned int intr_flag);
Cipher_Err_code_E cipher_aes_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag);
Cipher_Err_code_E cipher_snow3g_crypto(CipherCommand CipherCmd,unsigned int intr_flag);
Cipher_Err_code_E cipher_zuc_crypto(CipherCommand CipherCmd,unsigned int intr_flag);
Cipher_Err_code_E cipher_snow3g_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag);
Cipher_Err_code_E cipher_zuc_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag);
unsigned char cipher_get_free_entry_num(KeyAlgorithmId_E AlgID);
unsigned char cipher_get_thread_completed_cmd_num(unsigned int ThresID);
unsigned int cipher_get_notfull_entry_num(KeyAlgorithmId_E AlgID);
void crypto_cfg(CipherCommand *CipherCmd, unsigned int *pPlainSdu, unsigned int *pCipherSdu,unsigned int len,KeyAlgorithmId_E AlgID, unsigned int ThresID,unsigned int keyIndex,unsigned int BearerId,unsigned int count);
void integrity_cfg(IntegrityCommand *IntegrityCommand,unsigned int *pDataBuffer, unsigned int *pMacResult,unsigned int len,KeyAlgorithmId_E AlgID, unsigned int ThresID,unsigned int keyIndex,unsigned int BearerId,unsigned int count);

OSAL_EVENT_FLAGS_GRP cipherEventFlag;

//volatile int snow3g_notfull_flag=1;
//volatile int aes_notfull_flag=1;
//volatile int zuc_notfull_flag=1;


//interrupt handler function of cipher
void cipher_irq_handler(void *para)
{
	unsigned int reg_cipher_intr_status;
	reg_cipher_intr_status = (GET_REG(CIPHER_INT_STATUS));
	reg_cipher_intr_status =reg_cipher_intr_status &(~(GET_REG(CIPHER_INT_MASK)));
	if((reg_cipher_intr_status)&(0x00000001<<THREAD0)){
		cipher_intrrupt_clear(THREAD0);
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD1)){
		cipher_intrrupt_clear(THREAD1);
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD2)){
		cipher_intrrupt_clear(THREAD2);
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD3)){
		cipher_intrrupt_clear(THREAD3);		
	}
	if((reg_cipher_intr_status)&(0x00000001<<SNOW3G_Q_FULL)){
		cipher_intrrupt_clear(SNOW3G_Q_FULL);		
	}
	if((reg_cipher_intr_status)&(0x00000001<<SNOW3G_Q_EMPTY)){
		cipher_intrrupt_clear(SNOW3G_Q_EMPTY);		
	}
	if((reg_cipher_intr_status)&(0x00000001<<AES_Q_FULL)){
		cipher_intrrupt_clear(AES_Q_FULL);	
	}
	if((reg_cipher_intr_status)&(0x00000001<<AES_Q_EMPTY)){
		cipher_intrrupt_clear(AES_Q_EMPTY);
	}
	if((reg_cipher_intr_status)&(0x00000001<<ZUC_Q_FULL)){
		cipher_intrrupt_clear(ZUC_Q_FULL);
	}
	if((reg_cipher_intr_status)&(0x00000001<<ZUC_Q_EMPTY)){
		cipher_intrrupt_clear(ZUC_Q_EMPTY);
	}
	if((reg_cipher_intr_status)&(0x00000001<<SNOW3G_DONE)){
		cipher_intrrupt_clear(SNOW3G_DONE);
	}
	if((reg_cipher_intr_status)&(0x00000001<<AES_DONE)){
		cipher_intrrupt_clear(AES_DONE);
	}
	if((reg_cipher_intr_status)&(0x00000001<<ZUC_DONE)){
		cipher_intrrupt_clear(ZUC_DONE);		
	}
	if((reg_cipher_intr_status)&(0x00000001<<SNOW3G_LOSS_DATA)){
		cipher_intrrupt_clear(SNOW3G_LOSS_DATA);
	}
	if((reg_cipher_intr_status)&(0x00000001<<AES_LOSS_DATA)){
		cipher_intrrupt_clear(AES_LOSS_DATA);		
	}
	if((reg_cipher_intr_status)&(0x00000001<<ZUC_LOSS_DATA)){
		cipher_intrrupt_clear(ZUC_LOSS_DATA);			
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD0_TIMEOUT)){
		cipher_intrrupt_clear(THREAD0_TIMEOUT);	
		tx_event_flags_set(&cipherEventFlag,ThreadCmd0TimeOut,TX_OR);
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD1_TIMEOUT)){
		cipher_intrrupt_clear(THREAD1_TIMEOUT);	
		tx_event_flags_set(&cipherEventFlag,ThreadCmd1TimeOut,TX_OR);

	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD2_TIMEOUT)){
		cipher_intrrupt_clear(THREAD2_TIMEOUT);
		tx_event_flags_set(&cipherEventFlag,ThreadCmd2TimeOut,TX_OR);
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD3_TIMEOUT)){
		cipher_intrrupt_clear(THREAD3_TIMEOUT);
		tx_event_flags_set(&cipherEventFlag,ThreadCmd3TimeOut,TX_OR);
	}

	if((reg_cipher_intr_status)&(0x00000001<<SNOW3G_NOTFULL)){
		cipher_intrrupt_clear(SNOW3G_NOTFULL);
		//snow3g_notfull_flag=0;
		tx_event_flags_set(&cipherEventFlag,snow3g_notfull_flag,TX_OR);
	}
	if((reg_cipher_intr_status)&(0x00000001<<AES_NOTFULL)){
		cipher_intrrupt_clear(AES_NOTFULL);
	    //aes_notfull_flag=0;
		tx_event_flags_set(&cipherEventFlag,aes_notfull_flag,TX_OR);
	}
	if((reg_cipher_intr_status)&(0x00000001<<ZUC_NOTFULL)){
		cipher_intrrupt_clear(ZUC_NOTFULL);
		//zuc_notfull_flag=0;
		tx_event_flags_set(&cipherEventFlag,zuc_notfull_flag,TX_OR);
	}
	
	if((reg_cipher_intr_status)&(0x00000001<<THREAD_CMD0)){
		cipher_intrrupt_clear(THREAD_CMD0);
		//ThreadCmd0Finished = 1;
		//osalSemPost(&ThreadCmd0Finished);
		tx_event_flags_set(&cipherEventFlag,ThreadCmd0Finished,TX_OR);

	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD_CMD1)){
		cipher_intrrupt_clear(THREAD_CMD1);
		//ThreadCmd1Finished = 1;
		//osalSemPost(&ThreadCmd1Finished);
		tx_event_flags_set(&cipherEventFlag,ThreadCmd1Finished,TX_OR);
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD_CMD2)){
		cipher_intrrupt_clear(THREAD_CMD2);
		//ThreadCmd2Finished = 1;
		//osalSemPost(&ThreadCmd2Finished);
		tx_event_flags_set(&cipherEventFlag,ThreadCmd2Finished,TX_OR);
	}
	if((reg_cipher_intr_status)&(0x00000001<<THREAD_CMD3)){
		cipher_intrrupt_clear(THREAD_CMD3);
		//ThreadCmd3Finished = 1;
		//osalSemPost(&ThreadCmd3Finished);
		tx_event_flags_set(&cipherEventFlag,ThreadCmd3Finished,TX_OR);
	}
	
}


Cipher_Err_code_E cipher_init(void)
{

	unsigned int status;
	SET_REG(CIPHER_INT_THRES1, 1);
	SET_REG(CIPHER_INT_THRES2, 1);
	SET_REG(CIPHER_INT_THRES3, 1);
	SET_REG(CIPHER_INT_THRES4, 1);
	SET_REG(CIPHER_TIMEROUT0, 0x20000000);
	SET_REG(CIPHER_TIMEROUT1, 0x20000000);
	SET_REG(CIPHER_TIMEROUT2, 0x10000000);
	SET_REG(CIPHER_TIMEROUT3, 0x10000000);
	if(cipher_intrrupt_init()) return CIPHER_RET_ERR;
	
    /* Create the semaphore used by mutually access cipher phy.  */
    status = osalSemCreate(&cipherCmdSem, "cipherCmdSem Semaphore", 1);
    plLog(ERR,"osalSemCreate(%s) status  = %d \n", "cipherCmdSem",status);

	status = osalSemCreate(&threadCmdSemAES, "cipherCmdSem Semaphore", 1);
    plLog(ERR,"osalSemCreate(%s) status  = %d \n", "threadCmdSemAES",status);

	status = osalSemCreate(&threadCmdSemZUC, "cipherCmdSem Semaphore", 1);
    plLog(ERR,"osalSemCreate(%s) status  = %d \n", "threadCmdSemZUC",status);

	status = osalSemCreate(&threadCmdSemSNOW, "cipherCmdSem Semaphore", 1);
    plLog(ERR,"osalSemCreate(%s) status  = %d \n", "threadCmdSemSNOW",status);

    status = osalEventFlagsCreate(&cipherEventFlag,"cipher event Flag");
    plLog(ERR,"cipherEventFlag status  = %d \n", status);

 	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_intrrupt_init(void)
{
    OSAL_STATUS status;
    if(cipher_intrrupt_maskall())  return CIPHER_RET_ERR;
	SET_REG(CIPHER_INT_STATUS, GET_REG(CIPHER_INT_STATUS));
    status =  OSALIsrCreate(CIPHER_INTR_ID,cipher_irq_handler,NULL,NULL);
    if(status!= OS_SUCCESS)
    {
        printf(" CIPHER_INTR_ID create error \r\n");
    }
    OSALIsrEnable(CIPHER_INTR_ID);
 
   	cipher_intrrupt_unmask(THREAD_CMD0);
	cipher_intrrupt_unmask(THREAD0_TIMEOUT);
	//cipher_intrrupt_unmask(SNOW3G_DONE);
	//cipher_intrrupt_unmask(AES_DONE);
	//cipher_intrrupt_unmask(ZUC_DONE);
	
	//cipher_intrrupt_unmask(ZUC_Q_FULL);
	//cipher_intrrupt_unmask(ZUC_LOSS_DATA);
		
	//cipher_intrrupt_unmask(AES_Q_FULL);
	
	//cipher_intrrupt_unmask(SNOW3G_Q_FULL);
				
	//cipher_intrrupt_unmask(SNOW3G_LOSS_DATA);
	cipher_intrrupt_unmask(THREAD_CMD1);
	cipher_intrrupt_unmask(THREAD1_TIMEOUT);
	cipher_intrrupt_unmask(THREAD_CMD2);
	cipher_intrrupt_unmask(THREAD2_TIMEOUT);
	cipher_intrrupt_unmask(THREAD_CMD3);
	cipher_intrrupt_unmask(THREAD3_TIMEOUT);
	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_intrrupt_maskall(void)
{
	SET_REG(CIPHER_INT_MASK, 0xFFFFFFFF);
	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_intrrupt_mask(Cipher_Intr_E nIntr)
{
	if((nIntr<THREAD0)||(nIntr>ZUC_Q_EMPTY))
	{
		return CIPHER_RET_ERR;
	}else
	{
		SET_BIT(CIPHER_INT_MASK, nIntr);
		return CIPHER_RET_OK;
	}
	
}

Cipher_Err_code_E cipher_intrrupt_clear(Cipher_Intr_E nIntr)
{
	if((nIntr<THREAD0)||(nIntr>ZUC_Q_EMPTY))
	{
		return CIPHER_RET_ERR;
	}else
	{
		SET_BIT(CIPHER_INT_STATUS, nIntr);
		return CIPHER_RET_OK;
	}
	
}

Cipher_Err_code_E cipher_intrrupt_unmask(Cipher_Intr_E nIntr)
{
	if((nIntr<THREAD0)||(nIntr>ZUC_Q_EMPTY))
	{
		return CIPHER_RET_ERR;
	}else
	{    
		CLR_BIT(CIPHER_INT_MASK, nIntr);
		return CIPHER_RET_OK;
	}
}

Cipher_Err_code_E cipher_set_timeout(unsigned int ThresID, unsigned int Value)
{
	if(ThresID>3)
	{
		return CIPHER_RET_ERR;
	}
	switch(ThresID)
	{
		case 0:
			SET_REG(CIPHER_TIMEROUT0, Value);
			break;

		case 1:
			SET_REG(CIPHER_TIMEROUT1, Value);
			break;

		case 2:
			SET_REG(CIPHER_TIMEROUT2, Value);
			break;

		case 3:
			SET_REG(CIPHER_TIMEROUT3, Value);
			break;
	}
	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_set_key(KeyAlgorithmId_E AlgID, unsigned int keyTypeIndex, unsigned char* key, unsigned int keyLength)
{

	cipher_cmd_type cmd_type;
	if(keyLength>16)	return CIPHER_RET_ERR;
	
	
	cmd_type.bits.cmdEnable = 0;
	cmd_type.bits.cmdType = 0;
	cmd_type.bits.algID = AlgID;
	cmd_type.bits.keyID = keyTypeIndex;
	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF3, *((unsigned int*)key));
	SET_REG(CIPHER_CMD_BUF2, *((unsigned int*)(key+4)));
	SET_REG(CIPHER_CMD_BUF1, *((unsigned int*)(key+8)));
	SET_REG(CIPHER_CMD_BUF0, *((unsigned int*)(key+12)));
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);
	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_set_threshold(KeyAlgorithmId_E AlgID, unsigned int ThresID, unsigned char HoldValue)
{
	cipher_cmd_type cmd_type;
	cipher_cmd_theshold cmd_theshold;
	if(ThresID>3) return CIPHER_RET_ERR;
	cmd_type.bits.cmdEnable = 1;
	cmd_type.bits.cmdType = 1;
	cmd_type.bits.algID = AlgID;

	cmd_theshold.bits.threadId = ThresID;
	cmd_theshold.bits.thresholdVal = HoldValue;

	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, cmd_theshold.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);
	
	return CIPHER_RET_OK;
}
Cipher_Err_code_E cipher_aes_crypto(CipherCommand CipherCmd, unsigned int intr_flag)
{
	cipher_cmd_type cmd_type;
	cipher_crypto crypto;
	if(CipherCmd.threadId>3) return CIPHER_RET_ERR;
	
	cmd_type.bits.cmdEnable = intr_flag;//1 enable, 0 disable
	cmd_type.bits.cmdType = 2;

	crypto.bits.threadId = CipherCmd.threadId;
	crypto.bits.keyID = CipherCmd.keyIndex;
	crypto.bits.textLen = CipherCmd.plainTextDataLen;
	crypto.bits.bearerId = CipherCmd.BearerId;
	crypto.bits.direction = CipherCmd.isDownlink;

	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, CipherCmd.plainTextData);
	SET_REG(CIPHER_CMD_BUF1, CipherCmd.cipherTextData);
	SET_REG(CIPHER_CMD_BUF2, CipherCmd.count);
	SET_REG(CIPHER_CMD_BUF3, crypto.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);
	
	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_snow3g_crypto(CipherCommand CipherCmd,unsigned int intr_flag)
{
	cipher_cmd_type cmd_type;
	cipher_crypto crypto;
	if(CipherCmd.threadId>3) return CIPHER_RET_ERR;
	
	cmd_type.bits.cmdEnable = intr_flag;//1 enable, 0 disable
	cmd_type.bits.cmdType = 4;

	crypto.bits.threadId = CipherCmd.threadId;
	crypto.bits.keyID = CipherCmd.keyIndex;
	crypto.bits.textLen = CipherCmd.plainTextDataLen;
	crypto.bits.bearerId = CipherCmd.BearerId;
	crypto.bits.direction = CipherCmd.isDownlink;
   
	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, CipherCmd.plainTextData);
	SET_REG(CIPHER_CMD_BUF1, CipherCmd.cipherTextData);
	SET_REG(CIPHER_CMD_BUF2, CipherCmd.count);
	SET_REG(CIPHER_CMD_BUF3, crypto.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);
    
	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_zuc_crypto(CipherCommand CipherCmd,unsigned int intr_flag)
{

	cipher_cmd_type cmd_type;
	cipher_crypto crypto;
	if(CipherCmd.threadId>3) return CIPHER_RET_ERR;
	
	cmd_type.bits.cmdEnable = intr_flag;//1 enable, 0 disable;
	cmd_type.bits.cmdType = 6;
	//cmd_type.val=0x3b0;

	crypto.bits.threadId = CipherCmd.threadId;
	crypto.bits.keyID = CipherCmd.keyIndex;
	crypto.bits.textLen = CipherCmd.plainTextDataLen;
	crypto.bits.bearerId = CipherCmd.BearerId;
	crypto.bits.direction = CipherCmd.isDownlink;

	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, CipherCmd.plainTextData);
	SET_REG(CIPHER_CMD_BUF1, CipherCmd.cipherTextData);
	SET_REG(CIPHER_CMD_BUF2, CipherCmd.count);
	SET_REG(CIPHER_CMD_BUF3, crypto.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);
   return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_zuc_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag)
{
	cipher_cmd_type cmd_type;
	cipher_integrity integrity;
	if(IntegrityCmd.threadId>3) return CIPHER_RET_ERR;

	cmd_type.bits.cmdEnable = intr_flag;
	cmd_type.bits.cmdType = 7;

	integrity.bits.threadId = IntegrityCmd.threadId;
	integrity.bits.keyID = IntegrityCmd.keyIndex;
	integrity.bits.textLen = IntegrityCmd.dataBufferLen;
	integrity.bits.bearerId = IntegrityCmd.BearerId;
	integrity.bits.direction = IntegrityCmd.isDownlink;

	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, IntegrityCmd.dataBuffer);
	SET_REG(CIPHER_CMD_BUF1, IntegrityCmd.macResult);
	SET_REG(CIPHER_CMD_BUF2, IntegrityCmd.count);
	SET_REG(CIPHER_CMD_BUF3, integrity.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);
		

	return CIPHER_RET_OK;
}


Cipher_Err_code_E cipher_aes_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag)
{
	cipher_cmd_type cmd_type;
	cipher_integrity integrity;
	if(IntegrityCmd.threadId>3) return CIPHER_RET_ERR;

	cmd_type.bits.cmdEnable = intr_flag;
	cmd_type.bits.cmdType = 3;

	integrity.bits.threadId = IntegrityCmd.threadId;
	integrity.bits.keyID = IntegrityCmd.keyIndex;
	integrity.bits.textLen = IntegrityCmd.dataBufferLen;
	integrity.bits.bearerId = IntegrityCmd.BearerId;
	integrity.bits.direction = IntegrityCmd.isDownlink;

	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, IntegrityCmd.dataBuffer);
	SET_REG(CIPHER_CMD_BUF1, IntegrityCmd.macResult);
	SET_REG(CIPHER_CMD_BUF2, IntegrityCmd.count);
	SET_REG(CIPHER_CMD_BUF3, integrity.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);

	return CIPHER_RET_OK;
}

Cipher_Err_code_E cipher_snow3g_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag)
{

	cipher_cmd_type cmd_type;
	cipher_integrity integrity;
	if(IntegrityCmd.threadId>3) return CIPHER_RET_ERR;

	cmd_type.bits.cmdEnable = intr_flag;
	cmd_type.bits.cmdType = 5;

	integrity.bits.threadId = IntegrityCmd.threadId;
	integrity.bits.keyID = IntegrityCmd.keyIndex;
	integrity.bits.textLen = IntegrityCmd.dataBufferLen;
	integrity.bits.bearerId = IntegrityCmd.BearerId;
	integrity.bits.direction = IntegrityCmd.isDownlink;
    
	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, IntegrityCmd.dataBuffer);
	SET_REG(CIPHER_CMD_BUF1, IntegrityCmd.macResult);
	SET_REG(CIPHER_CMD_BUF2, IntegrityCmd.count);
	SET_REG(CIPHER_CMD_BUF3, integrity.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);

	return CIPHER_RET_OK;
}



Cipher_Err_code_E cipher_snow3g_cryptoq(CipherCommand CipherCmd)
{

	cipher_cmd_type cmd_type;
	cipher_crypto crypto;
	if(CipherCmd.threadId>3) return CIPHER_RET_ERR;
	
	cmd_type.bits.cmdEnable = 0;
	cmd_type.bits.cmdType = 4;

	crypto.bits.threadId = CipherCmd.threadId;
	crypto.bits.keyID = CipherCmd.keyIndex;
	crypto.bits.textLen = CipherCmd.plainTextDataLen;
	crypto.bits.bearerId = CipherCmd.BearerId;
	crypto.bits.direction = CipherCmd.isDownlink;

	osalSemPend(&cipherCmdSem);
	SET_REG(CIPHER_CMD_BUF0, CipherCmd.plainTextData);
	SET_REG(CIPHER_CMD_BUF1, CipherCmd.cipherTextData);
	SET_REG(CIPHER_CMD_BUF2, CipherCmd.count);
	SET_REG(CIPHER_CMD_BUF3, crypto.val);
	SET_REG(CIPHER_CMD_TYPE, cmd_type.val);
	osalSemPost(&cipherCmdSem);
	
	return CIPHER_RET_OK;
}

unsigned char cipher_get_free_entry_num(KeyAlgorithmId_E AlgID)
{

	if(AlgID == AES)
	{
		return (unsigned char)GET_REG(CIPHER_AES_ENTRY);
	}
	else if(AlgID == SNOW3G) 
	{
		return (unsigned char)GET_REG(CIPHER_SNOW3G_ENTRY);
	}
	else if(AlgID == ZUC)
	{
		return (unsigned char)GET_REG(CIPHER_ZUC_ENTRY);
	}else{
		return (unsigned char)GET_REG(CIPHER_AES_ENTRY);
	}
}

unsigned char cipher_get_thread_completed_cmd_num(unsigned int ThresID)
{
	switch(ThresID)
	{
		case 0:
			return (unsigned char)GET_REG(CIPHER_CMD_CNTR0);

		case 1:
			return (unsigned char)GET_REG(CIPHER_CMD_CNTR1);

		case 2:
			return (unsigned char)GET_REG(CIPHER_CMD_CNTR2);

		case 3:
			return (unsigned char)GET_REG(CIPHER_CMD_CNTR3);
		default:
			return (unsigned char)GET_REG(CIPHER_CMD_CNTR0);
	}
}

void cipher_set_notfull_entry_num(KeyAlgorithmId_E AlgID, unsigned int trig_val)
{

	 if(AlgID == AES)
	{
		SET_REG(CIPHER_AES_NOTFULL,trig_val&0x0000000F);
	}
	else if(AlgID == SNOW3G)
	{
	    SET_REG(CIPHER_SNOW3G_NOTFULL,trig_val&0x0000000F);
	}
    else if(AlgID == ZUC)
	{
	   SET_REG(CIPHER_ZUC_NOTFULL,trig_val&0x0000000F);
	}
    return;
}
unsigned int cipher_get_notfull_entry_num(KeyAlgorithmId_E AlgID)
{

	if(AlgID == AES)
	{
		return (0x0000000f&GET_REG(CIPHER_AES_NOTFULL));
	}
	else if(AlgID == SNOW3G) 
	{
		return (0x0000000f&GET_REG(CIPHER_SNOW3G_NOTFULL));
			}
	else if(AlgID == ZUC)
	{
		return (0x0000000f&GET_REG(CIPHER_ZUC_NOTFULL));
	}else{
		return (0x0000000f&GET_REG(CIPHER_AES_NOTFULL));
	}
	
}

/**
*	Set Key
*	\return whether the key setting operation is successful
*	\param algorithmId, type KeyAlgorithmId
*	\param keyTypeIndex type enum KeyAlgorithmId, the type of the Key
*/
int SetKey(unsigned int algorithmId, unsigned int keyTypeIndex, unsigned char* key, unsigned int keyLength)
{
	Cipher_Err_code_E ret;
	ULONG event;
	switch(algorithmId){
		case SNOW3G:
			osalSemPend(&threadCmdSemSNOW);
			break;
		case AES:
			osalSemPend(&threadCmdSemAES);
			break;
		case ZUC:
			osalSemPend(&threadCmdSemZUC);
			break;
		default:
			break;
	}

   if(cipher_get_free_entry_num(algorithmId)==0) 
	{
		switch (algorithmId)
		{
		case SNOW3G:
			cipher_set_notfull_entry_num(SNOW3G,1);  //setting interupt trigger val
			cipher_intrrupt_unmask(SNOW3G_NOTFULL);	 //unmask interupt
			//while(snow3g_notfull_flag);                 //waiting interupt
			osalEventFlagsGet(&cipherEventFlag,snow3g_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
			cipher_intrrupt_mask(SNOW3G_NOTFULL);
			//snow3g_notfull_flag=1;
			break;
		case AES:
			cipher_set_notfull_entry_num(AES,1);
			cipher_intrrupt_unmask(AES_NOTFULL);
			//while(aes_notfull_flag);                 //waiting interupt
			osalEventFlagsGet(&cipherEventFlag,aes_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
			cipher_intrrupt_mask(AES_NOTFULL);
			//aes_notfull_flag=1;
		    break;
		case ZUC:
			cipher_set_notfull_entry_num(ZUC,1);
			cipher_intrrupt_unmask(ZUC_NOTFULL);
			//while(zuc_notfull_flag);                 //waiting interupt
			osalEventFlagsGet(&cipherEventFlag,zuc_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
			cipher_intrrupt_mask(ZUC_NOTFULL);
			//zuc_notfull_flag=1;
		    break;
		default:
			return CIPHER_RET_ERR;
		}
		
	}	

    ret = cipher_set_key(algorithmId, keyTypeIndex, key, keyLength);
 	switch(algorithmId){
 		case SNOW3G:
 			osalSemPost(&threadCmdSemSNOW);
 			break;
 		case AES:
 			osalSemPost(&threadCmdSemAES);
 			break;
 		case ZUC:
 			osalSemPost(&threadCmdSemZUC);
 			break;
 		default:
 			break;
 	}
	return ret;
}
/**
*	128 EIA1(SNOW3G)Integrity Protection
*	\return the commands executed number
*	\param integrityCmds pointer to command arrays
*	\param numOfIntegrityCmds number of commands needs to be executed
*/
unsigned char CalculateIntegirtyEIA1_HW(IntegrityCommand* integrityCmds, unsigned char numOfIntegrityCmds)
{
	unsigned char freeentry, cmdnum,i;
	ULONG event;
	osalSemPend(&threadCmdSemSNOW);
	freeentry = cipher_get_free_entry_num(SNOW3G);
	/*if(freeentry==0) {
		osalSemPost(&threadCmdSemSNOW);
		return 0;
	}*/
	while(freeentry == 0){
		cipher_set_notfull_entry_num(SNOW3G,1);  //setting interupt trigger val
		cipher_intrrupt_unmask(SNOW3G_NOTFULL);  //unmask interupt
		osalEventFlagsGet(&cipherEventFlag,snow3g_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(SNOW3G_NOTFULL);
		freeentry = cipher_get_free_entry_num(SNOW3G);
	}

	if(freeentry>=numOfIntegrityCmds)
	{
		cmdnum = numOfIntegrityCmds;
	}else
	{
		cmdnum = freeentry;
	}
	for(i = 0; i<cmdnum-1;i++)
	{
		cipher_snow3g_integrity(integrityCmds[i],0);
	}

	cipher_snow3g_integrity(integrityCmds[i],1);
	osalSemPost(&threadCmdSemSNOW);
	switch(integrityCmds[0].threadId){
		case 0:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 1:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd1Finished | ThreadCmd1TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 2:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd2Finished | ThreadCmd2TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 3:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd3Finished | ThreadCmd3TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		default:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
	}
	return cmdnum;
}

/**
*	128 EIA2(AES) Integrity Protection
*	\return the commands executed number
*	\param integrityCmds pointer to command arrays
*	\param numOfIntegrityCmds number of commands needs to be executed
*/
unsigned char CalculateIntegirtyEIA2_HW(IntegrityCommand* integrityCmds, unsigned char numOfIntegrityCmds)
{
	unsigned char freeentry, cmdnum,i;
	ULONG event;
	freeentry = cipher_get_free_entry_num(AES);
	osalSemPend(&threadCmdSemAES);
	/*if(freeentry==0) {
		osalSemPost(&threadCmdSemAES);
		return 0;
	}*/
	while(freeentry == 0){
		cipher_set_notfull_entry_num(AES,1);  //setting interupt trigger val
		cipher_intrrupt_unmask(AES_NOTFULL);  //unmask interupt
		osalEventFlagsGet(&cipherEventFlag,aes_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(AES_NOTFULL);
		freeentry = cipher_get_free_entry_num(AES);
	}
	if(freeentry>=numOfIntegrityCmds)
	{
		cmdnum = numOfIntegrityCmds;
	}else
	{
		cmdnum = freeentry;
	}
	for(i = 0; i<cmdnum-1;i++)
	{
		cipher_aes_integrity(integrityCmds[i],0);
	}
	cipher_aes_integrity(integrityCmds[i],1);
	osalSemPost(&threadCmdSemAES);
	switch(integrityCmds[0].threadId){
		case 0:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 1:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd1Finished | ThreadCmd1TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 2:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd2Finished | ThreadCmd2TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 3:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd3Finished | ThreadCmd3TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		default:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
	}
	return cmdnum;
}

/**
*	128 EEA1(SNOW3G)(De)Cipher
*	\return the commands executed number
*	\param cipherCmds pointer to command arrays
*	\param numOfCipherCmds number of commands needs to be executed
*/
	 

unsigned int CipherDecipherEEA1_HW(CipherCommand* cipherCmds, unsigned int numOfCipherCmds)
{
	unsigned char freeentry, cmdnum,i;
	//CipherCommand  cmd_cfg;
    ULONG event;
	if(numOfCipherCmds>15)
		return 0; 
	//==================== alocate  free entity=====================//
	osalSemPend(&threadCmdSemSNOW);
	freeentry = cipher_get_free_entry_num(SNOW3G);
	/*if(freeentry == 0) {
		osalSemPost(&threadCmdSemSNOW);
		return 0;
	}*/
	while(freeentry == 0){
		cipher_set_notfull_entry_num(SNOW3G,1);  //setting interupt trigger val
		cipher_intrrupt_unmask(SNOW3G_NOTFULL);  //unmask interupt
		osalEventFlagsGet(&cipherEventFlag,snow3g_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(SNOW3G_NOTFULL);
		freeentry = cipher_get_free_entry_num(SNOW3G);
	}
	if(freeentry>=numOfCipherCmds)
	{
		cmdnum = numOfCipherCmds;
	}else 
	{
		/*
		cipher_set_notfull_entry_num(SNOW3G,numOfCipherCmds);  //setting interupt trigger val
		cipher_intrrupt_unmask(SNOW3G_NOTFULL);	 //unmask interupt
		//while(snow3g_notfull_flag);                 //waiting interupt
		osalEventFlagsGet(&cipherEventFlag,snow3g_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(SNOW3G_NOTFULL);
	    //snow3g_notfull_flag=1;
		cmdnum = numOfCipherCmds;
		*/
		cmdnum = freeentry;
	}
    
	for(i = 0; i<cmdnum-1;i++)
	{
  	   cipher_snow3g_crypto(cipherCmds[i],0);
	
	}
    cipher_snow3g_crypto(cipherCmds[i],1);
    osalSemPost(&threadCmdSemSNOW);
		 
    switch(cipherCmds[0].threadId){
		case 0:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 1:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd1Finished | ThreadCmd1TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 2:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd2Finished | ThreadCmd2TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 3:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd3Finished | ThreadCmd3TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		default:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
	}
			       
	return cmdnum;
}

/**
*	 128 EEA2(AES)(De)Cipher
*	\return the commands executed number
*	\param cipherCmds pointer to command arrays
*	\param numOfCipherCmds number of commands needs to be executed
*/
unsigned int CipherDecipherEEA2_HW(CipherCommand* cipherCmds, unsigned int numOfCipherCmds)
{
	    
	unsigned char freeentry, cmdnum,i;
	//CipherCommand  cmd_cfg;
	ULONG event;
	if(numOfCipherCmds>15)
		return 0; 
	//==================== alocate	free entity=====================//
	osalSemPend(&threadCmdSemAES);
	freeentry = cipher_get_free_entry_num(AES);
	/*
	if(freeentry == 0) {
		osalSemPost(&threadCmdSemAES);
		return 0;
	}*/
	while(freeentry == 0){
		cipher_set_notfull_entry_num(AES,1);  //setting interupt trigger val
		cipher_intrrupt_unmask(AES_NOTFULL);  //unmask interupt
		osalEventFlagsGet(&cipherEventFlag,aes_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(AES_NOTFULL);
		freeentry = cipher_get_free_entry_num(AES);
	}
	if(freeentry>=numOfCipherCmds)
	{
		cmdnum = numOfCipherCmds;
	}else 
	{
		/*
		cipher_set_notfull_entry_num(AES,numOfCipherCmds);  //setting interupt trigger val
		cipher_intrrupt_unmask(AES_NOTFULL);  //unmask interupt
		//while(aes_notfull_flag);				 //waiting interupt
		osalEventFlagsGet(&cipherEventFlag,aes_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(AES_NOTFULL);
		//aes_notfull_flag=1;
		cmdnum = numOfCipherCmds;*/
		cmdnum = freeentry;
	}
	for(i = 0; i<cmdnum-1;i++)
	{
		cipher_aes_crypto(cipherCmds[i],0);			
	}
	cipher_aes_crypto(cipherCmds[i],1);
	osalSemPost(&threadCmdSemAES);
	switch(cipherCmds[0].threadId){
		case 0:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 1:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd1Finished | ThreadCmd1TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 2:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd2Finished | ThreadCmd2TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 3:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd3Finished | ThreadCmd3TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		default:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
	}
	return cmdnum;
	    

}

/**
*	128 EIA3(ZUC)Integrity Protection
*	\return the commands executed number
*	\param integrityCmds pointer to command arrays
*	\param numOfIntegrityCmds number of commands needs to be executed
*/
unsigned int CalculateIntegirtyEIA3_HW(IntegrityCommand* integrityCmds, unsigned int numOfIntegrityCmds)
{
	unsigned int freeentry, cmdnum,i;
	ULONG event;
	osalSemPend(&threadCmdSemZUC);
	freeentry = cipher_get_free_entry_num(ZUC);
	/*if(freeentry==0) {
		osalSemPost(&threadCmdSemZUC);
		return 0;
	}*/
	while(freeentry == 0){
		cipher_set_notfull_entry_num(ZUC,1);  //setting interupt trigger val
		cipher_intrrupt_unmask(ZUC_NOTFULL);  //unmask interupt
		osalEventFlagsGet(&cipherEventFlag,zuc_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(ZUC_NOTFULL);
		freeentry = cipher_get_free_entry_num(ZUC);
	}
	if(freeentry>=numOfIntegrityCmds)
	{
		cmdnum = numOfIntegrityCmds;
	}else
	{
		cmdnum = freeentry;
	}
	for(i = 0; i<cmdnum-1;i++)
	{
		cipher_zuc_integrity(integrityCmds[i],0);
	}
	cipher_zuc_integrity(integrityCmds[i],1);
	osalSemPost(&threadCmdSemZUC);
	switch(integrityCmds[0].threadId){
		case 0:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 1:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd1Finished | ThreadCmd1TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 2:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd2Finished | ThreadCmd2TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 3:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd3Finished | ThreadCmd3TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		default:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
	}
	return cmdnum;
}

/**
*	 128 EEA2(ZUC)(De)Cipher
*	\return the commands executed number
*	\param cipherCmds pointer to command arrays
*	\param numOfCipherCmds number of commands needs to be executed
*/
unsigned int CipherDecipherEEA3_HW(CipherCommand* cipherCmds, unsigned int numOfCipherCmds)
{
    	
	unsigned char freeentry, cmdnum,i;
	//CipherCommand  cmd_cfg;
	ULONG event;

	if(numOfCipherCmds>15)
		return 0; 
	//==================== alocate	free entity=====================//
	osalSemPend(&threadCmdSemZUC);
	freeentry = cipher_get_free_entry_num(ZUC);
	/*
	if(freeentry == 0) {
		osalSemPost(&threadCmdSemZUC);
		return 0;
	}*/
	while(freeentry == 0){
		cipher_set_notfull_entry_num(ZUC,1);  //setting interupt trigger val
		cipher_intrrupt_unmask(ZUC_NOTFULL);  //unmask interupt
		osalEventFlagsGet(&cipherEventFlag,zuc_notfull_flag,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		cipher_intrrupt_mask(ZUC_NOTFULL);
		freeentry = cipher_get_free_entry_num(ZUC);
	}
	if(freeentry>=numOfCipherCmds)
	{
		cmdnum = numOfCipherCmds;
	}else 
	{
		cmdnum = freeentry;
	}

	for(i = 0; i<cmdnum-1;i++)
	{
		cipher_zuc_crypto(cipherCmds[i],0);
	
	}
	cipher_zuc_crypto(cipherCmds[i],1);
	osalSemPost(&threadCmdSemZUC);
	switch(cipherCmds[0].threadId){
		case 0:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 1:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd1Finished | ThreadCmd1TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 2:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd2Finished | ThreadCmd2TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		case 3:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd3Finished | ThreadCmd3TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
		default:
			osalEventFlagsGet(&cipherEventFlag,ThreadCmd0Finished | ThreadCmd0TimeOut,TX_OR_CLEAR,&event,TX_WAIT_FOREVER);
		break;
	}
	
	return cmdnum;
    	
}

void crypto_cfg(CipherCommand *CipherCmd,unsigned int *pPlainSdu, unsigned int *pCipherSdu,unsigned int len,KeyAlgorithmId_E AlgID, unsigned int ThresID,unsigned int keyIndex,unsigned int BearerId,unsigned int count)
{
	hal_DCacheFlushRange((void *)pPlainSdu,(u32)len);
	hal_DCacheInvalidateRange((void *)pCipherSdu,(u32)len);
	CipherCmd->BearerId = BearerId;
	CipherCmd->isDownlink = 0;
	CipherCmd->cipherTextData = pCipherSdu;//
	CipherCmd->count = count;
	CipherCmd->keyIndex = keyIndex;
	CipherCmd->plainTextData = pPlainSdu;
	CipherCmd->plainTextDataLen = len;
	CipherCmd->threadId = ThresID;
	return;
}


void integrity_cfg(IntegrityCommand *IntegrityCommand,unsigned int *pDataBuffer, unsigned int *pMacResult,unsigned int len,KeyAlgorithmId_E AlgID, unsigned int ThresID,unsigned int keyIndex,unsigned int BearerId,unsigned int count)
{
	unsigned int macLen;
	if(AlgID == AES){
		macLen = 16;
	}else{
		macLen = 4;
	}
	hal_DCacheFlushRange((void *)pDataBuffer,(u32)len);
	hal_DCacheInvalidateRange((void *)pMacResult,(u32)macLen);
	IntegrityCommand->BearerId = BearerId;
	IntegrityCommand->isDownlink = 0;
	IntegrityCommand->dataBuffer = (unsigned char *)pDataBuffer;//
	IntegrityCommand->count = count;
	IntegrityCommand->keyIndex = keyIndex;
	IntegrityCommand->macResult = (unsigned char *)pMacResult;
	IntegrityCommand->dataBufferLen = len;
	IntegrityCommand->threadId = ThresID;
	return;
}

#endif
