# Copyright 2026 XMOS LIMITED.
# This Software is subject to the terms of the XMOS Public Licence: Version 1.

"""Discover the MCP tools, read board state, and optionally set one LED."""

import argparse
import asyncio

from mcp import Client


async def run(url: str, led: int | None, on: bool) -> None:
    async with Client(url, read_timeout_seconds=5) as client:
        tools = await client.list_tools()
        print("Tools:", ", ".join(tool.name for tool in tools.tools))

        before = await client.call_tool("get_state")
        if before.is_error:
            raise RuntimeError(f"get_state failed: {before.content}")
        print("Board state:", before.structured_content)
        if led is not None:
            result = await client.call_tool("set_led", {"led": led, "on": on})
            if result.is_error:
                raise RuntimeError(f"set_led failed: {result.content}")
            after = await client.call_tool("get_state")
            if after.is_error:
                raise RuntimeError(f"get_state failed: {after.content}")
            print("Board state after set_led:", after.structured_content)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default="http://169.254.85.85/mcp")
    parser.add_argument("--led", type=int, choices=range(4), help="Set this LED. Omit for a read-only run.")
    parser.add_argument("--off", action="store_true", help="Turn the selected LED off instead of on.")
    args = parser.parse_args()
    if args.off and args.led is None:
        parser.error("--off requires --led")
    asyncio.run(run(args.url, args.led, not args.off))
