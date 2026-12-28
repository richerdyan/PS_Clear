/**
 ****************************************************************************************
 *
 * @file beacon.c
 *
 * @brief The generation and analysis of beacon frame.
 *
 * Copyright (C) Inspur Group. 2024-
 *
 ****************************************************************************************
 */



/*
 * INCLUDE FILES
 ****************************************************************************************
 */
#include   <stdio.h>
#include "beacon.h"
#include "nw_buffer.h"
#include "pl_log.h"

#include "mac_common.h"
#include "nw_network_timing.h"
#include "nw_access.h"
#include "ps_sw_config.h"
#include "nw_sf_scheduler.h"
#include "nw_resource_grant.h"
#include "intf_param_infos.h"
#include "intf_dec_handle.h"
#ifdef DYN_SF_SCHDL
#include "nw_sf_scheduler_dyn.h"
#endif
extern u8 get_l1c_sf(void);
extern u8 get_l1c_sfn(void);
extern u16 get_l1c_superframe(void);
//#include "os_porting.h"


#ifdef COEXIST_OPTI_EN
extern coexist_cont_t coexist;
#endif

 
 




/*
 * DEFINES
 ****************************************************************************************
 */
#undef THIS_MODULE
 #define THIS_MODULE           MODULE_NW
 
 
 
//#define plLog(level, format, ...)  printf(format, ##__VA_ARGS__)
 
 
 
 
/*
 * CONSTANTS and Static variable DEFINITION
 *****************************************************************************************
 */
static u16 beacon_len = 0;

supFrameRecStru_t supFrameRecStru = {0};
 
 
 
/*
 * LOCAL FUNCTIONS DEFINITION
 ****************************************************************************************
 */
  _NO_INSTRUMENT_  
void update_local_node_time(u16 supf, u8 rf, u8 subf)
{
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();

    lNodeInfosPtr->superFrame = supf;
    lNodeInfosPtr->radioFrame = rf; 
    lNodeInfosPtr->subframe = subf;
}






 
 
 
 
/*
 * EXPORTED FUNCTION DEFINITIONS
 ****************************************************************************************
 */

/**
  ****************************************************************************************
  * @brief To generate Network Configure and Management SDU.
  *
  * @param[in] sduPtr               sdu buffer pointer
  * @param[in] macAddrListflag      if mac address of all active node is included into sdu.
  * @param[in] timingEstFlag        if timing infos is included into sdu.
  * @param[in] ctrlSfSchdlFlag      if schedule infos of node mesh content is in sdu.
  *
  * @return length of beacon
  ****************************************************************************************
  */
#ifndef ANTI_INTERFERE
u32 nw_beacon_generate(void* sduPtr, u8 macAddrListFlag, u8 timingEstFlag, u8 ctrlSfSchlFlag)
{
    u32 i, j;
    //u32 status = 0;
    u32 nodeheartbeat = 0;
    //u32 octetCnt = 0;
    u32 nodeNum = 0;
    u32 nodeId = get_own_node_id();
    u32 oneHopNeighborBitmap = 0;
    neighborList_t* nListPtr = get_neighbour_list();

    u8* octetPtr = NULL;
    void* srcPtr = NULL;

    beacon_segment0_stru* segPtr1 = NULL;
    beacon_segment2_stru* segPtr2 = NULL;
    beacon_segment4_stru* segPtr4 = NULL;
    beacon_segment5_stru* segPtr5 = NULL;

    //if(osalMutexPend(&topoUsingSem) != TX_SUCCESS)

	if(sduPtr == TX_NULL)
		return 0;
    octetPtr = (u8*)sduPtr;
    *octetPtr++ = NW_CONFIG_AND_MAGEMENT;
#if 1
	if(nodeId==1)
    {
	    //if(default_nw_type == NW_MESH_D2D)
        //{
		    *octetPtr++ = ((default_nw_type & 0x0f)<<4) | (default_d2d_sf_config & 0x0f);
        //}
		//else
		//{
            //*octetPtr++ = 0;
		//}
    }
#endif

    /*! Packaged local node infos in beacon. */
    segPtr1 = (beacon_segment0_stru*)octetPtr;
    srcPtr = (void*)get_local_node_infos();
    segPtr1->band = 0; //((localNodeInfos_t*)srcPtr)->freqBand;
    //local beacon info generate before send on sf0, so rf for beacon need+1
    segPtr1->rfn = (((localNodeInfos_t*)srcPtr)->radioFrame + 1) % 32;
    segPtr1->superFrameN = (segPtr1->rfn == 0) ? 
        ((localNodeInfos_t*)srcPtr)->superFrame + 1 : ((localNodeInfos_t*)srcPtr)->superFrame;    
    segPtr1->ctrlSfConf = ((localNodeInfos_t*)srcPtr)->ctrlSfConf;
    segPtr1->txPower = ((localNodeInfos_t*)srcPtr)->txPower;

    segPtr1->timingAdjPeriod = ((localNodeInfos_t*)srcPtr)->taSyncPeriod;       
    segPtr1->hasMacAddrList = ((macAddrListFlag > 0) ? 1 : 0);

    segPtr1->hasTimingInfos = ((timingEstFlag > 0) ? 1 : 0);
    segPtr1->hasSchdlInfos = ((ctrlSfSchlFlag > 0) ? 1 : 0);

    segPtr1->maxNodeNum = max_node_cnt;

    octetPtr = (u8*)(segPtr1 + 1) - 1; ///< align to beacon_segment0_stru ->reserved0

    /*! packaged own mac address. */
    if (macAddrListFlag == 0)
    {
        memcpy(octetPtr, ((localNodeInfos_t*)srcPtr)->mac, 6);
        octetPtr += 6;
    }
        
    /*! packaged heartbeat of active node. */
    srcPtr = (void*)get_topology();

    segPtr1->topoUpdNo = ((topo_t*)srcPtr)->topoUpgIdx & 0x0f;

    memcpy(octetPtr, ((topo_t*)srcPtr)->heartBeatTim, max_node_cnt << 1);
    octetPtr += (max_node_cnt << 1);

    nodeheartbeat = ((topo_t*)srcPtr)->heartbeat;

    *((u32*)octetPtr) = nodeheartbeat;
    octetPtr += 4;

    /*! Record own 1 hop neighbor node. */
    oneHopNeighborBitmap = ((topo_t*)srcPtr)->connectMap[nodeId-1];

    /*! packaged topology infos. */
    for (i = 0; i < max_node_cnt; i++)
    {
        if (nodeheartbeat & (1 << i))
        {
            /*! Fill mac address in beacon. */
            if (macAddrListFlag > 0)
            {
                memcpy(octetPtr, &(((topo_t*)srcPtr)->mac[i]), 6);
                octetPtr += 6;
            }

            segPtr2 = (beacon_segment2_stru*)octetPtr;

            segPtr2->payloadLvl = ((topo_t*)srcPtr)->payloadLvl[i];
            segPtr2->fatherNodeId = ((topo_t*)srcPtr)->fatherNodeId[i];
            segPtr2->role = ((topo_t*)srcPtr)->role[i];
            if(i != (nodeId-1))
			{
                segPtr2->taAdj2CentraNode = ((topo_t*)srcPtr)->taBaseCentra[i];
			}
			else
			{
                segPtr2->taAdj2CentraNode = get_local_node_infos()->txTaAdj;
			}
            //segPtr2->taAdj2CentraNode = ((topo_t*)srcPtr)->taBaseCentra[i];
            segPtr2->oneHopNeighborBitmap = ((topo_t*)srcPtr)->connectMap[i];

            octetPtr = (u8*)(segPtr2 + 1);

            for (j = 0; j < max_node_cnt; j++)
            {
                if (((topo_t*)srcPtr)->connectMap[i] & (1 << j))
                {
                    (*octetPtr++) = ((topo_t*)srcPtr)->topoEle[i][j].snr & 0xff;
                    (*octetPtr++) = (((topo_t*)srcPtr)->topoEle[i][j].snr >> 8) & 0xff;
                    (*octetPtr++) = ((topo_t*)srcPtr)->topoEle[i][j].delayRx & 0xff;
                    (*octetPtr++) = (((topo_t*)srcPtr)->topoEle[i][j].delayRx >> 8) & 0xff;
					if((i+1) == nodeId)
					{
                        plLog(ERR, "Send snr to targetId:%d, snr:%d \n", (j+1), ((topo_t*)srcPtr)->topoEle[i][j].snr);
					}
                }
            }
            nodeNum++;
        }
    }

    srcPtr = (void*)get_local_node_infos();
    segPtr4 = (beacon_segment4_stru*)octetPtr;

    /*! Filled own schedule infos. */
    segPtr4->contendIntv = ((localNodeInfos_t*)srcPtr)->schdlInfos.minIntvBetween2CtrlSf & 0x0f;
    segPtr4->nextCtrlSfNum = ((localNodeInfos_t*)srcPtr)->schdlInfos.nextCompeteSfIndx & 0x0fff;

    segPtr4 += 1;

    /*! Fill schedule infos of 1 hop neighbor node. */
    if (ctrlSfSchlFlag > 0)
    {
        for (j = 0; j < max_node_cnt; j++)
        {
            if (oneHopNeighborBitmap & (1 << j))
            {
                srcPtr = (void*)get_1_hop_neighbour_infos(j+1);
                segPtr4->contendIntv = ((nNodefor1Hop_t*)srcPtr)->schdlInfos.minIntvBetween2CtrlSf & 0x0f;
                segPtr4->nextCtrlSfNum = ((nNodefor1Hop_t*)srcPtr)->schdlInfos.nextCompeteSfIndx & 0x0fff;

                segPtr4 += 1;
            }
        }
    }

    octetPtr = (u8 *)segPtr4;

    /*! Fill the delay flag in beacon.*/
    *((u32 *)octetPtr) = nListPtr->flagDelayN2L;
    *((u32 *)(octetPtr+4)) = nListPtr->flagXN2L;
    octetPtr += 8;

    /*! reset flag.*/
    nListPtr->flagDelayN2L = 0;
    nListPtr->flagXN2L = 0;

    /*! Fill timing adjustment */
    segPtr5 = (beacon_segment5_stru*)octetPtr;

    if (timingEstFlag > 0)
    {
        for (j = 0; j < max_node_cnt; j++)
        {
            if (oneHopNeighborBitmap & (1 << j))
            {
                srcPtr = (void*)get_1_hop_neighbour_infos(j+1);
                segPtr5->delayN2L = ((nNodefor1Hop_t*)srcPtr)->delayN2L;
                segPtr5->xN2L = ((nNodefor1Hop_t*)srcPtr)->xN2L;
                segPtr5++;
            }
        }
    }

    octetPtr = (u8*)segPtr5;

#ifdef COEXIST_OPTI_EN
	beacon_segment8_stru* seg8= (beacon_segment8_stru*)octetPtr;
	plLog(INF, "coexist: %d %d %d %d %d %d:%d seq %d",coexist.beacon_sent_count,coexist.beacon_trigger_start,
		coexist.master_slave_synced,coexist.master_synced_slave_start,coexist.master_sync_root_start,coexist.fram_offset,
		coexist.offset_in_frame,coexist.seq);
	encode_coexist_IE_and_conf((u8 *)seg8);
	octetPtr += sizeof(beacon_segment8_stru);
#endif

    /*! return size of beacon sdu. */
    beacon_len = (octetPtr - (u8*)sduPtr);
    return beacon_len;
}


