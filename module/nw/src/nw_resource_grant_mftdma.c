/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include <assert.h>
#include <string.h>
#include "node_infos_base.h"
#include "nw_resource_grant.h"
#include "nw_access.h"
#include "nw_sf_scheduler.h"
#include "mac_common.h"
#include "psinterface.h"
#include "ps_sw_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef DYNAMIC_SF_ALLOC_MFTDMA

#undef  THIS_MODULE
#define THIS_MODULE MODULE_NW

#define MFTDMA_MAX_SF0_NUM                 (2)
#define MFTDMA_MAX_CONTROLFRAME_NUM        (6)
#define MFTDMA_ALLOCATION_FRAME_PERIOD     (8)
#define MFTDMA_SUBFRAMES_PER_RU            (2)
#define MFTDMA_PROPOSAL_TIMEOUT_PERIODS    (2)
#define MFTDMA_RX_TIMEOUT_PERIODS          (2)
#define MFTDMA_DEMAND_HYSTERESIS           (1)
#define MFTDMA_DEMAND_MAX_STEP             (1)
#define MFTDMA_BACKLOG_THRESH              (2)
#define MFTDMA_BACKLOG_MAX_STEP            (2)

#define MFTDMA_FI_FREE                     (0)
#define MFTDMA_FI_TX_PROPOSED              (1)
#define MFTDMA_FI_CONFIRMED                (2)
#define MFTDMA_FI_RX_SELECTED              (3)

typedef enum
{
    MFTDMA_SF_TYPE_1 = 0,
    MFTDMA_SF_TYPE_2,
    MFTDMA_SF_TYPE_3,
    MFTDMA_SF_TYPE_4,
    MFTDMA_SF_TYPE_5,
    MFTDMA_SF_TYPE_6,
    MFTDMA_SF_TYPE_7,
    MFTDMA_SF_TYPE_8
}mftdmaPhySfType_t;

typedef enum
{
    MFTDMA_SLOT_FREE = 0,
    MFTDMA_SLOT_TX_PROPOSED,
    MFTDMA_SLOT_TX_CONFIRMED,
    MFTDMA_SLOT_RX_SELECTED,
    MFTDMA_SLOT_RX_CONFIRMED
}mftdmaSlotState_t;

typedef struct
{
    mftdmaSlotState_t state;
    u8 srcNodeId;
    u8 dstNodeId;
    u8 age;
}mftdmaLocalSlot_t;

static u8 mftdmaSfTypeFirst;
static u8 mftdmaSfTypeLast;
static u8 mftdmaSfTypeMiddle;
static u8 mftdmaSfTypeSingle;

static u8 mftdmaResourceUnitNum;
static resourceUnitMapTable_t mftdmaResourceUnitMapTable;
static bandAllocateInfos_t mftdmaBandInfos;
static mftdmaLocalSlot_t mftdmaLocalSlots[MAX_RESOURCE_UNIT_NUM];

static u32 mftdmaExternalTxMap[MAX_RESOURCE_UNIT_NUM];
static u32 mftdmaExternalRxMap[MAX_RESOURCE_UNIT_NUM];

static u32 mftdmaNodeBit(u8 nodeId)
{
    if((nodeId == 0) || (nodeId > MAX_NODE_NUM)){
        return 0;
    }
    return (u32)(1UL << (nodeId - 1));
}

static void mftdmaInitSfTypes(u8 gapNum)
{
    mftdmaSfTypeFirst  = MFTDMA_SF_TYPE_7;
    mftdmaSfTypeMiddle = MFTDMA_SF_TYPE_8;

    switch(gapNum){
        case 1:
            mftdmaSfTypeLast   = MFTDMA_SF_TYPE_2;
            mftdmaSfTypeSingle = MFTDMA_SF_TYPE_1;
        break;
        case 2:
            mftdmaSfTypeLast   = MFTDMA_SF_TYPE_4;
            mftdmaSfTypeSingle = MFTDMA_SF_TYPE_3;
        break;
        case 6:
            mftdmaSfTypeLast   = MFTDMA_SF_TYPE_6;
            mftdmaSfTypeSingle = MFTDMA_SF_TYPE_5;
        break;
        default:
            mftdmaSfTypeLast   = MFTDMA_SF_TYPE_2;
            mftdmaSfTypeSingle = MFTDMA_SF_TYPE_1;
        break;
    }
}

