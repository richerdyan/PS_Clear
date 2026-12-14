#include "xparameters.h"
#include "xil_exception.h"
#include "xgpiops.h"
#include "cmd_handler.h"
#include "xil_cache.h"
#include "nx_zynq_eth_driver.h"
#include "lx_zynq_qspi_driver.h"
#include "ps_sw_config.h"
#include "psinterface.h"
#include "hal_misc.h"
#include "rf_data_capture.h"

#define	RESET_MIO  44
#define GPIO_DEVICE_ID		XPAR_XGPIOPS_0_DEVICE_ID

/************************** Constant Definitions ****************************/
#define RXCMD					1
#define RXDATA					2
#define TXDATA					3
#define TXDATA_PRE              4

#define DBG						xil_printf
#ifdef ZYNQ7S
#ifdef ZYNQ7035
#define PLATFORM                "ps_zynq7035"
#define PS_IMAGE_ADDR           0x10000000
#else
#define PLATFORM                "ps_zynq7s"
#define PS_IMAGE_ADDR           0x20000000
#endif
#else
#define PLATFORM                "ps_ultra"
#define PS_IMAGE_ADDR           0x40000000
#endif

#define PS_IMAGE_SIZE           0x300000
#define DSP_IMAGE_ADDR          0x100000
#define DSP_IMAGE_SIZE          0x200000

#define RAM_ADDR                (PS_IMAGE_ADDR + PS_IMAGE_SIZE)

#define VERSION                 "v1.0.1"
#define FSBL_VERSION            PLATFORM "-" VERSION

typedef struct
{
	u32 seq;
	u8 more;
} XEmac_Block_t;

#define MAX_TRANSFER_SIZE	(1500 - sizeof(XEmac_PktHdr_t) - sizeof(XEmac_Block_t))

#define PRODUCTNAME			    "NA"
#define SERIAL_NO               "NA"
#define CMD_MAX_TRANSFER_SIZE   64

#define IS_DIGIT(c)  ((c >= '0') && (c <= '9'))
#define IS_XDIGIT(c)  (((c >= '0') && (c <= '9')) || ((c >= 'a') && (c <= 'f')) || ((c >= 'A') && (c <= 'F')))
#define IS_LOWER(c) ((c >= 'a') && (c <= 'z'))
#define TOUPPER(c) (((c >= 'a') && (c <= 'z')) ? (c + ('A' - 'a')) : c)

#define XIL_DCACHE_FLUSH_RANGE  Xil_DCacheFlushRange
#define XIL_DCACHE_INVALIDATE_RANGE Xil_DCacheInvalidateRange

u32 uboot_addr;
u32 uboot_size;
u32 ramaddr = RAM_ADDR;
u32 flashaddr = 0;
u32 length;
static char* thiscommand = NULL;
static char command[64];

static u8 *BufferPtr = NULL;
u8 nextstage = RXCMD;
u8 *DataTxAddr = NULL;
u32 DataTxLength = 0;
u8 *DataRxAddr = NULL;
u32 DataRxLength = 0;
u32 LengthSent = 0;
#ifdef ZYNQ7S
static u32 TlbAttrChanged = 0;
#endif
#define RESPONSE_BIT 0x8000
enum
{
	XEMACPS_TYPE_CMD,
	XEMACPS_TYPE_DATA,
};

extern u8 MAC_ADDR[6];
u8 DST_MAC_ADDR[6] = { 0 };
extern void SoftwareReset(void);

__attribute__((__unused__)) static void dump_data(char *tag, char *data, u32 len, u32 outlen)
{
	DBG("[%s:%d]\r\n", tag, len);
	for (u32 i = 0; i < outlen; i++)
	{
		DBG("0x%02x ", data[i]);
		if ((i + 1) % 16 == 0)
		{
			DBG("\r\n");
		}
	}
	DBG("\r\n");
}

