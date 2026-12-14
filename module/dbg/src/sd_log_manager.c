



#include "sd_log_manager.h"
#include "fx_zynq_sd_driver.h"
#include "xstatus.h"
#include "os_porting.h"
#include "ps_sw_config.h"
#include "nx_api.h"
#include "app_net_control.h"

u32 sd_log_switch = 1;
u32 gul_sdLogRcvSize = 0;
u32 gul_sdLogDiscardCount = 0;
u32 gul_sdLogDiscardSize = 0;
u32 gul_sdLogDiscardCount_1 = 0;


#if defined(ZYNQ7S) || defined(ZYNQ7035)  

extern NX_PACKET_POOL      gst_nx_psPrintlog_packet_pool;
#define LOG_MAX_SEQ_NUM (0xFFFFFFFF)

u32 sd_log_task_exit = 0;

extern FX_MEDIA        sd_trace_file_disk;

LogWriteInfo gstLogWriteInfo = {0};
u32 gulTraceFileMaxSize = 0;

#define MAGIC_NUM_SDCARD    (0xdeadbeef)

#define MAGIC_LOG_NO_COMPRESS    (0xdeadbeef)
#define MAGIC_LOG_COMPRESS       (0x55AA55AA)

//dbg
int compressErrCnt = 0;
int deCompressErrCnt = 0;

u32 originalLen = 0;
u32 compressLen = 0;
u32 deCompressLen = 0;


u32 gulLogFileStartIndex = MAGIC_NUM_SDCARD;


extern OSAL_QUEUE              sdcardLogMsgQ;


extern OSAL_BLOCK_POOL         sdcardLogBlockPool;


#define SDCARD_LOG_TASK_STACK_SIZE  (4096)
u8 sdcard_log_stack_buffer[SDCARD_LOG_TASK_STACK_SIZE];

#define FILE_FLUSH_LOG_LEN  (8192)

TX_THREAD       sdcard_log_thread;
FX_FILE         log_write_info_file;
FX_FILE         log_write_Curr_file;
u32             curr_file_write_len;

uint32_t calculate_crc32(const void* data, uint32_t size) {
    // 简化的CRC32实现，实际应使用标准算法
    const uint8_t* ptr = (const uint8_t*)data;
    uint32_t crc = 0xFFFFFFFF;
    
    for (uint32_t i = 0; i < size; i++) {
        crc ^= ptr[i];
        for (int j = 0; j < 8; j++) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
        }
    }
    
    return crc;
}

/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void sortLogFiles(fileHeader *headers, int counts) {
    // 空数组或单个元素无需排序
    if (headers == NULL || counts <= 1) {
        return;
    }

    // 插入排序核心逻辑：从第2个元素开始（索引1），依次插入到前面的有序部分
    for (int i = 1; i < counts; i++) {
        fileHeader current = headers[i];  // 保存当前待插入的元素
        int j = i - 1;                    // 从当前元素的前一个位置开始比较

        // 寻找插入位置：将比current大的元素依次后移
        // 注意：使用<=保证稳定性（相等时不移动，保留原始顺序）
        while (j >= 0 && headers[j].seq_start_num > current.seq_start_num) {
            headers[j + 1] = headers[j];  // 元素后移
            j--;
        }

        // 将当前元素插入到正确位置
        headers[j + 1] = current;
    }
}


void sortFileHeaders(fileHeader *headers, int counts) 
{
    fileHeader logFilesHeader[LOG_FILE_MAX_COUNT] = {0};
    uint32_t file_index_0_seq_start_num = 0xFFFF; 
    uint32_t file_index_max_seq_start_num = 0xFFFF;
    uint32_t index_0 = 0;
	uint32_t index_max = 0;

    sortLogFiles(headers,counts);

#if 0
    printf("------------sort after----------\r\n");
    printSortFileHeader(headers,counts);
    printf("--------------------------------\r\n");
#endif

    //上电后的新文件为0号文件，同时0号文件的序号与LOG_FILE_MAX_COUNT - 1号文件相同
    for (int i = 0; i < counts; i++)
    {
        if(0 == headers[i].fileIndex)
        {
            index_0 = i;
            file_index_0_seq_start_num = headers[i].seq_start_num;
        }
            

        if(LOG_FILE_MAX_COUNT - 1 == headers[i].fileIndex)
        {
            file_index_max_seq_start_num = headers[i].seq_start_num;
            index_max = i;
        }
            
    }

    if (file_index_0_seq_start_num != 0xFFFF && file_index_0_seq_start_num == file_index_max_seq_start_num)
    {
        int turnRoundIndex = 0;
        fileHeader *pheader =  &headers[index_0];
        int counts = index_max - index_0 + 1;
        
        for (int loop = 0;loop < counts - 1; loop++)
        {
            if (pheader[loop].fileIndex + 1 != pheader[loop+1].fileIndex)
            {
                turnRoundIndex = loop+1;
                break;
            }
        }

        if (turnRoundIndex > 0)
        {
            //copy all
            memcpy(logFilesHeader,pheader,counts*sizeof(fileHeader));
            //move to header
            memcpy(pheader,&logFilesHeader[turnRoundIndex],(counts - turnRoundIndex)*sizeof(fileHeader));
            //copy others
            memcpy(&pheader[counts - turnRoundIndex],logFilesHeader,turnRoundIndex*sizeof(fileHeader));
        }
    }
    
    //检查是否存在seq number 超过最大值后重新计数情况;
    //当seq_start_num 大于LOG_MAX_SEQ_NUM 一半的时候则就认为 发生翻转了
    if (counts > 2 && headers[0].seq_start_num == 0 && headers[counts - 1].seq_start_num > LOG_MAX_SEQ_NUM/2)
    {
        int turnRoundIndex = 0;
        uint32_t maxGapValue = 0;

        //find max gap
        for (int index = 0; index < counts - 1; index++)
        {
            if (headers[index+1].seq_start_num - headers[index].seq_start_num > maxGapValue)
            {
                maxGapValue = headers[index+1].seq_start_num - headers[index].seq_start_num;
                turnRoundIndex = index+1;
            }
        }

        printf("%s,turnRoundIndex:%d,maxGapValue:%lu\r\n",__func__,turnRoundIndex,maxGapValue);

        if (turnRoundIndex > 0)
        {
            //copy all
            memcpy(logFilesHeader,headers,counts*sizeof(fileHeader));
            //move to header
            memcpy(headers,&logFilesHeader[turnRoundIndex],(counts - turnRoundIndex)*sizeof(fileHeader));
            //copy others
            memcpy(&headers[counts - turnRoundIndex],logFilesHeader,turnRoundIndex*sizeof(fileHeader));
        }
    }



    
}

