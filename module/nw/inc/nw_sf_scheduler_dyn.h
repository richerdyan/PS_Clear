#ifndef _NW_SF_SCHEDULER_DYN_H_
#define _NW_SF_SCHEDULER_DYN_H_

#include "node_infos_base.h"


#ifdef DYN_SF_SCHDL



#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ============================================
#define MAX_NODE_CNT        25 //max_node_cnt      // 25   1 centraN(ID1) + 24 subN (ID2~25)
#define CENTER_NODE_ID      1       
#define SUB_NODE_START      2       
#define SUB_NODE_END        25      
#define CENTER_MASK_ID      (CENTER_NODE_ID + SUB_NODE_END)
#define SF0_IN_0_HALF_OFF   (2)
#define SF0_IN_1_HALF_OFF   (6)
#define SF1_IN_0_HALF_OFF   (10)
#define SF1_IN_1_HALF_OFF   (18)


#define MEAS_N_ID             (38)  //marked meas sf
#define B_NODE_ID           (0x3f)
#define PRIORITY_CNT        3       //P0 is the highest, p2 is the lowest prio
#define FIXED_SET_SF        (1)
#define FIRST_SCHDL_POINT   (15)
#define SECND_SCHDL_POINT   (31)



#define HALF1_START_RF      4       
#define HALF1_END_RF        19      
#define HALF2_START_RF      20      
#define HALF2_END_RF        3       




#define PRI0_WEIGHT         5
#define PRI1_WEIGHT         3
#define PRI2_WEIGHT         1

typedef enum
{
    PHY_SF_TYPE_1 = 0, //OneGPWithAGC
    PHY_SF_TYPE_2 = 1, //OneGPWithOutAGC
    PHY_SF_TYPE_3 = 2, //TwoGPWithAGC
    PHY_SF_TYPE_4 = 3, //TwoGPWithOutAGC
    PHY_SF_TYPE_5 = 4, //SixGPWithAGC
    PHY_SF_TYPE_6 = 5, //SixGPWithOutAGC
    PHY_SF_TYPE_7 = 6, //ZeroGPWithAGC
    PHY_SF_TYPE_8 = 7, //ZeroGPWithOutAGC
    PHY_SF_TYPE_MAX = 9
}phy_sf_type_t;
	

typedef struct {    
    #if 0
	u8 nodeId;                     
    u8 sfInd;      //record earliest req time
	u8 rfInd;
	u16 supfInd;
	#endif
    u8 retxCnt[PRIORITY_CNT];   
    u16 reqSfNum[PRIORITY_CNT]; 
    
} sfReq_t;




typedef struct {
    u8 nodeId;             
    u8 targetN;
    //u8 prior;              
    u8 isFxSf;             
    u8 srNodeId[3];        //nodeId which can tx sr in this sf.
} sfSchdlTab_t;


extern u32 ctrlSfNum;


void nw_scheduler_init(void);
void nw_sf_scheduler(u8 half_flag); 
s8 nw_set_schdl_table(void* sduPtr, u8 radioF);
void nw_sf_req_s_rx_hdl(void * sduPtr);
void nw_sf_req_msg_hdl(TX_NW_SF_REQ_MSG_S* msgBody);
void nw_sf_tx_fin_msg_hdl(TX_NW_SF_TX_FINISH_MSG_S* msgBody);
u8 nw_set_fixed_sf_and_act(u8 half_flag, u16 supf);
void nw_set_sf_type(u8 half_flag);
u8 nw_pre_band_conf_sdu(void);
void nw_clr_bConfCnt(void);





#endif   //end DYN_SF_SCHDL

#endif