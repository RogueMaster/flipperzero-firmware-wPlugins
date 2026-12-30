#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#define UNUSED(x) (void)(x)
typedef struct {
    int unused;
} FuriMutex;
typedef struct {
    int unused;
} FuriMessageQueue;
#define FuriWaitForever               0
#define FuriStatusOk                  0
#define FuriMutexTypeNormal           0
#define furi_mutex_acquire(...)       ((void)0)
#define furi_mutex_release(...)       ((void)0)
#define furi_mutex_alloc(...)         ((FuriMutex*)0)
#define furi_mutex_free(...)          ((void)0)
#define furi_message_queue_alloc(...) ((FuriMessageQueue*)0)
#define furi_message_queue_get(...)   (1)
#define furi_message_queue_put(...)   ((void)0)
#define furi_message_queue_free(...)  ((void)0)
#define furi_record_open(...)         ((void*)0)
#define furi_record_close(...)        ((void)0)
