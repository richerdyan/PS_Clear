
#ifndef _DATA_CIPHER_TASK_H_
#define _DATA_CIPHER_TASK_H_

#include "data_type_def.h"
#include "psinterface.h"
#include "mac_common.h"
#include "mac_rlc_common.h"
#include <assert.h>

#define MAX_SINGLE_SDU_DATA_CIPHER_NUM     32

#define SDU_CIPHER_ENCRY_PENDING_LIST_LEN     (1024)
#define SDU_CIPHER_DECRY_PENDING_LIST_LEN     (2048)

#define SDU_CIPHER_INFO_TEST            (100)

typedef enum
{
    SDU_CIPHER_TYPE_ENCRY,
    SDU_CIPHER_TYPE_DECRY,
    SDU_CIPHER_TYPE_DECRY_THEN_ENCRY,
    SDU_CIPHER_TYPE_MAX    
}sduCipherType_e;

typedef enum {
    CIPHER_DATA_PRIORITY_LEVEL_0 = DATA_PRIORITY_LEVEL_0,
    CIPHER_DATA_PRIORITY_LEVEL_1 = DATA_PRIORITY_LEVEL_1,
    CIPHER_DATA_PRIORITY_LEVEL_2 = DATA_PRIORITY_LEVEL_2,         /*LOWEST*/
    CIPHER_DATA_PRIORITY_LEVEL_MAX,
}CIPHER_APP_DATA_PRIORITY_LEVEL_E;

typedef struct
{
    u8  srcNodeId;
    u16 srcSn;
    u8* pucPayload;
    u16 payloadLen;
}tDatadecrySduInfo;


typedef struct
{
    u32 sduType;
    u32 sduCipherType;

    u8 dstNodeId;
    u8 nextNodeId;
    
    u8 encryNodeId;
    u8 encryCipherInfo;
    
    u8 decryNodeId;
    u8 decryCipherInfo;


    tDataSduInfo      sduDataInfo;  // array entry
    tDatadecrySduInfo decrySdudataInfo;
}cipherDataSduInfo_t;

typedef struct
{    
    u16 head;       /* 头地址 */
    u16 tail;       /* 尾地址 */
    u32 capacity;   /* FIFO长度，实际存放的数据*/
    u32 mask;        /* FIFO长度，实际存放的数据*/

    cipherDataSduInfo_t *elem;  // array entry
}cipherRingBuffer_t;

typedef struct
{
    u32 pushSduCnt;
    u32 popSduCnt;
}totalRingSduCnt_t;

typedef struct
{
    u32 curNodeIdx;         // 当前轮询的节点索引（核心：保证公平）
    u32 maxProcessNum;      // 单次最大处理个数

    totalRingSduCnt_t       totalRingPriSduCnt[MAX_NODE_NUM];

} cipherEncryRingPollingCtx_t;

static inline u32 cipher_ring_buffer_isEmpty(cipherRingBuffer_t *pRingBuffer)
{    
    return pRingBuffer->head == pRingBuffer->tail;
}

static inline u32 cipher_ring_buffer_isFull(cipherRingBuffer_t *pRingBuffer)
{
    return (((pRingBuffer->tail + 1) % pRingBuffer->capacity)  == pRingBuffer->head);    
}

static inline u32 cipher_ring_buffer_count(cipherRingBuffer_t *pRingBuffer)
{
    if(pRingBuffer->tail >= pRingBuffer->head)
    {
         return (pRingBuffer->tail - pRingBuffer->head);       
    }
    else
    {
        return (pRingBuffer->capacity + pRingBuffer->tail - pRingBuffer->head);
    }
}
static inline u32 cipher_ring_buffer_free_count(cipherRingBuffer_t *pRingBuffer)
{
    return (pRingBuffer->capacity - 1) - cipher_ring_buffer_count(pRingBuffer);
}

VOID txMacDataTaskEntry(ul32 taskInPara);
int addNewSduDataToEncrySduPendingList(u8 dstNodeId, SDU_TYPE_E sduType, u8 dataType, u8 sduDataPriority, u16 length, u8* pSDU);
void addNewSduDataToDecrySduPendingList(U8 * pucPayload, U16 usSdulen, U8 ucSourceNodeId, U8 ucDataType, u8 ucPriority, u16 srcSn, u8 decryInfo);

int cipherRingBuffiIsNull(SDU_TYPE_E sduType, u8 dstNodeId, u32 sduDataPriority);
void txMacDataEntryMSg(u16       msgId);
int cipher_ring_buffer_init(cipherRingBuffer_t *pRingBuffer, u16 capacity, cipherDataSduInfo_t *pCipherSduInfo);

#endif


