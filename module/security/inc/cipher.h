/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef __CIPHER_H__
#define __CIPHER_H__

extern unsigned char cipherMode;   //cipher mode, 0: disable, 1: point to point, 2:end to end
/**
 * @brief		Read big-endian U8 data from the memory
 * @param		buffer		address of the memory
*/
#define MCA_COMMON_GETU8(buffer)	( *((volatile unsigned char *)(buffer)) )

/**
 * @brief		Read big-endian U16 data from the memory
 * @param		buffer		address of the memory
*/
#define MCA_COMMON_GETU16(buffer)	( (MCA_COMMON_GETU8(buffer)<<8) | (MCA_COMMON_GETU8(buffer+1)) )

/**
 * @brief		Read big-endian U32 data from the memory
 * @param		buffer		address of the memory
*/
#define MCA_COMMON_GETU32(buffer)	( (MCA_COMMON_GETU16(buffer)<<16) | (MCA_COMMON_GETU16(buffer+2)) )

/**
 * @brief		write big-endian U8 data to the memory
 * @param		buffer		address of the memory
 * @param		value		a value to be written to the memory
*/
#define MCA_COMMON_SETU8(buffer,value)	{*((volatile unsigned char *)(buffer))=value;}

/**
 * @brief		write big-endian U16 data to the memory
 * @param		buffer		address of the memory
 * @param		value		a value to be written to the memory
*/
#define MCA_COMMON_SETU16(buffer,value) \
	{MCA_COMMON_SETU8(buffer,(volatile unsigned char)((value)>>8));\
	 MCA_COMMON_SETU8((buffer+1),(volatile unsigned char)((value) & 0x00FF));}

/**
 * @brief		write big-endian U32 data to the memory
 * @param		buffer		address of the memory
 * @param		value		a value to be written to the memory
*/
#define MCA_COMMON_SETU32(buffer,value) \
	{MCA_COMMON_SETU16(buffer,(volatile unsigned int)((value)>>16));\
	 MCA_COMMON_SETU16(buffer+2,(volatile unsigned int)((value) & 0x0000FFFF));}	



typedef struct
{
    unsigned int keyID         : 4;
    unsigned int algID         : 2;
    unsigned int cmdType       : 3;
    unsigned int cmdEnable     : 1;
    unsigned int reserved      : 22;
} cmd_type_bits;
typedef union
{
   	cmd_type_bits bits;
    unsigned int val;
}cipher_cmd_type;

typedef struct
{
    unsigned int thresholdVal  : 8;
    unsigned int threadId      : 2;
    unsigned int reserved      : 22;
}cmd_theshold_bit;
typedef union
{
    cmd_theshold_bit bits;
    unsigned int val;
}cipher_cmd_theshold;

typedef struct
{

	unsigned int direction     : 1;
	unsigned int bearerId      : 5;
    unsigned int reserved1     : 2;
    unsigned int textLen       : 16;
	unsigned int reserved2     : 2;
    unsigned int keyID         : 4;
    unsigned int threadId      : 2;
}crypto_bit;
typedef union
{
    crypto_bit bits;
    unsigned int val;
}cipher_crypto;

typedef struct
{

	unsigned int direction     : 1;
	unsigned int bearerId      : 5;
    unsigned int reserved1     : 2;
    unsigned int textLen       : 16;
	unsigned int reserved2     : 2;
    unsigned int keyID         : 4;
    unsigned int threadId      : 2;
}integrity_bit;
typedef union
{
    integrity_bit bits;
    unsigned int val;
}cipher_integrity;


typedef enum Cipher_Ret_code_E
{
	CIPHER_RET_OK  = 0x00,
	CIPHER_RET_ERR = 0x01,
}Cipher_Err_code_E;


