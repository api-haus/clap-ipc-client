# clap-ipc-client

Client library and stable C ABI (`clap_ipc_client.h`) for the CLAP-router IPC
seam. Speaks the [music-router](https://github.com/api-haus/music-router) wire
protocol to a host process across an arm's-length boundary: shared-memory ring
for realtime events, a control channel for graph edits. **Links zero CLAP/GPL
code** — the entire value proposition is that an MIT/proprietary client can drive
a GPL plugin host without inheriting its license.

**License:** MIT. `music-router` is vendored as a submodule so this builds
standalone.

| repo | license | role |
|---|---|---|
| [music-router](https://github.com/api-haus/music-router) | MIT | wire codec (submodule of this repo) |
| [clap-ipc-client](https://github.com/api-haus/clap-ipc-client) | MIT | this — client library + C ABI |
| [clap-ipc](https://github.com/api-haus/clap-ipc) | GPL-3.0 | the host it talks to |
| [is.zori.unity-clap-router](https://github.com/api-haus/is.zori.unity-clap-router) | MIT | Unity/C# bindings over this ABI |

## Build

```bash
git clone --recursive https://github.com/api-haus/clap-ipc-client
cmake -S clap-ipc-client -B build && cmake --build build   # -> libclap_ipc_client.so
```