u32 getTraceFileMaxSize()
{
    u32 systemSize = sd_get_traceFileSystemTotalSectors() * FX_ZYNQ_SD_DEFAULT_SECTOR_SIZE;
    u32 fileSize = 0;

    fileSize = ((systemSize * 2)/3)/LOG_FILE_MAX_COUNT;

    return fileSize&0xFFFFF000;
}
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int sdcard_openNewLogFile()
{
    char fileName[64] = {0};
    int status = 0;
    fileHeader fileHdr = {0};
    FX_MEDIA *media_ptr = &sd_trace_file_disk;
    ULONG available_bytes;    

    gstLogWriteInfo.logWriteIndex = (gstLogWriteInfo.logWriteIndex + 1)%LOG_FILE_MAX_COUNT;

    if (gulLogFileStartIndex == MAGIC_NUM_SDCARD) 
    {
        //first init
        gulLogFileStartIndex = gstLogWriteInfo.logWriteIndex;
    }
    else if (gstLogWriteInfo.logWriteIndex == gulLogFileStartIndex) //log has been writen in one circle
    {
        gulLogFileStartIndex = (gstLogWriteInfo.logWriteIndex + 1)%LOG_FILE_MAX_COUNT;
    }
    
    plLog(INF, "%s,gulLogFileStartIndex:%lu,logWriteIndex:%lu \r\n",__func__,gulLogFileStartIndex,gstLogWriteInfo.logWriteIndex);

    sprintf(fileName,"sdcard_log_%lu_file",gstLogWriteInfo.logWriteIndex);

    status = fx_media_space_available(media_ptr, &available_bytes);
    plLog(INF, "%s, fx_media_space_available status:%d,available_bytes:%lu \r\n",__func__,status,available_bytes);

    //add delete
    status = fx_file_delete(media_ptr, fileName);
    plLog(INF, "%s, fx_file_delete status:%d \r\n",__func__,status);
    
    status = fx_file_open(media_ptr, &log_write_Curr_file, fileName, FX_OPEN_FOR_WRITE);
    if (status != FX_SUCCESS)
    {
        plLog(INF, "%s,fileName %s open fail status:%d, create file now\r\n",__func__,fileName,status);
        
        status = sd_fx_file_create(media_ptr, fileName);
        if (status != FX_SUCCESS)
        {
            plLog(ERR, "%s,fx_file_create %s fail status:%d\r\n",__func__,fileName,status);
            return status;
        }
        
        status = fx_file_open(media_ptr, &log_write_Curr_file, fileName, FX_OPEN_FOR_WRITE);
        if (status != FX_SUCCESS)
        {
            plLog(ERR, "%s,fx_file_open fail %s status:%d\r\n",__func__,fileName,status);
            return status;
        }

    }
    else
    {
        status = fx_file_truncate(&log_write_Curr_file, 0);
        plLog(INF, "%s, fx_file_truncate status:%d \r\n",__func__,status);
    }

    #ifndef TRACE_FX_SYSTEM_EXFAT_EN
    //FileX 6.1X has a space leak issue after the fx_file_allocate,
    //When the length of the written content in contemporary files is less than the requested secotr, it will cause space leakage
    //exFAT 是否allocate预分配对于写日志的速率没有明显的变化，后续再验证
    status = fx_file_allocate(&log_write_Curr_file, gulTraceFileMaxSize);
    plLog(INF, "%s, fx_file_allocate status:%d,size:%d \r\n",__func__,status,gulTraceFileMaxSize);    
    #endif
    //update file header
    fileHdr.magic = MAGIC_NUM_SDCARD;
    fileHdr.seq_start_num = gstLogWriteInfo.seqNum;
    fileHdr.fileIndex = gstLogWriteInfo.logWriteIndex;
    fileHdr.crc32 = calculate_crc32(&fileHdr, sizeof(fileHeader) - sizeof(uint32_t));
    status = fx_file_write(&log_write_Curr_file, &fileHdr, sizeof(fileHeader));
    curr_file_write_len = sizeof(fileHeader);

    //update info file

    gstLogWriteInfo.crc32 = calculate_crc32(&gstLogWriteInfo, sizeof(LogWriteInfo) - sizeof(uint32_t));
    
    status =  fx_file_seek(&log_write_info_file, 0);

    //write back
    status = fx_file_write(&log_write_info_file, &gstLogWriteInfo, sizeof(gstLogWriteInfo));

    status = fx_media_flush(media_ptr);

    return FX_SUCCESS;
}

int sdLogExportErrCnt_0 = 0;
int sdLogExportErrCnt_1 = 0;
int sdLogExportErrCnt_2 = 0;

#define MAX_LOG_DATA_BUFFER (4096)