unsigned int DataRxComplete(u8* Buffer, u32 BufferLen)
{
	if (DataRxAddr == NULL || DataRxLength == 0)
	{
		return -1;
	}
	if (BufferLen > 0)
	{
		memcpy(DataRxAddr, Buffer, BufferLen);
		DataRxAddr += BufferLen;
		DataRxLength -= BufferLen;
	}
	//DBG("RECV %d, DataRxLength = %d\n", BufferLen, DataRxLength);
	if (DataRxLength == 0)
	{
		DBG("FINISH RECV %d, DataRxLength = %d, uboot_addr = 0x%x, uboot_size = %d\n", BufferLen, DataRxLength, uboot_addr, uboot_size);
		XIL_DCACHE_FLUSH_RANGE((INTPTR)uboot_addr, uboot_size);
		nextstage = RXCMD;
		CmdReplyTx("OKAY");
	}

	return 0;
}

void DataTxComplete(u32 BytesTxed)
{
	s32 ret;
	u32 len;
	static u32 seq = 0;

	if (nextstage != TXDATA && nextstage != TXDATA_PRE)
	{
		return;
	}

	if (DataTxAddr == NULL || DataTxLength == 0)
	{
		return;
	}

	if (BytesTxed == -1)
	{
		BytesTxed = LengthSent;
	}
	if (nextstage == TXDATA)
	{
		DataTxAddr += BytesTxed;
		DataTxLength -= BytesTxed;
		//DBG("DataTxLength  %d\n", DataTxLength);
		if (DataTxLength == 0)
		{
			nextstage = RXCMD;
			if (BufferPtr)
			{
				free(BufferPtr);
				BufferPtr = NULL;
				ramaddr = RAM_ADDR;
			}
#ifdef ZYNQ7S
			if (TlbAttrChanged)
			{
				SetMemTlbAttr(ramaddr, length, RESERVED);
				TlbAttrChanged = 0;
			}
#endif
			return;
		}
	}
	else if (nextstage == TXDATA_PRE)
	{
		nextstage = TXDATA;
		seq = 0;
	}
	if (DataTxLength > 0)
	{
		u8 more;
		len = DataTxLength > MAX_TRANSFER_SIZE ?
				MAX_TRANSFER_SIZE : DataTxLength;
		if (DataTxLength > MAX_TRANSFER_SIZE)
		{
			len = MAX_TRANSFER_SIZE;
			more = 1;
		}
		else
		{
			len = DataTxLength;
			more = 0;
		}

		//dump_data("In", DataTxAddr, len, 16);
		ret = DataTx(DataTxAddr, len, seq, more);
		if (ret != XST_SUCCESS)
		{
			xil_printf("Tx data failed(%d)\n", ret);
			return;
		}
		LengthSent = len;
	}
}

static void num_to_hex8(unsigned n, char *out)
{
	static char tohex[16] = "0123456789abcdef";
	int i;
	for (i = 7; i >= 0; i--)
	{
		out[i] = tohex[n & 15];
		n >>= 4;
	}
	out[8] = 0;
}

static unsigned long simple_strtoul(const char *cp, char **endp, unsigned int base)
{
	unsigned long result = 0, value;

	if (*cp == '0')
	{
		cp++;
		if ((*cp == 'x') && IS_XDIGIT(cp[1]))
		{
			base = 16;
			cp++;
		}
		if (!base)
		{
			base = 8;
		}
	}
	if (!base)
	{
		base = 10;
	}
	while (IS_XDIGIT(*cp)
			&& (value =
					IS_DIGIT(*cp) ?
							*cp - '0' :
							(IS_LOWER(*cp) ? TOUPPER(*cp) : *cp) - 'A' + 10)
					< base)
	{
		result = result * base + value;
		cp++;
	}
	if (endp)
		*endp = (char *) cp;
	return result;
}

static void setcommand(char* buf, u32 buf_len)
{
	memcpy(command, buf, buf_len);
	command[buf_len] = 0;
	thiscommand = command;
}

/*static char* getcommand(void)
{
	return thiscommand;
}*/

static int nextcommand(void)
{
	while (*thiscommand)
	{
		if (*thiscommand == ':')
		{
			thiscommand++;
			return 1;
		}
		thiscommand++;
	}
	return 0;
}

static int checkcommand(char* command)
{
	int i = 0;
	while (*command)
	{
		if (*command == thiscommand[i])
		{
			command++;
			i++;
		}
		else
			return 0;
	}
	return 1;
}

static unsigned int getcommand2ul(void)
{
	return simple_strtoul(thiscommand, NULL, 16);
}

static void usb_delay(u32 t)
{
	u32 i;

	for (i = 0; i < t; i++)
		__asm("nop");
	//delay for a while

	return;
}

