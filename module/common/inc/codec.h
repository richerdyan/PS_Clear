/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef __CODEC_H__
#define __CODEC_H__

#include   <stdio.h>
#include   "os_porting.h"
#include   "pl_log.h"
#include "sysmem.h"


#define codec_NOT_USED(x) (void)(x)



typedef struct
{
   u32 shiftRegister;
   u32 shiftRegisterLength;
   u8 *pCodecBufferStart;
   u8 *pCodecBuffer;
   u8 *pCodecBufferEnd;
   u32 result;
} tCodec_Context;

typedef struct
{
   u32 shiftRegister;
   u32 shiftRegisterLength;
   tData_Unit *pDataUnitCurr;
   tData_Unit *pDataUnitPre;
   u32 currUnitDataOffset;
   u32 length;
   u32 result;
} tCodec_segMem_Context;


void codec_Error( tCodec_Context *pContext, u32 errorCode );
extern void codec_ContexInit( tCodec_Context *pContext, u8 *buffer, u32 bufferLength );
extern void codec_FlushBuffer( tCodec_Context *pContext );
extern void codec_PutBits( tCodec_Context *pContext, u32 numBits, u32 data );
extern int codec_getDataSize( tCodec_Context *pContext );

extern void codec_SkipLongBits( tCodec_Context *pContext, u32 numBits );
extern void codec_GetLongBits( tCodec_Context *pContext, u32 numBits, u8 *outCodec_PutBuffer );
extern u32 codec_GetBits( tCodec_Context *pContext, u32 numBits );

extern void codec_PutLongBits( tCodec_Context *pContext, u32 numBits, u8 *data );


extern tData_Unit *codec_ContexGetCurrDataUnit(tCodec_segMem_Context *pContext);
extern tData_Unit *codec_ContexGetPreDataUnit(tCodec_segMem_Context *pContext);
extern u32 codec_ContexGetCurrUnitDataOffset(tCodec_segMem_Context *pContext);
extern u32 codec_ContexGetLength(tCodec_segMem_Context *pContext);
extern void codec_segMem_PutLongBits( tCodec_segMem_Context *pContext, u32 numBits, u8 *data );
extern void codec_segMem_PutBits( tCodec_segMem_Context *pContext, u32 numBits, u32 data );
extern void codec_segMem_GetLongBits( tCodec_segMem_Context *pContext, u32 numBits, u8 *outCodec_PutBuffer );
extern u32 codec_segMem_GetBits( tCodec_segMem_Context *pContext, u32 numBits );
//static u32 codec_segMem_GetShortBits( tCodec_segMem_Context *pContext, u32 numBits );
extern void codec_segMem_FlushBuffer( tCodec_segMem_Context *pContext );
extern void codec_segMem_ContexInit( tCodec_segMem_Context *pContext, tData_Unit *pDataUnit,u32 currDataSeg);



#endif /* __CODEC_H__ */