/**
  ****************************************************************************************
  * @brief Do with beacon sdu rxed from rxmac.
  *
  * @param[in] sduPtr        content pointer, include mac pdu infos and payload of nw sdu.
  * @param[in] length        length of msg body.
  *
  ****************************************************************************************
  */

u8 nw_beacon_receive_hdl(void* sduPtr, u32 length)
{
    nwSduIndMsg_t* body = (nwSduIndMsg_t *)sduPtr;
    //macRxheader_t* pduHdr = (macRxheader_t *)(&(body->stMacRxhdr));
    neighborList_t* nListPtr = get_neighbour_list();   ///< neighbor list
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    topo_t* topoPtr = get_topology();    
    u8* sdu = &body->aucData[0];   //get payload of nw sdu
    u16 curSuperf = get_superframe_sn(); 
    u8  curRf = get_radio_frame_sn();
    u8  curSf = get_subframe_sn();
    u8 myNodeId = get_own_node_id();
    nNodefor1Hop_t* nNodeInfosPtr = NULL;
    nNodefor2Hop_t* twoHopNodeInfosPtr = NULL;
    beacon_segment0_stru * seg0 = NULL;
    beacon_segment2_stru * seg2 = NULL;
    beacon_segment4_stru * seg4 = NULL;
    beacon_segment5_stru * seg5 = NULL;
	#ifdef COEXIST_OPTI_EN
	beacon_segment8_stru * seg8 = NULL;
	#endif
    u16 heartBeatTim=0, recSuperf=0, rxSuperf=0;   ///< l is for local, n is for neighbor.
    //u16* shortPtr = NULL;
    u8 macAddrListFlag;

    u8 timingEstFlag, ctrlSfSchlFlag;

    u8 recRadiof=0, rxRadiof=0, recSubf=0, rxSubf=0;  
    u32 nodeUpgMap = 0;
    u32 heartBeat = 0;
    u32 connectMap = 0;
    u8 i, j;
    u8 nodeId = 0;   
    u32 flagDelayN2L = 0;
    u32 flagXN2L = 0;
    u8 upFlag = 0;
    
	if(sduPtr == TX_NULL)
		return DECODE_FIELD_ERR;
        
    /*! If it isn't nwConfigAndMgt sdu, directly quit. */
    if (*sdu != NW_CONFIG_AND_MAGEMENT)
    {
        plLog(ERR, "It isn't Beacon. \r\n");
        return DECODE_FIELD_ERR;
    }
    nodeId = (u8)body->stMacRxhdr.srcID;  ///< get neighbor nodeId

    /*! source node id is error. */
    if( (nodeId == 0) || (nodeId > max_node_cnt) )
    {
        plLog(ERR, "source nodeId is error ! \r\n");
        return NODEID_ERR;
    }

#if 1
    if(nodeId == 1)
	{        
	    u8 nw_type = (*(sdu+1)) >> 4;;
	    u8 sf_config = (*(sdu+1)) & 0x0f;

		if(nw_type != default_nw_type) 
		{
            upFlag += 1;
			default_nw_type = nw_type;
		}
		

        if((nw_type == NW_MESH_D2D) && (sf_config != default_d2d_sf_config))				
        {
            upFlag += 1;
			default_d2d_sf_config = sf_config;
		}
		
		seg0 = (beacon_segment0_stru*)(sdu + 2);
    }
	else
	{
	    seg0 = (beacon_segment0_stru*)(sdu + 1);
	}
	
#else	

    seg0 = (beacon_segment0_stru*)(sdu + 1);
#endif

    /*! update local node infos based on father node */
    if (nodeId == lNodeInfosPtr->fatherNodeId)
    {
        //lNodeInfosPtr->freqBand = seg0->band;
        lNodeInfosPtr->ctrlSfConf = seg0->ctrlSfConf;
        lNodeInfosPtr->txPower = seg0->txPower;
        lNodeInfosPtr->taSyncPeriod = seg0->timingAdjPeriod;
        if(max_node_cnt != seg0->maxNodeNum)
        {
            plLog(INF,"max_node_cnt: old:%d, new:%d. \n", max_node_cnt, seg0->maxNodeNum);
            max_node_cnt = seg0->maxNodeNum;
			upFlag += 1;          
        }

        plLog(TRC, "node %d is my father node. \r\n", nodeId);

        /*! When super frame or radio frame sn isn't equal with value that is keeped by local node */
        if (seg0->superFrameN != lNodeInfosPtr->superFrame)
        {
            plLog(ERR, "Super frame sn isn't equal to local stored sn! %u,%u,%u,%u\r\n",
                seg0->rfn, lNodeInfosPtr->radioFrame, seg0->superFrameN, lNodeInfosPtr->superFrame);
            /*! update local superf and radiof, and Compensate time difference, such as heartBeatTim of nList or topo. */
            supFrameRecStru.superFrameFlag = 1;             
            supFrameRecStru.oldRadioFrameSn = lNodeInfosPtr->radioFrame;            
            supFrameRecStru.oldSuperFrameSn = lNodeInfosPtr->superFrame;
            supFrameRecStru.newSuperFrameSn = ((seg0->rfn == 31)? (seg0->superFrameN + 1) : seg0->superFrameN);
            supFrameRecStru.newRadioFrameSn = (seg0->rfn + 1) % 32;             
        }
    }

	if(upFlag)
	{
	    #if defined(DYN_SF_SCHDL)
        nw_scheduler_init();
        #elif defined(DYNAMIC_SF_ALLOC)
        nw_resource_grant_init(max_node_cnt);
        #else
	    nw_sf_schdl_table_calc(max_node_cnt);	
		if(default_nw_type != NW_MESH_D2D)
		{
	        nw_tx_rx_sf_schdl((u8)(curRf/RF_NUM_IN_REGION), RF_NUM_IN_REGION, 1); 
		}
        #endif
	}
    
    /*! get flag from beacon. */
    macAddrListFlag = seg0->hasMacAddrList;

    timingEstFlag = seg0->hasTimingInfos;
    ctrlSfSchlFlag = seg0->hasSchdlInfos;


    sdu = (u8*)(seg0 + 1) - 1;

    if (macAddrListFlag == 0)
    {
        memcpy(&topoPtr->mac[nodeId - 1], sdu, 6);
        sdu += 6;   
    }

    /*! it is a new neighbor, update nListFor1HopMap and heartbeat. */
    if (   ((nListPtr->nListFor1HopMap & (1L << (nodeId - 1))) == 0)
        || ((topoPtr->connectMap[myNodeId - 1] & (1L << (nodeId - 1))) == 0))
    {
        nListPtr->nListUpgIdx = (nListPtr->nListUpgIdx + 1) % 32;    ///< show nlist is updated.
        topoPtr->topoUpgIdx = (topoPtr->topoUpgIdx + 1) % 16;        ///< show topo is updated.
        topoPtr->updateFlag = 1;       ///< topo has changed.
          
        /*! update own 1 hop map and heartbeat and connectMap. */
        nListPtr->nListFor1HopMap |= (1L << (nodeId - 1));            ///< add new neighbor into 1 hop nList.
        topoPtr->heartbeat |= (1L << (nodeId - 1));                   ///< mark that new neighbor is online
        topoPtr->connectMap[myNodeId - 1] = nListPtr->nListFor1HopMap;  ///< set 1 hop neighbor connectMap in topo     
        nListPtr->nListFor2HopMap &= (~(1L << (nodeId - 1)));        ///< clear from 2 hop neighbor list
        plLog(TRC, "node %d is a new 1 hop neighbor. connMap = %x \r\n", nodeId, topoPtr->connectMap[myNodeId - 1]);
    }



    /*! get pointer of neighbor node infos element. */
    nNodeInfosPtr = get_1_hop_neighbour_infos(nodeId);
        
    /*! update the heartbeat time of this neighbor in nList. */
    nNodeInfosPtr->heartBeatTim = ((curSuperf & SUPERF_MASK_IN_HBT) << START_POS_OF_SUPERF_IN_HBT) +
                                  ((curRf & RADIOF_MASK_IN_HBT) << START_POS_OF_RADIOF_IN_HBT) +
                                  ((curSf & SUBF_MASK_IN_HBT) << START_POS_OF_SUBF_IN_HBT);

    plLog(TRC, "Update heartBeatTim: node %d, using Current: superf = %d, radiof = %d, subf = %d. \r\n", 
               nodeId, curSuperf, curRf, curSf);


    /*! update the neighbor node heartBeat time in topo. */
    topoPtr->heartBeatTim[nodeId-1] = nNodeInfosPtr->heartBeatTim;
    /*! need to update this neighbor node infos in local topo. */
    nodeUpgMap |= (1 << (nodeId-1));  
 
    /*! Get rxed heartbeat from beacon. */
    heartBeat = *((u32 *)(sdu + max_node_cnt * 2));    

    /*! Confirm which nodes would be updated. */
    for (i = 0; i < max_node_cnt; i++)
    {
        /*! self and other neighbor nodes */
        if(i != (nodeId-1))
        {
            /*! get heartBeatTim from local topo. */
            heartBeatTim = topoPtr->heartBeatTim[i];
            recSuperf = (heartBeatTim >> START_POS_OF_SUPERF_IN_HBT) & SUPERF_MASK_IN_HBT;
            recRadiof = (heartBeatTim >> START_POS_OF_RADIOF_IN_HBT) & RADIOF_MASK_IN_HBT;
            recSubf = (heartBeatTim >> START_POS_OF_SUBF_IN_HBT) & SUBF_MASK_IN_HBT;

            /*! get heartBeatTim from beacon.*/
            heartBeatTim = (*sdu) + ((*(sdu + 1)) << 8);
            rxSuperf = (heartBeatTim >> START_POS_OF_SUPERF_IN_HBT) & SUPERF_MASK_IN_HBT;
            rxRadiof = (heartBeatTim >> START_POS_OF_RADIOF_IN_HBT) & RADIOF_MASK_IN_HBT;
            rxSubf = (heartBeatTim >> START_POS_OF_SUBF_IN_HBT) & SUBF_MASK_IN_HBT;
                
            /*!
            When node i has been recorded in local topo, or it is a new node, check if heartBeattim in rxed beacon
            is laster than heartBeatTim in local topo. 
            */
            if(  (A_LATER_THAN_B_SRS(rxSuperf, rxRadiof, rxSubf, recSuperf, recRadiof, recSubf) 
                  && (heartBeat & (1L<<i)) != 0
                  && (heartBeatTim != 0xffff) && (topoPtr->heartBeatTim[i] != 0xffff) )
              || ((topoPtr->heartBeatTim[i] == 0xffff) && (heartBeat & (1L<<i))) )
            {
                topoPtr->heartBeatTim[i] = heartBeatTim;   ///< update other node heartbeat time using newest rxed time.
                
                /*! Only marked self is actived in heartbeat. */
                if (i == (myNodeId - 1))
                {
                    topoPtr->heartbeat |= (1L << i);
                }
                /*! Need to update parameter of this neighbor in topo. */
                else
                {
                    nodeUpgMap |= (1<<i);  ///< only need to update other node, not including own, in local topo using rxed topo
                }
            }
            plLog(TRC, "Beacon Node: %d, node: %d, (rxSupf,rxRf,rxSubf) = (%d, %d, %d), (locSupf,locRf,locSubf) = (%d, %d, %d), update: %d.   \r\n", 
                       nodeId,(i+1), rxSuperf, rxRadiof, rxSubf, recSuperf, recRadiof, recSubf, ((nodeUpgMap & (1L<<i))>>i));   
        }   

        /*! move next node heartBeat time */
        sdu += 2;
    }

    /*! skip heartbeat field from beacon. */
    sdu += 4;

    /*! update heartBeat */
    topoPtr->heartbeat |= nodeUpgMap;

    /*! traverse over all node and update accordingly node infos in local topo */
    for (i = 0; i < max_node_cnt; i++)
    {
        if (heartBeat & (1L << i))
        {
            //need to update.
            if (nodeUpgMap & (1L << i))
            {
                if (macAddrListFlag > 0)
                {
                    memcpy(&topoPtr->mac[i], sdu, 6);
                    sdu += 6;
                }

                /*! Point to topo segment of rxed beacon. */
                seg2 = (beacon_segment2_stru*)sdu;

                topoPtr->heartbeat |= (1L << i);       ///< mark it as active node.
                topoPtr->fatherNodeId[i] = seg2->fatherNodeId;
                topoPtr->payloadLvl[i] = seg2->payloadLvl;
                topoPtr->role[i] = seg2->role;
                topoPtr->taBaseCentra[i] = seg2->taAdj2CentraNode;
                if(i == (nodeId-1))
                {
                	nListPtr->node1Hop[i].txTaAdj = seg2->taAdj2CentraNode;
                }
                if(topoPtr->connectMap[i] != seg2->oneHopNeighborBitmap)
                {
                    topoPtr->updateFlag = 1;
                    topoPtr->connectMap[i] = seg2->oneHopNeighborBitmap;
                }
                //topoPtr->connectMap[i] = seg2->oneHopNeighborBitmap;

                sdu = (u8 *)(seg2 + 1);

                /*! updated snr,cqi, delay. */
                for (j = 0; j < max_node_cnt; j++)
                {
                    if (topoPtr->connectMap[i] & (1L << j))
                    {
                        topoPtr->topoEle[i][j].snr = (*sdu) + ((*(sdu + 1)) << 8); //*((u16*)sdu);
						sdu += 2;
                        topoPtr->topoEle[i][j].delayRx = (*sdu) + ((*(sdu + 1)) << 8);
                        sdu += 2;
						if(j == (myNodeId -1))
							plLog(ERR,"rxed snr from targetId:%d, snr:%d \n", (i+1), topoPtr->topoEle[i][j].snr);
                    }                    
                }
            }
            /*! need not to update topo, only skip related fields. */
            else
            {
                // add mac address offset
                if (macAddrListFlag > 0)
                {
                    sdu += 6;
                }

                /*! Point to next node infos segment of rxed beacon. */
                seg2 = (beacon_segment2_stru *)sdu;
                connectMap = seg2->oneHopNeighborBitmap;

                sdu = (u8 *)(seg2 + 1);
                for (j = 0; j < max_node_cnt; j++)
                {
                    if (connectMap & (1L << j))
                    {
                        sdu += 4;
                    }
                }
            }
        }         
    }

    /*! update schedule infos of rxed neighbor node in 1 hop n List. */
    seg4 = (beacon_segment4_stru*)sdu;
    nNodeInfosPtr->schdlInfos.nextCompeteSfIndx = seg4->nextCtrlSfNum;
    nNodeInfosPtr->schdlInfos.minIntvBetween2CtrlSf = seg4->contendIntv;

    /*! move to next node for schedule infos */
    seg4++;

    plLog(TRC, "Before upd, 1_hop_map = %8x, 2_hop_map = %8x. \r\n", 
               nListPtr->nListFor1HopMap, nListPtr->nListFor2HopMap);

    /*! update schedule infos of 2 hop neighbor node*/
    for (i = 0; i < max_node_cnt; i++)
    {
        /*! node i is 1 hop neighbor node of nodeId. */
        if (topoPtr->connectMap[nodeId - 1] & (1L << i)) 
        {
            /*! Simultaneously, node i is also my 1 hop neighbor node. */
            if ((topoPtr->connectMap[myNodeId - 1] & (1L << i)) || (i == (myNodeId - 1)))
            {
                nListPtr->nListFor2HopMap &= (~(1L << i));    ///< clear 2 hop neighbor node bit   

                // schedule infos exits, only skip it, beacause these infos can be rxed by local.
                //if (ctrlSfSchlFlag > 0)
                //{
                    //nNodeInfosPtr = get_1_hop_neighbour_infos(i + 1);   ///< get pointer of 1 hop neighbor  infos base
                    //nNodeInfosPtr->schdlInfos.nextCompeteSfIndx = seg4->nextCtrlSfNum;
                    //nNodeInfosPtr->schdlInfos.minIntvBetween2CtrlSf = seg4->contendIntv;                     
                //}                
            }
            /*! node i is my 2 hop neighbor node. */
            else
            {
                /*! As long as it is't found in a new time, and Maybe it is just removed from nListFor1HopMap 
                by self. So, It should not be in nListFor2HopMap. */
                if ( !( ((nodeUpgMap & (1L << i)) == 0) 
                     && (nListPtr->node1Hop[i].heartBeatTim != topoPtr->heartBeatTim[i])) )
                {
                    nListPtr->nListFor2HopMap |= (1L << i);    ///< marked 2 hop neighbor node

                    if (ctrlSfSchlFlag > 0)

                    {
                        twoHopNodeInfosPtr = get_2_hop_neighbour_infos(i + 1);   ///< get pointer of 2 hop neighbor infos base
                        twoHopNodeInfosPtr->schdlInfos.minIntvBetween2CtrlSf = seg4->contendIntv;
                        twoHopNodeInfosPtr->schdlInfos.nextCompeteSfIndx = seg4->nextCtrlSfNum;                        
                    }

                }
            }

            if (ctrlSfSchlFlag > 0)
            {
                seg4++;
            }

        }
    }

    plLog(TRC, "After upd, 1_hop_map = %8x, 2_hop_map = %8x. \r\n", 
               nListPtr->nListFor1HopMap, nListPtr->nListFor2HopMap);

    /*! handle the delay infos */
    sdu = (u8*)seg4;
    //flagDelayN2L = *((u32*)sdu);
    memcpy(&flagDelayN2L,sdu,4);
    //flagXN2L = *((u32*)(sdu + 4));
    memcpy(&flagXN2L,sdu+4,4);
    
    
    sdu += 8;

    seg5 = (beacon_segment5_stru*)sdu;

    /*! timing infos exits, update it. */

    if (timingEstFlag > 0)
     {
         /*! update timing infos of 1 hop neighbor node */
         for (i = 0; i < max_node_cnt; i++)
         {
             /*! 1 hop neighbor node of my 1 hop neighbor*/
             if (topoPtr->connectMap[nodeId - 1] & (1L << i))
             {
                 //update delay infos from local to Neighbor node 
                 if(i == (myNodeId-1))
                 {
                     nNodeInfosPtr->delayL2N = seg5->delayN2L;   ///< get local to neighbor delay that evulated by neighbor node
                     nNodeInfosPtr->xL2N = seg5->xN2L;
 
                     plLog(INF,"TA:%s:srf,rf,sf(%d,%d,%d),nodeId,myNodeId,nNodeInfos_xL2N,nNodeInfos_xN2L,seg5_xN2L(%d,%d,%d,%d)",__FUNCTION__,get_l1c_superframe(),
              get_l1c_sfn(),get_l1c_sf(),nodeId,myNodeId, nNodeInfosPtr->xL2N,nNodeInfosPtr->xN2L,seg5->xN2L);
                     break;
                 }
                 
                 seg5++;
             }
         }
     }  
#ifdef COEXIST_OPTI_EN
	seg8 = (beacon_segment8_stru*)seg5;
	decode_coexist_IE_and_conf((u8 *)seg8);
#endif	
	calc_sysClkErrX_rcvBeacon(nodeId, flagDelayN2L);
    /*! update ref clk infos based on father node */
    update_TxTaAdj_rcvBeacon(nodeId, flagXN2L, topoPtr->taBaseCentra[nodeId-1]);   //judge fatherid is in function.
    return ACCEPTED_BEACON;

}
#endif
/**
  ****************************************************************************************
  * @brief Do with beacon sdu rxed from rxmac.
  *
  * @param[in] sduPtr        content pointer, include mac pdu infos and payload of nw sdu.
  * @param[in] length        length of msg body.
  *
  ****************************************************************************************
  */
