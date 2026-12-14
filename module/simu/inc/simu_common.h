/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef __SIMU_COMMON_H__
#define __SIMU_COMMON_H__

#include "data_type_def.h"
#include   "os_porting.h"
#include "psinterface.h"
#ifndef WIN32
#include  "global_types.h"
#endif

#ifdef WIN32
#define SON_SIMU_TEST_ENABLE
#endif

//#define   SIMU_EXAMPLE_ENABLE


#define MAX_NAME_STR_SIZE           (64)
#define SIMU_CMD_MAX_SUPPORT_CNT    (128)

#define TASK_ID_MAX                 (64)
#define MSG_INFO_MAX_COUNT          (256)

#define ID_STR_LEN                  (128)

#define SIMU_MAGIC_NUM_LEN          (4)
#define SIMU_MAGIC_NUMBER           (0x5a5a5a5a)

#define MAX_MALLOC_MEM_CNT (8)
/***************added by zenglingyun by 2024/10/24: start********************/
#define MAX_PARA_CNT (400)
/***************added by zenglingyun by 2024/10/24: end********************/



typedef struct
{
    u8 memoryType[MAX_MALLOC_MEM_CNT];
    u32 pMemory[MAX_MALLOC_MEM_CNT];
    u8 srcId;
    u8 destId;
    u16 msgId;
}tSimuSendMsg;

typedef struct
{
    char constName[MAX_NAME_STR_SIZE];
    //void* body;
    //u32 bodyLen;
}tSimuConstInit;
    
typedef struct
{
    char funcName[MAX_NAME_STR_SIZE];
}tSimuCallFunc;

#define SIMU_TASK_CMD_MAX_SUPPORT   (16)
typedef struct
{
    u32 cmdCnt;
    u8 taskId[SIMU_TASK_CMD_MAX_SUPPORT];
    u8 taskCmd[SIMU_TASK_CMD_MAX_SUPPORT];
}tSimuTaskCmd;


//CmdPara:msgid,length,msgCnt,seqNum,failContinue,waitTimer
typedef struct
{
    u8 msgCnt;
    u8 seqNum;
    u16 msgId;
    //u32 length;
    u8 failContinue;
    u8 receiveSucc;
    u32 waitTime;   //ms
    //void *body;
}tSimuReveiveMsg;

//CmdPara:gstAAA,waitTimer,failContinue
typedef struct
{
    char constName[MAX_NAME_STR_SIZE];
    u8 failContinue;
    u32 waitTime;   //ms
    //void *body;
    //u32 bodyLen;
}tSimuConstMatch;

typedef struct
{
	u16 cmdType;
	u16 length;
	void *pdata;
	/***************added by zenglingyun by 2024/10/24: start********************/
	u32 aBitSize[MAX_PARA_CNT];	//save continuous parameters total bitsize
	u32 aOffsize[MAX_PARA_CNT];	//save the first parameter offsize from continious parameters
	u32 parametercount;	//from 1 to MAXPARA_CNT
	u8 memoryType[MAX_MALLOC_MEM_CNT];
	u32 pMemory[MAX_MALLOC_MEM_CNT];
	u32 memoryOffsize[MAX_MALLOC_MEM_CNT];
	u32 memorySize[MAX_MALLOC_MEM_CNT];
	/***************added by zenglingyun by 2024/10/24: end********************/
	union
	{
		tSimuConstInit stSimuContInit;
		tSimuSendMsg stSimuSendMsg;
		tSimuReveiveMsg stSimuReveiveMsg;
		tSimuConstMatch stSimuConstMatch;
		tSimuCallFunc stSimuCallFunc;
		tSimuTaskCmd stSimuTaskCmd;
	}cmdPara;
}tSimuCmdParaInfo;

typedef enum
{
    CMD_CONST_INIT              = 1,
    CMD_SEND_MSG                 = 2,
    CMD_RECEIVE_MSG            = 3,
    CMD_CONST_MATCH          = 4,
    CMD_CALL_SUB_PROC       = 5,
    CMD_CALL_FUNC_PROC     = 6,
    CMD_TASK_CMD_PROC      = 7,

    CMD_INVALID
}ACTION_CMD_TYPE_E;

typedef enum
{
    TYPE_LINE_MEMORY            = 1,
    TYPE_LINK_MEMORY            = 2,
    TYPE_MEMORY_INVALID

}MEMORY_TYPE_E;