void parseMultiLogs(u8 *pU8data,int length)
{
    u32 parsedLen = 0;    
    static u8 deCompress_buffer[MAX_LOG_DATA_BUFFER];

    while(parsedLen < length)
    {
        unsigned short segLen = *((unsigned short*)(pU8data + parsedLen));
        if (segLen == 0 || segLen > 1460)
        {
            sdLogExportErrCnt_1++;
            return;
        }
        
        int deCompLen = my_lz4_decompress((char*)(pU8data + parsedLen + sizeof(unsigned short)),segLen,(char*)deCompress_buffer,sizeof(deCompress_buffer));
        if (deCompLen > 0)
        {            
            netx_packet_buffer_t stNetxPktBuffer = {0};
            if (net_getNetxPktBuffer(&gst_nx_psPrintlog_packet_pool, &stNetxPktBuffer))
            {
                printf("%s get net buffer error\r\n",__func__);
                break;
            }

            memcpy(stNetxPktBuffer.buffer_ptr, deCompress_buffer, deCompLen);
            stNetxPktBuffer.data_len = deCompLen;

            net_sendPrintLogDataToAp(&stNetxPktBuffer);
            deCompressLen += deCompLen;
        }
        else
        {
            deCompressErrCnt++;
        }
        parsedLen += segLen + sizeof(unsigned short);
    }

    if (parsedLen != length)
    {
        sdLogExportErrCnt_2++;
    }
}
void export_log_file(int fileIndex)
{
    char fileName[64] = {0};
    int status = 0;
    FX_FILE         logfile;
    FX_FILE         *pfile = &logfile;
    TransactionHeader header;
    fileHeader stFileHdr = {0};
    ULONG actual_size = 0;    
    static u8 log_data_buffer[LOG_MAX_LEN_IN_SDCARD];

    sprintf(fileName,"sdcard_log_%d_file",fileIndex);
   

    status = fx_file_open(&sd_trace_file_disk, pfile, fileName, FX_OPEN_FOR_READ);
    if (status != FX_SUCCESS)
    {
        printf("%s,fileName %s open fail status:%d\r\n",__func__,fileName,status);
        return ;
    }

    status =  fx_file_seek(pfile, 0);

    fx_file_read(pfile, &stFileHdr, sizeof(fileHeader), &actual_size);

    if (stFileHdr.magic != MAGIC_NUM_SDCARD)
    {
         printf("%s line:%d,fx_file_read error,actual_size:%lu\r\n",__func__,__LINE__,actual_size);
         return;
    }

     printf("%s,fileName %s,fileSize:%u,seq_start_num:%lu\r\n",__func__,fileName,pfile->fx_file_current_file_size,stFileHdr.seq_start_num);

    while(1)
    {
        uint32_t crc32;
        
        status = fx_file_read(pfile, &header, sizeof(TransactionHeader), &actual_size);
        if (status != FX_SUCCESS || actual_size != sizeof(TransactionHeader))
        {
            if (FX_END_OF_FILE == status)
                printf("%s,this is the fileName %s file end,offset:%d\r\n",__func__,fileName,pfile->fx_file_current_file_offset);
            else
                printf("%s line:%d,fx_file_read fail status:%d,actual_size:%lu\r\n",__func__,__LINE__,status,actual_size);

            break;
        }
        
        crc32 = calculate_crc32(&header, sizeof(TransactionHeader) - sizeof(uint32_t));
        if (crc32 != header.crc32)
        {
            printf("%s,warning this is the fileName %s file end,offset:%u,crc32:%lu,%lu\r\n",__func__,fileName,pfile->fx_file_current_file_offset,crc32, header.crc32);
            break;
        }
            
        
        //if (1 == header.status && header.data_size < 1460)
        if (1 == header.status)
        {
            if (header.magic == MAGIC_LOG_COMPRESS)
            {                
                status = fx_file_read(pfile, log_data_buffer, header.data_size, &actual_size);
                if (status != FX_SUCCESS || actual_size != header.data_size)
                {
                    printf("%s line:%d,fx_file_read fail status:%d,actual_size:%lu\r\n",__func__,__LINE__,status,actual_size);
                    sdLogExportErrCnt_0++;
                    break;
                }

                parseMultiLogs(log_data_buffer,actual_size);
                
            }
            else
            {
                u8 *pBuffer = NULL;
           
                netx_packet_buffer_t stNetxPktBuffer = {0};
                if (net_getNetxPktBuffer(&gst_nx_psPrintlog_packet_pool, &stNetxPktBuffer))
                {
                    printf("%s get net buffer error\r\n",__func__);
                    break;
                }

                status = fx_file_read(pfile, pBuffer, header.data_size, &actual_size);
                if (status != FX_SUCCESS || actual_size != header.data_size)
                {
                    printf("%s line:%d,fx_file_read fail status:%d,actual_size:%lu\r\n",__func__,__LINE__,status,actual_size);
                    
                    break;
                }

                stNetxPktBuffer.data_len = header.data_size;
                if (stNetxPktBuffer.data_len > 0)
                {
                    net_sendPrintLogDataToAp(&stNetxPktBuffer);
                }            
                else
                {
                    nx_packet_release(stNetxPktBuffer.nx_packet_ref); 
                }
            }
            
        }
        else
        {
           printf("%s,warning,offset:%u\r\n",__func__,pfile->fx_file_current_file_offset);
            
        }
    }

    printf("%s,fileName %s end\r\n",__func__,fileName);
    
    fx_file_close(pfile);    
 
}

