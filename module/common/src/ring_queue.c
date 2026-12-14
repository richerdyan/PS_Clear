/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/


#include "ring_queue.h"
#include "trace.h"

rq_error_t rq_create(ring_queue_t* queue,size_t element_size, void* buffer, size_t buffer_size) {
    // 参数校验
    if (element_size == 0 || buffer == NULL || queue == NULL) {
        return RQ_ERROR_INVALID_PARAM;
    }

    // 初始化队列参数
    queue->element_size = element_size;
    queue->capacity = buffer_size/element_size;
    //queue->head = 0;
    RING_Q_SET_HEAD(queue,0);
    RING_Q_SET_HEAD_TMP(queue,0);
    //queue->tail = 0;
    RING_Q_SET_TAIL(queue,0);
    RING_Q_SET_TAIL_TMP(queue,0);
    queue->buffer_size = buffer_size;
    queue->buffer = buffer;
    
    return RQ_SUCCESS;
}
rq_error_t rq_enqueue(ring_queue_t* queue, const void* element) {
    if (queue == NULL || element == NULL) {
        return RQ_ERROR_INVALID_PARAM;
    }
    
    // 检查队列是否已满
    if (rq_check_full(queue)) {
        return RQ_ERROR_QUEUE_FULL;
    }
    
    // 计算插入位置
    char* buffer = (char*)queue->buffer;
    char* insert_pos = buffer + (RING_Q_GET_TAIL(queue) * queue->element_size);
    
    // 复制元素到队列
    memcpy(insert_pos, element, queue->element_size);
    
    // 更新队尾指针
    RING_Q_SET_TAIL(queue,(RING_Q_GET_TAIL(queue) + 1) % queue->capacity);
    
    return RQ_SUCCESS;
}

#define RQ_EN_QUEUE_COUNT_ONCE  (12)
rq_error_t rq_enqueue_ext(ring_queue_t* queue, const void* element,int elementRealSize) {
    if (queue == NULL || element == NULL) {
        return RQ_ERROR_INVALID_PARAM;
    }

    static int enQueueCnt = 0;
    
    // 检查队列是否已满
    if (rq_check_full_tmp(queue)) {
        return RQ_ERROR_QUEUE_FULL;
    }
    
    // 计算插入位置
    char* buffer = (char*)queue->buffer;
    char* insert_pos = buffer + (RING_Q_GET_TAIL_TMP(queue) * queue->element_size);
    
    // 复制元素到队列
    //printf("elementRealSize:%d\r\n",elementRealSize);
    memcpy(insert_pos, element, elementRealSize);

    // 更新队尾指针
    RING_Q_SET_TAIL_TMP(queue,(RING_Q_GET_TAIL_TMP(queue) + 1) % queue->capacity);

    if (enQueueCnt++ > RQ_EN_QUEUE_COUNT_ONCE)
    {
        RING_Q_SET_TAIL(queue,queue->tail);

        enQueueCnt = 0;
    }
    
    return RQ_SUCCESS;
}


rq_error_t rq_dequeue(ring_queue_t* queue, void* element) {
    if (queue == NULL || element == NULL) {
        return RQ_ERROR_INVALID_PARAM;
    }
    
    // 检查队列是否为空
    if (rq_check_empty(queue)) {
        return RQ_ERROR_QUEUE_EMPTY;
    }
    
    // 计算移除位置
    char* buffer = (char*)queue->buffer;
    char* remove_pos = buffer + (RING_Q_GET_HEAD(queue) * queue->element_size);
    
    // 复制元素到输出缓冲区
    memcpy(element, remove_pos, queue->element_size);
    
    // 更新队头指针
    RING_Q_SET_HEAD(queue,(RING_Q_GET_HEAD(queue) + 1) % queue->capacity);
     
    return RQ_SUCCESS;
}

rq_error_t rq_peek(const ring_queue_t* queue, void* element) {
    if (queue == NULL || element == NULL) {
        return RQ_ERROR_INVALID_PARAM;
    }
    
    // 检查队列是否为空
    if (rq_check_empty(queue)) {
        return RQ_ERROR_QUEUE_EMPTY;
    }
    
    // 计算队头位置
    char* buffer = (char*)queue->buffer;
    char* head_pos = buffer + (RING_Q_GET_HEAD(queue) * queue->element_size);
    
    // 复制队头元素到输出缓冲区
    memcpy(element, head_pos, queue->element_size);
    
    return RQ_SUCCESS;
}

bool rq_is_empty(const ring_queue_t* queue) {
    return rq_check_empty(queue);
}

bool rq_is_full(const ring_queue_t* queue) {
    return rq_check_full(queue);
}

size_t rq_size(const ring_queue_t* queue) {
    return rq_calculate_count(queue);
}

size_t rq_capacity(const ring_queue_t* queue) {
    if (queue == NULL) {
        return 0;
    }
    // 返回用户指定的容量（减去1个用于检测满状态的元素）
    return queue->capacity > 0 ? queue->capacity - 1 : 0;
}

void rq_clear(ring_queue_t* queue) {
    if (queue == NULL) {
        return;
    }
    RING_Q_SET_HEAD(queue,0);
    RING_Q_SET_TAIL(queue,0);
}

void rq_print_info(const ring_queue_t* queue) {
    if (queue == NULL) {
        printf("Queue is NULL\n");
        return;
    }
    
    size_t current_size = rq_calculate_count(queue);
    
    printf("Ring Queue Info:\n");
    printf("  Element size: %zu bytes\n", queue->element_size);
    printf("  User capacity: %zu elements\n", queue->capacity > 0 ? queue->capacity - 1 : 0);
    printf("  Actual capacity: %zu elements\n", queue->capacity);
    printf("  Current size: %zu elements\n", current_size);
    printf("  Buffer size: %zu bytes\n", queue->buffer_size);
    printf("  Head index: %zu\n", RING_Q_GET_HEAD(queue));
    printf("  Tail index: %zu\n", RING_Q_GET_TAIL(queue));
    printf("  Is empty: %s\n", rq_check_empty(queue) ? "Yes" : "No");
    printf("  Is full: %s\n", rq_check_full(queue) ? "Yes" : "No");
}