void CmdRxComplete(u8* Buffer, u32 BufferLen)
{
	s32 Status = XST_FAILURE;

	if (Buffer == NULL || BufferLen == 0)
	{
		return;
	}

	setcommand((char *) Buffer, BufferLen);
	DBG("CMD %s\n", Buffer);

	if (checkcommand("reboot"))
	{
		CmdReplyTx("OKAY");
		usb_delay(100000);
		//DevStop();
		SoftwareReset();
		return;
	}

	if (checkcommand("getreg"))
	{
		nextcommand();
		if (checkcommand("0x") || checkcommand("0X"))
		{
			unsigned int addr = getcommand2ul();
			DBG("addr=%x", addr);
			if (!(addr & 0x3))
			{
				// 0x90000000 - 0xa0000000  0xe0000000 - 0xe02fffff 0xf8000000 - 0xf8ffffff
				if ((addr >= 0x90000000 && addr <= 0xa0000000)
					|| (addr >= 0xe0000000 && addr <= 0xe02fffff)
					|| (addr >= 0xf8000000 && addr <= 0xf8ffffff))
				{
					nextcommand();
					if (checkcommand("0x") || checkcommand("0X"))
					{
						char response[64];
						u32 value;
						value = Xil_In32(addr);
						DBG("get value=%x\n", value);
						strcpy(response, "OKAY:0x");
						num_to_hex8(value, response + 7);
						CmdReplyTx(response);
						return;
					}
				}
			}
		}
		CmdReplyTx("FAIL");
		return;
	}

	if (checkcommand("getvar"))
	{
		char response[64];
		strcpy(response, "OKAY");
		nextcommand();
		if (checkcommand("version"))
		{
			strcpy(response + 4, FSBL_VERSION);
		}
		else if (checkcommand("product"))
		{
			strcpy(response + 4, PRODUCTNAME);
		}
		else if (checkcommand("serialno"))
		{
			strcpy(response + 4, SERIAL_NO);
		}
		else if (checkcommand("0x") || checkcommand("0X"))
		{
			char str[12];
			volatile unsigned int addr = getcommand2ul();
			num_to_hex8(*((unsigned int*) addr), str);
			strcat(response, thiscommand);
			strcat(response, "=");
			strcat(response, "0x");
			strcat(response, str);
		}
		else
		{
			DBG("UNKONW COMMAND!");
			CmdReplyTx("FAIL");
			return;
		}
		CmdReplyTx(response);
		return;
	}

	if (checkcommand("setfls"))
	{
		nextcommand();
		if (checkcommand("0x") || checkcommand("0X"))
		{
			flashaddr = getcommand2ul();
			CmdReplyTx("OKAY");
		}
		else
		{
			DBG("UNKONW COMMAND!");
			CmdReplyTx("FAIL");
		}
		return;
	}

	if (checkcommand("readfls"))
	{
		nextcommand();
		if (checkcommand("0x") || checkcommand("0X"))
		{
			length = getcommand2ul();
			uboot_size = length;
			if (BufferPtr)
			{
				free(BufferPtr);
				BufferPtr = NULL;
				ramaddr = RAM_ADDR;
			}
			BufferPtr = (u8 *)malloc(length);
			if (BufferPtr)
			{
				ramaddr = (u32) BufferPtr;
				DBG("read flashaddr %p, size %d, ramadd %p\n", flashaddr,
						uboot_size, ramaddr);
				Status = qspi_flash_read(flashaddr, (void *)ramaddr, uboot_size);
				if (Status == XST_SUCCESS)
				{
					XIL_DCACHE_FLUSH_RANGE((INTPTR)ramaddr, uboot_size);
					CmdReplyTx("OKAY");
					return;
				}
				else
				{
					DBG("[ERR] flash read err %d\n", Status);
				}
			}
		}

		CmdReplyTx("FAIL");
		return;
	}

#ifdef ZYNQ7S
	if (checkcommand("rfcap"))
	{
		u16 subf;
		u16 subfNum;

		nextcommand();
		if (checkcommand("0x") || checkcommand("0X"))
		{
			subf = getcommand2ul();
			DBG("subf=%d\n", subf);
			nextcommand();
			if (checkcommand("0x") || checkcommand("0X"))
			{
				subfNum = getcommand2ul();
				DBG("subfNum %d\n", subfNum);
				CaptureRxDataOnce(subf, subfNum);
				CmdReplyTx("OKAY");
				return;
			}
		}

		CmdReplyTx("FAIL");
		return;
	}
	if (checkcommand("rfdump"))
	{
		nextcommand();
		if (checkcommand("0x") || checkcommand("0X"))
		{
			length = getcommand2ul();
			DataTxAddr = (u8 *) ADDR_DUMPDATA_START;
			DataTxLength = length;
			nextstage = TXDATA_PRE;
			DBG("send %p %d\n", ADDR_DUMPDATA_START, length);
			CmdReplyTx("OKAY");
			DataTxComplete(0);
		}
		else
		{
			DBG("UNKONW COMMAND!");
			CmdReplyTx("FAIL");
		}
		return;
	}
#endif

	if (checkcommand("shakehand"))
	{
		CmdReplyTx("OKAY");
		return;
	}
	// unsupported command
	{
		CmdReplyTx("FAILunsupported command");
	}
}

