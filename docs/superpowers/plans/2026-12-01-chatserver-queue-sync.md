# ChatServer Queue Synchronization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Verify both current ChatServer projects build, then port the user's corrected queue consumer and stop synchronization from ChatServer2 into ChatServer1.

**Architecture:** Keep queue access inside a short mutex scope, retain a shared message node outside it, and dispatch callbacks after unlocking. Set the stop flag under the same mutex, notify outside the lock, drain accepted messages, and join outside the lock. Preserve ChatServer1's Logger calls and all unrelated work.

**Tech Stack:** MSVC v143, C++17, MSBuild Debug/x64, Python-generated C++ behavior fixture using production method bodies.

## Global Constraints

- Primary checkout: `D:/workSpace/project`; source encoding and existing uncommitted edits must be preserved.
- Optimized source: root `ChatServer2/LogicSystem.cpp`, not nested `ChatServer2/ChatServer/`.
- Compile/link verification only; do not start services, contact databases, or run pressure tests.
- No commits, branch changes, source-wide replacement, or unrelated warning cleanup.
- Put build artifacts in a separate verification directory; disable post-build config/DLL copying during compile checks.

---

## Task 1: Establish builds and resolve configuration blocker

**Files:** modify `ChatServer2/ChatServer.vcxproj`; change `ChatServer2/PropertySheet.props` only if a C++17 dependency diagnostic requires the same existing suppression as ChatServer1.

- [x] Rebuild both current projects as Debug/x64. ChatServer1 linked; ChatServer2 failed because effective ClCompile LanguageStandard was unset.
- [x] Under each ChatServer2 `ItemDefinitionGroup/ClCompile`, add `<LanguageStandard>stdcpp17</LanguageStandard>` while preserving the existing XML and settings.
- [x] Rebuild ChatServer2 and verify successful executable link before changing ChatServer1 queue code. The old gRPC C4996 required the same narrow compatibility macro already present in ChatServer1; after that the project linked successfully.

Run MSBuild directly against each root `ChatServer.vcxproj`, with `Configuration=Debug`, `Platform=x64`, separate `OutDir` and `IntDir`, and `PostBuildEventUseInBuild=false`. This verifies the projects without relying on the existing solution GUID mapping.

## Task 2: Behavior test, synchronization change, and verification

**Files:** create `tests/logic_system_queue/fixture.cpp.in`, `tests/logic_system_queue/generate.py`, `tests/logic_system_queue/CMakeLists.txt`, and `tests/logic_system_queue/README.md`; modify only `ChatServer/LogicSystem.cpp` production queue methods.

**Interfaces:** fixture compiles the actual `LogicSystem::~LogicSystem`, `PostMsgToQue`, and `DealMsg` method bodies from the selected source. Test-only carriers provide `_session`, `_recvnode`, `_msg_id`, `_data`, and `_cur_len`; callbacks are controlled test business operations, not network/database mocks. It does not test registration or service startup.

- [x] First write behavior checks: while callback 1 waits on a release future, a producer can enqueue message 2; queued valid messages drain in FIFO order despite an unknown message ID; stopping an empty worker returns.
- [x] Execute against unmodified ChatServer1 and observe the enqueue-progress test fail, then execute against ChatServer2 and observe it pass.
- [x] Replace ChatServer1 destructor and DealMsg only. Destructor uses `lock_guard` for `_b_stop`, unlocks before `notify_all` and `join`. DealMsg uses an inner scope for wait/front/pop and executes existing debug/warning logging and callback outside it.
- [x] Re-run the behavior checks on both roots and rebuild modified ChatServer1; retain raw build logs and exact validation scope.
- [x] Request a read-only reviewer using requesting-code-review. No blocking findings reported; update LEARNING and career-learning documents to distinguish roots and undo the prior incorrect global retraction.

## Implementation Detail

The ChatServer1 consumer change follows this control flow, preserving its current callback signature and logging:

```cpp
std::shared_ptr<LogicNode> msg_node;
{
    std::unique_lock<std::mutex> lock(_mutex);
    _consume.wait(lock, [this] { return _b_stop || !_msg_que.empty(); });
    if (_msg_que.empty()) break;
    msg_node = _msg_que.front();
    _msg_que.pop();
}
TIANCHAT_LOG_DEBUG("processing message id=" << msg_node->_recvnode->_msg_id);
auto it = _fun_callbacks.find(msg_node->_recvnode->_msg_id);
if (it == _fun_callbacks.end()) {
    TIANCHAT_LOG_WARNING("message handler not found, id=" << msg_node->_recvnode->_msg_id);
    continue;
}
it->second(msg_node->_session, msg_node->_recvnode->_msg_id,
           std::string(msg_node->_recvnode->_data, msg_node->_recvnode->_cur_len));
```

Test expectations are observable: the enqueue future completes before releasing the current callback; processed payloads are exactly `{"first", "second"}`; unknown IDs do not block subsequent messages. Always release gates and join fixture threads before reporting failure.
