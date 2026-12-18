// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.

#include <stdbool.h>
#include <string.h>
#include "http.h"
#include "mcp.h"
#include "ncm_uip.h"
#include "text.h"

/* Reserve room for the longest status and headers in the buffered response. */
enum {
    HEADER_CAPACITY = 128,
    RESPONSE_CAPACITY = NCM_UIP_HTTP_LIMIT - HEADER_CAPACITY + 1
};

static bool header_is(const char name[], size_t length, const char expected[])
{
    if (length != strlen(expected))
        return false;
    for (size_t i = 0; i < length; ++i) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if (c != expected[i])
            return false;
    }
    return true;
}

static bool is_json(const char value[], size_t length)
{
    static const char type[] = "application/json";
    const size_t type_length = sizeof(type) - 1;
    if (length < type_length || !header_is(value, type_length, type))
        return false;
    return length == type_length || value[type_length] == ';';
}

static unsigned dispatch(const char request[], unsigned length, char response[],
                         unsigned *response_length)
{
    const char *end = request + length;
    const char *line = memchr(request, '\n', length);
    if (!line)
        return 400;
    const char *method_end = memchr(request, ' ', line - request);
    if (!method_end)
        return 400;
    const char *path = method_end + 1;
    const char *path_end = memchr(path, ' ', line - path);
    if (!path_end || path_end - path != 4 || memcmp(path, "/mcp", 4))
        return 404;
    const bool post = method_end - request == 4 && !memcmp(request, "POST", 4);

    mcp_headers_t headers = {{0}, {0}, {0}};
    bool json = false;
    bool content_type_seen = false;
    /* The NCM server has already assembled the complete request using
     * Content-Length. Walk just the header lines here. */
    for (++line; line < end;) {
        const char *next = memchr(line, '\n', end - line);
        if (!next || next == line || next[-1] != '\r')
            return 400;
        if (next - line == 1) {
            if (!post)
                return 405;
            if (!json)
                return 415;
            const char *body = next + 1;
            return mcpProcess(body, end - body, &headers, response,
                              RESPONSE_CAPACITY, response_length);
        }

        const char *colon = memchr(line, ':', next - line - 1);
        if (!colon)
            return 400;
        const size_t name_length = colon - line;
        /* This example has no browser clients or trusted browser origins. */
        if (header_is(line, name_length, "origin"))
            return 403;
        const char *value = colon + 1;
        const char *value_end = next - 1;
        while (value < value_end && (*value == ' ' || *value == '\t'))
            ++value;
        while (value_end > value && (value_end[-1] == ' ' || value_end[-1] == '\t'))
            --value_end;
        const size_t value_length = value_end - value;

        mcp_header_value_t *field = NULL;
        if (header_is(line, name_length, "content-type")) {
            if (content_type_seen)
                return 400;
            content_type_seen = true;
            json = is_json(value, value_length);
        } else if (header_is(line, name_length, "mcp-protocol-version")) {
            field = &headers.version;
        } else if (header_is(line, name_length, "mcp-method")) {
            field = &headers.method;
        } else if (header_is(line, name_length, "mcp-name")) {
            field = &headers.name;
        }
        if (field) {
            if (field->data)
                return 400;
            *field = (mcp_header_value_t){value, value_length};
        }
        line = next + 1;
    }
    return 400;
}

static const char *status_line(unsigned status)
{
    switch (status) {
        case 200: return "HTTP/1.0 200 OK\r\n";
        case 202: return "HTTP/1.0 202 Accepted\r\n";
        case 400: return "HTTP/1.0 400 Bad Request\r\n";
        case 403: return "HTTP/1.0 403 Forbidden\r\n";
        case 404: return "HTTP/1.0 404 Not Found\r\n";
        case 405: return "HTTP/1.0 405 Method Not Allowed\r\nAllow: POST\r\n";
        case 415: return "HTTP/1.0 415 Unsupported Media Type\r\n";
        default:  return "HTTP/1.0 500 Internal Server Error\r\n";
    }
}

void httpProcess(unsigned char request[], unsigned length)
{
    char header[HEADER_CAPACITY];
    char *body = ncm_uip_response_body();
    unsigned body_length = 0;
    unsigned status = dispatch((const char *)request, length, body, &body_length);
    if (body_length >= RESPONSE_CAPACITY) {
        status = 500;
        body_length = 0;
    }

    unsigned n = textAppend(header, 0, sizeof(header), status_line(status));
    if (body_length)
        n = textAppend(header, n, sizeof(header), "Content-Type: application/json\r\n");
    n = textAppend(header, n, sizeof(header), "Cache-Control: no-store\r\nContent-Length: ");
    n = textAppendUint(header, n, sizeof(header), body_length);
    n = textAppend(header, n, sizeof(header), "\r\n\r\n");
    ncm_uip_set_response(header, n, body, body_length);
}