static void mftdmaGenerateRuMap(u8 sf0Num, u8 controlSubFrameNum)
{
    u8 numResourceUnitPerFrame;
    u8 i;
    u8 frameIdx = 0;
    u8 resourceUnitIdx = 0;
    u8 subFrameIdx;

    if((sf0Num > MFTDMA_MAX_SF0_NUM) || (sf0Num == 0)){
        plLog(ERR,"%s,%s:invalid sf0Num(%u)",__FILE__,__FUNCTION__,(unsigned int)sf0Num);
    }
    if(controlSubFrameNum > MFTDMA_MAX_CONTROLFRAME_NUM){
        plLog(ERR,"%s,%s:invalid controlSubFrameNum(%u)",__FILE__,__FUNCTION__,(unsigned int)controlSubFrameNum);
    }

    numResourceUnitPerFrame = (u8)((10 - sf0Num - controlSubFrameNum) / MFTDMA_SUBFRAMES_PER_RU);
    mftdmaResourceUnitNum = numResourceUnitPerFrame * MFTDMA_ALLOCATION_FRAME_PERIOD;
    if(mftdmaResourceUnitNum > MAX_RESOURCE_UNIT_NUM){
        plLog(ERR,"%s,%s:resourceUnitNum(%u) exceeds limit",__FILE__,__FUNCTION__,(unsigned int)mftdmaResourceUnitNum);
        mftdmaResourceUnitNum = MAX_RESOURCE_UNIT_NUM;
    }

    memset(&mftdmaResourceUnitMapTable,0,sizeof(mftdmaResourceUnitMapTable));
    mftdmaResourceUnitMapTable.numOfResourceUnit = mftdmaResourceUnitNum;

    while(frameIdx < MFTDMA_ALLOCATION_FRAME_PERIOD){
        subFrameIdx = sf0Num + controlSubFrameNum;
        for(i = 0; i < numResourceUnitPerFrame; i++){
            resourceUnitPos_t *pPos = &mftdmaResourceUnitMapTable.resourceUnitPos[resourceUnitIdx];
            pPos->frameNum = frameIdx;
            pPos->firstSubFrame = subFrameIdx;
            if(i == (numResourceUnitPerFrame - 1)){
                pPos->numOfSubFrame = 10 - subFrameIdx;
            }else{
                pPos->numOfSubFrame = MFTDMA_SUBFRAMES_PER_RU;
                subFrameIdx += MFTDMA_SUBFRAMES_PER_RU;
            }
            resourceUnitIdx++;
        }
        frameIdx++;
    }
}

