"""Catch config-value output using a fake credential, never project config.ini."""
import argparse
import subprocess
import tempfile
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("build", type=Path)
args = parser.parse_args()
failures = 0
with tempfile.TemporaryDirectory(prefix="tianchat-config-probe-") as temporary:
    folder = Path(temporary)
    (folder / "config.ini").write_text(
        "[SelfServer]\nName=test-node\n[Redis]\nPasswd=FAKE_CONFIG_SENTINEL_7819\n",
        encoding="ascii",
    )
    for node in ("ChatServer", "ChatServer2"):
        process = subprocess.run(
            [str(args.build.resolve() / "Debug" / f"{node}_config_probe.exe")],
            cwd=folder, capture_output=True, timeout=10,
        )
        leaked = b"FAKE_CONFIG_SENTINEL_7819" in process.stdout + process.stderr
        passed = process.returncode == 0 and not leaked
        print(f"{node}: {'PASS' if passed else 'FAIL'}, "
              f"exit={process.returncode}, config_value_output={leaked}")
        failures += not passed
raise SystemExit(1 if failures else 0)
