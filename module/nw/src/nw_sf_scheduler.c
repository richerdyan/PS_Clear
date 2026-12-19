/**
 ****************************************************************************************
 *
 * @file nw_sf_scheduler.c
 *
 * @brief Relative functions and tables defination about subframe schedule.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */



/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include "nw_sf_scheduler.h"
#include "nw_resource_grant.h"
#include "nw_buffer.h"
#include "pl_log.h"
#include "psinterface.h"
#include "beacon.h"
#include "nw_access.h"
#include "app_task.h"
#include "l1c_txctrl.h"
#include "intf_param_infos.h"

/*
 * DEFINES
 ****************************************************************************************
 */
#ifdef  STATIC_SF_ALLOC

#undef  THIS_MODULE  
#define THIS_MODULE           MODULE_NW


extern ra_st  nw_st;
u8 nw_sf_schdl_init_flag = 0;  //flag
u16 surSf = 0;
u8 meaSfCnt = 0;


/*! PHY FRAME TYPE */
typedef enum
{
    PHY_SF_TYPE_1 = 0,
    PHY_SF_TYPE_2 = 1,
    PHY_SF_TYPE_3 = 2,
    PHY_SF_TYPE_4 = 3,
    PHY_SF_TYPE_5 = 4,
    PHY_SF_TYPE_6 = 5,
    PHY_SF_TYPE_7 = 6,
    PHY_SF_TYPE_8 = 7,
    PHY_SF_TYPE_MAX = 8
}phy_sf_type_t;

/*! Below, calculate according on 100 RB */
/*! fixed sf allocation granularity to 2 sfs */ 
#define PHY_SF_TYPE_OF_FIRST            (PHY_SF_TYPE_7)   
#define MAX_RE_NUM_OF_FIRST             (12600)                  //(100*3*6 + 100*12*9)    1 pdcch
#define MAX_RE_NUM_OF_SF0               (11844)                  //(12600-684)
//1 gap ofdm
#if(GAP_TYPE == 1)     
#define  PHY_SF_TYPE_OF_LAST             (PHY_SF_TYPE_2)
#define  MAX_RE_NUM_OF_LAST              (12600)           //100*12re*9ofdm + 100*6re*3ofdm
//2 gap ofdm
#elif(GAP_TYPE == 2)   
#define  PHY_SF_TYPE_OF_LAST             (PHY_SF_TYPE_4)
#define  MAX_RE_NUM_OF_LAST              (11400)           //100*12*8+100*6*3

//6 gap ofdm
#elif(GAP_TYPE == 6)
#define  PHY_SF_TYPE_OF_LAST             (PHY_SF_TYPE_6)
#define  MAX_RE_NUM_OF_LAST              (7200)            //100*12*5+100*6*2
#endif


//#define  PRINT_RESULT
#ifdef PRINT_RESULT
#define plLog(level, format, ...)  printf(format, ##__VA_ARGS__)
#endif

#define DEFAULT_BEACON_CQI           (6)
#define PDU_HEADER_LEN               (6 + 2)    //6 pdu head + min 1 sdu head

//#define FIX_SF01_ALLC          //sf0 and sf1 are both used to tx beacon or ctrl.

/*
 * CONSTANTS and Static variable DEFINITION
 *****************************************************************************************
 */
/*! Assigned subframe for every node. {nodeId} */
static  u8 sf[32][10] = { 0 };  

static u8 allocSfNum[SCHDL_REGION_NUM] = { 0 };   //unit 1 sfs

#ifdef DYNAMIC_DATA_SLOT
/*  Lightweight MfTDMA-like dynamic data-slot overlay.
 *  SF0/SF1 keep the static beacon/control assignment; SF2~SF9 can be borrowed
 *  or released according to local demand and a 1-hop/2-hop slot occupancy view.
 *  NOTE: collision-free reuse requires beacon-carried slot bitmaps; the hooks
 *        nw_dynamic_slot_get_tx_bitmap() / nw_dynamic_slot_rx_bitmap() are
 *        provided for that integration. */

typedef enum
{
    SLOT_STATE_FREE = 0,
    SLOT_STATE_OWN_TX,
    SLOT_STATE_OWN_PENDING,
    SLOT_STATE_NEIGHBOR_TX,
    SLOT_STATE_RESERVED_OTHER
} slot_state_e;

typedef struct
{
    u8 ownerId;          /* TX source (for RX slots) or myNodeId/dstNodeId (for TX slots) */
    slot_state_e state;
    u8 age;              /* superframes since last scheduled, for idle release */
    u8 mcs;
    u8 isStatic;         /* 1 if inherited from the static sf[32][10] baseline */
} slot_entry_t;

static slot_entry_t slotTable[32][10];
static u32 ownTxBitmap[32];       /* bit i = slot i of this rf is owned for TX */
static u32 nbrTxBitmap[32];       /* 1-hop neighbor TX slots from beacon bitmaps */
static u32 twoHopTxBitmap[32];    /* 2-hop/unknown TX slots from beacon bitmaps */
static u8 dyn_slot_init_done = 0;

#define DYN_SLOT_FREE_AGE_THR       (4)   /* superframes */
#define DYN_SLOT_MAX_ADD_PER_REGION (4)   /* limit allocation churn */

static void nw_dynamic_slot_table_init(void);
static void nw_dynamic_slot_update_from_static(void);
static void nw_dynamic_slot_alloc_for_region(u8 regionIdx, u8 rfNumInReg, u8 isFirst);
static void nw_dynamic_slot_release_idle(void);
static void nw_dynamic_slot_apply_to_sfassignmap(void);
static BOOL nw_dynamic_slot_is_available(u8 rf, u8 sf, u8 dstNodeId);
static void nw_dynamic_slot_set_pair(u8 rf, u8 sf, slot_state_e state, u8 ownerId, u8 isStatic);
static void nw_dynamic_slot_clear_pair(u8 rf, u8 sf);
static u8  nw_dynamic_slot_count_own_tx_pairs(u8 rfSt, u8 rfEd);
static BOOL nw_dynamic_slot_find_free_pair(u8 rfSt, u8 rfEd, u8 *outRf, u8 *outSf, u8 dstNodeId);
#endif /* DYNAMIC_DATA_SLOT */

/*! calculate ps data num of every sf schedule unit, 2 sfs, based on different cqi .*/
static u32 byteNumOf2Sfs[2][29] = { 0 };    //every element is according with a cqi index, default 20MHz and gap 2. [1][] is for beacon-cqi.
static u32 byteNumOfSf0[29] = {0};
static u32 byteNumOfSf1[29] = {0};

#if 0
static const u32 cqiTable[16] = {0,78,120,193,308,449,602,378,490,616,466,567,666,772,873,948};   //Table 7.2.3-1: 4-bit CQI Table
static const u32 mcsSquare[16] = {0,4,4,4,4,4,4,16,16,16,36,36,36,36,36,36};   //Table 7.2.3-1: 4-bit CQI Table
#endif

static const u8 prbT[3]={25, 50, 100}; /*5M,10M,20M*/


u32  sfNums[32] = {0};

static const u8 sf1Cnt_anti[2][2] = {{16,1}, {32,2}};
static const u8 sf1Cnt_noAnti[2] = {2,2};

extern intfParamInfos_t intfParamInfos;




/*
 * LOCAL FUNCTIONS DEFINITION
 ****************************************************************************************
 */

static void data_sf_stat(void)
{
    u8 sfi = 0;
	u8 rfi = 0;	

	memset(&sfNums[0],0,sizeof(sfNums));

	for(rfi = 0; rfi < 32; rfi++)
	{
        for(sfi = 0; sfi < 10; sfi++)
        {
            sfNums[sf[rfi][sfi]-1]++;			
        }
	}

	if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR))
	{
        sfNums[0] -= sf1Cnt_anti[default_nw_type-1][0];
		
		for(sfi=1;sfi<max_node_cnt;sfi++)
        {
            sfNums[sfi] -= sf1Cnt_anti[default_nw_type-1][1];
        }
	}
	else
	{
        for(sfi=0;sfi<max_node_cnt;sfi++)
        {
            sfNums[sfi] -= sf1Cnt_noAnti[0];
        }
	}	
}


static void upd_sf_stat_anti(void)
{
	sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
	u8 sfi = 0;
	u8 rfi = 0;	
	u8 measSf[32] = {0};
	u8 off[3] = {2, 1, 0};
	u8 intv = 0;
	

	u8 measP = 1<<(intfParamInfos.idxOfIntfAdj); 

	if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
		return;	

	if(intfParamInfos.intfAdjParaFlag == 0)
		return;
	

	for(rfi = 0; rfi < 32; rfi++)
	{
        for(sfi = 0; sfi < 10; sfi++)
        {
            if(    (sfSchdlPtr[rfi][sfi].action == SF_INTF_MEAS0)
				|| (sfSchdlPtr[rfi][sfi].action == SF_INTF_MEAS1)
				|| (sfSchdlPtr[rfi][sfi].action == SF_INTF_MEAS2)
				|| (sfSchdlPtr[rfi][sfi].action == SF_INTF_MEAS3) )
            {
				measSf[sf[rfi][sfi]-1]++;
			}						
        }
	}


	if(intfParamInfos.numOfDectPerSupFrm >= 1)
	{
		intv = 2;	
	}
	else
	{
        intv = intfParamInfos.numOfDectPerSupFrm;
	}

	

	for(rfi = 0; rfi < max_node_cnt; rfi++)
	{
        if(measP > 1)
        {
            sfNums[rfi] -= ((measSf[rfi] >> off[intv]) * (measP - 1) / measP);
        }
		else
		{
            sfNums[rfi] -= (measSf[rfi] >> off[intv]);
		}
		
	}
}









/**
 ****************************************************************************************
 * @brief Calculate byte number of a allocation units, 2 sfs, based on different cqi reqort.
 *
 * @param[in] gap     The number of gp ofdm in PHY subframe.
 *
 ****************************************************************************************
 */
#if 0
static void nw_calc_byte_num_in_2sf(void)
{
    u32 i;

    for (i = 1;i < 16;i++)
    {
        byteNumOf2Sfs[0][i] = ((MAX_RE_NUM_OF_FIRST + MAX_RE_NUM_OF_LAST) * cqiTable[i] * mcsSquare[i]) >> 13;  //byte
        byteNumOf2Sfs[1][i] = ((MAX_RE_NUM_OF_SF0 + MAX_RE_NUM_OF_LAST) * cqiTable[i] * mcsSquare[i]) >> 13;  //byte in sf0+sf1
        byteNumOfSf0[i] = (MAX_RE_NUM_OF_SF0  * cqiTable[i] * mcsSquare[i]) >> 13;  //byte in sf0
        byteNumOfSf1[i] = (MAX_RE_NUM_OF_LAST  * cqiTable[i] * mcsSquare[i]) >> 13;  //byte in sf1
    }
    plLog(INF,"byteNumOf2Sfs[0][1-15]: [1]:%u,[2]:%u,[3]:%u,[4]:%u,[5]:%u,[6]:%u,[7]:%u,[8]:%u \n",
               byteNumOf2Sfs[0][1],byteNumOf2Sfs[0][2],byteNumOf2Sfs[0][3],byteNumOf2Sfs[0][4],
               byteNumOf2Sfs[0][5],byteNumOf2Sfs[0][6],byteNumOf2Sfs[0][7],byteNumOf2Sfs[0][8]);
}
#else
void nw_calc_byte_num_in_2sf_base_mcs(void)
{
    u32 i;
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 bw = lNodeInfosPtr->bw;
    u8 prbNum = prbT[bw];
    u8 firstSfType = PHY_SF_TYPE_7;
    u8 lastSfType = PHY_SF_TYPE_2;
    u32 firstSfSize = 0;
    u32 lastSfSize = 0;
    u32 beaconSfSize = 0;

    switch(gapType)
    {
        case 2:  //2 
            lastSfType = PHY_SF_TYPE_4;
            break;
        case 3:  // = 6 
            lastSfType = PHY_SF_TYPE_6;
            break;
        case 1: // = 1
        default:
            lastSfType = PHY_SF_TYPE_2;
            break;      
    }   
    
    
    for (i = 0;i < 29;i++)
    {
        firstSfSize = getMaxTbsize(prbNum, firstSfType, i, prbNum);
        lastSfSize = getMaxTbsize(prbNum, lastSfType, i, prbNum);
        beaconSfSize = getMaxTbsize(prbNum - 12, firstSfType, i, prbNum);  //align with l1c, ssb used 12 prb
        
        byteNumOf2Sfs[0][i] = firstSfSize + lastSfSize;  //byte
        byteNumOf2Sfs[1][i] = beaconSfSize + lastSfSize;  //byte in sf0+sf1
        byteNumOfSf0[i] = beaconSfSize;  //byte in sf0
        byteNumOfSf1[i] = lastSfSize;  //byte in sf1
    }   
    plLog(TRC,"byteNumOf2Sfs[0][1-15]: [1]:%lu,[2]:%lu,[3]:%lu,[4]:%lu,[5]:%lu,[6]:%lu,[7]:%lu,[8]:%lu \n",
               byteNumOf2Sfs[0][1],byteNumOf2Sfs[0][2],byteNumOf2Sfs[0][3],byteNumOf2Sfs[0][4],
               byteNumOf2Sfs[0][5],byteNumOf2Sfs[0][6],byteNumOf2Sfs[0][7],byteNumOf2Sfs[0][8]);
    plLog(TRC,"byteNumOfSf0[0][1-15]: [0]:%lu,[1]:%lu,[2]:%lu,[3]:%lu,[4]:%lu,[5]:%lu,[6]:%lu,[7]:%lu \n",
               byteNumOfSf0[0],byteNumOfSf0[1],byteNumOfSf0[2],byteNumOfSf0[3],
               byteNumOfSf0[4],byteNumOfSf0[5],byteNumOfSf0[6],byteNumOfSf0[7]);
    plLog(TRC,"byteNumOfSf1[0][1-15]: [0]:%lu,[1]:%lu,[2]:%lu,[3]:%lu,[4]:%lu,[5]:%lu,[6]:%lu,[7]:%lu \n",
               byteNumOfSf1[0],byteNumOfSf1[1],byteNumOfSf1[2],byteNumOfSf1[3],
               byteNumOfSf1[4],byteNumOfSf1[5],byteNumOfSf1[6],byteNumOfSf1[7]);
}
#endif

/**
 ****************************************************************************************
 * @brief Get the number of bytes that can be carried in one 2-subframe RU.
 *        Lazy-initializes the internal byte table on first call.
 *
 * @param[in] mcs   MCS index to use.
 *
 * @return Byte count for one 2-sf resource unit.
 ****************************************************************************************
 */
u32 nw_sf_get_byte_num_of_2sfs(u8 mcs)
{
    if (nw_sf_schdl_init_flag == 0)
    {
        nw_calc_byte_num_in_2sf_base_mcs();
        nw_sf_schdl_init_flag = 1;
    }

    if (mcs >= 29)
    {
        mcs = 28;
    }

    return byteNumOf2Sfs[0][mcs];
}

/* Bytes carried by one 1-subframe resource unit.  The data SF uses the
 * single-SF structure, so this is the same TBS source as L1C. */
u32 nw_sf_get_byte_num_of_1sf(u8 mcs)
{
    return nw_sf_get_ctrl_tb_bytes(mcs);
}

/* TBS of a single SF1 control subframe (the FI / ARQ feedback carrier).
 * Same source as L1C: getMaxTbsize() with the single-subframe structure of the
 * current gap configuration.  Used to decide whether the FI cell still has
 * room for an ARQ feedback SDU or a dedicated feedback cell is required. */
u32 nw_sf_get_ctrl_tb_bytes(u8 mcs)
{
    localNodeInfos_t* pLocalNodeInfo = get_local_node_infos();
    u8 prbNum;
    u8 sfType;

    if (nw_sf_schdl_init_flag == 0)
    {
        nw_calc_byte_num_in_2sf_base_mcs();
        nw_sf_schdl_init_flag = 1;
    }
    if ((pLocalNodeInfo->bw > 2) || (mcs >= 29))
    {
        return 0;
    }
    prbNum = prbT[pLocalNodeInfo->bw];
    switch (pLocalNodeInfo->gapType)
    {
        case 2:  sfType = PHY_SF_TYPE_3; break;
        case 3:  sfType = PHY_SF_TYPE_5; break;
        default: sfType = PHY_SF_TYPE_1; break;
    }
    return getMaxTbsize(prbNum, sfType, mcs, prbNum);
}

#define RG_MCS_FALLBACK      (4)
#define RG_MCS_ALLOC_MARGIN  (1)
#if (RG_MCS_FALLBACK > 28)
#error "RG_MCS_FALLBACK must be <= 28"
#endif
/* Allocation-side link MCS: same source as L1C (getMaxMcsSnr), minus one step
 * margin so the grant covers BLER/retransmission. Conservative fallback when
 * the peer has no measurement yet (snr==0) or is not a 1-hop neighbour. */
u8 nw_rg_link_alloc_mcs(u8 peerNodeId)
{
    u8 mcs;

    if((peerNodeId == 0) || (peerNodeId > MAX_NODE_NUM)){
        return RG_MCS_FALLBACK;
    }
    if((get_neighbour_list()->nListFor1HopMap & (1UL << (peerNodeId - 1))) == 0){
        return RG_MCS_FALLBACK;
    }

    mcs = getMaxMcsSnr(1, peerNodeId);
    if(mcs <= RG_MCS_ALLOC_MARGIN){
        return RG_MCS_FALLBACK;
    }
    return (u8)(mcs - RG_MCS_ALLOC_MARGIN);
}


/**
 ****************************************************************************************
 * @brief Calculate allocated number of tx sf in every region.
 *
 * @param[in] regionNum     The number of schedule region.
 *
 ****************************************************************************************
 */
static void nw_calc_alloc_tx_sf_num(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 myNodeId = get_own_node_id();
    u8 startRfIdx = 0;
    u8 i, j, k;
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;
    u8 lastSfType = PHY_SF_TYPE_2;
    

    switch(gapType)
    {
        case 2:  //2 
            lastSfType = PHY_SF_TYPE_4;
            break;
        case 3:  // = 6 
            lastSfType = PHY_SF_TYPE_6;
            break;
        case 1: // = 1
        default:
            lastSfType = PHY_SF_TYPE_2;
            break;      
    }   

    /*! go through every schedule region */
    for (k = 0;k < SCHDL_REGION_NUM; k++)
    {
        /*! go through every rf in current region. */
        startRfIdx = k * RF_NUM_IN_REGION;
        for (j = startRfIdx; j < (startRfIdx + RF_NUM_IN_REGION);j++)
        {
            /*! go through every sf in current rf */    
            /*! When sf0 and sf1 is self. */
            if (sf[j][0] == myNodeId) 
            {
                /*! When be 1st sf0 and sf1 of self, sf is used to tx beacon. */
                if(j < myNodeId)
                {
                    sfSchdlPtr[j][0].action = SF_TX_BEACON_SF0;   //tx beacon with pss(sf0)               
                    sfSchdlPtr[j][0].nodeId = 0x3f;  //0x3f
                    sfSchdlPtr[j][0].mcs = getMaxMcsSnr(0,0); //?? Need to fix based on beacon size.
                    sfSchdlPtr[j][1].action = SF_TX_BEACON_SF1;   //tx beacon(sf1)                   
                    sfSchdlPtr[j][1].nodeId = 0x3f;  //0x3f
                    sfSchdlPtr[j][1].mcs = getMaxMcsSnr(0,0); //?? Need to fix based on beacon size.
                }
                /*! When be not 1st, sf0 and sf1 are both used to tx data. */
                else
                {
                    sfSchdlPtr[j][0].action = SF_TX_DATA;   //tx data
                    //sfSchdlPtr[j][0].nodeId = 0;  //To be confirmed when tx sf is scheduled.
                    //sfSchdlPtr[j][0].mcs = 0; //Need to fix based on beacon size.
                    sfSchdlPtr[j][1].action = SF_TX_DATA;   //tx data
                    //sfSchdlPtr[j][1].nodeId = 0;  //To be confirmed when tx sf is scheduled.
                    //sfSchdlPtr[j][1].mcs = 0; //Need to fix based on beacon size.
                    allocSfNum[k] += 2;
                }
                sfSchdlPtr[j][0].sfType = firstSfType;
                sfSchdlPtr[j][1].sfType = lastSfType;
            }
            else
            {
                /*! Other nodes txs beacon. */
                if (j < sf[j][0]) 
                {
                    sfSchdlPtr[j][0].action = SF_DETECT_PSS;   //rx beacon                    
                    sfSchdlPtr[j][1].action = SF_NO_ACTION;   //rx data(rx beacon sf1)                   
                }
                else
                { 
                    sfSchdlPtr[j][0].action = SF_RX_DATA;   //rx data                    
                    sfSchdlPtr[j][1].action = SF_RX_DATA;   //rx data 
                }
                sfSchdlPtr[j][0].sfType = firstSfType;   //sf_type 7
                sfSchdlPtr[j][1].sfType = lastSfType;
                sfSchdlPtr[j][0].nodeId = sf[j][0];  //nodeId who txs beacon or data.
                sfSchdlPtr[j][1].nodeId = sf[j][0];  //nodeId who txs beacon or data.
            }

            /*! sf from 2 to 9 are data sfs. */
            for (i = 2; i < 10; i+=2)
            {
                /*! it is own tx data sf */
                if (sf[j][i] == myNodeId)
                {
                    sfSchdlPtr[j][i].action = SF_TX_DATA;   //tx data
                    //sfSchdlPtr[j][i].nodeId = 0;  //To be confirmed when tx sf is scheduled.
                    //sfSchdlPtr[j][i].mcs = 0;   //To be decided before sf schedule.
                    sfSchdlPtr[j][i+1].action = SF_TX_DATA;   //tx data
                    //sfSchdlPtr[j][i+1].nodeId = 0;  //To be confirmed when tx sf is scheduled.
                    //sfSchdlPtr[j][i+1].mcs = 0; //Need to fix based on beacon size.
                    sfSchdlPtr[j][i].sfType = firstSfType;
                    sfSchdlPtr[j][i+1].sfType = lastSfType;
                    allocSfNum[k] += 2;
                }
                /*! it is tx data sf of other node */
                else
                {
                    sfSchdlPtr[j][i].action = SF_RX_DATA;   //rx data
                    sfSchdlPtr[j][i].nodeId = sf[j][i];  //node who tx data.                    
                    sfSchdlPtr[j][i].sfType = firstSfType;
                    //sfSchdlPtr[j][i].mcs = 0; //do not Need.
                    sfSchdlPtr[j][i+1].action = SF_RX_DATA;   //rx data
                    sfSchdlPtr[j][i+1].nodeId = sf[j][i];  //node who tx data.
                    sfSchdlPtr[j][i+1].sfType = lastSfType;
                    //sfSchdlPtr[j][i+1].mcs = 0; //do not need.                   
                }
            }
        }
    }
}


static void nw_calc_alloc_tx_sf_num_with_interfer(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 startRfIdx = 0;
    u8 i, j, k;

	memset(&allocSfNum[0], 0, sizeof(allocSfNum));   //clear 0
 

    /*! go through every schedule region */
    for (k = 0;k < SCHDL_REGION_NUM; k++)
    {
        /*! go through every rf in current region. */
        startRfIdx = k * RF_NUM_IN_REGION;
        for (j = startRfIdx; j < (startRfIdx + RF_NUM_IN_REGION);j++)
        {
            /*! sf from 2 to 9 are data sfs. */
            for (i = 2; i < 10; i+=2)
            {
                /*! it is own tx data sf */
                if (sfSchdlPtr[j][i].action == SF_TX_DATA)
                {
                    allocSfNum[k] += 2;
                }
            }
        }
    }
	
#ifdef PRINT_RESULT
	plLog(INF, "allocSfNum0~8: %d,%d,%d,%d,%d,%d,%d,%d  \n",
	           allocSfNum[0],allocSfNum[1],allocSfNum[2],allocSfNum[3],allocSfNum[4],allocSfNum[5],allocSfNum[6],allocSfNum[7]);
#endif
}

#if 0
/**
 ****************************************************************************************
 * @brief Calculate allocated number of tx sf in every region.
 *
 * @param[in] regionNum     The number of schedule region.
 *
 ****************************************************************************************
 */
static void nw_calc_alloc_tx_sf_num_d2d_no_interfer(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 myNodeId = get_own_node_id();
    u8 i, j;
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;
    u8 lastSfType = PHY_SF_TYPE_2;
    

    switch(gapType)
    {
        case 2:  //2 
            lastSfType = PHY_SF_TYPE_4;
            break;
        case 3:  // = 6 
            lastSfType = PHY_SF_TYPE_6;
            break;
        case 1: // = 1
        default:
            lastSfType = PHY_SF_TYPE_2;
            break;      
    }   


    for (j = 0; j < 32; j++)
    {
        /*! go through every sf in current rf */    
        /*! When sf0 and sf1 is self. */
        if (sf[j][0] == myNodeId) 
        {
            /*! When be 1st sf0 and sf1 of self, sf is used to tx beacon. */
            if(j < myNodeId)
            {
                sfSchdlPtr[j][0].action = SF_TX_BEACON_SF0;   //tx beacon with pss(sf0)               
                sfSchdlPtr[j][0].nodeId = 0xff;  //0x3f
                sfSchdlPtr[j][0].mcs = getMaxMcsSnr(0,0); //?? Need to fix based on beacon size.
                sfSchdlPtr[j][1].action = SF_TX_DATA;   //tx beacon(sf1)                   
                sfSchdlPtr[j][1].nodeId = (myNodeId == 1)? 2 : 1;  
                sfSchdlPtr[j][1].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][1].nodeId); //?? Need to fix based on beacon size.
            }             
            /*! When be not 1st, sf0 and sf1 are both used to tx data. */
            else
            {
                sfSchdlPtr[j][0].action = SF_TX_DATA;   //tx data
                sfSchdlPtr[j][0].nodeId = (myNodeId == 1)? 2 : 1;  //To be confirmed when tx sf is scheduled.
                sfSchdlPtr[j][0].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][1].nodeId); //Need to fix based on beacon size.
                sfSchdlPtr[j][1].action = SF_TX_DATA;   //tx data
                sfSchdlPtr[j][1].nodeId = (myNodeId == 1)? 2 : 1;   //To be confirmed when tx sf is scheduled.
                sfSchdlPtr[j][1].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][1].nodeId); //Need to fix based on beacon size.
            }
            sfSchdlPtr[j][0].sfType = firstSfType;
            sfSchdlPtr[j][1].sfType = lastSfType;
        }
        else
        {
            /*! Other nodes txs beacon. */
            if (j < sf[j][0]) 
            {
                sfSchdlPtr[j][0].action = SF_DETECT_PSS;   //rx beacon                    
                sfSchdlPtr[j][1].action = SF_RX_DATA;   //rx data(rx beacon sf1)                   
            }
            else
            { 
                sfSchdlPtr[j][0].action = SF_RX_DATA;   //rx data                    
                sfSchdlPtr[j][1].action = SF_RX_DATA;   //rx data 
            }
            sfSchdlPtr[j][0].sfType = firstSfType;   //sf_type 7
            sfSchdlPtr[j][1].sfType = lastSfType;
            sfSchdlPtr[j][0].nodeId = sf[j][0];  //nodeId who txs beacon or data.
            sfSchdlPtr[j][1].nodeId = sf[j][0];  //nodeId who txs beacon or data.
            sfSchdlPtr[j][0].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][1].nodeId); 
			sfSchdlPtr[j][1].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][1].nodeId); 
        }

        /*! sf from 2 to 9 are data sfs. */
        for (i = 2; i < 10; i+=2)
        {
            /*! it is own tx data sf */
            if (sf[j][i] == myNodeId)
            {
                sfSchdlPtr[j][i].action = SF_TX_DATA;   //tx data
                sfSchdlPtr[j][i].nodeId = (myNodeId == 1)? 2 : 1;  //To be confirmed when tx sf is scheduled.
                sfSchdlPtr[j][i].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][i].nodeId); //Need to fix based on beacon size.
                sfSchdlPtr[j][i+1].action = SF_TX_DATA;   //tx data
                sfSchdlPtr[j][i+1].nodeId = (myNodeId == 1)? 2 : 1;   //To be confirmed when tx sf is scheduled.
                sfSchdlPtr[j][i+1].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][i].nodeId); //Need to fix based on beacon size.
            }
            /*! it is tx data sf of other node */
            else
            {
                sfSchdlPtr[j][i].action = SF_RX_DATA;   //rx data
                sfSchdlPtr[j][i].nodeId = sf[j][i];  //node who tx data.                    
                sfSchdlPtr[j][i].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][i].nodeId); //do not Need.
                sfSchdlPtr[j][i+1].action = SF_RX_DATA;   //rx data
                sfSchdlPtr[j][i+1].nodeId = sf[j][i];  //node who tx data.
                sfSchdlPtr[j][i+1].mcs = getMaxMcsSnr(1,sfSchdlPtr[j][i+1].nodeId); //do not need.                   
            }
			sfSchdlPtr[j][i].sfType = firstSfType;   //sf_type 7
            sfSchdlPtr[j][i+1].sfType = lastSfType;
        }
    }
}
#endif