typedef enum Cipher_Intr_E
{
    THREAD0          = 0x00,
    THREAD1          = 0x01,
    THREAD2          = 0x02,
    THREAD3          = 0x03,
    SNOW3G_Q_FULL    = 0x04,
    SNOW3G_Q_EMPTY   = 0x05,
    AES_Q_FULL       = 0x06,
    AES_Q_EMPTY      = 0x07,
    SNOW3G_DONE      = 0x08,
    AES_DONE         = 0x09,
    SNOW3G_LOSS_DATA = 0x0A,
    AES_LOSS_DATA    = 0x0B,
    THREAD0_TIMEOUT  = 0x0C,
    THREAD1_TIMEOUT  = 0x0D,
    THREAD2_TIMEOUT  = 0x0E,
    THREAD3_TIMEOUT  = 0x0F,

    SNOW3G_NOTFULL   = 0x10,
    AES_NOTFULL      = 0x11,
    THREAD_CMD0      = 0x12,
    THREAD_CMD1      = 0x13,
    THREAD_CMD2      = 0x14,
    THREAD_CMD3      = 0x15,
    ZUC_DONE         = 0x16,
    ZUC_LOSS_DATA    = 0x17,
    ZUC_NOTFULL      = 0x18,
    ZUC_Q_FULL       = 0x19,
    ZUC_Q_EMPTY      = 0x1A,
        
} Cipher_Intr_E;

typedef enum KeyAlgorithmId_E
{
	AES     = 0x00, //AES
	SNOW3G  = 0x01, //SNOW3G
	ZUC     = 0x03, //ZUC
} KeyAlgorithmId_E;

typedef struct
{
	//KeyAlgorithmId_E   algorithmId;      /**< type enum AlgorithmId*/
	unsigned int   count;            /**< COUNT value */
	unsigned int   BearerId;         /**< 5-bits BEARER ID */
	unsigned int   isDownlink;       /**< 1 means downlink, 0 means uplink */
	void* plainTextData;    /**< Pointer to plain text data */
	unsigned int   plainTextDataLen; /**< Unit in BYTEs, Length of the Plain Text data */
	void* cipherTextData;   /**< Pointer to cipher text data (cipher text data length is equal to plainTextDataLen ) */
    unsigned int   keyIndex;         /**< type enum KeyType, Indicate which key to use*/
	unsigned int   threadId;         /**< type enum ThreadId, thread identity for this command, */
} CipherCommand;

typedef struct
{
	//KeyAlgorithmId_E   algorithmId;   /**< type enum AlgorithmId*/
	unsigned int   count;         /**< COUNT value */
	unsigned int   BearerId;      /**< 5-bits BEARER ID */
	unsigned int   isDownlink;    /**< 1 means downlink, 0 means uplink */
	unsigned char* dataBuffer;    /**< Pointer to the data buffer */
	unsigned int   dataBufferLen; /**< Unit in BYTEs, Length of the data buffer */
	unsigned char* macResult;     /**< Pointer to 4(SNOW3G) or 16(AES) BYTE Length Buffer to store MAC calculation result */
	unsigned int   keyIndex;      /**< type enum KeyType Indicate which key to use*/
	unsigned int   threadId;      /**< type enum ThreadId, thread identity for this command, */
} IntegrityCommand;

#ifndef WIN32
/*
extern volatile unsigned char ThreadCmd0Finished;
extern volatile unsigned char ThreadCmd1Finished;
extern volatile unsigned char ThreadCmd2Finished;
extern volatile unsigned char ThreadCmd3Finished;
extern volatile unsigned char ThreadCmd0TimeOut;
extern volatile unsigned char ThreadCmd1TimeOut;
extern volatile unsigned char ThreadCmd2TimeOut;
extern volatile unsigned char ThreadCmd3TimeOut;
*/
/*
extern OSAL_SEMAPHORE ThreadCmd0Finished;
extern OSAL_SEMAPHORE ThreadCmd1Finished;
extern OSAL_SEMAPHORE ThreadCmd2Finished;
extern OSAL_SEMAPHORE ThreadCmd3Finished;
extern OSAL_SEMAPHORE ThreadCmd0TimeOut;
extern OSAL_SEMAPHORE ThreadCmd1TimeOut;
extern OSAL_SEMAPHORE ThreadCmd2TimeOut;
extern OSAL_SEMAPHORE ThreadCmd3TimeOut;
*/
#define ThreadCmd0Finished (1 << 0)
#define ThreadCmd1Finished (1 << 1)
#define ThreadCmd2Finished (1 << 2)
#define ThreadCmd3Finished (1 << 3)
#define ThreadCmd0TimeOut (1 << 4)
#define ThreadCmd1TimeOut (1 << 5)
#define ThreadCmd2TimeOut (1 << 6)
#define ThreadCmd3TimeOut (1 << 7)
#define snow3g_notfull_flag (1 << 8)
#define aes_notfull_flag    (1 << 9)
#define zuc_notfull_flag    (1 << 10)


