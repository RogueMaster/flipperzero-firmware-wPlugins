/**
 * @file hitag2_reader.h
 * @brief Powers a Paxton fob, asks it for everything it holds and listens, over and over.
 */
#pragma once

#include "hitag2_session.h"

typedef struct Hitag2Reader Hitag2Reader;

/** Takes about 47 KB. @return NULL when there is no room for it */
Hitag2Reader* hitag2_reader_alloc(void);

/** The reader must be stopped. */
void hitag2_reader_free(Hitag2Reader* reader);

/** Reads until hitag2_reader_stop(), also after the session has ended. */
void hitag2_reader_start(Hitag2Reader* reader);

void hitag2_reader_stop(Hitag2Reader* reader);

/** Copies the session as the last round left it. */
void hitag2_reader_get_session(Hitag2Reader* reader, Hitag2Session* session);
