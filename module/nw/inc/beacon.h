/**
 ****************************************************************************************
 *
 * @file beacon.h
 *
 * @brief The parameters defination and relative handler for beacon frame.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */

#ifndef _BEACON_H_
#define _BEACON_H_

/*
 * INCLUDE FILES
 ****************************************************************************************
 */

#include "data_type_def.h"
#include "node_infos_base.h"





#define  GEN_MASK(start_pos,len)                  (((1L << (len)) - 1) << (start_pos))     ///< generate field mask, s: start bit position; l: bit number of field mask
#define  GEN_MASK_BASE(len)                       ((1L << len) - 1)    ///< l: len of field mask. field mask positon is from 0th bit.

#define  START_POS_OF_SUPERF_IN_HBT               (9)               ///< position and field size of super frame in heartBeatTim
#define  MASK_LEN_OF_SUPERF_IN_HBT                (7)

#define  START_POS_OF_RADIOF_IN_HBT               (4)               ///< position and field size of radio frame in heartBeatTim
#define  MASK_LEN_OF_RADIOF_IN_HBT                (5)

#define  START_POS_OF_SUBF_IN_HBT                 (0)              ///< position and field size subframe in heartBeatTim
#define  MASK_LEN_OF_SUBF_IN_HBT                  (4)


#define  SUPERF_MASK_IN_HBT                       GEN_MASK_BASE( MASK_LEN_OF_SUPERF_IN_HBT )   
#define  RADIOF_MASK_IN_HBT                       GEN_MASK_BASE( MASK_LEN_OF_RADIOF_IN_HBT )   
#define  SUBF_MASK_IN_HBT                         GEN_MASK_BASE( MASK_LEN_OF_SUBF_IN_HBT )   



#define  ACTIVE_STATE_TIMEOUT_IN_SUPF             (2)             ///< judge that neighbor node has leaved when timer timeout

#define  MAX_HOP_UPG_RELAY                        (9)

#define  MAX_SUPER_FRAME_SN         ((1L << MASK_LEN_OF_SUPERF_IN_HBT) - 1)


 /**
  ****************************************************************************************
  * @brief sn subtraction
  *
  * @param[in]   sn_a      1st operand value (in 7 bits super frame sn)
  * @param[in]   sn_b      2nd operand value (in 7 bits super frame sn)
  * @return      result    operation result (in 7 bits super frame sn)
  ****************************************************************************************
  */
#define SN_SUB(sn_a, sn_b)     ((unsigned char )(((sn_a) - (sn_b)) & MAX_SUPER_FRAME_SN))


/**
 ****************************************************************************************
 * @brief sn  difference
 *
 * @param[in]   sn_a      1st operand value
 * @param[in]   sn_b      2nd operand value
 * @return      result    return the super frame count difference from sn a to sn b
 *                           - result < 0  => sn_b is in the past
 *                           - result == 0 => sn_a is equal to sn_b
 *                           - result > 0  => sn_b is in the future
 ****************************************************************************************
 */
#define SN_DIFF(sn_a, sn_b)     ( (SN_SUB((sn_b), (sn_a)) > ((MAX_SUPER_FRAME_SN + 1) >> 1)) ?                      \
                                ((char)((0-SN_SUB((sn_a), (sn_b))))) : ((char)((SN_SUB((sn_b), (sn_a))))) )



/**
 ****************************************************************************************
 * @brief Check if sn_a is equal to sn_b
 *
 * @param[in]   sn_a      super frame sn a value
 * @param[in]   sn_b      super frame sn b value
 * @return      result    True: sn_a lower than or equal to sn_b | False: else
 ****************************************************************************************
 */
#define SN_EQ(sn_a, sn_b)      (sn_b == sn_a)



/**
 ****************************************************************************************
 * @brief Check if sn_a is lower than or equal to sn_b
 *
 * @param[in]   sn_a      super frame sn a value
 * @param[in]   sn_b      super frame sn b value
 * @return      result    True: sn_a lower than or equal to sn_b | False: else
 ****************************************************************************************
 */
#define SN_LOWER_EQ(sn_a, sn_b)      (SN_SUB(sn_b, sn_a) < (MAX_SUPER_FRAME_SN >> 1))

/**
  ****************************************************************************************
  * @brief Check if time a is great than time b in same super frame
  *
  * @param[in]   rf_a      radio frame part of time a
  * @param[in]   sub_a     subframe part of time a
  * @param[in]   rf_b      radio frame part of time b
  * @param[in]   sub_b     subframe part of time b
  * @return      result    True: a greater than b | False: else
  ****************************************************************************************
  */
#define SN_GREATER_THAN_RS(rf_a, sf_a, rf_b, sf_b)     ( ( rf_a > rf_b) || ((rf_a == rf_b) && (sf_a > sf_b)) )

