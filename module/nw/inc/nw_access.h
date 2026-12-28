
/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _NW_ACCESS_H_
#define _NW_ACCESS_H_
#include   <stdbool.h>
#include <assert.h>
#include "data_type_def.h"
#include "psinterface.h"
#include "os_porting.h"
#include "mac_common.h"
#include "nw_buffer.h"
#include "nw_nvm_struc.h"
#include "nw_access.h"
#pragma pack(1) 
#define UNASSIGNED_NODE_ID  (0)
#define GET_ELEMETARRY_FROM_NODEINFO(lev1,lev2,num) (nodeInfosBase.lev1.lev2[num])
#define GET_ELEMENT_FROM_NODEINFO(lev1,lev2) (lev1.lev2)

#ifdef _EIGHT_HOPPING_FREQ
#define MAX_JOIN_CNF_MSG_RETRIES (8)
#define MAX_BEACON_COEXIST_IND_RETRIES (8)
#else 
#define MAX_JOIN_CNF_MSG_RETRIES (4)
#define MAX_BEACON_COEXIST_IND_RETRIES (4)
#endif

typedef enum 
{
    NW_NORMAL = 0x00,
    NW_FAULT_HANDLE_1,       // module handle lvl 1
    NW_FAULT_HANDLE_2,       // in radio link reestablishment
    NW_FAULT_HANDLE_3,       //system soft reset
    NW_FAULT_HANDLE_4,       //hard reset
}fault_handler_st;
// state machine definition.
typedef enum ra_st
{
    //node st
    NW_INIT = 0x00,
    NW_IDLE,            // NW layer works
    NW_L1C_READY,       // L1C has sent SYS_POWER_ON to NW, that the phy worked now.
#ifdef ANTI_INTERFERE
    NW_INIT_INTF_DETECT,
#endif
    NW_INIT_NODE_DETECT,
    NW_START_NODE_DETECT,
    NW_W_BEACON,
    NW_W_ACCESS_TIMING,    // at this status, NW should not sending msg1 to TX_MAC,just after selecting a father due to not in a right subframe.
    NW_W_UPDATE_RECV_WIN,  // has already sent msg1 to TX_MAC,after select a father, and wait to update its neighbor's recv window,and then send MSG1 to air
    NW_W_JOIN_IN_NW_CNF,   //node wait for msg2.
    NW_W_UPDATE_RECV_WIN_MSG2,  //recving msg2 and wait timing sf7 to update recv win.
    NW_BE_RUNNING,        //non-master node join successfully
    NW_BE_RUNNING_NODE_RESEL,    //RESEL another node for father.
    NW_WAIT_ROOT_RESEL,   //root lost: waiting for root re-election (multi-hop mesh)

    //central node st
    NW_CENTRAL_NODE_ST = 0x20,
    NW_CENTRAL_SENDING_BEACON,  //master node join successfully

    NW_BE_RUNNING_W_NEW_FATHER,
    /*
    RA_IDLE,
    RA_PREMBLE_RECV,
    RA_RES_COMP,   //to calculate the msg3 resource for the access node.
    RA_RAR_SENT,*/
    //response
}ra_st;

typedef enum ps_stack_st{
	PS_READY = 1,       //MASTER  or SLAVE side ps INIT done:MAC,L1C,and NW ,atcmd task etc are all on. only used for power on stage.
	PS_ONLINE,  		//master side :has at least one slave side joined. slave side: join to network
	PS_OFFLINE, 		//master side :master has lost all joined salves or no slave joins. salve side: lost master or no join  
	PS_WRONG = 0xff,    //exception case.
}ps_stack_st;

//the type of resource.
typedef enum res_type
{
    MSG3_RES,      // central node allocat unused SF0 in one super_frame to the acess node.
    RELAY_MSG3_RES,// intermediat node find free slots to relay  MSG3.
}res_type;

//to define enum declaration of interfere detection.
typedef enum intf_dect_mode
{
	CENTRAL_INIT_INTF_DETECT,
	NODE_INIT_INTF_DETECT,
}intf_dect_mode;

typedef enum freq_switch_mode
{
	FREQ_FIRST,    // frequency first
	PERI_FIRST,   //periodicity first
}freq_switch_mode;

