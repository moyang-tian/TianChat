# ConfigMgr output regression

Compiles each root's real ConfigMgr.cpp with a tiny reader. The Python check supplies a disposable INI, confirms the reader can obtain its values, and fails if a fake password sentinel appears in stdout/stderr. It never uses project credentials.

Before unification, ChatServer1 passed and ChatServer2 failed because its debug loop printed all configuration values. After adopting the non-dumping reader, both pass. The test catches restoring that config dump; it does not assert source spelling or inspect unrelated logs.

Run using `tests/chatserver_runtime/verify.ps1`, or configure/build this directory with CMake for Visual Studio 2022 / Debug x64 and run `check.py <build-folder>`.
