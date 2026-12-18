// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.

#ifndef MCP_H_
#define MCP_H_

#include <stddef.h>

/* A slice of the request, not necessarily NUL terminated. */
typedef struct {
    const char *data;
    size_t length;
} mcp_header_value_t;

typedef struct {
    mcp_header_value_t version;
    mcp_header_value_t method;
    mcp_header_value_t name;
} mcp_headers_t;

/* Handle one JSON-RPC message and return the HTTP status and reply length.
 * An accepted notification has no reply body. */
unsigned mcpProcess(const char json[], size_t length, const mcp_headers_t *headers,
                    char reply[], unsigned capacity, unsigned *reply_length);

#endif
