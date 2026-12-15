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

#include "nw_sf_scheduler_dyn.h"
#include "node_infos_base.h"
#include "pl_log.h"
#include "psinterface.h"
#include "intf_param_infos.h"
#include "nw_buffer.h"
#include "mac_common.h"
#include "nw_access.h"


#ifdef DYN_SF_SCHDL

#undef  THIS_MODULE  
#define THIS_MODULE           MODULE_NW


/*
 * DEFINES
 ****************************************************************************************
 */
//#define  PRINT_RESULT
#ifdef PRINT_RESULT
#define plLog(level, format, ...)  printf(format, ##__VA_ARGS__)
#endif

#define GET_RF_SF(i, rfi, sfi)       do{ rfi = i / 10; sfi = i % 10; }while(0)
#define GET_SF_IND(i, rfi, sfi)      do{ i = (rfi * 10 + sfi) % 160; }while(0)
#define GET_MAP_IND(idx, i, j)       do{i = idx >> 5; j = 1U << (idx % 32);}while(0)

#define NODE_TRUE(i,map)             ((u32)map & (1L << (i - 1)))

#define HARQ_RTT                     (20-1)
#define BAND_CONF_MAX_LEN            (380+4)

/*
 * CONSTANTS and Static variable DEFINITION
 *****************************************************************************************
 */
sfReq_t sfReq[2][MAX_NODE_NUM] = {0}; 
sfSchdlTab_t sfSchdlTab[32][10] = {0};
static u16 freeSfTotal = 0; 
static u8 fixSfNumHalf[2] = {0};
static u8 measSfNumHalf[2] = {0};
//static u32 sfMap[5] = {0};  
const u8 rfStartAndEndInd[2][2] = { {HALF1_START_RF, HALF1_END_RF}, {HALF2_START_RF, HALF2_END_RF} };
u8 sdu_buff[BAND_CONF_MAX_LEN] = {0};
static u16 bConfLen = 0;
static u8  bConfCnt = 0;
extern intfParamInfos_t intfParamInfos;
u8 haSfCnt[2][MAX_NODE_NUM] = {0};
s8 chSfCnt[2][MAX_NODE_NUM] = {0};
u32 ctrlSfNum = 0;




/*
 * LOCAL FUNCTIONS DEFINITION
 ****************************************************************************************
 */

static u8 count_set_bits(u32 n) 
{
    u8 count = 0;

    while (n != 0) 
	{
        n &= (n - 1);
        count++;
    }
    return count;
}

#if 0
static u8 find_first_set_bit(u32 value, u8 max_idx, u8 start_idx) 
{
    if(start_idx > max_idx) 
	{
        return 0;
    }


    for (u8 pos = (start_idx-1); pos <= (max_idx-1); pos++) 
	{
        u32 mask = 1U << pos;

        if ((value & mask) != 0) 
		{
            return (pos + 1); 
        }
    }

    return 0;
}
#endif



static void nw_reset_schdl_table(void) 
{
	memset(sfSchdlTab, 0, sizeof(sfSchdlTab));
	memset(&(get_local_node_infos()->sfAssignMap[0][0]), 0, 320 * sizeof(sf_schdl_t));
	memset(sfReq, 0, sizeof(sfReq));
	//memset(sfMap, 0, sizeof(sfMap));
    memset(haSfCnt, 0 , sizeof(haSfCnt));
    memset(chSfCnt, 0, sizeof(chSfCnt));
	
    freeSfTotal = 0;
	fixSfNumHalf[0] = 0;
	fixSfNumHalf[1] = 0;
	measSfNumHalf[0] = 0;
	measSfNumHalf[1] = 0;
	
}



#if 0
static u8 is_rf_in_half(u8 rf, u8 half_flag) 
{
    if (half_flag == 0)  
	{ 
        return (rf >= HALF1_START_RF && rf <= HALF1_END_RF) ? 1 : 0;
    } 
	else 
	{ 
        return (rf >= HALF2_START_RF || rf <= HALF2_END_RF) ? 1 : 0;
    }
}
#endif


static u8 get_half_idx(u8 rf)
{
	if(rf >= HALF1_START_RF && rf <= HALF1_END_RF)
	{
          return 0;
	}

	if((rf >= HALF2_START_RF && rf <= 31) || (rf <= HALF2_END_RF && (rf >= 0)))
	{
          return 1;
	}

	return 0;

}




static u32 calc_node_w(sfReq_t *req) 
{
    u32 total_weight = 0;
    u8 rt_cnt = 0;
    u8 pri_weight[PRIORITY_CNT] = {PRI0_WEIGHT, PRI1_WEIGHT, PRI2_WEIGHT};

    for (u8 p = 0; p < PRIORITY_CNT; p++) 
    {
        if(req->reqSfNum[p] > 0)
        {
            rt_cnt = req->retxCnt[p] > 4 ? 4 : req->retxCnt[p];
            total_weight += pri_weight[p] * (5 + rt_cnt);
        }
    }
    return total_weight;
}


static u8 sort_node_by_w(u8 nodeIdx[], u32 weight[], u8 flag)
{
    u8 i, j, tempIdx;


    for (i=0; i < max_node_cnt; i++) 
    {
        nodeIdx[i] = i;
    }

    i = (flag == 0)? 0: 1;
    for (; i < max_node_cnt - 1; i++) 
    {
        j = (flag == 0)? 0: 1;
        for (; j < max_node_cnt - i - 1; j++) 
        {
            if (weight[nodeIdx[j]] < weight[nodeIdx[j+1]]) 
            {
                tempIdx = nodeIdx[j];
                nodeIdx[j] = nodeIdx[j+1];
                nodeIdx[j+1] = tempIdx;
            }
        }
    }
	
    for(i = flag; i<max_node_cnt; i++)
    {
        if(weight[nodeIdx[i]] == 0)
            break;
    }

	return i;
}


