#pragma once
#include <stdint.h>
static struct {
    uint32_t ARR;
} stub_tim1;
#define TIM1 (&stub_tim1)
static const uint32_t SystemCoreClock = 64000000;
#define LL_TIM_SetPrescaler(t, p)      ((void)(t), (void)(p))
#define LL_TIM_GenerateEvent_UPDATE(t) ((void)(t))
#define LL_TIM_EnableDMAReq_UPDATE(t)  ((void)(t))
#define LL_TIM_DisableDMAReq_UPDATE(t) ((void)(t))
