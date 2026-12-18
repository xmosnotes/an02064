# Copyright 2026 XMOS LIMITED.
# This Software is subject to the terms of the XMOS Public Licence: Version 1.

"""Run the firmware HTTP handler with simulated GPIO, including an MCP SDK client."""

import asyncio
import ctypes
import http.client
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import subprocess
import threading

from mcp import Client
import pytest


ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "app_an02064/src"
TRANSPORT = APP / "transport"
CORE_JSON = ROOT / "third_party/coreJSON/source"
VERSION = "2026-07-28"
HTTP_LIMIT = 1460


@pytest.fixture(scope="module")
def firmware(tmp_path_factory):
    library = tmp_path_factory.mktemp("mcp_firmware") / "mcp.so"
    includes = [APP, TRANSPORT, TRANSPORT / "eth_tcp", CORE_JSON / "include", ROOT / "tests/include"]
    sources = [
        APP / "http.c", APP / "mcp.c", TRANSPORT / "eth_tcp/text.xc",
        CORE_JSON / "core_json.c", ROOT / "tests/host_io.c",
    ]
    subprocess.run(
        ["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
         *[f"-I{path}" for path in includes], "-x", "c", *map(str, sources), "-o", str(library)],
        check=True,
        timeout=30,
    )
    firmware = ctypes.CDLL(str(library))
    firmware.host_request.argtypes = [ctypes.c_char_p, ctypes.c_uint, ctypes.c_void_p, ctypes.c_uint]
    firmware.host_request.restype = ctypes.c_uint
    firmware.ledsSet.argtypes = [ctypes.c_uint]
    firmware.ledsSet.restype = None
    return firmware


@pytest.fixture
def endpoint(firmware):
    firmware.ledsSet(0)

    class Handler(BaseHTTPRequestHandler):
        def dispatch(self):
            headers = "".join(f"{name}: {value}\r\n" for name, value in self.headers.raw_items())
            body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
            request = f"{self.requestline}\r\n{headers}\r\n".encode("latin-1") + body
            assert len(request) <= HTTP_LIMIT
            response = ctypes.create_string_buffer(HTTP_LIMIT)
            length = firmware.host_request(request, len(request), response, len(response))
            self.wfile.write(response.raw[:length])
            self.close_connection = True

        do_POST = dispatch
        do_GET = dispatch
        do_DELETE = dispatch

        def log_message(self, *args):
            pass

    with HTTPServer(("127.0.0.1", 0), Handler) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            yield server.server_port
        finally:
            server.shutdown()
            worker.join(timeout=5)


def request(port, http_method="POST", rpc_method="tools/call", params=None,
            headers=None, request_id=1, path="/mcp", version=VERSION):
    params = {} if params is None else params.copy()
    params["_meta"] = {
        "io.modelcontextprotocol/protocolVersion": version,
        "io.modelcontextprotocol/clientInfo": {"name": "AN02064 tests", "version": "1"},
        "io.modelcontextprotocol/clientCapabilities": {},
    }
    message = {"jsonrpc": "2.0", "method": rpc_method, "params": params}
    if request_id is not None:
        message["id"] = request_id
    request_headers = {
        "Content-Type": "application/json; charset=utf-8",
        "Accept": "application/json, text/event-stream",
        "MCP-Protocol-Version": version,
        "Mcp-Method": rpc_method,
    }
    if "name" in params:
        request_headers["Mcp-Name"] = params["name"]
    request_headers.update(headers or {})

    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    try:
        body = json.dumps(message) if http_method == "POST" else None
        connection.request(http_method, path, body, request_headers)
        response = connection.getresponse()
        data = response.read()
        return response.status, json.loads(data) if data else None
    finally:
        connection.close()


def tool(port, name, arguments=None, **options):
    return request(port, params={"name": name, "arguments": arguments or {}}, **options)


def test_sdk_discovers_reads_and_sets_one_led(endpoint):
    async def exercise():
        async with Client(f"http://127.0.0.1:{endpoint}/mcp", read_timeout_seconds=3) as client:
            assert client.protocol_version == VERSION
            assert client.server_info.name == "xmos-an02064"
            assert {tool.name for tool in (await client.list_tools()).tools} == {"get_state", "set_led"}
            before = await client.call_tool("get_state")
            assert before.structured_content == {"leds": 0, "buttons": 2}
            for led in (0, 2):
                result = await client.call_tool("set_led", {"led": led, "on": True})
                assert not result.is_error
            assert result.structured_content == {"leds": 5, "buttons": 2}
            await client.call_tool("set_led", {"led": 0, "on": False})
            after = await client.call_tool("get_state")
            assert after.structured_content == {"leds": 4, "buttons": 2}
    asyncio.run(exercise())


@pytest.mark.parametrize("arguments", [
    {"led": 4, "on": True}, {"led": -1, "on": True}, {"led": 0, "on": 1},
    {"led": 0}, {"led": 0, "on": True, "extra": 1},
])
def test_invalid_tool_arguments_leave_leds_unchanged(endpoint, arguments):
    status, message = tool(endpoint, "set_led", arguments)
    assert status == 200 and message["result"]["isError"]
    assert tool(endpoint, "get_state")[1]["result"]["structuredContent"]["leds"] == 0


def test_rejects_browser_origins_and_mismatched_headers(endpoint):
    change = {"led": 0, "on": True}
    assert tool(endpoint, "set_led", change, headers={"Origin": "http://example.net"}) == (403, None)
    status, message = tool(endpoint, "set_led", change, headers={"Mcp-Name": "get_state"})
    assert status == 400 and message["error"]["code"] == -32020
    assert tool(endpoint, "get_state")[1]["result"]["structuredContent"]["leds"] == 0


def test_version_mismatch_and_unsupported_version(endpoint):
    status, message = tool(endpoint, "get_state", headers={"MCP-Protocol-Version": "2025-11-25"})
    assert status == 400 and message["error"]["code"] == -32020
    status, message = tool(endpoint, "get_state", version="2025-11-25")
    assert status == 400 and message["error"]["code"] == -32022
    assert message["error"]["data"] == {"supported": [VERSION], "requested": "2025-11-25"}


def test_notification_does_not_write_and_string_ids_round_trip(endpoint):
    assert tool(endpoint, "set_led", {"led": 0, "on": True}, request_id=None) == (202, None)
    status, message = tool(endpoint, "get_state", request_id='read "state"')
    assert status == 200 and message["id"] == 'read "state"'
    assert message["result"]["structuredContent"]["leds"] == 0


@pytest.mark.parametrize("http_method", ["GET", "DELETE"])
def test_endpoint_is_post_only(endpoint, http_method):
    assert request(endpoint, http_method=http_method) == (405, None)
    assert request(endpoint, path="/other") == (404, None)
