#pragma once
#include "FreeRTOS_wrapper.h"
struct CANpacket { uint16_t id; uint16_t dlc; union { uint8_t data_b[8]; uint16_t data_h[4]; uint32_t data_w[2]; float data_f[2]; }; };
bool CAN_enqueue( const CANpacket & p, uint32_t wait);
#define SYSWIDECONFIG_ITEM_ID_MC 1
#define SYSWIDECONFIG_ITEM_ID_BALLAST_FRACTION 2
#define SYSWIDECONFIG_ITEM_ID_BUGS 3
#define SYSWIDECONFIG_ITEM_ID_QNH 4
#define SYSWIDECONFIG_ITEM_ID_VARIO_MODE 5
