/* inflate.h - small raw-deflate (RFC 1951) decoder with streamed output. */
#ifndef BRIDGE_INFLATE_H
#define BRIDGE_INFLATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define INFLATE_WINDOW 32768u
#define INFLATE_CHUNK  2048u   /* output is delivered in blocks of this size */

typedef void (*inflate_sink_t)(const uint8_t *data, size_t len);

/* Returns true if the stream was complete and valid.  Not reentrant. */
bool inflate_raw(const uint8_t *in, size_t len, inflate_sink_t sink);

#endif
