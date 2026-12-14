/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#ifdef __cplusplus
extern "C" {
#endif
#include "trace.h"
#include "l1drv.h"
#include "os_porting.h"
#include "ps_sw_config.h"
#include "sys_types.h"
#include <assert.h>
#include <stdio.h>
#define  MAX_DSP_LOG_SIZE (64)
#define  MAX_DSP_WITH_HEAD (MAX_DSP_LOG_SIZE + sizeof(sys_trace_head_t))
#if (MAX_DSP_LOG_SIZE > 64)
#error too large size for DSP trace
#endif

#define TRACE_OK   (0)

#define TRACE_SIZE_TOO_LARGE  (-1)

#define TRACE_MEM_NOT_AVAIL   (-2)

char* ps_log_buffer = NULL;

u8 bin_mem[32*1024+sizeof(trace_mem_ctl_t)];

#define TRACE_CALLBACK
	/*************************************************************************
	* Function:           pingpong_buff_select
	* Description:        to decide which buffer is write and which buffer is read.
	* Input:              N/A
	* Output:             N/A
	* Others:             The output variables are inside calling functions
	* Return:             N/A
	*************************************************************************/
	void pingpong_buff_select(void)
	{
		static u8 pre_sf = 0xff;
		u8 sf = 0;
		//currently use subframe to sync PS and DSP to switch between ping pong buffer.
#ifndef WIN32
		sf = l1drv_reg_read(LTEUE_SYS_SUBFRAME_REG);
#endif
		if (sf != pre_sf)
		{
			PINGPONG_BUFF_SWITCH((sf % 2 == 0 ? 0 : 1));
			pre_sf = sf;
		}
	}

	/*************************************************************************
	* Function:           dsp_trace_output
	* Description:        DSP log writing to pingpong buffer.
	* Global Var Access:  OSPrioCur                 Current task's priority
	* Global Var Update:  TaskMemPoolIndexArray     Global array of task memory offset
	* Input:              fmt                       Format print parameters
	* Output:             N/A
	* Others:             The output variables are inside calling functions
	* Return:             N/A
	*************************************************************************/
	s8 dsp_trace_output(const char* buf,u8 fn,u8 sfn,u16 super_fn)
	{
		u8 buff[MAX_DSP_LOG_SIZE+sizeof(sys_trace_head_t)] = {0};
		u8 length = 0;
		sys_trace_head_t * head = (sys_trace_head_t*)buff;
		head->systime.fram = fn;
		head->systime.sub_frame = sfn;
		head->strem_type = ASCII_STREAM;
		head->trace_src = DSP_LOG;
		head->systime.sysfram = super_fn;
		head->len = (u16)(strlen((const char*)buf)>5 ? strlen((const char*)buf)-5:0);
		memcpy(buff+sizeof(sys_trace_head_t),buf+5,head->len);
		pingpong_buff_select();
		if (DSP_LOG_WRITE_BUFFER_SIZE < GET_PINGPONG_CTRL_PTR()->w_off)
		{
			printf("trace: size left too small\n");
			return TRACE_SIZE_TOO_LARGE;
		}
		u8 left = (DSP_LOG_WRITE_BUFFER_SIZE - GET_PINGPONG_CTRL_PTR()->w_off);
		if ( left >= (length+ sizeof(sys_trace_head_t)))
		{
			//TODO:write super frame,  frame,sub_frame
			((sys_trace_head_t*)buff)->len = length;
			memcpy(GET_PINGPONG_CTRL_PTR()->w_off + GET_DSP_LOG_WRITE_BUFF, buff, length + sizeof(sys_trace_head_t));
			GET_PINGPONG_CTRL_PTR()->w_off += length;
		}
		else
		{
            //for debug use.
			printf("trace lost\n");
			return TRACE_SIZE_TOO_LARGE;
		}
		return TRACE_OK;
	}

	void move_log2ipbuffer(u8* buffer,u8 log_src)
	{
		if (buffer == NULL)
			return;
		switch (log_src)
		{
		case ARM_LOG:
		case AT_LOG:
		case TRACE_LOG:
			break;
		case DSP_LOG:
		{
			//for (u8 i = dsp_trace_buff.r_index; i < dsp_trace_buff.w_index;dsp_trace_buff.r_index++,i++)
			{
				//move_log2ipbuffer(buffer,DSP_LOG);
			}
		}
			break;
		default:
			break;
		}
	}

	s8 write_ps_log2buff(u8* log)
	{
		u32 r_ptr = get_ps_r_pos();
		u32 w_ptr = get_ps_w_pos();
		//first 2 bytes is the length of the trace including lenth bytes
		u16 len = *(u16*)log;
	    u8 pad =~(len & 0x03)+1;
		if(w_ptr>=r_ptr)
		{
		    u16 real_len = len + pad;
			if((real_len)<=(PS_TRACE_END_POS-r_ptr))
			{
				memcpy((void*)(w_ptr+PS_TRACE_START_ABS_POS),log,len);
				set_ps_w_pos(len+pad);
			}
			else if(real_len + r_ptr - PS_TRACE_END_POS <=r_ptr)
			{
				memcpy((void*)(w_ptr+PS_TRACE_START_ABS_POS),log,PS_TRACE_END_POS - w_ptr);
				u16 left_size = len + r_ptr - PS_TRACE_END_POS;
				memcpy(PS_TRACE_START_ABS_POS,log+PS_TRACE_END_POS - w_ptr,left_size);
	            set_ps_w_pos(real_len + r_ptr - PS_TRACE_END_POS);
			}
			else
			{
				printf("no buffer\r\n");
				return TRACE_MEM_NOT_AVAIL;
			}

            return TRACE_OK;
		}
		else if(w_ptr+len+pad<=r_ptr)
		{
			memcpy((void*)(w_ptr+PS_TRACE_START_ABS_POS),log,len);
			set_ps_w_pos(len+pad);
			return TRACE_OK;
		}
		else
		{
			printf("no buffer2\r\n");
			return TRACE_MEM_NOT_AVAIL;
		}
	}

	s8 read_ps_logfrombuff(u8* dst)
	{
		u32 r_ptr = get_ps_r_pos();
		u32 w_ptr = get_ps_w_pos();
		u32 off = 0;
		if(r_ptr==w_ptr)
			return TRACE_OK;
		trace_head_t head;
		add_trace_head(&head,ARM_LOG,ASCII_STREAM);
		memcpy(dst,(void*)&head,sizeof(head));
		off+=sizeof(head);
		if(r_ptr<w_ptr)
		{
			//todo:
			memcpy(dst+off,PS_TRACE_START_ABS_POS+r_ptr,w_ptr-r_ptr);
		}
		else if(w_ptr < r_ptr)
		{
			memcpy(dst+off,PS_TRACE_START_ABS_POS+r_ptr,PS_TRACE_END_POS - r_ptr);
			off+=(PS_TRACE_END_POS - r_ptr);
			memcpy(dst+off,PS_TRACE_START_ABS_POS,w_ptr);
		}
		set_ps_r_pos(w_ptr);
		return TRACE_OK;
	}

enum  {
	ARM_LOG_BUFF,
	DSP_LOG_BUFF
};
	TRACE_CALLBACK u8 read_log2ippack(u8* dst)
	{
		u8 buff_src = trace_souce_buff_select();
		switch(buff_src)
		{
		case ARM_LOG_BUFF:
			read_ps_logfrombuff(dst);
			break;
		case DSP_LOG_BUFF:
			//move_dsp_log(dst);
			break;
		default:
			break;
		}
		return TRACE_OK;
	}

	static u32 word_sync = 0x64636261;   //a,b,c,d
#define __INLINE__     __inline
//#define  MAX_LOG_SIZE  (640)
	u8 piece_record[MAX_LOG_SIZE] = { 0 };
	u32 expect_record = 0;
	u32 record_num = 0;
	u32 lost_num = 0;
	u32  total_num = 0;
	char dsp_sysfram[20] = "sysframe :0x    \r\n\0";
	static __INLINE__ bool check_delimit(u8* buff)
	{
#if (ASCII_SYNC_CHAR)
		u8 result = memcmp(buff, syncchar, sizeof(syncchar));
		return  (result == 0) ? true : false;
#else
		return (*(u32*)(buff) == word_sync);
#endif
	}

	s32 scan_filter_head(u8* buffer, trace_head_t* head_info)
	{
		s16 pos = -1;
		u16 off = 0;
		if (*(u32*)buffer != word_sync)
			return -1;
		pos = 0;

		if (pos < 0)
		{
			return -1;
		}
		trace_head_t* head = (trace_head_t*)(buffer + pos);
		memcpy(head_info, head, sizeof(trace_head_t));
		switch (head->strem_type)
		{
		case ASCII_STREAM:
		case BINARY_STREAM:
		{
			return (pos + sizeof(trace_head_t));
		}
			break;
		default:
		{
			off = (((trace_head_t*)0)->trace_src);
#ifndef WIN32
			xil_printf("bad type %d\n", pos + off);
#endif
			return -1;
		}
			break;
		}
	}

	u8* scan_piece_trace(u8* buff, u8 trace_src)
	{
		u8 off = 0;
		u16 piece_len = 0;
		u8 pad = 0;
		if (trace_src == DSP_LOG)
		{
			off = 1;
			piece_len = *(u8*)(buff);
			if(piece_len!=64)
			{
#ifndef WIN32
				xil_printf("sss\n");
#endif
			}
			assert(piece_len==64);
		}
		else
		{
			off = 2;
			piece_len = *(u16*)(buff);
		}
		pad = (4 - (piece_len & 0x03)) & 0x03;
		if (piece_len > MAX_LOG_SIZE)
			assert(0);
		off = piece_len + pad;
		buff += off;
		return buff;
	}

	u8* scan_block_trace(u8* buff, u8 trace_src, u16 remaining)
	{
		u8* ptr = NULL;
		ptr = scan_piece_trace(buff, trace_src);
		while (!check_delimit(ptr) && ((ptr - buff) < remaining))
		{
			ptr = scan_piece_trace(ptr, trace_src);
		}
		return ptr;
	}

	s8 scan_trace(u8* buff, u32 ipdata_len)
	{
		u8* ptr = buff;
		u32 pos = 0;
		s32 result = 0;
		trace_head_t head_info = { 0 };

		while ((pos) < ipdata_len)
		{
			result = scan_filter_head(ptr, &head_info);
			if (result < 0)
			{
				return -1;
			}
			ptr = scan_block_trace(ptr += result, head_info.trace_src, ipdata_len - pos-result);
			pos = (u32)(ptr - buff);
		}
		return 0;
	}
#ifdef ZYNQ7S
	void dsp_logmem_init(void)
	{
		SET_TRACE_R_POS(0);
		SET_TRACE_W_POS(0);
	}
#endif
#ifdef __cplusplus
}
#endif