#ifdef RAND_M_SF_ALLOC
/*******************************************************************
* To dynamically assign measurement sf and sftype
********************************************************************/
static void nw_calc_sf_type_d2d_and_star_with_interfer_init(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 i, j;
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;  //1st
    u8 lastSfType = PHY_SF_TYPE_2;   //last
    u8 singleSfType = PHY_SF_TYPE_1;
    

    switch(gapType)
    {
        case 2:  //2 
            lastSfType = PHY_SF_TYPE_4;
            singleSfType = PHY_SF_TYPE_3;
            break;
        case 3:  // = 6 
            lastSfType = PHY_SF_TYPE_6;
            singleSfType = PHY_SF_TYPE_5;
            break;
        case 1: // = 1
        default:
            lastSfType = PHY_SF_TYPE_2;
            singleSfType = PHY_SF_TYPE_1;
            break;      
    }  



    for(j = 0; j<32; j++)
    {
        if(default_nw_type == NW_D2D)
        {
            if(((j & 1) == 0) || (j == 1))
            {
                sfSchdlPtr[j][0].sfType = PHY_SF_TYPE_1;
                sfSchdlPtr[j][1].sfType = singleSfType;
                sfSchdlPtr[j][0].fixFlag = 1;
                sfSchdlPtr[j][1].fixFlag = 1;
                surSf += 2;

                for(i = 2; i <= 9; i++)
                {
                    if(sfSchdlPtr[j][i].fixFlag == 1)
                    {
                        sfSchdlPtr[j][i].sfType = singleSfType;
                        surSf++;
                    }
                }
            }
            else
            {
                for(i = 0; i <= 9; i++)
                {
                    if(sfSchdlPtr[j][i].fixFlag == 1)
                    {
                        sfSchdlPtr[j][i].sfType = singleSfType;
                        surSf++;
                    }
                }
            }
        }
        else
        {
            if(((j & 1) == 0) || (((j >> 1) + 2) <= sf[j][0]))
            {
                sfSchdlPtr[j][0].sfType = firstSfType;
                sfSchdlPtr[j][1].sfType = lastSfType;
                sfSchdlPtr[j][0].fixFlag = 1;
                sfSchdlPtr[j][1].fixFlag = 1;
                surSf += 2;

                for(i = 2; i <= 9; i++)
                {
                    if(sfSchdlPtr[j][i].fixFlag == 1)
                    {
                        sfSchdlPtr[j][i].sfType = singleSfType;
                        surSf++;
                    }
                }
            }
            else
            {
                for(i = 0; i <= 9; i++)
                {
                    if(sfSchdlPtr[j][i].fixFlag == 1)
                    {
                        sfSchdlPtr[j][i].sfType = singleSfType;
                        surSf++;
                    }
                }
            }
        }

    }

    surSf = 320 - surSf;

#ifdef WIN32
    printf("DYN MEAS, surSf = %d \n", surSf);
#else
    plLog(TRC, "DYN MEAS, surSf = %d \n", surSf);
#endif
}


static u32 sf_hash(u16 supf, u8 rf, u8 subf, u8 networkId)
{
    u32 hash = (u32)(supf & 0x0fff);
    hash ^= (u32)networkId << 11;
    hash ^= (u32)rf << 5;
    hash ^= (u32)subf;
    hash *= 0x2AAA9955U;
    hash ^= hash >> 11;
    hash *= 0x9E13A1CBU;
    hash ^= hash >> 13;
    return hash;
}


u8 is_mea_sf(u16 supf, u8 rf, u8 subf, u8 n)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u16 pos = 0;
    u32 curHash = 0;
    u8 networkId = get_networkId();
#ifdef WIN32
    static u16 fixSfCnt = 0;
#endif

#ifdef WIN32
    if((rf+subf) == 0)
    {
        fixSfCnt = 0;
    }
#endif


    if (sfSchdlPtr[rf][subf].fixFlag == 1) 
    {
#ifdef WIN32
        fixSfCnt++;
#endif
        return 0;
    }

    if(meaSfCnt >= n)
    {
        return 0;
    }

    curHash = sf_hash(supf, rf, subf, networkId);


    pos = (u16)(curHash % surSf);  //320

    return (pos < n) ? 1 : 0;



}



u8 nw_get_m_sf(u16 supf, u8 rfi, u8 sfi, sf_schdl_t* sfSchdl, u8 updFlag)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 gapType = get_local_node_infos()->gapType;  
    u8 singleSfType = PHY_SF_TYPE_1;  //1st
    sf_schdl_t* ptr = sfSchdl;
    static u8 cnt = 0;
    u8 meaAct[4] = {SF_INTF_MEAS0, SF_INTF_MEAS1, SF_INTF_MEAS2, SF_INTF_MEAS3};
    u8 numOfDectPerSupFrm[6] = {1, 1, 1, 2, 4, 8};
    static u8 flag = 0;



    if( (intfParamInfos.intfAdjParaFlag == 0) || (intfParamInfos.idxOfIntfAdj == 0))
    {
        plLog(ERR, "intf meas config is error, intfAdjParaFlag: %d, idxOfIntfAdj :%d \n",intfParamInfos.intfAdjParaFlag, intfParamInfos.idxOfIntfAdj);
        return 0;
    }

    if((rfi == 0) && (sfi == 0))
    {
        meaSfCnt = 0;
        flag = 0;
    }

    if((flag == 0) && (updFlag == 1))
    {
        plLog(ERR, "intf config: intfAdjParaFlag:%d, idxOfIntfAdj:%d, numOfDectPerSupFrm:%d, occuSubFrmNum:%d \n",intfParamInfos.intfAdjParaFlag,intfParamInfos.idxOfIntfAdj,intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
        flag = 1;
    }

    if(intfParamInfos.numOfDectPerSupFrm >= 2)
    {
        if((rfi == 0) && (sfi == 0))
        {
            cnt = 0;
        }
    }
    else if(intfParamInfos.numOfDectPerSupFrm == 1)
    {
        if(((supf & 1) == 0) && (rfi == 0) && (sfi == 0))
        {
            cnt = 0;
        }
    }
    else if(intfParamInfos.numOfDectPerSupFrm == 0)
    {
        if(((supf % 4) == 0) && (rfi == 0) && (sfi == 0))
        {
            cnt = 0;
        }
    }

    if (sfSchdlPtr[rfi][sfi].fixFlag == 1) 
    {
        return 0;
    }


    switch(gapType)
    {
        case 2:  //2 
			singleSfType = PHY_SF_TYPE_3;
            break;
        case 3:  // = 6 
			singleSfType = PHY_SF_TYPE_5;
            break;
        case 1: // = 1
        default:
		    singleSfType = PHY_SF_TYPE_1;
            break;      
    } 
    
	
	if(intfParamInfos.intfAdjParaFlag == 1)
    {
        if(intfParamInfos.idxOfIntfAdj != 0)
        {
            u8 measPeriod = 1<<(intfParamInfos.idxOfIntfAdj); 
			
			if(    ((supf % measPeriod) == (measPeriod-1)) 
				|| ((intfParamInfos.numOfDectPerSupFrm == 0) && ((supf % 4) != 0))
				|| ((intfParamInfos.numOfDectPerSupFrm == 1) && (supf & 1)) )
			{
                 return 0;
			}

            if(    (intfParamInfos.numOfDectPerSupFrm > 5) 
                || ((intfParamInfos.occuSubFrmNum != 1) && (intfParamInfos.occuSubFrmNum != 2) && (intfParamInfos.occuSubFrmNum != 4)))
            {
                plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
                return 0;
            }


#if 1
            if(1 == is_mea_sf(supf, rfi, sfi, intfParamInfos.occuSubFrmNum * numOfDectPerSupFrm[intfParamInfos.numOfDectPerSupFrm]))
            {
                if(updFlag)
                {
                    ptr->action = meaAct[cnt++ % intfParamInfos.occuSubFrmNum];
                }
                else
                {
                    ptr->action = meaAct[cnt % intfParamInfos.occuSubFrmNum];
                }
                ptr->sfType = singleSfType;
                return 1;
            }


#else

			switch(intfParamInfos.numOfDectPerSupFrm)
	        {
	            case 0:   //1/4
				case 1:   //1/2
				case 2:   //1
				    switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
                            if(1 == is_mea_sf(supf, rfi, sfi, 1))
                            {
                                ptr->action = meaAct[0];
                                flag = 1;
                            }
							break;
						case 2:
							if(1 == is_mea_sf(supf, rfi, sfi, 2))
							{
                                ptr->action = (cnt++ == 0)? meaAct[0] : meaAct[1];
                                flag = 1;
							}
						    break;
						case 4:
							if(1 == is_mea_sf(supf, rfi, sfi, 4))
							{
                                ptr->action = meaAct[cnt++ % 4];
                                flag = 1;
							}
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
					
				    break;

			    case 3:  //2
			        switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							if(1 == is_mea_sf(supf, rfi, sfi, 2))
							{
                                ptr->action = meaAct[0];
                                flag = 1;
							}
							break;
						case 2:
							if(1 == is_mea_sf(supf, rfi, sfi, 4))
							{
                                ptr->action = meaAct[cnt++ % 2];
                                flag = 1;
							}
						    break;
						case 4:
							if(1 == is_mea_sf(supf, rfi, sfi, 8))
							{
                                ptr->action = meaAct[cnt++ % 4];
                                flag = 1;
							}
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
			        break;

				case 4:  //4
					switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							if(1 == is_mea_sf(supf, rfi, sfi, 4))
							{
                                ptr->action = meaAct[0];
                                flag = 1;
							}
							break;
						case 2:
							if(1 == is_mea_sf(supf, rfi, sfi, 8))
							{
                                ptr->action = meaAct[cnt++ % 2];
                                flag = 1;
							}
						    break;
						case 4:
							if(1 == is_mea_sf(supf, rfi, sfi, 16))
							{
                                ptr->action = meaAct[cnt++ % 4];
							}
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm:%d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
			        break;
				case 5:  //8
					switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							if(1 == is_mea_sf(supf, rfi, sfi, 8))
							{
                                ptr->action = meaAct[0];
                                flag = 0;
							}

							break;
						case 2:
							if(1 == is_mea_sf(supf, rfi, sfi, 16))
							{
                                ptr->action = meaAct[cnt++ % 2];
                                flag = 1;
							}

						    break;
						case 4:
							if(1 == is_mea_sf(supf, rfi, sfi, 32))
							{
                                ptr->action = meaAct[cnt++ % 4];
                                flag = 1;
							}
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
					break;
				
				default:
					plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
				    break;						
	        }  
#endif

        }  

    }

    return 0;

}




static u8 nw_get_sf_type(u16 supf, u8 rfi, u8 sfi, u8 *lastflag)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 gapType = get_local_node_infos()->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;  //1st
    u8 lastSfType = PHY_SF_TYPE_2;   //last
	u8 midSfType = PHY_SF_TYPE_8;    //middle
	u8 singleSfType = PHY_SF_TYPE_1;
    u16 nextSupfIdx = 0;
	u8 nextRfIdx = 0;
	u8 nextSfIdx = 0;
	u8 lastFlag = *lastflag;
	u8 nextFlag = 0;
    sf_schdl_t sfSchdl={0};


    switch(gapType)
    {
        case 2:  //2 
            lastSfType = PHY_SF_TYPE_4;
			singleSfType = PHY_SF_TYPE_3;
            break;
        case 3:  // = 6 
            lastSfType = PHY_SF_TYPE_6;
			singleSfType = PHY_SF_TYPE_5;
            break;
        case 1: // = 1
        default:
            lastSfType = PHY_SF_TYPE_2;
		    singleSfType = PHY_SF_TYPE_1;
            break;      
    }  
	

    if(sfSchdlPtr[rfi][sfi].fixFlag == 1)
	{
		*lastflag = 1;
		return sfSchdlPtr[rfi][sfi].sfType;
	}
    

#if 1
        if(default_nw_type == NW_STAR)
        {
            if(sf[rfi][sfi] == 1)
            {
                *lastflag = 1;
                return singleSfType;
                
            }
        }
#endif

    nextFlag = 0;

#if 0
    if(sfi == 0)
    {
		lastRfIdx = (rfi - 1 + 32) % 32;
		lastSfIdx = 9;
    }
	else
	{
		lastRfIdx = rfi;  
		lastSfIdx = sfi - 1;
	}
#endif


	if(sfi == 9)
	{
        nextRfIdx = (rfi + 1) % 32;
		nextSfIdx = 0;
        nextSupfIdx = (nextRfIdx == 0)? (supf+1) : supf;
	}
	else
	{
        nextRfIdx = rfi;
		nextSfIdx = sfi + 1;
        nextSupfIdx = supf;
	}

	if(sfSchdlPtr[nextRfIdx][nextSfIdx].fixFlag == 1)
	{
        nextFlag = 1;
	}

    if(1 == nw_get_m_sf(nextSupfIdx, nextRfIdx, nextSfIdx, &sfSchdl, 0)) 
	{
        nextFlag = 1;
	}
		

	if(    (sf[rfi][sfi] != sf[nextRfIdx][nextSfIdx]) 
        || (   (sf[rfi][sfi] == sf[nextRfIdx][nextSfIdx]) 
            && (sfSchdlPtr[rfi][sfi].nodeId != sfSchdlPtr[nextRfIdx][nextSfIdx].nodeId)))
	{
        nextFlag = 1;
	}


#if 1
    if(default_nw_type == NW_STAR)
    {
        if(sf[nextRfIdx][nextSfIdx] == 1)
        {
            nextFlag = 1;
        }
    }
#endif



	if(lastFlag == 1) 
	{
        if(nextFlag == 1)
        {
            sfSchdl.sfType = singleSfType;
        }
		else
		{
            sfSchdl.sfType = firstSfType;
			*lastflag = 0;
		}
	}
	else
	{
        if(nextFlag == 1)
        {
            sfSchdl.sfType = lastSfType;
			*lastflag = 1;
			
        }
		else
		{
            sfSchdl.sfType = midSfType;
		}
	}		

    return sfSchdl.sfType;

}

#endif


#ifndef RAND_M_SF_ALLOC
#define SF1_USED_DATA_CHAN
//#define SF1_USED_TX_DATA
//#define SF1_USED_TX_BEACON
/**
 ****************************************************************************************
 * @brief Assigned every sf type.
 *
 * @param[in] non.
 *
 ****************************************************************************************
 */
static void nw_calc_sf_type_d2d_and_star_with_interfer(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 i, j;
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;  //1st
    u8 lastSfType = PHY_SF_TYPE_2;   //last
	u8 midSfType = PHY_SF_TYPE_8;    //middle
	u8 singleSfType = PHY_SF_TYPE_1;
	u8 lastRfIdx = 0;
	u8 lastSfIdx = 0;
	u8 nextRfIdx = 0;
	u8 nextSfIdx = 0;

    

    switch(gapType)
    {
        case 2:  //2 
            lastSfType = PHY_SF_TYPE_4;
			singleSfType = PHY_SF_TYPE_3;
            break;
        case 3:  // = 6 
            lastSfType = PHY_SF_TYPE_6;
			singleSfType = PHY_SF_TYPE_5;
            break;
        case 1: // = 1
        default:
            lastSfType = PHY_SF_TYPE_2;
		    singleSfType = PHY_SF_TYPE_1;
            break;      
    }  
	
#ifdef SF1_USED_DATA_CHAN

    for(j = 0; j<32; j++)
    {
        if(default_nw_type == NW_D2D)
        {		
	        if(((j & 1) == 0) || (j == 1))
	        {
				sfSchdlPtr[j][0].sfType = PHY_SF_TYPE_1;
				sfSchdlPtr[j][1].sfType = singleSfType;

				if(sf[j][2] == sf[j][3])
				{
		            sfSchdlPtr[j][2].sfType = firstSfType;
				}
		        else
		        {
				    sfSchdlPtr[j][2].sfType = singleSfType;
		        }
	        }
			else
			{

				sfSchdlPtr[j][0].sfType = (sf[j][0] == sf[j][1])? firstSfType : singleSfType;
				if(sf[j][0] == sf[j][1])
				{
				    sfSchdlPtr[j][1].sfType = (sf[j][1] == sf[j][2])? midSfType : lastSfType;
				}
				else
				{
	                sfSchdlPtr[j][1].sfType = (sf[j][1] == sf[j][2])? firstSfType : singleSfType;
				}
				
				if(sf[j][1] == sf[j][2])
				{
		            sfSchdlPtr[j][2].sfType = (sf[j][3] == sf[j][2])? midSfType : lastSfType;
				}
		        else
		        {
				    sfSchdlPtr[j][2].sfType = (sf[j][3] == sf[j][2])? firstSfType : singleSfType;
		        }
				
			}
    	}
		else
		{
	        if(((j & 1) == 0) || (((j >> 1) + 2) <= sf[j][0]))
	        {
				sfSchdlPtr[j][0].sfType = firstSfType;
				sfSchdlPtr[j][1].sfType = lastSfType;

                if(sf[j][2] == 1)
                {
                    sfSchdlPtr[j][2].sfType = singleSfType;
                }
                else
                {
    				if(sf[j][2] == sf[j][3])
    				{
    		            sfSchdlPtr[j][2].sfType = firstSfType;
    				}
    		        else
    		        {
    				    sfSchdlPtr[j][2].sfType = singleSfType;
    		        }
                }
	        }
			else
			{
                for(i = 0; i < 3; i++)
                {
                    if(sf[j][i] == 1)
                    {
                        sfSchdlPtr[j][i].sfType = singleSfType;
                        continue;
                    }
                    else
                    {
                        if(i == 0)
                        {
                            sfSchdlPtr[j][i].sfType = (sf[j][i] == sf[j][i+1])? firstSfType : singleSfType;
                        }
                        else
                        {
                            if(sf[j][i-1] == sf[j][i])
                            {
                                sfSchdlPtr[j][i].sfType = (sf[j][i] == sf[j][i+1])? midSfType : lastSfType;
                            }
                            else
                            {
                                sfSchdlPtr[j][i].sfType = (sf[j][i] == sf[j][i+1])? firstSfType : singleSfType;
                            }
                        }
                        
                    }
                }
            }
		}
		
		sfSchdlPtr[j][8].sfType = singleSfType;
		sfSchdlPtr[j][9].sfType = singleSfType;

        if(default_nw_type == NW_D2D)
        {
            if(sf[j][6] == sf[j][7])  
            {
                sfSchdlPtr[j][7].sfType = lastSfType;
            }
            else
            {
                sfSchdlPtr[j][7].sfType = singleSfType; 
            }
        }
        else
        {
            if(sf[j][7] == 1)
            {
                sfSchdlPtr[j][7].sfType = singleSfType; 
            }
            else
            {
                if(sf[j][6] == sf[j][7])  
                {
                    sfSchdlPtr[j][7].sfType = lastSfType;
                }
                else
                {
                    sfSchdlPtr[j][7].sfType = singleSfType; 
                }
            }
        }

        for(i = 3; i<7; i++)
        {
            if(i == 0)
            {
				lastRfIdx = (j - 1 + 32) % 32;
				lastSfIdx = 9;
            }
			else
			{
				lastRfIdx = j;
				lastSfIdx = i - 1;
			}

			if(i == 9)
			{
                nextRfIdx = (j + 1) % 32;
				nextSfIdx = 0;
			}
			else
			{
                nextRfIdx = j;
				nextSfIdx = i + 1;
			}

            if(default_nw_type == NW_STAR)
            {
                if(sf[j][i] == 1)
                {
                    sfSchdlPtr[j][i].sfType = singleSfType;
                    continue;
                }
            }

			if(sf[lastRfIdx][lastSfIdx] == sf[j][i])
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = midSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = lastSfType;
				}
			}
			else
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = firstSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = singleSfType;
				}
			}
        }
    }
	
#elif defined( SF1_USED_TX_DATA  )  

    for(j = 0; j<32; j++)
    {

        if(((j & 1) == 0) || (j == 1))
        {
			sfSchdlPtr[j][0].sfType = firstSfType;
			sfSchdlPtr[j][1].sfType = lastSfType;


			if(sf[j][3] == sf[j][2])
			{
	            sfSchdlPtr[j][2].sfType = firstSfType;
			}
	        else
	        {
			    sfSchdlPtr[j][2].sfType = singleSfType;
	        }
        }
		else
		{

			sfSchdlPtr[j][0].sfType = (sf[j][0] == sf[j][1])? firstSfType : singleSfType;
			if(sf[j][0] == sf[j][1])
			{
			    sfSchdlPtr[j][1].sfType = (sf[j][1] == sf[j][2])? midSfType : lastSfType;
			}
			else
			{
                sfSchdlPtr[j][1].sfType = (sf[j][1] == sf[j][2])? firstSfType : singleSfType;
			}
			
			if(sf[j][1] == sf[j][2])
			{
	            sfSchdlPtr[j][2].sfType = (sf[j][3] == sf[j][2])? midSfType : lastSfType;
			}
	        else
	        {
			    sfSchdlPtr[j][2].sfType = (sf[j][3] == sf[j][2])? firstSfType : singleSfType;
	        }
			
		}
		
		sfSchdlPtr[j][8].sfType = singleSfType;
		sfSchdlPtr[j][9].sfType = singleSfType;
		
		if(sf[j][6] == sf[j][7])
		{
            sfSchdlPtr[j][7].sfType = lastSfType;
		}
		else
		{
            sfSchdlPtr[j][7].sfType = singleSfType;           
		}
		
    }

	for(j = 0; j<32; j++)
	{
        for(i = 3; i<7; i++)
        {
            if(i == 0)
            {
				lastRfIdx = (j - 1 + 32) % 32;
				lastSfIdx = 9;
            }
			else
			{
				lastRfIdx = j;
				lastSfIdx = i - 1;
			}

			if(i == 9)
			{
                nextRfIdx = (j + 1) % 32;
				nextSfIdx = 0;
			}
			else
			{
                nextRfIdx = j;
				nextSfIdx = i + 1;
			}

			if(sf[lastRfIdx][lastSfIdx] == sf[j][i])
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = midSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = lastSfType;
				}
			}
			else
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = firstSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = singleSfType;
				}
			}
        }
	}

#elif defined(SF1_USED_TX_BEACON)  //sf0 and sf1 only tx broadcast
    for(j = 0; j<32; j++)
    {
        sfSchdlPtr[j][0].sfType = firstSfType;
		sfSchdlPtr[j][1].sfType = lastSfType;
		sfSchdlPtr[j][8].sfType = singleSfType;
		sfSchdlPtr[j][9].sfType = singleSfType;

		if(sf[j][3] == sf[j][2])
		{
            sfSchdlPtr[j][2].sfType = firstSfType;
		}
        else
        {
		    sfSchdlPtr[j][2].sfType = singleSfType;
        }
		

		if(sf[j][6] == sf[j][7])
		{
            sfSchdlPtr[j][7].sfType = lastSfType;
		}
		else
		{
            sfSchdlPtr[j][7].sfType = singleSfType;           
		}
		
    }

	for(j = 0; j<32; j++)
	{
        for(i = 3; i<7; i++)
        {
            if(i == 0)
            {
				lastRfIdx = (j - 1 + 32) % 32;
				lastSfIdx = 9;
            }
			else
			{
				lastRfIdx = j;
				lastSfIdx = i - 1;
			}

			if(i == 9)
			{
                nextRfIdx = (j + 1) % 32;
				nextSfIdx = 0;
			}
			else
			{
                nextRfIdx = j;
				nextSfIdx = i + 1;
			}

			if(sf[lastRfIdx][lastSfIdx] == sf[j][i])
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = midSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = lastSfType;
				}
			}
			else
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = firstSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = singleSfType;
				}
			}
        }
	}
#else
	for(j = 0; j<32; j++)
	{
        for(i = 0; i<10; i++)
        {
            if(i == 0)
            {
				lastRfIdx = (j - 1 + 32) % 32;
				lastSfIdx = 9;
            }
			else
			{
				lastRfIdx = j;
				lastSfIdx = i - 1;
			}

			if(i == 9)
			{
                nextRfIdx = (j + 1) % 32;
				nextSfIdx = 0;
			}
			else
			{
                nextRfIdx = j;
				nextSfIdx = i + 1;
			}

			if(sf[lastRfIdx][lastSfIdx] == sf[j][i])
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = midSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = lastSfType;
				}
			}
			else
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = firstSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = singleSfType;
				}
			}

        }
	}
#endif
}