/**
 ****************************************************************************************
 * @brief Check if sn_a is greater than sn_b
 *
 * @param[in]   sn_a      time A value
 * @param[in]   sn_b      time B value
 * @return      result    True: sn_a is greater than sn_b | False: else
 ****************************************************************************************
 */
#define SN_GREATER_THAN(sn_a, sn_b)    !(SN_LOWER_EQ(sn_a, sn_b))  

/**
  ****************************************************************************************
  * @brief Check if time a is equal to time b
  *
  * @param[in]   sup_a     super frame part of time a
  * @param[in]   rf_a      radio frame part of time a
  * @param[in]   sub_a     subframe part of time a
  * @param[in]   sup_b     super frame part of time b
  * @param[in]   rf_b      radio frame part of time b
  * @param[in]   sub_b     subframe part of time b
  * @return      result    True: time a equal to time b | False: else
  ****************************************************************************************
  */
#define SN_EQ_SRS(sup_a, rf_a, sub_a, sup_b, rf_b, sub_b)        ( SN_EQ(sup_a,sup_b) && (rf_a == rf_b) && (sub_a == sub_b) ) 

/**
 ****************************************************************************************
 * @brief Check if time a is lower than or equal to time b
 *
 * @param[in]   sup_a     super frame part of time a
 * @param[in]   rf_a      radio frame part of time a
 * @param[in]   sub_a     subframe part of time a
 * @param[in]   sup_b     super frame part of time b
 * @param[in]   rf_b      radio frame part of time b
 * @param[in]   sub_b     subframe part of time b
 * @return      result    True: time a lower than or equal to time b | False: else
 ****************************************************************************************
 */
#define SN_LOWER_EQ_SRS(sup_a, rf_a, sub_a, sup_b, rf_b, sub_b)        ( SN_GREATER_THAN(sup_b, sup_a)  \
                                                                    || ( SN_EQ(sup_a, sup_b) && (rf_a < rf_b) )   \
                                                                    || ( SN_EQ(sup_a,sup_b) && (rf_a == rf_b) && (sub_a <= sub_b) )  \



/**
 ****************************************************************************************
 * @brief Check if time a is greater than time b
 *
 * @param[in]   sup_a     super frame part of time a
 * @param[in]   rf_a      radio frame part of time a
 * @param[in]   sub_a     subframe part of time a
 * @param[in]   sup_b     super frame part of time b
 * @param[in]   rf_b      radio frame part of time b
 * @param[in]   sub_b     subframe part of time b
 * @return      result    True: time A greater than time B | False: else
 ****************************************************************************************
 */
#define SN_GREATER_THAN_SRS(sup_a, rf_a, sub_a, sup_b, rf_b, sub_b)          ( SN_GREATER_THAN(sup_a, sup_b)  \
                                                                          || ( SN_EQ(sup_a, sup_b) && (rf_a > rf_b) )  \
                                                                          || ( SN_EQ(sup_a, sup_b) && (rf_a == rf_b) && (sub_a > sub_b)) )  \



/**
 ****************************************************************************************
 * @brief Get absolute value of a
 *
 * @param[in]   a        a value
 * @return    absolute value of a
 ****************************************************************************************
 */
#define ABS(a)       ((a < 0)? (0-a) : a)
    
    
    

/**
  ****************************************************************************************
  * @brief Check if super a is later than super b.
  *
  * @param[in]   sup_a     super frame a value
  * @param[in]   sup_b     super frame b value
  * @return      result    True: a is later than b | False: else
  ****************************************************************************************
  */
#define A_LATER_THAN_B(sup_a, sup_b)             ( (sup_a != sup_b) && ( SN_SUB(sup_a, sup_b) <= MAX_HOP_UPG_RELAY) )


/**
 ****************************************************************************************
 * @brief Check if time a is later than time b
 *
 * @param[in]   sup_a     super frame part of time a
 * @param[in]   rf_a      radio frame part of time a
 * @param[in]   sub_a     subframe part of time a
 * @param[in]   sup_b     super frame part of time b
 * @param[in]   rf_b      radio frame part of time b
 * @param[in]   sub_b     subframe part of time b
 * @return      result    True: time A is later than time B | False: else
 ****************************************************************************************
 */
#define A_LATER_THAN_B_SRS(sup_a, rf_a, sub_a, sup_b, rf_b, sub_b)          ( A_LATER_THAN_B(sup_a, sup_b) ||  ((sup_a == sup_b) && (rf_a > rf_b))  \
                                                                          ||  ((sup_a == sup_b) && (rf_a == rf_b) && (sub_a > sub_b)) ) \







 /*
 * STRUCTURE DEFINITIONS
 ****************************************************************************************
 */