/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void sd_printLogFilesInfo()
{
    int fileIndex ;
    char fileName[64] = {0};
    int status = 0;
    FX_FILE         logfile;
    FX_FILE         *pfile = &logfile;
    fileHeader stFileHdr = {0};
    ULONG actual_size = 0;
    uint32_t crc32;

    //stop logging
    sd_log_switch = 0;

    //wait write compl
    osalTaskSleep(10);

    fx_file_close(&log_write_Curr_file);
    

    for (fileIndex = 0; fileIndex < LOG_FILE_MAX_COUNT;fileIndex++)
    {
        sprintf(fileName,"sdcard_log_%d_file",fileIndex);
        
        printf("%s,fileName %s\r\n",__func__,fileName);

        status = fx_file_open(&sd_trace_file_disk, pfile, fileName, FX_OPEN_FOR_READ);
        if (status != FX_SUCCESS)
        {
            printf("%s,fileName %s open fail status:%d\r\n",__func__,fileName,status);
            continue;
        }

        status =  fx_file_seek(pfile, 0);

        memset(&stFileHdr, 0x00,sizeof(fileHeader));
        fx_file_read(pfile, &stFileHdr, sizeof(fileHeader), &actual_size);
        
        crc32 = calculate_crc32(&stFileHdr, sizeof(fileHeader) - sizeof(uint32_t));
        
        if (crc32 != stFileHdr.crc32 || stFileHdr.magic != MAGIC_NUM_SDCARD)
        {
             printf("%s line:%d,fx_file_read error,actual_size:%lu,%lu,%lu,%lu\r\n",__func__,__LINE__,actual_size,crc32 ,stFileHdr.crc32,stFileHdr.magic);
             fx_file_close(pfile);
             continue;
        }

        printf("%s,fileName:%s,fileSize:%d,seq_start_num:%lu\r\n",__func__,fileName,pfile->fx_file_current_file_size,stFileHdr.seq_start_num);
        
        fx_file_close(pfile);
    }
    
}
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int sd_getHistoryLogFiles(fileHeader *logFilesHeader)
{
    int fileIndex ;
    char fileName[64] = {0};
    int status = 0;
    FX_FILE         logfile;
    FX_FILE         *pfile = &logfile;
    fileHeader stFileHdr = {0};
    ULONG actual_size = 0;
    int fileCnt = 0;
    uint32_t crc32;

    for (fileIndex = 0; fileIndex < LOG_FILE_MAX_COUNT;fileIndex++)
    {
        sprintf(fileName,"sdcard_log_%d_file",fileIndex);
        
        printf("%s,fileName %s\r\n",__func__,fileName);

        status = fx_file_open(&sd_trace_file_disk, pfile, fileName, FX_OPEN_FOR_READ);
        if (status != FX_SUCCESS)
        {
            printf("%s,fileName %s open fail status:%d\r\n",__func__,fileName,status);
            continue;
        }

        status =  fx_file_seek(pfile, 0);

        memset(&stFileHdr, 0x00,sizeof(fileHeader));
        fx_file_read(pfile, &stFileHdr, sizeof(fileHeader), &actual_size);
        crc32 = calculate_crc32(&stFileHdr, sizeof(fileHeader) - sizeof(uint32_t));
        if (stFileHdr.magic != MAGIC_NUM_SDCARD || crc32 != stFileHdr.crc32)
        {
        	printf("%s line:%d,fx_file_read error,actual_size:%lu,%lu,%lu,%lu\r\n",__func__,__LINE__,actual_size,crc32 ,stFileHdr.crc32,stFileHdr.magic);
             fx_file_close(pfile);
             continue;
        }

        logFilesHeader[fileCnt] = stFileHdr;
        logFilesHeader[fileCnt].fileIndex = fileIndex;
        fileCnt++;

        printf("%s,fileName %s,seq_start_num:%lu\r\n",__func__,fileName,stFileHdr.seq_start_num);
        
        fx_file_close(pfile);
    }

    return fileCnt;
    
}
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void printSortFileHeader(fileHeader *headers,int size)
{
    
    printf("%s size:%d\r\n",__func__,size);
    
    for (int index = 0; index < size; index++)
    {
        printf("%s fileIndex:%lu,seq_start_num:%lu,magic:0x%lx\r\n",__func__,
            headers[index].fileIndex,headers[index].seq_start_num, headers[index].magic);
    }

}

int isHistoryFile(int fileIndex)
{
    if(gstLogWriteInfo.logWriteIndex >= gulLogFileStartIndex)
    {
        if (fileIndex >= gulLogFileStartIndex && fileIndex <= gstLogWriteInfo.logWriteIndex)
            return FALSE;
    }
    else
    {
        if (fileIndex <= gstLogWriteInfo.logWriteIndex || fileIndex >= gulLogFileStartIndex)
            return FALSE;
    }

    return TRUE;
}

int getCurrentLogFilsCount()
{
    if(gstLogWriteInfo.logWriteIndex >= gulLogFileStartIndex)
    {
        return gstLogWriteInfo.logWriteIndex - gulLogFileStartIndex + 1;
    }
    else
    {
        return LOG_FILE_MAX_COUNT - (gulLogFileStartIndex - gstLogWriteInfo.logWriteIndex) + 1;
    }
}
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void sd_exportHistoryLogFiles(int exportFilesCnt)
{
    fileHeader logFilesHeader[LOG_FILE_MAX_COUNT] = {0};
    int LogfilesCnt = 0;
    int currFileCount = getCurrentLogFilsCount();

    if (sd_log_switch)
    {
        //stop logging
        sd_log_switch = 0;

        //wait write compl
        osalTaskSleep(10);

        fx_file_close(&log_write_Curr_file);
        
    }    

    #if 1
        printf("wait tool opened 8s\r\n");
        osalTaskSleep(800);
        printf("wait tool opened 8s end\r\n");
    #endif
    
    LogfilesCnt = sd_getHistoryLogFiles(logFilesHeader);

    printf("%s exportFilesCnt:%d,LogfilesCnt:%d\r\n",__func__,exportFilesCnt, LogfilesCnt);

    if (LogfilesCnt > 0)
    {
        sortFileHeaders(logFilesHeader,LogfilesCnt);
    }

    printSortFileHeader(logFilesHeader,LogfilesCnt);

    printf("%s LogfilesCnt:%d,currFileCount:%d\r\n",__func__,LogfilesCnt,currFileCount);
    printf("%s write index:%lu,%lu \r\n",__func__,gstLogWriteInfo.logWriteIndex,gulLogFileStartIndex);

    if (LogfilesCnt <= currFileCount)
    {
        printf("%s warning, there are no history files\r\n",__func__);
        return;
    }

    LogfilesCnt = LogfilesCnt - currFileCount;

    //remove new files

    if (exportFilesCnt > LogfilesCnt)
        exportFilesCnt = LogfilesCnt;

    for (int index = LogfilesCnt - exportFilesCnt; index < LogfilesCnt; index++)
    {
        if (TRUE == isHistoryFile(logFilesHeader[index].fileIndex))
        {
            printf("%s,export history file ,index:[%d]:%lu\r\n",__func__,index,logFilesHeader[index].fileIndex);
            export_log_file(logFilesHeader[index].fileIndex);
        }
        else
             printf("%s error, Wrong call branch,index:[%d]:%lu\r\n",__func__,index,logFilesHeader[index].fileIndex);
    }

}