static void nw_assigned_interfer_meas_sf(void)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
	
	if(intfParamInfos.intfAdjParaFlag == 1)
    {
        /* idxOfIntfAdj=0 is used to indicate turn off interfer measurement. */
		if(intfParamInfos.idxOfIntfAdj != 0)
        {
			switch(intfParamInfos.numOfDectPerSupFrm)
	        {
	            case 0:   //1/4
				case 1:   //1/2
				case 2:   //1
				    switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							#ifndef FIX_SF01_ALLC
	                        sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							#endif
							break;
						case 2:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
						    break;
						case 4:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
							sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS3;  
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
					
				    break;

			    case 3:  //2
			        switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS0;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS0;
							#endif
							break;
						case 2:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
						    sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS1;
						    break;
						case 4:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
							sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[7][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[7][9].action = SF_INTF_MEAS3;  
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
			        break;

				case 4:  //4
					switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS0;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS0;
							#endif
						    sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS0;
							break;
						case 2:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
							sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS1;  
							sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[7][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[7][9].action = SF_INTF_MEAS1;  
						    break;
						case 4:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
							sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[7][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[7][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[27][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[27][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[11][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[11][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[19][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[19][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[3][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[3][9].action = SF_INTF_MEAS3; 
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm:%d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
			        break;
				case 5:  //8
					switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS0; 
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS0;
							#endif
							sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS0;  
							sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[23][9].action = SF_INTF_MEAS0;
							sfSchdlPtr[7][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[7][9].action = SF_INTF_MEAS0; 						
							break;
						case 2:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
							sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS1;  
							sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[7][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[7][9].action = SF_INTF_MEAS1;  
							sfSchdlPtr[27][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[27][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[11][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[11][9].action = SF_INTF_MEAS1;  
							sfSchdlPtr[19][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[19][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[3][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[3][9].action = SF_INTF_MEAS1; 						
						    break;
						case 4:
							#ifndef FIX_SF01_ALLC
							sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
							#else
							sfSchdlPtr[31][0].action = SF_INTF_MEAS0;
							sfSchdlPtr[31][1].action = SF_INTF_MEAS1;
							#endif
							sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[15][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[7][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[7][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[27][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[27][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[11][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[11][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[19][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[19][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[3][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[3][9].action = SF_INTF_MEAS3; 
							sfSchdlPtr[29][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[29][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[13][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[13][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[21][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[21][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[5][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[5][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[25][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[25][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[9][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[9][9].action = SF_INTF_MEAS3;  
							sfSchdlPtr[17][8].action = SF_INTF_MEAS0;
							sfSchdlPtr[17][9].action = SF_INTF_MEAS1;
							sfSchdlPtr[1][8].action = SF_INTF_MEAS2;
							sfSchdlPtr[1][9].action = SF_INTF_MEAS3; 	
							break;
						default:
						    plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
						    break;
				    }
					break;
				
				default:
					plLog(ERR, "intf meas config is error, numOfDectPerSupFrm: %d, occuSubFrmNum :%d \n",intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
				    break;						
	        }  
        }  

        /* recalc num of tx sf*/
        plLog(ERR, "intf config: intfAdjParaFlag:%d, idxOfIntfAdj:%d, numOfDectPerSupFrm:%d, occuSubFrmNum:%d \n",intfParamInfos.intfAdjParaFlag,intfParamInfos.idxOfIntfAdj,intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);
		if(get_own_node_id() == 1)
		{
		    nw_calc_alloc_tx_sf_num_with_interfer();
		}
    }
}

#endif

static void nw_calc_sf_type_mesh_d2d(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 i, j;
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;  //1st
    u8 lastSfType = PHY_SF_TYPE_2;   //last
	u8 midSfType = PHY_SF_TYPE_8;    //middle
	u8 singleSfType = PHY_SF_TYPE_1;
	u8 lastRfIdx = 0;
	u8 lastSfIdx = 0;
	u8 nextRfIdx = 0;
	u8 nextSfIdx = 0;

    

    switch(gapType)
    {
        case 2:  //2 
            lastSfType = PHY_SF_TYPE_4;
			singleSfType = PHY_SF_TYPE_3;
            break;
        case 3:  // = 6 
            lastSfType = PHY_SF_TYPE_6;
			singleSfType = PHY_SF_TYPE_5;
            break;
        case 1: // = 1
        default:
            lastSfType = PHY_SF_TYPE_2;
		    singleSfType = PHY_SF_TYPE_1;
            break;      
    }  

#if 1
	for(j = 0; j<32; j++)
	{
		for(i = 0; i<10; i++)
        {
            if(i == 0)
            {
				lastRfIdx = (j - 1 + 32) % 32;
				lastSfIdx = 9;
            }
			else
			{
				lastRfIdx = j;
				lastSfIdx = i - 1;
			}

			if(i == 9)
			{
                nextRfIdx = (j + 1) % 32;
				nextSfIdx = 0;
			}
			else
			{
                nextRfIdx = j;
				nextSfIdx = i + 1;
			}

			if(sf[lastRfIdx][lastSfIdx] == sf[j][i])
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = midSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = lastSfType;
				}
			}
			else
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = firstSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = singleSfType;
				}
			}
        }
	}

	sfSchdlPtr[0][0].sfType = firstSfType;
	sfSchdlPtr[1][0].sfType = firstSfType;
	if(sf[0][8] == sf[0][9])
	{
	    sfSchdlPtr[0][9].sfType = lastSfType;
	}
    else
    {
        sfSchdlPtr[0][9].sfType = singleSfType;
    }

	if(sf[31][8] == sf[31][9])
	{
	    sfSchdlPtr[31][9].sfType = lastSfType;
	}
    else
    {
        sfSchdlPtr[31][9].sfType = singleSfType;
    }
	
#else
	for(j = 0; j<32; j++)
	{
        for(i = 0; i<10; i++)
        {
            if(i == 0)
            {
				lastRfIdx = (j - 1 + 32) % 32;
				lastSfIdx = 9;
            }
			else
			{
				lastRfIdx = j;
				lastSfIdx = i - 1;
			}

			if(i == 9)
			{
                nextRfIdx = (j + 1) % 32;
				nextSfIdx = 0;
			}
			else
			{
                nextRfIdx = j;
				nextSfIdx = i + 1;
			}

			if(sf[lastRfIdx][lastSfIdx] == sf[j][i])
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = midSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = lastSfType;
				}
			}
			else
			{
                if(sf[nextRfIdx][nextSfIdx] == sf[j][i])
                {
                    sfSchdlPtr[j][i].sfType = firstSfType;
                }
				else
				{
                    sfSchdlPtr[j][i].sfType = singleSfType;
				}
			}

        }
	}
#endif
}


/**
 ****************************************************************************************
 * @brief Calculate allocated number of tx sf in every region.
 *
 * @param[in] regionNum     The number of schedule region.
 *
 ****************************************************************************************
 */
static void nw_alloc_sf_action_and_type_mesh_d2d(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 myNodeId = get_own_node_id();
    u8 i, j;

    for (j = 0; j < 32; j++)
    {
        /*! go through every sf in current rf */    
        /*! When sf0 and sf1 is self. */
        if (sf[j][0] == myNodeId) 
        {
            /*! When be 1st sf0 and sf1 of self, sf is used to tx beacon. */
            if(j < myNodeId)
            {
                sfSchdlPtr[j][0].action = SF_TX_BEACON_SF0;   //tx beacon with pss(sf0)               
                sfSchdlPtr[j][0].nodeId = 0x3f;  //0x3f
                sfSchdlPtr[j][0].mcs = getMaxMcsSnr(0,0); //?? Need to fix based on beacon size.
                sfSchdlPtr[j][1].action = SF_TX_BEACON_SF1;   //tx beacon(sf1)                   
                sfSchdlPtr[j][1].nodeId = 0x3f;  //0x3f
                sfSchdlPtr[j][1].mcs = getMaxMcsSnr(0,0); //?? Need to fix based on beacon size.
            }
            /*! When be not 1st, sf0 and sf1 are both used to tx data. */
            else
            {
                sfSchdlPtr[j][0].action = SF_TX_DATA;   //tx data
                sfSchdlPtr[j][0].nodeId = ((myNodeId == 1)? 2 : 1);  //To be confirmed when tx sf is scheduled.
                //sfSchdlPtr[j][0].mcs = 0; //Need to fix based on beacon size.
                if(sf[j][1] == myNodeId)
                {
                    sfSchdlPtr[j][1].action = SF_TX_DATA;   //tx data
                    sfSchdlPtr[j][1].nodeId = ((myNodeId == 1)? 2 : 1);  //To be confirmed when tx sf is scheduled.
                    //sfSchdlPtr[j][1].mcs = 0; //Need to fix based on beacon size.
                }
				else
				{
                    sfSchdlPtr[j][1].action = SF_RX_DATA;   //tx data
                    sfSchdlPtr[j][1].nodeId = sf[j][1];  //To be confirmed when tx sf is scheduled.
                    //sfSchdlPtr[j][1].mcs = 0; //Need to fix based on beacon size.                    
				}
            }
        }
        else
        {
            /*! Other nodes txs beacon. */
            if (j < sf[j][0]) 
            {
                sfSchdlPtr[j][0].action = SF_DETECT_PSS;   //rx beacon                    
                sfSchdlPtr[j][1].action = SF_NO_ACTION;   //rx data(rx beacon sf1)                   
                sfSchdlPtr[j][0].nodeId = sf[j][0];  
                sfSchdlPtr[j][1].nodeId = sf[j][0];  
            }
            else
            { 
                sfSchdlPtr[j][0].action = SF_RX_DATA;   
                sfSchdlPtr[j][0].nodeId = sf[j][0];  
                if(sf[j][1] == myNodeId)
                {
                    sfSchdlPtr[j][1].action = SF_TX_DATA;   //rx data 
                    sfSchdlPtr[j][1].nodeId = ((myNodeId == 1)? 2 : 1);
                }
				else
				{
                    sfSchdlPtr[j][1].action = SF_RX_DATA; 
					sfSchdlPtr[j][1].nodeId = sf[j][1];
				}
            }
        }

        /*! sf from 2 to 9 are data sfs. */
        for (i = 2; i < 10; i++)
        {
            /*! it is own tx data sf */
            if (sf[j][i] == myNodeId)
            {
                sfSchdlPtr[j][i].action = SF_TX_DATA;   //tx data
                sfSchdlPtr[j][i].nodeId = ((myNodeId == 1)? 2 : 1);  //To be confirmed when tx sf is scheduled.
                //sfSchdlPtr[j][i].mcs = 0;   //To be decided before sf schedule.
                //sfSchdlPtr[j][i+1].action = SF_TX_DATA;   //tx data
                //sfSchdlPtr[j][i+1].nodeId = ((myNodeId == 1)? 2 : 1);  //To be confirmed when tx sf is scheduled.
                //sfSchdlPtr[j][i+1].mcs = 0; //Need to fix based on beacon size.
            }
            /*! it is tx data sf of other node */
            else
            {
                sfSchdlPtr[j][i].action = SF_RX_DATA;   //rx data
                sfSchdlPtr[j][i].nodeId = sf[j][i];  //node who tx data.                    
                //sfSchdlPtr[j][i].mcs = 0; //do not Need.
                //sfSchdlPtr[j][i+1].action = SF_RX_DATA;   //rx data
                //sfSchdlPtr[j][i+1].nodeId = sf[j][i];  //node who tx data.
                //sfSchdlPtr[j][i+1].mcs = 0; //do not need.                   
            }
        }
    }

	nw_calc_sf_type_mesh_d2d();

}



/**
 ****************************************************************************************
 * @brief Calculate allocated number of tx sf in every region.
 *
 * @param[in] regionNum     The number of schedule region.
 *
 ****************************************************************************************
 */
void nw_alloc_sf_action_d2d_and_star_with_interfer(void)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u8 myNodeId = get_own_node_id();
    u8 i, j;

    for (j = 0; j < 32; j++)
    {
        /*! go through every sf in current rf */    
        /*! When sf0 and sf1 is self. */
        if (sf[j][0] == myNodeId) 
        {
            /* centra node */
			if(myNodeId == 1)   
            {
                sfSchdlPtr[j][0].action = SF_TX_BEACON_SF0;   //tx beacon with pss(sf0)               
                sfSchdlPtr[j][0].nodeId = 0x3f;  //0x3f
                sfSchdlPtr[j][0].mcs = getMaxMcsSnr(0,0); //?? Need to fix based on beacon size.
                sfSchdlPtr[j][1].action = SF_TX_BEACON_SF1;   //tx beacon(sf1)                   
                sfSchdlPtr[j][1].nodeId = 0x3f;  
                sfSchdlPtr[j][1].mcs = getMaxMcsSnr(0,0); //?? Need to fix based on beacon size.
            }
			else
			{
                #ifdef FIX_SF01_ALLC
                sfSchdlPtr[j][0].action = SF_TX_BEACON_SF0;   //tx beacon with pss(sf0)               
                sfSchdlPtr[j][0].nodeId = 0x3f; //1;  //0x3f
                sfSchdlPtr[j][0].mcs = getMaxMcsSnr(0,1); //?? Need to fix based on beacon size.
                sfSchdlPtr[j][1].action = SF_TX_BEACON_SF1;   //tx beacon(sf1)                   
                sfSchdlPtr[j][1].nodeId = 0x3f; //1;  
                sfSchdlPtr[j][1].mcs = getMaxMcsSnr(0,1); //?? Need to fix based on beacon size.
				#else
			    /*! When be 1st sf0 and sf1 of self, sf is used to tx beacon. */
	            if(((j >> 1) + 2) <= myNodeId) 
	            {
	                sfSchdlPtr[j][0].action = SF_TX_BEACON_SF0;   //tx beacon with pss(sf0)               
	                sfSchdlPtr[j][0].nodeId = 0x3f; //1;  //0x3f
	                sfSchdlPtr[j][0].mcs = getMaxMcsSnr(0,1); //?? Need to fix based on beacon size.
	                sfSchdlPtr[j][1].action = SF_TX_BEACON_SF1;   //tx beacon(sf1)                   
                    sfSchdlPtr[j][1].nodeId = 0x3f; //1;
	                sfSchdlPtr[j][1].mcs = getMaxMcsSnr(0,1); //?? Need to fix based on beacon size.
	            }             
	            /*! When be not 1st, sf0 and sf1 are both used to tx data. */
	            else
	            {
	                sfSchdlPtr[j][0].action = SF_TX_DATA;   //tx data
	                sfSchdlPtr[j][0].nodeId = 1;  //To be confirmed when tx sf is scheduled.
	                sfSchdlPtr[j][0].mcs = getMaxMcsSnr(1,1); //Need to fix based on beacon size.
	                if(sf[j][1] == myNodeId)
	                {
	                    sfSchdlPtr[j][1].action = SF_TX_DATA;   
	                    sfSchdlPtr[j][1].nodeId = 1;   
	                    sfSchdlPtr[j][1].mcs = getMaxMcsSnr(1,1);
	                }
					else
					{
                        if(default_nw_type == NW_D2D)
                        {
						    sfSchdlPtr[j][1].action = SF_RX_DATA;   //tx data	                        
                        }
						else
						{
                            sfSchdlPtr[j][1].action = (sf[j][1] == 1)? SF_RX_DATA : SF_RX_NO_ACTION;
						}
	                    sfSchdlPtr[j][1].nodeId = sf[j][1];   //To be confirmed when tx sf is scheduled.
	                    sfSchdlPtr[j][1].mcs = getMaxMcsSnr(1,1); //Need to fix based on beacon size.
					}
	            }
				#endif
			}
        }
        else
        {
            /*! Other nodes txs beacon. */
			if(sf[j][0] == 1)
		    {
                sfSchdlPtr[j][0].action = SF_RX_BEACON;
				sfSchdlPtr[j][1].action = SF_RX_BEACON;				
				sfSchdlPtr[j][0].nodeId = sf[j][0];  
                sfSchdlPtr[j][1].nodeId = sf[j][1]; 
		    }
            else if(1 == myNodeId)
            {
                #ifdef FIX_SF01_ALLC
				sfSchdlPtr[j][0].action = SF_DETECT_PSS;   //rx data                    
                sfSchdlPtr[j][1].action = SF_RX_NO_ACTION;   //rx data 
                sfSchdlPtr[j][0].nodeId = sf[j][0];  
                sfSchdlPtr[j][1].nodeId = sf[j][1]; 
				#else
				if(((j >> 1) + 2) <= sf[j][0])
                {
				    sfSchdlPtr[j][0].action = SF_DETECT_PSS;   //rx data                    
                    sfSchdlPtr[j][1].action = SF_RX_NO_ACTION;   //rx data   
                    sfSchdlPtr[j][0].nodeId = sf[j][0];  
                    sfSchdlPtr[j][1].nodeId = sf[j][1]; 
                }
				else
				{
				    sfSchdlPtr[j][0].action = SF_RX_DATA;   //rx data                    
					sfSchdlPtr[j][0].nodeId = sf[j][0];  
             
				    if(sf[j][1] == myNodeId)
				    {
				        sfSchdlPtr[j][1].action = SF_TX_DATA; 
                        if(default_nw_type == NW_D2D)
                        {
						    sfSchdlPtr[j][1].nodeId = 2;
                        }
                        else
                        {
                            sfSchdlPtr[j][1].nodeId = 0xff;
                        }
				    }
					else
					{
                        sfSchdlPtr[j][1].action = SF_RX_DATA;
						sfSchdlPtr[j][1].nodeId = sf[j][1] ;
					}
				}
				#endif
            }
			else
            { 
				if(((j >> 1) + 2) <= sf[j][0])
                {
				    sfSchdlPtr[j][0].action = SF_RX_NO_ACTION;   //rx data                    
                    sfSchdlPtr[j][1].action = SF_RX_NO_ACTION;   //rx data   
                    sfSchdlPtr[j][0].nodeId = sf[j][0];  
                    sfSchdlPtr[j][1].nodeId = sf[j][1]; 
                }
				else
				{
					sfSchdlPtr[j][0].action = SF_RX_NO_ACTION;   //rx data                 
	                sfSchdlPtr[j][0].nodeId = sf[j][0];  //nodeId who txs beacon or data.

					if(sf[j][1] == myNodeId)
					{
	                    sfSchdlPtr[j][1].action = SF_TX_DATA;
						sfSchdlPtr[j][1].nodeId = 1;
					}
					else
					{
	                    if(default_nw_type == NW_D2D)
	                    {
                            sfSchdlPtr[j][1].action = SF_RX_DATA;
							sfSchdlPtr[j][1].nodeId = sf[j][1];
	                    }
						else
						{
	                        sfSchdlPtr[j][1].action = SF_RX_NO_ACTION;
							sfSchdlPtr[j][1].nodeId = sf[j][1];
						}
					}      
				}

            }
            sfSchdlPtr[j][0].mcs = getMaxMcsSnr(0,1); 
			sfSchdlPtr[j][1].mcs = getMaxMcsSnr(0,1); 
        }

        /*! sf from 2 to 9 are data sfs. */
        for (i = 2; i < 10; i++)
        {
            /*! it is own tx data sf */
            if (sf[j][i] == myNodeId)
            {
                if(myNodeId != 1)
                {
					sfSchdlPtr[j][i].action = SF_TX_DATA;   //tx data
	                sfSchdlPtr[j][i].nodeId = 1;  //it is provisionally assigned to centra or ?
	                sfSchdlPtr[j][i].mcs = getMaxMcsSnr(1,1); //Need to fix based on beacon size.

					//sfSchdlPtr[j][i+1].action = SF_TX_DATA;   //tx data
	                //sfSchdlPtr[j][i+1].nodeId = 1;   //To centra.
	                //sfSchdlPtr[j][i+1].mcs = getMaxMcsSnr(1,1); //Need to fix based on beacon size.
                }
				else
				{
					sfSchdlPtr[j][i].action = SF_TX_DATA;   //tx data
					//sfSchdlPtr[j][i+1].action = SF_TX_DATA;   //tx data
					
					if(default_nw_type == NW_D2D)  //for only txing dmrs
					{
						//sfSchdlPtr[j][i+1].nodeId = 2;   //To centra.
						sfSchdlPtr[j][i].nodeId = 2;  //it is provisionally assigned to centra or ?
					}
					else
					{
						sfSchdlPtr[j][i].nodeId = 0xff;  //it is provisionally assigned to centra or ?
						//sfSchdlPtr[j][i+1].nodeId = 0xff;   //To centra.
					}
	                
	                sfSchdlPtr[j][i].mcs = getMaxMcsSnr(1,1); //Need to fix based on beacon size.
	                //sfSchdlPtr[j][i+1].mcs = getMaxMcsSnr(1,1); //Need to fix based on beacon size.
				}
            }
			else
			{
                if((1 == myNodeId) || (sf[j][i] == 1))
                {
	                sfSchdlPtr[j][i].action = SF_RX_DATA;   //rx data
	                sfSchdlPtr[j][i].nodeId = sf[j][i];  //node who tx data.                    
	                sfSchdlPtr[j][i].mcs = getMaxMcsSnr(1,0); //do not Need.
	                //sfSchdlPtr[j][i+1].action = SF_RX_DATA;   //rx data
	                //sfSchdlPtr[j][i+1].nodeId = sf[j][i];  //node who tx data.
	                //sfSchdlPtr[j][i+1].mcs = getMaxMcsSnr(1,0); //do not need. 
                }
				else
				{
	                sfSchdlPtr[j][i].action = SF_RX_NO_ACTION;   //rx data
	                sfSchdlPtr[j][i].nodeId = sf[j][i];  //node who tx data.                    
	                sfSchdlPtr[j][i].mcs = getMaxMcsSnr(1,0); //do not Need.
	                //sfSchdlPtr[j][i+1].action = SF_RX_NO_ACTION;   //rx data
	                //sfSchdlPtr[j][i+1].nodeId = sf[j][i];  //node who tx data.
	                //sfSchdlPtr[j][i+1].mcs = getMaxMcsSnr(1,0); //do not need. 
				}
			}
        }
    }

    //assigned sf type
#ifndef RAND_M_SF_ALLOC
    nw_calc_sf_type_d2d_and_star_with_interfer();
    nw_assigned_interfer_meas_sf();
#else

    nw_calc_sf_type_d2d_and_star_with_interfer_init();
#endif

	if(myNodeId == 1)
	{
	    nw_calc_alloc_tx_sf_num_with_interfer();
	}
}





/*
 * EXPORTED FUNCTION DEFINITIONS
 ****************************************************************************************
 */
#if 0
static void line_swap(u8 first, u8 second)
{
    u8 i, tmp;
	if((first > 32) || (second >32))
		return;

	for(i=2; i<10; i++)
	{
        tmp = sf[first][i];
		sf[first][i] = sf[second][i];
		sf[second][i] = tmp;
	}	
}
#endif

#define SF1_USED_TO_DATA
/**
 ****************************************************************************************
 * @brief To generate static sf assigned tables for every radio frame and subframe.
 *
 * @param[in] max_num     The maximum number of nodes that the network can accommodate. 
 *
 ****************************************************************************************
 */
void nw_sf_schdl_table_calc(u8 max_num) 
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 i;
    u8 rf = 0;  //radio sf
    u8 tmp = 0;
	
#ifndef  SF1_USED_TO_DATA	
	u32 count = 0;
	u8 flag = 0;
#endif

    memset(&sf[0][0], 0, 320);
    memset(&(get_local_node_infos()->sfAssignMap[0][0]), 0, sizeof(get_local_node_infos()->sfAssignMap));
    surSf = 0;

    /*! max node num = 2*/

	if(default_nw_type == NW_D2D)
	{
#ifdef PRINT_RESULT
		for(default_d2d_sf_config=0; default_d2d_sf_config<12;default_d2d_sf_config++){
#endif
		switch(default_d2d_sf_config)
		{
			case D2D_CONFIG_1 :
				max_num = 3;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif
				for (rf = 0;rf < 32;rf++)
		        {
					sf[rf][0] = (rf % max_num + 1);;  //sf0 of node for beacon

					for (i = 1;i < 5;i++)
					{
                        tmp = ((sf[rf][0]+max_num-i+1) % max_num) + 1; 
						sf[rf][i*2] = (tmp == 3)? 1 : tmp;       //1st column, sf2-3
		                sf[rf][i*2+1] = sf[rf][i*2]; 		
					}

					sf[rf][0] = (rf % 2 + 1);  //sf0 of node for beacon
		            sf[rf][1] = sf[rf][0];  //sf1

#ifdef PRINT_RESULT
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);

		            //plLog(TRC, "Rf[%d]: sf = ", rf);
		            //for (i = 0;i < 10;i++)
		            //{
		                //plLog(TRC, "%d, ", sf[rf][i]);
		            //}
		            //plLog(TRC, " \r\n");
#endif
		        }				
			    break;
				
            case D2D_CONFIG_2 :
				max_num = 5;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				
			    for (rf = 0;rf < 32;rf++)
		        {
                    sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon

					for (i = 1;i < 5;i++)
					{
                        tmp = ((sf[rf][0]+max_num-i+1) % max_num) + 1;
						sf[rf][i*2] = (tmp > 2)? 1 : tmp;      //1st column, sf2-3
		                sf[rf][i*2+1] = sf[rf][i*2];		
					}

					sf[rf][0] = (rf % 2 + 1);  //sf0 of node for beacon
		            sf[rf][1] = sf[rf][0];  //sf1
		        }				

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
                
			    break;
				
			case D2D_CONFIG_3 :
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif

                memset(&sf[0][0], 1, 320);

				for(rf = 0; rf < 32; rf++)
                {
                    if(rf % 2 == 1)
                    {
					    sf[rf][0] = 2;
						sf[rf][1] = 2;
                    }
					
					for(i = 2; i < 10; i++)
                    {
                        if((rf*8 + i + 7) % 9 == 0)
                        {
                            sf[rf][i] = 2;
                        }
                    }
                }


#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif	

			    break;
				
            case D2D_CONFIG_4 :

#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 1, 320);

				for(rf = 0; rf < 32; rf++)
                {
                    if(rf % 2 == 1)
                    {
					    sf[rf][0] = 2;
						sf[rf][1] = 2;
                    }
					
					for(i = 2; i < 10; i++)
                    {
                        if((rf*8 + i + 10) % 11 == 0)
                        {
                            sf[rf][i] = 2;
                            sfSchdlPtr[rf][i].fixFlag = 1;
                        }
                    }
                }

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif	

			    break;
				
			case D2D_CONFIG_5 :
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif		

                max_num = 3;
				for (rf = 0;rf < 32;rf++)
		        {
                    sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon

					for (i = 1;i < 5;i++)
					{
                        tmp = ((sf[rf][0]+max_num-i+1) % max_num) + 1;
						sf[rf][i*2] = (tmp > 2)? 2 : tmp;      //1st column, sf2-3
		                sf[rf][i*2+1] = sf[rf][i*2];		
					}

					sf[rf][0] = (rf % 2 + 1);  //sf0 of node for beacon
		            sf[rf][1] = sf[rf][0];  //sf1
		        }	

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
				
            case D2D_CONFIG_6 :
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif			

                memset(&sf[0][0], 2, 320);

				for(rf = 0; rf < 32; rf++)
                {
                    if(rf % 2 == 0)
                    {
					    sf[rf][0] = 1;
						sf[rf][1] = 1;
                    }
					
					for(i = 1; i < 5; i++)
                    {
                        if((rf*4 + i) % 5 == 0)
                        {
                            sf[rf][2*i] = 1;
							sf[rf][2*i + 1] = 1;
                        }
                    }
                }

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
				
			case D2D_CONFIG_7 :
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 2, 320);

				for(rf = 0; rf < 32; rf++)
                {
                    if(rf % 2 == 0)
                    {
					    sf[rf][0] = 1;
						sf[rf][1] = 1;
                    }
					
					for(i = 2; i < 10; i++)
                    {
                        if((rf*8 + i + 8) % 9 == 0)
                        {
                            sf[rf][i] = 1;
                        }
                    }
                }

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif	
			    break;
				
		    case D2D_CONFIG_8 : 
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 2, 320);

				for(rf = 0; rf < 32; rf++)
                {
                    if(rf % 2 == 0)
                    {
					    sf[rf][0] = 1;
						sf[rf][1] = 1;
                    }
					
					for(i = 2; i < 10; i++)
                    {
                        if((rf*8 + i + 10) % 11 == 0)
                        {
                            sf[rf][i] = 1;
                            sfSchdlPtr[rf][i].fixFlag = 1;
                        }
                    }
                }

#ifdef PRINT_RESULT
                for(rf =0;rf<32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif			
						
			    break;

            case D2D_CONFIG_9 :            
                
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 2, 320);
#ifdef  SF1_USED_TO_DATA   ////sf1 is used to data tx.              
                for (rf = 0; rf < 32; rf++)
                {
                    if (rf % 2 == 0)
                    {
                        sf[rf][0] = 1;
                        sf[rf][1] = 1;
                    }
                }

                sf[14][9] = 1;
                sf[30][9] = 1;
                sfSchdlPtr[14][9].fixFlag = 1;
                sfSchdlPtr[30][9].fixFlag = 1;

#else
				for(rf = 0; rf < 32; rf++)
                {
                    if(rf % 2 == 0)
                    {
					    sf[rf][0] = 1;
						sf[rf][1] = 1;
                    }
					
					for(i = 2; i < 10; i++)
                    {
                        if((rf*8 + i + 2) % 17 == 0)
                        {
                            sf[rf][i] = 1;
                        }
                    }
                }
                sf[0][6] = 1;
#endif

#ifdef PRINT_RESULT
                for(rf =0;rf<32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
			    break;

            case D2D_CONFIG_10 :
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 2, 320);

				for(rf = 0; rf < 32; rf++)
                {
                    if(rf % 2 == 0)
                    {
					    sf[rf][0] = 1;
						sf[rf][1] = 1;
                    }
					
					for(i = 0; i < 8; i++)
                    {
                        if((rf*8 + i) % 21 == 0)
                        {
                            sf[rf][i+2] = 1;
                            sfSchdlPtr[rf][i+2].fixFlag = 1;
                        }
                    }
                }
                //sf[0][6] = 1;

#ifdef PRINT_RESULT
                for(rf =0;rf<32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
			    break;

            case D2D_CONFIG_11 :
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 1, 320);

#ifndef  SF1_USED_TO_DATA    ////sf1 is used to data tx. 
                count = 0;
                flag = 0;

                for (rf = 0; rf < 32; rf++)
                {
                    for (i = 0; i < 10; i++)
                    {
                        if ((((rf % 2) == 0) || (rf == 1)) && (i < 2))
                        {
                            if (i == 1)
                            {
                                count++;
                                if ((rf == 1) && (count % 17 == 0))
                                {
                                    flag = 1;
                                    count = 0;
                                }
                                else if ((rf % 2 == 0) && (count % 17 == 0))
                                {
                                    count = 0;
                                }
                            }
                            continue;
                            }

                        if (flag)
                        {
                            sf[rf][i] = 2;
                            sfSchdlPtr[rf][i].fixFlag = 1;
                            count++;
                            flag = 0;
                        }
                        else if ((++count % 17) == 0)
                        {
                            sf[rf][i] = 2;
                            sfSchdlPtr[rf][i].fixFlag = 1;
                            count = 0;
                        }
                    }
                }
                sf[1][0] = 2;
				sf[1][1] = 2;
#else
				for(rf = 2; rf < 32; rf++)
                {
				    if((rf & 1) == 1)		
				    {
                        sf[rf][0] = 2;
                        sfSchdlPtr[rf][0].fixFlag = 1;
     			    }
                }
                sf[1][0] = 2;
				sf[1][1] = 2;
				sf[1][2] = 2;
                sfSchdlPtr[1][2].fixFlag = 1;
#endif

#ifdef PRINT_RESULT
                for(rf =0;rf<32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
			    break;
				
			case D2D_CONFIG_0 :
			default:
			    max_num = 2;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif			
			    for (rf = 0;rf < 32;rf++)
		        {                    
					sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
		            sf[rf][1] = sf[rf][0];  //sf1

					for (i = 1;i < 5;i++)
					{
						sf[rf][i*2] = ((sf[rf][0]+max_num-i+1) % max_num) + 1;       //1st column, sf2-3
		                sf[rf][i*2+1] = sf[rf][i*2];		
					}
                }

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
		}
#ifdef PRINT_RESULT		
		}
#endif

        nw_alloc_sf_action_d2d_and_star_with_interfer();

        data_sf_stat();

		upd_sf_stat_anti();

		plLog(INF,"Data Sf statistics: Node 1 : %lu, Node 2: %lu. \r\n", sfNums[0], sfNums[1]);
		return;
	}

	if(default_nw_type == NW_STAR)
	{
        u8 maxN = 0;
#ifdef PRINT_RESULT
		for(default_star_sf_config=0; default_star_sf_config<5;default_star_sf_config++){
#endif
		switch(default_star_sf_config)
		{
			case STAR_CONFIG_1 :
				max_num++;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"max_num:%d, default_star_sf_config: %d \n",(max_num-1), default_star_sf_config);
#endif	
			    for (rf = 0;rf < 32;rf++)
		        {
		            sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
		            
					for (i = 1;i < 5;i++)
					{
                        tmp = ((sf[rf][0]+max_num-i+1) % max_num) + 1;
						sf[rf][i*2] = (tmp == max_num)? 1 : tmp;
						sf[rf][i*2+1] = sf[rf][i*2];		
					}

                    if(rf & 0x1)
                    {
						sf[rf][0] = ((rf>>1) % (max_num-2) + 2);
						sf[rf][1] = sf[rf][0];
                    }
					else
					{
                        sf[rf][0] = 1;
						sf[rf][1] = 1;
					}
		        }	

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
				
            case STAR_CONFIG_2 :   
				maxN = max_num;
				max_num = max_num*2 -1;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"max_num:%d, default_star_sf_config: %d \n",maxN, default_star_sf_config);
#endif	
			    for (rf = 0;rf < 32;rf++)
		        {
		            sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
		            
					for (i = 1;i < 5;i++)
					{
                        tmp = ((sf[rf][0]+max_num-i+1) % max_num) + 1;
						sf[rf][i*2] = (tmp > maxN)? (tmp - maxN + 1) : tmp;
						sf[rf][i*2+1] = sf[rf][i*2];		
					}

                    if(rf & 0x1)
                    {
						sf[rf][0] = ((rf>>1) % (((max_num + 1) >>1 ) - 1) + 2);
						sf[rf][1] = sf[rf][0];
                    }
					else
					{
                        sf[rf][0] = 1;
						sf[rf][1] = 1;
					}
		        }	

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
			    break;				

			case STAR_CONFIG_3 :				
				maxN = max_num;
				max_num = max_num*4 -3;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"max_num:%d, default_star_sf_config: %d \n",maxN, default_star_sf_config);
#endif	
			    for (rf = 0;rf < 32;rf++)
		        {
		            sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
		            
					for (i = 1;i < 5;i++)
					{
                        tmp = ((sf[rf][0]+max_num-i+1) % max_num) + 1;
						if(tmp > (maxN * 3 - 2))
						{
                            tmp -= (3 * maxN - 3);  
						}
						else if(tmp > (maxN * 2 - 1))
						{
                            tmp -= (2 * maxN - 2);
						}
						else if(tmp > maxN)
						{
                            tmp -= (maxN - 1);
						}
						sf[rf][i*2] = tmp;
						sf[rf][i*2+1] = tmp;		
					}

                    if(rf & 0x1)
                    {
						sf[rf][0] = ((rf>>1) % (((max_num + 3) >> 2) - 1) + 2);
						sf[rf][1] = sf[rf][0];
                    }
					else
					{
                        sf[rf][0] = 1;
						sf[rf][1] = 1;
					}
		        }	

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
            case STAR_CONFIG_4 :
				maxN = max_num;
				max_num = max_num*8 - 7;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"max_num:%d, default_star_sf_config: %d \n",maxN, default_star_sf_config);
#endif	
			    for (rf = 0;rf < 32;rf++)
		        {
		            sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
		            
					for (i = 1;i < 5;i++)
					{
                        tmp = ((sf[rf][0]+max_num-i+1) % max_num) + 1;
						if(tmp > (maxN * 7 - 6))
						{
                            tmp -= (7 * maxN - 7);  
						}
						else if(tmp > (maxN * 6 - 5))
						{
                            tmp -= (6 * maxN - 6);
						}
						else if(tmp > (maxN * 5 - 4))
						{
                            tmp -= (5 * maxN - 5);
						}
                        else if(tmp > (maxN * 4 - 3))
                        {
                            tmp -= (4 * maxN - 4);
                        }
						else if(tmp > (maxN * 3 - 2))
						{
                            tmp -= (3 * maxN - 3);
						}
						else if(tmp > (maxN * 2 -1))
						{
                            tmp -= (2 * maxN - 2);
						}
						else if(tmp > maxN)
						{
                            tmp -= (maxN - 1);
						}
						
						sf[rf][i*2] = tmp;
						sf[rf][i*2+1] = tmp;		
					}

                    if(rf & 0x1)
                    {
						sf[rf][0] = ((rf>>1) % (maxN - 1) + 2);
						sf[rf][1] = sf[rf][0];
                    }
					else
					{
                        sf[rf][0] = 1;
						sf[rf][1] = 1;
					}
		        }

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
			case STAR_CONFIG_0 :
			default:
#ifdef PRINT_RESULT
                plLog(TRC,"max_num:%d, default_star_sf_config: %d \n",max_num, default_star_sf_config);
#endif	
			    for (rf = 0;rf < 32;rf++)
		        {
		            sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
		            
					for (i = 1;i < 5;i++)
					{
						sf[rf][i*2] = ((sf[rf][0]+max_num-i+1) % max_num) + 1;       //1st column, sf2-3
		                sf[rf][i*2+1] = sf[rf][i*2];		
					}

                    if(rf & 0x1)
                    {
						sf[rf][0] = ((rf>>1) % (max_num-1) + 2);
						sf[rf][1] = sf[rf][0];
                    }
					else
					{
                        sf[rf][0] = 1;
						sf[rf][1] = 1;
					}
		        }	

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
		}
#ifdef PRINT_RESULT
		}
#endif

        nw_alloc_sf_action_d2d_and_star_with_interfer();

        data_sf_stat();

		upd_sf_stat_anti();

		plLog(INF,"Data Sf statistics: Node 1 : %lu, Node 2: %lu. \r\n", sfNums[0], sfNums[1]);
		return;
	}

	
//////////////////////////////////////////////////////////////////////////////////
	if(default_nw_type == NW_MESH_D2D)
	{
#ifdef PRINT_RESULT
		for(default_d2d_sf_config=0; default_d2d_sf_config<11;default_d2d_sf_config++){
#endif
		switch(default_d2d_sf_config)
		{
			case D2D_CONFIG_1 :
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif

                memset(&sf[0][0], 1, 320);

                for (rf = 0;rf < 32;rf++)
                {
                    for (i = 0;i < 5;i++)
                    {
                        if (((rf * 5 + i + 1) % 3) == 0)
                        {
                            sf[rf][2*i] = 2;
							sf[rf][2*i+1] = 2;
                        }
                    }
                }
                  

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
                
			    break;
				
            case D2D_CONFIG_2 :				
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 1, 320);

                for (rf = 1;rf < 32;rf++)
                {
                    for (i = 0;i < 5;i++)
                    {
                        if (((rf * 5 + i + 4) % 5) == 0)
                        {
                            sf[rf][2*i] = 2;
							sf[rf][2*i+1] = 2;
                        }
                    }
                }
                sf[1][0] = 2;
                sf[1][1] = 2;
                sf[31][9] = 2;

#ifdef PRINT_RESULT
                for(rf=0;rf<32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
				
			case D2D_CONFIG_3 :
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				

                memset(&sf[0][0], 1, 320);

                for (rf = 2;rf < 32;rf++)
                {
                    for (i = 0;i < 5; i++)
                    {
                        if (((rf * 5 + i + 8) % 9) == 0)
                        {
                            sf[rf][2*i] = 2;
							sf[rf][2*i+1] = 2;
                        }
                    }
                }

                sf[1][0] = 2;
                sf[1][1] = 2;
                sf[0][7] = 2;


#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
			    break;
				
            case D2D_CONFIG_4 :
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				


                memset(&sf[0][0], 1, 320);

                for (rf = 1;rf < 32;rf++)
                {
                    for (i = 0;i < 10;i++)
                    {
                        if (((rf * 10 + i + 1) % 11) == 0)
                        {
                            sf[rf][i] = 2;
                        }
                    }
                }

                sf[1][1] = 2;
                sf[1][2] = 2;


#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
                
			    break;
				
			case D2D_CONFIG_5 :

#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif	

                memset(&sf[0][0], 2, 320);

                for (rf = 0;rf < 32;rf++)
                {
                    for (i = 0;i < 5;i++)
                    {
                        if (((rf * 5 + i) % 3) == 0)
                        {
                            sf[rf][2*i] = 1;
							sf[rf][2*i+1] = 1;
                        }
                    }
                }

                sf[0][0] = 1;
                sf[0][1] = 1;


#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
				
            case D2D_CONFIG_6 :

#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif		

                memset(&sf[0][0], 2, 320);

                for (rf = 2;rf < 32;rf++)
                {
                    for (i = 0;i < 5;i++)
                    {
                        if (((rf * 5 + i) % 5) == 0)
                        {
                            sf[rf][2*i] = 1;
							sf[rf][2*i+1] = 1;
                        }
                    }
                }

                sf[0][0] = 1;
                sf[0][1] = 1;
                sf[0][8] = 1;
                sf[0][9] = 1;


#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif				
                
			    break;
				
			case D2D_CONFIG_7 :

#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif	

                memset(&sf[0][0], 2, 320);

                for (rf = 2;rf < 32;rf++)
                {
                    for (i = 0;i < 5; i++)
                    {
                        if (((rf * 5 + i + 8) % 9) == 0)
                        {
                            sf[rf][2*i] = 1;
							sf[rf][2*i+1] = 1;
                        }
                    }
                }

                sf[0][0] = 1;
                sf[0][1] = 1;
                sf[0][9] = 1;
                sf[30][8] = 1;
                sf[30][9] = 2;
                sf[31][7] = 1;

#ifdef PRINT_RESULT
                for (rf = 0;rf < 32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif					
                
			    break;
				
		    case D2D_CONFIG_8 : 
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif	

                memset(&sf[0][0], 2, 320);

                for (rf = 2;rf < 32;rf++)
                {
                    for (i = 0;i < 10;i++)
                    {
                        if (((rf * 10 + i + 8) % 11) == 0)
                        {
                            sf[rf][i] = 1;
                        }
                    }
                }

                sf[0][0] = 1;
                sf[0][1] = 1;
                sf[0][4] = 1;
                sf[1][4] = 1;
			

#ifdef PRINT_RESULT
                for(rf =0;rf<32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif				
                
			    break;

            case D2D_CONFIG_9:
				
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				
                memset(&sf[0][0], 2, 320);

                for (rf = 2;rf < 32;rf++)
                {
                    for (i = 0;i < 10;i++)
                    {
                        if (((rf * 10 + i + 14) % 17) == 0)
                        {
                            sf[rf][i] = 1;
                        }
                    }
                }

                sf[0][0] = 1;
                sf[0][1] = 1;
                sf[0][7] = 1;

				
#ifdef PRINT_RESULT
                for(rf = 0; rf<32; rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

                break;

            case D2D_CONFIG_10:

#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif				
                memset(&sf[0][0], 2, 320);

                for (rf = 2; rf < 32; rf++)
                {
                    for (i = 0;i < 10;i++)
                    {
                        if ((rf * 10 + i + 1) % 21 == 0)
                        {
                            sf[rf][i] = 1;
                        }
                    }
                }
                sf[0][0] = 1;
                sf[0][1] = 1;

#ifdef PRINT_RESULT
                for(rf =0;rf<32;rf++)
                {
		            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
		                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
		                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif
			    break;
				
			case D2D_CONFIG_0 :
			default:
			    max_num = 2;
#ifdef PRINT_RESULT
                plLog(TRC,"\r\n");
                plLog(TRC,"default_d2d_sf_config: %d \n",default_d2d_sf_config);
#endif			
			    for (rf = 0;rf < 32;rf++)
		        {                    
					sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
		            sf[rf][1] = sf[rf][0];  //sf1

					for (i = 1;i < 5;i++)
					{
						sf[rf][i*2] = ((sf[rf][0]+max_num-i+1) % max_num) + 1;       //1st column, sf2-3
		                sf[rf][i*2+1] = sf[rf][i*2];		
					}
		        }
				
#ifdef PRINT_RESULT
                for (rf = 0; rf < 32; rf++)
                {
                    plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                        rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                        sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
                }
#endif

			    break;
		}
#ifdef PRINT_RESULT		
		}
#endif

        nw_alloc_sf_action_and_type_mesh_d2d();

		data_sf_stat();

		plLog(INF,"Data Sf statistics: Node 1 : %lu, Node 2: %lu. \r\n", sfNums[0], sfNums[1]);
		return;
	}	
///////////////////////////////////////////////////////////////////////////////////////


	

    if((max_num > 1) && (max_num < 17))
    {
        for (rf = 0;rf < 32;rf++)
        {
            sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
            sf[rf][1] = (rf % max_num + 1);  //sf1

            for (i = 1;i < 5;i++)
            {
                sf[rf][i*2] = ((sf[rf][0]+max_num-i+1) % max_num) + 1;       //1st column, sf2-3
                sf[rf][i*2+1] = ((sf[rf][0]+max_num-i+1) % max_num) + 1;        
            }

            if (max_num == 3)
            {
                sf[rf][8] = sf[rf][0];
                sf[rf][9] = sf[rf][1];
            }
#ifdef PRINT_RESULT
            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);

            //plLog(TRC, "Rf[%d]: sf = ", rf);
            //for (i = 0;i < 10;i++)
            //{
                //plLog(TRC, "%d, ", sf[rf][i]);
            //}
            //plLog(TRC, " \r\n");
#endif
        }
    }
    /*! max node num >= 17 */
    /*! Start with max node num = 17, sf allocation unit is 2 subframes. 
    To discretization of nodes as much as possible, and keeping fair.  */
    else if((max_num > 16) && (max_num < 33))
    {
        for (rf = 0;rf < 32;rf++)
        {
            sf[rf][0] = (rf % max_num + 1);  //sf0 of node for beacon
            sf[rf][1] = (rf % max_num + 1);  //sf1
            
            for (i = 2;i < 4;i++)
            {
                sf[rf][i] = (rf + max_num - 13) % max_num + 1;       //1st column, sf2-3
                sf[rf][i + 2] = (rf + max_num - 9) % max_num + 1;    //2nd column, sf4-5
                sf[rf][i + 4] = (rf + max_num - 5) % max_num + 1;    //3rd column, sf6-7
                sf[rf][i + 6] = (rf + max_num - 1) % max_num + 1;    //4th column, sf8-9
            }

#ifdef PRINT_RESULT
            plLog(TRC, "Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
                rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
                sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);

            //plLog(TRC, "Rf[%d]: sf = ", rf);
            //for (i = 0;i < 10;i++)
            //{
                //plLog(TRC, "%d, ", sf[rf][i]);
            //}
            //plLog(TRC, " \r\n");
#endif
        }
    }
    else
    {
        plLog(FATAL,"max user num:%d is larger than 32, ERROR! \n",max_num);
    }

    /*! initilize usage table of every sf.*/
    nw_calc_alloc_tx_sf_num();

#ifdef DYNAMIC_DATA_SLOT
    nw_dynamic_slot_table_init();
    nw_dynamic_slot_update_from_static();
    nw_dynamic_slot_apply_to_sfassignmap();
#endif

    /*! Calculate statically byte number table in a allocation units, 2 sfs.*/
    //nw_calc_byte_num_in_2sf(); 
    nw_calc_byte_num_in_2sf_base_mcs();

	data_sf_stat();

	plLog(INF,"Data Sf statistics: Node 1 : %lu, Node 2: %lu. \r\n", sfNums[0], sfNums[1]);
	
    nw_sf_schdl_init_flag = 1;
}


#endif  //STATIC_SF_ALLOC

/**
 ****************************************************************************************
 * @brief Handle TX_NW_DATA_BYTE_DEMAND_REQ message that is from txMac, and update local 
 * band Demand Infos in node_infos_base.
 *
 * @param[in] msgbody     Body of TX_NW_DATA_BYTE_DEMAND_REQ msg.
 *
 ****************************************************************************************
 */
void nw_data_demand_req_hdl(TX_NW_DATA_BYTE_DEMAND_MSG_S * msgbody)
{
    TX_NW_DATA_BYTE_DEMAND_MSG_S* ptr = msgbody;
    bandDemandInfos_t* demandPtr0 = &(get_local_node_infos()->dataSfDemand[0]);
    bandDemandInfos_t* demandPtr = NULL;
    //byte_request_t *reqPtr = &ptr->byteReqPtr[0];
    byte_request_t* reqPtr = ptr->byteReqPtr;
 
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 nodeNum = (u8)ptr->dstNodeNum;
    u8 nodeId = 0,i = 0;
    //u32 status = 0;
    
    if (reqPtr == TX_NULL)
    {
        plLog(ERR, "TX_NW_DATA_BYTE_DEMAND_MSG_S is NULL! \r\n");
        return;
    }
    if ((nodeNum == 0) || (nodeNum > (max_node_cnt-1)))
    {
        //status = osalBlockPutApi(reqPtr,__func__,__LINE__);
        //if(status != TX_SUCCESS)
        //{
            //plLog(ERR, "To free TX_NW_DATA_BYTE_DEMAND_MSG_S fail! \n");
        //}
        plLog(ERR, "TX_NW_DATA_BYTE_DEMAND_MSG_S nodenum is error! \r\n");
        return;
    }

    for(i=0;i<nodeNum;i++)
    {
        nodeId = reqPtr->dstNodeId;
        demandPtr = demandPtr0 + (nodeId - 1);
        if ((nodeId == 0) || (nodeId > max_node_cnt) || (!(oneHopMap & (1<<(nodeId-1)))))
        {
            plLog(ERR, "nodeId: %d error, in TX_NW_DATA_BYTE_DEMAND_REQ. \r\n",nodeId);
            //continue;
            
        }
        else
        {
            if(reqPtr->type != 2)
            {
                plLog(INF,"FIDBG data_demand: nodeId:%d, req size: %ld \n",nodeId, reqPtr->byteNum);
            }
            /*! 0: incremental, 1: total, 2: status sync (byteNum is ignored) */
            if (reqPtr->type == 0)
            {
                demandPtr->tatalDemandDataByteNum += reqPtr->byteNum;    ///< add this increment num 
            }
            else if(reqPtr->type == 1)
            {
                demandPtr->tatalDemandDataByteNum = reqPtr->byteNum;    ///< update the total num
            }

            /*! ARQ feedback demand is kept in a separate accumulator: it is a
                control-plane need (SF1 control cells), not data bytes.  It must
                never be divided by bytes-per-RU again, otherwise 14 B of
                feedback turns into one whole data RU. */
            demandPtr->tatalArqDemandByteNum += reqPtr->arqByteNum;
            if (demandPtr->tatalArqDemandByteNum > 0xFFFF)
            {
                demandPtr->tatalArqDemandByteNum = 0xFFFF;
            }
            demandPtr->amWinUsed = reqPtr->amWinUsed;
            if (reqPtr->arqByteNum > 0)
            {
                demandPtr->amActive = 1;
                demandPtr->fbHoldCnt = NW_RG_FB_HOLD_PERIODS;
            }

            /*! to record max retx times for prior schedule. */
            demandPtr->has_retx_cnt = (demandPtr->has_retx_cnt > reqPtr->retxNum) ? demandPtr->has_retx_cnt : reqPtr->retxNum;

            /* No AM window + no fresh data/retx in this report: the MAC's
               pending lists are the authoritative backlog.  Clear demand that
               was left behind by a finished service (e.g. a node that was the
               sender in the previous test and is now the receiver) without a
               reboot.  type=2 is the periodic 80 ms status sync. */
            if((reqPtr->amWinUsed == 0) &&
               ((reqPtr->type == 2) ||
                ((reqPtr->byteNum == 0) && (reqPtr->retxNum == 0))))
            {
                u32 oldDemand = demandPtr->tatalDemandDataByteNum;
                demandPtr->tatalDemandDataByteNum = reqPtr->pendingDataBytes;
                demandPtr->has_retx_cnt = 0;
                if(oldDemand != demandPtr->tatalDemandDataByteNum)
                {
                    plLog(INF,"FIDBG demand sync: nodeId:%d, amWin:%u, pending:%lu, oldDemand:%lu, newDemand:%lu \r\n",
                        nodeId, reqPtr->amWinUsed, reqPtr->pendingDataBytes,
                        oldDemand, demandPtr->tatalDemandDataByteNum);
                }
            }

            if(reqPtr->type != 2)
            {
                plLog(INF,"FIDBG data_demand: nodeId:%d,req size:%ld,arq:%d,amWin:%d,retx:%d,pending:%lu,type:%d,totDemandByte:%ld \n",
                    nodeId, reqPtr->byteNum, reqPtr->arqByteNum, reqPtr->amWinUsed, reqPtr->retxNum,
                    reqPtr->pendingDataBytes, reqPtr->type, demandPtr->tatalDemandDataByteNum);
            }

#ifdef DYNAMIC_SF_ALLOC
            {
                u8 mcs = nw_rg_link_alloc_mcs((u8)nodeId);
                u32 byteNumOf1Sf = nw_sf_get_byte_num_of_1sf(mcs);
                u32 ruCnt;
                if (byteNumOf1Sf == 0)
                {
                    byteNumOf1Sf = 1;
                }
                demandPtr->dstNodeId = nodeId;
                ruCnt = (demandPtr->tatalDemandDataByteNum + byteNumOf1Sf - 1) / byteNumOf1Sf;
                demandPtr->totalDemandDataSfNum = (ruCnt > 255) ? 255 : (u8)ruCnt;
            }
#endif
        }
        
        /*! point to next element of request infos. */
        reqPtr++;       
    }

    return;
}
/**
 ****************************************************************************************
 * @brief Schedule and assign tx sfs toward neighbor nodes, based on local data demend infos.
 *        Every super frame is devided into 4 regions. And sfs of next region is assigned
 *        when (rf,sf) is equal with (0,0),(8,0),(16,0) ... (24,0) and updated in sfUsedMap.
 *
 * @param[in] regionIdx      Region of sf scheduler, 0~3. 
 * @param[in] rfNumInRegion  Number of rf in a region. 
 * @param[in] isFirst        whether it is firstly allocation, 1 is first, 0 is other.
 *
 ****************************************************************************************
 */
void nw_tx_rx_sf_schdl_with_interfer(u8 regionIdx, u8 rfNumInReg, u8 isFirst)
{    
    bandDemandInfos_t* demandPtr = &(get_local_node_infos()->dataSfDemand[0]);
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap; 
    sf_schdl_t(*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 bw = get_local_node_infos()->bw;
    u8 prbNum = prbT[bw];
    u8 myNodeId = get_own_node_id();    
    u32 allcTxSfNum = 0;               //number of tx sf, has allocated to local node in this region
    u32 totDemandSfNum = 0;            //total demand number of tx sf for txing data
    u32 byteNumOfSf = 0;
    u8 nodeId = 0;
    //u8 cqi = 0;
    u8 reTxNodeId[MAX_NODE_NUM] = { 0 };
    u8 reTxNodeNum = 0; 
    u8 dstNodeId[MAX_NODE_NUM] = { 0 };
    u8 orderNodeId[MAX_NODE_NUM] = { 0 };
    u8 noReTxNodeNum = 0;
    u8 i, j, rfStIdx,idx;
    u8 reTxNum = 0;
    u32 has_txed_sf_num = 0;
    u8 recIdx = 0;
    u8 cnt = 0;
    u8 tmpCnt = 0;
    u8 reTxSfNum = 0;
    u8 rfEdIdx = 0;


    u8 mcs = 6;
    u8 onlyHarqSchdl = 0; //
    #ifdef NW_HARQ_ENABLE
    harqRetxDemand_t* harqInfosPtr = &(get_local_node_infos()->harqRetxDemand[0]);
    u32 totHarqSfNum = 0;
    u8 harqNodecnt = 0;
    u8 harqOrdedNodeId[MAX_NODE_NUM] = { 0 };
    u8 pduNum = 0;  
    #endif


    /*! check local nodeId error. */
    if ((myNodeId == 0) || (myNodeId != 1))
    {
        plLog(ERR, "Local nodeId is 0 or not centra node. \r\n");
        return;
    }

#if 0
    /*! Firstly, take ctrl signalling sdu into account. */
    if(get_local_node_infos()->ctrlDataTxByte > 0)
    {
        ctrlSchdlFlag = 1;    //need to schedule
        u16 beacon_len = nw_get_length_of_beacon();

        /*! Assign preferentially ctrl signalling txing on beacon sf1 */
		if (   ((u32)(beacon_len + PDU_HEADER_LEN) <= getMaxTbsize(prbNumSf0, sfSchdlPtr[myNodeId-1][0].sfType, getMaxMcsSnr(0,0));
            && ((get_local_node_infos()->ctrlDataTxByte + PDU_HEADER_LEN) <= byteNumOfSf1[getMaxMcsSnr(0,0)]) 
            && (sfSchdlPtr[myNodeId - 1][1].action == SF_TX_BEACON_SF1)) 
        {
            sfSchdlPtr[myNodeId - 1][1].action = SF_TX_CTRL_DATA;   //tx signalling sdu
            ctrlSchdlFlag = 0;   //marked
            get_local_node_infos()->ctrlDataTxByte = 0;  //ctrl sdu must be schedule
        }

        /*! calculate ctrl sf demand, in 2sfs */
        if (ctrlSchdlFlag)
        {
            ctrlSfNum = (((get_local_node_infos()->ctrlDataTxByte + PDU_HEADER_LEN) + (byteNumOf2Sfs[0][getMaxMcsSnr(0,0)] - 1)) / byteNumOf2Sfs[0][getMaxMcsSnr(0,0)]);  //2sfs
            totDemandSfNum += ctrlSfNum;
        }
    }
#endif
    

    /*! default 1st rf in this region */
    rfStIdx = regionIdx * rfNumInReg;      //rfStIdx is from 0th to lastest rf in next region
    rfEdIdx = rfStIdx + rfNumInReg + 1;
    
    /*!Get 2sf number in next region. */ 
    /*! it is the first allocation */
    allcTxSfNum = allocSfNum[regionIdx];  //in 1sf

    /*! not initial allocation */
    if (isFirst == 0)
    { 
        /*! correct the number of tx sf in this allocation, default allocation unit is 2 sfs. */
        for (i = 0;i < 10;i += 2)
        {
            if (sfSchdlPtr[rfStIdx][i].action == SF_TX_DATA)
            {
                allcTxSfNum -= 2;   ///< abstract 2 tx sf that isn't in this region, unit: 1sfs
            }
        }

        /*! rfStIdx is from 1st rf in current region to 1st rf in next region.a rf in advance */
        rfStIdx += 1;    
    }

    /*! correct the number of tx sf in this allocation, default allocation unit is 2 sfs. */
    for (i = 0;i < 10;i += 2)
    {
        //correct tx sf number
        if (sfSchdlPtr[(rfEdIdx -1) % 32][i].action == SF_TX_DATA)
        {
            allcTxSfNum += 2;   ///< add 2 tx sf that is in this region
        }
    }

    if(allcTxSfNum == 0)
        return;
    

    #ifdef NW_HARQ_ENABLE
    //calc harq sf demand
    harqNodecnt = 0;
    for (i = 0;i < max_node_cnt;i++)
    {
        if(harqInfosPtr[i].pduNum > 0)
        {
            dstNodeId[harqNodecnt++] = i+1;
            harqInfosPtr[i].sfNum = harqInfosPtr[i].pduNum;   //one pdu in a sf      
            totHarqSfNum += harqInfosPtr[i].sfNum;
        }
    }

    totDemandSfNum += totHarqSfNum;  //in 1sf

    if(totHarqSfNum > 0)
    {
        tmpCnt = 0;
        while (tmpCnt != harqNodecnt)   ///< do not finish sorting.
        {            
            recIdx = 0;
            pduNum = 0;
            for (i = 0;i < harqNodecnt; i++)
            {
                nodeId = dstNodeId[i];
                
                if (nodeId == 0)  //has been taken
                {
                    continue;
                }
                else
                {
                    /*! first max retx pdu num */
                    if(harqInfosPtr[nodeId-1].pduNum > pduNum)
                    {
                        pduNum = harqInfosPtr[nodeId - 1].pduNum;   
                        recIdx = i;           
                    }
                }
            }
            harqOrdedNodeId[tmpCnt++] = dstNodeId[recIdx];  
            dstNodeId[recIdx] = 0;                       
        }

        
        if(totDemandSfNum >= allcTxSfNum)
        {
            onlyHarqSchdl = 1;
        }

        //memset(&dstNodeId[0], 0, MAX_NODE_NUM);
    }    
    #endif

    
    
    if(onlyHarqSchdl == 0)
    {
        /*! Allocate tx sfs among some destination node in next schedule region. */
        /*! calc tx byte number in a schedule unit(2 sfs), based on reported cqi. */
        for (i = 0;i < max_node_cnt;i++)
        {
            /*! go through all sf demand of neighbor node */
            if ((oneHopMap & (1L << i)) && (demandPtr[i].tatalDemandDataByteNum >0))
            {
                //cqi = get_1_hop_neighbour_infos(i + 1)->cqiN2L;   //get reported cqi of neighbor node (i+1)
                //cqi = (cqi == 0) ? 6 : cqi;  //to avoid 0 in the denominator
       
                /*! Rounding off 2sfs */
                //demandPtr[i].demandSfNum = ((demandPtr[i].tatalDemandDataByteNum + (byteNumOf2Sfs[0][cqi]>>1)) / byteNumOf2Sfs[0][cqi]);   //byte->2 sfs
                /*!round up to an integer */
                mcs = getMaxMcsSnr(1,i+1);
				byteNumOfSf = getMaxTbsize(prbNum, PHY_SF_TYPE_4, mcs, prbNum);  //temply to use PHY_SF_TYPE_4;
                demandPtr[i].demandSfNum = ((demandPtr[i].tatalDemandDataByteNum + (byteNumOfSf - 1)) / byteNumOfSf);   //byte->1 sfs
                totDemandSfNum += demandPtr[i].demandSfNum;   //acculated the total demand of all neighbor node, unit: 1 sfs.

                /*! reset has_txed_sf_cnt in rf0 of every super frame.*/
                if (regionIdx == 0)
                {
                    demandPtr[i].has_txed_sf_cnt = 0;  ///< clear 
                }
                
                /*! separate retx node from others */
                if (demandPtr[i].has_retx_cnt > 0)
                {                
                    reTxNodeId[reTxNodeNum] = i+1;   //record node id
                    reTxSfNum += demandPtr[i].demandSfNum;   //count retx sf demand, in 2sfs
                    reTxNodeNum++;   ///< number of node that needs to retx 
                }
                else
                {
                    dstNodeId[noReTxNodeNum] = i+1;  //record node id
                    noReTxNodeNum++;    ///< number of node that not need to retx.
                }
            }
        }

        /*! sort by retx number firstly and put them on top. */
        if (reTxNodeNum > 0)
        {
            cnt = 0;  ///< reordering sn

            while (cnt != reTxNodeNum)   ///< do not finish sorting.
            {            
                reTxNum = 0;
                recIdx = 0;
                for (i = 0;i < reTxNodeNum;i++)
                {
                    nodeId = reTxNodeId[i];
                    
                    if (nodeId == 0)  //has been taken
                    {
                        continue;
                    }
                    else
                    {
                        /*! find the node with max retx number */
                        if(demandPtr[nodeId-1].has_retx_cnt > reTxNum)
                        {
                            reTxNum = demandPtr[nodeId - 1].has_retx_cnt;   //rec max retx number 
                            recIdx = i;           //record idx of node with max retx number
                        }
                    }
                }
                orderNodeId[cnt++] = reTxNodeId[recIdx];  //fill into orderNodeId
                reTxNodeId[recIdx] = 0;                   //clear the infos in reTxNodeId    
            }
        }

        /*! sort by min sf number that has previously assigned and put firstly them on back of retx. */
        if (noReTxNodeNum > 0)
        {
            tmpCnt = 0;

            while (tmpCnt != noReTxNodeNum)   ///< to end sorting.
            {
                has_txed_sf_num = 255;
                recIdx = 0;
                for (i = 0;i < noReTxNodeNum;i++)
                {
                    nodeId = dstNodeId[i];

                    if (nodeId == 0)  //has been taken
                    {
                        continue;
                    }
                    else
                    {
                        /*! find the node with min sf number that has previously assigned */
                        if (demandPtr[nodeId - 1].has_txed_sf_cnt < has_txed_sf_num)
                        {
                            has_txed_sf_num = demandPtr[nodeId - 1].has_txed_sf_cnt;   //rec min sf number that has previously assigned  
                            recIdx = i;           //record idx of node with max retx number
                        }
                    }
                }
                orderNodeId[cnt++] = dstNodeId[recIdx];  //continuous record
                dstNodeId[recIdx] = 0;  //clear for not repetition
                tmpCnt++;
            }
        }

        /*! check sorting*/
        if (cnt != (reTxNodeNum + noReTxNodeNum))
        {
            plLog(ERR, "There is a error in node sorting. \r\n ");
        }

    }


    plLog(TRC,"start:flag:%u, rf.sf:%u.%u,regionIdx:%u,St-Ed:%u-%u,allcSf:%lu,demandByte:%lu,demandSfNum:%lu,cnt:%u \r\n",
               isFirst, get_local_node_infos()->radioFrame,get_local_node_infos()->subframe,
               regionIdx,rfStIdx,(rfEdIdx-1)%32,(allcTxSfNum*2),demandPtr[1].tatalDemandDataByteNum,(totDemandSfNum*2),cnt);


    recIdx = 0;
    /*! calculate number of tx sf for every destination node */
    /*! 1. if too many sfs, all sf demand,for all dst nodes, are meeted. */
    if (allcTxSfNum >= totDemandSfNum)
    {
        /*! go through every rf in next region and assign specific tx sf to some destination node */
        for (idx = rfStIdx; idx < rfEdIdx; idx++)   //a rf in advance
        {
            i = idx % 32;
            /*! go through every sf in this rf */
            for (j = 0;j < 10;j++)
            {
                /*! it has been allocated to me. */
                if (sfSchdlPtr[i][j].action == SF_TX_DATA)
                {
                    /*! There isn't data needed to tx, though it is allocated to tx data*/
                    if (totDemandSfNum == 0)
                    {
                        sfSchdlPtr[i][j].nodeId = 0xff;  //marked
                    }
                    /*! find the node and assigned tx sf to it. */
                    else
                    {
                        #if 0
					    /*! Schedule preferentially ctrl signalling txing */
                        if (ctrlSfNum)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;   //broadcast id
                            sfSchdlPtr[i][j].mcs = getMaxMcsSnr(0,0);   //qpsk
                            sfSchdlPtr[i][j].action = SF_TX_CTRL_DATA;  //indicate txmac take data from ctrl buffer
                            sfSchdlPtr[i][j + 1].nodeId = 0xff;  //broadcast id
                            sfSchdlPtr[i][j + 1].mcs = getMaxMcsSnr(0,0);  //qpsk
                            sfSchdlPtr[i][j + 1].action = SF_TX_CTRL_DATA;
                            ctrlSfNum--;  //-2sfs
                            totDemandSfNum--;  //-2sfs
                            continue;   //break;
                        }
                        #endif

                        #ifdef NW_HARQ_ENABLE
                        //schedule harq retx
                        if(totHarqSfNum > 0)
                        {
                            /*! find according on node's priority. */
                            for (recIdx = 0;recIdx < harqNodecnt; recIdx++)
                            {
                                /*! update schedule table */
                                if (harqOrdedNodeId[recIdx] != 0)
                                {
                                    sfSchdlPtr[i][j].nodeId = harqOrdedNodeId[recIdx];   //fill into tx destination node
                                    sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1,sfSchdlPtr[i][j].nodeId);

									if(harqInfosPtr[sfSchdlPtr[i][j].nodeId-1].pduNum > 0)
									{
                                        harqInfosPtr[sfSchdlPtr[i][j].nodeId-1].pduNum--;
									}
				
                                    /*! update  */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum > 0)
                                    {
                                        harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum--; //update sf demand -1, unit 1sfs
                                    }

                                    /*! update */
                                    if (totHarqSfNum > 0)
                                    {
                                        totHarqSfNum--;
                                        totDemandSfNum--;
                                    }

                                    /*! if sf demand of this destination node has been meeted, clear node infos. */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum == 0)
                                    {
                                        harqOrdedNodeId[recIdx] = 0;
                                    }

                                    break;  ///< this tx sf has been assigned.
                                }
                            }
                            continue;
                        }
                        #endif

                        

                        /*! find according on node's priority. */
                        for (recIdx = 0;recIdx < cnt; recIdx++)
                        {
                            /*! update schedule table, sfAssignMap, in next region*/
                            if (orderNodeId[recIdx] != 0)
                            {
                                sfSchdlPtr[i][j].nodeId = orderNodeId[recIdx];   //fill into tx destination node
                                sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1, sfSchdlPtr[i][j].nodeId);

                                /*! update sf demand of this neighbor node */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum > 0)
                                {
                                    demandPtr[orderNodeId[recIdx] - 1].demandSfNum--; //update sf demand -1, unit 2sfs
                                }

                                /*! update */
                                if (totDemandSfNum > 0)
                                {
                                    totDemandSfNum--;
                                }

                                /*! if sf demand of this destination node has been meeted, clear node infos. */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum == 0)
                                {
                                    orderNodeId[recIdx] = 0;
                                }

                                break;  ///< this tx sf has been assigned.
                            }
                        }

                        /*! it is no action, though it is allocated to tx data*/
                        if (recIdx >= cnt)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;
                        }
                    }              
                }
            }
        }
    }
    /*! Method 2: for more fairness */
    else  
    {
        recIdx = 0;
        
        /*! go through every rf in next region and assign specific tx sf to some destination node */
        for (idx = rfStIdx; idx < rfEdIdx; idx++)   //a rf in advance
        {
            i = idx % 32;
            /*! go through every sf in this rf */
            for (j = 0;j < 10; j++)
            {
                /*! it has been allocated to me. */
                if (sfSchdlPtr[i][j].action == SF_TX_DATA)
                {
                    /*! There isn't data needed to tx, though it is allocated to tx data*/
                    if (totDemandSfNum == 0)
                    {
                        sfSchdlPtr[i][j].nodeId = 0xff;  //marked
                    }
                    /*! find the node and assigned tx sf to it. */
                    else
                    {
                        #if 0
					    /*! Schedule preferentially ctrl signalling txing */
                        if (ctrlSfNum > 0)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;   //broadcast id
                            sfSchdlPtr[i][j].mcs = getMaxMcsSnr(0,0);   //qpsk
                            sfSchdlPtr[i][j].action = SF_TX_CTRL_DATA;  //indicate txmac take data from ctrl buffer
                            sfSchdlPtr[i][j + 1].nodeId = 0xff;  //broadcast id
                            sfSchdlPtr[i][j + 1].mcs = getMaxMcsSnr(0,0);  //qpsk
                            sfSchdlPtr[i][j + 1].action = SF_TX_CTRL_DATA;
                            ctrlSfNum--;  //up
                            totDemandSfNum--;  //up
                            continue;
                        }
						#endif
                        

                        #ifdef NW_HARQ_ENABLE
                        //schedule harq retx
                        if(totHarqSfNum > 0)
                        {
                            /*! find according on node's priority. */
                            tmpCnt = 0;
                            while(tmpCnt < harqNodecnt)
                            {
                                /*! update schedule table */
                                if (harqOrdedNodeId[recIdx] != 0)
                                {
                                    sfSchdlPtr[i][j].nodeId = harqOrdedNodeId[recIdx];   //fill into tx destination node
                                    sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1, sfSchdlPtr[i][j].nodeId);

                                    /*! update  */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum > 0)
                                    {
                                        harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum--; //update sf demand -1, unit 2sfs
                                    }

                                    /*! update */
                                    totHarqSfNum--;
                                    totDemandSfNum--;                                   

                                    /*! if sf demand of this destination node has been meeted, clear node infos. */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum == 0)
                                    {
                                        harqOrdedNodeId[recIdx] = 0;
                                    }

                                    recIdx++;
                                    recIdx = recIdx % harqNodecnt;  //Next allocation starts from next demand node
                                    break;  ///< this tx sf has been assigned.
                                }
                                recIdx++;
                                recIdx = recIdx % harqNodecnt;
                                tmpCnt++;                               
                            }
                            
                            if(totHarqSfNum == 0)
                            {
                                recIdx = 0;
                            }                           
                            continue;
                        }
                        #endif
                        
                        tmpCnt = 0;
                        
                        /*! find according on node's priority. */
                        while(tmpCnt < cnt)
                        {
                            /*! update schedule table, sfAssignMap, in next region*/
                            if (orderNodeId[recIdx] != 0)
                            {
                                sfSchdlPtr[i][j].nodeId = orderNodeId[recIdx];   //fill into tx destination node
                                sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1, sfSchdlPtr[i][j].nodeId);

                                /*! avoid it is a negative */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum > 0)
                                {
                                    demandPtr[orderNodeId[recIdx] - 1].demandSfNum -= 1; //update sf demand -1
                                }                            

                                /*! avoid negative */
                                if (totDemandSfNum > 0)
                                {
                                    totDemandSfNum--;  //update
                                }                            

                                /*! if sf demand of this destination node has been meeted, clear node infos. */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum == 0)
                                {
                                    orderNodeId[recIdx] = 0;
                                }
                                recIdx++;
                                recIdx = recIdx % cnt;  //Next allocation starts from next demand node
                                break;  ///< this tx sf has been assigned.
                            }
                            recIdx++;
                            recIdx = recIdx % cnt;   //find next node
                            tmpCnt++;   
                        }

                        /*! it is no action, though it is allocated to tx data*/
                        if (tmpCnt >= cnt)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;

                        }
                    }
                }
            }
        }
    }
    {
        rfStIdx = regionIdx * rfNumInReg;
        rfEdIdx = (rfStIdx + rfNumInReg) % 32;
        plLog(TRC,"result in rf[%d]-action-nodeId: [0]:%u-%u,[2]:%u-%u,[4]:%u-%u,[6]:%u-%u,[8]:%u-%u;  rf[%d]: [0]:%u-%u,[2]:%u-%u,[4]:%u-%u,[6]:%u-%u,[8]:%u-%u \n",
                  rfStIdx,
                  sfSchdlPtr[rfStIdx][0].action,sfSchdlPtr[rfStIdx][0].nodeId,
                  sfSchdlPtr[rfStIdx][2].action,sfSchdlPtr[rfStIdx][2].nodeId,
                  sfSchdlPtr[rfStIdx][4].action,sfSchdlPtr[rfStIdx][4].nodeId,
                  sfSchdlPtr[rfStIdx][6].action,sfSchdlPtr[rfStIdx][6].nodeId,
                  sfSchdlPtr[rfStIdx][8].action,sfSchdlPtr[rfStIdx][8].nodeId,
                  rfEdIdx,
                  sfSchdlPtr[rfEdIdx][0].action,sfSchdlPtr[rfEdIdx][0].nodeId,
                  sfSchdlPtr[rfEdIdx][2].action,sfSchdlPtr[rfEdIdx][2].nodeId,
                  sfSchdlPtr[rfEdIdx][4].action,sfSchdlPtr[rfEdIdx][4].nodeId,
                  sfSchdlPtr[rfEdIdx][6].action,sfSchdlPtr[rfEdIdx][6].nodeId,
                  sfSchdlPtr[rfEdIdx][8].action,sfSchdlPtr[rfEdIdx][8].nodeId);
    }

}


/**
 ****************************************************************************************
 * @brief Schedule and assign tx sfs toward neighbor nodes, based on local data demend infos.
 *        Every super frame is devided into 4 regions. And sfs of next region is assigned
 *        when (rf,sf) is equal with (0,0),(8,0),(16,0) ... (24,0) and updated in sfUsedMap.
 *
 * @param[in] regionIdx      Region of sf scheduler, 0~3. 
 * @param[in] rfNumInRegion  Number of rf in a region. 
 * @param[in] isFirst        whether it is firstly allocation, 1 is first, 0 is other.
 *
 ****************************************************************************************
 */
void nw_tx_rx_sf_schdl(u8 regionIdx, u8 rfNumInReg, u8 isFirst)
{    
    bandDemandInfos_t* demandPtr = &(get_local_node_infos()->dataSfDemand[0]);
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap; 
    sf_schdl_t(*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 myNodeId = get_own_node_id();    
    u32 allcTxSfNum = 0;               //number of tx sf, has allocated to local node in this region
    u32 totDemandSfNum = 0;            //total demand number of tx sf for txing data
    u8 nodeId = 0;
    //u8 cqi = 0;
    u8 reTxNodeId[MAX_NODE_NUM] = { 0 };
    u8 reTxNodeNum = 0; 
    u8 dstNodeId[MAX_NODE_NUM] = { 0 };
    u8 orderNodeId[MAX_NODE_NUM] = { 0 };
    u8 noReTxNodeNum = 0;
    u8 i, j, rfStIdx,idx;
    u8 reTxNum = 0;
    u32 has_txed_sf_num = 0;
    u8 recIdx = 0;
    u8 cnt = 0;
    u8 tmpCnt = 0;
    u8 reTxSfNum = 0;
    u8 rfEdIdx = 0;
    u8 ctrlSchdlFlag = 0;  //
    u8 ctrlSfNum = 0;  //
    u8 mcs = 6;
    u8 onlyHarqSchdl = 0; //
    #ifdef NW_HARQ_ENABLE
    harqRetxDemand_t* harqInfosPtr = &(get_local_node_infos()->harqRetxDemand[0]);
    u32 totHarqSfNum = 0;
    u8 harqNodecnt = 0;
    u8 harqOrdedNodeId[MAX_NODE_NUM] = { 0 };
    u8 pduNum = 0;  
    #endif


    /*! check local nodeId error. */
    if (myNodeId == 0)
    {
        plLog(ERR, "Error: Local nodeId is 0. \r\n");
        return;
    }   

    if (nw_sf_schdl_init_flag == 0)
    {
        nw_calc_byte_num_in_2sf_base_mcs();
    }

#ifdef DYNAMIC_DATA_SLOT
    if (dyn_slot_init_done)
    {
        nw_dynamic_slot_alloc_for_region(regionIdx, rfNumInReg, isFirst);
    }
#endif

    /*! Firstly, take ctrl signalling sdu into account. */
    if(get_local_node_infos()->ctrlDataTxByte > 0)
    {
        ctrlSchdlFlag = 1;    //need to schedule
        u16 beacon_len = nw_get_length_of_beacon();

        /*! Assign preferentially ctrl signalling txing on beacon sf1 */
        if (   ((u32)(beacon_len + PDU_HEADER_LEN) <= byteNumOfSf0[getMaxMcsSnr(0,0)])
            && ((get_local_node_infos()->ctrlDataTxByte + PDU_HEADER_LEN) <= byteNumOfSf1[getMaxMcsSnr(0,0)]) 
            && (sfSchdlPtr[myNodeId - 1][1].action == SF_TX_BEACON_SF1)) 
        {
            sfSchdlPtr[myNodeId - 1][1].action = SF_TX_CTRL_DATA;   //tx signalling sdu
            ctrlSchdlFlag = 0;   //marked
            get_local_node_infos()->ctrlDataTxByte = 0;  //ctrl sdu must be schedule
        }

        /*! calculate ctrl sf demand, in 2sfs */
        if (ctrlSchdlFlag)
        {
            ctrlSfNum = (((get_local_node_infos()->ctrlDataTxByte + PDU_HEADER_LEN) + (byteNumOf2Sfs[0][getMaxMcsSnr(0,0)] - 1)) / byteNumOf2Sfs[0][getMaxMcsSnr(0,0)]);  //2sfs
            totDemandSfNum += ctrlSfNum;
        }
    }

    

    /*! default 1st rf in this region */
    rfStIdx = regionIdx * rfNumInReg;      //rfStIdx is from 0th to lastest rf in next region
    rfEdIdx = rfStIdx + rfNumInReg + 1;
    
    /*!Get 2sf number in next region. */ 
    /*! it is the first allocation */
    allcTxSfNum = (allocSfNum[regionIdx] >> 1);

    /*! not initial allocation */
    if (isFirst == 0)
    { 
        /*! correct the number of tx sf in this allocation, default allocation unit is 2 sfs. */
        for (i = 0;i < 10;i += 2)
        {
            if (sfSchdlPtr[rfStIdx][i].action == SF_TX_DATA)
            {
                allcTxSfNum -= 1;   ///< abstract 2 tx sf that isn't in this region, unit: 2sfs
            }
        }

        /*! rfStIdx is from 1st rf in current region to 1st rf in next region.a rf in advance */
        rfStIdx += 1;    
    }

    /*! correct the number of tx sf in this allocation, default allocation unit is 2 sfs. */
    for (i = 0;i < 10;i += 2)
    {
        //correct tx sf number
        if (sfSchdlPtr[(rfEdIdx -1) % 32][i].action == SF_TX_DATA)
        {
            allcTxSfNum += 1;   ///< add 2 tx sf that is in this region
        }
    }

    if(allcTxSfNum == 0)
        return;
    

    #ifdef NW_HARQ_ENABLE
    //calc harq sf demand
    harqNodecnt = 0;
    for (i = 0;i < max_node_cnt;i++)
    {
        if(harqInfosPtr[i].pduNum > 0)
        {
            dstNodeId[harqNodecnt++] = i+1;
            harqInfosPtr[i].sfNum = (harqInfosPtr[i].pduNum + 1) >> 1;   //one pdu in a sf      
            totHarqSfNum += harqInfosPtr[i].sfNum;
        }
    }

    totDemandSfNum += totHarqSfNum;

    if(totHarqSfNum > 0)
    {
        tmpCnt = 0;
        while (tmpCnt != harqNodecnt)   ///< do not finish sorting.
        {            
            recIdx = 0;
            pduNum = 0;
            for (i = 0;i < harqNodecnt; i++)
            {
                nodeId = dstNodeId[i];
                
                if (nodeId == 0)  //has been taken
                {
                    continue;
                }
                else
                {
                    /*! first max retx pdu num */
                    if(harqInfosPtr[nodeId-1].pduNum > pduNum)
                    {
                        pduNum = harqInfosPtr[nodeId - 1].pduNum;   
                        recIdx = i;           
                    }
                }
            }
            harqOrdedNodeId[tmpCnt++] = dstNodeId[recIdx];  
            dstNodeId[recIdx] = 0;                       
        }

        
        if(totDemandSfNum >= allcTxSfNum)
        {
            onlyHarqSchdl = 1;
        }

        //memset(&dstNodeId[0], 0, MAX_NODE_NUM);
    }    
    #endif

    
    
    if(onlyHarqSchdl == 0)
    {
        /*! Allocate tx sfs among some destination node in next schedule region. */
        /*! calc tx byte number in a schedule unit(2 sfs), based on reported cqi. */
        for (i = 0;i < max_node_cnt;i++)
        {
            /*! go through all sf demand of neighbor node */
            if ((oneHopMap & (1L << i)) && (demandPtr[i].tatalDemandDataByteNum >0))
            {
                //cqi = get_1_hop_neighbour_infos(i + 1)->cqiN2L;   //get reported cqi of neighbor node (i+1)
                //cqi = (cqi == 0) ? 6 : cqi;  //to avoid 0 in the denominator
       
                /*! Rounding off 2sfs */
                //demandPtr[i].demandSfNum = ((demandPtr[i].tatalDemandDataByteNum + (byteNumOf2Sfs[0][cqi]>>1)) / byteNumOf2Sfs[0][cqi]);   //byte->2 sfs
                /*!round up to an integer */
                mcs = getMaxMcsSnr(1,i+1);
                demandPtr[i].demandSfNum = ((demandPtr[i].tatalDemandDataByteNum + (byteNumOf2Sfs[0][mcs] - 1)) / byteNumOf2Sfs[0][mcs]);   //byte->2 sfs
                totDemandSfNum += demandPtr[i].demandSfNum;   //acculated the total demand of all neighbor node, unit: 2 sfs.

                /*! reset has_txed_sf_cnt in rf0 of every super frame.*/
                if (regionIdx == 0)
                {
                    demandPtr[i].has_txed_sf_cnt = 0;  ///< clear 
                }
                
                /*! separate retx node from others */
                if (demandPtr[i].has_retx_cnt > 0)
                {                
                    reTxNodeId[reTxNodeNum] = i+1;   //record node id
                    reTxSfNum += demandPtr[i].demandSfNum;   //count retx sf demand, in 2sfs
                    reTxNodeNum++;   ///< number of node that needs to retx 
                }
                else
                {
                    dstNodeId[noReTxNodeNum] = i+1;  //record node id
                    noReTxNodeNum++;    ///< number of node that not need to retx.
                }
            }
        }

        /*! sort by retx number firstly and put them on top. */
        if (reTxNodeNum > 0)
        {
            cnt = 0;  ///< reordering sn

            while (cnt != reTxNodeNum)   ///< do not finish sorting.
            {            
                reTxNum = 0;
                recIdx = 0;
                for (i = 0;i < reTxNodeNum;i++)
                {
                    nodeId = reTxNodeId[i];
                    
                    if (nodeId == 0)  //has been taken
                    {
                        continue;
                    }
                    else
                    {
                        /*! find the node with max retx number */
                        if(demandPtr[nodeId-1].has_retx_cnt > reTxNum)
                        {
                            reTxNum = demandPtr[nodeId - 1].has_retx_cnt;   //rec max retx number 
                            recIdx = i;           //record idx of node with max retx number
                        }
                    }
                }
                orderNodeId[cnt++] = reTxNodeId[recIdx];  //fill into orderNodeId
                reTxNodeId[recIdx] = 0;                   //clear the infos in reTxNodeId    
            }
        }

        /*! sort by min sf number that has previously assigned and put firstly them on back of retx. */
        if (noReTxNodeNum > 0)
        {
            tmpCnt = 0;

            while (tmpCnt != noReTxNodeNum)   ///< to end sorting.
            {
                has_txed_sf_num = 255;
                recIdx = 0;
                for (i = 0;i < noReTxNodeNum;i++)
                {
                    nodeId = dstNodeId[i];

                    if (nodeId == 0)  //has been taken
                    {
                        continue;
                    }
                    else
                    {
                        /*! find the node with min sf number that has previously assigned */
                        if (demandPtr[nodeId - 1].has_txed_sf_cnt < has_txed_sf_num)
                        {
                            has_txed_sf_num = demandPtr[nodeId - 1].has_txed_sf_cnt;   //rec min sf number that has previously assigned  
                            recIdx = i;           //record idx of node with max retx number
                        }
                    }
                }
                orderNodeId[cnt++] = dstNodeId[recIdx];  //continuous record
                dstNodeId[recIdx] = 0;  //clear for not repetition
                tmpCnt++;
            }
        }

        /*! check sorting*/
        if (cnt != (reTxNodeNum + noReTxNodeNum))
        {
            plLog(ERR, "There is a error in node sorting. \r\n ");
        }

    }


    plLog(TRC,"start:flag:%u, rf.sf:%u.%u,regionIdx:%u,St-Ed:%u-%u,allcSf:%lu,demandByte:%lu,demandSfNum:%lu,cnt:%u \r\n",
               isFirst, get_local_node_infos()->radioFrame,get_local_node_infos()->subframe,
               regionIdx,rfStIdx,(rfEdIdx-1)%32,(allcTxSfNum*2),demandPtr[1].tatalDemandDataByteNum,(totDemandSfNum*2),cnt);

    /*!To decide schedule method */
#if 0
    if (allcTxSfNum >= totDemandSfNum)
    {
        flag = 255;
    }
    else if (allcTxSfNum > reTxSfNum)
    {
        flag = 100;
    }
#endif

    recIdx = 0;
    /*! calculate number of tx sf for every destination node */
    /*! 1. if too many sfs, all sf demand,for all dst nodes, are meeted. */
    if (allcTxSfNum >= totDemandSfNum)
    {
        /*! go through every rf in next region and assign specific tx sf to some destination node */
        for (idx = rfStIdx; idx < rfEdIdx; idx++)   //a rf in advance
        {
            i = idx % 32;
            /*! go through every sf in this rf */
            for (j = 0;j < 10;j+=2)
            {
                /*! it has been allocated to me. */
                if (sfSchdlPtr[i][j].action == SF_TX_DATA)
                {
                    /*! There isn't data needed to tx, though it is allocated to tx data*/
                    if (totDemandSfNum == 0)
                    {
                        sfSchdlPtr[i][j].nodeId = 0xff;  //marked
                        sfSchdlPtr[i][j+1].nodeId = 0xff;  //marked
                    }
                    /*! find the node and assigned tx sf to it. */
                    else
                    {
                        /*! Schedule preferentially ctrl signalling txing */
                        if (ctrlSfNum)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;   //broadcast id
                            sfSchdlPtr[i][j].mcs = getMaxMcsSnr(0,0);   //qpsk
                            sfSchdlPtr[i][j].action = SF_TX_CTRL_DATA;  //indicate txmac take data from ctrl buffer
                            sfSchdlPtr[i][j + 1].nodeId = 0xff;  //broadcast id
                            sfSchdlPtr[i][j + 1].mcs = getMaxMcsSnr(0,0);  //qpsk
                            sfSchdlPtr[i][j + 1].action = SF_TX_CTRL_DATA;
                            ctrlSfNum--;  //-2sfs
                            totDemandSfNum--;  //-2sfs
                            continue;   //break;
                        }
                        

                        #ifdef NW_HARQ_ENABLE
                        //schedule harq retx
                        if(totHarqSfNum > 0)
                        {
                            /*! find according on node's priority. */
                            for (recIdx = 0;recIdx < harqNodecnt; recIdx++)
                            {
                                /*! update schedule table */
                                if (harqOrdedNodeId[recIdx] != 0)
                                {
                                    sfSchdlPtr[i][j].nodeId = harqOrdedNodeId[recIdx];   //fill into tx destination node
                                    //sfSchdlPtr[i][j].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                    sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1,sfSchdlPtr[i][j].nodeId);
                                    sfSchdlPtr[i][j+1].nodeId = harqOrdedNodeId[recIdx];   //fill into tx destination node
                                    //sfSchdlPtr[i][j+1].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                    sfSchdlPtr[i][j+1].mcs = getMaxMcsSnr(1,sfSchdlPtr[i][j+1].nodeId);

                                    if(harqInfosPtr[sfSchdlPtr[i][j].nodeId-1].pduNum >= 2)
                                    {
                                        harqInfosPtr[sfSchdlPtr[i][j].nodeId-1].pduNum -= 2;
                                    }
                                    else if(harqInfosPtr[sfSchdlPtr[i][j].nodeId-1].pduNum == 1)
                                    {
                                        harqInfosPtr[sfSchdlPtr[i][j].nodeId-1].pduNum = 0;
                                    }
                                    /*! update  */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum > 0)
                                    {
                                        harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum -= 1; //update sf demand -1, unit 2sfs
                                    }

                                    /*! update */
                                    if (totHarqSfNum > 0)
                                    {
                                        totHarqSfNum--;
                                        totDemandSfNum--;
                                    }

                                    /*! if sf demand of this destination node has been meeted, clear node infos. */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum == 0)
                                    {
                                        harqOrdedNodeId[recIdx] = 0;
                                    }

                                    break;  ///< this tx sf has been assigned.
                                }
                            }
                            continue;
                        }
                        #endif

                        

                        /*! find according on node's priority. */
                        for (recIdx = 0;recIdx < cnt; recIdx++)
                        {
                            /*! update schedule table, sfAssignMap, in next region*/
                            if (orderNodeId[recIdx] != 0)
                            {
                                sfSchdlPtr[i][j].nodeId = orderNodeId[recIdx];   //fill into tx destination node
                                //sfSchdlPtr[i][j].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1, sfSchdlPtr[i][j].nodeId);
                                sfSchdlPtr[i][j+1].nodeId = orderNodeId[recIdx];   //fill into tx destination node
                                //sfSchdlPtr[i][j+1].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                sfSchdlPtr[i][j+1].mcs = getMaxMcsSnr(1, sfSchdlPtr[i][j+1].nodeId);

                                /*! update sf demand of this neighbor node */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum > 0)
                                {
                                    demandPtr[orderNodeId[recIdx] - 1].demandSfNum -= 1; //update sf demand -1, unit 2sfs
                                }

                                /*! update */
                                if (totDemandSfNum > 0)
                                {
                                    totDemandSfNum--;
                                }

                                /*! if sf demand of this destination node has been meeted, clear node infos. */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum == 0)
                                {
                                    orderNodeId[recIdx] = 0;
                                }

                                break;  ///< this tx sf has been assigned.
                            }
                        }

                        /*! it is no action, though it is allocated to tx data*/
                        if (recIdx >= cnt)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;
                            sfSchdlPtr[i][j+1].nodeId = 0xff;
                        }
                    }              
                }
            }
        }
    }
    /*! Method 2: for more fairness */
    else  
    {
        recIdx = 0;
        
        /*! go through every rf in next region and assign specific tx sf to some destination node */
        for (idx = rfStIdx; idx < rfEdIdx; idx++)   //a rf in advance
        {
            i = idx % 32;
            /*! go through every sf in this rf */
            for (j = 0;j < 10;j += 2)
            {
                /*! it has been allocated to me. */
                if (sfSchdlPtr[i][j].action == SF_TX_DATA)
                {
                    /*! There isn't data needed to tx, though it is allocated to tx data*/
                    if (totDemandSfNum == 0)
                    {
                        sfSchdlPtr[i][j].nodeId = 0xff;  //marked
                        sfSchdlPtr[i][j+1].nodeId = 0xff;  //marked
                    }
                    /*! find the node and assigned tx sf to it. */
                    else
                    {
                        /*! Schedule preferentially ctrl signalling txing */
                        if (ctrlSfNum > 0)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;   //broadcast id
                            sfSchdlPtr[i][j].mcs = getMaxMcsSnr(0,0);   //qpsk
                            sfSchdlPtr[i][j].action = SF_TX_CTRL_DATA;  //indicate txmac take data from ctrl buffer
                            sfSchdlPtr[i][j + 1].nodeId = 0xff;  //broadcast id
                            sfSchdlPtr[i][j + 1].mcs = getMaxMcsSnr(0,0);  //qpsk
                            sfSchdlPtr[i][j + 1].action = SF_TX_CTRL_DATA;
                            ctrlSfNum--;  //up
                            totDemandSfNum--;  //up
                            continue;
                        }
                        

                        #ifdef NW_HARQ_ENABLE
                        //schedule harq retx
                        if(totHarqSfNum > 0)
                        {
                            /*! find according on node's priority. */
                            tmpCnt = 0;
                            while(tmpCnt < harqNodecnt)
                            {
                                /*! update schedule table */
                                if (harqOrdedNodeId[recIdx] != 0)
                                {
                                    sfSchdlPtr[i][j].nodeId = harqOrdedNodeId[recIdx];   //fill into tx destination node
                                    //sfSchdlPtr[i][j].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                    sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1, sfSchdlPtr[i][j].nodeId);
                                    sfSchdlPtr[i][j+1].nodeId = harqOrdedNodeId[recIdx];   //fill into tx destination node
                                    //sfSchdlPtr[i][j+1].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                    sfSchdlPtr[i][j+1].mcs = getMaxMcsSnr(1,sfSchdlPtr[i][j+1].nodeId);

                                    /*! update  */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum > 0)
                                    {
                                        harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum -= 1; //update sf demand -1, unit 2sfs
                                    }

                                    /*! update */
                                    totHarqSfNum--;
                                    totDemandSfNum--;                                   

                                    /*! if sf demand of this destination node has been meeted, clear node infos. */
                                    if (harqInfosPtr[harqOrdedNodeId[recIdx] - 1].sfNum == 0)
                                    {
                                        harqOrdedNodeId[recIdx] = 0;
                                    }

                                    recIdx++;
                                    recIdx = recIdx % harqNodecnt;  //Next allocation starts from next demand node
                                    break;  ///< this tx sf has been assigned.
                                }
                                recIdx++;
                                recIdx = recIdx % harqNodecnt;
                                tmpCnt++;                               
                            }
                            
                            if(totHarqSfNum == 0)
                            {
                                recIdx = 0;
                            }                           
                            continue;
                        }
                        #endif
                        
                        tmpCnt = 0;
                        
                        /*! find according on node's priority. */
                        while(tmpCnt < cnt)
                        {
                            /*! update schedule table, sfAssignMap, in next region*/
                            if (orderNodeId[recIdx] != 0)
                            {
                                sfSchdlPtr[i][j].nodeId = orderNodeId[recIdx];   //fill into tx destination node
                                //sfSchdlPtr[i][j].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                sfSchdlPtr[i][j].mcs = getMaxMcsSnr(1, sfSchdlPtr[i][j].nodeId);
                                sfSchdlPtr[i][j+1].nodeId = orderNodeId[recIdx];   //fill into tx destination node
                                //sfSchdlPtr[i][j+1].mcs = get_1_hop_neighbour_infos(orderNodeId[recIdx])->cqiN2L;  //fill mcs based on the newest cqi report
                                sfSchdlPtr[i][j+1].mcs = getMaxMcsSnr(1,sfSchdlPtr[i][j+1].nodeId);

                                /*! avoid it is a negative */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum > 0)
                                {
                                    demandPtr[orderNodeId[recIdx] - 1].demandSfNum -= 1; //update sf demand -1
                                }                            

                                /*! avoid negative */
                                if (totDemandSfNum > 0)
                                {
                                    totDemandSfNum--;  //update
                                }                            

                                /*! if sf demand of this destination node has been meeted, clear node infos. */
                                if (demandPtr[orderNodeId[recIdx] - 1].demandSfNum == 0)
                                {
                                    orderNodeId[recIdx] = 0;
                                }
                                recIdx++;
                                recIdx = recIdx % cnt;  //Next allocation starts from next demand node
                                break;  ///< this tx sf has been assigned.
                            }
                            recIdx++;
                            recIdx = recIdx % cnt;   //find next node
                            tmpCnt++;   
                        }

                        /*! it is no action, though it is allocated to tx data*/
                        if (tmpCnt >= cnt)
                        {
                            sfSchdlPtr[i][j].nodeId = 0xff;
                            sfSchdlPtr[i][j+1].nodeId = 0xff;

                        }
                    }
                }
            }
        }
    }
    {
        rfStIdx = regionIdx * rfNumInReg;
        rfEdIdx = (rfStIdx + rfNumInReg) % 32;
        plLog(TRC,"result in rf[%d]-action-nodeId: [0]:%u-%u,[2]:%u-%u,[4]:%u-%u,[6]:%u-%u,[8]:%u-%u;  rf[%d]: [0]:%u-%u,[2]:%u-%u,[4]:%u-%u,[6]:%u-%u,[8]:%u-%u \n",
                  rfStIdx,
                  sfSchdlPtr[rfStIdx][0].action,sfSchdlPtr[rfStIdx][0].nodeId,
                  sfSchdlPtr[rfStIdx][2].action,sfSchdlPtr[rfStIdx][2].nodeId,
                  sfSchdlPtr[rfStIdx][4].action,sfSchdlPtr[rfStIdx][4].nodeId,
                  sfSchdlPtr[rfStIdx][6].action,sfSchdlPtr[rfStIdx][6].nodeId,
                  sfSchdlPtr[rfStIdx][8].action,sfSchdlPtr[rfStIdx][8].nodeId,
                  rfEdIdx,
                  sfSchdlPtr[rfEdIdx][0].action,sfSchdlPtr[rfEdIdx][0].nodeId,
                  sfSchdlPtr[rfEdIdx][2].action,sfSchdlPtr[rfEdIdx][2].nodeId,
                  sfSchdlPtr[rfEdIdx][4].action,sfSchdlPtr[rfEdIdx][4].nodeId,
                  sfSchdlPtr[rfEdIdx][6].action,sfSchdlPtr[rfEdIdx][6].nodeId,
                  sfSchdlPtr[rfEdIdx][8].action,sfSchdlPtr[rfEdIdx][8].nodeId);
    }

}

#ifdef DYNAMIC_DATA_SLOT

/**
 ****************************************************************************************
 * @brief Initialize the dynamic slot table and bitmaps.
 ****************************************************************************************
 */
static void nw_dynamic_slot_table_init(void)
{
    memset(slotTable, 0, sizeof(slotTable));
    memset(ownTxBitmap, 0, sizeof(ownTxBitmap));
    memset(nbrTxBitmap, 0, sizeof(nbrTxBitmap));
    memset(twoHopTxBitmap, 0, sizeof(twoHopTxBitmap));
    dyn_slot_init_done = 1;
}

/**
 ****************************************************************************************
 * @brief Seed the dynamic slot table from the static sf[32][10] table.
 *        SF0/SF1 and all statically-assigned data slots become the baseline.
 ****************************************************************************************
 */
static void nw_dynamic_slot_update_from_static(void)
{
    u8 myNodeId = get_own_node_id();
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 rf, sfIdx, owner;

    for (rf = 0; rf < 32; rf++)
    {
        for (sfIdx = 0; sfIdx < 10; sfIdx++)
        {
            owner = sf[rf][sfIdx];
            slotTable[rf][sfIdx].age = 0;
            slotTable[rf][sfIdx].mcs = 0;
            slotTable[rf][sfIdx].isStatic = 1;
            if (owner == myNodeId)
            {
                slotTable[rf][sfIdx].state = SLOT_STATE_OWN_TX;
                slotTable[rf][sfIdx].ownerId = myNodeId;
                ownTxBitmap[rf] |= (1UL << sfIdx);
            }
            else if ((owner != 0) && (oneHopMap & (1UL << (owner - 1))))
            {
                slotTable[rf][sfIdx].state = SLOT_STATE_NEIGHBOR_TX;
                slotTable[rf][sfIdx].ownerId = owner;
                nbrTxBitmap[rf] |= (1UL << sfIdx);
            }
            else if (owner != 0)
            {
                slotTable[rf][sfIdx].state = SLOT_STATE_RESERVED_OTHER;
                slotTable[rf][sfIdx].ownerId = owner;
                twoHopTxBitmap[rf] |= (1UL << sfIdx);
            }
            else
            {
                slotTable[rf][sfIdx].state = SLOT_STATE_FREE;
                slotTable[rf][sfIdx].ownerId = 0;
                slotTable[rf][sfIdx].isStatic = 0;
            }
        }
    }
}

/**
 ****************************************************************************************
 * @brief Check whether a 2-sf pair can be claimed by the local node.
 *        NOTE: production code should also consult the 2-hop bitmap and wait for
 *        an Announce/Confirm handshake. This prototype allows borrowing slots that
 *        are locally FREE or RESERVED_OTHER and not marked by a 1-hop neighbor.
 ****************************************************************************************
 */
static BOOL nw_dynamic_slot_is_available(u8 rf, u8 sf, u8 dstNodeId)
{
    slot_state_e st = slotTable[rf][sf].state;
    (void)dstNodeId;

    if (st == SLOT_STATE_FREE)
    {
        return TRUE;
    }
    if (st == SLOT_STATE_RESERVED_OTHER)
    {
        if ((nbrTxBitmap[rf] & ((1UL << sf) | (1UL << (sf + 1)))) == 0)
        {
            return TRUE;
        }
    }
    return FALSE;
}

/**
 ****************************************************************************************
 * @brief Find one free 2-sf data pair in [rfSt, rfEd).
 ****************************************************************************************
 */
static BOOL nw_dynamic_slot_find_free_pair(u8 rfSt, u8 rfEd, u8 *outRf, u8 *outSf, u8 dstNodeId)
{
    u8 myNodeId = get_own_node_id();
    u8 totalPairs = (rfEd - rfSt) * 4; /* 4 data pairs per rf: sf2/3,4/5,6/7,8/9 */
    u8 startOffset = 0;
    u8 c;

    if (totalPairs == 0)
    {
        return FALSE;
    }
    startOffset = (u8)((myNodeId * 7 + dstNodeId * 13) % totalPairs);

    for (c = 0; c < totalPairs; c++)
    {
        u8 idx = (startOffset + c) % totalPairs;
        u8 rf = (rfSt + (idx / 4)) % 32;
        u8 sf = 2 + (idx % 4) * 2;
        if (nw_dynamic_slot_is_available(rf, sf, dstNodeId))
        {
            *outRf = rf;
            *outSf = sf;
            return TRUE;
        }
    }
    return FALSE;
}

/**
 ****************************************************************************************
 * @brief Mark a 2-sf pair with the given state.
 ****************************************************************************************
 */
static void nw_dynamic_slot_set_pair(u8 rf, u8 sf, slot_state_e state, u8 ownerId, u8 isStatic)
{
    slotTable[rf][sf].state = state;
    slotTable[rf][sf].ownerId = ownerId;
    slotTable[rf][sf].age = 0;
    slotTable[rf][sf].isStatic = isStatic;

    slotTable[rf][sf + 1].state = state;
    slotTable[rf][sf + 1].ownerId = ownerId;
    slotTable[rf][sf + 1].age = 0;
    slotTable[rf][sf + 1].isStatic = isStatic;

    if (state == SLOT_STATE_OWN_TX)
    {
        ownTxBitmap[rf] |= ((1UL << sf) | (1UL << (sf + 1)));
    }
}

/**
 ****************************************************************************************
 * @brief Return a 2-sf pair to the FREE pool.
 ****************************************************************************************
 */
static void nw_dynamic_slot_clear_pair(u8 rf, u8 sf)
{
    slotTable[rf][sf].state = SLOT_STATE_FREE;
    slotTable[rf][sf].ownerId = 0;
    slotTable[rf][sf].age = 0;
    slotTable[rf][sf].isStatic = 0;

    slotTable[rf][sf + 1].state = SLOT_STATE_FREE;
    slotTable[rf][sf + 1].ownerId = 0;
    slotTable[rf][sf + 1].age = 0;
    slotTable[rf][sf + 1].isStatic = 0;

    ownTxBitmap[rf] &= ~((1UL << sf) | (1UL << (sf + 1)));
}

/**
 ****************************************************************************************
 * @brief Count how many 2-sf data pairs the local node already owns in a window.
 ****************************************************************************************
 */
static u8 nw_dynamic_slot_count_own_tx_pairs(u8 rfSt, u8 rfEd)
{
    u8 cnt = 0;
    u8 rf, sf;

    for (rf = rfSt; rf < rfEd; rf++)
    {
        u8 r = rf % 32;
        for (sf = 2; sf < 10; sf += 2)
        {
            if (slotTable[r][sf].state == SLOT_STATE_OWN_TX)
            {
                cnt++;
            }
        }
    }
    return cnt;
}

/**
 ****************************************************************************************
 * @brief Reflect the dynamic slot table into the legacy sfAssignMap.
 *        SF0/SF1 are left untouched (static beacon/control).
 ****************************************************************************************
 */
static void nw_dynamic_slot_apply_to_sfassignmap(void)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 rf, sfIdx;

    for (rf = 0; rf < 32; rf++)
    {
        for (sfIdx = 2; sfIdx < 10; sfIdx++)
        {
            switch (slotTable[rf][sfIdx].state)
            {
            case SLOT_STATE_OWN_TX:
            case SLOT_STATE_OWN_PENDING:
                sfSchdlPtr[rf][sfIdx].action = SF_TX_DATA;
                sfSchdlPtr[rf][sfIdx].nodeId = slotTable[rf][sfIdx].ownerId;
                sfSchdlPtr[rf][sfIdx].mcs = slotTable[rf][sfIdx].mcs;
                sfSchdlPtr[rf][sfIdx].sfType = ((sfIdx % 2) == 0) ? PHY_SF_TYPE_OF_FIRST : PHY_SF_TYPE_OF_LAST;
                break;
            case SLOT_STATE_NEIGHBOR_TX:
            case SLOT_STATE_RESERVED_OTHER:
                sfSchdlPtr[rf][sfIdx].action = SF_RX_DATA;
                sfSchdlPtr[rf][sfIdx].nodeId = slotTable[rf][sfIdx].ownerId;
                sfSchdlPtr[rf][sfIdx].mcs = 0;
                sfSchdlPtr[rf][sfIdx].sfType = ((sfIdx % 2) == 0) ? PHY_SF_TYPE_OF_FIRST : PHY_SF_TYPE_OF_LAST;
                break;
            case SLOT_STATE_FREE:
            default:
                sfSchdlPtr[rf][sfIdx].action = SF_NO_ACTION;
                sfSchdlPtr[rf][sfIdx].nodeId = 0;
                sfSchdlPtr[rf][sfIdx].mcs = 0;
                sfSchdlPtr[rf][sfIdx].sfType = PHY_SF_TYPE_1;
                break;
            }
        }
    }
}

/**
 ****************************************************************************************
 * @brief Add or release own-tx data pairs for the upcoming scheduling window.
 ****************************************************************************************
 */
static void nw_dynamic_slot_alloc_for_region(u8 regionIdx, u8 rfNumInReg, u8 isFirst)
{
    bandDemandInfos_t* demandPtr = &(get_local_node_infos()->dataSfDemand[0]);
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 myNodeId = get_own_node_id();
    u8 i, k;
    u32 totalDemandPairs = 0;
    u8 rfStIdx = regionIdx * rfNumInReg;
    u8 rfEdIdx = rfStIdx + rfNumInReg + 1;
    u8 ownTxPairs;
    u8 need, added, released;
    u8 outRf, outSf;
    u8 mcs;
    u8 r;

    if (!dyn_slot_init_done)
    {
        return;
    }

    if (isFirst == 0)
    {
        rfStIdx += 1;
    }

    /* Convert per-neighbor byte demand into required 2-sf pair count. */
    for (i = 0; i < max_node_cnt; i++)
    {
        if ((oneHopMap & (1UL << i)) && (demandPtr[i].tatalDemandDataByteNum > 0))
        {
            mcs = getMaxMcsSnr(1, (u8)(i + 1));
            demandPtr[i].demandSfNum =
                ((demandPtr[i].tatalDemandDataByteNum + (byteNumOf2Sfs[0][mcs] - 1)) / byteNumOf2Sfs[0][mcs]);
            totalDemandPairs += demandPtr[i].demandSfNum;
        }
        else
        {
            demandPtr[i].demandSfNum = 0;
        }
    }

    ownTxPairs = nw_dynamic_slot_count_own_tx_pairs(rfStIdx, rfEdIdx);

    /* Demand increased: borrow free/reserved slots. */
    if (totalDemandPairs > ownTxPairs)
    {
        need = (u8)(totalDemandPairs - ownTxPairs);
        added = 0;
        for (i = 0; (i < need) && (added < DYN_SLOT_MAX_ADD_PER_REGION); i++)
        {
            if (nw_dynamic_slot_find_free_pair(rfStIdx, rfEdIdx, &outRf, &outSf, 0))
            {
                nw_dynamic_slot_set_pair(outRf, outSf, SLOT_STATE_OWN_TX, myNodeId, 0);
                added++;
            }
            else
            {
                break;
            }
        }
        if (added > 0)
        {
            plLog(TRC, "dyn_slot: region %u add %u own-tx pairs\n", regionIdx, added);
        }
    }
    /* Demand decreased: release dynamically-added (non-static) slots. */
    else if (totalDemandPairs < ownTxPairs)
    {
        need = (u8)(ownTxPairs - totalDemandPairs);
        released = 0;
        for (r = rfStIdx; (r < rfEdIdx) && (released < need); r++)
        {
            u8 rr = r % 32;
            for (i = 2; i < 10; i += 2)
            {
                if ((slotTable[rr][i].state == SLOT_STATE_OWN_TX) && (!slotTable[rr][i].isStatic))
                {
                    nw_dynamic_slot_clear_pair(rr, i);
                    released++;
                    if (released >= need)
                    {
                        break;
                    }
                }
            }
        }
        if (released > 0)
        {
            plLog(TRC, "dyn_slot: region %u release %u own-tx pairs\n", regionIdx, released);
        }
    }

    /* Age own-tx slots for idle-timeout release. */
    for (r = 0; r < 32; r++)
    {
        for (i = 2; i < 10; i += 2)
        {
            if (slotTable[r][i].state == SLOT_STATE_OWN_TX)
            {
                slotTable[r][i].age++;
            }
        }
    }

    nw_dynamic_slot_apply_to_sfassignmap();

    /* Recompute per-region allocSfNum so legacy scheduler sees the new counts. */
    for (k = 0; k < SCHDL_REGION_NUM; k++)
    {
        u8 start = k * RF_NUM_IN_REGION;
        allocSfNum[k] = 0;
        for (r = start; r < start + RF_NUM_IN_REGION; r++)
        {
            for (i = 2; i < 10; i += 2)
            {
                if (slotTable[r % 32][i].state == SLOT_STATE_OWN_TX)
                {
                    allocSfNum[k] += 2;
                }
            }
        }
    }

    r = (regionIdx * RF_NUM_IN_REGION) % 32;
    plLog(TRC, "dyn_slot: region %u own-tx map rf[%u]: 0x%03x, demandPairs %lu\n",
          regionIdx, r, (unsigned int)(ownTxBitmap[r] & 0x3ff), totalDemandPairs);
}

/**
 ****************************************************************************************
 * @brief Release dynamically-added slots that have been idle too long.
 ****************************************************************************************
 */
static void nw_dynamic_slot_release_idle(void)
{
    u8 rf, sfIdx;
    u8 released = 0;

    if (!dyn_slot_init_done)
    {
        return;
    }

    for (rf = 0; rf < 32; rf++)
    {
        for (sfIdx = 2; sfIdx < 10; sfIdx += 2)
        {
            if ((slotTable[rf][sfIdx].state == SLOT_STATE_OWN_TX) &&
                (!slotTable[rf][sfIdx].isStatic) &&
                (slotTable[rf][sfIdx].age > DYN_SLOT_FREE_AGE_THR))
            {
                nw_dynamic_slot_clear_pair(rf, sfIdx);
                released++;
            }
        }
    }
    if (released > 0)
    {
        plLog(TRC, "dyn_slot: release_idle freed %u pairs\n", released);
        nw_dynamic_slot_apply_to_sfassignmap();
    }
}

/**
 ****************************************************************************************
 * @brief Beacon hook: copy the local own-tx bitmap (40 bytes max) into bitmapOut.
 ****************************************************************************************
 */
void nw_dynamic_slot_get_tx_bitmap(u32 *bitmapOut, u8 rfNum)
{
    if (bitmapOut == NULL)
    {
        return;
    }
    if (rfNum > 32)
    {
        rfNum = 32;
    }
    if (dyn_slot_init_done)
    {
        memcpy(bitmapOut, ownTxBitmap, rfNum * sizeof(u32));
    }
    else
    {
        memset(bitmapOut, 0, rfNum * sizeof(u32));
    }
}

/**
 ****************************************************************************************
 * @brief Beacon hook: merge a received neighbor slot bitmap into the local view.
 ****************************************************************************************
 */
void nw_dynamic_slot_rx_bitmap(u8 srcNodeId, u32 *bitmapIn, u8 rfNum)
{
    u8 i;
    u32 oneHopMap;

    if ((!dyn_slot_init_done) || (bitmapIn == NULL))
    {
        return;
    }
    if ((srcNodeId == 0) || (srcNodeId > MAX_NODE_NUM))
    {
        return;
    }
    if (rfNum > 32)
    {
        rfNum = 32;
    }

    oneHopMap = get_neighbour_list()->nListFor1HopMap;
    for (i = 0; i < rfNum; i++)
    {
        if (oneHopMap & (1UL << (srcNodeId - 1)))
        {
            nbrTxBitmap[i] |= bitmapIn[i];
        }
        else
        {
            twoHopTxBitmap[i] |= bitmapIn[i];
        }
    }
}

#endif /* DYNAMIC_DATA_SLOT */

/**
 ****************************************************************************************
 * @brief API is for L1C to get schedule infos of given rf and sf.
 *
 * @param[in]  sfIdx          subframe index.
 * @param[in]  rfIdx          radio frame index
 * @param[out] sf_schdl       schedule infos of given rf and sf.
 *
 ****************************************************************************************
 */
/* While a father has a join-confirm SDU waiting in the control queue, expose
 * its own SF1 control cells as general control cells (instead of the
 * unarmed/ARQ-only fallback).  Otherwise the confirm can be stuck forever
 * when the 80 ms FI scheduler has not armed a resource-grant FI cell yet
 * (initial join / access phase).  The raw schedule is left untouched so the
 * FI/ARQ role markers are not modified; only the copy returned to L1C is
 * overridden. */
static u8 nw_join_confirm_ctrl_pending(void)
{
    tx_mac_buff_t *buff;

    GET_TX_QUE_ARRY(NW_JOIN_IN_NW_CONFIRM, buff);
    return (buff != TX_NULL) && (buff->valid != 0);
}

/* Some nodes (notably a slave whose control grid was initialized while
 * max_node_cnt was still 32) can end up with no SF_TX_CTRL_DATA cell in the
 * current 8-frame window even though FI continues to be queued.  When the
 * normal FI scheduler has not armed any cell, allow an own SF1 cell carrying
 * no data to fall back to control TX so the FI/claim path is not lost. */
static BOOL nw_own_fi_armed_current_period(void)
{
    localNodeInfos_t *p = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(p->sfAssignMap[0]);
    u8 curRf = p->radioFrame;
    u8 k;

    for(k = 0; k < 8; k++)
    {
        u8 rf = (u8)((curRf + k) % 32U);
        if(sfSchdlPtr[rf][NW_MESH_SF0_NUM].action == SF_TX_CTRL_DATA)
        {
            return TRUE;
        }
    }
    return FALSE;
}

void nw_get_sf_schdl_infos(u8 sfIdx,u8 rfIdx,sf_schdl_t* sf_schdl)
{
    topo_t *topoPtr = get_topology();
	u8 myNodeId = get_own_node_id();
    u32 connectMap = topoPtr->connectMap[myNodeId - 1];
    neighborList_t* nListPtr = get_neighbour_list();
    u32 oneHopMap = nListPtr->nListFor1HopMap;

    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    sf_schdl_t* ptr = sf_schdl;
    ptr->ctrlKind = sfSchdlPtr[rfIdx][sfIdx].ctrlKind;
	
	//ptr =  &(get_local_node_infos()->sfAssignMap[rfIdx][sfIdx]);//YXP for DYNAMIC_SF_ALLOC
    //plLog(INF, "schdl(infos): default_nw_type:%d rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d \r\n", default_nw_type,rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType);
    //return;
    if (peak_test == 0)
    {
		if(default_nw_type == NW_MESH_D2D)
		{
	        u8 targetNodeId = ((myNodeId == 1)? 2 : 1);
		    /*! Though the sf is allocated to self, no data needs to tx. */
		    if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_DATA) &&
		        (sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff))
		    {
		        ptr->action = SF_AGC_DMRS_TX;
		        ptr->nodeId = INVALID_NODE_ID;
		    }
		    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_DATA) && (!(connectMap & (1L<<(targetNodeId-1)))))
		    {
		        ptr->action = SF_AGC_DMRS_TX;  //no action
		        ptr->nodeId = INVALID_NODE_ID;  //clear
		    }
		    else if (((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF0)
		            ||  (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1))
		            && (nw_st < NW_W_UPDATE_RECV_WIN) )
		    {
		        ptr->action = SF_NO_ACTION;
		        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
		    }
		    //not to rx data when tx node isn't own neighbor
		    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_DATA) 
		           && (!(connectMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))))
		    {
		        ptr->action = SF_NO_ACTION;
		        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
		    }
		    /*! when txing node has been neighbor, not to detect pss again. */
		    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_DETECT_PSS) && (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1))) )
		    {
		        sfSchdlPtr[rfIdx][sfIdx].action = SF_RX_BEACON;
		        sfSchdlPtr[rfIdx][1].action = SF_RX_BEACON;
		        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;  //tx data
		        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
		    }
		    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_BEACON) 
		        && (sfIdx == 0)
		        && (!(oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))))
		    {
		        sfSchdlPtr[rfIdx][sfIdx].action = SF_DETECT_PSS;
		        sfSchdlPtr[rfIdx][1].action = SF_NO_ACTION;
		        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
		        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
		    }
			else if((default_nw_type == NW_MESH_D2D) && (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1) && (get_local_node_infos()->ctrlDataTxByte > 0))
			{
		        sfSchdlPtr[rfIdx][sfIdx].action = SF_TX_CTRL_DATA;
				ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
			}
		    else 
		    {
		        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action; 
		        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
		    }
		    
		    ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
		    ptr->mcs = sfSchdlPtr[rfIdx][sfIdx].mcs;

			return;
	   }

	    /*! Though the sf is allocated to self, no data needs to tx. */
	    if ((sfIdx == NW_MESH_SF0_NUM) &&
	        (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_DATA) &&
	        (sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff) &&
	        (get_local_node_infos()->ctrlDataTxByte > 0) &&
	        (!nw_own_fi_armed_current_period()))
	    {
	        /* Recovery path for nodes whose FI cell was not armed by the
	           dynamic scheduler: do not drop FI/claim control data. */
	        ptr->action = SF_TX_CTRL_DATA;
	        ptr->nodeId = 0xff;
	        ptr->ctrlKind = 1;
	        sfSchdlPtr[rfIdx][sfIdx].action = SF_TX_CTRL_DATA;
	        sfSchdlPtr[rfIdx][sfIdx].ctrlKind = 1;
	        plLog(INF, "FIDBG fi fallback: rf=%u sf=%u ctrlBytes=%u\r\n",
	            (unsigned int)rfIdx, (unsigned int)sfIdx,
	            (unsigned int)get_local_node_infos()->ctrlDataTxByte);
	    }
	    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_DATA) && (sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff))
	    {
	        ptr->action = SF_AGC_DMRS_TX;  //no action
	        ptr->nodeId = INVALID_NODE_ID;  //clear
	    }
	    else if (((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF0)
	            ||  (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1))
	            && (nw_st < NW_W_UPDATE_RECV_WIN) )
	    {
	        ptr->action = SF_NO_ACTION;
	        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
	    }
	    //not to rx data when tx node isn't own neighbor
	    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_DATA) 
	           && (!(connectMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))))
	    {
	        ptr->action = SF_NO_ACTION;
	        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
	    }
	    /*! when txing node has been neighbor, not to detect pss again. */
	    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_DETECT_PSS) && (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1))) )
	    {
	        sfSchdlPtr[rfIdx][sfIdx].action = SF_RX_BEACON;
	        sfSchdlPtr[rfIdx][1].action = SF_RX_BEACON;
	        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;  //tx data
	        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
	    }
	    else if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_BEACON) 
	        && (sfIdx == 0)
	        && (!(oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))))
	    {
	        sfSchdlPtr[rfIdx][sfIdx].action = SF_DETECT_PSS;
	        sfSchdlPtr[rfIdx][1].action = SF_NO_ACTION;
	        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
	        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
	    }

	    else 
	    {
	        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action; 
	        ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
	    }
	    
	    ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
	    ptr->mcs = sfSchdlPtr[rfIdx][sfIdx].mcs;
    }//end of peak_test = 0
