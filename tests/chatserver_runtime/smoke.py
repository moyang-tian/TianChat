"""Run both built services against disposable Redis, never normal online state.

Uses only Python's standard library. Windows/MSVC runtime checks; configs staged
under the requested verification directory are removed on exit. Real source
configs stay unchanged. Does not read/write application MySQL tables.
"""
import argparse
import configparser
import ctypes
import hashlib
import json
import os
from pathlib import Path
import secrets
import shutil
import socket
import struct
import subprocess
import time


def free_port():
    with socket.socket() as connection:
        connection.bind(("127.0.0.1", 0))
        return connection.getsockname()[1]


def hidden_process(command, folder, output):
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    return subprocess.Popen(command, cwd=folder, stdout=output, stderr=output,
                            creationflags=subprocess.CREATE_NEW_CONSOLE,
                            startupinfo=startup)


def exact(connection, count):
    result = b""
    while len(result) < count:
        chunk = connection.recv(count - len(result))
        if not chunk:
            raise RuntimeError("connection closed before complete response")
        result += chunk
    return result


def redis_command(port, password, *parts):
    def send(connection, values):
        values = [str(value).encode() for value in values]
        connection.sendall(b"*" + str(len(values)).encode() + b"\r\n" + b"".join(
            b"$" + str(len(value)).encode() + b"\r\n" + value + b"\r\n" for value in values))
        stream = connection.makefile("rb")
        first = stream.readline().rstrip(b"\r\n")
        if first.startswith(b"-"):
            raise RuntimeError("isolated Redis command failed")
        if first.startswith(b"$"):
            size = int(first[1:])
            return None if size < 0 else stream.read(size + 2)[:-2]
        return first[1:]
    with socket.create_connection(("127.0.0.1", port), timeout=3) as connection:
        send(connection, ["AUTH", password])
        return send(connection, parts)


