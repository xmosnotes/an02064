:orphan:

########################################
AN02064: MCP board control over USB
########################################

:vendor: XMOS
:version: 1.0.0
:scope: Example
:description: Board control using the Model Context Protocol over USB CDC-NCM
:category: General purpose
:keywords: USB, Ethernet
:hardware: XK-EVK-XU316

*******
Summary
*******

The Model Context Protocol (MCP) gives applications, including AI assistants,
a standard way to discover and call tools. This application note shows how
the XK-EVK-XU316 can offer tools directly over USB, so a compatible host
client can read board state and switch an LED without implementing a
board-specific protocol.

The USB transport and board I/O are included in ``app_an02064/src/transport`` as
an unmodified source snapshot from AN02062 commit
``d5a355e5d2149d5542fa65851d2edf0ba10b26e0``.

********
Features
********

* A Streamable HTTP MCP endpoint at ``http://169.254.85.85/mcp`` over the
  CDC-NCM link, using protocol revision ``2026-07-28``.
* ``get_state`` to read the LEDs and push buttons.
* ``set_led`` to set one LED without changing the others.
* A Python client walkthrough for discovery, reading state, and switching an LED.

************
Known issues
************

* Discovery and LED control over USB were verified on macOS with the official
  Python MCP SDK. This example has not been verified on Windows or Linux.
* The example uses a development USB PID and fixed network addresses.
  Connect only one board running this example at a time.
* The endpoint is intended for a directly attached USB demo. It has no TLS,
  authentication, browser clients, or SSE streams.
* The draft pins ``lib_uip`` at commit ``cf7a315``. Update to the release
  tag and confirm the USB PID before publishing.

****************
Development repo
****************

* `AN02064 <https://github.com/xmosnotes/an02064>`_.

************************
Host system requirements
************************

* Python 3.10 or later for the host client and tests.

**************
Required tools
**************

* XMOS XTC Tools: 15.3.1

*********************************
Required libraries (dependencies)
*********************************

* `lib_xud <https://www.xmos.com/libraries/lib_xud>`_.
* `lib_logging <https://www.xmos.com/libraries/lib_logging>`_.
* `lib_xassert <https://www.xmos.com/libraries/lib_xassert>`_.
* `lib_uip <https://github.com/xmos/lib_uip>`_.

Third-party code
----------------

* Upstream project: `FreeRTOS coreJSON <https://github.com/FreeRTOS/coreJSON>`_.
* Upstream version: ``v3.3.1``.
* Location: ``third_party/coreJSON`` (pinned Git submodule, unmodified).
* Licence: ``third_party/coreJSON/LICENSE`` (MIT).

*************************
Related application notes
*************************

* None

*******
Support
*******

See the `XMOS support website <https://www.xmos.com/support>`_.