// 批量操作函数也需要相应修改

rq_error_t rq_bulk_dequeue(ring_queue_t* queue, void* buffer, size_t buffer_size, size_t* elements_read) {
    if (queue == NULL || buffer == NULL || buffer_size == 0) {
        return RQ_ERROR_INVALID_PARAM;
    }
    
    // 检查队列是否为空
    if (rq_check_empty(queue)) {
        if (elements_read != NULL) {
            *elements_read = 0;
        }
        return RQ_ERROR_QUEUE_EMPTY;
    }
    
    // 计算当前队列中的元素个数
    size_t current_count = rq_calculate_count(queue);
    
    // 计算缓冲区能容纳的最大元素个数
    size_t max_elements = buffer_size / queue->element_size;
    if (max_elements == 0) {
        if (elements_read != NULL) {
            *elements_read = 0;
        }
        return RQ_SUCCESS; // 缓冲区太小，无法读取任何元素
    }
    
    // 计算实际可以读取的元素个数
    size_t actual_elements = (max_elements < current_count) ? max_elements : current_count;
    
    // 执行批量读取
    char* dest_buffer = (char*)buffer;
    char* src_buffer = (char*)queue->buffer;
    
    for (size_t i = 0; i < actual_elements; i++) {
        size_t current_head = (RING_Q_GET_HEAD(queue) + i) % queue->capacity;
        char* element_pos = src_buffer + (current_head * queue->element_size);
        memcpy(dest_buffer + (i * queue->element_size), element_pos, queue->element_size);
    }
    
    // 更新队列状态
    RING_Q_SET_HEAD(queue,(RING_Q_GET_HEAD(queue) + actual_elements) % queue->capacity);
    // 返回实际读取的元素个数
    if (elements_read != NULL) {
        *elements_read = actual_elements;
    }
    
    return RQ_SUCCESS;
}

rq_error_t rq_bulk_dequeue_ext(ring_queue_t* queue, void* buffer, size_t buffer_size, size_t* all_elements_size) {
    if (queue == NULL || buffer == NULL || buffer_size == 0) {
        return RQ_ERROR_INVALID_PARAM;
    }
    
    // 检查队列是否为空
    if (rq_check_empty(queue)) {
        *all_elements_size = 0;
        return RQ_ERROR_QUEUE_EMPTY;
    }
    
    // 计算当前队列中的元素个数
    size_t current_count = rq_calculate_count(queue);
    size_t copyLen = 0;
    
    // 执行批量读取
    char* dest_buffer = (char*)buffer;
    char* src_buffer = (char*)queue->buffer;
    size_t i = 0;
    for ( i = 0; i < current_count && (copyLen + queue->element_size < buffer_size); i++) {
        size_t current_head = (RING_Q_GET_HEAD(queue) + i) % queue->capacity;
        char* element_pos = src_buffer + (current_head * queue->element_size);
        size_t dataLen = ((traceHeader_t *)element_pos)->dataLen;
        memcpy(dest_buffer + copyLen, element_pos,dataLen);
        copyLen += dataLen;
    }
    
    // 更新队列状态
    RING_Q_SET_HEAD(queue,(RING_Q_GET_HEAD(queue) + i) % queue->capacity);
    // 返回实际读取的数据长度
    *all_elements_size = copyLen;
    return RQ_SUCCESS;
}

rq_error_t rq_bulk_enqueue(ring_queue_t* queue, const void* buffer, size_t buffer_size, size_t* elements_written) {
    if (queue == NULL || buffer == NULL || buffer_size == 0) {
        return RQ_ERROR_INVALID_PARAM;
    }
    
    // 计算缓冲区中包含的元素个数
    size_t elements_in_buffer = buffer_size / queue->element_size;
    if (elements_in_buffer == 0) {
        if (elements_written != NULL) {
            *elements_written = 0;
        }
        return RQ_SUCCESS; // 缓冲区数据不足一个完整元素
    }
    
    // 计算当前队列中的元素个数和可用空间
    size_t current_count = rq_calculate_count(queue);
    size_t available_space = (queue->capacity > 0) ? (queue->capacity - 1 - current_count) : 0;
    size_t actual_elements = (elements_in_buffer < available_space) ? elements_in_buffer : available_space;
    
    // 如果队列空间不足，返回错误
    if (actual_elements == 0) {
        if (rq_check_full(queue)) {
            if (elements_written != NULL) {
                *elements_written = 0;
            }
            return RQ_ERROR_QUEUE_FULL;
        }
        // 队列未满但空间不足（可能是缓冲区数据不足一个完整元素）
        if (elements_written != NULL) {
            *elements_written = 0;
        }
        return RQ_SUCCESS;
    }
    
    // 执行批量入队
    const char* src_buffer = (const char*)buffer;
    char* dest_buffer = (char*)queue->buffer;
    
    for (size_t i = 0; i < actual_elements; i++) {
        char* insert_pos = dest_buffer + (RING_Q_GET_TAIL(queue) * queue->element_size);
        memcpy(insert_pos, src_buffer + (i * queue->element_size), queue->element_size);
        RING_Q_SET_TAIL(queue,(RING_Q_GET_TAIL(queue) + 1) % queue->capacity);
    }
    
    // 返回实际写入的元素个数
    if (elements_written != NULL) {
        *elements_written = actual_elements;
    }
    
    return RQ_SUCCESS;
}

