#ifndef __TRACE_H__
#define __TRACE_H__

#ifdef __cplusplus
extern "C" {
#endif
#include   <stdio.h>
#ifndef WIN32
#include   "xil_printf.h"
#endif
#include   "os_porting.h"
#include  "l1drv.h"
#include  "pl_log.h"
#include  "msg.h"
#include  <assert.h>

//#define PS_PRINT_COUNT_EN


#pragma pack(1) 
#define __INLINE__     __inline
#define UNIFIED_LOG_FORMAT
#define IP_PORT (1)
#define USB_PORT (0)
#define DSP_BIN_SRC (0)
#define PRINTQ_SRC (1)
//static const u8 Delimit[8] = {'I','N','S','-','L','O','G','S'};
static const u8 Delimit[4]={'a','b','c','d'};
	enum stream_type
	{
		ASCII_STREAM = 0,
		BINARY_STREAM,
	};

	typedef struct sys_time_fmt {
		u16 sysfram;
		u16 fram : 5;
		u16 sub_frame : 4;
		u16 seq : 7;
	}sys_time_fmt_t;

	typedef struct system_trace_head
	{
		sys_time_fmt_t systime;
		u8 strem_type : 3; // 0: ascii stream  1: binary stream
		u8 trace_src : 5;  // 0: DSP trace  1:PS trace  2: system debug trace.
		u16 len;
		u8 trace[0];
	}sys_trace_head_t;

	typedef struct trace_head
	{
		u8 delimit[4];
		u8 strem_type : 3; // 0: ascii stream  1: binary stream
		u8 trace_src : 5;  // 0: DSP trace  1:PS trace  2: system debug trace.
		u16 super_frame;
		u32 counter;
	}trace_head_t;

	typedef struct {
		u8 mark;     //0: the first half mem  writing, the back half mem reading   1: the first half mem reading ,the back half mem writing;       //
		u8* r_buff;  //addr to read log
		u8* w_buff;  //addr to write log.
		u8 w_off;  //to set write offset in w_buff;
		u8 r_len;     //recorder length of r_buff
	} PingPong_Buff_ctl_t;

#define MAX_DSP_LOG_NUM  (6)
	typedef struct dsp_trace_mem_ctl
	{
		u32 w_pos;
		u32 r_pos;
		u8 buff[0];    //to cache at most 4ms buffer from DSP ,and cached in PS side.
	}trace_mem_ctl_t;
#pragma pack() 
#define  DSP_LOG_WRITE_BUFFER_SIZE  (32*1024)

#if defined(ZYNQ7S)
#define CTRL_WORD_MEM (0xFFFE0000)    //allocate the mem from system memmory.
#else
#define CTRL_WORD_MEM (0xFFFE0000)
#endif
extern u8 bin_mem[32*1024+sizeof(trace_mem_ctl_t)];
#define BIN_MEM_CTRL_START ((u32)bin_mem)
//#define BIN_MEM_CTRL_START  (CTRL_WORD_MEM+32*1024+40)
extern char* ps_log_buffer;
#define  DSP_TRACE_MEM_START_ADDR  (CTRL_WORD_MEM+sizeof(trace_mem_ctl_t))   // global address to hold DSP LOG and can be visited by either PS or DSP
#define  PS_TRACE_END_POS    (MAX_PS_LOG_CACHED_SIZE - sizeof(trace_mem_ctl_t))
#define  PS_TRACE_START_ABS_POS  (ps_log_buffer+sizeof(trace_mem_ctl_t))
#define  GET_TRACE_W_POS     (DSP_TRACE_MEM_START_ADDR+(((trace_mem_ctl_t*)((void*)(CTRL_WORD_MEM)))->w_pos))
#define  GET_TRACE_R_POS     (DSP_TRACE_MEM_START_ADDR+(((trace_mem_ctl_t*)((void*)(CTRL_WORD_MEM)))->r_pos))
#define  SET_TRACE_R_POS(P)  ((((trace_mem_ctl_t*)((void*)(CTRL_WORD_MEM)))->r_pos)= (P))
#define  SET_TRACE_W_POS(P)  ((((trace_mem_ctl_t*)((void*)(CTRL_WORD_MEM)))->w_pos)= (P))
#define  GET_TRACE_TAIL_POS  (DSP_TRACE_MEM_START_ADDR+DSP_LOG_WRITE_BUFFER_SIZE)
#define DSP_FORE_HALF_ADDR     DSP_TRACE_MEM_START_ADDR
#define DSP_BACK_HALF_ADDR     (DSP_TRACE_MEM_START_ADDR + DSP_LOG_WRITE_BUFFER_SIZE)
#define BIN_TRACE_MEM_START_ADDR (BIN_MEM_CTRL_START+sizeof(trace_mem_ctl_t))
#define BIN_TRACE_MEM_TAIL     (u32)(BIN_MEM_CTRL_START+sizeof(bin_mem))
#define GET_BIN_TRACE_R_POS   (u32)(BIN_TRACE_MEM_START_ADDR+(((trace_mem_ctl_t*)((void*)(BIN_MEM_CTRL_START)))->r_pos))
#define GET_BIN_TRACE_W_POS   (u32)(BIN_TRACE_MEM_START_ADDR+(((trace_mem_ctl_t*)((void*)(BIN_MEM_CTRL_START)))->w_pos))
#define  SET_BIN_TRACE_R_POS(P)  ((((trace_mem_ctl_t*)((void*)(BIN_MEM_CTRL_START)))->r_pos)= (P))
#define  SET_BIN_TRACE_W_POS(P)  ((((trace_mem_ctl_t*)((void*)(BIN_MEM_CTRL_START)))->w_pos)= (P))
#define  PINGPONG_BUFF_SWITCH(a)  \
{ \
	((PingPong_Buff_ctl_t*)((void*)CTRL_WORD_MEM))->mark = a;\
	((PingPong_Buff_ctl_t*)((void*)CTRL_WORD_MEM))->r_buff= a==0?(void*)DSP_BACK_HALF_ADDR:(void*)DSP_FORE_HALF_ADDR;\
	((PingPong_Buff_ctl_t*)((void*)CTRL_WORD_MEM))->w_buff= a==0?(void*)DSP_FORE_HALF_ADDR:(void*)DSP_BACK_HALF_ADDR;\
    ((PingPong_Buff_ctl_t*)((void*)CTRL_WORD_MEM))->r_len = ((PingPong_Buff_ctl_t*)((void*)CTRL_WORD_MEM))->w_off; \
	((PingPong_Buff_ctl_t*)((void*)CTRL_WORD_MEM))->w_off = 0; \
}

#define  UNIFIED_LOG_FORMAT_HEAD_SIZE  sizeof(sys_trace_head_t)
#define GET_PINGPONG_CTRL_PTR() ((PingPong_Buff_ctl_t*)CTRL_WORD_MEM)
#define  GET_DSP_LOG_READ_BUFF   (((PingPong_Buff_ctl_t*)CTRL_WORD_MEM)->r_buff)
#define  GET_DSP_LOG_WRITE_BUFF  (((PingPong_Buff_ctl_t*)CTRL_WORD_MEM)->w_buff)
	void pingpong_buff_select(void);
#if 0
	static __INLINE__ void add_trace_head(u8* buff, u8 type, u8 len, u8 src);
#endif
	extern u8 get_l1c_sfn();
	extern u8 get_l1c_sf(void);
	extern u16 get_l1c_superframe(void);
	extern u16 ps_seq;
#if 0
	static __INLINE__ void add_trace_head(u8* buff, u8 type, u8 len, u8 src)
	{
		sys_trace_head_t* ptr = (sys_trace_head_t*)buff;
		ptr->systime.fram = get_l1c_sfn();
		ptr->systime.sub_frame = get_l1c_sf();
		ptr->strem_type = type;
		ptr->trace_src = src;
		ptr->len = len;
	//	ptr->systime.seq = ps_seq++;
	}
#endif
	//static __INLINE__ void copy_dsp_log(void);
#if 0
	extern dsp_trace_buff_t dsp_trace_buff;
	static __INLINE__ void copy_dsp_log(void)
	{
		if (GET_PINGPONG_CTRL_PTR()->r_len > 0)
		{
			if (dsp_trace_buff.w_index < MAX_DSP_LOG_NUM
				&& dsp_trace_buff.r_index<=dsp_trace_buff.w_index)
			{
				memcpy((void*)dsp_trace_buff.buff_ptr[dsp_trace_buff.w_index++], GET_DSP_LOG_READ_BUFF, DSP_LOG_WRITE_BUFFER_SIZE);
			}
			else
			{
				dsp_trace_buff.w_index %= MAX_DSP_LOG_NUM;
				if (dsp_trace_buff.w_index < dsp_trace_buff.r_index)
				{
					memcpy((void*)dsp_trace_buff.buff_ptr[dsp_trace_buff.w_index++], GET_DSP_LOG_READ_BUFF, DSP_LOG_WRITE_BUFFER_SIZE);
				}
				else
				{
					printf("log lost:no buffer\n");
				}

			}
			GET_PINGPONG_CTRL_PTR()->r_len = 0;
		}
	}
#endif
#define GET_PADING(len) ((4- ((len) & 0x03)) & 0x03)
#define GET_REAL_LEN(len) (len + GET_PADING(len))
	static u32 dsp_count = 0;
	static u32 bin_count = 0;
	extern s8 scan_trace(u8* buff, u32 ipdata_len);
	static __INLINE__ u32 move_dsp_log(u8* buff,u32 len)
	{
		//start to config head

		u32 read_pos = (u32)GET_TRACE_R_POS;
		u32 write_pos = (u32)GET_TRACE_W_POS;
		//calculate the total log this time.
		u32 total_len = read_pos<write_pos? write_pos -read_pos:GET_TRACE_TAIL_POS-read_pos+write_pos-DSP_TRACE_MEM_START_ADDR;
		if(read_pos == write_pos)
		{
			return 0;
		}
		u16 super_fram = get_l1c_superframe();
		u32 readLen = 0;
	    u8* pDSPlog  = buff;
		trace_head_t *head = (trace_head_t*)pDSPlog;
		*(u32*)head->delimit =0x64636261;
		head->strem_type = ASCII_STREAM;
		head->trace_src = DSP_LOG;
		head->super_frame = super_fram;
		head->counter = dsp_count++;
		u8* ptroff = pDSPlog + sizeof(trace_head_t);
#if 0
		if(len > 1480)
		{
			len = 1480;
		}
#endif
		if(total_len + sizeof(trace_head_t) > len)
		{
			//need to move pointer to the right place.
			u32 real_len = sizeof(trace_head_t);
			u8* ptr = (u8*)read_pos;
			u32 iter = 0;
			//xil_printf("s %d %d %x\n",real_len,len,ptr);
			while((iter = real_len+ GET_REAL_LEN(*ptr)) <= len)
			{
				if(GET_REAL_LEN(*ptr)!=64)
				{
#ifndef WIN32
					xil_printf("dsp log wrong",ptr);
#endif
				}
				real_len = iter;
                //attention: maybe that w_pos beyond the buffer limit.
				ptr = (u32)((u8*)read_pos + iter- sizeof(trace_head_t)) >=  GET_TRACE_TAIL_POS ?
						(u8*)read_pos + iter- sizeof(trace_head_t) -GET_TRACE_TAIL_POS + DSP_TRACE_MEM_START_ADDR: (u8*)read_pos + iter- sizeof(trace_head_t) ;

			}
			if((u32)ptr > read_pos)
			{
				memcpy(ptroff,(const void*)read_pos,real_len-sizeof(trace_head_t));
			}
			else
			{
				u32 len1 = GET_TRACE_TAIL_POS - read_pos;
				memcpy(ptroff,(const void*)read_pos,len1);
				memcpy(ptroff+=len1,(void*)DSP_TRACE_MEM_START_ADDR,real_len-len1-sizeof(trace_head_t));
			}
			SET_TRACE_R_POS((u32)ptr - DSP_TRACE_MEM_START_ADDR);
			assert((real_len - sizeof(trace_head_t))%64==0);
			assert(real_len<=len);
#if 0
        	if(scan_trace(buff,real_len)<0)
        	{
        		assert(0);
        	}
#endif
			return real_len;

		}
		if(read_pos<write_pos)
		{
			//move data from R_POS  to W_POS
			memcpy(ptroff,(const void*)read_pos,total_len);
			readLen = write_pos - read_pos;
			SET_TRACE_R_POS(write_pos-DSP_TRACE_MEM_START_ADDR);
		}
		//move from the R pos to the tail and then copy from the beginning to w_pos
		else
		{
			u32 len1 = GET_TRACE_TAIL_POS-read_pos;
            memcpy(ptroff,(const void*)read_pos,len1);
            memcpy(ptroff+len1,(const void*)DSP_TRACE_MEM_START_ADDR,write_pos-DSP_TRACE_MEM_START_ADDR);
            readLen = len1 + write_pos - DSP_TRACE_MEM_START_ADDR;
			SET_TRACE_R_POS(write_pos - DSP_TRACE_MEM_START_ADDR);
		}
		assert((readLen)%64==0);
		assert(readLen+(sizeof(trace_head_t))<=len);
#if 0
    	if(scan_trace(buff,readLen+sizeof(trace_head_t))<0)
    	{
    		assert(0);
    	}
#endif
		return readLen+sizeof(trace_head_t);
	}

	static u32 __INLINE__ get_ps_w_pos(void)
	{
		return (u32)((trace_mem_ctl_t*)ps_log_buffer)->buff + ((trace_mem_ctl_t*)ps_log_buffer)->w_pos;
	}

	static u32 __INLINE__ get_ps_r_pos(void)
	{
		return (u32)((trace_mem_ctl_t*)ps_log_buffer)->buff + ((trace_mem_ctl_t*)ps_log_buffer)->r_pos;
	}

	static void __INLINE__ set_ps_w_pos(u32 pos)
	{
		((trace_mem_ctl_t*)ps_log_buffer)->w_pos = pos;
	}

	static void __INLINE__ set_ps_r_pos(u32 pos)
	{
		((trace_mem_ctl_t*)ps_log_buffer)->r_pos = pos;
	}

	static void __INLINE__ set_ps_log_buff_addr(u32* addr)
	{
		ps_log_buffer = (char*)addr;
	}

	static __INLINE__ void add_trace_head(void* head,u8 trace_source ,u8 trace_type)
	{
		memcpy(((trace_head_t*)head)->delimit,Delimit,sizeof(Delimit));
		((trace_head_t*)head)->strem_type = trace_type;
		((trace_head_t*)head)->trace_src = trace_source;
		((trace_head_t*)head)->super_frame = get_l1c_superframe();
		//((trace_head_t*)head)->counter = block_record++;   //only for verify the print log rates
	}

	static __INLINE__ u8 trace_souce_buff_select(void)
	{
		u8 sf = 0;
#ifndef WIN32
		sf = l1drv_reg_read(LTEUE_SYS_SUBFRAME_REG);
#endif
		return (sf&0x01);
	}

	static __INLINE__ void hex2Text(u32 digital ,u8* text)
	{
		text[7] = digital & 0x0f;
		text[6] = (digital >> 4) & 0x0f;
		text[5] = (digital >> 8) & 0x0f;
		text[4] = (digital >> 12) & 0x0f;
		text[3] = (digital >> 16) & 0x0f;
		text[2] = (digital >> 20) & 0x0f;
		text[1] = (digital >> 24) & 0x0f;
		text[0] = (digital >> 28) & 0x0f;
		for (u8 i = 0; i < 8; i++)
		{
			if (text[i] < 10)
			{
				text[i] = text[i] + '0';
			}
			else if (text[i] >= 10)
			{
				text[i] = (text[i] -10) + 'A';
			}
		}
	}

#define MAX_ACCOUNTS (1560 )//(1024*3)
#define TIMER_WAITING_TICK_IN_MS (1000)
	static u16 counter = 0;
	extern u16 ps_output_wait;
	extern u16 dsp_output_wait;
	extern OSAL_EVENT_FLAGS_GRP  log_output_event;
	static __INLINE__ void cal_log_count(void)
	{
		//get dsp log account
		u32 r_pos = GET_TRACE_R_POS;
		u32 w_pos = GET_TRACE_W_POS;
		u32 bin_r_pos =GET_BIN_TRACE_R_POS;
		u32 bin_w_pos = GET_BIN_TRACE_W_POS;
		u32 log_acc = 0;
		u32 bin_log_acc =0;
		if (w_pos < r_pos)
		{
			log_acc = GET_TRACE_TAIL_POS - r_pos + w_pos - DSP_TRACE_MEM_START_ADDR;
		}
		else
		{
			log_acc = w_pos - r_pos;
		}
		if (bin_w_pos < bin_r_pos)
		{
			bin_log_acc = BIN_TRACE_MEM_TAIL - bin_r_pos + bin_w_pos - BIN_TRACE_MEM_START_ADDR;
		}
		else
		{
			bin_log_acc = bin_w_pos - bin_r_pos;
		}
		if ((log_acc >= MAX_ACCOUNTS) || (bin_log_acc>MAX_ACCOUNTS)
			|| (((log_acc>0) || (bin_log_acc>0)) && (counter++ >= TIMER_WAITING_TICK_IN_MS)))
		{
			counter = 0;  //restart counter ticks.
			osalEventFlagsSet(&log_output_event,0x1,TX_OR);
		}
		if(ps_output_wait>0)
			ps_output_wait++;
		if(dsp_output_wait>0)
			dsp_output_wait++;
	}

#ifdef ZYNQ7S
	void dsp_logmem_init(void);
#endif
	extern TX_MUTEX          bin_logmem_mutex;
#define NO_SPACE (-1)
	static __INLINE__ s32 update_w_pos(u32 len,u32 r_pos)
	{
		osalMutexPend(&bin_logmem_mutex);
		u32 w_pos = (((trace_mem_ctl_t*)((void*)(BIN_MEM_CTRL_START)))->w_pos);//GET_BIN_TRACE_W_POS;
		u32 pos = 0;
		u32 exp_pos = w_pos + len;
		s32 result = (u32)w_pos;
		if(w_pos<r_pos)
		{
			if(exp_pos<r_pos)
			{
				SET_BIN_TRACE_W_POS(exp_pos&0x7fff);
			}
			else
			{
				result = NO_SPACE;
			}
		}
		else        //w_pos >= r_pos
		{
			if(exp_pos<0x8000)
			{
				SET_BIN_TRACE_W_POS(exp_pos&0x7fff);
			}
			else if(((pos=((exp_pos)&(0x7fff))) < r_pos))
			{
				SET_BIN_TRACE_W_POS(pos&0x7fff);
			}
			else
			{
				result = NO_SPACE;
			}
		}

		osalMutexPose(&bin_logmem_mutex);
		return result;
	}
	static __INLINE__ u32 binary_trace_write(u8 headlen,u8* msghead,u32 body_len,u8* bin_stream)
	{
		u16 rel_len = 0;
		u32 r_pos = GET_BIN_TRACE_R_POS;
		u8 align = 0;
		u16 len = headlen + body_len +2;  //  2: add 2 bytes size to hold length field
		align = (len) & 0x03;
		rel_len = (align)!=0? len+4-align: len;
		s32 result =0;
		u32 w_pos = 0;
	    if((result = update_w_pos(rel_len,r_pos-BIN_TRACE_MEM_START_ADDR)) ==NO_SPACE)
	    {
	    	//no enouth space to hold data;
			return 0;
	    }
	    else
	    {
	    	w_pos = (u32)(result) + BIN_TRACE_MEM_START_ADDR;
	    }
		if(w_pos < r_pos)
		{
			if((w_pos+rel_len)<r_pos)
			{
				*(u16*)(w_pos) = len;
				memcpy((void*)(w_pos+2),msghead,headlen);
                memcpy((void*)(w_pos+2+headlen),bin_stream,body_len);
                assert((w_pos+rel_len-(u32)BIN_TRACE_MEM_START_ADDR)<32*1024);
			}
			else
			{
#ifndef WIN32
//				xil_printf("binary msg lost\n");
#endif
				return 0;
			}
		}
		else
		{
			if(w_pos+rel_len > BIN_TRACE_MEM_TAIL)
			{
				u16 remain = w_pos + rel_len - BIN_TRACE_MEM_TAIL;
				if(remain<=(r_pos-BIN_TRACE_MEM_TAIL))
				{
					*(u16*)(w_pos)= len;
					w_pos +=2;
				    if(w_pos+headlen<=BIN_TRACE_MEM_TAIL)
				    {
				    	memcpy((void*)w_pos,msghead,headlen);
				    	memcpy((void*)(w_pos+headlen),bin_stream,BIN_TRACE_MEM_TAIL-w_pos-headlen);
				    	memcpy((void*)BIN_TRACE_MEM_START_ADDR,bin_stream+BIN_TRACE_MEM_TAIL-w_pos-headlen,body_len + w_pos +headlen -BIN_TRACE_MEM_TAIL);
				    }
				    else
				    {
				    	memcpy((void*)w_pos,msghead,BIN_TRACE_MEM_TAIL-w_pos);
				    	memcpy((void*)BIN_TRACE_MEM_START_ADDR,msghead+BIN_TRACE_MEM_TAIL-w_pos,headlen + w_pos -BIN_TRACE_MEM_TAIL);
				    	memcpy((void*)(BIN_TRACE_MEM_START_ADDR+headlen + w_pos -BIN_TRACE_MEM_TAIL),bin_stream,body_len);
				    }
				    assert(remain<32*1024);
				}
				else
				{

					return 0;
				}
			}
			else //could be copied directly
			{
				*(u16*)(w_pos)= len;
		    	memcpy((u8*)w_pos+2,msghead,headlen);
		    	memcpy((u8*)(w_pos+2+headlen),bin_stream,body_len);
		    	w_pos+=rel_len;
			}
		}
		return rel_len;
	}

	static __INLINE__ u32 move_binary_log(u8* buff,u32 len)
	{
		//start to config head

		u32 read_pos = (u32)GET_BIN_TRACE_R_POS;
		u32 write_pos = (u32)GET_BIN_TRACE_W_POS;
		assert((read_pos-BIN_TRACE_MEM_START_ADDR)<32*1024);
		assert((write_pos-BIN_TRACE_MEM_START_ADDR)<32*1024);
		//calculate the total log this time.
		u32 total_len = read_pos<write_pos? write_pos -read_pos:BIN_TRACE_MEM_TAIL-read_pos+write_pos-BIN_TRACE_MEM_START_ADDR;
		if(read_pos == write_pos)
		{
			return 0;
		}
		u16 super_fram = get_l1c_superframe();
		u32 readLen = 0;
	    u8* pslog  = buff;
		trace_head_t *head = (trace_head_t*)pslog;
		*(u32*)head->delimit =0x64636261;
		head->strem_type = BINARY_STREAM;
		head->trace_src = ARM_LOG;
		head->super_frame = super_fram;
		head->counter = bin_count++;
		u8* ptroff = pslog + sizeof(trace_head_t);
		if(total_len + sizeof(trace_head_t) > len)
		{
			//need to move pointer to the right place.
			u32 real_len = sizeof(trace_head_t);
			u8* ptr = (u8*)read_pos;
			u32 iter = 0;
			//xil_printf("s %d %d %x\n",real_len,len,ptr);
			while((iter = real_len+ GET_REAL_LEN(*(u16*)ptr)) <= len)
			{
				real_len = iter;
                //attention: maybe that w_pos beyond the buffer limit.
				ptr = (u32)((u8*)read_pos + iter- sizeof(trace_head_t)) >=  BIN_TRACE_MEM_TAIL ?
						(u8*)read_pos + iter- sizeof(trace_head_t) -BIN_TRACE_MEM_TAIL + BIN_TRACE_MEM_START_ADDR: (u8*)read_pos + iter- sizeof(trace_head_t) ;

			}
			if((u32)ptr >= read_pos)
			{
				memcpy(ptroff,(const void*)read_pos,real_len-sizeof(trace_head_t));
			}
			else
			{
				u32 len1 = BIN_TRACE_MEM_TAIL - read_pos;
				memcpy(ptroff,(const void*)read_pos,len1);
				memcpy(ptroff+=len1,(void*)BIN_TRACE_MEM_START_ADDR,real_len-len1-sizeof(trace_head_t));
			}
			SET_BIN_TRACE_R_POS((u32)ptr - BIN_TRACE_MEM_START_ADDR);
			assert(real_len<=len);
#if 0
        	if(scan_trace(buff,real_len)<0)
        	{
        		assert(0);
        	}
#endif
        	if(real_len == 0x0b)
        	{
#ifndef WIN32
//        		xil_printf("huge log\n");
#endif
        		return (0);
        	}
			return real_len;

		}
		if(read_pos<write_pos)
		{
			//move data from R_POS  to W_POS
			memcpy(ptroff,(const void*)read_pos,total_len);
			readLen = write_pos - read_pos;
			SET_BIN_TRACE_R_POS(write_pos-BIN_TRACE_MEM_START_ADDR);
		}
		//move from the R pos to the tail and then copy from the beginning to w_pos
		else
		{
			u32 len1 = BIN_TRACE_MEM_TAIL-read_pos;
            memcpy(ptroff,(const void*)read_pos,len1);
            memcpy(ptroff+len1,(const void*)BIN_TRACE_MEM_START_ADDR,write_pos-BIN_TRACE_MEM_START_ADDR);
            readLen = len1 + write_pos - BIN_TRACE_MEM_START_ADDR;
            assert((write_pos-BIN_TRACE_MEM_START_ADDR)<32*1024);
            SET_BIN_TRACE_R_POS(write_pos-BIN_TRACE_MEM_START_ADDR);
		}
		assert(readLen+(sizeof(trace_head_t))<=len);
#if 0
    	if(scan_trace(buff,readLen+sizeof(trace_head_t))<0)
    	{
    		assert(0);
    	}
#endif
		return readLen+sizeof(trace_head_t);
	}

	static u8 bal = 0;
	static __INLINE__ u32 move_mem_log(u8* buff,u32 len)
	{
		if(bal++%2==0)   //DSP log sending
		{
			return move_dsp_log(buff,len);
		}
		else              //binary log sending
		{
			return move_binary_log(buff,len);
		}
	}
/*trace structure*/
/************************************************************************/
/*  trace_head || len || SYSTEM_TICK || couter text || fram, subfram info ||TRACE SOURCE,LEVEL ||trace*/

#define BLOCK_HEAD_LEN sizeof(trace_head_t)
#define SYSTEM_TICK_SIZE (4)  //"sizeof(u32)"
#define COUNTER_FIELD_SIZE (9)  //8 HEX VALUE ,1 for 'x'
#define MOUDLE_NAME_LOG_LVL_LEN (5+5+2)   //module name:log level
#define FRAM_SUBFRAM_LEN (7) //"[%02d-%02d]"
#define TRACE_LEN_SIZE (2)   //the size including len field.
#define END_CHAR_LEN (2)   //add '\r\n'
#define PS_LOG_OFFSET (BLOCK_HEAD_LEN + FRAM_SUBFRAM_LEN + SYSTEM_TICK_SIZE+ MOUDLE_NAME_LOG_LVL_LEN + TRACE_LEN_SIZE + COUNTER_FIELD_SIZE)
#define TRACE_MODULE_NAME_OFFSET (BLOCK_HEAD_LEN+SYSTEM_TICK_SIZE+FRAM_SUBFRAM_LEN+TRACE_LEN_SIZE+COUNTER_FIELD_SIZE)
#define BLOCK_COUNT_FIELD_OFFSET (BLOCK_HEAD_LEN + TRACE_LEN_SIZE+SYSTEM_TICK_SIZE)
#define SYSTEMTICK_FIELD_OFFSET  (BLOCK_HEAD_LEN + TRACE_LEN_SIZE)
#define FRAME_FIELD_OFFSET (BLOCK_HEAD_LEN + TRACE_LEN_SIZE + SYSTEM_TICK_SIZE + COUNTER_FIELD_SIZE)
#define LEN_WITHOUT_HEADER (FRAM_SUBFRAM_LEN + SYSTEM_TICK_SIZE+ MOUDLE_NAME_LOG_LVL_LEN + TRACE_LEN_SIZE + COUNTER_FIELD_SIZE)

#if 1

#define DSP_TRACE_ELEMENT_SIZE      (80)

#if defined(ZYNQ7S)
#define DSP_TRACE_ADDR_BASE     (0xFFFE0000)
//需要修改根据实际大小
#define DSP_TRACE_ADDR_END      0xFFFE8000//(0xFFFE8000)
#else
#define DSP_TRACE_ADDR_BASE     (0xFFFE0000)
#define DSP_TRACE_ADDR_END      (0xFFFE8000)

#endif

#define DSP_TRACE_RQ_HEADER_SIZE            (8)
#define DSP_TRACE_ADDR_START                (DSP_TRACE_ADDR_BASE + DSP_TRACE_RQ_HEADER_SIZE)

#define TARCE_DISCARD_INFO_SIZE             (8)
#define DSP_TRACE_DATA_ADDR_END                 (DSP_TRACE_ADDR_END - TARCE_DISCARD_INFO_SIZE)

#define DSP_TRACE_DATA_MEM_SIZE                 (DSP_TRACE_DATA_ADDR_END - DSP_TRACE_ADDR_START)

#define SET_DSP_DISCARD_COUNT(v)    (*((volatile unsigned int*)(DSP_TRACE_DATA_ADDR_END)) = ((unsigned int)(v)))
#define GET_DSP_DISCARD_COUNT()    (*((volatile unsigned int*)(DSP_TRACE_DATA_ADDR_END)))
#define GET_DSP_DISCARD_COUNT_NOBUF()    (*((volatile unsigned int*)(DSP_TRACE_DATA_ADDR_END + 4)))

/* dsp log header */
typedef struct
{
    unsigned short superfn;
    unsigned short fn;
    unsigned char sfn;
    unsigned char mod;
    unsigned char level;
    unsigned char dataLen;
}traceHeader_t;


typedef struct
{
    frame_head_t stFrameHdr; //4bytes
    
    u8      level;
    u8      moduleId;
    u16     usMsgCount;
    
    u32     timestamp;
}ps_print_head_t;

typedef struct
{
    u32     timestamp;
    u32     msgCount;
}dsp_print_head_t;


typedef struct
{
    u32      magicNum;
    u16      length;
    u16      frameSeqNum;
}trace_frame_head_t;

typedef struct
{
    u16      tag;
    u16     length;
    u8      data[0];
}trace_tlv_t;


typedef enum
{
    TRACE_TYPE_PS_PRINT             = 1,
    TRACE_TYPE_PS_LAYER             = 2,
	TRACE_TYPE_DSP_PRINT            = 3,
	TRACE_TYPE_PS_HASH_PRINT        = 4,
	TRACE_TYPE_PS_HASH_PRINT_NEW        = 5,
}TRACE_TYPE_E;


#endif






#ifdef __cplusplus
}
#endif
#endif
