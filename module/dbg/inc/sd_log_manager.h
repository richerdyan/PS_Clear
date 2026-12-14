#ifndef SD_LOG_MANAGER_H
#define SD_LOG_MANAGER_H

#include <stdio.h>
#include <stdlib.h>
#include "data_type_def.h"
#include "fx_zynq_sd_driver.h"

#define SD_LOG_COMPRESS_EN

#define LOG_MAX_LEN_IN_SDCARD (8192) // > 2048


typedef enum 
{
    LOG_TYPE_PS_PRINT    = 1,
    LOG_TYPE_PS_LAYER    = 2,
    LOG_TYPE_DSP         = 3,
    LOG_TYPE_INVALID
}SD_LOG_TYPE_E;


typedef struct {
    uint32_t logWriteIndex;
    uint32_t magicNum;
    uint32_t seqNum;
    uint32_t crc32;
} LogWriteInfo;

typedef struct
{
    u16 logType;
    u16 logLength;
    u8* logPtr;
}msg_sdcard_head_struct_t;

// 事务头结构
typedef struct {
    uint32_t magic;         // 魔数(0xDEADBEEF)
    uint32_t seq_num;       // 事务序列号
    uint16_t data_size;     // 数据总大小
    uint8_t  logType;       //类型
    uint8_t  status;        // 事务状态(0=未完成, 1=已完成)
    uint32_t crc32;         // 校验和
} TransactionHeader;

typedef struct {
    uint32_t seq_start_num;
    uint32_t magic;
    uint32_t fileIndex;
    uint32_t crc32;
}fileHeader;

extern u32 sd_log_switch;

#define exportSdLogisNotOnGoing() (sd_log_switch)

#define    SDCARD_LOG_MSG_HEADER_SIZE           (((sizeof(msg_sdcard_head_struct_t) + 3)/4)*4)
#define SDCARD_MSG_Q_CNT    (2000)
#define SDCARD_MSG_Q_BUFFER_SIZE    (SDCARD_LOG_MSG_HEADER_SIZE * SDCARD_MSG_Q_CNT)

#define MAX_SDCARD_LOG_BUFFER_SIZE (2048) //should add the aligned length

#define SDCARD_BLOCK_POOL_BUFFER_SIZE   (MAX_SDCARD_LOG_BUFFER_SIZE * SDCARD_MSG_Q_CNT)

#define LOG_WRITE_FILE_NAME "logWriteInfo.file"

/*must less than FX_ZYNQ_DIR_ENTRYS/3*/
#define LOG_FILE_MAX_COUNT  (32) //must less than FX_ZYNQ_DIR_ENTRYS/3
/*must less than FX_ZYNQ_DIR_ENTRYS/3*/


void sdcard_log_proc(u8 logType,u8 *pdata,u32 dataLen);
int sdcard_log_init();
void sd_exportHistoryLogFiles(int filesCnt);
void sd_printLogFilesInfo();
void sd_exportCurrLog();
int sdcard_openNewLogFile();
int my_lz4_decompress(const char* src, int src_size, char* dst, int maxDecompressedSize);
int my_lz4_compress(const char* src, int src_size, char* dst, int max_dst_size);


#endif // SD_LOG_MANAGER_H
