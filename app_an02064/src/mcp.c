// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.

#include <stdbool.h>
#include <string.h>
#include "core_json.h"
#include "gpio.h"
#include "mcp.h"
#include "text.h"

#define MCP_VERSION "2026-07-28"
#define MCP_SERVER_INFO "{\"name\":\"xmos-an02064\",\"version\":\"1.0.0\"}"
#define MCP_CACHE_HINTS ",\"ttlMs\":300000,\"cacheScope\":\"public\""

static const char discovery[] =
    "{\"resultType\":\"complete\",\"supportedVersions\":[\"" MCP_VERSION "\"],"
    "\"capabilities\":{\"tools\":{}},"
    "\"_meta\":{\"io.modelcontextprotocol/serverInfo\":" MCP_SERVER_INFO "},"
    "\"instructions\":\"Read the LEDs and buttons, or set one LED.\"" MCP_CACHE_HINTS "}";

static const char tools[] =
    "{\"resultType\":\"complete\",\"tools\":["
    "{\"name\":\"get_state\",\"description\":\"Read the LED and push-button bit masks.\","
    "\"inputSchema\":{\"type\":\"object\",\"additionalProperties\":false},"
    "\"annotations\":{\"readOnlyHint\":true}},"
    "{\"name\":\"set_led\",\"description\":\"Set one board LED on or off.\","
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{"
    "\"led\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":3},"
    "\"on\":{\"type\":\"boolean\"}},\"required\":[\"led\",\"on\"],\"additionalProperties\":false},"
    "\"annotations\":{\"destructiveHint\":false,\"idempotentHint\":true,\"openWorldHint\":false}}]"
    MCP_CACHE_HINTS "}";

static bool string_is(const JSONPair_t *value, const char expected[])
{
    return value->jsonType == JSONString && value->valueLength == strlen(expected) &&
           memcmp(value->value, expected, value->valueLength) == 0;
}

/* Look up a field in a validated object. A missing field is represented by
 * a zeroed pair; a repeated field is an error rather than an ambiguous value. */
static bool member(const char object[], size_t length, const char name[], JSONPair_t *value)
{
    const size_t name_length = strlen(name);
    size_t start = 0, next = 0;
    JSONPair_t pair;
    *value = (JSONPair_t){0};
    while (JSON_Iterate(object, length, &start, &next, &pair) == JSONSuccess) {
        if (pair.key && pair.keyLength == name_length && !memcmp(pair.key, name, name_length)) {
            if (value->value)
                return false;
            *value = pair;
        }
    }
    return true;
}

static bool header_matches(const mcp_header_value_t *header, const JSONPair_t *value)
{
    return header->data && value->jsonType == JSONString &&
           header->length == value->valueLength &&
           !memcmp(header->data, value->value, header->length);
}

static bool valid_id(const JSONPair_t *id)
{
    if (id->valueLength > 128)
        return false;
    if (id->jsonType == JSONString)
        return true;
    if (id->jsonType != JSONNumber)
        return false;
    for (size_t i = id->value[0] == '-'; i < id->valueLength; ++i) {
        if (id->value[i] < '0' || id->value[i] > '9')
            return false;
    }
    return true;
}

/* The JSON parser strips the surrounding quotes, but the response must
 * reproduce the ID as JSON, including any escapes in its string value. */
static unsigned append_value(char reply[], unsigned n, unsigned capacity, const JSONPair_t *value)
{
    const bool quoted = value->jsonType == JSONString;
    const size_t length = value->valueLength + 2 * quoted;
    if (n >= capacity || length >= capacity - n)
        return capacity;
    memcpy(reply + n, value->value - quoted, length);
    reply[n + length] = '\0';
    return n + length;
}

static unsigned begin_reply(char reply[], unsigned capacity, const JSONPair_t *id)
{
    unsigned n = textAppend(reply, 0, capacity, "{\"jsonrpc\":\"2.0\",\"id\":");
    return id ? append_value(reply, n, capacity, id) : textAppend(reply, n, capacity, "null");
}

/* error is a constant JSON object (and never request data). */
static unsigned error_reply(char reply[], unsigned capacity, unsigned *length, unsigned status,
                            const JSONPair_t *id, const char error[])
{
    unsigned n = begin_reply(reply, capacity, id);
    n = textAppend(reply, n, capacity, ",\"error\":");
    n = textAppend(reply, n, capacity, error);
    *length = textAppend(reply, n, capacity, "}");
    return status;
}

static bool update_led_mask(const JSONPair_t *arguments, unsigned *leds)
{
    if (arguments->jsonType != JSONObject)
        return false;

    JSONPair_t led, on;
    if (!member(arguments->value, arguments->valueLength, "led", &led) ||
        !member(arguments->value, arguments->valueLength, "on", &on) ||
        led.jsonType != JSONNumber || led.valueLength != 1 ||
        led.value[0] < '0' || led.value[0] >= '0' + NUM_LEDS ||
        (on.jsonType != JSONTrue && on.jsonType != JSONFalse))
        return false;

    size_t start = 0, next = 0;
    JSONPair_t pair;
    unsigned fields = 0;
    while (JSON_Iterate(arguments->value, arguments->valueLength, &start, &next, &pair) == JSONSuccess)
        ++fields;
    if (fields != 2)
        return false;

    const unsigned bit = 1u << (led.value[0] - '0');
    *leds = on.jsonType == JSONTrue ? *leds | bit : *leds & ~bit;
    return true;
}