static void mftdmaInitStaticSchedule(u8 sf0Num, u8 controlSubFrameNum, u8 maxNodeNum)
{
    u8 nodeNumAdj;
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 myNodeId = get_own_node_id();
    int i;
    int j;
    u8 controlFrameIdx = 0;
    u8 curNodeId;

    if(maxNodeNum > MAX_NODE_NUM){
        plLog(ERR,"%s,%s:maxNodeNum(%u) exceeds limit",__FILE__,__FUNCTION__,(unsigned int)maxNodeNum);
    }

    nodeNumAdj = (u8)((maxNodeNum + 3) / 4) * 4;
    if(nodeNumAdj == 0){
        nodeNumAdj = 4;
    }

    for(i = 0; i < 32; i++){
        for(j = 0; j < 10; j++){
            sfSchdlPtr[i][j].action = SF_NO_ACTION;
            sfSchdlPtr[i][j].nodeId = 0;
            sfSchdlPtr[i][j].sfType = mftdmaSfTypeSingle;
            sfSchdlPtr[i][j].mcs = 6;

            if(j < sf0Num){
                if(i < maxNodeNum){
                    if(i == (myNodeId - 1)){
                        sfSchdlPtr[i][j].action = (j == 0) ? SF_TX_BEACON_SF0 : SF_TX_BEACON_SF1;
                        sfSchdlPtr[i][j].nodeId = 0xff;
                    }else{
                        sfSchdlPtr[i][j].action = (j == 0) ? SF_DETECT_PSS : SF_RX_BEACON;
                        sfSchdlPtr[i][j].nodeId = i + 1;
                    }
                    sfSchdlPtr[i][j].sfType = (sf0Num == 1) ? mftdmaSfTypeSingle :
                                              ((j == 0) ? mftdmaSfTypeFirst : mftdmaSfTypeLast);
                }
            }else if(j < (sf0Num + controlSubFrameNum)){
                curNodeId = (controlFrameIdx + nodeNumAdj / 2) % nodeNumAdj + 1;
                controlFrameIdx++;
                if(curNodeId <= maxNodeNum){
                    sfSchdlPtr[i][j].action = (curNodeId == myNodeId) ? SF_TX_DATA : SF_RX_DATA;
                    sfSchdlPtr[i][j].nodeId = (curNodeId == myNodeId) ? 0xff : curNodeId;
                }
            }
        }
    }
}

static void mftdmaUpdateSchedule(void)
{
    sf_schdl_t (*sfSchdlPtr)[10] = &(get_local_node_infos()->sfAssignMap[0]);
    u8 i;
    u8 periodIdx;
    u8 subFrameIdx;
    u8 curFrameNum;
    u8 curSubFrameNum;
    u8 numOfAllocatePeriod = 32 / MFTDMA_ALLOCATION_FRAME_PERIOD;

    for(i = 0; i < mftdmaResourceUnitNum; i++){
        mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[i];
        resourceUnitPos_t *pPos = &mftdmaResourceUnitMapTable.resourceUnitPos[i];

        for(periodIdx = 0; periodIdx < numOfAllocatePeriod; periodIdx++){
            for(subFrameIdx = 0; subFrameIdx < pPos->numOfSubFrame; subFrameIdx++){
                sf_schdl_t *pSf;
                curFrameNum = pPos->frameNum + periodIdx * MFTDMA_ALLOCATION_FRAME_PERIOD;
                curSubFrameNum = pPos->firstSubFrame + subFrameIdx;
                pSf = &sfSchdlPtr[curFrameNum][curSubFrameNum];

                pSf->sfType = (pPos->numOfSubFrame == 1) ? mftdmaSfTypeSingle :
                              ((subFrameIdx == 0) ? mftdmaSfTypeFirst :
                              ((subFrameIdx == (pPos->numOfSubFrame - 1)) ? mftdmaSfTypeLast : mftdmaSfTypeMiddle));
                pSf->mcs = 6;

                if(pSlot->state == MFTDMA_SLOT_TX_CONFIRMED){
                    pSf->action = SF_TX_DATA;
                    pSf->nodeId = pSlot->dstNodeId;
                }else if((pSlot->state == MFTDMA_SLOT_RX_SELECTED) ||
                         (pSlot->state == MFTDMA_SLOT_RX_CONFIRMED)){
                    pSf->action = SF_RX_DATA;
                    pSf->nodeId = pSlot->srcNodeId;
                }else{
                    pSf->action = SF_NO_ACTION;
                    pSf->nodeId = 0;
                }
            }
        }
    }
}

