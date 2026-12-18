// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.

#include <assert.h>
#include <string.h>
#include "gpio.h"
#include "http.h"
#include "ncm_uip.h"

static unsigned led_state;
static char body[NCM_UIP_BODY_SIZE];
static char response[NCM_UIP_HTTP_LIMIT];
static unsigned response_length;

unsigned ledsGet(void)
{
    return led_state;
}

void ledsSet(unsigned leds)
{
    led_state = leds;
}

unsigned buttonsGet(void)
{
    return 2;
}

char *ncm_uip_response_body(void)
{
    return body;
}

void ncm_uip_set_response(const char header[], unsigned header_length,
                          const char content[], unsigned content_length)
{
    assert(header_length + content_length <= sizeof(response));
    memcpy(response, header, header_length);
    memcpy(response + header_length, content, content_length);
    response_length = header_length + content_length;
}

unsigned host_request(unsigned char request[], unsigned length, char output[], unsigned capacity)
{
    assert(length <= NCM_UIP_HTTP_LIMIT);
    response_length = 0;
    httpProcess(request, length);
    assert(response_length > 0 && response_length <= capacity);
    memcpy(output, response, response_length);
    return response_length;
}
