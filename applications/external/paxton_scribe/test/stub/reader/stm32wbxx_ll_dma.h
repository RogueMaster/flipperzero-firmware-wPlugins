#pragma once
#include <stdint.h>
typedef struct {
    uint32_t PeriphOrM2MSrcAddress, Direction, Mode, PeriphOrM2MSrcIncMode, MemoryOrM2MDstIncMode,
        PeriphOrM2MSrcDataSize, MemoryOrM2MDstDataSize, PeriphRequest, Priority;
} LL_DMA_InitTypeDef;
enum {
    LL_DMA_DIRECTION_MEMORY_TO_PERIPH,
    LL_DMA_MODE_NORMAL,
    LL_DMA_PERIPH_NOINCREMENT,
    LL_DMA_MEMORY_INCREMENT,
    LL_DMA_PDATAALIGN_WORD,
    LL_DMA_MDATAALIGN_BYTE,
    LL_DMAMUX_REQ_TIM1_UP,
    LL_DMA_PRIORITY_VERYHIGH,
    DMA1,
    LL_DMA_CHANNEL_1
};
#define LL_DMA_Init(p, d) dma_init(p, d)
static inline void dma_init(int d, int c, LL_DMA_InitTypeDef* i) {
    (void)d, (void)c, (void)i;
}
static inline void LL_DMA_DeInit(int d, int c) {
    (void)d, (void)c;
}
static inline void LL_DMA_DisableChannel(int d, int c) {
    (void)d, (void)c;
}
void LL_DMA_SetMemoryAddress(int d, int c, uint32_t address);
void LL_DMA_SetDataLength(int d, int c, uint32_t length);
uint32_t LL_DMA_GetDataLength(int d, int c);
void LL_DMA_EnableChannel(int d, int c);