static void mftdmaClearSlot(u8 resourceIdx)
{
    mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[resourceIdx];
    bandInfosOfLink_t *pLink;

    if((pSlot->state == MFTDMA_SLOT_TX_PROPOSED) ||
       (pSlot->state == MFTDMA_SLOT_TX_CONFIRMED)){
        pLink = &mftdmaBandInfos.bandInfosOfLink[pSlot->dstNodeId - 1];
        if(pSlot->state == MFTDMA_SLOT_TX_PROPOSED){
            if((pLink->resourceOfWaitUsedMap & (1ULL << resourceIdx)) != 0){
                pLink->resourceOfWaitUsedMap &= ~(1ULL << resourceIdx);
                if(pLink->waitingForGrantResourceUnitNum > 0){
                    pLink->waitingForGrantResourceUnitNum--;
                }
            }
        }else{
            if((pLink->resourceOfUsedMap & (1ULL << resourceIdx)) != 0){
                pLink->resourceOfUsedMap &= ~(1ULL << resourceIdx);
                if(pLink->grantedResourceUnitNum > 0){
                    pLink->grantedResourceUnitNum--;
                }
            }
        }
    }

    memset(pSlot,0,sizeof(*pSlot));
}

static void mftdmaUpdateLinkInfos(void)
{
    u8 myNodeId = get_own_node_id();
    u8 i;

    mftdmaBandInfos.ptpLinkValidMap = get_neighbour_list()->nListFor1HopMap & ~mftdmaNodeBit(myNodeId);
    for(i = 0; i < MAX_NODE_NUM; i++){
        mftdmaBandInfos.bandInfosOfLink[i].dstNodeId = i + 1;
    }

    for(i = 0; i < mftdmaResourceUnitNum; i++){
        mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[i];
        if(((pSlot->state == MFTDMA_SLOT_TX_PROPOSED) ||
            (pSlot->state == MFTDMA_SLOT_TX_CONFIRMED)) &&
           ((mftdmaBandInfos.ptpLinkValidMap & mftdmaNodeBit(pSlot->dstNodeId)) == 0)){
            mftdmaClearSlot(i);
        }else if(((pSlot->state == MFTDMA_SLOT_RX_SELECTED) ||
                  (pSlot->state == MFTDMA_SLOT_RX_CONFIRMED)) &&
                 ((mftdmaBandInfos.ptpLinkValidMap & mftdmaNodeBit(pSlot->srcNodeId)) == 0)){
            mftdmaClearSlot(i);
        }
    }
}

static void mftdmaUpdateDemand(void)
{
    localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
    u8 i;

    for(i = 0; i < MAX_NODE_NUM; i++){
        bandDemandInfos_t *pDemand;
        u32 byteNumOf1Sf;
        u32 ruCnt;

        if((mftdmaBandInfos.ptpLinkValidMap & (1UL << i)) == 0){
            continue;
        }

        pDemand = &pLocalNodeInfo->dataSfDemand[i];
        byteNumOf1Sf = nw_sf_get_byte_num_of_1sf(6);
        if(byteNumOf1Sf == 0){
            byteNumOf1Sf = 1;
        }
        ruCnt = (pDemand->tatalDemandDataByteNum + byteNumOf1Sf - 1) / byteNumOf1Sf;
        pDemand->totalDemandDataSfNum = (ruCnt > 255) ? 255 : (u8)ruCnt;
        pDemand->grantedDataSfNum = mftdmaBandInfos.bandInfosOfLink[i].grantedResourceUnitNum;
        pDemand->waitingForGrantDataSfNum = mftdmaBandInfos.bandInfosOfLink[i].waitingForGrantResourceUnitNum;
    }
}

static u8 mftdmaProposeTxSlots(u8 dstNodeId, u8 number)
{
    u8 myNodeId = get_own_node_id();
    bandInfosOfLink_t *pLink = &mftdmaBandInfos.bandInfosOfLink[dstNodeId - 1];
    u8 proposed = 0;
    u8 pass;
    u8 startIdx = (u8)(((myNodeId + dstNodeId) * 7U) % (u8)mftdmaResourceUnitNum);

    for(pass = 0; (pass < 2) && (proposed < number); pass++){
        u8 resourceIdx = startIdx;
        u8 scanned;

        for(scanned = 0; (scanned < mftdmaResourceUnitNum) && (proposed < number); scanned++){
            mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[resourceIdx];
            BOOL isAvailable = (pSlot->state == MFTDMA_SLOT_FREE) &&
                               (mftdmaExternalRxMap[resourceIdx] == 0);

            if(pass == 0){
                isAvailable = isAvailable && (mftdmaExternalTxMap[resourceIdx] == 0);
            }

            if(isAvailable){
                pSlot->state = MFTDMA_SLOT_TX_PROPOSED;
                pSlot->srcNodeId = myNodeId;
                pSlot->dstNodeId = dstNodeId;
                pSlot->age = 0;
                pLink->resourceOfWaitUsedMap |= (1ULL << resourceIdx);
                pLink->waitingForGrantResourceUnitNum++;
                proposed++;
            }

            resourceIdx++;
            if(resourceIdx == mftdmaResourceUnitNum){
                resourceIdx = 0;
            }
        }
    }

    return proposed;
}