#ifdef ANTI_INTERFERE
u8 nw_beacon_receive_hdl_new(void* sduPtr, u32 length)
{
    nwSduIndMsg_t* body = (nwSduIndMsg_t *)sduPtr;
    //macRxheader_t* pduHdr = (macRxheader_t *)(&(body->stMacRxhdr));
    neighborList_t* nListPtr = get_neighbour_list();   ///< neighbor list
    localNodeInfos_t* lNodeInfosPtr = get_local_node_infos();
    topo_t* topoPtr = get_topology();    
    u8* sdu = &body->aucData[0];   //get payload of nw sdu
    u16 curSuperf = get_superframe_sn(); 
    u8  curRf = get_radio_frame_sn();
    u8  curSf = get_subframe_sn();
    u8 myNodeId = get_own_node_id();
    nNodefor1Hop_t* nNodeInfosPtr = NULL;
    beacon_segment0_stru * seg0 = NULL;
	beacon_segment5_stru * seg5 = NULL;
	beacon_segment6_stru * seg6 = NULL;
	beacon_segment7_stru * seg7 = NULL;
	beacon_fix_freq_set_stru * freqSetPtr = NULL;
	#ifdef COEXIST_OPTI_EN
	beacon_segment8_stru * seg8 = NULL;
	#endif	
    u8 nodeId = (u8)body->stMacRxhdr.srcID;  ///< get neighbor nodeId
    u8 nw_type = 0;
	u8 sf_config = 0;
	u8 upFlag = 0;

	/*! for leave node ,only dispose central node's beacon*/
    if((myNodeId!=1) && (nodeId!=1))
    {
    	return NODEID_ERR;
    }
    //u16* shortPtr = NULL;
    u8 macAddrListFlag;

    u32 nodeUpgMap = 0;
    u32 neighborBitmap = 0; 
    //u32 connectMap = 0;
    u8 i;
    u32 flagDelayN2L = 0;
    u32 flagXN2L = 0;
    
	if(sduPtr == TX_NULL)
		return DECODE_FIELD_ERR;
        
    /*! If it isn't nwConfigAndMgt sdu, directly quit. */
    if (*sdu != NW_CONFIG_AND_MAGEMENT)
    {
        plLog(ERR, "It isn't Beacon. \r\n");
        return DECODE_FIELD_ERR;
    }


    /*! source node id is error. */
    if( (nodeId == 0) || (nodeId > max_node_cnt) )
    {
        plLog(ERR, "source nodeId:%u is error ! \r\n",nodeId);
        return NODEID_ERR;
    }
	
	if(*(sdu+1) != get_networkId())
	{
        plLog(ERR, "Network Id is error ! \r\n");
		return NETID_NOT_EXPECTED;
	}
	plLog(TRC,"anti: networkid %d \n",*(sdu+1));
	if(nodeId == 1)
	{        
        nw_type = (*(sdu+2)) >> 4;
		sf_config = (*(sdu+2)) & 0x0f;

		if(nw_type != default_nw_type) 
		{
            upFlag += 1;
			default_nw_type = nw_type;
		}

        if((nw_type == NW_D2D) && (sf_config != default_d2d_sf_config))				
        {
            upFlag += 1;
			default_d2d_sf_config = sf_config;
		}

		if((nw_type == NW_STAR) && (sf_config != default_star_sf_config))
		{
            upFlag += 1;
			default_star_sf_config = sf_config;
		}

        freqSetPtr = (beacon_fix_freq_set_stru *)(sdu+3);   
		if((freqSetPtr->fixFreqUsedFlag != fixFreqSetFlag) || (freqSetPtr->fixFreqChan != fixedFreqChan))
		{
            hasUptFixFreq = 0;
			fixFreqSetFlag = freqSetPtr->fixFreqUsedFlag;		
			fixedFreqChan = freqSetPtr->fixFreqChan;
			fixFreqStartSupf = freqSetPtr->fixFreqStartSupfN;
		}
		seg0 = (beacon_segment0_stru*)(sdu + 3 + sizeof(beacon_fix_freq_set_stru));
	}
	else
	{
        seg0 = (beacon_segment0_stru*)(sdu + 2);
	}    

    /*! update local node infos based on father node */
    plLog(TRC,"ANTI:node %d is central node. \r\n", nodeId);
    plLog(TRC,"ANTI: seg0  upd0 %d rfn %u suf %d mac %d num %d ctrlsf %d txp %d\r\n",
        seg0->UpdNo,seg0->rfn,seg0->superFrameN,seg0->hasMacAddrList,seg0->maxNodeNum,seg0->ctrlSfConf,seg0->txPower);
    if ((nodeId == lNodeInfosPtr->fatherNodeId)
		|| ((nw_type == NW_D2D) && (nodeId == 1)))
    {
        lNodeInfosPtr->ctrlSfConf = seg0->ctrlSfConf;
        lNodeInfosPtr->txPower = seg0->txPower;
        if((max_node_cnt != seg0->maxNodeNum) && (default_nw_type == NW_STAR))
        {
            plLog(TRC,"max_node_cnt: old:%d, new:%d. \n", max_node_cnt, seg0->maxNodeNum);
            max_node_cnt =(u8)seg0->maxNodeNum;
			upFlag += 1;                 
        }

        plLog(TRC, "node %d is central node. \r\n", nodeId);

        /*! When super frame or radio frame sn isn't equal with value that is keeped by local node */
        if (seg0->superFrameN != lNodeInfosPtr->superFrame)
        {
            plLog(ERR, "Super frame sn isn't equal to local stored sn! %u,%u,%u,%u\r\n",
                seg0->rfn, lNodeInfosPtr->radioFrame, seg0->superFrameN, lNodeInfosPtr->superFrame);
            /*! update local superf and radiof, and Compensate time difference, such as heartBeatTim of nList or topo. */
            supFrameRecStru.superFrameFlag = 1;             
            supFrameRecStru.oldRadioFrameSn = lNodeInfosPtr->radioFrame;            
            supFrameRecStru.oldSuperFrameSn = lNodeInfosPtr->superFrame;
            supFrameRecStru.newSuperFrameSn = ((seg0->rfn == 31)? (seg0->superFrameN + 1) : seg0->superFrameN);
            supFrameRecStru.newRadioFrameSn = (seg0->rfn + 1) % 32;             
        }
    }

	if(upFlag)
	{
	    #if defined(DYN_SF_SCHDL)
        nw_scheduler_init();
        plLog(INF, "DYN_SCHDL: nw_scheduler_init \n");
        #elif defined(DYNAMIC_SF_ALLOC)
        nw_resource_grant_init(max_node_cnt);
        #ifdef DYNAMIC_SF_ALLOC_MFTDMA
        plLog(INF, "DYNAMIC_SF_ALLOC_MFTDMA: nw_resource_grant_init \n");
        #else
        plLog(INF, "DYNAMIC_SF_ALLOC: nw_resource_grant_init \n");
        #endif
        #else
        nw_sf_schdl_table_calc(max_node_cnt);
        #endif
	}
    
    /*! get flag from beacon. */
    macAddrListFlag = (u8)seg0->hasMacAddrList;

    sdu = (u8*)(seg0 + 1);

    if (macAddrListFlag == 1)
    {
        memcpy(&topoPtr->mac[nodeId - 1], sdu, 6);
        sdu += 6;
        u8* ptr = (u8*)&topoPtr->mac[nodeId - 1];
        plLog(TRC,"anti: peer MAC %02x %02x %02x %02x %02x %02x \r\n",ptr[0],ptr[1],ptr[2],ptr[3],ptr[4],ptr[5]);
    }

    /*! it is a new neighbor, update nListFor1HopMap and heartbeat. */
    if (   ((nListPtr->nListFor1HopMap & (1L << (nodeId - 1))) == 0)
        || ((topoPtr->connectMap[myNodeId - 1] & (1L << (nodeId - 1))) == 0))
    {
        nListPtr->nListUpgIdx = (nListPtr->nListUpgIdx + 1) % 32;    ///< show nlist is updated.
        topoPtr->topoUpgIdx = (topoPtr->topoUpgIdx + 1) % 16;        ///< show topo is updated.
        topoPtr->updateFlag = 1;       ///< topo has changed.
          
        /*! update own 1 hop map and heartbeat and connectMap. */
        nListPtr->nListFor1HopMap |= (1L << (nodeId - 1));            ///< add new neighbor into 1 hop nList.
        topoPtr->heartbeat |= (1L << (nodeId - 1));                   ///< mark that new neighbor is online
        topoPtr->connectMap[myNodeId - 1] = nListPtr->nListFor1HopMap;  ///< set 1 hop neighbor connectMap in topo     
        nListPtr->nListFor2HopMap &= (~(1L << (nodeId - 1)));        ///< clear from 2 hop neighbor list
        plLog(TRC,"anti:node %d is a new 1 hop neighbor. connMap = %x \r\n", nodeId, topoPtr->connectMap[myNodeId - 1]);
    }

    /*! get pointer of neighbor node infos element. */
    nNodeInfosPtr = get_1_hop_neighbour_infos(nodeId);
        
    /*! update the heartbeat time of this neighbor in nList. */
    nNodeInfosPtr->heartBeatTim = ((curSuperf & SUPERF_MASK_IN_HBT) << START_POS_OF_SUPERF_IN_HBT) +
                                  ((curRf & RADIOF_MASK_IN_HBT) << START_POS_OF_RADIOF_IN_HBT) +
                                  ((curSf & SUBF_MASK_IN_HBT) << START_POS_OF_SUBF_IN_HBT);

  	plLog(TRC,"anti:Update heartBeatTim: node %d, using Current: superf = %d, radiof = %d, subf = %d. \r\n",
               nodeId, curSuperf, curRf, curSf);


    /*! update the neighbor node heartBeat time in topo. */
    topoPtr->heartBeatTim[nodeId-1] = nNodeInfosPtr->heartBeatTim;
    /*! need to update this neighbor node infos in local topo. */
    nodeUpgMap |= (1 << (nodeId-1));  

    /*! update heartBeat */
    topoPtr->heartbeat |= nodeUpgMap;

	/*! Get snr values of neighbors*/
	neighborBitmap = *((u32 *)sdu);    

    /*! set central's 1hop mapconnect into local connect map */
	if(topoPtr->connectMap[nodeId - 1] != neighborBitmap )
	{
		//check whether local node to master connection blocked,then need to start cell search again
		if((0==(neighborBitmap & (1<<(myNodeId-1))))
			&& ((topoPtr->connectMap[nodeId - 1] & (1<<(myNodeId-1)))!=0)
			&& (nodeId ==1)
			&& (get_nw_ra_state()==NW_BE_RUNNING))
		{
			release_bea_list();
			//reomve connection with central. if not set , would not start Beacon recv after PSS
        	u8  id = get_own_node_id();
        	topoPtr->connectMap[id - 1] &= ~1;
        	get_neighbour_list()->nListFor1HopMap &= ~1;			
			set_nw_ra_state(NW_L1C_READY);
			nw_research_beacon(1, ALL_NODES_LOST);
			plLog(INF,"local node removed in master beacon\r\n");		
			return 	OUT_OF_SYNC_WITH_MASTER;
		}
    	topoPtr->connectMap[nodeId - 1] = neighborBitmap;
		topoPtr->updateFlag = 1;		
	}
	plLog(TRC,"anti:bitmap = %x  update %x\r\n",neighborBitmap,topoPtr->updateFlag);
	sdu+=sizeof(u32);
    /*! traverse over all node and update accordingly node infos in local topo */
    for (i = 0; i < max_node_cnt; i++)
    {
        if (neighborBitmap & (1L << i))
        {
        	if(myNodeId == (i+1))
        	{
        		topoPtr->topoEle[nodeId-1][i].snr = *((u16*)sdu);
        		plLog(TRC,"snr[%d][%d] = %d \r\n",i, nodeId-1,i,*((u16*)sdu));
        	}
			sdu +=2;                
        }         
    }
    plLog(TRC,"ANTI:After upd, 1_hop_map = %8x, 2_hop_map = %8x. \r\n",
               nListPtr->nListFor1HopMap, nListPtr->nListFor2HopMap);

    /*! handle the delay infos */
    flagDelayN2L = *((u32*)sdu);
    flagXN2L = *((u32*)(sdu + 4));
    calc_sysClkErrX_rcvBeacon(nodeId, flagDelayN2L);
    //plLog(TRC,"ANTI:flagdelay %x, x2l = %x. \r\n",
      //         flagDelayN2L, flagXN2L);
    /*! update ref clk infos based on father node */
    update_TxTaAdj_rcvBeacon(nodeId, flagXN2L, topoPtr->taBaseCentra[nodeId-1]);   //judge fatherid is in function.
 
    sdu += 8;

    /*! update recv timing and system timing*/
    seg5 = (beacon_segment5_stru*)sdu;

    /*! update timing infos of 1 hop neighbor node */
    for (i = 0; i < max_node_cnt; i++)
    {
        /*! 1 hop neighbor node of my 1 hop neighbor*/
        if (neighborBitmap & (1L << i))
        {
            //update delay infos from local to Neighbor node 
            if(i == (myNodeId-1))
            {
                nNodeInfosPtr->delayL2N = seg5->delayN2L;   ///< get local to neighbor delay that evulated by neighbor node
                nNodeInfosPtr->xL2N = seg5->xN2L;
            }          
            seg5++;
        }
    }
    plLog(TRC, "seg5 finished\r\n");
    /*! set interf params */
	seg6 = (beacon_segment6_stru*)seg5;
	plLog(TRC,"seg6 data %d %d %d len %d\r\n",seg6->bwSelected,seg6->chanSelected,seg6->mcs,length);

	if(myNodeId == 1)  //master node ,needn't use these vlaues at moment.
	{
		intf_dec_beacon_handle(nodeId,seg6->bwSelected,seg6->chanSelected,seg6->mcs,seg6->prbMask,seg6->intfUpNo,0);
	}
	else  //for slave node ,need to check current context, at join network process, use this value immediatley, isUptNow =1, else is UptNow = 0;
	{
		u32 status = get_nw_ra_state();
		intf_dec_beacon_handle(nodeId,seg6->bwSelected,seg6->chanSelected,seg6->mcs,seg6->prbMask,seg6->intfUpNo,status==NW_BE_RUNNING?0:1);	
	}
	
	 plLog(TRC, "ANTI:seg6 bw %d  chan %d mcs %d\r\n",seg6->bwSelected,seg6->chanSelected,seg6->mcs);
	/*!  update  freq channel-related parameters */
	seg7 = (beacon_segment7_stru*)(seg6+1);
	intfParamInfos_t* intfptr = get_intf_param_infos();
	u8 changed  = 0;
	if((intfptr->idxOfIntfAdj != seg7->idxOfIntfAdj)
		|| (intfptr->numOfDectPerSupFrm != seg7->numOfDectPerSupFrm))
	{
		changed =1;
		intfptr->idxOfIntfAdj =  seg7->idxOfIntfAdj ;
		intfptr->numOfDectPerSupFrm = seg7->numOfDectPerSupFrm;
		plLog(TRC, "ANTI:seg7 INT %x intsupf %x\r\n",intfptr->idxOfIntfAdj,intfptr->numOfDectPerSupFrm);
	}
	if(changed)
	{
		update_intf_param_infos();
        #if defined(DYN_SF_SCHDL)
        nw_scheduler_init();
#elif defined(DYNAMIC_SF_ALLOC)
        nw_resource_grant_init(max_node_cnt);
#else
        nw_alloc_sf_action_d2d_and_star_with_interfer();
#endif
		plLog(TRC, "ANTI: INTF CHANGED\r\n");
	}
	
	lNodeInfosPtr->beaconTxSfIdx = *((u32 *)(seg7 + 1));
#ifdef COEXIST_OPTI_EN
	seg7++;
	seg8 = (beacon_segment8_stru*)((u8*)(seg7)+sizeof(u32));
	decode_coexist_IE_and_conf((u8 *)seg8);
#endif
	return ACCEPTED_BEACON;
	
}


