// Host stub: the parts of the HAL which the cut SD transfer functions and the
// two driver files use. Card, SDIO commands and DMA are in the test.
#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define __IO volatile
#define __weak __attribute__ ((weak))
#define __ALIGN_BEGIN
#define __ALIGN_END __attribute__ ((aligned (4)))
#define BLOCKSIZE 512U
#define RESET 0

typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;

typedef enum { HAL_DMA_STATE_RESET, HAL_DMA_STATE_READY, HAL_DMA_STATE_BUSY,
  HAL_DMA_STATE_TIMEOUT, HAL_DMA_STATE_ERROR, HAL_DMA_STATE_ABORT } HAL_DMA_StateTypeDef;
#define HAL_DMA_ERROR_TE 0x01U
#define HAL_DMA_ERROR_FE 0x02U

typedef struct DMA_HandleTypeDef
{
  HAL_DMA_StateTypeDef State;
  uint32_t ErrorCode;
  void *Parent;
  void (*XferCpltCallback) (struct DMA_HandleTypeDef *);
  void (*XferErrorCallback) (struct DMA_HandleTypeDef *);
  void (*XferAbortCallback) (struct DMA_HandleTypeDef *);
} DMA_HandleTypeDef;

HAL_StatusTypeDef HAL_DMA_Start_IT (DMA_HandleTypeDef *, uint32_t, uint32_t, uint32_t);
HAL_StatusTypeDef HAL_DMA_Abort (DMA_HandleTypeDef *);
HAL_StatusTypeDef HAL_DMA_Abort_IT (DMA_HandleTypeDef *);
uint32_t HAL_DMA_GetError (DMA_HandleTypeDef *);

typedef struct { uint32_t STA, MASK, DCTRL, FIFO; } SDIO_TypeDef;

#define SDIO_FLAG_DCRCFAIL (1U << 1)
#define SDIO_FLAG_DTIMEOUT (1U << 3)
#define SDIO_FLAG_TXUNDERR (1U << 4)
#define SDIO_FLAG_RXOVERR (1U << 5)
#define SDIO_FLAG_DATAEND (1U << 8)
#define SDIO_FLAG_STBITERR (1U << 9)
#define SDIO_FLAG_DBCKEND (1U << 10)
#define SDIO_FLAG_TXFIFOHE (1U << 14)
#define SDIO_FLAG_RXFIFOHF (1U << 15)
#define SDIO_STA_STBITERR SDIO_FLAG_STBITERR
#define SDIO_STATIC_DATA_FLAGS (SDIO_FLAG_DCRCFAIL | SDIO_FLAG_DTIMEOUT | SDIO_FLAG_TXUNDERR \
  | SDIO_FLAG_RXOVERR | SDIO_FLAG_DATAEND | SDIO_FLAG_DBCKEND)
#define SDIO_STATIC_FLAGS (SDIO_STATIC_DATA_FLAGS | 0xC5U)
#define SDIO_IT_DCRCFAIL SDIO_FLAG_DCRCFAIL
#define SDIO_IT_DTIMEOUT SDIO_FLAG_DTIMEOUT
#define SDIO_IT_TXUNDERR SDIO_FLAG_TXUNDERR
#define SDIO_IT_RXOVERR SDIO_FLAG_RXOVERR
#define SDIO_IT_DATAEND SDIO_FLAG_DATAEND
#define SDIO_IT_STBITERR SDIO_FLAG_STBITERR
#define SDIO_IT_TXFIFOHE SDIO_FLAG_TXFIFOHE
#define SDIO_IT_RXFIFOHF SDIO_FLAG_RXFIFOHF
#define SDIO_DCTRL_DTEN (1U << 0)
#define SDIO_DCTRL_DMAEN (1U << 3)

typedef enum { HAL_SD_STATE_RESET = 0, HAL_SD_STATE_READY = 1, HAL_SD_STATE_BUSY = 3 } HAL_SD_StateTypeDef;
typedef uint32_t HAL_SD_CardStateTypeDef;
#define HAL_SD_CARD_TRANSFER 4U
#define HAL_SD_CARD_SENDING 5U
#define HAL_SD_CARD_RECEIVING 6U
#define HAL_SD_CARD_PROGRAMMING 7U

#define HAL_SD_ERROR_NONE 0U
#define HAL_SD_ERROR_CMD_CRC_FAIL 0x01U
#define HAL_SD_ERROR_DATA_CRC_FAIL 0x02U
#define HAL_SD_ERROR_CMD_RSP_TIMEOUT 0x04U
#define HAL_SD_ERROR_DATA_TIMEOUT 0x08U
#define HAL_SD_ERROR_TX_UNDERRUN 0x10U
#define HAL_SD_ERROR_RX_OVERRUN 0x20U
#define HAL_SD_ERROR_ILLEGAL_CMD 0x2000U
#define HAL_SD_ERROR_PARAM 0x08000000U
#define HAL_SD_ERROR_ADDR_OUT_OF_RANGE 0x02000000U
#define HAL_SD_ERROR_DMA 0x40000000U