static void mftdmaReleaseTxSlots(u8 dstNodeId, u8 number)
{
    u8 released = 0;
    u8 pass;
    u8 i;

    for(pass = 0; (pass < 2) && (released < number); pass++){
        mftdmaSlotState_t targetState = (pass == 0) ? MFTDMA_SLOT_TX_PROPOSED : MFTDMA_SLOT_TX_CONFIRMED;
        for(i = 0; (i < mftdmaResourceUnitNum) && (released < number); i++){
            mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[i];
            if((pSlot->state == targetState) && (pSlot->dstNodeId == dstNodeId)){
                mftdmaClearSlot(i);
                released++;
            }
        }
    }
}

static void mftdmaAdjustTxDemand(void)
{
    localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
    u8 linkId;

    for(linkId = 0; linkId < MAX_NODE_NUM; linkId++){
        bandInfosOfLink_t *pLink;
        bandDemandInfos_t *pDemand;
        u8 allocatedTotal;
        s16 demandDiff;
        u8 number;

        if((mftdmaBandInfos.ptpLinkValidMap & (1UL << linkId)) == 0){
            continue;
        }

        pLink = &mftdmaBandInfos.bandInfosOfLink[linkId];
        pDemand = &pLocalNodeInfo->dataSfDemand[linkId];
        allocatedTotal = pLink->grantedResourceUnitNum + pLink->waitingForGrantResourceUnitNum;
        demandDiff = (s16)pDemand->totalDemandDataSfNum - (s16)allocatedTotal;

        if(demandDiff > MFTDMA_BACKLOG_THRESH){
            number = (u8)demandDiff;
            if(number > MFTDMA_BACKLOG_MAX_STEP){
                number = MFTDMA_BACKLOG_MAX_STEP;
            }
            mftdmaProposeTxSlots(linkId + 1,number);
        }else if(demandDiff > MFTDMA_DEMAND_HYSTERESIS){
            number = (u8)(demandDiff - MFTDMA_DEMAND_HYSTERESIS);
            if(number > MFTDMA_DEMAND_MAX_STEP){
                number = MFTDMA_DEMAND_MAX_STEP;
            }
            mftdmaProposeTxSlots(linkId + 1,number);
        }else if(demandDiff < -MFTDMA_DEMAND_HYSTERESIS){
            number = (u8)(-demandDiff - MFTDMA_DEMAND_HYSTERESIS);
            if(number > MFTDMA_DEMAND_MAX_STEP){
                number = MFTDMA_DEMAND_MAX_STEP;
            }
            mftdmaReleaseTxSlots(linkId + 1,number);
        }

        pDemand->grantedDataSfNum = pLink->grantedResourceUnitNum;
        pDemand->waitingForGrantDataSfNum = pLink->waitingForGrantResourceUnitNum;
    }
}