/**
  ****************************************************************************************
  * @brief To generate Network Configure and Management SDU.
  *
  * @param[in] sduPtr               sdu buffer pointer
  * @param[in] macAddrListflag      if mac address of local nodes included into sdu.
  *
  * @return length of beacon
  ****************************************************************************************
  */
u32 nw_beacon_generate_new(void* sduPtr, u8 macAddrListFlag)
{
	u32 j;
	static u8 becon_seq = 0;
	//u32 status = 0;
	//u32 nodeheartbeat = 0;
	//u32 octetCnt = 0;
	//u32 nodeNum = 0;
	u32 nodeId = get_own_node_id();
	u32 oneHopNeighborBitmap = 0;
	neighborList_t* nListPtr = get_neighbour_list();

	u8* octetPtr = NULL;
	void* srcPtr = NULL;

    beacon_fix_freq_set_stru*    freqSetPtr = NULL;
	beacon_segment0_stru* segPtr0 = NULL;
	beacon_segment5_stru* segPtr5 = NULL;
	beacon_segment6_stru* segPtr6 = NULL;
	beacon_segment7_stru* segPtr7 = NULL;

	static u8 preFixedFreqChan = 0;
	static u8 preFixFreqSetFlag = 0;

	//if(osalMutexPend(&topoUsingSem) != TX_SUCCESS)

	if(sduPtr == TX_NULL)
		return 0;
	octetPtr = (u8*)sduPtr;
	*octetPtr++ = NW_CONFIG_AND_MAGEMENT;

	*octetPtr++ = get_networkId();

	if(nodeId == 1)
	{
        if(default_nw_type == NW_D2D)
        {
		    *octetPtr++ = ((default_nw_type & 0x0f)<<4) | (default_d2d_sf_config & 0x0f);
        }
		else if(default_nw_type == NW_STAR)
		{
            *octetPtr++ = ((default_nw_type & 0x0f)<<4) | (default_star_sf_config & 0x0f);
		}
		else
		{
            *octetPtr++ = 0;
		}
		freqSetPtr = (beacon_fix_freq_set_stru*)octetPtr;
		memset(freqSetPtr, 0, sizeof(beacon_fix_freq_set_stru));
		
	    if(fixFreqSetFlag)
	    {        
			freqSetPtr->fixFreqUsedFlag = fixFreqSetFlag;
			freqSetPtr->fixFreqChan = fixedFreqChan;
			extern u16 get_l1c_superframe();
			fixFreqStartSupf = (get_l1c_superframe()+2);
			freqSetPtr->fixFreqStartSupfN = fixFreqStartSupf;		
	    }

		if((preFixFreqSetFlag != fixFreqSetFlag) || (preFixedFreqChan != fixedFreqChan))
		{
            hasUptFixFreq = 0;
			preFixFreqSetFlag = fixFreqSetFlag;		
			preFixedFreqChan = fixedFreqChan;
	    }
		octetPtr += sizeof(beacon_fix_freq_set_stru);
	}
	

	/*! Packaged local node infos in beacon. */
	segPtr0 = (beacon_segment0_stru*)octetPtr;
	srcPtr = (void*)get_local_node_infos(); 
	//local beacon info generate before send on sf0, so rf for beacon need+1
	segPtr0->rfn = (((localNodeInfos_t*)srcPtr)->radioFrame + 1) % 32;
	segPtr0->superFrameN = (segPtr0->rfn == 0) ?
		((localNodeInfos_t*)srcPtr)->superFrame + 1 : ((localNodeInfos_t*)srcPtr)->superFrame;	  
	segPtr0->ctrlSfConf = ((localNodeInfos_t*)srcPtr)->ctrlSfConf;
	segPtr0->txPower = ((localNodeInfos_t*)srcPtr)->txPower;
	
	segPtr0->hasMacAddrList = ((macAddrListFlag > 0) ? 1 : 0);
	segPtr0->maxNodeNum = max_node_cnt;

	octetPtr = (u8*)(segPtr0 + 1);
	/*! packaged own mac address. */
	if (macAddrListFlag == 1)
	{
		memcpy(octetPtr, ((localNodeInfos_t*)srcPtr)->mac, 6);
		octetPtr += 6;
	}

			
	/*! packaged heartbeat of active node. */
	srcPtr = (void*)get_topology();
	segPtr0->UpdNo = ((becon_seq++) & 0x0f);

	/*! to get the neighbor bitmaps */
	*(u32*)octetPtr = oneHopNeighborBitmap = ((topo_t*)srcPtr)->connectMap[nodeId-1];
	octetPtr+=sizeof(u32);
	/*! set the SNR value of neighbors */
    for (j = 0; j < max_node_cnt; j++)
    {
        if (((topo_t*)srcPtr)->connectMap[nodeId-1] & (1L << j))
        {
            (*octetPtr++) = ((topo_t*)srcPtr)->topoEle[nodeId-1][j].snr & 0xff;
            (*octetPtr++) = (((topo_t*)srcPtr)->topoEle[nodeId-1][j].snr >> 8) & 0xff;
        }
    }			
			
	/*! Fill the delay flag in beacon.*/
    *((u32 *)octetPtr) = nListPtr->flagDelayN2L;
    *((u32 *)(octetPtr+4)) = nListPtr->flagXN2L;

	/*! reset flag.*/
    nListPtr->flagDelayN2L = 0;
    nListPtr->flagXN2L = 0;
	octetPtr+=8;
    segPtr5 = (beacon_segment5_stru*)octetPtr;
	/*! set the timing adjument of neighobrs */
    for (j = 0; j < max_node_cnt; j++)
    {
        if (oneHopNeighborBitmap & (1L << j))
        {
            srcPtr = (void*)get_1_hop_neighbour_infos(j+1);
            segPtr5->delayN2L = ((nNodefor1Hop_t*)srcPtr)->delayN2L;
            segPtr5->xN2L = ((nNodefor1Hop_t*)srcPtr)->xN2L;
            segPtr5++;
        }
    }

	/*! set intf value of local node */
	segPtr6 = (beacon_segment6_stru*)segPtr5;
	intfDecRlt_t interf;
	get_intfDec_for_beacon(&interf);
	intfParamInfos_t* param = get_intf_param_infos();
	segPtr6->intfUpNo = param->rxIntfUpNum;  
	segPtr6->bwSelected = interf.bw;
	segPtr6->chanSelected = interf.chan;
	segPtr6->mcs = interf.mcs;
	memcpy(segPtr6->prbMask,interf.prbMask,sizeof(interf.prbMask));

	/*��set beacon_segment7_stru param */	
	segPtr7 = (beacon_segment7_stru*)(++segPtr6);
	intfParamInfos_t* intfptr = get_intf_param_infos();
	segPtr7->idxOfIntfAdj = intfptr->idxOfIntfAdj;
	segPtr7->numOfDectPerSupFrm = intfptr->numOfDectPerSupFrm;
	octetPtr =(u8*)(++segPtr7);
	memcpy(octetPtr, (u8*)&(get_local_node_infos()->beaconRxSfIdx), 4);
	octetPtr += 4;
#ifdef COEXIST_OPTI_EN
	beacon_segment8_stru* seg8= (beacon_segment8_stru*)octetPtr;
	plLog(INF, "coexist: %d %d %d %d %d %d:%d seq %d",coexist.beacon_sent_count,coexist.beacon_trigger_start,
		coexist.master_slave_synced,coexist.master_synced_slave_start,coexist.master_sync_root_start,coexist.fram_offset,
		coexist.offset_in_frame,coexist.seq);
    encode_coexist_IE_and_conf((u8 *) seg8);
	octetPtr += sizeof(beacon_segment8_stru);	
#endif
	/*! return size of beacon sdu. */
	beacon_len = (octetPtr - (u8*)sduPtr);
	return beacon_len;

}
#endif
/**
  ****************************************************************************************
  * @brief To check that some neighbor node have leaved. Update nList, topo.
  *
  * @param[in]  superf   current super frame sn
  * @param[in]  radiof   current radio frame sn
  * @param[in]  subf     current subframe sn
  *
  ****************************************************************************************
  */
