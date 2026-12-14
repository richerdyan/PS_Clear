/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef __SYS_COMMON_H__
#define __SYS_COMMON_H__

#include "nw_config.h"

#define MAX_NODE_NUM               (CONFIG_MAX_NODE_NUM)

#define MAX_NODE_INFO_NUM          (MAX_NODE_NUM-1)

#define MAX_ROUTE_PATH_NUM         3
#define MAX_TOTAL_ROUTE_PATH_NUM   (MAX_NODE_NUM * MAX_ROUTE_PATH_NUM)

typedef void* PTIMER;
typedef struct timer
{
    PTIMER handle;
    unsigned char cyc;
    unsigned int index;
} timer;



#endif /* __SYS_COMMON_H__ */