/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void sd_exportCurrLog()
{
    //stop logging
    sd_log_switch = 0;

    //wait write compl
    osalTaskSleep(10);

    fx_file_close(&log_write_Curr_file);

    #if 1
        printf("wait tool opened 8s\r\n");
        osalTaskSleep(800);
        printf("wait tool opened 8s end\r\n");
    #endif

    printf("%s,index:%lu,%lu\r\n",__func__,gstLogWriteInfo.logWriteIndex,gulLogFileStartIndex);

    if(gstLogWriteInfo.logWriteIndex >= gulLogFileStartIndex)
    {
        for(int fileIndex = gulLogFileStartIndex; fileIndex <= gstLogWriteInfo.logWriteIndex; fileIndex++)
        {
            export_log_file(fileIndex);
        }
    }
    else
    {
        for(int fileIndex = gulLogFileStartIndex; fileIndex < LOG_FILE_MAX_COUNT; fileIndex++)
        {
            export_log_file(fileIndex);
        }

        for(int fileIndex = 0; fileIndex <= gstLogWriteInfo.logWriteIndex; fileIndex++)
        {
            export_log_file(fileIndex);
        }
    }
         
    //sd_log_switch = 1;

}
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
u32 gul_sd_writeLen = 0;
void sdcard_WriteLogFile(u8 logType,u8 *pdata,u32 dataLen,int flushFlag)
{
    int status = 0;
    //uint32_t header_offset;
    TransactionHeader header;
    FX_FILE *pfile = &log_write_Curr_file;
    static u32 flushWriteLen = 0;

    // 构建事务头
    #ifdef SD_LOG_COMPRESS_EN
    header.magic = MAGIC_LOG_COMPRESS;
    #else
    header.magic = MAGIC_LOG_NO_COMPRESS;
    #endif
    header.logType = logType;
    header.seq_num = gstLogWriteInfo.seqNum;
    header.data_size = dataLen;
    header.status = 0; // 未完成

    // 更新事务状态为已完成
    //如果采取事务的方式写，那么必须得使用seek，但随着日志文件的增大，seek操作会很耗时，导致线程的cpu占有率升高
    header.status = 1;    
    header.crc32 = calculate_crc32(&header, sizeof(TransactionHeader) - sizeof(uint32_t));
    
    status = sd_fx_file_write(pfile, &header, sizeof(TransactionHeader));
    if (status != FX_SUCCESS)
    {
        printf("%s,line:%d,sd_fx_file_write fail status:%d\r\n",__func__,__LINE__,status);
        return;
    }
    
    // 写入日志数据
    status = sd_fx_file_write(pfile, pdata, dataLen);
    if (status != FX_SUCCESS)
    {
        printf("%s,line:%d,sd_fx_file_write fail status:%d\r\n",__func__,__LINE__,status);
    	return;
    }
    
#if 0 //seek 耗时 导致cpu占有率高，删除seek操作

    // 更新事务状态为已完成
    header.status = 1;
    header.crc32 = calculate_crc32(&header, sizeof(TransactionHeader) - sizeof(uint32_t));
    
    // 计算事务头在文件中的位置
    header_offset = curr_file_write_len;
    // 重写事务头(状态为已完成)
    status = fx_file_seek(pfile, header_offset);
    if (status != FX_SUCCESS)
    {
        printf("%s,fx_file_seek fail status:%d\r\n",__func__,status);
        return;
    }
    //status = fx_file_write(pfile, &header, sizeof(TransactionHeader));
    if (status != FX_SUCCESS)
    {
        printf("%s,line:%d,fx_file_write fail status:%d\r\n",__func__,__LINE__,status);
    	return;
    }
    
    //找到文件末尾
    status = fx_file_seek(pfile, curr_file_write_len);
    if (status != FX_SUCCESS)
    {
        printf("%s,fx_file_seek error status:%d\r\n",__func__,status);
        return;
    }
#endif

    // 更新文件大小
    curr_file_write_len += sizeof(TransactionHeader) + dataLen;
    flushWriteLen += sizeof(TransactionHeader) + dataLen;

    gstLogWriteInfo.seqNum++;

    if (flushWriteLen > FILE_FLUSH_LOG_LEN || flushFlag)
    {
        //printf("%s,flush to sd,flushLen:%d\r\n",__func__,flushWriteLen);
        flushWriteLen = 0;
        status = fx_media_flush(&sd_trace_file_disk);
    }

    gul_sd_writeLen += dataLen;
    
    if (curr_file_write_len >= gulTraceFileMaxSize || gstLogWriteInfo.seqNum >= LOG_MAX_SEQ_NUM)
    {
        
        printf("%s,flush file_len:%lu,maxFileLen:%lu\r\n",__func__,curr_file_write_len,gulTraceFileMaxSize);

        fx_file_close(pfile);
        
        status = fx_media_flush(&sd_trace_file_disk);
        flushWriteLen = 0;
        if (gstLogWriteInfo.seqNum >= 0xFFFFFFFF)
            gstLogWriteInfo.seqNum = 0;
        
        sdcard_openNewLogFile();
    }
}

#if 1
#include "lz4.h"
#include <stdio.h>

// 可选：如果内存对齐有严格要求，可以强制对齐（Cortex-A9 推荐 8 字节对齐）
static LZ4_stream_t g_lz4_compress_stream __attribute__((aligned(8)));

/**
 * @brief 压缩线程调用的接口
 */
int my_lz4_compress(const char* src, int src_size, char* dst, int max_dst_size) {
    // 执行压缩
    int compressed_size = LZ4_compress_fast_extState(
        &g_lz4_compress_stream, 
        src, dst, src_size, max_dst_size, 
        1 // acceleration
    );

    return compressed_size;
}

/**
 * @brief 解压线程调用的接口
 */
int my_lz4_decompress(const char* src, int src_size, char* dst, int maxDecompressedSize) {
    // 解压根本不需要 g_lz4_compress_stream！
    // 直接调用标准解压 API 即可，天然线程安全
    int decompressed_size = LZ4_decompress_safe(src, dst, src_size, maxDecompressedSize);
    
    return decompressed_size;
}