static void mftdmaAgeAndCheckSlots(void)
{
    u8 i;

    for(i = 0; i < mftdmaResourceUnitNum; i++){
        mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[i];
        u32 conflictMap = 0;

        if(pSlot->state == MFTDMA_SLOT_FREE){
            continue;
        }

        if(pSlot->age < 255){
            pSlot->age++;
        }

        if((pSlot->state == MFTDMA_SLOT_TX_PROPOSED) &&
           ((pSlot->age >= MFTDMA_PROPOSAL_TIMEOUT_PERIODS) || (mftdmaExternalRxMap[i] != 0))){
            mftdmaClearSlot(i);
            continue;
        }

        if(pSlot->state == MFTDMA_SLOT_TX_CONFIRMED){
            conflictMap = mftdmaExternalRxMap[i] & ~mftdmaNodeBit(pSlot->dstNodeId);
            if(conflictMap != 0){
                mftdmaClearSlot(i);
            }
            continue;
        }

        if(pSlot->state == MFTDMA_SLOT_RX_SELECTED){
            conflictMap = mftdmaExternalTxMap[i] & ~mftdmaNodeBit(pSlot->srcNodeId);
            if((pSlot->age >= MFTDMA_PROPOSAL_TIMEOUT_PERIODS) || (conflictMap != 0)){
                mftdmaClearSlot(i);
            }
            continue;
        }

        if(pSlot->state == MFTDMA_SLOT_RX_CONFIRMED){
            conflictMap = mftdmaExternalTxMap[i] & ~mftdmaNodeBit(pSlot->srcNodeId);
            if((pSlot->age >= MFTDMA_RX_TIMEOUT_PERIODS) || (conflictMap != 0)){
                mftdmaClearSlot(i);
            }
        }
    }
}

static BOOL mftdmaSendFrameInformation(void)
{
    u8 *ppmsgBody = TX_NULL;
    ctrl_msg_t *pSduBody;
    RX_NW_BANDWIDTH_FI_RX_IND_MSG_S *pFImsg;
    frameResourceInfos_t *pInfos;
    u32 status;
    u8 myNodeId = get_own_node_id();
    u8 i;

    status = osalBlockGetApi((void **)&ppmsgBody,SDU_BLOCK,
                             sizeof(ctrl_msg_t) + sizeof(RX_NW_BANDWIDTH_FI_RX_IND_MSG_S) + 1,
                             0,__func__,__LINE__);
    if(status){
        return FALSE;
    }

    pSduBody = (ctrl_msg_t *)ppmsgBody;
    pSduBody->msg_type = NW_BANDWIDTH_FI;
    pFImsg = (RX_NW_BANDWIDTH_FI_RX_IND_MSG_S *)(pSduBody->msgbody);
    pInfos = &pFImsg->frameResourceInfos;
    memset(pFImsg,0,sizeof(*pFImsg));

    pInfos->nodeIdOfFI = myNodeId;
    pInfos->resourceNum = mftdmaResourceUnitNum;

    for(i = 0; i < mftdmaResourceUnitNum; i++){
        mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[i];
        resourceUnitStatus_t *pStatus = &pInfos->resourceUnitStatus[i];

        pInfos->twoHopBitmap[i] = mftdmaExternalTxMap[i];
        pInfos->rxNodeBitmap[i] = mftdmaExternalRxMap[i];

        if(pSlot->state == MFTDMA_SLOT_FREE){
            continue;
        }

        pStatus->srcNodeId = pSlot->srcNodeId;
        pStatus->dstNodeId = pSlot->dstNodeId;
        pStatus->ptpFlag = 1;

        if(pSlot->state == MFTDMA_SLOT_TX_PROPOSED){
            pStatus->busy = MFTDMA_FI_TX_PROPOSED;
        }else if(pSlot->state == MFTDMA_SLOT_RX_SELECTED){
            pStatus->busy = MFTDMA_FI_RX_SELECTED;
        }else{
            pStatus->busy = MFTDMA_FI_CONFIRMED;
            if(pSlot->state == MFTDMA_SLOT_TX_CONFIRMED){
                pInfos->twoHopBitmap[i] |= mftdmaNodeBit(myNodeId);
            }else if(pSlot->state == MFTDMA_SLOT_RX_CONFIRMED){
                pInfos->rxNodeBitmap[i] |= mftdmaNodeBit(myNodeId);
            }
        }
    }

    put_ctlmsg_inbuff(NW_BANDWIDTH_FI,pSduBody,CTRL_MSG_SIZE(RX_NW_BANDWIDTH_FI_RX_IND_MSG_S));
    return TRUE;
}