void check_neighbor_node_offline(const u16 superf, const u16 radiof, const u16 subf)
{
    nNodefor1Hop_t* nodePtr = get_1_hop_neighbour_infos(1);
    neighborList_t* nListPtr = get_neighbour_list();
    topo_t* topo = get_topology();
    nNodefor2Hop_t* twoHopNodePtr = NULL;
    u16 superFrame = 0;
    u16 rfn = 0;
    u16 sfn = 0;
    u8 i = 0;
    u8 j = 0;
    u16 curSupf = (superf & SUPERF_MASK_IN_HBT);
    u16 curRf = (radiof & RADIOF_MASK_IN_HBT);
    u16 curSf = (subf & SUBF_MASK_IN_HBT);
    u8  nodeId = get_own_node_id();
    u32 connectMap = 0;


    //for (i=0; i < MAX_NODE_NUM; i++)
    for (i=0; i < max_node_cnt; i++)
    {
        if (nListPtr->nListFor1HopMap & (1 << i))
        {
            /*! Must be not to clear heartBeatTim, keep it last value.*/
            superFrame = (nodePtr->heartBeatTim >> START_POS_OF_SUPERF_IN_HBT) & SUPERF_MASK_IN_HBT;
            rfn = (nodePtr->heartBeatTim >> START_POS_OF_RADIOF_IN_HBT) & RADIOF_MASK_IN_HBT;
            sfn = (nodePtr->heartBeatTim >> START_POS_OF_SUBF_IN_HBT) & SUBF_MASK_IN_HBT;
            
            /*! check if neighbor node has leaved for a period of time. Judge that it is offline. */
            if (   (SN_GREATER_THAN_RS(curRf, curSf, rfn, sfn) && (SN_SUB(curSupf, superFrame) == ACTIVE_STATE_TIMEOUT_IN_SUPF))
                || (SN_SUB(curSupf, superFrame) > ACTIVE_STATE_TIMEOUT_IN_SUPF) )
            {
                /*! clear neighbor node infos in 1 hop neighbor list and topo when node has leaved. */
                /*! reset this neighbor node infos in nList. */
                nListPtr->nListUpgIdx = (nListPtr->nListUpgIdx + 1) % 256;
                nListPtr->nListFor1HopMap &= ( ~(1 << i));    ///< it isn't my 1 hop neighbor, clear corresponding bit.
                memset(nodePtr, 0, sizeof(nNodefor1Hop_t));
                nListPtr->node1Hop[i].heartBeatTim = 0xffff;   ///< reset heartbeat time in i hop n list.
                
                /*! clear this neighbor node infos in topology. */
                topo->topoUpgIdx = (topo->topoUpgIdx + 1) % 16;
                topo->heartbeat &= (~(1 << i));  ///< only clear bitmap
                topo->connectMap[nodeId-1] = nListPtr->nListFor1HopMap;  ///< update my 1 hop map in topo
                topo->updateFlag = 1;

                /*! Get total of possible 2 hop node map */
                connectMap = 0;
                for (j = 0; j < max_node_cnt; j++)
                {
                    if (nListPtr->nListFor1HopMap & (1L << j))   ///< not include node i
                    {
                        connectMap |= topo->connectMap[j];    //all possible 2 hop, except node i  
                    }
                }

                connectMap &= (~(nListPtr->nListFor1HopMap));      ///< remove my 1 hop node
                connectMap &= (~((1 << i) + (1 << (nodeId - 1)))); ///< remove self and deleted node

                /*! Check and Clear corresponding 2 hop node map that related with this 1 hop deleted node. */
                for (j = 0;j < max_node_cnt;j++)
                {
                    /*! it is only connected with node i. */
                    if( (topo->connectMap[i] & (1L << j)) && (!(connectMap & (1L<<j))) 
                        && (!(nListPtr->nListFor1HopMap & (1L << j))) && (j!=(nodeId-1)))
                    {
                        nListPtr->nListFor2HopMap &= (~(1 << j));  ///< check 2 hop neighbor node bitmap
                        plLog(INF, "Node %d is removed from 2 hop List. \r\n", (j + 1));
                    }
                }
                
                //clear topo infos of deleted node
                topo->connectMap[i] = 0;
                topo->fatherNodeId[i] = 0;
                topo->payloadLvl[i] = 0;
                topo->role[i] = INVALID_NODE_TYPE;
                topo->taBaseCentra[i] = 0;
                memset(&topo->topoEle[nodeId - 1][i], 0, sizeof(topo_matrix_ele_t));
                plLog(INF,"Node %d is removed from 1 hop List. \r\n",(i+1));
            }            
        }

        /*! move to next neighbor node infos element.*/
        nodePtr++;

        /*! check if reset heartbeat time of offline node. */
        //if (!(topo->heartbeat & (1 << i)))
        if(1)
        {
            /*! Must be not to clear heartBeatTim, keep it last value.*/
            superFrame = (topo->heartBeatTim[i] >> START_POS_OF_SUPERF_IN_HBT) & SUPERF_MASK_IN_HBT;
            rfn = (topo->heartBeatTim[i] >> START_POS_OF_RADIOF_IN_HBT) & RADIOF_MASK_IN_HBT;
            sfn = (topo->heartBeatTim[i] >> START_POS_OF_SUBF_IN_HBT) & SUBF_MASK_IN_HBT;

            /*! heartBeatTim has been not updated for a long time. */
            if (   (SN_SUB(curSupf, superFrame) > MAX_HOP_UPG_RELAY) 
               ||  ((SN_SUB(curSupf, superFrame) == MAX_HOP_UPG_RELAY) && SN_GREATER_THAN_RS(curRf,curSf,rfn,sfn) ))
            {
                topo->heartBeatTim[i] = 0xffff;   // show it is a initial value
                topo->heartbeat &= (~(1 << i));

                //clear topo infos of deleted node
                topo->connectMap[i] = 0;
                topo->fatherNodeId[i] = 0;
                topo->payloadLvl[i] = 0;
                topo->role[i] = INVALID_NODE_TYPE;
                topo->taBaseCentra[i] = 0;
                memset(&topo->topoEle[nodeId - 1][i], 0, sizeof(topo_matrix_ele_t));

                if (nListPtr->nListFor2HopMap & (1L << i))
                {
                    nListPtr->nListFor2HopMap &= (~(1 << i));  ///< check 2 hop neighbor node bitmap
                    
                    /*! Clear 2 hop node infos from 2 hop neighbor node list. */
                    twoHopNodePtr = get_2_hop_neighbour_infos(i + 1);
                    memset((void*)twoHopNodePtr, 0, sizeof(nNodefor2Hop_t));

                    plLog(INF, "Node %d is clear from topo and 2 hop Nlist. \r\n", (i + 1));
                }
            }
        }
    }
}

  _NO_INSTRUMENT_  
