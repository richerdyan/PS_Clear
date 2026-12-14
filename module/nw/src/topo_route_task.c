/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include   <stdio.h>
#include   "os_porting.h"
#include   "msg.h"
#include   "ps_sw_config.h"
#include   "node_infos_base.h"
#include   "pl_log.h"


#undef THIS_MODULE
#define THIS_MODULE           MODULE_TOPO

void    topoAndRouteTaskEntry(ul32 taskInPara)
{
#if 0
	u32 status;
    msg_head_struct_t msg = { 0 };
    u32 topoAndRouteCnt = 0;
    //u32 eventInFact = 0;


    /* topoAndRoute task */
    while (1)
    {
        /* Print results.  */
        plLog(INF, "TopAndRoute task : %d \n", topoAndRouteCnt++);
        //printf("TopAndRoute task : %d \n", topoAndRouteCnt++);
        //extern int test_rout_main(void);
        //test_rout_main();
        status = osalQueuePend(&topoAndRouteQ, &msg);
        //plLog(INF,"Task %d: get msg status:= %d \n", taskInPara, status);

        /*!  For updating nodeInfosBase, Must firstly get nodeInfosBaseSem, */
        if (TX_SUCCESS == osalSemAccept(&nodeInfosBaseSem))
        {
            plLog(INF, "topo&route: get nodeInfosBaseSem. \n");
            nodeInfosBase.localNodeInfos.freqBand = 20;           

            /*!  After this semaphore is used, MUST free this sempahore so that other task could use nodeInfosBase.*/
            status = osalSemPost(&nodeInfosBaseSem);
            plLog(INF, "topo&route: Post nodeInfosBaseSem. \n");
        }

        //add message dispose entry
        if (status == TX_SUCCESS)
        {
            plLog(INF, "Msg is received by nw task. \n");

            if (msg.dstId == taskInPara)
            {
                switch (msg.msgId)
                {
                default:
                    break;
                }
                /*Receiver needs to free the msgBody block into block pool.  */
                if (msg.msgBody)
                {
                    status = osalBlockPutApi((void*)msg.msgBody,__func__,__LINE__);
                    if (TX_SUCCESS == status)
                    {
                        plLog(INF, "Free msgBody status");
                        msg.msgBody = TX_NULL;
                    }
                    else
                    {
                        plLog(ERR, "Free msgBody status:%u", status);
                    }
                }

            }
            else
            {
                plLog(ERR, "Destination Id error! Discards this msg! \n");
            }

        }
        /* Sleep for 10 ticks.  */
        //osalTaskSleep(15);
    }
#endif
}