#define SD_CONTEXT_NONE 0x00U
#define SD_CONTEXT_READ_SINGLE_BLOCK 0x01U
#define SD_CONTEXT_READ_MULTIPLE_BLOCK 0x02U
#define SD_CONTEXT_WRITE_SINGLE_BLOCK 0x10U
#define SD_CONTEXT_WRITE_MULTIPLE_BLOCK 0x20U
#define SD_CONTEXT_IT 0x08U
#define SD_CONTEXT_DMA 0x80U

#define CARD_SDHC_SDXC 1U
typedef struct { uint32_t CardType, RelCardAdd, LogBlockNbr, LogBlockSize; } HAL_SD_CardInfoTypeDef;

typedef struct
{
  SDIO_TypeDef *Instance;
  uint32_t Context;
  __IO HAL_SD_StateTypeDef State;
  __IO uint32_t ErrorCode;
  DMA_HandleTypeDef *hdmarx, *hdmatx;
  HAL_SD_CardInfoTypeDef SdCard;
} SD_HandleTypeDef;

#define __HAL_SD_ENABLE_IT(h, i) ((h)->Instance->MASK |= (i))
#define __HAL_SD_DISABLE_IT(h, i) ((h)->Instance->MASK &= ~(i))
#define __HAL_SD_GET_FLAG(h, f) ((h)->Instance->STA & (f))
#define __HAL_SD_CLEAR_FLAG(h, f) ((h)->Instance->STA &= ~(f))
#define __HAL_SD_DMA_ENABLE(h) ((h)->Instance->DCTRL |= SDIO_DCTRL_DMAEN)
#define CLEAR_BIT(r, b) ((r) &= ~(b))

typedef struct { uint32_t DataTimeOut, DataLength, DataBlockSize, TransferDir, TransferMode, DPSM; } SDIO_DataInitTypeDef;
#define SDMMC_DATATIMEOUT 0xFFFFFFFFU
#define SDIO_DATABLOCK_SIZE_512B 0
#define SDIO_TRANSFER_DIR_TO_SDIO 1
#define SDIO_TRANSFER_DIR_TO_CARD 0
#define SDIO_TRANSFER_MODE_BLOCK 0
#define SDIO_DPSM_ENABLE 1
#define SDIO_RESP1 0
#define SDIO_BUS_WIDE_4B 0

HAL_StatusTypeDef SDIO_ConfigData (SDIO_TypeDef *, SDIO_DataInitTypeDef *);
uint32_t SDIO_GetResponse (SDIO_TypeDef *, uint32_t);
uint32_t SDMMC_CmdBlockLength (SDIO_TypeDef *, uint32_t);
uint32_t SDMMC_CmdReadSingleBlock (SDIO_TypeDef *, uint32_t);
uint32_t SDMMC_CmdReadMultiBlock (SDIO_TypeDef *, uint32_t);
uint32_t SDMMC_CmdWriteSingleBlock (SDIO_TypeDef *, uint32_t);
uint32_t SDMMC_CmdWriteMultiBlock (SDIO_TypeDef *, uint32_t);
uint32_t SDMMC_CmdStopTransfer (SDIO_TypeDef *);
uint32_t SDMMC_CmdSendStatus (SDIO_TypeDef *, uint32_t);

HAL_StatusTypeDef HAL_SD_ReadBlocks_DMA (SD_HandleTypeDef *, uint8_t *, uint32_t, uint32_t);
HAL_StatusTypeDef HAL_SD_WriteBlocks_DMA (SD_HandleTypeDef *, uint8_t *, uint32_t, uint32_t);
HAL_StatusTypeDef HAL_SD_Abort (SD_HandleTypeDef *);
HAL_SD_CardStateTypeDef HAL_SD_GetCardState (SD_HandleTypeDef *);
void HAL_SD_IRQHandler (SD_HandleTypeDef *);
void HAL_SD_TxCpltCallback (SD_HandleTypeDef *);
void HAL_SD_RxCpltCallback (SD_HandleTypeDef *);
void HAL_SD_ErrorCallback (SD_HandleTypeDef *);
void HAL_SD_AbortCallback (SD_HandleTypeDef *);

/* not reached: interrupt mode */
static inline void SD_Read_IT (SD_HandleTypeDef *h) {}
static inline void SD_Write_IT (SD_HandleTypeDef *h) {}

/* used by bsp_driver_sd.c, not by the test */
HAL_StatusTypeDef HAL_SD_Init (SD_HandleTypeDef *);
HAL_StatusTypeDef HAL_SD_ConfigWideBusOperation (SD_HandleTypeDef *, uint32_t);
HAL_StatusTypeDef HAL_SD_ReadBlocks (SD_HandleTypeDef *, uint8_t *, uint32_t, uint32_t, uint32_t);
HAL_StatusTypeDef HAL_SD_WriteBlocks (SD_HandleTypeDef *, uint8_t *, uint32_t, uint32_t, uint32_t);
HAL_StatusTypeDef HAL_SD_Erase (SD_HandleTypeDef *, uint32_t, uint32_t);
HAL_StatusTypeDef HAL_SD_GetCardInfo (SD_HandleTypeDef *, HAL_SD_CardInfoTypeDef *);

#ifdef __cplusplus
}
#endif
