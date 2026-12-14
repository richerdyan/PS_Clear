#ifndef RF_DATA_CAPTURE_H
#define RF_DATA_CAPTURE_H

#include "data_type_def.h"

#ifdef __cplusplus
extern   "C" {
#endif

#ifdef ZYNQ7S
#ifdef ZYNQ7035
#define ADDR_DUMPDATA_START         (0xB500000) // dump address
#else
#define ADDR_DUMPDATA_START         (0x1B500000)
#endif

int CaptureRxDataOnce(u16 subf, u16 subfNum);
int PollCaptureRxDataStatus(void);

#endif // ZYNQ7S

#ifdef __cplusplus
}
#endif

#endif // RF_DATA_CAPTURE_H
