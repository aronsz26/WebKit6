# tests

`python3 tests/run.py` builds and runs the tests listed in `build.toml` on the mac: the portable parts in `core/*.c` with address and undefined behavior sanitizers, and the python tests that need nothing from WebKit. `python3 tests/run.py NAME ..` runs single ones. `auth_crypto` needs openssl headers, `wasm` needs node, `proxy` needs libcurl.

The files `tests/test_core_*.py` and `tests/test_webcore_*.py` need `websix-render`, the page runner that the build of the engine makes for this computer (`scripts/build_webcore_host.sh`).