static void mftdmaAcceptTxProposal(u8 resourceIdx, u8 srcNodeId)
{
    mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[resourceIdx];
    u8 myNodeId = get_own_node_id();
    u32 conflictMap = mftdmaExternalTxMap[resourceIdx] & ~mftdmaNodeBit(srcNodeId);

    if(((pSlot->state == MFTDMA_SLOT_RX_SELECTED) ||
        (pSlot->state == MFTDMA_SLOT_RX_CONFIRMED)) &&
       (pSlot->srcNodeId == srcNodeId)){
        pSlot->age = 0;
        return;
    }

    if((pSlot->state != MFTDMA_SLOT_FREE) || (conflictMap != 0)){
        return;
    }

    pSlot->state = MFTDMA_SLOT_RX_SELECTED;
    pSlot->srcNodeId = srcNodeId;
    pSlot->dstNodeId = myNodeId;
    pSlot->age = 0;
}

static void mftdmaAcceptRxSelection(u8 resourceIdx, u8 dstNodeId)
{
    mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[resourceIdx];
    bandInfosOfLink_t *pLink = &mftdmaBandInfos.bandInfosOfLink[dstNodeId - 1];
    u32 conflictMap = mftdmaExternalRxMap[resourceIdx] & ~mftdmaNodeBit(dstNodeId);

    if((pSlot->state != MFTDMA_SLOT_TX_PROPOSED) || (pSlot->dstNodeId != dstNodeId)){
        return;
    }

    if(conflictMap != 0){
        mftdmaClearSlot(resourceIdx);
        return;
    }

    if((pLink->resourceOfWaitUsedMap & (1ULL << resourceIdx)) != 0){
        pLink->resourceOfWaitUsedMap &= ~(1ULL << resourceIdx);
        if(pLink->waitingForGrantResourceUnitNum > 0){
            pLink->waitingForGrantResourceUnitNum--;
        }
    }
    pLink->resourceOfUsedMap |= (1ULL << resourceIdx);
    pLink->grantedResourceUnitNum++;

    pSlot->state = MFTDMA_SLOT_TX_CONFIRMED;
    pSlot->age = 0;
}

static void mftdmaAcceptTxConfirmation(u8 resourceIdx, u8 srcNodeId)
{
    mftdmaLocalSlot_t *pSlot = &mftdmaLocalSlots[resourceIdx];

    if(((pSlot->state == MFTDMA_SLOT_RX_SELECTED) ||
        (pSlot->state == MFTDMA_SLOT_RX_CONFIRMED)) &&
       (pSlot->srcNodeId == srcNodeId)){
        pSlot->state = MFTDMA_SLOT_RX_CONFIRMED;
        pSlot->age = 0;
    }
}

static void mftdmaHandleFrameInformation(frameResourceInfos_t *pMsg)
{
    u8 nodeIdOfFI = pMsg->nodeIdOfFI;
    u8 myNodeId = get_own_node_id();
    u8 resourceNum = pMsg->resourceNum;
    u8 i;

    if((nodeIdOfFI == 0) || (nodeIdOfFI > MAX_NODE_NUM)){
        return;
    }
    if(resourceNum > mftdmaResourceUnitNum){
        resourceNum = mftdmaResourceUnitNum;
    }

    for(i = 0; i < resourceNum; i++){
        resourceUnitStatus_t *pStatus = &pMsg->resourceUnitStatus[i];
        u32 txMap = pMsg->twoHopBitmap[i];
        u32 rxMap = pMsg->rxNodeBitmap[i];

        if(pStatus->busy == MFTDMA_FI_CONFIRMED){
            txMap |= mftdmaNodeBit(pStatus->srcNodeId);
            rxMap |= mftdmaNodeBit(pStatus->dstNodeId);
        }

        mftdmaExternalTxMap[i] |= txMap & ~mftdmaNodeBit(myNodeId);
        mftdmaExternalRxMap[i] |= rxMap & ~mftdmaNodeBit(myNodeId);
    }

    for(i = 0; i < resourceNum; i++){
        resourceUnitStatus_t *pStatus = &pMsg->resourceUnitStatus[i];

        if((pStatus->busy == MFTDMA_FI_TX_PROPOSED) &&
           (pStatus->dstNodeId == myNodeId) &&
           (nodeIdOfFI == pStatus->srcNodeId)){
            mftdmaAcceptTxProposal(i,pStatus->srcNodeId);
        }else if((pStatus->busy == MFTDMA_FI_RX_SELECTED) &&
                 (pStatus->srcNodeId == myNodeId) &&
                 (nodeIdOfFI == pStatus->dstNodeId)){
            mftdmaAcceptRxSelection(i,pStatus->dstNodeId);
        }else if(pStatus->busy == MFTDMA_FI_CONFIRMED){
            if(nodeIdOfFI == pStatus->srcNodeId){
                mftdmaAcceptTxConfirmation(i,pStatus->srcNodeId);
            }
            if((pStatus->srcNodeId == myNodeId) &&
               (nodeIdOfFI == pStatus->dstNodeId)){
                mftdmaAcceptRxSelection(i,pStatus->dstNodeId);
            }
        }
    }

    mftdmaUpdateSchedule();
}