static void XEmacPs_TxReply(u16 op, const char *reply)
{
	XEmac_PktHdr_t *hdr;
	char *sdu;
	osalBlockGetApi((void**)&sdu, SDU_BLOCK, 0x600, 0, __func__,__LINE__);
#ifdef ENABLE_MESH_DATA_PROCESS_FULL_IP_BASED
    char *DstMac = sdu + sizeof(mesh_header_t);
#else
	char *DstMac = sdu + sizeof(app_data_header_t);
#endif
	char *SrcMac = DstMac + XEMACPS_MAC_ADDR_SIZE;
	char *pData = DstMac + XEMACPS_HDR_SIZE;

	memcpy(DstMac, DST_MAC_ADDR, XEMACPS_MAC_ADDR_SIZE);
	memcpy(SrcMac, MAC_ADDR, XEMACPS_MAC_ADDR_SIZE);
	SrcMac[XEMACPS_MAC_ADDR_SIZE] = 0xFF;
	SrcMac[XEMACPS_MAC_ADDR_SIZE + 1] = 0xFF;
	hdr = (XEmac_PktHdr_t *) pData;
	hdr->magic = XEMACPS_FSBL_MAGIC_CODE;
	hdr->type = XEMACPS_TYPE_CMD;
	hdr->op = op | RESPONSE_BIT;
	hdr->length = strlen(reply);
	memcpy(pData+sizeof(XEmac_PktHdr_t), reply, strlen(reply));

	hal_sendEthPacketToAp((u8 *)DstMac, XEMACPS_HDR_SIZE+sizeof(XEmac_PktHdr_t)+strlen(reply));
}

static void XEmacPs_TxAck(u16 ack, u32 seq, u8 more)
{
	XEmac_PktHdr_t *hdr;
	XEmac_Block_t *block;
	char *sdu;
	osalBlockGetApi((void**)&sdu, SDU_BLOCK, 0x600, 0, __func__,__LINE__);
#ifdef ENABLE_MESH_DATA_PROCESS_FULL_IP_BASED
    char *DstMac = sdu + sizeof(mesh_header_t);
#else
	char *DstMac = sdu + sizeof(app_data_header_t);
#endif
	char *SrcMac = DstMac + XEMACPS_MAC_ADDR_SIZE;
	char *pData = DstMac + XEMACPS_HDR_SIZE;

	memcpy(DstMac, DST_MAC_ADDR, XEMACPS_MAC_ADDR_SIZE);
	memcpy(SrcMac, MAC_ADDR, XEMACPS_MAC_ADDR_SIZE);
	SrcMac[XEMACPS_MAC_ADDR_SIZE] = 0xFF;
	SrcMac[XEMACPS_MAC_ADDR_SIZE + 1] = 0xFF;
	hdr = (XEmac_PktHdr_t *) pData;
	hdr->magic = XEMACPS_FSBL_MAGIC_CODE;
	hdr->type = XEMACPS_TYPE_DATA;
	hdr->op = ack | RESPONSE_BIT;
	hdr->length = sizeof(XEmac_Block_t);
	block = (XEmac_Block_t *) (hdr + 1);
	block->more = more;
	block->seq = seq;
	//xil_printf("TxAck %d\n", XEMACPS_HDR_SIZE+sizeof(XEmac_PktHdr_t) + sizeof(XEmac_Block_t));

	hal_sendEthPacketToAp((u8 *)DstMac, XEMACPS_HDR_SIZE+sizeof(XEmac_PktHdr_t) + sizeof(XEmac_Block_t));
}

