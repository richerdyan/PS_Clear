/**************************************************************************/
/*                                                                        */
/*       Copyright (c) Inspur. All rights reserved.                       */
/*                                                                        */
/**************************************************************************/

#ifndef _SYS_TYPES_H_
#define _SYS_TYPES_H_

typedef unsigned char           Uint8;
typedef unsigned short          Uint16;
typedef unsigned int            Uint32;
typedef unsigned long long      Uint64;

/* Signed integer definitions (64bit, 40bit, 32bit, 16bit) follow... */
typedef char                    Int8;
typedef short                   Int16;
typedef int                     Int32;
typedef long long               Int64;

typedef volatile unsigned long	vu_long;

typedef int                     bool;

#define __INLINE__              __inline
typedef unsigned char           uint8_t;
typedef unsigned short          uint16_t;
typedef unsigned long           uint32_t;
typedef unsigned int            size_t;
typedef unsigned char           BYTE;

#define true                    1
#define false                   0

#define BIT0                    0x00000001
#define BIT1                    0x00000002
#define BIT2                    0x00000004
#define BIT3                    0x00000008
#define BIT4                    0x00000010
#define BIT5                    0x00000020
#define BIT6                    0x00000040
#define BIT7                    0x00000080
#define BIT8                    0x00000100
#define BIT9                    0x00000200
#define BIT10                   0x00000400
#define BIT11                   0x00000800
#define BIT12                   0x00001000
#define BIT13                   0x00002000
#define BIT14                   0x00004000
#define BIT15                   0x00008000
#define BIT16                   0x00010000
#define BIT17                   0x00020000
#define BIT18                   0x00040000
#define BIT19                   0x00080000
#define BIT20                   0x00100000
#define BIT21                   0x00200000
#define BIT22                   0x00400000
#define BIT23                   0x00800000
#define BIT24                   0x01000000
#define BIT25                   0x02000000
#define BIT26                   0x04000000
#define BIT27                   0x08000000
#define BIT28                   0x10000000
#define BIT29                   0x20000000
#define BIT30                   0x40000000
#define BIT31                   0x80000000

#ifndef NULL
#define NULL                    0x00000000
#endif

#define GET_REG32(r)            (*((volatile unsigned int*)(r)))
#define SET_REG32(r,v)          (*((volatile unsigned int*)(r)) = ((unsigned int)(v)))
#define GET_REG(r)              (*((volatile unsigned int*)(r)))
#define SET_REG(r,v)            (*((volatile unsigned int*)(r)) = ((unsigned int)(v)))
#define SET_BIT(X,Y)            ((*(volatile unsigned int*)X) |= (0x00000001<<(Y)))
#define W1C_BIT(X,Y)            ((*(volatile unsigned long *)X) =(0x00000001<<(Y)))
#define CLR_BIT(X,Y)            ((*(volatile unsigned int*)X) &= (~(0x00000001<<(Y))))
#define GET_REG16(r)            (*((volatile unsigned short*)(r)))
#define SET_REG16(r,v)          (*((volatile unsigned short*)(r)) = ((unsigned short)(v)))
#define GET_REG8(r)             (*((volatile unsigned char*)(r)))
#define SET_REG8(r,v)           (*((volatile unsigned char*)(r)) = ((unsigned char)(v)))

#define ALIGNED(n)              __attribute__ ((aligned (n)))

static __INLINE__ uint8_t readb(const unsigned long addr)
{
    return (*((volatile uint8_t *)(addr)));
}

static __INLINE__ uint16_t readw(const unsigned long addr)
{
    return (*((volatile uint16_t *)(addr)));
}

static __INLINE__ uint32_t readl(const unsigned long addr)
{
    return (*((volatile uint32_t *)(addr)));
}

static __INLINE__ void writeb(uint8_t b, unsigned long addr)
{
    *((volatile uint8_t  *)(addr)) = ((uint8_t)(b));
}

static __INLINE__ void writew(uint16_t b, unsigned long addr)
{
    *((volatile uint16_t *)(addr)) = ((uint16_t)(b));
}

static __INLINE__ void writel(uint32_t b, unsigned long addr)
{
    *((volatile uint32_t   *)(addr)) = ((uint32_t)(b));
}

#endif