typedef enum intf_preproc_mode
{
	PEAK_VALUE,
	LATEST_VALUE,
	AVAGE_VALUE,
}intf_preproc_mode;

// access request struct  //currently no used.
typedef struct access_msg_request
{
    u8 msg_id;
    u8 temp_node_id[6];  /*used as UE Contention Resolution Identity in MSG3,
                          refer to 6.1.3.4 TS36.321-960 */
    u16 c_rnti;          /*may be produced by L1C*/
    u8 serv_type;        /*reserved: service type*/
}acc_msg_req_t;

#pragma warning(push)
#pragma warning(disable:4200)
/*
typedef struct acc_msg1
{
    u8  detect_nodeid : 5;       //<31
    u8  reserve : 3;
    u8  nexthopId;
    u8  amount;
    L1C_NW_PREAMBLE_RX_IND_MSG_S info[0];
}acc_msg1_t;

typedef struct acc_msg2
{
    u8  detect_nodeid;
    u8  num_of_premble;
    NW_L1C_RAR_IND_MSG_S prar[0];
}acc_msg2_t;
*/

// sub slots definition.
typedef enum {
    SUB_FRAME_0 =0,
    SUB_FRAME_1,
    SUB_FRAME_2,
    SUB_FRAME_3,
    SUB_FRAME_4,
    SUB_FRAME_5,
    SUB_FRAME_6, 
    SUB_FRAME_7,
    SUB_FRAME_8,
    SUB_FRAME_9,
}subframe_t;
#pragma warning(pop)

#ifdef WIN32
#define NW_TICKS_PER_SECOND (100)
#else
#define NW_TICKS_PER_SECOND (100)
#endif

//32: a superframe is composed of 32 frames,   10: one frame is 10ms.
#define TIME_TO_TICKS(MS)  (((MS)*NW_TICKS_PER_SECOND)/1000)      //MS:time in unit of millisecond
#ifndef ANTI_INTERFERE
#define JOIN_NW_DURA TIME_TO_TICKS(960) //(3200)
#ifdef COEXIST_OPTI_EN
#define NODE_SEARCH_TMR_DURA TIME_TO_TICKS(32*3*10 + 20)
#else
#define NODE_SEARCH_TMR_DURA TIME_TO_TICKS(32*3*10 + 20)
#endif
#else
#define JOIN_NW_DURA TIME_TO_TICKS(320) //   for D2D
#ifdef COEXIST_OPTI_EN
#define NODE_SEARCH_TMR_DURA TIME_TO_TICKS(160*4+160)      
#else
#define NODE_SEARCH_TMR_DURA TIME_TO_TICKS(32*3*10 + 20)  //for D2D
#endif
#endif
#define NODE_RECV_BEACON_TMR_DURA TIME_TO_TICKS(32*2*10)
#define NODE_ACC_TIMING_DURA  TIME_TO_TICKS(6*10)
#define BEA_RECVS_COUNTS_PER_CYCLE (5)   //to enlarge the node monitor ticks if recv accounts beyone this value

#define BEACON_LIFECYCLE_DURA TIME_TO_TICKS (32*10*10)

#define TMR_NAME_LEN (20)
#define TMR_MIN_TIME  TIME_TO_TICKS(50)

#define SUB_TICKS(a,b) (a>=b ? (a-b):~b+1+a)
#define IS_NODE_LOST(a,b) (SUB_TICKS(a,b)<=BEACON_LIFECYCLE_DURA ? 1:0)
typedef  void (*ptmrcb)(ul32 tid);
typedef struct nw_timer_def {
    OSAL_TIMER * tmr_addr;
    char name[TMR_NAME_LEN];
    ptmrcb callback;
    ul32 param;
    u32 tick;
    u32 res_tick;
}nw_tmr_t;


//beacon element basic info
typedef struct bea_elem {
    u8 beaconid;
    u8 update_count;
    bool status;
    u32 life_cycle_abort;
}bea_elem_t;

// beacon monitor list decl.
typedef struct bea_node {
    bea_elem_t elem;
    struct bea_node* next;
}bea_mon_list;