static void XEmacPs_TxData(const u8 *data, u32 len, u32 seq, u8 more)
{
	XEmac_PktHdr_t *hdr;
	XEmac_Block_t *block;
	char *sdu;
	osalBlockGetApi((void**)&sdu, SDU_BLOCK, 0x600, 0, __func__,__LINE__);
#ifdef ENABLE_MESH_DATA_PROCESS_FULL_IP_BASED
        char *DstMac = sdu + sizeof(mesh_header_t);
#else
        char *DstMac = sdu + sizeof(app_data_header_t);
#endif

	char *SrcMac = DstMac + XEMACPS_MAC_ADDR_SIZE;
	char *pData = DstMac + XEMACPS_HDR_SIZE;

	memcpy(DstMac, DST_MAC_ADDR, XEMACPS_MAC_ADDR_SIZE);
	memcpy(SrcMac, MAC_ADDR, XEMACPS_MAC_ADDR_SIZE);
	SrcMac[XEMACPS_MAC_ADDR_SIZE] = 0xFF;
	SrcMac[XEMACPS_MAC_ADDR_SIZE + 1] = 0xFF;
	hdr = (XEmac_PktHdr_t *) pData;
	hdr->magic = XEMACPS_FSBL_MAGIC_CODE;
	hdr->type = XEMACPS_TYPE_DATA;
	hdr->op = 0;
	hdr->length = sizeof(XEmac_Block_t) + len;
	block = (XEmac_Block_t *) (hdr + 1);
	block->more = more;
	block->seq = seq;
	memcpy(pData+sizeof(XEmac_PktHdr_t)+sizeof(XEmac_Block_t), data, len);

	hal_sendEthPacketToAp((u8 *)DstMac, XEMACPS_HDR_SIZE+sizeof(XEmac_PktHdr_t)+sizeof(XEmac_Block_t)+len);
}

void CmdReplyTx(const char *reply)
{
	DBG("Reply %s\n", reply);
	XEmacPs_TxReply(0, reply);
}

int DataTx(u8 *BufferPtr, u32 BufferLen, u32 seq, u8 more)
{
	//DBG("DataTx %p\n", BufferPtr);
	XEmacPs_TxData(BufferPtr, BufferLen, seq, more);
	return 0;
}

void XEmacPs_HandleRecdCmdPacket(u8* Data, u32 Length)
{
	XEmac_PktHdr_t *hdr;
	u8 *ptr = Data;

	if (memcmp(DST_MAC_ADDR, ptr+XEMACPS_MAC_ADDR_SIZE, XEMACPS_MAC_ADDR_SIZE))
	{
		memcpy(DST_MAC_ADDR, ptr+XEMACPS_MAC_ADDR_SIZE, XEMACPS_MAC_ADDR_SIZE);
	}
	ptr += XEMACPS_HDR_SIZE;
	hdr = (XEmac_PktHdr_t *) ptr;
	ptr += sizeof(XEmac_PktHdr_t);
	//dump_data("RX", (char *)Data, Length, 16);
	if (hdr->type == XEMACPS_TYPE_CMD)
	{
		CmdRxComplete(ptr, hdr->length);
	}
	else if (hdr->type == XEMACPS_TYPE_DATA)
	{
		XEmac_Block_t* block = (XEmac_Block_t*) ptr;
		ptr += sizeof(XEmac_Block_t);
		//DBG("type data %d, op 0x%x\n", block->seq, hdr->op);
		// check crc
		if (hdr->op & RESPONSE_BIT)
		{
			u16 ack_value = (hdr->op & (~RESPONSE_BIT));
			if (ack_value == 0)
			{
				DataTxComplete(-1);
				//DBG("recv data ack\n");
			}
			else
			{
				DataTxComplete(0); // retransmit.
				//DBG("error ack\n");
			}
		}
		else
		{
			DataRxComplete(ptr, hdr->length - sizeof(XEmac_Block_t));
			XEmacPs_TxAck(0, block->seq, block->more);
		}
	}
	else
	{
		DBG("Unknown Type\n");
	}
}