#ifdef PEAK_TEST_MODE
    else   //peak_test_schdl
    {
        u8 myNodeId = get_own_node_id();
        if(myNodeId == 1)
        {
            if(rfIdx == 0)
            {
               if(sfIdx == 0) 
               {
                   ptr->action = SF_TX_BEACON_SF0;              
                   ptr->nodeId = 0xff;
                   ptr->sfType = PHY_SF_TYPE_1;  
                   ptr->mcs = getMaxMcsSnr(0, 0);
               }
               else if (sfIdx == 1)
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_7; //PHY_SF_TYPE_1; //PHY_SF_TYPE_7;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
               else if (sfIdx == 9)
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1; //PHY_SF_TYPE_2;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
               else
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_8;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
            }
            else
            {
                if(sfIdx == 0)
                {
                    if(oneHopMap & (1L << (TEST_RX_NODE_ID -1)))
                    {
                        ptr->action = SF_RX_BEACON;
                    }
                    else
                    {
                        ptr->action = SF_DETECT_PSS;
                    }
                    ptr->nodeId = (rfIdx + 1);
                    ptr->sfType = PHY_SF_TYPE_1;                
                    ptr->mcs = getMaxMcsSnr(0, 0);
                }
                else if(sfIdx == 1)
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_7;   //PHY_SF_TYPE_1;  //PHY_SF_TYPE_7;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
                else if(sfIdx == 9)
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_2;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
                else
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_8;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
            }           
        }
        else   //end of myNodeId == 1
        {
            if(sfIdx == 0)
            {
                if(rfIdx == 0)
                {
                    ptr->action = SF_RX_BEACON;                 
                    ptr->nodeId = 1;
                    ptr->sfType = PHY_SF_TYPE_1;  
                }
                else if(rfIdx == (myNodeId -1))
                {
                    ptr->action = SF_TX_BEACON_SF0;                 
                    ptr->nodeId = 0xff;
                    ptr->sfType = PHY_SF_TYPE_1;
                }
                else
                {
                    ptr->action = SF_DETECT_PSS;
                    ptr->nodeId = (rfIdx + 1);
                    ptr->sfType = PHY_SF_TYPE_1;
                }
            }
            else if(sfIdx == 1)
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_7;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_7;
            }
            else if(sfIdx == 9)
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1; //PHY_SF_TYPE_2;
            }
            else
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_8;   //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
            }
            ptr->mcs = getMaxMcsSnr(0,0);
        }
    }//end of peak_test