u16 nw_get_length_of_beacon(void)
{
    return beacon_len;
}


#ifdef COEXIST_OPTI_EN
extern coexist_cont_t coexist;
BOOL is_master_sync_with_slave(void)
{
    return coexist.master_slave_synced;
}

void decode_coexist_IE_and_conf(u8* decode)
{
	beacon_segment8_stru* seg8 = (beacon_segment8_stru*)decode;

	u8 myNodeId = get_own_node_id();
	plLog(INF, "coexist:decod %d %d %d %d %d %d:%d seq:%d peer seq:%d v:%d",coexist.beacon_sent_count,coexist.beacon_trigger_start,
		coexist.master_slave_synced,coexist.master_synced_slave_start,coexist.master_sync_root_start,coexist.fram_offset,
		coexist.offset_in_frame,coexist.seq,seg8->seq,seg8->valid);

	if(myNodeId ==1)
	{
		if((seg8->valid ==1) && (coexist.master_sync_root_start==FALSE)
			&& (coexist.beacon_sent_count<0) && (seg8->seq != coexist.seq))
		{
	        coexist.fram_offset = s6_to_s8(seg8->frame_offset);
	        coexist.offset_in_frame = s20_to_s32(seg8->offset_in_frame);
			coexist.beacon_sent_count = 0;  //just start to sending indication to slave.
			coexist.seq = seg8->seq;
			plLog(INF, "coexist:set %d:%d. seq: %d",coexist.fram_offset,coexist.offset_in_frame,seg8->seq);
			return;
		}
		else
		{
			if(coexist.master_slave_synced == FALSE)
			{
				coexist.master_slave_synced = TRUE;
			}
		}
	}
	else if(myNodeId == 2)  //slave side need to check whether  master has received coexist indication.
	{
		if(seg8->valid==1 && coexist.master_synced_slave_start==FALSE
			&& coexist.beacon_trigger_start == TRUE && (coexist.seq == seg8->seq))
		{
			if((coexist.fram_offset == s6_to_s8(seg8->frame_offset))
				&& (coexist.offset_in_frame == s20_to_s32(seg8->offset_in_frame)))
			{
				sync_with_root_clk();
				coexist.beacon_trigger_start = FALSE;
				coexist.master_synced_slave_start=TRUE;
			}
			else
			{
				plLog(ERR,"coexist: mismatch offset");
			}
			return;
		}
		else if (coexist.master_slave_synced == FALSE)
		{
		 	coexist.master_slave_synced = TRUE;
		}
	}
	else
	{
		plLog(ERR, "coexist:not done.");
	}
	if(coexist.master_synced_slave_start)
	{
		if(!coexist.master_slave_synced)
			coexist.master_slave_synced = true;
		coexist.master_synced_slave_start = false;
	}	

}