#define SIMU_MSG_SEND_BIT       (0)
#define SIMU_MSG_RECEIVE_BIT    (1)
#define SIMU_TASK_SUSPEND_BIT   (2)
#define SIMU_TASK_DELETE_BIT    (3)


typedef enum
{
    CMD_SEND_DISABLE            = 1,
    CMD_SEND_ENABLE             = 2,
    CMD_RECEIVE_DISABLE         = 3,
    CMD_RECEIVE_ENABLE          = 4,
    CMD_TASK_SUSPEND            = 5,
    CMD_TASK_RESUME             = 6,
    CMD_TASK_DELETE             = 7,
    CMD_TASK_CREATE             = 8,
    CMD_TASK_INVALID
}TASK_CMD_E;

    
typedef struct
{
    char taskIdStr[ID_STR_LEN];
    unsigned int value;
}tTaskIdInfo;

typedef struct
{
    char msgIdStr[ID_STR_LEN];
    unsigned int value;
}tMsgIdInfo;

//typedef VOID (*entry_function)(ULONG id) entry_function;
typedef struct
{
    TX_THREAD *thread_ptr; 
    CHAR name_str[64];
    VOID (*entry_function)(ULONG id);
    ULONG taskId;
    VOID *stack_start;
    ULONG stack_size;
    UINT priority;
    u32 taskStatus;
}tSimuTaskInfo;

#define CONST_SUPPORT_MAX_COUNT (512)
#define CONST_SUPPORT_MAX_COUNT (512)

typedef struct
{
    u32 constCount;
    char constName[CONST_SUPPORT_MAX_COUNT][MAX_NAME_STR_SIZE];
    u32 constAddr[CONST_SUPPORT_MAX_COUNT];
    u32 constSize[CONST_SUPPORT_MAX_COUNT];
    
}simu_const_info_t;


#ifdef SIMU_EXAMPLE_ENABLE
#pragma pack(1)
typedef  struct {
    s8 rssi;
    s8 snr;
    u8 cqi;
}simu_meas_item_t;

typedef  struct
{
    u8 node_id;
    simu_meas_item_t item;
}simu_node_meas_t;

typedef struct{
    u32          tempfatherNodeId:6;
    u32          temp_id:6;
    u32          relay_father_node_id:6;
    u32          acc_seq:4;
    u32          reserved:10;
    u8          acc_node_addr[6];
    u8          onehop_bitmap[4];
    u8          neighbor_num;
    simu_node_meas_t meas[2][3];
    //meas_item_t test2[0];
    //u8 test[0];
}simu_RX_NW_JOIN_IN_NW_REQUEST_RX_MSG_S;

typedef struct
{
    u8 targetNodeId;
    u8 sduType;
    u16 sdu_sn;
    u16 sduLen;
    void *pSduData;
}appToTxDataInfo_t;

/*
Body: 14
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
typedef struct
{
    u8 u8_bit_5:5;
    u8 u8_bit_3:3;
    u8 u8_8;
    u16 u16_16;
    u16 u16_bit_2:2;
    u16 u16_bit_10:10;
    u16 u16_bit_4:4;
    u32 u32_32;
    u32 u32_bit_8:8;
    u32 u32_bit_2:2;
    u32 u32_bit_6:6;
    u32 u32_bit_12:12;
    u32 u32_bit_4:4;
}valueSet_stub_t;

#pragma pack()

void SimuStub_TaskEntry(ul32 taskInPara);

#endif

void SimuTaskEntry(ul32 taskInPara);
void SimuStub_TaskEntry(ul32 taskInPara);
BOOL simu_checkMsgSendEnable(u32 taskId);
BOOL simu_checkMsgReceiveEnable(u32 taskId);
int simu_saveTaskInfo(tSimuTaskInfo *pstSimuTaskInfo);
void simu_logFileCtrl(u32 openFlag);
void simu_sendMsgToSimuTask(const msg_head_struct_t *pstMsg);

extern void saveGlobalValInfo(char *name,u32 addr,u32 size);
#define GLOBAL_VAR_ADDRESS(name) saveGlobalValInfo(#name,(u32)&name,sizeof(name))



#endif /* __SIMU_COMMON_H__ */


