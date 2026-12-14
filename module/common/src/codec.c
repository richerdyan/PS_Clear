/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#include "codec.h"
#include "sysmem.h"

#undef THIS_MODULE
#define THIS_MODULE           MODULE_CODEC

#define UA1_ERROR( x ) plLog(ERR," error occur in %s %d error code %d\n", __FILE__, __LINE__,x);codec_Error( pContext, x )
#define codec_assert(x) if(!(x)) {plLog(ERR,"Assert  failed %s:%d", __FILE__, __LINE__);}
 BOOL g_codecGetFailure = FALSE;

  _NO_INSTRUMENT_   

void codec_Error( tCodec_Context *pContext, u32 errorCode )
{
    pContext->result = errorCode;
}

#define MAX_BITS_FOR_SHORT (24)
#define BIT_MASK_ARRAY_LENGTH (33)

static const u32 bitMask[BIT_MASK_ARRAY_LENGTH]=
{
0x00000000,
0x00000001, 0x00000003, 0x00000007, 0x0000000f,
0x0000001f, 0x0000003f, 0x0000007f, 0x000000ff,
0x000001ff, 0x000003ff, 0x000007ff, 0x00000fff,
0x00001fff, 0x00003fff, 0x00007fff, 0x0000ffff,
0x0001ffff, 0x0003ffff, 0x0007ffff, 0x000fffff,
0x001fffff, 0x003fffff, 0x007fffff, 0x00ffffff,
0x01ffffff, 0x03ffffff, 0x07ffffff, 0x0fffffff,
0x1fffffff, 0x3fffffff, 0x7fffffff, 0xffffffff
};


#define PACK_BYTE_IN_BLOCK(pTbData,currDataSeg, data)\
	if((currDataSeg + 1) > pTbData->length && pTbData->pNext != NULL)	\
	 {\
	    pTbData = pTbData->pNext;\
	    currDataSeg = 0;\
	 }\
	 pTbData->pDataSeg[currDataSeg] = data;\
	 currDataSeg++;							\

#define UNPACK_BYTE_IN_BLOCK(pContext, data)\
	if((pContext->currUnitDataOffset + 1) > pContext->pDataUnitCurr->length && pContext->pDataUnitCurr->pNext != NULL) \
	 {\
	 	pContext->pDataUnitPre = pContext->pDataUnitCurr;\
		pContext->pDataUnitCurr = pContext->pDataUnitCurr->pNext;\
		pContext->currUnitDataOffset = 0;\
	 }\
	 data = pContext->pDataUnitCurr->pDataSeg[pContext->currUnitDataOffset];		\
	 pContext->currUnitDataOffset++; 							\
	 pContext->length++;\
	
