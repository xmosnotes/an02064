cmake_minimum_required(VERSION 3.21)
include($ENV{XMOS_CMAKE_PATH}/xcommon.cmake)
project(app_an02064)

set(TRANSPORT_SRC src/transport)
set(CORE_JSON_SRC ../third_party/coreJSON/source)
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${CORE_JSON_SRC}/core_json.c")
    message(FATAL_ERROR "coreJSON is missing. From the repository root, run git submodule update --init third_party/coreJSON.")
endif()

set(APP_HW_TARGET XK-EVK-XU316)
set(APP_INCLUDES src "${TRANSPORT_SRC}" "${TRANSPORT_SRC}/eth_tcp" "${CORE_JSON_SRC}/include")
set(APP_COMPILER_FLAGS
    -O3 -g -report -DUSE_XSCOPE=1 -fxscope -DNCM_UIP_BUFFERS=2
    -DNCM_PRODUCT_ID=0x0152
)

# Build the bundled transport and board I/O with the MCP HTTP handler.
set(APP_XC_SRCS
    "${TRANSPORT_SRC}/main.xc"
    "${TRANSPORT_SRC}/ncm_control.xc"
    "${TRANSPORT_SRC}/xud_ncm.xc"
    "${TRANSPORT_SRC}/ethernet.xc"
    "${TRANSPORT_SRC}/gpio.xc"
    "${TRANSPORT_SRC}/eth_tcp/text.xc"
)
set(APP_C_SRCS
    "${TRANSPORT_SRC}/ncm_ntb.c"
    "${TRANSPORT_SRC}/arp.c"
    "${TRANSPORT_SRC}/eth_tcp/ncm_uip.c"
    "${TRANSPORT_SRC}/eth_tcp/dhcp.c"
    "${TRANSPORT_SRC}/eth_tcp/mdns.c"
    "${CORE_JSON_SRC}/core_json.c"
    src/http.c
    src/mcp.c
)

# Pin the 0.1.0 release candidate until the lib_uip release tag is published.
set(APP_DEPENDENT_MODULES
    "lib_xud(4.0.1)"
    "lib_logging(3.5.0)"
    "lib_xassert(5.1.0)"
    "lib_uip(cf7a315826d14e0b6f3596f01b698df853a97cb3)"
)
set(XMOS_SANDBOX_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)

XMOS_REGISTER_APP()