typedef struct
{
    u8 oldRadioFrameSn;
    u8 newRadioFrameSn;     
    u16 oldSuperFrameSn;
    u16 newSuperFrameSn;
    u16 superFrameFlag;
}supFrameRecStru_t;

extern supFrameRecStru_t supFrameRecStru;

typedef struct
{
    u32 fixFreqUsedFlag : 1;
	u32 fixFreqChan : 8;
	u32 fixFreqStartSupfN : 12;
	u32 reserve : 11;
}beacon_fix_freq_set_stru;

#ifndef ANTI_INTERFERE
typedef struct
{
    /*! word0 */
    u32   band : 4; 
    u32   superFrameN : 12;
    u32   rfn : 5;    
    u32   ctrlSfConf : 2;
    u32   txPower : 9;
    
    
    /*! word1 */
    u32   timingAdjPeriod : 4;
    u32   topoUpdNo : 4;
    u32   hasMacAddrList : 1;
    u32   hasTimingInfos : 1;
    u32   hasSchdlInfos : 1;
    u32   maxNodeNum : 6;
    u32   reserved0 : 15;
}beacon_segment0_stru;
#else
typedef struct
{
    /*! word0 */
    u32   superFrameN : 12;
    u32   rfn : 5;    
    u32   ctrlSfConf : 2;
    u32   txPower : 9;
	u32   rsv:4;
    
    
    /*! word1 */
    u16   UpdNo : 4;          //becon update seq.
    u16   hasMacAddrList : 1;
    u16   maxNodeNum : 6;
    u16   reserved0 : 5;
}beacon_segment0_stru;

#endif

typedef   u32   beacon_segment1_stru;     ///< heartBeat indication


typedef struct
{
    /*! word0 */
    u32   payloadLvl : 4;
    u32   fatherNodeId : 6;
    u32   role : 3;
    u32   reserved4 : 3;
    u32   taAdj2CentraNode : 16;        
        
    /*! word1 */
    u32   oneHopNeighborBitmap;
}beacon_segment2_stru;


typedef topo_matrix_ele_t   beacon_segment3_stru;

typedef struct
{
    u16  nextCtrlSfNum : 12;
    u16  contendIntv : 4;
}beacon_segment4_stru;

typedef struct 
{
    u32  delayN2L : 16;
    u32  xN2L : 16; 
}beacon_segment5_stru;


typedef enum
{
    DIFFER_WITH_FATHER_NODE = 0,
    MAX_UPDATE_REASON
}superframe_no_update_reason_t;

#ifdef COEXIST_OPTI_EN
typedef struct
{
    u32 valid : 1;   //0: this IE invalid, 1: this IE valid
    u32 seq:5;
    u32 frame_offset : 6;
    u32 offset_in_frame : 20;
}beacon_segment8_stru;

#endif

#ifdef ANTI_INTERFERE
typedef struct 
{
	u8	intfUpNo:6;	       //update seq;
	u8	bwSelected:2;
	u8	chanSelected;		
	u8	prbMask[7];
	u8  mcs;
}beacon_segment6_stru;

typedef struct 
{
	u8 idxOfIntfAdj:5;
	u8 numOfDectPerSupFrm:3;
}beacon_segment7_stru;


/* belowing is complete beacon structure.
typedef struct
{
	beacon_segment0_stru seg0;
	macAddr_t  mac;  // optional
	u32  neighborBitmap;   //cental node: all the neighbor; sub node: only for itself
	s16  snr[neighborNum];  //according to its neighbor num.
	u32  flagDelayN2L;
	u32  flagXN2L;
	beacon_segment0_stru[neighborNum];
	beacon_segment6_stru seg6;
	beacon_segment7_stru seg7;
}complete_beacon_stru;
*/
#endif
typedef enum decode_beacon
{
	ACCEPTED_BEACON= 0 ,
	DECODE_FIELD_ERR ,
	NETID_NOT_EXPECTED ,
	NODEID_ERR,
	OUT_OF_SYNC_WITH_MASTER
}decde_beacon_st;

/*
* FUNCTIONS DECLARATION
****************************************************************************************
*/

u32 nw_beacon_generate(void* sduPtr, u8 macAddrListFlag, u8 timingEstFlag, u8 ctrlSfSchlFlag);

u8 nw_beacon_receive_hdl(void* sduPtr, u32 length);

void check_neighbor_node_offline(const u16 superf, const u16 radiof, const u16 subf);

void update_local_node_time(u16 supf, u8 rf, u8 subf);

u16 nw_get_length_of_beacon(void);

u32 nw_beacon_generate_new(void* sduPtr, u8 macAddrListFlag);

u8 nw_beacon_receive_hdl_new(void* sduPtr, u32 length);

#ifdef COEXIST_OPTI_EN
void decode_coexist_IE_and_conf(u8* decode);
void encode_coexist_IE_and_conf(u8* encode);

#endif


#endif