/***************************************************************************************
* Function: 	codec_GetShortBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
static u32 codec_GetShortBits( tCodec_Context *pContext, u32 numBits )
{
   u32 value;

   codec_assert( numBits <= MAX_BITS_FOR_SHORT );

   while ( numBits > pContext->shiftRegisterLength )
   {
      if( pContext->pCodecBuffer >= pContext->pCodecBufferEnd )
      {
         UA1_ERROR( 5 );
         g_codecGetFailure = TRUE;
      }

      pContext->shiftRegister |= *pContext->pCodecBuffer++ << (24 - pContext->shiftRegisterLength);
      pContext->shiftRegisterLength += 8;
   }

   value = pContext->shiftRegister >> (32 - numBits);
   pContext->shiftRegister <<= numBits;
   pContext->shiftRegisterLength -= numBits;

   return( value );
}

/***************************************************************************************
* Function: 	codec_GetBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_  
extern u32 codec_GetBits( tCodec_Context *pContext, u32 numBits )
{
   u32 value;

   codec_assert( numBits <= 32 );

   if ( numBits <= MAX_BITS_FOR_SHORT )
   {
      value = (u32)codec_GetShortBits( pContext, numBits );
   }
   else
   {
      value = (u32)codec_GetShortBits( pContext, MAX_BITS_FOR_SHORT );
      numBits -= MAX_BITS_FOR_SHORT;
      //big endian so first n bits go at top of word
      value <<= numBits;
      value |= (u32)codec_GetShortBits( pContext, numBits );
   }
   return( value );
}

/***************************************************************************************
* Function: 	codec_GetLongBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_  
extern void codec_GetLongBits( tCodec_Context *pContext, u32 numBits, u8 *outCodec_PutBuffer )
{
   while ( numBits >= 8 )
   {
      if( pContext->pCodecBuffer >= pContext->pCodecBufferEnd )
      {
         UA1_ERROR( 6 );
         g_codecGetFailure = TRUE;
      }

      pContext->shiftRegister |= *pContext->pCodecBuffer++ << (24 - pContext->shiftRegisterLength);
      *outCodec_PutBuffer++ = (u8)(pContext->shiftRegister >> 24);
      pContext->shiftRegister <<= 8;
      numBits-= 8;
   }

   if ( numBits )
   {
      *outCodec_PutBuffer = (u8)(codec_GetShortBits( pContext, numBits ) << (8 - numBits));
   }
}

/***************************************************************************************
* Function: 	codec_SkipLongBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_  
extern void codec_SkipLongBits( tCodec_Context *pContext, u32 numBits )
{
   while ( numBits >= 8 )
   {
      if( pContext->pCodecBuffer >= pContext->pCodecBufferEnd )
      {
         UA1_ERROR( 6 );
      }

      pContext->shiftRegister |= *pContext->pCodecBuffer++ << (24 - pContext->shiftRegisterLength);
      pContext->shiftRegister <<= 8;
      numBits-= 8;
   }

   if ( numBits )
   {
      codec_GetShortBits( pContext, numBits );
   }
}

/***************************************************************************************
* Function: 	codec_ContexInit
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_ContexInit( tCodec_Context *pContext, u8 *buffer, u32 bufferLength )
{
	pContext->pCodecBufferStart = buffer;
	pContext->pCodecBuffer = buffer;
	pContext->pCodecBufferEnd = buffer + bufferLength;
	pContext->shiftRegister = pContext->shiftRegisterLength = 0;
	pContext->result = 0;
}

/***************************************************************************************
* Function: 	codec_FlushBuffer
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_FlushBuffer( tCodec_Context *pContext )
{
   if( pContext->shiftRegisterLength > 0 )
   {
		if( pContext->pCodecBuffer > pContext->pCodecBufferEnd )
		{
			UA1_ERROR( 40 );
		}
      *pContext->pCodecBuffer++ = (u8)(pContext->shiftRegister >> 24);
      //add
      pContext->shiftRegisterLength = 0;
      pContext->shiftRegister = 0;
   }
}

/***************************************************************************************
* Function: 	codec_PutShortBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
static void codec_PutShortBits( tCodec_Context *pContext, u32 numBits, u32 data )
{
   codec_assert( numBits <= MAX_BITS_FOR_SHORT );
   
   if ( 0 != (data & ~bitMask[numBits]) )
   {
	   //SYS_ERR_0(" Encoding failed!\n");
	   data &= bitMask[numBits];
   }

   pContext->shiftRegister |= data << (32 - pContext->shiftRegisterLength - numBits);
   pContext->shiftRegisterLength += numBits;

   while ( pContext->shiftRegisterLength >= 8 )
   {
   		if( pContext->pCodecBuffer > pContext->pCodecBufferEnd )
		{
			UA1_ERROR( 41 );
		}
      *pContext->pCodecBuffer++ = (u8)(pContext->shiftRegister >> 24);
      pContext->shiftRegister <<= 8;
      pContext->shiftRegisterLength -= 8;
   }
}

/***************************************************************************************
* Function: 	codec_PutBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_PutBits( tCodec_Context *pContext, u32 numBits, u32 data )
{
   codec_assert( numBits <= 32 );

   if( numBits > MAX_BITS_FOR_SHORT )
   {
      //Insert top 24 bits 
	   codec_PutShortBits( pContext, MAX_BITS_FOR_SHORT, data >> (numBits - MAX_BITS_FOR_SHORT) );
      //reduce amount to fit, and then mask off bits inserted
      numBits -= MAX_BITS_FOR_SHORT;
      data &= bitMask[numBits];
   }

   codec_PutShortBits( pContext, numBits, data );
}

/***************************************************************************************
* Function: 	codec_PutLongBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_PutLongBits( tCodec_Context *pContext, u32 numBits, u8 *data )
{
   while ( numBits >= 8 )
   {
      pContext->shiftRegister |= *data++ << ( 24 - pContext->shiftRegisterLength );
	  if( pContext->pCodecBuffer > pContext->pCodecBufferEnd )
  	  {
  		UA1_ERROR( 42 );
  	  }
      *pContext->pCodecBuffer++ = (u8)(pContext->shiftRegister >> 24);
      pContext->shiftRegister <<= 8;
      numBits -= 8;
   }

   if ( numBits )
   {
      codec_PutShortBits( pContext, numBits, *data >> (8 - numBits) );
   }
}

/***************************************************************************************
* Function: 	codec_getDataSize
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern int codec_getDataSize( tCodec_Context *pContext )
{
    return pContext->pCodecBuffer - pContext->pCodecBufferStart;
}
/*
void codec_UT0()
{
    u8 *ppEncoded = NULL;
    tCodec_Context encodetcodec_Context = {0};
    tCodec_Context *pContext = &encodetcodec_Context;

    ppEncoded = malloc(4000); 
    codec_ContexInit( pContext, ppEncoded, 4000 );

    codec_PutBits( pContext, 5, 0x11);
    codec_PutBits( pContext, 9, 0x101 );
    codec_PutBits( pContext, 11,0x711);
    codec_PutBits( pContext, 7,0x71);
    codec_PutBits( pContext, 3, 0x6);
    codec_PutBits( pContext, 32, 0x7F000001);
    codec_PutBits( pContext, 3, 0x6);

    plLog(INF, "shiftRegisterLength:%d,length:%d",pContext->shiftRegisterLength,pContext->pCodecBuffer - pContext->pCodecBufferStart);

    codec_FlushBuffer( pContext );
    
    plLog(INF, "after shiftRegisterLength:%d,length:%d",pContext->shiftRegisterLength,pContext->pCodecBuffer - pContext->pCodecBufferStart);
    
    codec_ContexInit( pContext, ppEncoded, 4000 );

    plLog(INF, "%s,get value:0x%x\n",__func__,codec_GetBits(pContext,5));
    plLog(INF, "%s,get value:0x%x\n",__func__,codec_GetBits(pContext,9));
    plLog(INF, "%s,get value:0x%x\n",__func__,codec_GetBits(pContext,11));
    plLog(INF, "%s,get value:0x%x\n",__func__,codec_GetBits(pContext,7));
    //plLog(INF, "%s,get value:0x%x\n",__func__,codec_GetBits(pContext,3));
    codec_SkipLongBits(pContext, 3);
    plLog(INF, "%s,get value:0x%x\n",__func__,codec_GetBits(pContext,32));
    plLog(INF, "%s,get value:0x%x\n",__func__,codec_GetBits(pContext,3));

    

    free(ppEncoded);

}
*/

