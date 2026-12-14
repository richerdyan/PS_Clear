/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include "cipher_key.h"

#define TAP1 22
#define TAP2 2
#define TAP3 1
#define TAP4 0

unsigned char chpherKey[MAX_NODE_NUM][16] = {0};
unsigned char cipherKeyMask[16] = {18,42,33,78,12,45,67,89,12,34,56,78,90,12,34,56};
unsigned char integirtyKey[16] ={0x97,0x34,0xFB,0x46,0xAC,0x04,0x72,0x34,0x97,0x34,0xFB,0x46,0xAC,0x04,0x72,0x34};
unsigned int integirtyCount = 0x12345678;
unsigned char integrityResult[16] = {0};
static unsigned char lfsr_generate_byte(unsigned int initVal,unsigned char byteOrder) {
    unsigned char byte = 0;
    static unsigned int lfsr;
    if(byteOrder == 0){
    	lfsr = initVal;
    }
    for (int i = 0; i < 8; i++) {
        //
        unsigned char bit = (lfsr) & 1;
        byte |= bit << i;
        //
        unsigned int feedback = (lfsr >> TAP1) ^ (lfsr >> TAP2) ^ (lfsr >> TAP3) ^ (lfsr >> TAP4);
        feedback &= 1;

        //
        lfsr = (lfsr >> 1) | (feedback << 31);
    }
    return byte;
}

static void generate_byte_prbs31(unsigned char *output, unsigned int lfsr, unsigned short byte_count){
	int i;
	for (i = 0; i < byte_count; i++) {
		output[i] = lfsr_generate_byte(lfsr,i) | cipherKeyMask[i];
	}
}

//initionalize cipher key
void init_cipher_key(){
    int i;
    unsigned int lfsr = 0;
    for(i = 0; i < MAX_NODE_NUM; i++){
        lfsr = i | (i << 5) | (i << 10) | (i << 15) | (i << 20) | (i << 25);
        generate_byte_prbs31(chpherKey[i], lfsr, 16);
    }
}

//obtain cipher key of nodeId
unsigned char* get_cipher_key(unsigned char nodeId){
    return chpherKey[nodeId-1];
}

//obtain integrity key
unsigned char* get_integirty_key(){
    return integirtyKey;	
}

//obtain integrity count
unsigned int get_integirty_count(){
    return integirtyCount;
}

