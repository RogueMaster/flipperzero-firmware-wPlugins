#pragma once
#include "furi.h"

typedef int FuriHalBus;
typedef void FuriHalSerialHandle;
typedef int FuriHalSerialRxEvent;
typedef void (*FuriHalSerialAsyncRxCallback)(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    void* ctx);