/************************************************************************************************
* Function: 	codec_segMem_ContexInit
*
* Parameters:  
*				pContext: 编解码控制句柄
*				pDataUnit: 内存控制单元，指向数据头
*				offset: 当前内存控制单元数据起始位置
*
* Returns:		void
*				
*
* Description:	初始化分段内存编解码控制单元信息
*************************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_segMem_ContexInit( tCodec_segMem_Context *pContext, tData_Unit *pDataUnit,u32 offset)
{
    pContext->pDataUnitPre = pContext->pDataUnitCurr = pDataUnit;
    pContext->shiftRegister = pContext->shiftRegisterLength = 0;
    pContext->result = 0;
	pContext->length = 0;
	pContext->currUnitDataOffset = offset;
}
/************************************************************************************************
* Function: 	codec_ContexGetCurrDataUnit
*
* Parameters:  
*				pContext: 编解码控制句柄
*
* Returns:		当前编解码处理的内存数据单元指针
*				
*
* Description:	获取当前编解码处理的内存数据单元指针
*************************************************************************************************/
  _NO_INSTRUMENT_   
extern tData_Unit *codec_ContexGetCurrDataUnit(tCodec_segMem_Context *pContext)
{
	return pContext->pDataUnitCurr;
}
/************************************************************************************************
* Function: 	codec_ContexGetPreDataUnit
*
* Parameters:  
*				pContext: 编解码控制句柄
*
* Returns:		当前编解码处理的内存数据单元的pre指针
*				
*
* Description:	获取当前编解码处理的内存数据单元的pre指针
*************************************************************************************************/
  _NO_INSTRUMENT_   