#ifdef COEXIST_OPTI_EN
typedef struct coexist_cont{
	s8 fram_offset;
	s32 offset_in_frame;
	BOOL beacon_trigger_start;    //used by slave:to monitor the process (after join the network),that slave trigger sync process used by beacon msg. 
	BOOL master_sync_root_start;  //used by master ,to monitor
	BOOL master_synced_slave_start;	 //used by both slave and master
	BOOL master_slave_synced;      //marked to change mib info, mainly used by master.
	s8   beacon_sent_count;   //:-1 ,not used  : >0 couter used.  master sending beacons on consecutive hopping freqs in one loop,and then start to sync to root.
	u8   seq;
}coexist_cont_t;
#endif
#define MAX_JOIN_NW_RETRY_COUNTS (5)

#pragma warning(push)
#pragma warning(disable:4200)
typedef struct ctrl_msg{
    u8 msg_type;
    u8 msgbody[0];
}ctrl_msg_t;
#pragma warning(pop)

#pragma pack()

#define CTRL_MSG_SIZE(TYPE) (sizeof(ctrl_msg_t)+sizeof(TYPE))
#define CTRL_MSG_WITH_MAC_HEAD_SIZE(TYPE) (sizeof(nwSduIndMsg_t)+ CTRL_MSG_SIZE(TYPE))

#define SET_SDU_MAC_HEAD_INFO(machdr,len,type,srcid,dstid) \
do {  \
    machdr.dataLen = len;\
    machdr.destID = dstid;\
    machdr.sduType = type;\
    machdr.srcID = srcid;\
}while(0);