void encode_coexist_IE_and_conf(u8* encode)
{
	u32 nodeId = get_own_node_id();
	beacon_segment8_stru* seg8 = (beacon_segment8_stru*)encode;
	if(nodeId ==2)
	{
		seg8->valid = coexist.beacon_trigger_start ? 1:0;
		if(seg8->valid)
		{
    		seg8->frame_offset = s8_to_s6(coexist.fram_offset);
			seg8->offset_in_frame = s32_to_s20(coexist.offset_in_frame);
			seg8->seq = coexist.seq;
		}
	}
	else if(nodeId ==1)
	{
		if((coexist.beacon_sent_count<MAX_BEACON_COEXIST_IND_RETRIES)
			&& (coexist.beacon_sent_count >=0))
		{
			seg8->valid =1;
	    	seg8->frame_offset = s8_to_s6(coexist.fram_offset);
			seg8->offset_in_frame = s32_to_s20(coexist.offset_in_frame);
			seg8->seq = coexist.seq;
			if(++coexist.beacon_sent_count == MAX_BEACON_COEXIST_IND_RETRIES)
				coexist.master_sync_root_start = TRUE;  //if this beacon has sent to air ,then master side start to sync with root.
		}
		else
		{
			coexist.beacon_sent_count = -1; 
			seg8->valid =1;
	    	seg8->frame_offset = s8_to_s6(coexist.fram_offset);
			seg8->offset_in_frame = s32_to_s20(coexist.offset_in_frame);
			seg8->seq = coexist.seq;
		}
	}
	else
	{
		seg8->valid = 0;
		plLog(ERR,"coexist: encode not done\n");
	}

}
#endif