extern tData_Unit *codec_ContexGetPreDataUnit(tCodec_segMem_Context *pContext)
{
	return pContext->pDataUnitPre;
}

/************************************************************************************************
* Function: 	codec_ContexGetCurrUnitDataOffset
*
* Parameters:  
*				pContext: 编解码控制句柄
*
* Returns:		当前编解码处理的内存数据单数据偏移
*				
*
* Description:	获取当前编解码处理的内存数据单数据偏移
**************************************************************************************************/
  _NO_INSTRUMENT_   
extern u32 codec_ContexGetCurrUnitDataOffset(tCodec_segMem_Context *pContext)
{
	return pContext->currUnitDataOffset;
}

/************************************************************************************************
* Function: 	codec_ContexGetLength
*
* Parameters:  
*				pContext: 编解码控制句柄
*
* Returns:		当前编解码处理的总长度
*				
*
* Description:	获取codec_ContexGetLength
*******************************************************************************************************/
  _NO_INSTRUMENT_   
extern u32 codec_ContexGetLength(tCodec_segMem_Context *pContext)
{
	return pContext->length;
}

/************************************************************************************************
* Function: 	codec_segMem_FlushBuffer
*
* Parameters:  
*				pContext: 编解码控制句柄
*
* Returns:		void
*				
*
* Description:	将当前编解码未写入的bit数据按byte方式写入到内存中
*******************************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_segMem_FlushBuffer( tCodec_segMem_Context *pContext )
{
   if( pContext->shiftRegisterLength > 0 )
   {
	  PACK_BYTE_IN_BLOCK(pContext->pDataUnitCurr,pContext->currUnitDataOffset,(u8)(pContext->shiftRegister >> 24));
      pContext->length++;
      pContext->shiftRegisterLength = 0;
      pContext->shiftRegister = 0;
   }
}

/************************************************************************************************
* Function: 	codec_segMem_GetShortBits
*
* Parameters:  
*				pContext: 编解码控制句柄
				numBits: 获取数据的bit数
*
* Returns:		获取相应bit数的数据值，其中bits小于等于24位
*				
*
* Description:	获取bit数小于24bit的数值
**************************************************************************************************/
  _NO_INSTRUMENT_   
static u32 codec_segMem_GetShortBits( tCodec_segMem_Context *pContext, u32 numBits )
{
   u32 value;
   u8 ucData;

   codec_assert( numBits <= MAX_BITS_FOR_SHORT );

   while ( numBits > pContext->shiftRegisterLength )
   {
	  UNPACK_BYTE_IN_BLOCK(pContext,ucData);
      pContext->shiftRegister |= ucData << (24 - pContext->shiftRegisterLength);
      pContext->shiftRegisterLength += 8;
   }

   value = pContext->shiftRegister >> (32 - numBits);
   pContext->shiftRegister <<= numBits;
   pContext->shiftRegisterLength -= numBits;

   return( value );
}

/************************************************************************************************
* Function: 	codec_segMem_GetBits
*
* Parameters:  
*				pContext: 编解码控制句柄
				numBits: 获取数据的bit数
*
* Returns:		获取相应bit数的数据值，其中bits小于等于32位
*				
*
* Description:	获取bit数小于32bit的数值
**************************************************************************************************/
  _NO_INSTRUMENT_   
