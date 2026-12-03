# ChatServer Unification Implementation Plan

**Goal:** Merge the two current root ChatServer implementations using their verified improvements, preserve node-specific settings, and verify both build and execute real protocol requests.

**Architecture:** Keep both existing node projects, with identical common C++ implementations. Adopt ChatServer1's structured logging and reduced payload/config output, preserve the short queue lock already implemented in both, and retain ChatServer2's explicit service pointer reset on shutdown. Node identity comes from config rather than hardcoded node names. Do not introduce a new shared-library layout during this consolidation.

**Tech Stack:** Windows MSVC v143 / Debug x64, MSBuild, CMake/CTest, Python runtime probes, existing Boost/gRPC/Redis/MySQL dependencies.

## Constraints

- Authorized scope: root `ChatServer/` and `ChatServer2/`, build/runtime verification and supporting tests/docs. No changes to nested old ChatServer2/ChatServer, Qt client or other services.
- Work in the user's named checkout with existing uncommitted changes retained. Before-image source backup: `%TEMP%/tianchat-unify-backup-20261203/{ChatServer,ChatServer2}`; contains no config secrets. No commit/push.
- Diff and choose by implementation, not filesystem timestamp. Source encoding must be preserved; no global UTF-8 compiler switch.
- Preserve each root config.ini and node names/ports. Runtime tests use staged config and isolated Redis so normal login counts/tokens are not affected. Personal MySQL credentials may be read locally under prior authorization, never printed, committed or included in public evidence.
- Debug x64 is the supported configuration to validate now. Do not claim Release/Win32 or the full Qt/file-transfer system passed.

## Task 1: Compare and establish baseline

- [x] Inventory root `.cpp/.h/.cc`, proto, MSBuild and solution files; save complete diff to `docs/chatserver-unification-2026-12-03/initial-diff.txt`.
- [x] Back up touched root source files and hashes before changing anything.
- [x] Run existing actual-queue behavior suite against both versions and retain results.
- [x] Exercise ConfigMgr with a generated INI containing a fake sentinel password; demonstrate current ChatServer2 prints it before removing its config dump. This catches restoration of full config logging without using real credentials.

## Task 2: Merge common code and build metadata

- [x] For differences confined to logging/debug output, adopt reviewed ChatServer1 versions: AsioIOServicePool.cpp, CSession.cpp, ChatGrpcClient.cpp, ChatServiceImpl.cpp, ConfigMgr.cpp, LogicSystem.cpp, MsgNode.h, MysqlDao.cpp/.h, RedisMgr.cpp/.h and Singleton.h. Compare removed statements to ensure no business branch is lost. Preserve the active lock-outside-callback queue behavior.
- [x] Normalize CServer.cpp to generic structured messages, retaining a structured destructor event from node2.
- [x] Normalize ChatServer.cpp to node1 structured startup, retain node2's `pointer_server.reset()` after StopTimer, then Logger stop. Validate actual shutdown; fix only demonstrated blockers.
- [x] Normalize project/filter metadata from node2's effective C++17 configuration, remove the stale LogicSystem.pp registration and include-trace diagnostics. Align solution project GUID with vcxproj if needed, and make post-build copy use quoted ProjectDir/OutDir paths.
- [x] Confirm identical common source/proto/project metadata and unchanged real config files. Leave old nested copy alone.

## Task 3: Build and verify real processes

- [x] Rebuild each root solution Debug/x64 into separate verification directories, including normal dependency/config copy; retain raw logs and warning summary.
- [x] Rerun both queue behavior tests, then the real ConfigMgr sentinel behavior check.
- [x] Stage two node configs using free loopback ports and an isolated authenticated Redis process; configure the existing personal MySQL only if needed. Start both built executables hidden and verify real protocol responses on their TCP and RPC endpoints.
- [x] Send actual framed chat login requests: missing cached uid/token produces MSG_CHAT_LOGIN_RSP with UidInvalid; synthetic wrong token produces TokenInvalid. Real gRPC offline-file-notification handler returns expected message ID on both nodes.
- [x] Shut down processes under a bounded wait, record clean exits (both 0). Clean only processes/artifacts created by this run.
- [x] Perform an independent read-only review using requesting-code-review; resolve material issues. Write results with precise startup/protocol/integration boundaries, and synchronize learning handoff.

## Execution

Proceed in this conversation under the user's explicit unification/build/run instruction. No additional choice of work mode is needed. A failing relevant baseline is investigated as part of this authorized task; unrelated failures are recorded without replacing unrelated user work.

Completed: `tests/chatserver_runtime/verify.ps1` ran end-to-end with exit0 after both direct validation and read-only review. All planned checks passed within the stated Debug/x64 and isolated-state scope. Existing warnings and untested full application flows remain documented in the result README.
