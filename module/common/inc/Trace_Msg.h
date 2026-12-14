#ifndef _TRACE_MSG_H_
#define _TRACE_MSG_H_

#include<stdio.h>
#include "psinterface.h"
#include "ps_sw_config.h"
#include "mac_rlc_common.h"

void Trace_out(u16 src, u16 msgID, u16 dst, u32* msgBodyPtr); //common function to output peer msg
int layerMsgFilterByPass(u16 msgID);

#endif