static u8 nw_set_meas_sf(u8 half_flag, u16 supf)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
	u8 gapType = get_local_node_infos()->gapType;  
    u8 singleSfType = PHY_SF_TYPE_1;  //1st
	u8 measSfCnt = 0;
	u16 supfInd = supf + 1;    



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

    
    plLog(INF, "intf config: intfAdjParaFlag:%d, idxOfIntfAdj:%d, numOfDectPerSupFrm:%d, occuSubFrmNum:%d \n",intfParamInfos.intfAdjParaFlag,intfParamInfos.idxOfIntfAdj,intfParamInfos.numOfDectPerSupFrm, intfParamInfos.occuSubFrmNum);


	if(intfParamInfos.intfAdjParaFlag == 1)
    {
        if(intfParamInfos.idxOfIntfAdj != 0)
        {
            u8 measPeriod = 1<<(intfParamInfos.idxOfIntfAdj); 
			
			if(    (half_flag == 0)
				&& (   ((supfInd % measPeriod) == (measPeriod-1)) 
				    || ((intfParamInfos.numOfDectPerSupFrm == 0) && ((supfInd % 4) != 0))
				    || ((intfParamInfos.numOfDectPerSupFrm == 1) && (supfInd & 1)) )  )
			{
                 return 0;
			}

			if(    (half_flag == 1) 
				&& (    ((supf % measPeriod) == (measPeriod-1)) 
				     || ((intfParamInfos.numOfDectPerSupFrm == 0) && ((supf % 4) != 0))
				     || ((intfParamInfos.numOfDectPerSupFrm == 1) && (supf & 1)) )
				&& ( ((supfInd % measPeriod) == (measPeriod-1)) 
				     || ((intfParamInfos.numOfDectPerSupFrm == 0) && ((supfInd % 4) != 0))
				     || ((intfParamInfos.numOfDectPerSupFrm == 1) && (supfInd & 1)) )  )
			{
                 return 0;
			}
			
			switch(intfParamInfos.numOfDectPerSupFrm)
	        {
	            case 0:   //1/4
				case 1:   //1/2
				case 2:   //1
				    switch(intfParamInfos.occuSubFrmNum)
				    {
				        case 1:
							if(half_flag)
							{
	                            sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								measSfCnt++;
							}
							break;
						case 2:
							if(half_flag)
							{
							    sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
							    sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
                                sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
                                sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								measSfCnt += 2;
								
							}
						    break;
						case 4:
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;								
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
								sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS3; 
								sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 2;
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
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS0;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								measSfCnt += 2;
							}
							break;
						case 2:
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
							    sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS1;
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 2;
						    break;
						case 4:
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
                                sfSchdlPtr[23][8].sfType = singleSfType;
								sfSchdlPtr[23][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[23][8].nodeId = MEAS_N_ID;
								sfSchdlTab[23][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
								sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS3; 
								sfSchdlPtr[7][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[7][9].action = SF_INTF_MEAS3; 
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
                                sfSchdlPtr[7][8].sfType = singleSfType;
								sfSchdlPtr[7][9].sfType = singleSfType;								
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[7][8].nodeId = MEAS_N_ID;
								sfSchdlTab[7][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 4;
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
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS0;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
							    sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS0;
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 2;
							break;
						case 2:
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
                                sfSchdlPtr[23][8].sfType = singleSfType;
								sfSchdlPtr[23][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[23][8].nodeId = MEAS_N_ID;
								sfSchdlTab[23][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
								sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS1;  
								sfSchdlPtr[7][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[7][9].action = SF_INTF_MEAS1;  
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
                                sfSchdlPtr[7][8].sfType = singleSfType;
								sfSchdlPtr[7][9].sfType = singleSfType;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[7][8].nodeId = MEAS_N_ID;
								sfSchdlTab[7][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 4;
						    break;
						case 4:
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[27][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[27][9].action = SF_INTF_MEAS1;								
								sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[3][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[3][9].action = SF_INTF_MEAS3;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
                                sfSchdlPtr[27][8].sfType = singleSfType;
								sfSchdlPtr[27][9].sfType = singleSfType;
                                sfSchdlPtr[23][8].sfType = singleSfType;
								sfSchdlPtr[23][9].sfType = singleSfType;
                                sfSchdlPtr[3][8].sfType = singleSfType;
								sfSchdlPtr[3][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[27][8].nodeId = MEAS_N_ID;
								sfSchdlTab[27][9].nodeId = MEAS_N_ID;
								sfSchdlTab[23][8].nodeId = MEAS_N_ID;
								sfSchdlTab[23][9].nodeId = MEAS_N_ID;
								sfSchdlTab[3][8].nodeId = MEAS_N_ID;
								sfSchdlTab[3][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[27][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[27][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[3][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[3][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
								sfSchdlPtr[19][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[19][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS3; 
								sfSchdlPtr[11][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[11][9].action = SF_INTF_MEAS3; 								
								sfSchdlPtr[7][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[7][9].action = SF_INTF_MEAS3; 
                                sfSchdlPtr[19][8].sfType = singleSfType;
								sfSchdlPtr[19][9].sfType = singleSfType;
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
                                sfSchdlPtr[11][8].sfType = singleSfType;
								sfSchdlPtr[11][9].sfType = singleSfType;
                                sfSchdlPtr[7][8].sfType = singleSfType;
								sfSchdlPtr[7][9].sfType = singleSfType;
								sfSchdlTab[19][8].nodeId = MEAS_N_ID;
								sfSchdlTab[19][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[11][8].nodeId = MEAS_N_ID;
								sfSchdlTab[11][9].nodeId = MEAS_N_ID;
								sfSchdlTab[7][8].nodeId = MEAS_N_ID;
								sfSchdlTab[7][9].nodeId = MEAS_N_ID;
								sfSchdlTab[19][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[19][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[11][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[11][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][9].isFxSf = FIXED_SET_SF;
							}
                            measSfCnt += 8;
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
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS0; 
								sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[23][9].action = SF_INTF_MEAS0;
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
                                sfSchdlPtr[23][8].sfType = singleSfType;
								sfSchdlPtr[23][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[23][8].nodeId = MEAS_N_ID;
								sfSchdlTab[23][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
								sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS0;
								sfSchdlPtr[7][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[7][9].action = SF_INTF_MEAS0; 
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
                                sfSchdlPtr[7][8].sfType = singleSfType;
								sfSchdlPtr[7][9].sfType = singleSfType;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[7][8].nodeId = MEAS_N_ID;
								sfSchdlTab[7][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 4;
							break;
						case 2:
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[27][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[27][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[3][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[3][9].action = SF_INTF_MEAS1;	
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
                                sfSchdlPtr[27][8].sfType = singleSfType;
								sfSchdlPtr[27][9].sfType = singleSfType;
                                sfSchdlPtr[23][8].sfType = singleSfType;
								sfSchdlPtr[23][9].sfType = singleSfType;
                                sfSchdlPtr[3][8].sfType = singleSfType;
								sfSchdlPtr[3][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[27][8].nodeId = MEAS_N_ID;
								sfSchdlTab[27][9].nodeId = MEAS_N_ID;
								sfSchdlTab[23][8].nodeId = MEAS_N_ID;
								sfSchdlTab[23][9].nodeId = MEAS_N_ID;
								sfSchdlTab[3][8].nodeId = MEAS_N_ID;
								sfSchdlTab[3][9].nodeId = MEAS_N_ID;
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[27][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[27][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[3][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[3][9].isFxSf = FIXED_SET_SF;
								
							}
							else
							{
								sfSchdlPtr[19][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[19][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[15][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS1;  
								sfSchdlPtr[11][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[11][9].action = SF_INTF_MEAS1;  
								sfSchdlPtr[7][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[7][9].action = SF_INTF_MEAS1;
                                sfSchdlPtr[19][8].sfType = singleSfType;
								sfSchdlPtr[19][9].sfType = singleSfType;
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
                                sfSchdlPtr[11][8].sfType = singleSfType;
								sfSchdlPtr[11][9].sfType = singleSfType;
                                sfSchdlPtr[7][8].sfType = singleSfType;
								sfSchdlPtr[7][9].sfType = singleSfType;
								sfSchdlTab[19][8].nodeId = MEAS_N_ID;
								sfSchdlTab[19][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[11][8].nodeId = MEAS_N_ID;
								sfSchdlTab[11][9].nodeId = MEAS_N_ID;
								sfSchdlTab[7][8].nodeId = MEAS_N_ID;
								sfSchdlTab[7][9].nodeId = MEAS_N_ID;
								sfSchdlTab[19][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[19][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[11][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[11][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 8;
						    break;
						case 4:
							if(half_flag)
							{
								sfSchdlPtr[31][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[31][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[29][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[29][9].action = SF_INTF_MEAS1;							
								sfSchdlPtr[27][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[27][9].action = SF_INTF_MEAS1;							
								sfSchdlPtr[25][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[25][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[23][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[23][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[21][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[21][9].action = SF_INTF_MEAS1;
								sfSchdlPtr[3][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[3][9].action = SF_INTF_MEAS3; 
								sfSchdlPtr[1][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[1][9].action = SF_INTF_MEAS3; 	
                                sfSchdlPtr[31][8].sfType = singleSfType;
								sfSchdlPtr[31][9].sfType = singleSfType;
                                sfSchdlPtr[29][8].sfType = singleSfType;
								sfSchdlPtr[29][9].sfType = singleSfType;
                                sfSchdlPtr[27][8].sfType = singleSfType;
								sfSchdlPtr[27][9].sfType = singleSfType;
                                sfSchdlPtr[25][8].sfType = singleSfType;
								sfSchdlPtr[25][9].sfType = singleSfType;
                                sfSchdlPtr[23][8].sfType = singleSfType;
								sfSchdlPtr[23][9].sfType = singleSfType;
                                sfSchdlPtr[21][8].sfType = singleSfType;
								sfSchdlPtr[21][9].sfType = singleSfType;
                                sfSchdlPtr[3][8].sfType = singleSfType;
								sfSchdlPtr[3][9].sfType = singleSfType;
                                sfSchdlPtr[1][8].sfType = singleSfType;
								sfSchdlPtr[1][9].sfType = singleSfType;
								sfSchdlTab[31][8].nodeId = MEAS_N_ID;
								sfSchdlTab[31][9].nodeId = MEAS_N_ID;
								sfSchdlTab[29][8].nodeId = MEAS_N_ID;
								sfSchdlTab[29][9].nodeId = MEAS_N_ID;
								sfSchdlTab[27][8].nodeId = MEAS_N_ID;
								sfSchdlTab[27][9].nodeId = MEAS_N_ID;
								sfSchdlTab[25][8].nodeId = MEAS_N_ID;
								sfSchdlTab[25][9].nodeId = MEAS_N_ID;
								sfSchdlTab[23][8].nodeId = MEAS_N_ID;
								sfSchdlTab[23][9].nodeId = MEAS_N_ID;
								sfSchdlTab[21][8].nodeId = MEAS_N_ID;
								sfSchdlTab[21][9].nodeId = MEAS_N_ID;
								sfSchdlTab[3][8].nodeId = MEAS_N_ID;
								sfSchdlTab[3][9].nodeId = MEAS_N_ID;
								sfSchdlTab[1][8].nodeId = MEAS_N_ID;
								sfSchdlTab[1][9].nodeId = MEAS_N_ID;								
								sfSchdlTab[31][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[31][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[29][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[29][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[27][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[27][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[25][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[25][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[23][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[21][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[21][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[3][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[3][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[1][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[1][9].isFxSf = FIXED_SET_SF;
							}
							else
							{
								sfSchdlPtr[19][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[19][9].action = SF_INTF_MEAS1;	
								sfSchdlPtr[17][8].action = SF_INTF_MEAS0;
								sfSchdlPtr[17][9].action = SF_INTF_MEAS1;							
								sfSchdlPtr[15][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[15][9].action = SF_INTF_MEAS3;  
								sfSchdlPtr[13][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[13][9].action = SF_INTF_MEAS3;  
								sfSchdlPtr[11][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[11][9].action = SF_INTF_MEAS3; 
								sfSchdlPtr[9][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[9][9].action = SF_INTF_MEAS3;  							
								sfSchdlPtr[7][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[7][9].action = SF_INTF_MEAS3;  
								sfSchdlPtr[5][8].action = SF_INTF_MEAS2;
								sfSchdlPtr[5][9].action = SF_INTF_MEAS3; 
                                sfSchdlPtr[19][8].sfType = singleSfType;
								sfSchdlPtr[19][9].sfType = singleSfType;
                                sfSchdlPtr[17][8].sfType = singleSfType;
								sfSchdlPtr[17][9].sfType = singleSfType;
                                sfSchdlPtr[15][8].sfType = singleSfType;
								sfSchdlPtr[15][9].sfType = singleSfType;
                                sfSchdlPtr[13][8].sfType = singleSfType;
								sfSchdlPtr[13][9].sfType = singleSfType;
                                sfSchdlPtr[11][8].sfType = singleSfType;
								sfSchdlPtr[11][9].sfType = singleSfType;
                                sfSchdlPtr[9][8].sfType = singleSfType;
								sfSchdlPtr[9][9].sfType = singleSfType;
                                sfSchdlPtr[7][8].sfType = singleSfType;
								sfSchdlPtr[7][9].sfType = singleSfType;
                                sfSchdlPtr[5][8].sfType = singleSfType;
								sfSchdlPtr[5][9].sfType = singleSfType;
								sfSchdlTab[19][8].nodeId = MEAS_N_ID;
								sfSchdlTab[19][9].nodeId = MEAS_N_ID;
								sfSchdlTab[17][8].nodeId = MEAS_N_ID;
								sfSchdlTab[17][9].nodeId = MEAS_N_ID;
								sfSchdlTab[15][8].nodeId = MEAS_N_ID;
								sfSchdlTab[15][9].nodeId = MEAS_N_ID;
								sfSchdlTab[13][8].nodeId = MEAS_N_ID;
								sfSchdlTab[13][9].nodeId = MEAS_N_ID;
								sfSchdlTab[11][8].nodeId = MEAS_N_ID;
								sfSchdlTab[11][9].nodeId = MEAS_N_ID;
								sfSchdlTab[9][8].nodeId = MEAS_N_ID;
								sfSchdlTab[9][9].nodeId = MEAS_N_ID;
								sfSchdlTab[7][8].nodeId = MEAS_N_ID;
								sfSchdlTab[7][9].nodeId = MEAS_N_ID;
								sfSchdlTab[5][8].nodeId = MEAS_N_ID;
								sfSchdlTab[5][9].nodeId = MEAS_N_ID;	
								sfSchdlTab[19][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[19][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[17][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[17][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[15][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[13][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[13][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[11][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[11][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[9][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[9][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[7][9].isFxSf = FIXED_SET_SF;
								sfSchdlTab[5][8].isFxSf = FIXED_SET_SF;
								sfSchdlTab[5][9].isFxSf = FIXED_SET_SF;
							}
							measSfCnt += 16;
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

    }

	return measSfCnt;


}





static void nw_c_tx_schdl(u8 half_flag, u16 sfNum)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u16 totSf = sfNum; 
    u32 totW = 0;
    u16 calcTotSf = 0;
    u32 nodeW[MAX_NODE_NUM] = {0};
    u8 sortN[MAX_NODE_NUM] = {0};
    u16 nodeSfCnt[MAX_NODE_NUM] = {0}; 
    u16 reqSfCnt[MAX_NODE_NUM] = {0}; 
    u8 rfStart = 0;
    u8 rfEnd = 0;
    u8 n,p,rfi,sfi,i,rf;
    u8 surf = 0;
    u8 vNum = 0;


    if(totSf == 0)
        return;

    for (n = 1; n < max_node_cnt; n++) 
    {
        nodeW[n] = calc_node_w(&sfReq[1][n]);
        totW += nodeW[n];
        
        for (p = 0; p < PRIORITY_CNT; p++) 
        {
            reqSfCnt[n] += sfReq[1][n].reqSfNum[p];
        }
    }

    if(totW == 0)
        return;
    


    for (n = 1; n < max_node_cnt; n++) 
    {
		if (nodeW[n] == 0)
			continue;

		nodeSfCnt[n] = (u16)((u64)nodeW[n] * totSf/ totW);
		nodeSfCnt[n] = (nodeSfCnt[n] > reqSfCnt[n]) ? reqSfCnt[n] : nodeSfCnt[n];

        if((calcTotSf + nodeSfCnt[n]) > totSf)
        {
            nodeSfCnt[n] -= ((calcTotSf + nodeSfCnt[n]) - totSf);
            calcTotSf += nodeSfCnt[n];
            break;
        }
        calcTotSf += nodeSfCnt[n];
    }


    surf = totSf - calcTotSf;
    vNum = sort_node_by_w(sortN, nodeW, 1);

    while(surf > 0)
    {
        //for (i = 1; i < max_node_cnt && surf > 0; i++) 
        for (i = 1; (i < vNum) && (surf > 0); i++) 
        {
            n = sortN[i];
            if (nodeSfCnt[n] < reqSfCnt[n]) 
            { 
                nodeSfCnt[n]++;
                calcTotSf++;
                surf--;
            }
        }
    }


    

    if(half_flag == 0)
    {
        rfStart = HALF1_START_RF;
        rfEnd = HALF1_END_RF;
    }
    else
    {
        rfStart = HALF2_START_RF;
        rfEnd = HALF2_START_RF + 15;
    }



    p = 0;
    i = 1;
    for(rf = rfStart; rf <= rfEnd; rf++)
    {
        rfi = rf % 32;

        for (sfi = 0; sfi < 10; sfi++) 
        {
			if (calcTotSf == 0)
				return;
			
			if (   (sfSchdlTab[rfi][sfi].nodeId != CENTER_NODE_ID)
				|| (sfSchdlTab[rfi][sfi].isFxSf == 1))
                continue;

            for (; p < PRIORITY_CNT; )
            {
                //for (; i < max_node_cnt; ) 
                for(; i < vNum; )
				{
                    n = sortN[i];
                    if (nodeSfCnt[n] > 0 && sfReq[1][n].reqSfNum[p] > 0) 
                    {
                        sfSchdlPtr[rfi][sfi].action = SF_TX_DATA;
                        sfSchdlPtr[rfi][sfi].nodeId = n + 1;
                        sfSchdlTab[rfi][sfi].targetN = n + 1;

                        nodeSfCnt[n]--;
                        sfReq[1][n].reqSfNum[p]--;
                        calcTotSf--;
                        break;
                    }

                    i++;
                }

                if(i == vNum)
                {
                    p++;
                    i = 1;
                }
                else
                {
                    break;
                }
                
            }
        }
    }

    
}


#if 0
static void nw_set_sf_action(u8 half_flag)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
	u8 myNodeId = get_own_node_id();
	u8 nodeId = 0;
	u8 rfStart = 0;
	u8 rfEnd = 0;
	u8 rfi,sfi,rf;

    if(half_flag == 0)
	{
        rfStart = HALF1_START_RF;
		rfEnd = HALF1_END_RF;
	}
	else
	{
        rfStart = HALF2_START_RF;
		rfEnd = HALF2_START_RF + 15;
	}

	
    for (rf = rfStart; rf <= rfEnd; rf++) 
	{
		rfi = rf % 32;

		for(sfi = 0; sfi < 10; sfi++)
		{
            if((sfSchdlTab[rfi][sfi].nodeId != 0) && (sfSchdlPtr[rfi][sfi].action == SF_NO_ACTION))
            {
                if(sfSchdlTab[rfi][sfi].nodeId == myNodeId)
                {

                }
				else if(sfSchdlTab[rfi][sfi].nodeId == CENTER_NODE_ID)
				{

				}
				else
				{

				}
				sfSchdlPtr[rfi][sfi].sfType = PHY_SF_TYPE_MAX;  /////////

				

				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][1].action = SF_TX_DATA;
					sfSchdlPtr[rfi][1].nodeId = CENTER_NODE_ID;				
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_DATA;
					sfSchdlPtr[rfi][1].nodeId = nodeId;	
				}
				else
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][1].nodeId = nodeId;	
				}
            }
		}


    }
	
}
#endif





//CentreNode: generate band_conf sdu and put in nw sdu buffer
static u16 nw_gen_band_confirm_sdu(u8 *sdu, u8 half_flag, u8 method)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u32 i = 0, j = 0;
    u8 rfi = 0, sfi = 0, rf = 0;
    u8 rfStart = 0, rfEnd = 0;
    u32 *mapPtr = TX_NULL;
    u8  *ptr = (u8 *)sdu;
    u8 idx = 0;
    u32 value = 0;

    if(sdu == TX_NULL)
		return 0;
	
    if(half_flag == 0)
    {
        rfStart = HALF1_START_RF;
		rfEnd = HALF1_END_RF;		
	}
	else
	{
        rfStart = HALF2_START_RF;
        rfEnd = HALF2_START_RF + 15;
	}

    memset(ptr, 0, BAND_CONF_MAX_LEN - 4);

	
    (*ptr++) = (u8)NW_BANDWIDTH_GRANT;
    (*ptr++) = (u8)((get_radio_frame_sn() & 0x1f) + (u8)((get_superframe_sn() & 0x7) << 5));
    (*ptr++) = (u8)((method & 0x0f) + ((half_flag & 0x0f) << 4));

    mapPtr = (u32 *)ptr;
    ptr += 20;
  
    idx = 0;
    if(method == 0)  //broadcast
    {
        for(rf = rfStart; rf <= rfEnd; rf++)
        {
            rfi = rf % 32;

			for(sfi = 0; sfi < 10; sfi++)
			{
                if((sfSchdlTab[rfi][sfi].nodeId != 0) && (sfSchdlTab[rfi][sfi].isFxSf != FIXED_SET_SF))
				{
					//i = idx >> 5;
					//j = 1L << (idx % 32);

                    GET_MAP_IND(idx,i,j);
					
					*(mapPtr + i) |= j;
					//(*ptr++) = ((sfSchdlTab[rfi][sfi].nodeId == CENTER_MASK_ID)? CENTER_NODE_ID : sfSchdlTab[rfi][sfi].nodeId);
					(*ptr++) = sfSchdlTab[rfi][sfi].nodeId;
                    (*ptr++) = ((sfSchdlTab[rfi][sfi].nodeId == CENTER_NODE_ID) || (sfSchdlTab[rfi][sfi].nodeId == CENTER_MASK_ID))? sfSchdlPtr[rfi][sfi].nodeId : CENTER_NODE_ID;
				}

				idx++;
				
			}
        }
    }
    else  //unicast
    {   	
       plLog(ERR, "DYN_SF_SCHDL: Method %d isn't supported. \n", method);

    }

#define TS_P

    #ifdef TS_P
    j=0;
    for(i = 0;i<5; i++)
    {
        value = (u32)(*(mapPtr+i));
        j += count_set_bits(value);
    }

    u16 len = (j << 1) + 20 + 3;

    if(len != (ptr-sdu))
    {
        plLog(ERR, "DisMatch:  calc len = %d , return len = %d \n", len, (ptr-sdu));
    }
    #endif

    return (ptr-sdu);
}


static void ha_sf_check(u8 half_flag, u8* sSf, u8* rfMark)
{
    u8 rf, rfi, rfStart, rfEnd, sfi, idx;
    u8 flag = 0;
    u8 fin = 0;
    u16 totSf = 0;
    u8 surSf = *sSf;


    if(half_flag == 0)
    {
        rfStart = HALF1_START_RF;
        rfEnd = HALF1_END_RF;
    }
    else
    {
        rfStart = HALF2_START_RF;
        rfEnd = HALF2_START_RF + 15;
    }

    memset(chSfCnt, 0, sizeof(chSfCnt));

    for(rf = rfStart; rf <= rfEnd; rf++)
    {
        rfi = rf % 32;

        for(sfi = 0; sfi < 10; sfi++)
        {
            if((sfSchdlTab[rfi][sfi].nodeId != 0) && (sfSchdlTab[rfi][sfi].isFxSf != FIXED_SET_SF))
            {
                if(sfSchdlTab[rfi][sfi].nodeId == CENTER_NODE_ID)
                {
                    idx = sfSchdlTab[rfi][sfi].targetN - 1;
                    
                    if(haSfCnt[0][idx]++  == HARQ_RTT)
                    {
                        sfSchdlTab[rfi][sfi].nodeId = sfSchdlTab[rfi][sfi].targetN;
                        sfSchdlTab[rfi][sfi].targetN = CENTER_NODE_ID;

                        haSfCnt[0][idx] = 0;
                        haSfCnt[1][idx] = 0;

                        chSfCnt[0][idx]--;
                        chSfCnt[1][idx]++;
                        totSf++;
                    }
                }
                else
                {
                    idx = sfSchdlTab[rfi][sfi].nodeId - 1;
                    
                    if(haSfCnt[1][idx]++ == HARQ_RTT)
                    {
                        sfSchdlTab[rfi][sfi].targetN = sfSchdlTab[rfi][sfi].nodeId;
                        sfSchdlTab[rfi][sfi].nodeId = CENTER_NODE_ID;

                        haSfCnt[0][idx] = 0;
                        haSfCnt[1][idx] = 0;

                        chSfCnt[1][idx]--;
                        chSfCnt[0][idx]++;
                        totSf++;
                    }
                }
            }    
        }
    }

    


    if((surSf > 0) && (totSf > 0))
    {
        for(rf = *rfMark; rf <= rfEnd; rf++)
        {
            rfi = rf % 32;

            if((surSf == 0) || (totSf == 0) || (fin == 1))
            {
                break;
            }

            for(sfi = 0; sfi < 10; sfi++)
            {
                if((surSf == 0) || (totSf == 0) || (fin == 1))
                {
                    break;
                }
                
                flag = 0;
                
                if(sfSchdlTab[rfi][sfi].nodeId == 0)
                {
                    for(idx = 1; idx < max_node_cnt; idx++)
                    {
                        if(chSfCnt[0][idx] < 0)
                        {
                            if((haSfCnt[0][idx] + 1) != HARQ_RTT)
                            {
                                sfSchdlTab[rfi][sfi].nodeId = CENTER_NODE_ID;
                                sfSchdlTab[rfi][sfi].targetN = idx + 1;

                                haSfCnt[0][idx]++;
                                chSfCnt[0][idx]++;
                                totSf--;
                            }
                            else
                            {
                                sfSchdlTab[rfi][sfi].targetN = CENTER_NODE_ID;
                                sfSchdlTab[rfi][sfi].nodeId = idx + 1;

                                haSfCnt[0][idx] = 0;
                                haSfCnt[1][idx] = 0;

                                chSfCnt[1][idx]++;
                            }
                            
                            flag = 1;
                            
                            surSf--;
                            *rfMark = rfi;
                            break;
                            
                        }
                        else if(chSfCnt[1][idx] < 0)
                        {
                            if((haSfCnt[1][idx] + 1) != HARQ_RTT)
                            {
                                sfSchdlTab[rfi][sfi].targetN = CENTER_NODE_ID;
                                sfSchdlTab[rfi][sfi].nodeId = idx + 1;

                                haSfCnt[1][idx]++;
                                chSfCnt[1][idx]++;
                                totSf--;
                            }
                            else
                            {
                                sfSchdlTab[rfi][sfi].nodeId = CENTER_NODE_ID;
                                sfSchdlTab[rfi][sfi].targetN = idx + 1;

                                haSfCnt[0][idx] = 0;
                                haSfCnt[1][idx] = 0;

                                chSfCnt[0][idx]++;
                            }
                            flag = 1;
                            
                            surSf--;
                            *rfMark = rfi;
                            break;
                        }
                    }

                    if(flag == 0)
                    {
                        fin = 1;
                    }
                }
            }

        }
    }

    *sSf = surSf;

}


//cntr and sub 
void nw_set_sf_type(u8 half_flag)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
	//u8 myNodeId = get_own_node_id();
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;  //1st
    u8 lastSfType = PHY_SF_TYPE_2;   //last
	u8 midSfType = PHY_SF_TYPE_8;    //middle
	u8 singleSfType = PHY_SF_TYPE_1;
	//u8 lastRfIdx = 0;
	//u8 lastSfIdx = 0;
	u8 nextRfIdx = 0;
	u8 nextSfIdx = 0;
	u8 rfStart = 0;
	u8 rfEnd = 0;
	u8 rfi = 0, sfi = 0, rf = 0;
	u8 lastFlag = 0;
	u8 nextFlag = 0;

    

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
	

    if(half_flag == 0)
    {
        rfStart = HALF1_START_RF;
		rfEnd = HALF1_END_RF;		
	}
	else
	{
        rfStart = HALF2_START_RF;
		rfEnd = HALF2_START_RF + 15;
	}


    for(rf = rfStart; rf <= rfEnd; rf++)
    {
        rfi = rf % 32;

		for(sfi = 0; sfi < 10; sfi++)
		{
            nextFlag = 0;

			if(sfSchdlTab[rfi][sfi].nodeId == CENTER_MASK_ID)
			{
                sfSchdlPtr[rfi][sfi].sfType = singleSfType;
				lastFlag = 1;
				continue;
			}

			if(    (sfSchdlTab[rfi][sfi].isFxSf == FIXED_SET_SF)
				|| (sfSchdlTab[rfi][sfi].nodeId == 0) )
			{
                lastFlag = 1;
				continue;
			}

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
			}
			else
			{
                nextRfIdx = rfi;
				nextSfIdx = sfi + 1;
			}

			if(    (sfSchdlTab[nextRfIdx][nextSfIdx].isFxSf == FIXED_SET_SF)
				|| (sfSchdlTab[nextRfIdx][nextSfIdx].nodeId == 0)
				|| (sfSchdlTab[nextRfIdx][nextSfIdx].nodeId == CENTER_MASK_ID) )
			{
                nextFlag = 1;
			}
			else if(    (sfSchdlTab[rfi][sfi].nodeId != sfSchdlTab[nextRfIdx][nextSfIdx].nodeId)
				|| ((sfSchdlTab[rfi][sfi].nodeId == CENTER_NODE_ID) && (sfSchdlTab[rfi][sfi].targetN != sfSchdlTab[nextRfIdx][nextSfIdx].targetN)) )
			{
				nextFlag = 1;
			}
				

			if(lastFlag == 1) 
			{
                if(nextFlag == 1)
                {
                    sfSchdlPtr[rfi][sfi].sfType = singleSfType;					
                }
				else
				{
                    sfSchdlPtr[rfi][sfi].sfType = firstSfType;
					lastFlag = 0;
				}
			}
			else
			{
                if(nextFlag == 1)
                {
                    sfSchdlPtr[rfi][sfi].sfType = lastSfType;
					lastFlag = 1;
					
                }
				else
				{
                    sfSchdlPtr[rfi][sfi].sfType = midSfType;
				}
			}		
		}
   }


}






void nw_scheduler_init(void) 
{
	localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
	u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
	u8 myNodeId = get_own_node_id();	
	u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;  //1st
    u8 lastSfType = PHY_SF_TYPE_2;   //last
	u8 singleSfType = PHY_SF_TYPE_1;
	u8 beaSingleSfType = PHY_SF_TYPE_1;
	u8 rfi = 0, sfi = 0;
	u8 nodeId = 0;

    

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

	
	nw_reset_schdl_table();



    for (rfi = 0; rfi < 32; rfi++) 
	{
        //if (!is_rf_in_half(rfi, half_flag)) 
			//continue;

        if ((rfi >= 0 && rfi <= 3) || (rfi >= 16 && rfi <= 19)) 
		{
            sfSchdlTab[rfi][0].nodeId = CENTER_NODE_ID;
            sfSchdlTab[rfi][1].nodeId = CENTER_NODE_ID;
			sfSchdlTab[rfi][0].isFxSf = FIXED_SET_SF;
			sfSchdlTab[rfi][1].isFxSf = FIXED_SET_SF;
			
            if(myNodeId == CENTER_NODE_ID)
            {
				sfSchdlPtr[rfi][0].action = SF_TX_BEACON_SF0;
				sfSchdlPtr[rfi][1].action = SF_TX_BEACON_SF1;
				sfSchdlPtr[rfi][0].nodeId = B_NODE_ID;
				sfSchdlPtr[rfi][1].nodeId = B_NODE_ID;
				
            }
			else
			{
				sfSchdlPtr[rfi][0].action = SF_RX_BEACON;
				sfSchdlPtr[rfi][1].action = SF_RX_BEACON;  
				sfSchdlPtr[rfi][0].nodeId = CENTER_NODE_ID;
				sfSchdlPtr[rfi][1].nodeId = CENTER_NODE_ID;				
			}
			
			sfSchdlPtr[rfi][0].sfType = firstSfType;
			sfSchdlPtr[rfi][1].sfType = lastSfType;
			
        }
		

        if ((rfi >= 4) && (rfi <= 15))
		{
            nodeId = rfi - SF0_IN_0_HALF_OFF; 
            if (nodeId <= max_node_cnt) 
			{
                sfSchdlTab[rfi][0].nodeId = nodeId;
				sfSchdlTab[rfi][0].isFxSf = FIXED_SET_SF;
				
				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][0].action = SF_TX_BEACON_SF0;
					sfSchdlPtr[rfi][0].nodeId = B_NODE_ID;				
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    if(oneHopMap & (1L << (nodeId - 1)))
                    {
                        sfSchdlPtr[rfi][0].action = SF_RX_BEACON;
                    }
					else
					{
					    sfSchdlPtr[rfi][0].action = SF_DETECT_PSS;
					}
					sfSchdlPtr[rfi][0].nodeId = nodeId;	
				}
				else
				{
                    sfSchdlPtr[rfi][0].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][0].nodeId = nodeId;	
				}
				sfSchdlPtr[rfi][0].sfType = beaSingleSfType;
            }

			nodeId = rfi + SF1_IN_0_HALF_OFF;
		    if (nodeId <= max_node_cnt) 
			{
		        sfSchdlTab[rfi][1].nodeId = nodeId;
                sfSchdlTab[rfi][1].isFxSf = FIXED_SET_SF;
				
				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][1].action = SF_TX_DATA;
					sfSchdlPtr[rfi][1].nodeId = CENTER_NODE_ID;				
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_DATA;
					sfSchdlPtr[rfi][1].nodeId = nodeId;	
				}
				else
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][1].nodeId = nodeId;	
				}
				sfSchdlPtr[rfi][1].sfType = singleSfType;
						
		    }
			
        }
		

        if (rfi >= 20 && rfi <= 31) 
		{
            nodeId = rfi - SF1_IN_1_HALF_OFF;
            if (nodeId <= max_node_cnt) 
			{
                sfSchdlTab[rfi][1].nodeId = nodeId;
                sfSchdlTab[rfi][1].isFxSf = FIXED_SET_SF;
				
				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][1].action = SF_TX_DATA;
					sfSchdlPtr[rfi][1].nodeId = CENTER_NODE_ID;				
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_DATA;
					sfSchdlPtr[rfi][1].nodeId = nodeId;	
				}
				else
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][1].nodeId = nodeId;	
				}
				sfSchdlPtr[rfi][1].sfType = singleSfType;
            }

			nodeId = rfi - SF0_IN_1_HALF_OFF;
			if (nodeId <= max_node_cnt) 
			{
		        sfSchdlTab[rfi][0].nodeId = nodeId;
                sfSchdlTab[rfi][0].isFxSf = FIXED_SET_SF;
				
				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][0].action = SF_TX_BEACON_SF0;
					sfSchdlPtr[rfi][0].nodeId = B_NODE_ID;				
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    if(oneHopMap & (1L << (nodeId - 1)))
                    {
                        sfSchdlPtr[rfi][0].action = SF_RX_BEACON;
                    }
					else
					{
					    sfSchdlPtr[rfi][0].action = SF_DETECT_PSS;
					}
					sfSchdlPtr[rfi][0].nodeId = nodeId;	
				}
				else
				{
                    sfSchdlPtr[rfi][0].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][0].nodeId = nodeId;	
				}
				sfSchdlPtr[rfi][0].sfType = beaSingleSfType;

	        }

        }
    }

    for (rfi = 0; rfi < 32; rfi++) 
	{
        for (sfi = 0; sfi < 10; sfi++) 
		{
            if (sfSchdlTab[rfi][sfi].nodeId == 0) 
			{
				fixSfNumHalf[get_half_idx(rfi)]++;
				freeSfTotal++;
            }
        }
    }

}




u8 nw_set_fixed_sf_and_act(u8 half_flag, u16 supf)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
    u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 myNodeId = get_own_node_id();
    u8 gapType = lNodeInfosPtr->gapType;  
    u8 firstSfType = PHY_SF_TYPE_7;  //1st
    u8 lastSfType = PHY_SF_TYPE_2;   //last
    u8 singleSfType = PHY_SF_TYPE_1;
    u8 beaSingleSfType = PHY_SF_TYPE_1;
    u8 nodeId = 0;
    u8 rfStart = 0;
    u8 rfEnd = 0;
    u8 rfi = 0;
    u8 rf = 0;

    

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

	

	if(half_flag == 0)
	{
        rfStart = HALF1_START_RF;
		rfEnd = HALF1_END_RF;

		memset(&sfSchdlTab[rfStart][0], 0, 160 * (sizeof(sfSchdlTab_t)));
		memset(&sfSchdlPtr[rfStart][0], 0, 160 * (sizeof(sf_schdl_t)));
		
	}
	else
	{
        rfStart = HALF2_START_RF;
		rfEnd = HALF2_START_RF + 15;
		
		memset(&sfSchdlTab[rfStart][0], 0, 120 * (sizeof(sfSchdlTab_t)));
		memset(&sfSchdlTab[0][0], 0, 40 * (sizeof(sfSchdlTab_t)));
		
		memset(&sfSchdlPtr[rfStart][0], 0, 120 * (sizeof(sf_schdl_t)));
		memset(&sfSchdlPtr[0][0], 0, 40 * (sizeof(sf_schdl_t)));
	}


  for (rf = rfStart; rf <= rfEnd; rf++) 
	{
        //if (!is_rf_in_half(rf, half_flag)) 
			//continue;

		rfi = rf % 32;

        if ((rfi >= 0 && rfi <= 3) || (rfi >= 16 && rfi <= 19)) 
		{
            sfSchdlTab[rfi][0].nodeId = CENTER_NODE_ID;
            sfSchdlTab[rfi][1].nodeId = CENTER_NODE_ID;
			sfSchdlTab[rfi][0].isFxSf = FIXED_SET_SF;
			sfSchdlTab[rfi][1].isFxSf = FIXED_SET_SF;

            if(myNodeId == CENTER_NODE_ID)
            {
			    sfSchdlPtr[rfi][0].action = SF_TX_BEACON_SF0;
				sfSchdlPtr[rfi][1].action = SF_TX_BEACON_SF1;
				sfSchdlPtr[rfi][0].nodeId = B_NODE_ID;
				sfSchdlPtr[rfi][1].nodeId = B_NODE_ID;
				
            }
			else
			{
  			    sfSchdlPtr[rfi][0].action = SF_RX_BEACON;
				sfSchdlPtr[rfi][1].action = SF_RX_BEACON;  
				sfSchdlPtr[rfi][0].nodeId = CENTER_NODE_ID;
				sfSchdlPtr[rfi][1].nodeId = CENTER_NODE_ID;
			}
			
			sfSchdlPtr[rfi][0].sfType = firstSfType;
			sfSchdlPtr[rfi][1].sfType = lastSfType;
			
        }
		

        if ((rfi >= 4) && (rfi <= 15))
		{
            nodeId = rfi - SF0_IN_0_HALF_OFF; 
            if (nodeId <= max_node_cnt) 
			{
                sfSchdlTab[rfi][0].nodeId = nodeId;
				sfSchdlTab[rfi][0].isFxSf = FIXED_SET_SF;
				
				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][0].action = SF_TX_BEACON_SF0;
					sfSchdlPtr[rfi][0].nodeId = B_NODE_ID;
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    if(oneHopMap & (1L << (nodeId - 1)))
                    {
                        sfSchdlPtr[rfi][0].action = SF_RX_BEACON;
                    }
					else
					{
					    sfSchdlPtr[rfi][0].action = SF_DETECT_PSS;
					}
					sfSchdlPtr[rfi][0].nodeId = nodeId;
				}
				else
				{
                    sfSchdlPtr[rfi][0].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][0].nodeId = nodeId;
				}
				sfSchdlPtr[rfi][0].sfType = beaSingleSfType;
            }

			nodeId = rfi + SF1_IN_0_HALF_OFF;
		    if (nodeId <= max_node_cnt) 
			{
		        sfSchdlTab[rfi][1].nodeId = nodeId;
				sfSchdlTab[rfi][1].isFxSf = FIXED_SET_SF;

				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][1].action = SF_TX_CTRL_DATA;
					sfSchdlPtr[rfi][1].nodeId = CENTER_NODE_ID;
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_BEACON; //SF_RX_DATA;
					sfSchdlPtr[rfi][1].nodeId = nodeId;
				}
				else
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][1].nodeId = nodeId;
				}
				sfSchdlPtr[rfi][1].sfType = singleSfType;
						
		    }
			
        }
		

        if (rfi >= 20 && rfi <= 31) 
		{
            nodeId = rfi - SF1_IN_1_HALF_OFF;
            if (nodeId <= max_node_cnt) 
			{
                sfSchdlTab[rfi][1].nodeId = nodeId;
				sfSchdlTab[rfi][1].isFxSf = FIXED_SET_SF;

				if(myNodeId == nodeId)
				{
					sfSchdlPtr[rfi][1].action = SF_TX_CTRL_DATA; //SF_TX_DATA;
					sfSchdlPtr[rfi][1].nodeId = CENTER_NODE_ID;
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_BEACON;  //SF_RX_DATA;
					sfSchdlPtr[rfi][1].nodeId = nodeId;
				}
				else
				{
                    sfSchdlPtr[rfi][1].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][1].nodeId = nodeId;
				}
				sfSchdlPtr[rfi][1].sfType = singleSfType;
            }

			nodeId = rfi - SF0_IN_1_HALF_OFF;
			if (nodeId <= max_node_cnt) 
			{
		        sfSchdlTab[rfi][0].nodeId = nodeId;
				sfSchdlTab[rfi][0].isFxSf = FIXED_SET_SF;

				if(myNodeId == nodeId)
				{
                    sfSchdlPtr[rfi][0].action = SF_TX_BEACON_SF0;
					sfSchdlPtr[rfi][0].nodeId = B_NODE_ID;
				}
				else if(myNodeId == CENTER_NODE_ID)
				{
                    if(oneHopMap & (1L << (nodeId - 1)))
                    {
                        sfSchdlPtr[rfi][0].action = SF_RX_BEACON;
                    }
					else
					{
					    sfSchdlPtr[rfi][0].action = SF_DETECT_PSS;
					}
					sfSchdlPtr[rfi][0].nodeId = nodeId;
				}
				else
				{
                    sfSchdlPtr[rfi][0].action = SF_RX_NO_ACTION;
					sfSchdlPtr[rfi][0].nodeId = nodeId;
				}
				sfSchdlPtr[rfi][0].sfType = beaSingleSfType;

	        }

        }
		
    }

	return nw_set_meas_sf(half_flag, supf);
	
}





void nw_sf_scheduler(u8 half_flag) 
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    //u32 oneHopMap = get_neighbour_list()->nListFor1HopMap;
    u8 remain_subframe = fixSfNumHalf[half_flag];  //freeSfTotal; 
    u32 total_network_weight = 0;
    u32 node_weight[MAX_NODE_NUM] = {0};
    s32 node_alloc_cnt[MAX_NODE_NUM] = {0};
    s32 node_req_total[MAX_NODE_NUM] = {0};
    u8 sorted_node[MAX_NODE_NUM] = {0};
    u8 rfStart = 0;
    u8 rfEnd = 0;
    u8 rfMark = 0;
    u8 measSfCnt = 0;
    u8 n,p,rfi,sfi,i,rf,find;
    u32 alloc_tot = 0;
    u8 resl = 0;
    u8 *cfmSdu = TX_NULL;
    //int status = TX_SUCCESS;
    u16 sfNum0 = 0;
    u8 vNum = 0;



    measSfCnt = nw_set_fixed_sf_and_act(half_flag, get_superframe_sn());
    remain_subframe -= measSfCnt;

    memset(sdu_buff, 0, sizeof(sdu_buff));
    if(remain_subframe == 0)
    {
        return;
    }
    memset(chSfCnt, 0, sizeof(chSfCnt));

    for (n = 1; n < max_node_cnt; n++) 
    {
        for(p = 0; p < PRIORITY_CNT; p++) 
        {
            sfReq[0][0].reqSfNum[p] += sfReq[1][n].reqSfNum[p];
            sfReq[0][0].retxCnt[p] = (sfReq[1][n].retxCnt[p] > sfReq[0][0].retxCnt[p])? sfReq[1][n].retxCnt[p] : sfReq[0][0].retxCnt[p];

            node_req_total[n] += sfReq[0][n].reqSfNum[p];
        } 
        node_weight[n] = calc_node_w(&sfReq[0][n]);
        total_network_weight += node_weight[n];
        alloc_tot += node_req_total[n];
    }

    for(p = 0; p < PRIORITY_CNT; p++) 
    {
        node_req_total[0] += sfReq[0][0].reqSfNum[p];
    }

    node_weight[0] = calc_node_w(&sfReq[0][0]);
    total_network_weight += node_weight[0];
    alloc_tot += node_req_total[0];
    

    if (total_network_weight == 0) 
    {
        return;
    }



    if(alloc_tot <= remain_subframe)
    {
        for (n = 0; n < max_node_cnt; n++) 
        {
            node_alloc_cnt[n] = node_req_total[n];
        }

        vNum = sort_node_by_w(sorted_node, node_weight, 0);
    }
    else
    {
        alloc_tot = 0;
        for (n = 0; n < max_node_cnt; n++) 
        {
            node_alloc_cnt[n] = (u16)((u64)node_weight[n] * remain_subframe / total_network_weight);
            
            node_alloc_cnt[n] = (node_alloc_cnt[n] > node_req_total[n])? node_req_total[n] : node_alloc_cnt[n];

            alloc_tot += node_alloc_cnt[n];
        }


        resl = remain_subframe - alloc_tot;

        if(resl > 0)
        {
            vNum = sort_node_by_w(sorted_node, node_weight, 0);
            
            for (i = 0; i < max_node_cnt && resl > 0; i++) 
            {
                n = sorted_node[i];
                while((node_alloc_cnt[n] < node_req_total[n]) && (resl > 0))
                { 
                    node_alloc_cnt[n]++;
                    alloc_tot++;
                    resl--;
                }
            }
        }
		else
		{
			vNum = sort_node_by_w(sorted_node, node_weight, 0);
		}

        for (n = 0; n < max_node_cnt; n++) 
        {
            node_req_total[n] = node_alloc_cnt[n];
        }
    }

#if 0
    for(i=0; i<vNum; i++)
    {
        n = sorted_node[i];
        plLog(INF, "Dynamic SF alloc result: Node[%d] = %d \n", n+1, node_alloc_cnt[n]);
    }
#else
    plLog(INF, "Dynamic SF alloc result1: vNum = %d, alloc_tot = %d , remain_subframe = %d, Node1 = %d , Node2 = %d, Node3 = %d, Node4 = %d \n", 
                vNum, alloc_tot, remain_subframe, node_alloc_cnt[0], node_alloc_cnt[1], node_alloc_cnt[2], node_alloc_cnt[3]);
#endif



    sfNum0 = node_alloc_cnt[0];


    if(half_flag == 0)
    {
        rfStart = HALF1_START_RF;
        rfEnd = HALF1_END_RF;
    }
    else
    {
        rfStart = HALF2_START_RF;
        rfEnd = HALF2_START_RF + 15;
    }


    p = 0;
    find = 0;
    i = 0;

    for(rf = rfStart; rf <= rfEnd; rf++)
    {
        rfi = rf % 32;

        for (sfi = 0; sfi < 10; sfi++) 
        {
            if(alloc_tot == 0)
            {
                goto EXIT_SCHEDULER;
            }

            if ((sfSchdlTab[rfi][sfi].nodeId != 0) || (sfSchdlTab[rfi][sfi].isFxSf))
                continue;

            for (; p < PRIORITY_CNT; )
            {
                //for (; i < max_node_cnt; ) 
                for(; i < vNum; )
                {
                    n = sorted_node[i];
                    if (node_alloc_cnt[n] > 0 && sfReq[0][n].reqSfNum[p] > 0) 
                    {
                        sfSchdlTab[rfi][sfi].nodeId = n + 1;

                        //sfSchdlPtr[rfi][sfi].sfType = PHY_SF_TYPE_MAX;  /////////
                        //sfSchdlTab[rfi][sfi].prior = p;
                        if(n > 0)
                        {
                            sfSchdlPtr[rfi][sfi].action = SF_RX_DATA;
                            sfSchdlPtr[rfi][sfi].nodeId = sfSchdlTab[rfi][sfi].nodeId;
                            sfSchdlTab[rfi][sfi].targetN = CENTER_NODE_ID;
                        }

                        node_alloc_cnt[n]--;
                        alloc_tot--;
                        sfReq[0][n].reqSfNum[p]--;
                        remain_subframe--;
                        rfMark = rfi;
                        find = 1;
                        break;
                    }
                    i++;
                }

                if(find)
                {
                    find = 0;
                    break;
                }
                else
                {
                    i = 0;
                    p++;
                }
            }
        }
    }



    

EXIT_SCHEDULER:
    nw_c_tx_schdl(half_flag, sfNum0);
	
    plLog(INF,"rfMask = %d \r\n", rfMark);

    ha_sf_check(half_flag, &remain_subframe, &rfMark);



    //change SF_NO_ACTION to SF_RX_NO_ACTION   for all not allocated sf

    plLog(INF, "Surplus [%d] sfs in [%d] half of superframe \n", remain_subframe, half_flag);
    s32 sfCnt = 0;
    for(n = 1; n < max_node_cnt; n++)
    {
        sfCnt += chSfCnt[0][n];
        node_req_total[n] += chSfCnt[1][n];
    }

    node_req_total[0] += sfCnt;

    

    plLog(INF, "Dynamic SF alloc result2: half_flag: %d, remain_subframe = %d, Node1 = %d , Node2 = %d, Node3 = %d, Node4 = %d \n", 
                half_flag, remain_subframe, node_req_total[0], node_req_total[1], node_req_total[2], node_req_total[3]);

#if 0  //#ifndef WIN32
    status = osalBlockGetApi((void **)&cfmSdu, NW_SDU_BLOCK, MAX_NW_SDU_SIZE, 0, __func__,__LINE__);
    if(status != TX_SUCCESS)
    {
        plLog(ERR, "fun:%s, sduPool memory alloc fail. \n", __func__);
        return 0;
    }
#else
    cfmSdu = &sdu_buff[4];
    sdu_buff[0] = 0;
#endif


    bConfLen = nw_gen_band_confirm_sdu(cfmSdu, half_flag, 0);

    if(bConfLen > 23)
    {
        sdu_buff[0] = 1;
		plLog(INF, "sf_sched len = %d \n", bConfLen);
    }


#if 0   //#ifndef WIN32
    if(len>0)
    {
        // put beacon sdu into tx_mac QUE.
        put_ctlmsg_inbuff(NW_BANDWIDTH_REQUEST, cfmSdu, len);
        get_local_node_infos()->ctrlDataTxByte += len; //update
        get_local_node_infos()->ctrlDataClear = 0;
    }
    else
    {
        plLog(ERR, "To generate band_confirm sdu is fail! \n");
    }
#endif


    //master needn't to set action
    //nw_set_sf_action(half_flag);  

    nw_set_sf_type(half_flag);

    memset(sfReq, 0, sizeof(sfReq));
    //memset(sfMap, 0, sizeof(sfMap));
}


extern void put_ctlmsg_inbuff(nw_sdu_type_t msgid, void * msg, u16 size);
u8 nw_pre_band_conf_sdu(void)
{
    int status = TX_SUCCESS;
    u8* sdu = TX_NULL;
    
    //status = osalBlockGetApi((void **)&sdu, NW_SDU_BLOCK, sizeof(sdu_buff), 0, __func__,__LINE__);
	status = osalBlockGetApi((void **)&sdu, SDU_BLOCK, sizeof(sdu_buff), 0, __func__,__LINE__);
    if(status != TX_SUCCESS)
    {
        plLog(ERR, "fun:%s, sduPool memory alloc fail. \n", __func__);
        return 0;
    }

    if(sdu_buff[0])
    {
        memcpy((void *)sdu, &sdu_buff[4], bConfLen);

        // put sdu into tx_mac QUE.
        put_ctlmsg_inbuff(NW_BANDWIDTH_GRANT, sdu, bConfLen);
		ctrlSfNum++;
        //get_local_node_infos()->ctrlDataTxByte += bConfLen; //update
        //get_local_node_infos()->ctrlDataClear = 0;
        return 1;
    }
    else
    {
        status = osalBlockPutApi((void*)sdu,__func__,__LINE__);
        plLog(ERR, "To prepare band confirm sdu is unsuccessful ! \n");
        return 0;
    }
}


//subNode:   set schdl table based on rxed band_confirm SDU
s8 nw_set_schdl_table(void* sduPtr, u8 radioF)
{
    nwSduIndMsg_t* body = (nwSduIndMsg_t *)sduPtr;
    u8* ptr = &body->aucData[0];   //get payload of nw sdu    
	localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    sf_schdl_t (*sfSchdlPtr)[10] = &(lNodeInfosPtr->sfAssignMap[0]);
	u8 myNodeId = get_own_node_id();
	u8 rfStart = 0, rfEnd = 0;
	u8 half_flag = 0;
    u8 halfFlag = 0;
	u8 method = 0;
	u8 i,rfi,sfi,rf;
	u32 idx = 0, j = 0;
	u32* wPtr = TX_NULL;
    u16 alloc_sf[24] = {0};

	

	if(sduPtr == TX_NULL)
		return -1;

	if(myNodeId == CENTER_NODE_ID) 
		return -1;

    if(*ptr++ != NW_BANDWIDTH_GRANT)
		return -1;

    /*! source node id is error. */
    if((u8)body->stMacRxhdr.srcID != CENTER_NODE_ID)
    {
        plLog(ERR, "func:%s, source nodeId is error ! \r\n",__func__);
        return -1;
    }


    if((radioF < 15) && (radioF >= 0))
    {
        halfFlag = 0;

        if(radioF >= 4)
        {
            plLog(WARN, "To rx band confirm msg is too late! \n");
        }
    }
    else
    {
        halfFlag = 1;

        if(radioF >= 20)
        {
            plLog(WARN, "To rx band confirm msg is too late! \n");
        }
    }

	ptr++;
	method = (*ptr) & 0x0f;	
	half_flag = ((*ptr++) & 0xf0) >> 4;

    if(halfFlag != half_flag)
    {
        plLog(ERR, "Half_flags between sdu and rf are conflicting ! \n");
        return -1;
    }

    if(bConfCnt > 0)
    {
        bConfCnt++;
        return -1;
    }

	wPtr = (u32*)ptr;
	ptr += 20;

	if(half_flag == 0)
    {
        rfStart = HALF1_START_RF;
		rfEnd = HALF1_END_RF;		
	}
	else
	{
        rfStart = HALF2_START_RF;
		rfEnd = HALF2_START_RF + 15;
	}

	if(method == 0)
	{
        idx = 0;
		for(rf = rfStart; rf <= rfEnd; rf++)
        {
            rfi = rf % 32;

			for(sfi = 0; sfi < 10; sfi++)
			{
                i = idx >> 5;
				j = 1L << (idx % 32);

				if((*(wPtr + i )) & j)
				{
                    sfSchdlTab[rfi][sfi].nodeId = *ptr++;
                    sfSchdlTab[rfi][sfi].targetN = *ptr++;
                    alloc_sf[sfSchdlTab[rfi][sfi].nodeId - 1]++;

                    if(    (sfSchdlTab[rfi][sfi].nodeId == CENTER_NODE_ID) 
						|| (sfSchdlTab[rfi][sfi].nodeId == CENTER_MASK_ID))
                    {
                        if(sfSchdlTab[rfi][sfi].targetN != myNodeId)
                        {
                            sfSchdlPtr[rfi][sfi].action = SF_RX_NO_ACTION;
							sfSchdlPtr[rfi][sfi].nodeId = CENTER_NODE_ID;
                        }
						else
						{
                            sfSchdlPtr[rfi][sfi].action = SF_RX_DATA;
							sfSchdlPtr[rfi][sfi].nodeId = CENTER_NODE_ID;
						}
					}
					else if(myNodeId == sfSchdlTab[rfi][sfi].nodeId)
					{
	                    sfSchdlPtr[rfi][sfi].action = SF_TX_DATA;
						sfSchdlPtr[rfi][sfi].nodeId = sfSchdlTab[rfi][sfi].targetN;				
					}
					else
					{
	                    sfSchdlPtr[rfi][sfi].action = SF_RX_NO_ACTION;
						sfSchdlPtr[rfi][sfi].nodeId = sfSchdlTab[rfi][sfi].nodeId;	
					}					
				}
				idx++;
				
			}
        }
	}	
	else
	{
 
	}

    plLog(INF, "Dynamic SF alloc result from master: Node1 = %d , Node2 = %d, Node3 = %d, Node4 = %d \n", 
                alloc_sf[0], alloc_sf[1], alloc_sf[2], alloc_sf[3]);

    bConfCnt++;
	return half_flag;
}

void nw_clr_bConfCnt(void)
{
    bConfCnt = 0;
}


//CentreNode: rxed band_req SDU that txed from subnode
void nw_sf_req_s_rx_hdl(void * sduPtr)
{
    nwSduIndMsg_t* body = (nwSduIndMsg_t *)sduPtr;
    u8* ptr = &body->aucData[0];   //get payload of nw sdu 
    u8 nodeId = (u8)body->stMacRxhdr.srcID;
	u8 serio = 0;
	u8 tot = 0;
	u8 sfcnt = 0;
	u8 prioMap = 0;
	

	if(sduPtr == TX_NULL)
		return;

    if( (nodeId == 0) || (nodeId == 1) || (nodeId > max_node_cnt) )
    {
        plLog(ERR, "source nodeId is error ! \r\n");
        return;
    }

    if(*ptr++ != NW_BANDWIDTH_REQUEST)
		return;


	serio = *ptr++;
    tot = *ptr++;
	prioMap = *ptr++;

	for(u8 i = 0; i < 3; i++)
	{
        if(prioMap & (1 << i))
        {
            sfReq[0][nodeId-1].reqSfNum[i] = *ptr++;
            sfReq[0][nodeId-1].retxCnt[i] = *ptr++;
            sfcnt += sfReq[0][nodeId-1].reqSfNum[i];
        }
	}

    if(sfcnt != tot)
    {
        plLog(ERR, "serio: %d, NodeId: %d, Request sf number %d isn't equit with total sf num %d of all priority! \n", serio, nodeId, tot, sfcnt);
    }
}



//CentreNode:  rxed band_demand msg that sent by local mac of centrenode
void nw_sf_req_msg_hdl(TX_NW_SF_REQ_MSG_S* msgBody)
{
    u8 nodeCnt = msgBody->dstNodeNum;
	sf_request_t *sfReqPtr = msgBody->sfReqEle;
	u8 tNodeId = 0;
	u8 map = 0;
    u16 totSf = 0;
	

	for(u8 i = 0; i< nodeCnt; i++)
	{
        tNodeId = sfReqPtr->dstNodeId;
		map = sfReqPtr->prioMap;
		
		for(u8 p = 0; p < PRIORITY_CNT; p++)
		{
            if(map & (1<<p))
            {
                sfReq[1][tNodeId-1].reqSfNum[p] = sfReqPtr->reqSfNum[p];
				sfReq[1][tNodeId-1].retxCnt[p] = sfReqPtr->retxNum[p];
                totSf += sfReq[1][tNodeId-1].reqSfNum[p];
            }			
		}
		sfReqPtr++;
	}

    plLog(INF, "Master, Request sf numbers of all priority of all N node = %d! \n", totSf);
}




//centreNode: rx from centra's txmac when ctrl sdus are txed.
void nw_sf_tx_fin_msg_hdl(TX_NW_SF_TX_FINISH_MSG_S* msgBody)
{
    u8 map = msgBody->prioMap;

    
	if (get_own_node_id() != 1)
        return;
	
	if (map & (1<<3))
    {
        ctrlSfNum -= msgBody->sfNum[3];
		//get_local_node_infos()->ctrlDataTxByte = 0;
		//get_local_node_infos()->ctrlDataClear = 1;
        //get_local_node_infos()->ctrlSfReqNum -= msgBody->sfNum[3];
    }
}

extern ra_st  nw_st;
void nw_get_sf_schdl_infos_dyn(u8 sfIdx,u8 rfIdx,u16 supfIdx, sf_schdl_t* sf_schdl)
{
    //topo_t *topoPtr = get_topology();
    //u32 connectMap = topoPtr->connectMap[get_own_node_id() - 1];
    neighborList_t* nListPtr = get_neighbour_list();
    u32 oneHopMap = nListPtr->nListFor1HopMap;
    u8 myNodeId = get_own_node_id();


    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    sf_schdl_t* ptr = sf_schdl;
    ptr->ctrlKind = sfSchdlPtr[rfIdx][sfIdx].ctrlKind;

    if((default_nw_type == NW_D2D) || (default_nw_type == NW_STAR))
    {
        switch(sfSchdlPtr[rfIdx][sfIdx].action)
        {
            case SF_DETECT_PSS:
				if(0 != (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1))))
				{
                    sfSchdlPtr[rfIdx][sfIdx].action = SF_RX_BEACON;
				}
				
                ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
				ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;	
				break;

			case SF_RX_BEACON:
				if(    (0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))) 
					&& (1 == myNodeId) && (sfIdx == 0))
				{
                    sfSchdlPtr[rfIdx][sfIdx].action = SF_DETECT_PSS;
					ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
				}
                else if( (0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))) && (sfIdx == 1) )
                {
                    ptr->action = SF_RX_NO_ACTION;
                }
				else
				{
				    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
			    }
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
				ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
				break;

			case SF_TX_DATA:
				if( (nw_st < NW_BE_RUNNING) || (0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))))
				{
					ptr->action = SF_RX_NO_ACTION;
				}
				else
				{
                    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
				}
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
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
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
				ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
				break;

            case SF_TX_CTRL_DATA:
                if( (nw_st < NW_BE_RUNNING) || (0 == (oneHopMap & (1L<<(sfSchdlPtr[rfIdx][sfIdx].nodeId-1)))) )
				{
                    ptr->action = SF_RX_NO_ACTION;
				}
				else
				{
                    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
				}
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
				ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
				break;


            case SF_TX_BEACON_SF0:
			case SF_TX_BEACON_SF1:
			    ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
				if(nw_st < NW_W_UPDATE_RECV_WIN)
				{
                    ptr->action = SF_RX_NO_ACTION;
				}
				else
				{
                    //u8 tNodeId = (myNodeId == 1)? 2 : 1;
					if(sfSchdlPtr[rfIdx][sfIdx].action == SF_TX_BEACON_SF1)
                    {
						//if(get_local_node_infos()->ctrlDataTxByte > 0)
						if(1)
                        {
                            ptr->action = SF_TX_CTRL_DATA;
                            //get_local_node_infos()->ctrlDataTxByte = 0;
                            //get_local_node_infos()->ctrlDataClear = 1;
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
                #if 0
                u8 measPeriod = 1<<(intfParamInfos.idxOfIntfAdj); 
                
				if(((supfIdx % measPeriod) < (measPeriod-1)) && (intfParamInfos.intfAdjParaFlag == 1))
				{
		            switch(intfParamInfos.numOfDectPerSupFrm)
		            {
		                case 0:   //1/4
							if(supfIdx % 4 != 0)
							{
		                        if( (sfSchdlTab[rfIdx][sfIdx] == myNodeId) && (nw_st >= NW_BE_RUNNING) )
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
                
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
				ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
                #else
                
                if(intfParamInfos.intfAdjParaFlag == 0)
                {
                    ptr->action = SF_RX_NO_ACTION;
                }
                else
                {
                    ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
                }
                
                ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
                ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
                
                #endif

				break;
				
			default :
				ptr->action = sfSchdlPtr[rfIdx][sfIdx].action;
				ptr->nodeId = sfSchdlPtr[rfIdx][sfIdx].nodeId;
				ptr->sfType = sfSchdlPtr[rfIdx][sfIdx].sfType;
				break;					
        }

        plLog(TRC, "schdl: rf.sf:%d.%d,action:%d,targetId:%d,sfType:%d \r\n", rfIdx,sfIdx,ptr->action,ptr->nodeId,ptr->sfType);

    }

}
#endif










