
/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _NW_FATHER_H_
#define _NW_FATHER_H_
#include   <stdbool.h>
#include <assert.h>
#include "data_type_def.h"
#include "psinterface.h"
#include "os_porting.h"
#include "mac_common.h"
#include "nw_buffer.h"
#ifdef __cplusplus
extern "C" {
#endif
#pragma pack(1) 

#define WAIT_NEW_FATHER_ACK_DURA TIME_TO_TICKS(320*10)
	u32 clock_backtrack(u8 start_node, u32 check_node);
	s8 cal_clk_rank(u8 node);
	s8 father_lost_update_msg_hdl(void*);
	u8 search_new_father(u8 local, u8 old_father);
	s8 waite_newfather_tmr_expire(void);
	s8 father_lost_dispose(u8 nodeid);
	s8 father_lost_update_ack_msg_hdl(void* sduptr);
#pragma pack()
#ifdef __cplusplus
}
#endif
#endif