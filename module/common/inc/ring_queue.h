/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef RING_QUEUE_H
#define RING_QUEUE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "trace.h"
#define GET_REG32(r)            (*((volatile unsigned int*)(r)))
#define SET_REG32(r,v)          (*((volatile unsigned int*)(r)) = ((unsigned int)(v)))

// 环形队列结构体定义（移除了count字段）
typedef struct {
    void* buffer;           // 缓冲区指针
    size_t element_size;    // 每个元素的大小（字节）
    size_t capacity;        // 队列容量（元素个数）
    size_t head;            // 队头索引
    size_t tail;            // 队尾索引
    size_t buffer_size;     // 缓冲区总大小
} ring_queue_t;

// 错误码定义
typedef enum {
    RQ_SUCCESS = 0,
    RQ_ERROR_INVALID_PARAM,
    RQ_ERROR_MEMORY_FAIL,
    RQ_ERROR_QUEUE_FULL,
    RQ_ERROR_QUEUE_EMPTY,
    RQ_ERROR_BUFFER_SIZE_MISMATCH
} rq_error_t;

#if 0
#define RING_Q_SET_HEAD(ringQ,value)            (ringQ->head = value)
#define RING_Q_GET_HEAD(ringQ)                  (ringQ->head) 


#define RING_Q_SET_TAIL(ringQ,value)            (ringQ->tail = value)
#define RING_Q_GET_TAIL(ringQ)                  (ringQ->tail)

#else
#define RING_Q_SET_HEAD(ringQ,value)        SET_REG32(DSP_TRACE_ADDR_BASE,value)
#define RING_Q_SET_HEAD_TMP(ringQ,value)    (ringQ->head = value)

#define RING_Q_GET_HEAD(ringQ)              GET_REG32(DSP_TRACE_ADDR_BASE)

#define RING_Q_GET_TAIL_TMP(ringQ)          (ringQ->tail)
#define RING_Q_SET_TAIL_TMP(ringQ,value)    (ringQ->tail = value)
#define RING_Q_SET_TAIL(ringQ,value)        SET_REG32(DSP_TRACE_ADDR_BASE+4,value)
#define RING_Q_GET_TAIL(ringQ)              GET_REG32(DSP_TRACE_ADDR_BASE+4)

#endif

// 辅助函数：计算队列中元素个数
static inline size_t rq_calculate_count(const ring_queue_t* queue) {
    if (queue == NULL) {
        return 0;
    }
    
    if (RING_Q_GET_TAIL(queue) >= RING_Q_GET_HEAD(queue)) {
        return RING_Q_GET_TAIL(queue) - RING_Q_GET_HEAD(queue);
    } else {
        return queue->capacity - RING_Q_GET_HEAD(queue) + RING_Q_GET_TAIL(queue);
    }
}

// 辅助函数：检查队列是否为空
static inline bool rq_check_empty(const ring_queue_t* queue) {
    if (queue == NULL) {
        return true;
    }
    return RING_Q_GET_HEAD(queue) == RING_Q_GET_TAIL(queue);
}

// 辅助函数：检查队列是否已满
static inline bool rq_check_full(const ring_queue_t* queue) {
    if (queue == NULL) {
        return false;
    }
    return ((RING_Q_GET_TAIL(queue) + 1) % queue->capacity) == RING_Q_GET_HEAD(queue);
}

// 辅助函数：检查队列是否已满
static inline bool rq_check_full_tmp(const ring_queue_t* queue) {
    if (queue == NULL) {
        return false;
    }
    return ((RING_Q_GET_TAIL_TMP(queue) + 1) % queue->capacity) == RING_Q_GET_HEAD(queue);
}


/**
 * 创建环形队列
 * @param element_size: 每个元素的大小（字节）
 * @param capacity: 队列容量（元素个数）
 * @param buffer: 外部提供的缓冲区（可为NULL，此时函数内部自动分配）
 * @param buffer_size: 缓冲区大小（字节）
 * @return: 成功返回队列指针，失败返回NULL
 */
rq_error_t rq_create(ring_queue_t* queue,size_t element_size, void* buffer, size_t buffer_size);

/**
 * 入队操作
 * @param queue: 队列指针
 * @param element: 要入队的元素指针
 * @return: 错误码
 */
rq_error_t rq_enqueue(ring_queue_t* queue, const void* element);

/**
 * 出队操作
 * @param queue: 队列指针
 * @param element: 存储出队元素的缓冲区指针
 * @return: 错误码
 */
rq_error_t rq_dequeue(ring_queue_t* queue, void* element);

/**
 * 查看队头元素（不移除）
 * @param queue: 队列指针
 * @param element: 存储队头元素的缓冲区指针
 * @return: 错误码
 */
rq_error_t rq_peek(const ring_queue_t* queue, void* element);

/**
 * 检查队列是否为空
 * @param queue: 队列指针
 * @return: true-空，false-非空
 */
bool rq_is_empty(const ring_queue_t* queue);

/**
 * 检查队列是否已满
 * @param queue: 队列指针
 * @return: true-满，false-未满
 */
bool rq_is_full(const ring_queue_t* queue);

/**
 * 获取队列当前元素个数
 * @param queue: 队列指针
 * @return: 当前元素个数
 */
size_t rq_size(const ring_queue_t* queue);

/**
 * 获取队列容量
 * @param queue: 队列指针
 * @return: 队列容量
 */
size_t rq_capacity(const ring_queue_t* queue);

/**
 * 清空队列
 * @param queue: 队列指针
 */
void rq_clear(ring_queue_t* queue);

/**
 * 打印队列状态信息（用于调试）
 * @param queue: 队列指针
 */
void rq_print_info(const ring_queue_t* queue);

rq_error_t rq_bulk_dequeue(ring_queue_t* queue, void* buffer, size_t buffer_size, size_t* elements_read);
rq_error_t rq_bulk_dequeue_ext(ring_queue_t* queue, void* buffer, size_t buffer_size, size_t* all_elements_size);
rq_error_t rq_enqueue_ext(ring_queue_t* queue, const void* element,int elementRealSize);


#endif // RING_QUEUE_H

