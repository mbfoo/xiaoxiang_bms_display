#ifndef BMS_PROCESS_DATA_H_
#define BMS_PROCESS_DATA_H_

#include <Arduino.h>
#include "datatypes.h"

// External data structures
extern packBasicInfoStruct packBasicInfo;
extern packCellInfoStruct packCellInfo;
extern unsigned long bms_last_update_time;
extern bool bms_status;

// Function declarations
bool isPacketValid(byte *packet);
bool processBasicInfo(packBasicInfoStruct *output, byte *data, unsigned int dataLen);
bool processCellInfo(packCellInfoStruct *output, byte *data, unsigned int dataLen);
bool bmsProcessPacket(byte *packet);
int16_t two_ints_into16(int highbyte, int lowbyte);

#endif /* BMS_PROCESS_DATA_H_ */