#endif

#ifdef DYNAMIC_SF_ALLOC
	   /*SF_RX_DATA on the
	       receiving side, which makes L1C derive DATA_SUBFRAME (data DCI).
	       The PDU carried there is a CONTROL PDU (FI, MSG2, ...), so it must
	       be decoded with the control DCI format.  Present every control
	       column receive cell as SF_RX_BEACON (BEACON_SUBFRAME -> control
	       DCI), for every sender.  One subframe has exactly one action: when
	       FI and MSG2 are packed into the same control PDU, this single
	       action is what allows MAC to demux both SDUs by type after one
	       decode.  Only the returned value changes; the table keeps
	       SF_RX_DATA (the father's TX action is in the father's own table). */
	    if ((ptr->action == SF_RX_DATA)
	        && (sfIdx >= NW_MESH_SF0_NUM)
	        && (sfIdx <  (NW_MESH_SF0_NUM + get_local_node_infos()->ctrlSfConf + 1)))
	    {
	        ptr->action = SF_RX_BEACON;
	    }
         /* Access-phase receiver gating (AGC protection).
	       Every received subframe is used by the PHY to update AGC for the
	       following subframes; opening the receiver on a subframe with no
	       useful signal corrupts AGC and breaks the next receptions.
	       Therefore, while the slave is joining:
	         - before MSG3 (W_ACCESS_TIMING / W_UPDATE_RECV_WIN):
	             father beacon only;
	         - after MSG3 (W_JOIN_IN_NW_CNF):
	             father beacon + the father control cell that may carry MSG2;
	         - from W_UPDATE_RECV_WIN_MSG2 (MSG2 received) on:
	             normal configuration resumes.
	       Only RX actions are gated; TX actions are left untouched. */
	    if ((nw_st == NW_W_ACCESS_TIMING) || (nw_st == NW_W_UPDATE_RECV_WIN)
	        || (nw_st == NW_W_JOIN_IN_NW_CNF))
	    {
	        extern u8 appointed_fater_id;   /* selected father during access */
	        u8 father  = appointed_fater_id;
	        u8 ctrlEnd = (u8)(NW_MESH_SF0_NUM + get_local_node_infos()->ctrlSfConf + 1);
	        u8 isFatherBeacon;
	        u8 isMsg2Cell;

	        /* fatherNodeId is only stored by nw_join_nw_conf_recv_hdl() when
	           MSG2 is received (and may still be a stale previous father);
	           during the whole access phase the authoritative father is
	           appointed_fater_id.  Using fatherNodeId alone gates EVERYTHING
	           off (including the father beacon and the MSG2 cell) and the
	           slave would never receive MSG2 again. */
	        if (father == 0)
	        {
	            father = get_local_node_infos()->fatherNodeId;
	        }
	        isFatherBeacon = (father != 0) && (sfIdx < NW_MESH_SF0_NUM)
	                       && (ptr->nodeId == father);
	        isMsg2Cell     = (father != 0) && (nw_st == NW_W_JOIN_IN_NW_CNF)
	                       && (sfIdx >= NW_MESH_SF0_NUM) && (sfIdx < ctrlEnd)
	                       && (ptr->nodeId == father);

	        if ((isFatherBeacon == 0) && (isMsg2Cell == 0)
	            && ((ptr->action == SF_RX_DATA) || (ptr->action == SF_RX_BEACON)
	                || (ptr->action == SF_DETECT_PSS)))
	        {
	            ptr->action = SF_NO_ACTION;
	        }
	    }