static unsigned tool_result(char reply[], unsigned n, unsigned capacity, bool success, unsigned leds)
{
    if (!success)
        return textAppend(reply, n, capacity,
                          "{\"resultType\":\"complete\",\"isError\":true,\"content\":["
                          "{\"type\":\"text\",\"text\":\"Invalid tool arguments\"}]}");

    const unsigned buttons = buttonsGet();
    n = textAppend(reply, n, capacity,
                   "{\"resultType\":\"complete\",\"structuredContent\":{\"leds\":");
    n = textAppendUint(reply, n, capacity, leds);
    n = textAppend(reply, n, capacity, ",\"buttons\":");
    n = textAppendUint(reply, n, capacity, buttons);
    n = textAppend(reply, n, capacity, "},\"content\":[{\"type\":\"text\",\"text\":\"LED mask: ");
    n = textAppendUint(reply, n, capacity, leds);
    n = textAppend(reply, n, capacity, "; button mask: ");
    n = textAppendUint(reply, n, capacity, buttons);
    return textAppend(reply, n, capacity, "\"}]}");
}

unsigned mcpProcess(const char json[], size_t length, const mcp_headers_t *headers,
                    char reply[], unsigned capacity, unsigned *reply_length)
{
    *reply_length = 0;
    if (JSON_Validate(json, length) != JSONSuccess)
        return error_reply(reply, capacity, reply_length, 400, NULL,
                           "{\"code\":-32700,\"message\":\"Parse error\"}");

    JSONPair_t protocol, method, id, params;
    if (!member(json, length, "jsonrpc", &protocol) || !string_is(&protocol, "2.0") ||
        !member(json, length, "method", &method) || method.jsonType != JSONString ||
        !member(json, length, "id", &id) || (id.value && !valid_id(&id)) ||
        !member(json, length, "params", &params) || params.jsonType != JSONObject)
        return error_reply(reply, capacity, reply_length, 400, NULL,
                           "{\"code\":-32600,\"message\":\"Invalid Request\"}");

    const JSONPair_t *reply_id = id.value ? &id : NULL;
    const bool call = string_is(&method, "tools/call");
    JSONPair_t meta, version, name;
    if (!member(params.value, params.valueLength, "_meta", &meta) || meta.jsonType != JSONObject ||
        !member(meta.value, meta.valueLength, "io.modelcontextprotocol/protocolVersion", &version) ||
        !header_matches(&headers->version, &version) || !header_matches(&headers->method, &method) ||
        (call && (!member(params.value, params.valueLength, "name", &name) ||
                  !header_matches(&headers->name, &name))))
        return error_reply(reply, capacity, reply_length, 400, reply_id,
                           "{\"code\":-32020,\"message\":\"Missing or mismatched MCP headers\"}");

    if (!string_is(&version, MCP_VERSION)) {
        unsigned n = begin_reply(reply, capacity, reply_id);
        n = textAppend(reply, n, capacity, ",\"error\":{\"code\":-32022,"
                       "\"message\":\"Unsupported protocol version\","
                       "\"data\":{\"supported\":[\"" MCP_VERSION "\"],\"requested\":");
        n = append_value(reply, n, capacity, &version);
        *reply_length = textAppend(reply, n, capacity, "}}}");
        return 400;
    }

    /* Notifications have no reply and cannot change the LEDs. */
    if (!reply_id)
        return 202;

    unsigned n = begin_reply(reply, capacity, reply_id);
    n = textAppend(reply, n, capacity, ",\"result\":");
    bool set_led = false;
    unsigned leds = 0;
    if (string_is(&method, "server/discover")) {
        n = textAppend(reply, n, capacity, discovery);
    } else if (string_is(&method, "tools/list")) {
        n = textAppend(reply, n, capacity, tools);
    } else if (string_is(&method, "ping")) {
        n = textAppend(reply, n, capacity, "{}");
    } else if (call) {
        const bool read_state = string_is(&name, "get_state");
        if (!read_state && !string_is(&name, "set_led"))
            return error_reply(reply, capacity, reply_length, 400, reply_id,
                               "{\"code\":-32602,\"message\":\"Unknown tool\"}");

        JSONPair_t arguments;
        bool success = member(params.value, params.valueLength, "arguments", &arguments);
        leds = ledsGet();
        if (success && read_state && arguments.value) {
            size_t start = 0, next = 0;
            JSONPair_t pair;
            success = arguments.jsonType == JSONObject &&
                      JSON_Iterate(arguments.value, arguments.valueLength, &start, &next, &pair) == JSONNotFound;
        } else if (success && !read_state) {
            success = update_led_mask(&arguments, &leds);
            set_led = success;
        }
        n = tool_result(reply, n, capacity, success, leds);
    } else {
        return error_reply(reply, capacity, reply_length, 404, reply_id,
                           "{\"code\":-32601,\"message\":\"Method not found\"}");
    }

    *reply_length = textAppend(reply, n, capacity, "}");
    if (set_led && *reply_length < capacity)
        ledsSet(leds);
    return 200;
}
