# Source and license notices

SPS Controls 1.0.0 is a local SKSE companion for DevBench. The project license is [GPL-3.0](LICENSE).

- The interface in `src/DevBenchAPI.h` and `src/DevBenchAPI.cpp` comes from [DevBench 1.40.0](https://github.com/alandtse/devbench/tree/7c94d20428257762c1fa40146456fdb397491eb4/include). See the MIT notice in `src/DevBenchAPI.LICENSE.txt` (packaged as `DevBenchAPI.LICENSE.txt`).
- `src/KeyboardInputState.*` and `src/pch.h` come from [DevBench's GPL-3.0 source](https://github.com/alandtse/devbench/tree/7c94d20428257762c1fa40146456fdb397491eb4/src). The historical source diff in `legacy/` targets that same revision.
- [CommonLibVR](https://github.com/alandtse/CommonLibVR/tree/abe9ca7b7318dbc04bccfcd59fc3fb670244c2d7) provides CommonLibSSE-NG headers and the library. Its checkout contains `COPYING.txt`, `EXCEPTIONS.md` and `licenses/`. The package includes the exception and third-party notices. [OpenVR](https://github.com/ValveSoftware/openvr/tree/60eb187801956ad277f1cae6680e3a410ee0873b) is its pinned submodule.
- xmake dependencies are recorded in `xmake-requires.lock`. The game, SKSE distribution, DevBench host, and MCP bridge are installed separately.