//extern volatile int snow3g_notfull_flag;
//extern volatile int aes_notfull_flag;
//extern volatile int zuc_notfull_flag;
//-----------------------API---------------//
extern Cipher_Err_code_E cipher_init(void);
extern int SetKey(unsigned int algorithmId, unsigned int keyTypeIndex, unsigned char* key, unsigned int keyLength);

//----------------functions used to operate cipher -----------//
extern Cipher_Err_code_E cipher_intrrupt_init(void);
extern Cipher_Err_code_E cipher_intrrupt_mask(Cipher_Intr_E nIntr);
extern Cipher_Err_code_E cipher_intrrupt_maskall(void);
extern Cipher_Err_code_E cipher_intrrupt_unmask(Cipher_Intr_E nIntr);
extern Cipher_Err_code_E cipher_intrrupt_clear(Cipher_Intr_E nIntr);
extern Cipher_Err_code_E cipher_set_timeout(unsigned int ThresID, unsigned int Value);
extern Cipher_Err_code_E cipher_set_key(KeyAlgorithmId_E AlgID, unsigned int keyTypeIndex, unsigned char* key, unsigned int keyLength);
extern Cipher_Err_code_E cipher_set_threshold(KeyAlgorithmId_E AlgID, unsigned int ThresID, unsigned char HoldValue);
extern Cipher_Err_code_E cipher_aes_crypto(CipherCommand CipherCmd,unsigned int intr_flag);
extern Cipher_Err_code_E cipher_zuc_crypto(CipherCommand CipherCmd,unsigned int intr_flag);
extern Cipher_Err_code_E cipher_aes_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag);
extern Cipher_Err_code_E cipher_snow3g_crypto(CipherCommand CipherCmd,unsigned int intr_flag);
extern Cipher_Err_code_E cipher_snow3g_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag);
extern Cipher_Err_code_E cipher_zuc_integrity(IntegrityCommand IntegrityCmd,unsigned int intr_flag);
extern unsigned char cipher_get_free_entry_num(KeyAlgorithmId_E AlgID);
extern unsigned char cipher_get_thread_completed_cmd_num(unsigned int ThresID);
extern unsigned int cipher_get_notfull_entry_num(KeyAlgorithmId_E AlgID);
extern Cipher_Err_code_E cipher_snow3g_cryptoq(CipherCommand CipherCmd);
//extern Cipher_Err_code_E cipher_one_packet(struct CipherCommand);
//extern Cipher_Err_code_E cipher_multi_packet_threhold(void* testcase,int holdval);
//extern Cipher_Err_code_E cipher_multi_packet_intr(void* testcase,int holdval);
//extern void byte_swap(unsigned int* buf, unsigned int buf_len);
extern unsigned char CalculateIntegirtyEIA1_HW(IntegrityCommand* integrityCmds, unsigned char numOfIntegrityCmds);
extern unsigned char CalculateIntegirtyEIA2_HW(IntegrityCommand* integrityCmds, unsigned char numOfIntegrityCmds);
extern unsigned int CalculateIntegirtyEIA3_HW(IntegrityCommand* integrityCmds, unsigned int numOfIntegrityCmds);
extern unsigned int CipherDecipherEEA1_HW(CipherCommand* cipherCmds, unsigned int numOfCipherCmds);
extern unsigned int CipherDecipherEEA2_HW(CipherCommand* cipherCmds, unsigned int numOfCipherCmds);
extern unsigned int CipherDecipherEEA3_HW(CipherCommand* cipherCmds, unsigned int numOfCipherCmds);
//extern bool SetKey(unsigned int algorithmId, unsigned int keyTypeIndex, unsigned char* key, unsigned int keyLength);
extern void crypto_cfg(CipherCommand *CipherCmd, unsigned int *pPlainSdu, unsigned int *pCipherSdu,unsigned int len,KeyAlgorithmId_E AlgID, unsigned int ThresID,unsigned int keyIndex,unsigned int BearerId,unsigned int count);
extern void integrity_cfg(IntegrityCommand *IntegrityCommand,unsigned int *pDataBuffer, unsigned int *pMacResult,unsigned int len,KeyAlgorithmId_E AlgID, unsigned int ThresID,unsigned int keyIndex,unsigned int BearerId,unsigned int count);
#endif
#endif//#define __CIPHER_H__