#endif
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
void sdcard_log_thread_entry(u32 para)
{
    int status = 0;
    msg_sdcard_head_struct_t msg = { 0 };

    #ifdef SD_LOG_COMPRESS_EN
    static char compress_destBuffer[LOG_TYPE_INVALID][LOG_MAX_LEN_IN_SDCARD] = {0};
    u32 compressedLen[LOG_TYPE_INVALID] = {0};
    #endif
    
    
    // 【关键】：首次使用前，或者在数据流不连续时，必须初始化 Stream
    // 如果是连续压缩多个相关的数据块，则不需要每次初始化，以保留哈希表提高压缩率
    LZ4_initStream(&g_lz4_compress_stream, sizeof(g_lz4_compress_stream));

	while (1) 
    {
        //status = osalQueuePend(&sdcardLogMsgQ, &msg);
        status = osalQueueReceive(&sdcardLogMsgQ, &msg,20);
        if (status == TX_SUCCESS)
        {
            //write log to file
            if(1 == sd_log_switch)
            {
                //printf("write log to sd\r\n");
                
                #ifdef SD_LOG_COMPRESS_EN
                originalLen += msg.logLength;                
                int compLen = my_lz4_compress((char*)msg.logPtr,msg.logLength,&compress_destBuffer[msg.logType][compressedLen[msg.logType]+sizeof(unsigned short)],LOG_MAX_LEN_IN_SDCARD - compressedLen[msg.logType]);
                if(compLen > 0)
                {
                    compressLen += compLen;
                    
                    *((unsigned short*)(&compress_destBuffer[msg.logType][compressedLen[msg.logType]])) = compLen;
                    compressedLen[msg.logType] += compLen + sizeof(unsigned short);
                    
                    if (compressedLen[msg.logType] > (LOG_MAX_LEN_IN_SDCARD/2))
                    {
                        sdcard_WriteLogFile(msg.logType,(u8*)compress_destBuffer[msg.logType],compressedLen[msg.logType],0);
                        
                        compressedLen[msg.logType] = 0;

                    }                    
                }
                else
                {
                    compressErrCnt++;
                }

                /*
                int deCompLen = my_lz4_decompress(compress_destBuffer,compLen,msg.logPtr,msg.logLength);
                if (deCompLen > 0)
                {
                    deCompressLen += deCompLen;
                }
                else
                {
                    deCompressErrCnt++;
                }
                */
                #else                
                sdcard_WriteLogFile(msg.logType,msg.logPtr,msg.logLength,0);
                #endif
            }
            

            if (msg.logPtr) osalBlockPut(msg.logPtr);
        }
        else
        {
            #ifdef SD_LOG_COMPRESS_EN
            for (int logType = LOG_TYPE_PS_PRINT; logType < LOG_TYPE_INVALID; logType++)
            {
                if (compressedLen[logType] > 0)
                {
                    if(1 == sd_log_switch)                    
                    {
                        sdcard_WriteLogFile(logType,(u8*)compress_destBuffer[logType],compressedLen[logType],1);                        
                    }
                    compressedLen[logType] = 0;
                }     
            }
            #endif
            
        }
	}

    sd_log_task_exit = 1;
}
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int logFile_init()
{
    int status = 0;
    ULONG actual_size = 0;
    uint32_t crc32;
    FX_FILE *pfile = &log_write_info_file;
        
    status = fx_file_open(&sd_trace_file_disk, pfile, LOG_WRITE_FILE_NAME, FX_OPEN_FOR_WRITE);
    if (status != FX_SUCCESS)
    {
        printf("%s,file:%s open fail,create file now\r\n",__func__,LOG_WRITE_FILE_NAME);
        
        status = sd_fx_file_create(&sd_trace_file_disk, LOG_WRITE_FILE_NAME);
        if (status != FX_SUCCESS)
        {
            printf("%s,fx_file_create fail status:%d\r\n",__func__,status);
            return status;
        }
        
        status = fx_file_open(&sd_trace_file_disk, pfile, LOG_WRITE_FILE_NAME, FX_OPEN_FOR_WRITE);
        if (status != FX_SUCCESS)
        {
            printf("%s,fx_file_open fail status:%d\r\n",__func__,status);
            return status;
        }

    }
    else
    {
        status = fx_file_seek(pfile, 0);
        if (status != FX_SUCCESS)
        {
            printf("%s,fx_file_seek fail status:%d\r\n",__func__,status);
            return status;
        }
        
        status = fx_file_read(pfile, &gstLogWriteInfo, sizeof(LogWriteInfo), &actual_size);
        if (status != FX_SUCCESS)
        {
            printf("%s,fx_file_read fail status:%d\r\n",__func__,status);
        	return status;
        }
    }

    //status =  fx_file_close(pfile);

    crc32 = calculate_crc32(&gstLogWriteInfo, sizeof(LogWriteInfo) - sizeof(uint32_t));

    if (crc32 != gstLogWriteInfo.crc32 || gstLogWriteInfo.magicNum != MAGIC_NUM_SDCARD)
    {
        printf("%s,warning crc:%lu--%lu,magicNum:%lx\r\n",__func__,crc32, gstLogWriteInfo.crc32,gstLogWriteInfo.magicNum);
        gstLogWriteInfo.logWriteIndex = 0;
        gstLogWriteInfo.magicNum = MAGIC_NUM_SDCARD;
        gstLogWriteInfo.seqNum = 0;
    }

    status = sdcard_openNewLogFile();
    if (status != FX_SUCCESS)
    {        
        plLog(ERR, "%s,line:%d sdcard_openNewLogFile error status:%d\r\n",__func__,__LINE__,status);
    }

    
    plLog(INF, "%s, succ exit\r\n",__func__);
    return status;
    
    
}
/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
u8 *sdcard_getLogBuffer(u32 *pBufferLen)
{
    u8 *pbuffer = NULL;
    int status;
    
    status = osalBlockGet(&sdcardLogBlockPool, pbuffer);
    if (status) return NULL;

    *pBufferLen = MAX_SDCARD_LOG_BUFFER_SIZE - 64/*MEMORY_ALIGNMENT_SIZE*/ - sizeof(void*);
    return pbuffer;
}