def stop_service(process):
    if process.poll() is not None:
        return process.returncode
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.FreeConsole()
    if not kernel.AttachConsole(process.pid):
        raise OSError(ctypes.get_last_error(), "AttachConsole")
    # Ignore the broadcast in this helper; the service handles SIGINT through Asio.
    kernel.SetConsoleCtrlHandler(None, True)
    try:
        if not kernel.GenerateConsoleCtrlEvent(0, 0):
            raise OSError(ctypes.get_last_error(), "GenerateConsoleCtrlEvent")
        time.sleep(0.25)
    finally:
        kernel.FreeConsole()
        kernel.SetConsoleCtrlHandler(None, False)
    return process.wait(timeout=20)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("verification", type=Path)
    parser.add_argument("--project", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--redis", type=Path,
                        default=Path("D:/cppsoft/redis-server/Redis-3.0/redis-server.exe"))
    parser.add_argument("--rpc-probe", type=Path)
    args = parser.parse_args()
    args.verification = args.verification.resolve()
    args.project = args.project.resolve()
    args.redis = args.redis.resolve()
    if args.rpc_probe:
        args.rpc_probe = args.rpc_probe.resolve()
    report_folder = args.project / "docs/chatserver-unification-2026-12-03"
    report_folder.mkdir(exist_ok=True)
    runtime = args.verification / "runtime"
    runtime.mkdir(parents=True, exist_ok=True)
    configs, processes, streams = [], [], []
    report = {"checks": [], "shutdown": [], "scope": "two real services, isolated Redis, no business MySQL access"}
    original_hashes = {node: hashlib.sha256((args.project / node / "config.ini").read_bytes()).hexdigest()
                       for node in ("ChatServer", "ChatServer2")}
    redis_port, redis_password = free_port(), secrets.token_hex(18)
    redis_config = runtime / "redis-test.conf"
    redis_config.write_text(f'bind 127.0.0.1\nport {redis_port}\nsave ""\nappendonly no\n'
                            f'requirepass {redis_password}\n', encoding="ascii")
    configs.append(redis_config)
    try:
        output = (runtime / "redis-output.txt").open("wb")
        streams.append(output)
        redis_process = hidden_process([str(args.redis), str(redis_config)], runtime, output)
        processes.append(("redis", redis_process))
        deadline = time.monotonic() + 10
        while True:
            try:
                assert redis_command(redis_port, redis_password, "PING") == b"PONG"
                break
            except OSError:
                if time.monotonic() > deadline or redis_process.poll() is not None:
                    raise RuntimeError("isolated Redis did not start")
                time.sleep(0.1)

        nodes = []
        for index, node in enumerate(("ChatServer", "ChatServer2"), 1):
            folder = runtime / f"node{index}"
            folder.mkdir(exist_ok=True)
            build = args.verification / f"node{index}" / "out"
            shutil.copy2(build / "ChatServer.exe", folder / "ChatServer.exe")
            for dll in build.glob("*.dll"):
                shutil.copy2(dll, folder / dll.name)
            config = configparser.ConfigParser()
            config.optionxform = str
            config.read(args.project / node / "config.ini", encoding="utf-8-sig")
            tcp_port, rpc_port = free_port(), free_port()
            config["SelfServer"].update(Name=f"unify-test-node{index}", Host="127.0.0.1",
                                        Port=str(tcp_port), RPCPort=str(rpc_port))
            config["Redis"].update(Host="127.0.0.1", Port=str(redis_port), Passwd=redis_password)
            config["PeerServer"] = {"Servers": ""}
            config["Logger"].update(Directory="logs", ServiceName=f"unify-test-node{index}")
            target = folder / "config.ini"
            with target.open("w", encoding="utf-8") as handle:
                config.write(handle)
            configs.append(target)
            output = (folder / "console.txt").open("wb")
            streams.append(output)
            process = hidden_process([str(folder / "ChatServer.exe")], folder, output)
            processes.append((node, process))
            deadline = time.monotonic() + 15
            for label, port in (("TCP", tcp_port), ("RPC", rpc_port)):
                while True:
                    try:
                        with socket.create_connection(("127.0.0.1", port), timeout=0.3):
                            pass
                        break
                    except OSError:
                        if process.poll() is not None or time.monotonic() > deadline:
                            raise RuntimeError(f"{node} {label} failed, process exit={process.poll()}")
                        time.sleep(0.1)
            nodes.append((node, process, tcp_port, rpc_port))
            report["checks"].append({"node": node, "started": True, "pid": process.pid,
                                      "tcp_port": tcp_port, "rpc_port": rpc_port})

        for node, process, tcp_port, rpc_port in nodes:
            for case, uid, token, expected in (
                ("missing uid", 1780000001, "synthetic", 1011),
                ("wrong token", 1780000002, "wrong-synthetic", 1010),
            ):
                if expected == 1010:
                    assert redis_command(redis_port, redis_password, "SET", f"utoken_{uid}", "expected-synthetic") == b"OK"
                payload = json.dumps({"uid": uid, "token": token}).encode()
                with socket.create_connection(("127.0.0.1", tcp_port), timeout=5) as connection:
                    connection.sendall(struct.pack("!HH", 1005, len(payload)) + payload)
                    message_id, size = struct.unpack("!HH", exact(connection, 4))
                    response = json.loads(exact(connection, size))
                    assert message_id == 1006 and response["error"] == expected, (message_id, response)
                report["checks"].append({"node": node, "case": case, "response_id": message_id,
                                          "error": response["error"], "passed": True})
            if args.rpc_probe:
                result = subprocess.run([str(args.rpc_probe), f"127.0.0.1:{rpc_port}"],
                                        capture_output=True, timeout=10)
                assert result.returncode == 0, "RPC probe failed"
                report["checks"].append({"node": node, "rpc_offline_notification": True})
            assert process.poll() is None
        for name, process in reversed(processes):
            if name == "redis":
                continue
            code = stop_service(process)
            report["shutdown"].append({"node": name, "exit": code})
            assert code == 0, f"{name} abnormal shutdown: {code}"
        report["passed"] = True
    finally:
        for _, process in reversed(processes):
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
        for stream in streams:
            stream.close()
        for config in configs:
            config.unlink(missing_ok=True)
        report["real_configs_unchanged"] = all(
            hashlib.sha256((args.project / node / "config.ini").read_bytes()).hexdigest() == value
            for node, value in original_hashes.items())
        if not report["real_configs_unchanged"]:
            report["passed"] = False
        (report_folder / "runtime-results.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
        print(json.dumps(report, indent=2))
        if not report["real_configs_unchanged"]:
            raise RuntimeError("source configuration preservation check failed")


if __name__ == "__main__":
    main()