#endif

    /* Join-confirm rescue: a father must be able to send MSG2 while the
       normal 80 ms FI scheduler has not armed its resource control cells
       (e.g. initial join/access).  Expose own SF1 control opportunities as
       general control cells while the confirm SDU is waiting.  Restrict to
       SF1 so data SFs marked nodeId=0xff are never touched. */
    if ((sfIdx == NW_MESH_SF0_NUM) &&
        (((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_DATA) &&
          (sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff)) ||
         ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_CTRL_DATA) &&
          (sfSchdlPtr[rfIdx][sfIdx].ctrlKind != 0))) &&
        nw_join_confirm_ctrl_pending())
    {
        ptr->action = SF_TX_CTRL_DATA;
        ptr->nodeId = 0xff;
        ptr->ctrlKind = 2;
        plLog(INF, "FIDBG join ctrl expose: rf.sf=%u.%u action=7\r\n",
            rfIdx, sfIdx);
    }

    //plLog(INF, "schdl(infol): rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d \r\n", rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType);
    plLog(INF, "schdl(infosa): default_nw_type:%d rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d \r\n", default_nw_type,rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType);
    
}


/**
 ****************************************************************************************
 * @brief API is for L1C to get schedule infos of given rf and sf.
 *
 * @param[in]  sfIdx          subframe index.
 * @param[in]  rfIdx          radio frame index
 * @param[in]  supfIdx        superframe index
 * @param[out] sf_schdl       schedule infos of given rf and sf.
 *
 ****************************************************************************************
 */
