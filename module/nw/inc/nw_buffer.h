/**
 ****************************************************************************************
 *
 * @file nw_buffer.h
 *
 * @brief To define buffer structure between nw and txMac.
 * 
 * Copyright (C) RivieraWaves 2009-2016
 *
 ****************************************************************************************
 */

#ifndef _NW_BUFFER_H_
#define _NW_BUFFER_H_



/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include "data_type_def.h"



/*
 * CONSTANT DEFINITIONS
 ****************************************************************************************
 */
typedef enum
{
   NW_MSG_INVALID                         = 0x00,
   NW_CONFIG_AND_MAGEMENT,
   NW_RANDOM_ACCESS_REQUEST,
   NW_RANDOM_ACCESS_RESPONSE,
   NW_JOIN_IN_NW_REQUEST,
   NW_JOIN_IN_NW_CONFIRM,
   NW_BANDWIDTH_REQUEST,
   NW_BANDWIDTH_GRANT,
   NW_BANDWIDTH_CONFIRM,
   NW_BANDWIDTH_USED_UPDATE,
#ifdef DYNAMIC_SF_ALLOC
   NW_BANDWIDTH_FI,
#endif
   NW_ROUTE_REQUEST,
   NW_ROUTE_RESPONSE,
   NW_ROUTE_CONFIRM,
   NW_ROUTE_ERROR,
   NW_LINK_CONFIRM_REQUEST,
   NW_LINK_CONFIRM_RESPONSE,
   NW_LEAVE_IND,
   NW_HELLO,
   NW_ROUTE_UPDATE,
   NW_BAND_CHANGE,
   NW_TIMING_ADJUST_REQUEST,
   NW_TIMING_CALIBRATION,
   NW_HEART_BEAT_CHECK,
   NW_FATHER_LOST_UPDATE,
   NW_FATHER_LOST_UPDATE_ACK,
   NW_MTC_NET_CONGESTIION_IND,
   NW_MTC_ROUTE_NEGO_MSG,
   NW_URGENT_DATA,
   NW_MSG_MAX
}nw_sdu_type_t;

/* Small latency-sensitive payload carried in the spare capacity of an SF1
 * control PDU (packed after FI/ARQ feedback).  The first byte of the control
 * message is NW_URGENT_DATA; this structure follows it. */
#define NW_URGENT_DATA_MAX_LEN             (256)
#pragma pack(1)
typedef struct
{
    u8  srcNodeId;
    u8  dstNodeId;
    u8  sduType;        /* RLC_UM_MODE / RLC_AM_MODE for the receiver path */
    u8  cipherFlag;
    u8  cipherInfo;
    u8  priority;
    u16 srcSn;
    u16 dataLen;
    u8  data[0];
}nwUrgentDataMsg_t;
#pragma pack()

#pragma pack(1) 
//to define TX_MAC buffer struct
typedef struct tx_mac_buff {
	u32 msg_type;
	u16 len;
	u8  valid;
	u8* sdu;
}tx_mac_buff_t;
#pragma pack()

//to define TX_MAC queue struct
#define TX_MAC_QUE_SIZE (NW_MSG_MAX)
extern tx_mac_buff_t pmsg_ctl_buff[TX_MAC_QUE_SIZE-1];
#define GET_TX_QUE_ARRY(msg,ptr) (ptr = &pmsg_ctl_buff[(nw_sdu_type_t)msg - NW_CONFIG_AND_MAGEMENT])
#define SET_DATA_IN_MAC_QUE(ptr,sdu_addr,sdu_len) {ptr->msg_type =((u8*)sdu_addr)[0]; ptr->len= sdu_len; \
                                                    ptr->valid =1; ptr->sdu=sdu_addr;}

//used for TX_MAC to check the control of mac_buffer.
/// <summary>
///  to get the address of pmsg_ctl_buff
/// </summary>
/// <param name="">ptr: the buff address</param>
/// <returns>TX_SUCCES ==0 :able to visit tx_mac_buff</returns>ni 
///          OTHER failed
/// example:  tx_mac_buff_t * ptr;
///           get_mac_buff(&ptr);
u32 get_mac_buff(void**ptr);

/// <summary>
/// to release the control of TX_MAC_BUFFER
/// </summary>
/// <param name=""></param>
void reset_mac_buff(void);

#define ENTER_TX_MAC_BUFF(PTR)  get_mac_buff((void**)&PTR)
#define LEAVE_TX_MAC_BUFF       reset_mac_buff()

/*
 * STRUCTURE DEFINITIONS
 ****************************************************************************************
 */








/*
 * VARIABLE DECLARATION
 *****************************************************************************************
 */








/*
 * FUNCTIONS DECLARATION
 ****************************************************************************************
 */












#endif

