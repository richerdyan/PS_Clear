/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#ifndef __CIPHER_KEY_H__
#define __CIPHER_KEY_H__
#include "sys_common.h"

extern unsigned char integrityResult[16];

//initionlize cipher key
void init_cipher_key();
//obtain cipher key of nodeId
unsigned char* get_cipher_key(unsigned char nodeId);
//obtain integirty key of nodeId
unsigned char* get_integirty_key();
//obtain integirty count
unsigned int get_integirty_count();

#endif
