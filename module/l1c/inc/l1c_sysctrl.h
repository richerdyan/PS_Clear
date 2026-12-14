/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef L1C_SYSCTRL_H
#define L1C_STSCTRL_H
#include "data_type_def.h"
#include "l1_interface.h"


typedef struct {
    u8 subframe_check;    /* added for sfn, sf checking when interrupt lost*/
    u8 frame_check;
    u16 reserve;    /* rach length in pdsch_header */
}l1c_sysctrl_t;

void l1c_sysctrl_init();
void l1c_sysctrl_interrupt_hdl();
void l1c_sem_give();
void l1_dsp_sendCaliCmd(char *cmd_str);

#endif