extern bool w_sf7_timing;
#define NW_OK (0)
#define NW_ERR (-1)
#define BITMAP_START_POS (NW_CONFIG_AND_MAGEMENT)
#define NW_MALLOC  malloc
#define NW_ASSERT  assert
#ifdef __cplusplus
    extern "C" {
#endif
#ifdef WIN32
    // to set the timer and value.
#define NW_SET_RUN_TIMER(TIMER,DURA) \
do \
{\
    u32 status;  \
    status = osalTimerDeactivatee(&TIMER); \
    NW_ASSERT(TX_SUCCESS == status); \
    status = osalTimerChange(&TIMER, DURA, 0);\
    NW_ASSERT(TX_SUCCESS == status);\
    status = osalTimerStart(&TIMER);\
    NW_ASSERT(status == TX_SUCCESS);\
}while(0);

//get expected timer structure which is registered in table reg_tmr
#define GET_TMR_STR(a,b) \
do \
{\
    u8 i = 0;\
    for(i=0;i<sizeof(reg_tmr)/sizeof(nw_tmr_t);i++) \
        if (&a == reg_tmr[i].tmr_addr) \
        { \
            b = &reg_tmr[i]; break;} \
} while(0)
#else
    // to set the timer and value.
#define NW_SET_RUN_TIMER(TIMER,DURA) \
do \
{\
    u32 status;  \
    status = osalTimerDeactivatee(&TIMER); \
    if(TX_SUCCESS != status) \
    {                           \
    	plLog(ERR, "TIMER set ERROR"); \
	} \
    status = osalTimerChange(&TIMER, DURA, 0);\
    if(TX_SUCCESS != status) \
    {                           \
    	plLog(ERR, "TIMER value change ERROR"); \
	} \
    status = osalTimerStart(&TIMER);\
    if(TX_SUCCESS != status) \
    {                           \
    	plLog(ERR, "TIMER start ERROR"); \
	} \
}while(0);

//get expected timer structure which is registered in table reg_tmr
#define GET_TMR_STR(a,b) \
do \
{\
    u8 i = 0;\
    for(i=0;i<sizeof(reg_tmr)/sizeof(nw_tmr_t);i++) \
        if (&a == reg_tmr[i].tmr_addr) \
        { \
            b = &reg_tmr[i]; break;} \
} while(0)
#endif
// in this macro definition, if b set 0, it will use the default value registered in reg_tmr table.
// otherwise use current value.
#define NW_RUN_TIMER(a,b)  \
do { \
    if(b==0) \
    {  \
        nw_tmr_t* ptr = TX_NULL; \
        GET_TMR_STR(a,ptr);\
        if(ptr == TX_NULL) \
		{  \
        	plLog(ERR, "TIMER %s not exist",a); \
    		break; \
		}\
        NW_SET_RUN_TIMER(a,ptr->tick); \
    }\
    else \
    {\
        NW_SET_RUN_TIMER(a,b);\
    }\
}while(0)

//to create a nodeid for resolution process
void create_resolution_id(void);

/// <summary>
/// to dispose the join network request message
/// </summary>
/// <param name="msgbody">payload</param>
/// nwSduIndMsg_t
void nw_join_nw_request_recv_hdl(nwSduIndMsg_t* msgbody);

/// <summary>
///   join network confirm message dispose 
/// </summary>
/// <param name="msg">message payloads from peer nodes</param>
void nw_join_nw_conf_recv_hdl(nwSduIndMsg_t* msgbody);

/// <summary>
///  currently not supported for new access process
/// </summary>
/// <param name="msgbody"></param>
//void nw_preamble_rx_hdl(L1C_NW_PREAMBLE_RX_IND_MSG_S* msgBody);

/// <summary>
/// collect nodeid LIST.
/// </summary>
/// <param name="map"></param>
/// <param name="idlist"></param>
/// <returns></returns>
u8   collect_nodeid_from_map(u32 map, u8* idlist);

/// <summary>
/// put controle message into the queue,and TX_MAC would sent it to the expected slots.
/// </summary>
/// <param name=""></param>
/// <param name="msg"></param>
/// <param name="size"></param>
/// TODO: need to make clear the structure and interface with TX_MAC.
void put_ctlmsg_inbuff(nw_sdu_type_t msgid, void * msg,u16 size);
void nw_beacon_monitor_hdl(void*,u32);
void nw_timer_dispos_entry(ul32 timerid);
void nw_w_join_nw_cnf_tmr(void);
void nw_beacon_recv_expired(void);
void nw_nodeinfo_recv_hdl(L1C_NW_NODE_INFO_MSG_S*);
//void l1c_nw_ta_report_ind_hdl(L1C_NW_TA_REPORT_IND_MSG_S * msgBody);
void nw_node_search_expire(void);
/* S6/S7 slow path: periodic root yield-probe wide listen timer. */
void nw_root_probe_expire(void);

/// <summary>
/// the nodes to find network around.
/// </summary>
/// <param name="reset_cause">the reason to find network</param>
/// <returns></returns>
u8   start_find_net(reset_cause reason);

/// <summary>
/// multi-hop: resolve dual-root (two nodes both self-elected); the smaller nodeId
/// keeps root, the larger downgrades to leaf and re-joins.
/// </summary>
void nw_dual_root_resolve(void);
void nw_mesh_refresh_local_layer(void);

// only for GTEST test frame to run case.
void running_case(void);

/// <summary>
/// nw init work prior to nw task running .
/// </summary>
/// <param name=""></param>
void nw_init(void);

/// <summary>
/// only for gtest work to construct message
/// </summary>
/// <param name=""></param>
void access_message_contruct(void);

/// <summary>
/// to get the node id of current node.
/// </summary>
/// <param name=""></param>
/// <returns></returns>
u8   get_current_id(void);

/// <summary>
///  a status return for nw current status.
/// </summary>
/// <param name=""></param>
/// <returns></returns>
static inline u32  get_nw_ra_state(void)
{
    extern ra_st  nw_st;
    return nw_st;
}

/// <summary>
///  test purpose to directly change the status from outside. not used actually.
/// </summary>
/// <param name="status"></param>
static inline void set_nw_ra_state(ra_st status)
{
    extern ra_st  nw_st;
    nw_st = status;
}

/// <summary>
/// use to get the address of static variable nw_st 
/// </summary>
/// <returns>address of nw_st</returns>
u32 get_nw_ra_addr(void);

/// <summary>
/// in current design ,this msg3 is the first messge,that nodes send to network
/// for joining the network. actually its payload is message:JOIN_NW_REQUEST.
/// </summary>
/// <param name="father_id">the node to which this message sent</param>
/// <returns> SUCESS : NW_OK  
///           FAILE : NW_ERR</returns>
s8 create_send_msg3(u8 father_id);

/// <summary>
/// node create network if no sinal of mesh network arround.cofigure beacon 
/// information to tx_mac and send message to notify L1C as well.
/// </summary>
/// <param name=""></param>
/// <returns> SUCESS : NW_OK  
///           FAILE : NW_ERR</returns>
u8   create_network(void);

/// <summary>
///  to do stuff in an expected subframe.
/// </summary>
/// <param name="c_sf">currently subframe</param>
void done_for_currsf(u8 sf, u8 rf, u16 supf);

/// <summary>
/// check wether need to wait for some expected sub frame in the future.
/// </summary>
/// <param name=""></param>
/// <returns>ture: need to check the subframe to do sth.</returns>
///          false: no need to check the subframe.
BOOL need_wait_for_sf(void);

/// <summary>
///  test the timers in NW ACCESS procdure.
/// </summary>
/// <param name=""></param>
void test_timers_oper(u32);

/// <summary>
///  to deactive all the timers in NW, only for the test script running purpose.
/// </summary>
/// <param name=""></param>
void deactive_all_nw_timers(void);

/// <summary>
/// init for NW to start network search .
/// </summary>
/// <param name= msgBody> one typed L1C_NW_SYS_POWER_ON_MSG_S </param>
void nw_sys_power_on(L1C_NW_SYS_POWER_ON_MSG_S* msgBody);

/// <summary>
///  notify L1C the result of join network
/// </summary>
void join_in_nw_succ(void);

/// <summary>
///  to find the bea info upon the input NODE id
/// </summary>
/// <param name=""> node id</param>

bea_elem_t* find_bea_info(u8);


/// <summary>
///  to start network search ,and notify the L1C the lost ID list 
///  and the reason to search network
/// </summary>
/// <param name="id_list">node bit sets</param>
/// <param name="rea"> 0: NORMAL_RESET
///                    1: ALL_NODES_LOST</param>
void nw_research_beacon(u32 id_list, reset_cause rea);

/// <summary>
/// to check whether there are neighbors not updating beacon infos till
/// passing a beacon life cycle,and return NODE idlist.
/// </summary>
/// <param name="">ouput value: to mark whether losting neighbors</param>
///                  false: no neighbors lost
///                  true: neighbors lost
/// <returns></returns>
u32 nw_check_beacon_lst(bool *);

/// <summary>
/// handlers when beacon monitor expires
/// </summary>
/// <param name=""></param>
/// <returns></returns>
u32 bea_mon_tmr_handle(void);

nvm_node_basic_conf_t *nw_getNvmNodeBasicConf(void);
void nw_nvm_load();
void nw_saveNodeConfigInfo();

void FLASH_MIRROR_DATA_UPDATE(u8* dest,u8* src,u32 len);

/// <summary>
/// API for upper layer to check current PS status
/// </summary>
/// <param name="">NULL</param>
/// <returns>u32  current PS status</returns>	 
u32 get_ps_status(void);

void add_to_beacon_monitor_list(u8 id);
#ifdef ANTI_INTERFERE
	void beacon_lost(u32 curr_time);
    void create_network_after_intfdect(void);
	s8 pack_join_cnf_msg(void);
#endif	
#ifdef COEXIST_OPTI_EN
s8 sync_with_root_clk(void);
s8 get_sync_info_from_meas(void *);
static inline s8 s8_to_s6(s8 in)
{
	s8 temp = in;
	if(in<0)
	{
	    temp = temp & 0x1f;
		temp |= 0x20;
	}
	return temp;
}

static inline s32 s32_to_s20(s32 in)
{
	s32 temp = in;
	if(in<0)
	{
		temp = temp & 0x7ffff;
		temp |= 0x80000;
	}
	return temp;
}

static inline s8 s6_to_s8(u8 in)
{
	s8 temp = in;
	if(temp & 0x20)  //negative
	{
		temp |= 0xC0;
	}
	return temp;
}

static inline s32 s20_to_s32(u32 in)
{
	s32 temp = in;
	if(temp & 0x80000) //negative
	{
		temp |= 0xFFF00000;
	}
	return temp;
}
#endif
    void release_bea_list(void);
#ifdef __cplusplus
}
#endif
#endif
