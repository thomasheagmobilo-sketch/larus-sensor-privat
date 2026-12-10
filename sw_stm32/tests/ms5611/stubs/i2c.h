#pragma once
#include <stdint.h>
typedef int I2C_StatusTypeDef;
enum { I2C_OK = 0, I2C_ERROR = 1 };
typedef int I2C_HandleTypeDef;
extern I2C_HandleTypeDef hi2c2;
I2C_StatusTypeDef I2C_Write (I2C_HandleTypeDef *, uint16_t, uint8_t *, uint16_t);
I2C_StatusTypeDef I2C_ReadRegister (I2C_HandleTypeDef *, uint16_t, uint16_t, uint16_t, uint8_t *, uint16_t);