void nw_resource_grant_init(u8 maxNodeNum)
{
    localNodeInfos_t *pLocalNodeInfo = get_local_node_infos();
    u8 sf0Num = 2;
    u8 controlSubFrameNum = pLocalNodeInfo->ctrlSfConf + 1;
    u8 gapNum = pLocalNodeInfo->gapType;

    if((gapNum != 1) && (gapNum != 2) && (gapNum != 3)){
        gapNum = 1;
    }
    if(gapNum == 3){
        gapNum = 6;
    }

    memset(&mftdmaBandInfos,0,sizeof(mftdmaBandInfos));
    memset(mftdmaLocalSlots,0,sizeof(mftdmaLocalSlots));
    memset(mftdmaExternalTxMap,0,sizeof(mftdmaExternalTxMap));
    memset(mftdmaExternalRxMap,0,sizeof(mftdmaExternalRxMap));

    mftdmaInitSfTypes(gapNum);
    mftdmaGenerateRuMap(sf0Num,controlSubFrameNum);
    mftdmaInitStaticSchedule(sf0Num,controlSubFrameNum,maxNodeNum);
    mftdmaUpdateLinkInfos();
    mftdmaUpdateDemand();
    mftdmaUpdateSchedule();
}

void nw_resource_grant_fi_rx_hdl(void *msgBody)
{
    nwSduIndMsg_t        *pInd;
    ctrl_msg_t           *pCtrl;
    frameResourceInfos_t  fiLocal;
    if(msgBody == NULL){
        return;
    }
    /* NW body from RX MAC is nwSduIndMsg_t: [macRxheader_t][ctrl_msg_t][payload]. */
    pInd  = (nwSduIndMsg_t *)msgBody;
    pCtrl = (ctrl_msg_t *)(pInd->aucData);
    if(pCtrl->msg_type != NW_BANDWIDTH_FI)
    {
        plLog(WARN, "FI rx: unexpected ctrl type %d, drop\r\n", pCtrl->msg_type);
        return;
    }
    memcpy(&fiLocal, pCtrl->msgbody, sizeof(fiLocal));
    mftdmaHandleFrameInformation(&fiLocal);
}

void nw_resource_grant_periodic_update(void)
{
    mftdmaUpdateLinkInfos();
    mftdmaUpdateDemand();
    mftdmaAgeAndCheckSlots();
    mftdmaAdjustTxDemand();
    mftdmaSendFrameInformation();
    mftdmaUpdateSchedule();

    memset(mftdmaExternalTxMap,0,sizeof(mftdmaExternalTxMap));
    memset(mftdmaExternalRxMap,0,sizeof(mftdmaExternalRxMap));
}

#endif /* DYNAMIC_SF_ALLOC_MFTDMA */

#ifdef __cplusplus
}
#endif
