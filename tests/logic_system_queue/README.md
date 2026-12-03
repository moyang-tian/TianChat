# LogicSystem queue regression

This test compiles the actual destructor, `PostMsgToQue`, and `DealMsg` method bodies from the root ChatServer and ChatServer2 source files. It supplies test-only message/session carriers and controlled business callbacks, with Logger macros disabled. It does not construct the full service, register real handlers, connect to MySQL/Redis, or run network traffic.

The production behavior checked is:

1. A producer can finish enqueuing a second message while the first business callback remains blocked on a separate release future. Holding the queue mutex during callback execution makes this fail. A one-second wait bounds the progress check; thread starvation can still cause failure on an extremely overloaded machine.
2. With stop already requested before the worker starts, accepted valid messages drain in FIFO order and an unknown message ID does not prevent subsequent dispatch.
3. An empty worker stops and joins; CTest provides a process timeout for hangs.

The first test always releases its callback gate and joins the producer before reporting failure. The fixture uses no wall-clock throughput assertions. The two queue implementations are extracted directly at configure time; changing production source automatically triggers CMake regeneration. Extraction expects the existing top-level method formatting and fails explicitly if exactly one active definition cannot be found.

## Run

From `D:/workSpace/project`, in PowerShell with CMake, Python 3 and Visual Studio 2022 installed:

```powershell
$queueBuild = Join-Path $env:TEMP 'tianchat-queue-tests'
cmake -S tests/logic_system_queue -B $queueBuild -G 'Visual Studio 17 2022' -A x64
cmake --build $queueBuild --config Debug
ctest --test-dir $queueBuild -C Debug -V
```

If Python is not discoverable, pass its absolute path as `-DPython3_EXECUTABLE=...` during configuration.

## 2026-12-01 observed results

Before porting the user's ChatServer2 optimization, ChatServer1 failed `enqueue while callback waits`; ChatServer2 passed. Both passed stop/drain and empty-worker checks. After the port, both CTest targets pass all three checks (six behavior checks, two processes), exit code 0.

The full root `ChatServer/ChatServer.vcxproj` and `ChatServer2/ChatServer.vcxproj` also compiled and linked as Debug/x64 with MSVC 19.42.34435 / Windows SDK 10.0.22621. ChatServer2 initially failed because C++17 was not effectively set under ClCompile, then exposed the existing old gRPC `std::iterator` C4996 diagnostic. Setting ClCompile C++17 and applying ChatServer1's narrow existing compatibility macro resolved both build blockers. Existing narrowing/unused-variable/third-party PDB warnings remain.

Build invocation used a separate directory per project, with `PostBuildEventUseInBuild=false` to avoid config/DLL copying. It targeted `.vcxproj` directly; this does not verify the solution's GUID mapping, normal post-build copy, runtime DLL lookup, service startup, message traffic or performance. Debug/x64 is the only full-service configuration actually built.

Actual logs and binaries are under `C:/Users/Tian/AppData/Local/Temp/codex-chatserver-verify-20261201/`:

- `baseline-chatserver1/build.log`: successful baseline rebuild.
- `baseline-chatserver2/build.log`: initial C++17 failure.
- `baseline-chatserver2/build-cpp17.log`: old gRPC C4996 after enabling C++17.
- `baseline-chatserver2/build-cpp17-compatible.log`: successful ChatServer2 build/link.
- `baseline-chatserver1/build-after-queue-sync.log`: successful modified ChatServer1 build/link.
- `queue-tests/Testing/Temporary/LastTest.log`: final passing queue regression output.

Temporary artifacts may be removed by the operating system. Re-run the commands to regenerate evidence. No live service was started and no database or pressure test was executed.