#ifdef RAND_M_SF_ALLOC
void nw_get_sf_schdl_infos_with_interfer_opt(u8 sfIdx,u8 rfIdx,u16 supfIdx, sf_schdl_t* sf_schdl)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u32 connectMap = get_topology()->connectMap[get_own_node_id() - 1];
    neighborList_t* nListPtr = get_neighbour_list();
    u32 oneHopMap = nListPtr->nListFor1HopMap;
    u8 myNodeId = get_own_node_id();
    sf_schdl_t* ptr = sf_schdl;
    ptr->ctrlKind = sfSchdlPtr[rfIdx][sfIdx].ctrlKind;
    static u8 lastflag = 0;
  




    if(peak_test == 0)
    {
        if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR))
        {
            if(1 == nw_get_m_sf(supfIdx, rfIdx, sfIdx, ptr, 1))
            {
                lastflag = 1;
                meaSfCnt ++;
                plLog(INF, "After: schdl: rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d, 1Map:0x%x, CMap:0x%x \r\n", rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType, oneHopMap, connectMap);
                return;
            }
            

            switch(sfSchdlPtr[rfIdx][sfIdx].action)
            {
                case SF_DETECT_PSS:
					if(0 != (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1))))
					{
                        sfSchdlPtr[rfIdx][sfIdx].action = SF_RX_BEACON;
						sfSchdlPtr[rfIdx][1].action = SF_RX_BEACON;
					}
					
                    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					break;

				case SF_RX_BEACON:
					if(    (0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))) 
						 && (1 == myNodeId)) 
					{
                        sfSchdlPtr[rfIdx][sfIdx].action = SF_DETECT_PSS;
						sfSchdlPtr[rfIdx][1].action = SF_RX_NO_ACTION;
						ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
						ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
						
					}
					else if( (nw_st >= NW_BE_RUNNING) && (sfIdx == 1) 
                          &&  (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))
						  && (default_nw_type == NW_D2D))
					{
                        ptr->action = SF_RX_DATA;
						ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					}
					else
					{
					    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					    ptr->mcs = sfSchdlPtr[rfIdx][sfIdx].mcs;
				    }
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					break;

				case SF_TX_DATA:
					if(nw_st < NW_BE_RUNNING)
					{
						ptr->action = SF_RX_NO_ACTION;
						ptr->mcs = 0;	
						ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					}
					else
					{
#if 0
						if((get_local_node_infos()->ctrlDataTxByte > 0) && (get_local_node_infos()->ctrlDataClear == 0))
						{
	                        ptr->action = SF_TX_CTRL_DATA;
							ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
							if((get_local_node_infos()->ctrlDataTxByte + PDU_HEADER_LEN) <= getMaxTbsize(prbNum, sfSchdlPtr[rfIdx][sfIdx].sfType, ptr->mcs))
							{
                                //get_local_node_infos()->ctrlDataTxByte = 0;
                                get_local_node_infos()->ctrlDataClear = 1;
							}
						}
						else if(sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff)   //only for centra
#else
						if(sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff)
#endif
						{
					        //ptr->action = SF_AGC_DMRS_TX;  //no action
					        //ptr->nodeId = 0;  //clear
					        ptr->action = SF_RX_NO_ACTION; //SF_TX_DATA;  //only for packaging arq or cqi feedback.	
					        ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
                            ptr->nodeId = 0x3f;
						}
						else
						{
	                        ptr->action = SF_TX_DATA;
							ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
						    ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;	
						}
					}
					
					break;
				
				case SF_RX_DATA:
                    if(0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1))))
					{
                        ptr->action = SF_RX_NO_ACTION;
					}
					else
					{
                        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					}
					ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					break;

                case SF_TX_BEACON_SF0:
				case SF_TX_BEACON_SF1:
					ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
				    ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					if(nw_st < NW_W_UPDATE_RECV_WIN)
					{
	                    ptr->action = SF_RX_NO_ACTION;	                    						
					}
					else
					{
                        u8 tNodeId = (myNodeId == 1)? 2 : 1;
    					if(sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1)
                        {
							if(get_local_node_infos()->ctrlDataTxByte > 0)
                            {
                                ptr->action = SF_TX_CTRL_DATA;
									get_local_node_infos()->ctrlDataClear = 1;
                            }
							else if( (get_local_node_infos()->ctrlDataTxByte == 0) 
								&&   (connectMap & (1L<<(tNodeId - 1)))
								&&  (default_nw_type == NW_D2D))
							{
                                 ptr->action = SF_TX_DATA;
								 ptr->nodeId = tNodeId;
								 ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
							}
							else
							{
                                ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
							}
								
                        }
						else
						{
						    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;	 
						}
					}
                    
					break;				
					
				default :
					ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					break;					
            }


            if(sfSchdlPtr[rfIdx][sfIdx].fixFlag == 1)
            {
                lastflag = 1;
                ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
            }
            else
            {
                ptr->sfType = nw_get_sf_type(supfIdx, rfIdx, sfIdx, &lastflag);
            }

            
            if((rfIdx == 31) && (sfIdx==8))
            {
			    plLog(INF, "ANTI: schdl: spf.rf.sf:%d.%d.%d,action:%d,targetId:%d,intfAdjParaFlag:%d, idxOfIntfAdj:%d \r\n", supfIdx,rfIdx,sfIdx,ptr->action,ptr->nodeId,intfParamInfos.intfAdjParaFlag,intfParamInfos.idxOfIntfAdj);
            }

            plLog(INF, "After: schdl: rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d, 1Map:0x%x, CMap:0x%x \r\n", rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType, oneHopMap, connectMap);
			
			return;
        }


		
	    /*! Though the sf is allocated to self, no data needs to tx. */
	    if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_DATA) && (sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff))
	    {
	        ptr->action = SF_AGC_DMRS_TX;  //no action
	        ptr->nodeId = 0;  //clear
	    }
	    else if(   ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF0)
	            ||  (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1))
	            && (nw_st < NW_W_UPDATE_RECV_WIN) )
	    {
	        ptr->action = SF_NO_ACTION;
	            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
	    }
	        //not to rx data when tx node isn't own neighbor
	    else if(   (sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_DATA) 
           && (!(connectMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))) )
        {
            ptr->action = SF_NO_ACTION;
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
        /*! when txing node has been neighbor, not to detect pss again. */
        else if((sfSchdlPtr[rfIdx][sfIdx].action == SF_DETECT_PSS) && (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1))) )
        {
            sfSchdlPtr[rfIdx][sfIdx].action = SF_RX_BEACON;
            sfSchdlPtr[rfIdx][1].action = SF_RX_BEACON;
            ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;  //tx data
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
        else if(   (sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_BEACON) 
            && (sfIdx == 0)
            && (!(oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))))
        {
            sfSchdlPtr[rfIdx][sfIdx].action = SF_DETECT_PSS;
            sfSchdlPtr[rfIdx][1].action = SF_NO_ACTION;
            ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
        else 
        {
            ptr->action = sfSchdlPtr[rfIdx][sfIdx].action; 
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
    
        ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
        ptr->mcs = sfSchdlPtr[rfIdx][sfIdx].mcs;
    }//end of peak_test = 0
#ifdef PEAK_TEST_MODE
    else   //peak_test_schdl
    {
        u8 myNodeId = get_own_node_id();
        if(myNodeId == 1)
        {
            if(rfIdx == 0)
            {
               if(sfIdx == 0) 
               {
                   ptr->action = SF_TX_BEACON_SF0;              
                   ptr->nodeId = 0xff;
                   ptr->sfType = PHY_SF_TYPE_1;  
				   ptr->mcs = getMaxMcsSnr(0, 0);
               }
               else if (sfIdx == 1)
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_7; //PHY_SF_TYPE_1; //PHY_SF_TYPE_7;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
               else if (sfIdx == 9)
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1; //PHY_SF_TYPE_2;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
               else
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_8;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
            }
            else
            {
                if(sfIdx == 0)
                {
                    if(oneHopMap & (1L << (TEST_RX_NODE_ID -1)))
                    {
                        ptr->action = SF_RX_BEACON;
                    }
                    else
                    {
                        ptr->action = SF_DETECT_PSS;
                    }
                    ptr->nodeId = (rfIdx + 1);
                    ptr->sfType = PHY_SF_TYPE_1;                
					ptr->mcs = getMaxMcsSnr(0, 0);
                }
                else if(sfIdx == 1)
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_7;   //PHY_SF_TYPE_1;  //PHY_SF_TYPE_7;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
                else if(sfIdx == 9)
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_2;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
                else
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_8;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
            }           
        }
        else   //end of myNodeId == 1
        {
            if(sfIdx == 0)
            {
                if(rfIdx == 0)
                {
                    ptr->action = SF_RX_BEACON;                 
                    ptr->nodeId = 1;
                    ptr->sfType = PHY_SF_TYPE_1;  
                }
                else if(rfIdx == (myNodeId -1))
                {
                    ptr->action = SF_TX_BEACON_SF0;                 
                    ptr->nodeId = 0xff;
                    ptr->sfType = PHY_SF_TYPE_1;
                }
                else
                {
                    ptr->action = SF_DETECT_PSS;
                    ptr->nodeId = (rfIdx + 1);
                    ptr->sfType = PHY_SF_TYPE_1;
                }
            }
            else if(sfIdx == 1)
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_7;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_7;
            }
            else if(sfIdx == 9)
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1; //PHY_SF_TYPE_2;
            }
            else
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_8;   //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
            }
            ptr->mcs = getMaxMcsSnr(0,0);
        }
    }//end of peak_test
