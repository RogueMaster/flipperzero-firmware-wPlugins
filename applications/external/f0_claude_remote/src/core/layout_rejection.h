#pragma once

#include <stddef.h>

typedef enum {
    LayoutRejectionReasonNone,
    LayoutRejectionReasonSize,
    LayoutRejectionReasonType,
    LayoutRejectionReasonVersion,
    LayoutRejectionReasonName,
    LayoutRejectionReasonField,
    LayoutRejectionReasonRepeat,
    LayoutRejectionReasonButton,
    LayoutRejectionReasonGesture,
    LayoutRejectionReasonAction,
    LayoutRejectionReasonVoice,
    LayoutRejectionReasonKey,
    LayoutRejectionReasonMark,
    LayoutRejectionReasonText,
} LayoutRejectionReason;

/* A line of 0 tells of none. */
typedef struct {
    LayoutRejectionReason reason;
    size_t line;
} LayoutRejection;