void sdcard_log_proc(u8 logType,u8 *pdata,u32 dataLen)
{
    int status = 0;
    u8 *logBuffer = NULL;
    u32 bufferLen = 0;
    msg_sdcard_head_struct_t sdcardMsg;

    //printf(">>>> %s,logType:%d dataLen:%lu \r\n",__func__,logType,dataLen);
    gul_sdLogRcvSize += dataLen;

    logBuffer = sdcard_getLogBuffer(&bufferLen);
    if (NULL == logBuffer)
    {
        //printf("%s,sdcard_getLogBuffer error,drop log\r\n",__func__);
        gul_sdLogDiscardCount++;
        gul_sdLogDiscardSize += dataLen;
        return;
    }
    if (bufferLen < dataLen)
    {
        printf("%s,buffer size:%lu is less than log:%lu size\r\n",__func__,bufferLen,dataLen);
        osalBlockPut(logBuffer);
        return;
    }

    sdcardMsg.logType = logType;
    sdcardMsg.logPtr = logBuffer;
    sdcardMsg.logLength = dataLen;
    memcpy(logBuffer,pdata,dataLen);
    
    status = osalQueuePost(&sdcardLogMsgQ, (void*)&sdcardMsg);
    if (status)
    {
        osalBlockPut(logBuffer);
        //printf("%s,sdcardLogMsgQ is full\r\n",__func__);
        gul_sdLogDiscardCount_1++;
        return;
    }

    
}


/***************************************************************************************

* Function:     
*
* Parameters:  
*               
*               
*
* Returns:      
*
* Description:  
***************************************************************************************/
int sdcard_log_init()
{
    int status = 0;
    
    //testSortFun();

    gulTraceFileMaxSize = getTraceFileMaxSize();

    plLog(INF, "%s,fileMaxSize:%d(K byte), traceFilesCount:%d\r\n",__func__,gulTraceFileMaxSize/1024,LOG_FILE_MAX_COUNT);

    status = logFile_init();
    if (status != FX_SUCCESS)
    {
         plLog(ERR, "%s,logFile_init error status:%d\r\n",__func__,status);
        return -1;
    }    

    status = osalTaskCreate(&sdcard_log_thread, "sdcard_log_thread", sdcard_log_thread_entry, (u32)NULL, sdcard_log_stack_buffer, SDCARD_LOG_TASK_STACK_SIZE,28);
    if (status != TX_SUCCESS)
    {
         plLog(ERR, "%s task create fail \r\n",__func__);
        return -2;
    }

    plLog(INF, "%s succ exit\r\n",__func__,status);
    return 0;
}



#if 1
void fx_entry_test()
{
    char entry_name[128] = {0};
    int status = 0;
    FX_FILE fileTest;
    FX_FILE *pfile = &fileTest;
    u32 fileLength = 0;
    int ret = 0;

    //status = fx_directory_first_entry_find(&sd_trace_file_disk,entry_name);
    //if(0 == status) printf("first entry_name:%s\r\n",entry_name);
    
    while(0 == status)
    {
        memset(entry_name,0x0,128);
        status = fx_directory_next_entry_find(&sd_trace_file_disk,entry_name);
        if(0 == status) 
        {
            ret = fx_file_open(&sd_trace_file_disk, pfile, entry_name, FX_OPEN_FOR_WRITE);
            if (ret == 0)
            {
                fileLength += pfile->fx_file_current_file_size;
                printf("curr entry_name:%s,file_size:%u,fileLength:%lu\r\n",entry_name,pfile->fx_file_current_file_size,fileLength);
                status =  fx_file_close(pfile);
                
            }
            else
            {
                printf("%s open error,ret:%d\r\n",entry_name,ret);
            }

        }
    }
    
    
}