#endif
    plLog(INF, "schdl: rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d \r\n", rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType);
}
#else

void nw_get_sf_schdl_infos_with_interfer(u8 sfIdx,u8 rfIdx,u16 supfIdx, sf_schdl_t* sf_schdl)
{
    topo_t *topoPtr = get_topology();
    u32 connectMap = topoPtr->connectMap[get_own_node_id() - 1];
    neighborList_t* nListPtr = get_neighbour_list();
    u32 oneHopMap = nListPtr->nListFor1HopMap;
	u8 myNodeId = get_own_node_id();
	u8 measPeriod = 1<<(intfParamInfos.idxOfIntfAdj); 

    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    sf_schdl_t* ptr = sf_schdl;
    ptr->ctrlKind = sfSchdlPtr[rfIdx][sfIdx].ctrlKind;

    if(peak_test == 0)
    {
        if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR))
        {
			switch(sfSchdlPtr[rfIdx][sfIdx].action)
            {
                case SF_DETECT_PSS:
					if(0 != (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1))))
					{
                        sfSchdlPtr[rfIdx][sfIdx].action = SF_RX_BEACON;
						sfSchdlPtr[rfIdx][1].action = SF_RX_BEACON;
					}
					
                    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;	
					break;

				case SF_RX_BEACON:
					if(    (0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))) 
						&& (1 == myNodeId))  
					{
                        sfSchdlPtr[rfIdx][sfIdx].action = SF_DETECT_PSS;
						sfSchdlPtr[rfIdx][1].action = SF_RX_NO_ACTION;
						ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
						ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
						
					}
					else if( (nw_st >= NW_BE_RUNNING) && (sfIdx == 1) 
                          &&  (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))
						  && (default_nw_type == NW_D2D))
					{
                        ptr->action = SF_RX_DATA;
						ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					}
					else
					{
					    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					    ptr->mcs = sfSchdlPtr[rfIdx][sfIdx].mcs;
				    }
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
					break;

				case SF_TX_DATA:
					if(nw_st < NW_BE_RUNNING)
					{
						ptr->action = SF_RX_NO_ACTION;
						ptr->mcs = 0;	
						ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					}
					else
					{
#if 0
						if((get_local_node_infos()->ctrlDataTxByte > 0) && (get_local_node_infos()->ctrlDataClear == 0))
						{
	                        ptr->action = SF_TX_CTRL_DATA;
							ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
							if((get_local_node_infos()->ctrlDataTxByte + PDU_HEADER_LEN) <= getMaxTbsize(prbNum, sfSchdlPtr[rfIdx][sfIdx].sfType, ptr->mcs))
							{
                                //get_local_node_infos()->ctrlDataTxByte = 0;
                                get_local_node_infos()->ctrlDataClear = 1;
							}
						}
						else if(sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff)   //only for centra
#else
						if(sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff)
#endif
						{
					        //ptr->action = SF_AGC_DMRS_TX;  //no action
					        //ptr->nodeId = 0;  //clear
					        ptr->action = SF_RX_NO_ACTION; //SF_TX_DATA;  //only for packaging arq or cqi feedback.	
					        ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
                            ptr->nodeId = 0x3f;
						}
						else
						{
	                        ptr->action = SF_TX_DATA;
							ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
						    ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;	
						}
					}
					
					ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;					
					break;
				
				case SF_RX_DATA:
                    if(0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1))))
					{
                        ptr->action = SF_RX_NO_ACTION;
					}
					else
					{
                        ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					}
					ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
					break;

                case SF_TX_BEACON_SF0:
				case SF_TX_BEACON_SF1:
					ptr->mcs = getMaxMcsSnr(0,sfSchdlPtr[rfIdx][sfIdx].nodeId);
				    ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					if(nw_st < NW_W_UPDATE_RECV_WIN)
					{
	                    ptr->action = SF_RX_NO_ACTION;	                    						
					}
					else
					{
                        u8 tNodeId = (myNodeId == 1)? 2 : 1;
    					if(sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1)
                        {
							if(get_local_node_infos()->ctrlDataTxByte > 0) 
                            {
                                ptr->action = SF_TX_CTRL_DATA;
									get_local_node_infos()->ctrlDataClear = 1;
                            }
							else if( (get_local_node_infos()->ctrlDataTxByte == 0) 
								&&   (connectMap & (1L<<(tNodeId - 1)))
								&&  (default_nw_type == NW_D2D))
							{
                                 ptr->action = SF_TX_DATA;
								 ptr->nodeId = tNodeId;
								 ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
							}
							else
							{
                                ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
							}
								
                        }
						else
						{
						    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;	 
						}
					}
                    
					ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;	
					break;				
					
				case SF_INTF_MEAS0:
				case SF_INTF_MEAS1:
				case SF_INTF_MEAS2:
				case SF_INTF_MEAS3:				        
					if(((supfIdx % measPeriod) < (measPeriod-1)) && (intfParamInfos.intfAdjParaFlag == 1))
					{
			            switch(intfParamInfos.numOfDectPerSupFrm)
			            {
			                case 0:   //1/4
								if(supfIdx % 4 != 0)
								{
			                        if(sf[rfIdx][sfIdx] == myNodeId)
			                        {
                                        ptr->action = SF_TX_DATA;
			                        }
             						else if((myNodeId == 1) && (oneHopMap & (1L<<(sf[rfIdx][sfIdx]-1))))
                                    {
                                        ptr->action = SF_RX_DATA;
                                    }
									else if((sf[rfIdx][sfIdx] == 1) && (oneHopMap & 1))
									{
                                        ptr->action = SF_RX_DATA;
									}
									else
									{
                                        ptr->action = SF_RX_NO_ACTION;
									}										
								}
								else
								{
                                    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
								}
								break;
								
							case 1:  //1/2   
								if((supfIdx & 0x01) == 0)
								{
			                        if(sf[rfIdx][sfIdx] == myNodeId)
			                        {
                                        ptr->action = SF_TX_DATA;
			                        }
                                    else if((myNodeId == 1) && (oneHopMap & (1L<<(sf[rfIdx][sfIdx]-1))))
                                    {
                                        ptr->action = SF_RX_DATA;
			                        }
									else if((sf[rfIdx][sfIdx] == 1) && (oneHopMap & 1))
									{
                                        ptr->action = SF_RX_DATA;
									}
									else
									{
                                        ptr->action = SF_RX_NO_ACTION;
									}										
								}
								else
								{
                                    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
								}
								break;
							default:
								ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
							    break;
			            }
					}
					else
					{
            			if(sf[rfIdx][sfIdx] == myNodeId)
                        {
                            ptr->action = SF_TX_DATA;
                        }
						else if((myNodeId == 1) && (oneHopMap & (1L<<(sf[rfIdx][sfIdx]-1))))
						{
                            ptr->action = SF_RX_DATA;
                        }
						else if((sf[rfIdx][sfIdx] == 1) && (oneHopMap & 1))
						{
                            ptr->action = SF_RX_DATA;
						}
						else
						{
                            ptr->action = SF_RX_NO_ACTION;
						}
					}
					ptr->mcs = sfSchdlPtr[rfIdx][sfIdx].mcs;
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
					break;
					
				default :
					ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
					ptr->mcs = getMaxMcsSnr(1,sfSchdlPtr[rfIdx][sfIdx].nodeId);
					ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
					ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
					break;					
            }
            if((rfIdx == 31) && (sfIdx==8))
            {
			    plLog(ERR, "ANTI: schdl: spf.rf.sf:%d.%d.%d,action:%d,targetId:%d,intfAdjParaFlag:%d, idxOfIntfAdj:%d, measPeriod:%d \r\n", supfIdx,rfIdx,sfIdx,ptr->action,ptr->nodeId,intfParamInfos.intfAdjParaFlag,intfParamInfos.idxOfIntfAdj,measPeriod);
            }

			plLog(INF, "schdl: rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d \r\n", rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType);
			
			return;
        }


		
	    /*! Though the sf is allocated to self, no data needs to tx. */
	    if ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_DATA) && (sfSchdlPtr[rfIdx][sfIdx].nodeId == 0xff))
	    {
	        ptr->action = SF_AGC_DMRS_TX;  //no action
	        ptr->nodeId = 0;  //clear
	    }
	    else if(   ((sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF0)
	            ||  (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1))
	            && (nw_st < NW_W_UPDATE_RECV_WIN) )
	    {
	        ptr->action = SF_NO_ACTION;
	            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
	    }
	        //not to rx data when tx node isn't own neighbor
	    else if(   (sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_DATA) 
           && (!(connectMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))) )
        {
            ptr->action = SF_NO_ACTION;
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
        /*! when txing node has been neighbor, not to detect pss again. */
        else if((sfSchdlPtr[rfIdx][sfIdx].action == SF_DETECT_PSS) && (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1))) )
        {
            sfSchdlPtr[rfIdx][sfIdx].action = SF_RX_BEACON;
            sfSchdlPtr[rfIdx][1].action = SF_RX_BEACON;
            ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;  //tx data
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
        else if(   (sfSchdlPtr[rfIdx][sfIdx].action == SF_RX_BEACON) 
            && (sfIdx == 0)
            && (!(oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId - 1)))))
        {
            sfSchdlPtr[rfIdx][sfIdx].action = SF_DETECT_PSS;
            sfSchdlPtr[rfIdx][1].action = SF_NO_ACTION;
            ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
        else 
        {
            ptr->action = sfSchdlPtr[rfIdx][sfIdx].action; 
            ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
        }
    
        ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
        ptr->mcs = sfSchdlPtr[rfIdx][sfIdx].mcs;
    }//end of peak_test = 0
#ifdef PEAK_TEST_MODE
    else   //peak_test_schdl
    {
        u8 myNodeId = get_own_node_id();
        if(myNodeId == 1)
        {
            if(rfIdx == 0)
            {
               if(sfIdx == 0) 
               {
                   ptr->action = SF_TX_BEACON_SF0;              
                   ptr->nodeId = 0xff;
                   ptr->sfType = PHY_SF_TYPE_1;  
				   ptr->mcs = getMaxMcsSnr(0, 0);
               }
               else if (sfIdx == 1)
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_7; //PHY_SF_TYPE_1; //PHY_SF_TYPE_7;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
               else if (sfIdx == 9)
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1; //PHY_SF_TYPE_2;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
               else
               {
                   ptr->action = SF_TX_DATA;                
                   ptr->nodeId = TEST_RX_NODE_ID;
                   ptr->sfType = PHY_SF_TYPE_8;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
                   ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
               }
            }
            else
            {
                if(sfIdx == 0)
                {
                    if(oneHopMap & (1L << (TEST_RX_NODE_ID -1)))
                    {
                        ptr->action = SF_RX_BEACON;
                    }
                    else
                    {
                        ptr->action = SF_DETECT_PSS;
                    }
                    ptr->nodeId = (rfIdx + 1);
                    ptr->sfType = PHY_SF_TYPE_1;                
					ptr->mcs = getMaxMcsSnr(0, 0);
                }
                else if(sfIdx == 1)
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_7;   //PHY_SF_TYPE_1;  //PHY_SF_TYPE_7;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
                else if(sfIdx == 9)
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_2;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
                else
                {
                    ptr->action = SF_TX_DATA;
                    ptr->nodeId = TEST_RX_NODE_ID;
                    ptr->sfType = PHY_SF_TYPE_8;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
                    ptr->mcs = getMaxMcsSnr(1, ptr->nodeId);
                }
            }           
        }
        else   //end of myNodeId == 1
        {
            if(sfIdx == 0)
            {
                if(rfIdx == 0)
                {
                    ptr->action = SF_RX_BEACON;                 
                    ptr->nodeId = 1;
                    ptr->sfType = PHY_SF_TYPE_1;  
                }
                else if(rfIdx == (myNodeId -1))
                {
                    ptr->action = SF_TX_BEACON_SF0;                 
                    ptr->nodeId = 0xff;
                    ptr->sfType = PHY_SF_TYPE_1;
                }
                else
                {
                    ptr->action = SF_DETECT_PSS;
                    ptr->nodeId = (rfIdx + 1);
                    ptr->sfType = PHY_SF_TYPE_1;
                }
            }
            else if(sfIdx == 1)
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_7;  //PHY_SF_TYPE_1;  //PHY_SF_TYPE_7;
            }
            else if(sfIdx == 9)
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_2;  //PHY_SF_TYPE_1; //PHY_SF_TYPE_2;
            }
            else
            {
                ptr->action = SF_RX_DATA;
                ptr->nodeId = TEST_TX_NODE_ID;
                ptr->sfType = PHY_SF_TYPE_8;   //PHY_SF_TYPE_1;  //PHY_SF_TYPE_8;
            }
            ptr->mcs = getMaxMcsSnr(0,0);
        }
    }//end of peak_test
#endif
    plLog(INF, "schdl: rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d \r\n", rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType);
}
#endif


/**
 ****************************************************************************************
 * @brief Handler of L1C_NW_DATA_BYTE_TX_FINISH message and update the demand infos table.
 *
 * @param[in] msgBody         content of L1C_NW_DATA_BYTE_TX_FINISH message.
 *
 ****************************************************************************************
 */

void nw_data_tx_finish_hdl(TX_NW_DATA_BYTE_TX_FINISH_MSG_S* msgBody)
{
    TX_NW_DATA_BYTE_TX_FINISH_MSG_S* ptr = msgBody;
    bandDemandInfos_t* demandPtr = &(get_local_node_infos()->dataSfDemand[0]);
    sf_schdl_t(*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 nodeId = ptr->nodeId;
    u8 ownNodeId = get_own_node_id();
    u8 rfIdx = ptr->rf;
    u8 sfIdx = ptr->sf;	
    u8 inSf1 = 0;  //judge if in beacon sf1

    /*! ctrl signalling is assigned in beacon sf1 */
	if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
	{
        inSf1 = (rfIdx == (ownNodeId-1)) && (sfIdx == 1) && (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_CTRL_DATA);
		if(inSf1)
    	{
        	sfSchdlPtr[rfIdx][sfIdx].action = SF_TX_BEACON_SF1;   //recover to tx beacon status
        	if(default_nw_type == NW_MESH_D2D)
        	{
		        if (get_local_node_infos()->ctrlDataTxByte > ptr->byteNum)
		        {
		            get_local_node_infos()->ctrlDataTxByte -= ptr->byteNum;  //up
		        }
		        else
				{
					get_local_node_infos()->ctrlDataTxByte = 0;
		        } 
        	}
        	return;
        }
	}
	
    
    /*! ctrl signalling sdu has been txed. */
    //if (sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_CTRL_DATA)
    if (ptr->dataType == 1)
    {
		if (get_local_node_infos()->ctrlDataTxByte > ptr->byteNum)
        {
            get_local_node_infos()->ctrlDataTxByte -= ptr->byteNum;  //up
        }
        else
        {

			get_local_node_infos()->ctrlDataTxByte = 0;
			get_local_node_infos()->ctrlDataClear = 1;
        }
		
		if((default_nw_type != NW_D2D) && (default_nw_type != NW_STAR))
		{
            sfSchdlPtr[rfIdx][sfIdx].action = SF_TX_DATA;  //recover
		}
    }
    else if(ptr->dataType == 0)  //data tx
    {
        /* Subtract only the data SDU bytes.  The PDU may additionally carry an
           ARQ feedback SDU (and MAC headers); those bytes were never part of
           the data demand, so using the whole PDU size here would under-demand
           every AM PDU by the feedback size. */
        u16 usedByte = ptr->dataByteNum;
        if(!ptr->dataByteValid)
        {
            /* legacy producer: only the whole-PDU size is known */
            usedByte = ptr->byteNum;
        }
        /*! update data demand infos when L1C has called txmac to tx. */
        demandPtr[nodeId - 1].has_txed_sf_cnt += 1;    //update all allocation tx sf that has been schedule in super frame
        if(demandPtr[nodeId - 1].ruUsedInPeriod < 0xFFFFU)
        {
            demandPtr[nodeId - 1].ruUsedInPeriod++;
        }
        demandPtr[nodeId - 1].ruUsedBytesInPeriod += usedByte;
        nw_resource_grant_mark_ru_used(nodeId, rfIdx, sfIdx);
        if (demandPtr[nodeId - 1].tatalDemandDataByteNum > usedByte)  //update data byte number)
        {
            demandPtr[nodeId - 1].tatalDemandDataByteNum -= usedByte;  //update data byte number
        }
        else
        {
            demandPtr[nodeId - 1].tatalDemandDataByteNum = 0;  //update data byte number
        }
        demandPtr[nodeId - 1].has_retx_cnt = 0;
        plLog(TRC,"nodeId: %d, rf.sf:%u.%u, Data fin size: %d (data %d), surplus size: %ld \n ", nodeId,rfIdx,sfIdx,ptr->byteNum,usedByte, demandPtr[nodeId - 1].tatalDemandDataByteNum);
    }

#ifdef DYNAMIC_DATA_SLOT
    if (dyn_slot_init_done)
    {
        nw_dynamic_slot_release_idle();
    }
#endif

    return;
}


#ifdef NW_HARQ_ENABLE
/**
 ****************************************************************************************
 * @brief Handle harq retx request from l1c
 *
 * @param[in] msgbody     Body of L1C_NW_RETX_PDU_DEMAND_MSG_S msg.
 *
 ****************************************************************************************
 */
void nw_harq_retx_pdu_req_hdl(L1C_NW_RETX_PDU_DEMAND_MSG_S *msgbody)
{
    L1C_NW_RETX_PDU_DEMAND_MSG_S* ptr = msgbody;
    harqRetxDemand_t *demandPtr0 = &(get_local_node_infos()->harqRetxDemand[0]);
    harqRetxDemand_t *demandPtr = NULL;
    retx_byte_request_t* reqPtr = &(ptr->byteReqPtr[0]);
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap; 
    u8 nodeNum = ptr->nodeNum;  
    u8 nodeId = 0,i = 0;
    u32 status = 0;

    
    if (reqPtr == TX_NULL)
    {
        plLog(ERR, "L1C_NW_RETX_PDU_DEMAND_MSG_S is NULL! \r\n");
        return;
    }
    
    if ((nodeNum == 0) || (nodeNum > (max_node_cnt-1)))
    {
        status = osalBlockPutApi(reqPtr,__func__,__LINE__);
        if(status != TX_SUCCESS)
        {
            plLog(ERR, "nodenum is error and L1C_NW_RETX_PDU_DEMAND_MSG_S free fail! \n");
        }
        else
        {
            plLog(ERR, "L1C_NW_RETX_PDU_DEMAND_MSG_S nodenum is error! \r\n");
        }
        return;
    }

    for(i=0; i<nodeNum; i++)
    {
        nodeId = reqPtr->target_node_id;
        demandPtr = demandPtr0 + (nodeId - 1);
        if ((nodeId == 0) || (nodeId > max_node_cnt) || (!(oneHopMap & (1<<(nodeId-1)))))
        {
            plLog(ERR, "nodeId: %d error, or not is 1 hop node. \r\n",nodeId);
            continue;
            
        }
        else
        {
            demandPtr->pduNum += reqPtr->pduNum;    ///< update the total num
            plLog(INF,"harq retx: nodeId:%d, req pdu num: %d \n",nodeId, reqPtr->pduNum);
        }
        
        /*! point to next element of request infos. */
        reqPtr++;       
    }

}

/**
 ****************************************************************************************
 * @brief Handler of harq retx finished msg and update the retx demand infos table.
 *
 * @param[in] msgBody         content of L1C_NW_DATA_BYTE_TX_FINISH message.
 *
 ****************************************************************************************
 */

void nw_harq_pdu_retx_finish_hdl(L1C_NW_PDUNUM_RETX_FINISH_MSG_S* msgBody)
{
    L1C_NW_PDUNUM_RETX_FINISH_MSG_S* ptr = msgBody;
    harqRetxDemand_t* demandPtr = &(get_local_node_infos()->harqRetxDemand[0]);
  

    /*! update data demand infos when L1C has called txmac to tx. */
    if (demandPtr[ptr->nodeId - 1].pduNum > ptr->pduNum)
    {
        demandPtr[ptr->nodeId - 1].pduNum -= ptr->pduNum;    //update all allocation tx sf that has been schedule in super frame
    }
    else
    {
        demandPtr[ptr->nodeId - 1].pduNum = 0;
    }
    
    plLog(DBG,"Harq retx: nodeId:%d,rf.sf:%u.%u,retx pdu:%d,surplus pdu:%d \n ", 
              ptr->nodeId, ptr->rf, ptr->sf, ptr->pduNum, demandPtr[ptr->nodeId - 1].pduNum);    
}
#endif


void update_snr_report(L1C_NW_CHANNEL_QUALITY_REPORT_MSG_S* msgBody)
{
    int i;
    u32 nodeIdMap = msgBody->nodeid_bitmap;
    neighborList_t* nListPtr = get_neighbour_list();
    topo_t* topoPtr = get_topology();
    u8 myNodeId = get_own_node_id();
    for(i = 0; i < max_node_cnt; i++)
    {
        if((nodeIdMap & (1L<<i)) && (nListPtr->nListFor1HopMap & (1L<<i)))
        {
            nListPtr->node1Hop[i].snrN2L = msgBody->snr[i];
            //update topo when it has joined in nw.
            if(myNodeId > 0)
            {
                topoPtr->topoEle[myNodeId-1][i].snr = msgBody->snr[i];
            }  
        } 
    }
}


#ifdef WIN32
void debug_print_sf(void)
{
    for(u8 rf=0; rf < 32; rf++)
    {   
        printf("Rf[%d]: sf = %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, \r\n",
            rf, sf[rf][0], sf[rf][1], sf[rf][2], sf[rf][3], sf[rf][4],
            sf[rf][5], sf[rf][6], sf[rf][7], sf[rf][8], sf[rf][9]);
    }
}
#endif