extern u32 codec_segMem_GetBits( tCodec_segMem_Context *pContext, u32 numBits )
{
   u32 value;

   codec_assert( numBits <= 32 );

   if ( numBits <= MAX_BITS_FOR_SHORT )
   {
      value = (u32)codec_segMem_GetShortBits( pContext, numBits );
   }
   else
   {
      value = (u32)codec_segMem_GetShortBits( pContext, MAX_BITS_FOR_SHORT );
      numBits -= MAX_BITS_FOR_SHORT;
      /* big endian so first n bits go at top of word */
      value <<= numBits;
      value |= (u32)codec_segMem_GetShortBits( pContext, numBits );
   }
   return( value );
}


/***************************************************************************************
* Function: 	codec_segMem_GetLongBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_segMem_GetLongBits( tCodec_segMem_Context *pContext, u32 numBits, u8 *outCodec_PutBuffer )
{
	u8 ucdata;
	
   while ( numBits >= 8 )
   {
   	   UNPACK_BYTE_IN_BLOCK(pContext,ucdata); 
      pContext->shiftRegister |= ucdata << (24 - pContext->shiftRegisterLength);
      *outCodec_PutBuffer++ = (u8)(pContext->shiftRegister >> 24);
      pContext->shiftRegister <<= 8;
      numBits-= 8;
   }

   if ( numBits )
   {
      *outCodec_PutBuffer = (u8)(codec_segMem_GetShortBits( pContext, numBits ) << (8 - numBits));
   }
}

/***************************************************************************************
* Function: 	codec_segMem_PutShortBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
static void codec_segMem_PutShortBits( tCodec_segMem_Context *pContext, u32 numBits, u32 data )
{
   codec_assert( numBits <= MAX_BITS_FOR_SHORT );
   
   if ( 0 != (data & ~bitMask[numBits]) )
   {
	   //SYS_ERR_0(" Encoding failed!\n");
	   data &= bitMask[numBits];
   }

   pContext->shiftRegister |= data << (32 - pContext->shiftRegisterLength - numBits);
   pContext->shiftRegisterLength += numBits;

   while ( pContext->shiftRegisterLength >= 8 )
   {
	  PACK_BYTE_IN_BLOCK(pContext->pDataUnitCurr,pContext->currUnitDataOffset,(u8)(pContext->shiftRegister >> 24));
	  pContext->length++;
      pContext->shiftRegister <<= 8;
      pContext->shiftRegisterLength -= 8;
   }
}

/***************************************************************************************
* Function: 	codec_segMem_PutBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_segMem_PutBits( tCodec_segMem_Context *pContext, u32 numBits, u32 data )
{
   codec_assert( numBits <= 32 );

   if( numBits > MAX_BITS_FOR_SHORT )
   {
      /* Insert top 24 bits */
	   codec_segMem_PutShortBits( pContext, MAX_BITS_FOR_SHORT, data >> (numBits - MAX_BITS_FOR_SHORT) );
      /* reduce amount to fit, and then mask off bits inserted */
      numBits -= MAX_BITS_FOR_SHORT;
      data &= bitMask[numBits];
   }

   codec_segMem_PutShortBits( pContext, numBits, data );
}
/***************************************************************************************
* Function: 	codec_segMem_PutLongBits
*
* Parameters:  
*				
*				
*
* Returns:		
*
* Description:	
***************************************************************************************/
  _NO_INSTRUMENT_   
extern void codec_segMem_PutLongBits( tCodec_segMem_Context *pContext, u32 numBits, u8 *data )
{
   while ( numBits >= 8 )
   {
      pContext->shiftRegister |= *data++ << ( 24 - pContext->shiftRegisterLength );	  
	  PACK_BYTE_IN_BLOCK(pContext->pDataUnitCurr,pContext->currUnitDataOffset,(u8)(pContext->shiftRegister >> 24));
	  pContext->length++;
      pContext->shiftRegister <<= 8;
      numBits -= 8;
   }

   if ( numBits )
   {
      codec_segMem_PutShortBits( pContext, numBits, *data >> (8 - numBits) );
   }
}





