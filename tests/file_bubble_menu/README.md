# File-bubble context menu regression

## 2026-12-07 Persistent transfer failure text (latest)

FileBubble now displays a red, wrapping `QLabel` below its preview only in `TransferState::Failed`, reading “传输失败，点击重试”. All other states clear and hide it. `resumeState()` uses `setState()` so recovery updates the same presentation; fixed bubble dimensions account for the visible label and changing preview width. The label remains file-specific: ChatItemBase already owns the separate message sending/read-status icon. No change to network failure detection, text bubbles, click handlers or server protocols.

The actual widget suite passed **43 tests including init/cleanup (41 behavior cases)**, Qt 6.8.3/MSVC Debug, offscreen and unattended, 1066ms. Ten new cases initially failed because the label was absent. They cover upload/download failure reconstruction, leaving Failed for every other state, resuming in either direction and wrapping/size reclamation after a narrow preview. One intermediate test incorrectly assumed a small image would shrink rather than scale to the existing bounding box; its fixture was corrected to a portrait image, without changing production scaling.

Evidence: `%TEMP%/tianchat-failure-label-20261207/{results-before.txt,results-after.txt,widget-tests/build.log}`. Existing offscreen plugin/font warnings remain. These checks do not constitute native-window visual acceptance or real transfer-failure/retry verification. Independent read-only review found no blocking issue, inspected logs but did not rerun tests. Full client Debug build/link and windeployqt succeeded; updated executable remains `%TEMP%/tianchat-menu-20261204/client/bin/TianChat.exe`, with `build-failure-label-20261207.log` and `deploy-failure-label-20261207.log` in its client directory. No services started, commit or push.

Run from PowerShell:

```powershell
& D:\workSpace\project\tests\file_bubble_menu\verify.ps1
```

Uses Qt 6.8.3 / MSVC 2022 and the real BubbleFrame, FileBubble and ClickableLabel implementations. Outputs are under `$env:TEMP/tianchat-menu-tests-20261204`; build.log, results-before.txt and results.txt preserve build, red and green evidence. The offscreen platform emits expected plugin/font warnings; the same suite also passed on the native Windows platform without those warnings (results-windows.txt).

19 passed includes init/cleanup: 17 behavior cases. Before implementation, 13 cases failed because open actions were absent and the stack-based menu entered a nested event loop. Final checks cover upload source files (including Chinese/spaces), completed download and history cache paths, containing directories, unavailable/missing/incomplete files, empty metadata/path, clipboard fallback, changed state or deleted file after menu creation, left-click pause/resume/retry, context-event propagation from preview/progress/frame, and menu destruction with its bubble.

QDesktopServices::setUrlHandler intercepts external file-launch requests only. Tests assert the URLs emitted by the real menu actions; they do not launch a text editor or Explorer. Files are temporary fixtures; no login, chat, real transfer, database or server calls occur.

## Manual client check

Update: after the user explicitly requested service startup, all five services were successfully started hidden on 2026-12-04. Ports 8080/8090/8091/9090/50052/50055/50056 listened, and the gateway readiness probe returned HTTP404. This supersedes the earlier rejected attempt below. Runtime snapshot: `$env:TEMP/tianchat-menu-20261204/running-stack.json`. No user login or manual menu action performed by the assistant.

Full Debug client built and Qt runtime deployed to:

`C:/Users/Tian/AppData/Local/Temp/tianchat-menu-20261204/client/bin/TianChat.exe`

Build and deployment logs are client/build.log and client/deploy.log in that same temporary root. Existing application compiler warnings remain; no compile/link failure. This does not overwrite earlier client binaries. Configuration is copied by the existing project post-link rule.

Start your GateServer, StatusServer, ChatServer, ChatServer2 and ResourceServer using the existing local configuration, then launch this executable. On 2026-12-04 readiness inspection, MySQL3308 and Redis6380 were listening but these five services were stopped. An attempted service start was rejected by automatic approval review (`blocked by policy`), so no fresh service readiness is claimed.

1. Log in and right-click an existing ordinary file bubble (including its preview): copy filename, open file and open containing directory. The folder action opens the directory; it does not select the file in Explorer.
2. Newly completed outgoing messages open their original source. Incoming and reloaded history messages open local cache files with unique storage names; display names remain unchanged.
3. Incomplete or missing files have disabled open actions. Closing and reopening the menu refreshes availability. Menu activation rechecks file presence/state.
4. Existing left-click pause/continue/retry remains. Automated signal checks are not a new end-to-end transfer-resume validation.

Scope: ordinary files only; picture/text interactions and cache-copy persistence remain unchanged. No local database, automatic commit or push. Independent reviewer agents failed to receive their task context, so this delivery has automated tests and coordinator source review, not a completed independent review.

## 2026-12-07 Save As update

FileBubble now offers Save As with the original filename (unique filename fallback), Downloads/Home directory fallback and explicit empty-value checks. Actual file export reads 1MiB chunks and uses QSaveFile temporary writes/commit; cancel and failures before commit do not delete the destination. Source availability/state is rechecked after the dialog. Copying is synchronous and may block the GUI for large files.

The expanded suite passes 33 cases including init/cleanup (31 behavior cases), on the actual project sources with Qt6.8.3/MSVC. Evidence: %TEMP%/tianchat-saveas-20261207/project-tests/{build.log,deploy.log,results.txt}. Includes directory fallback/empty inputs, original-name suggestion, upload source/download and history cache, cancellation, overwrite, vanished source preserving the old destination, same-source rejection and destination-open failure. It does not inject disk-full/read-midstream/commit failures. Independent read-only review found no blocking issue, inspected logs but did not rerun tests.

The first Windows-platform run involved user clicks and is superseded by the unattended offscreen runs. The test driver now schedules overwrite confirmation separately to avoid timer reentrancy, and verify.ps1 explicitly deploys qoffscreend.dll as well as matching Qt runtime. Offscreen plugin/font warnings are environment limitations, not test failures. Test dialogs are Qt non-native dialogs, not a verification of Windows native dialog integration.

Full client Debug build/link and windeployqt passed. The existing temporary executable %TEMP%/tianchat-menu-20261204/client/bin/TianChat.exe was rebuilt; build-saveas-20261207.log and deploy-saveas-20261207.log are beside its build script. Real-client Save As remains for user validation. No server starts, SQLite or git commits in this update.
