# Root ChatServer verification

On this configured Windows host, run:

```powershell
powershell -ExecutionPolicy Bypass -File D:/workSpace/project/tests/chatserver_runtime/verify.ps1
```

The script rebuilds both root solutions as Debug/x64 into separate verification folders, including the normal post-build config/connector-DLL copy, runs the actual queue methods and config-output regression, builds a real gRPC client against the existing proto, and runs both service executables with isolated Redis state.

`smoke.py` starts a private authenticated Redis on a free loopback port with persistence disabled, then stages both services under the verification directory. It preserves their real source config files, substitutes private ports/names/Redis, and does not request real users or issue SQL against application tables. It sends framed `MSG_CHAT_LOGIN=1005` requests and checks response `1006` with missing-user error `1011` and wrong-token error `1010`. The RPC probe invokes `NotifyChatFileMsg` for a synthetic offline user and checks the returned message ID. That checks a real offline-notification handler, not file transfer.

The helper sends Ctrl+C to each hidden service console and waits at most 20 seconds for exit 0. Cleanup terminates only processes started by the helper and removes its staged configs; it does not stop existing Redis/MySQL or change real online counts. Build output configs use the project's ordinary post-build behavior and may contain local credentials; keep verification folders private and do not upload them.

Prerequisites are the project's existing MSVC v143/SDK/Boost/gRPC/Connector libraries, Python 3, CMake, and the existing Redis executable. Local installation paths follow the existing build configuration. `verify.ps1` accepts `-VerificationRoot` and `-Python`. Runtime helper accepts `--redis` for an alternate native Windows Redis executable.

Current raw logs are under `%TEMP%/tianchat-unify-20261203/`. A safe summary lives at `docs/chatserver-unification-2026-12-03/runtime-results.json`. This verifies Debug/x64 builds, startup, error-path chat login, offline RPC response and clean shutdown. It does not validate successful account login, the Qt client, MySQL business queries, same/cross-node message delivery, resources, performance, Release or Win32.