void testSortFun()
{
    fileHeader headers[5] = {0};
    fileHeader resultHeaders[5] = {0};
    int errFlag = 0;

    headers[0].magic = 0;
    headers[0].fileIndex = 0;
    headers[0].seq_start_num = 1000;
    

    headers[1].magic = 1;
    headers[1].fileIndex = 1;
    headers[1].seq_start_num = 1000;

    headers[2].magic = 2;
    headers[2].fileIndex = 2;
    headers[2].seq_start_num = 300;

    headers[3].magic = 3;
    headers[3].fileIndex = LOG_FILE_MAX_COUNT - 2;
    headers[3].seq_start_num = 1000;

    headers[4].magic = 4;
    headers[4].fileIndex = LOG_FILE_MAX_COUNT - 1;
    headers[4].seq_start_num = 1000;

    sortFileHeaders(headers,5);

    resultHeaders[0].magic = 2;
    resultHeaders[0].fileIndex = 2;
    resultHeaders[0].seq_start_num = 300;
    

    resultHeaders[1].magic = 3;
    resultHeaders[1].fileIndex = LOG_FILE_MAX_COUNT - 2;
    resultHeaders[1].seq_start_num = 1000;

    resultHeaders[2].magic = 4;
    resultHeaders[2].fileIndex = LOG_FILE_MAX_COUNT - 1;
    resultHeaders[2].seq_start_num = 1000;

    resultHeaders[3].magic = 0;
    resultHeaders[3].fileIndex = 0;
    resultHeaders[3].seq_start_num = 1000;

    resultHeaders[4].magic = 1;
    resultHeaders[4].fileIndex = 1;
    resultHeaders[4].seq_start_num = 1000;

    if(memcmp(resultHeaders,headers,5*sizeof(fileHeader)))
    {
        printf("error 000\r\n");
        errFlag = 1;
    }

    
    headers[0].magic = 0;
    headers[0].fileIndex = 0;
    headers[0].seq_start_num = 1000;

    headers[1].magic = 1;
    headers[1].fileIndex = 1;
    headers[1].seq_start_num = 100;

    headers[2].magic = 2;
    headers[2].fileIndex = 2;
    headers[2].seq_start_num = 300;

    headers[3].magic = 3;
    headers[3].fileIndex = 3;
    headers[3].seq_start_num = 400;

    headers[4].magic = 4;
    headers[4].fileIndex = LOG_FILE_MAX_COUNT - 1;
    headers[4].seq_start_num = 1000;


    sortFileHeaders(headers,5);

    resultHeaders[0].magic = 1;
    resultHeaders[0].fileIndex = 1;
    resultHeaders[0].seq_start_num = 100;

    resultHeaders[1].magic = 2;
    resultHeaders[1].fileIndex = 2;
    resultHeaders[1].seq_start_num = 300;

    resultHeaders[2].magic = 3;
    resultHeaders[2].fileIndex = 3;
    resultHeaders[2].seq_start_num = 400;

    resultHeaders[3].magic = 4;
    resultHeaders[3].fileIndex = LOG_FILE_MAX_COUNT - 1;
    resultHeaders[3].seq_start_num = 1000;
    

    resultHeaders[4].magic = 0;
    resultHeaders[4].fileIndex = 0;
    resultHeaders[4].seq_start_num = 1000;

    if(memcmp(resultHeaders,headers,5*sizeof(fileHeader)))
    {
        printf("error 111\r\n");
        errFlag = 1;
    }

    headers[0].magic = 0;
    headers[0].fileIndex = 0;
    headers[0].seq_start_num = 0xFFFF00FF;
    

    headers[1].magic = 1;
    headers[1].fileIndex = 1;
    headers[1].seq_start_num = 0;

    headers[2].magic = 2;
    headers[2].fileIndex = 2;
    headers[2].seq_start_num = 300;

    headers[3].magic = 3;
    headers[3].fileIndex = LOG_FILE_MAX_COUNT - 2;
    headers[3].seq_start_num = 0xFFFF00FF;

    headers[4].magic = 4;
    headers[4].fileIndex = LOG_FILE_MAX_COUNT - 1;
    headers[4].seq_start_num = 0xFFFF00FF;

    sortFileHeaders(headers,5);

    
    resultHeaders[0].magic = 3;
    resultHeaders[0].fileIndex = LOG_FILE_MAX_COUNT - 2;
    resultHeaders[0].seq_start_num = 0xFFFF00FF;
    

    resultHeaders[1].magic = 4;
    resultHeaders[1].fileIndex = LOG_FILE_MAX_COUNT - 1;
    resultHeaders[1].seq_start_num = 0xFFFF00FF;

    resultHeaders[2].magic = 0;
    resultHeaders[2].fileIndex = 0;
    resultHeaders[2].seq_start_num = 0xFFFF00FF;

    resultHeaders[3].magic = 1;
    resultHeaders[3].fileIndex = 1;
    resultHeaders[3].seq_start_num = 0;

    resultHeaders[4].magic = 2;
    resultHeaders[4].fileIndex = 2;
    resultHeaders[4].seq_start_num = 300;

    if(memcmp(resultHeaders,headers,5*sizeof(fileHeader)))
    {
        printf("error 222\r\n");
        errFlag = 1;
    }
    

    headers[0].magic = 0;
    headers[0].fileIndex = 0;
    headers[0].seq_start_num = 0;

    headers[1].magic = 1;
    headers[1].fileIndex = 1;
    headers[1].seq_start_num = 100;

    headers[2].magic = 2;
    headers[2].fileIndex = 2;
    headers[2].seq_start_num = 100;

    headers[3].magic = 3;
    headers[3].fileIndex = LOG_FILE_MAX_COUNT - 2;
    headers[3].seq_start_num = 0xFFFF0000;

    headers[4].magic = 4;
    headers[4].fileIndex = LOG_FILE_MAX_COUNT - 1;
    headers[4].seq_start_num = 0xFFFF00FF;

    sortFileHeaders(headers,5);

    resultHeaders[0].magic = 3;
    resultHeaders[0].fileIndex = LOG_FILE_MAX_COUNT - 2;
    resultHeaders[0].seq_start_num = 0xFFFF0000;
    

    resultHeaders[1].magic = 4;
    resultHeaders[1].fileIndex = LOG_FILE_MAX_COUNT - 1;
    resultHeaders[1].seq_start_num = 0xFFFF00FF;

    resultHeaders[2].magic = 0;
    resultHeaders[2].fileIndex = 0;
    resultHeaders[2].seq_start_num = 0;

    resultHeaders[3].magic = 1;
    resultHeaders[3].fileIndex = 1;
    resultHeaders[3].seq_start_num = 100;

    resultHeaders[4].magic = 2;
    resultHeaders[4].fileIndex = 2;
    resultHeaders[4].seq_start_num = 100;

    if(memcmp(resultHeaders,headers,5*sizeof(fileHeader)))
    {
        printf("error 333\r\n");
        errFlag = 1;
    }

    headers[0].magic = 0;
    headers[0].fileIndex = 0;
    headers[0].seq_start_num = 0;

    headers[1].magic = 1;
    headers[1].fileIndex = 1;
    headers[1].seq_start_num = 100;

    headers[2].magic = 2;
    headers[2].fileIndex = 2;
    headers[2].seq_start_num = 100;

    headers[3].magic = 3;
    headers[3].fileIndex = LOG_FILE_MAX_COUNT - 2;
    headers[3].seq_start_num = 1000000;

    headers[4].magic = 4;
    headers[4].fileIndex = LOG_FILE_MAX_COUNT - 1;
    headers[4].seq_start_num = 2000000;

    sortFileHeaders(headers,5);

    resultHeaders[0].magic = 0;
    resultHeaders[0].fileIndex = 0;
    resultHeaders[0].seq_start_num = 0;

    resultHeaders[1].magic = 1;
    resultHeaders[1].fileIndex = 1;
    resultHeaders[1].seq_start_num = 100;

    resultHeaders[2].magic = 2;
    resultHeaders[2].fileIndex = 2;
    resultHeaders[2].seq_start_num = 100;

    resultHeaders[3].magic = 3;
    resultHeaders[3].fileIndex = LOG_FILE_MAX_COUNT - 2;
    resultHeaders[3].seq_start_num = 1000000;
    

    resultHeaders[4].magic = 4;
    resultHeaders[4].fileIndex = LOG_FILE_MAX_COUNT - 1;
    resultHeaders[4].seq_start_num = 2000000;

    if(memcmp(resultHeaders,headers,5*sizeof(fileHeader)))
    {
        printf("error 444\r\n");
        errFlag = 1;
    }

    if (errFlag != 1)
        printf("\r\n-------------OK------------------\r\n");
    

}

#endif
#endif

