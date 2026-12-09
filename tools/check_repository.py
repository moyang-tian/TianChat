"""Static source-sharing checks. Does not compile, start services or print secrets."""

import configparser
import json
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
SERVICES = ("GateServer", "StatusServer", "ChatServer", "ChatServer2", "ResourceServer")
LOCAL_FILES = {
    "VarifyServer/config.json", "LEARNING.md", "HANDOFF.md",
    "DEEPSEEK_HANDOFF.md", "reasonix.toml", "(Join-Path",
}
GENERATED_DIRS = {"node_modules", "build", "debug", "release", "x64", "x86",
                  "bin", "obj", ".vs", ".reasonix", "__pycache__"}
BINARY_SUFFIXES = {".dll", ".lib", ".so", ".dylib", ".a", ".exe", ".obj",
                   ".pdb", ".ilk", ".pyc", ".log", ".zip", ".rar", ".7z", ".qtvscr"}


def redundant_path(name):
    path = Path(name)
    return (
        name in LOCAL_FILES
        or name.startswith("ChatServer2/ChatServer/")
        or name.startswith("docs/superpowers/")
        or any(part.lower() in GENERATED_DIRS or part.lower().startswith("build-")
               for part in path.parts[:-1])
        or path.suffix.lower() in BINARY_SUFFIXES
        or path.name == "config.ini"
        or bool(re.fullmatch(r"(?:ui_.*\.h|moc_.*\.cpp|qrc_.*\.cpp)", path.name))
        or ".so." in path.name
    )


def tracked_paths():
    result = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, check=True,
                            capture_output=True)
    return [entry.decode("utf-8") for entry in result.stdout.split(b"\0") if entry]


def load_ini(component):
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    with (ROOT / component / "config.ini.example").open(encoding="utf-8") as source:
        parser.read_file(source)
    return parser


def main():
    failed = 0
    checked = 0

    def check(label, ok):
        nonlocal failed, checked
        checked += 1
        failed += not ok
        print(f"{'PASS' if ok else 'FAIL'} {label}")

    paths = tracked_paths()
    redundant = [name for name in paths if redundant_path(name)]
    check("Git index excludes local/generated/dependency files", not redundant)
    if redundant:
        print(f"  {len(redundant)} excluded-category paths still tracked; first 12:")
        for name in redundant[:12]:
            print(f"  {name}")
    configs = {name: load_ini(name) for name in SERVICES}
    client = load_ini("TianChat")
    for service, config in configs.items():
        check(f"{service} template has explicit credential placeholders",
              config.get("Mysql", "Passwd").startswith("CHANGE_ME_")
              and config.get("Redis", "Passwd").startswith("CHANGE_ME_"))
        check(f"{service} template uses loopback database/cache",
              config.get("Mysql", "Host") == "127.0.0.1"
              and config.get("Redis", "Host") == "127.0.0.1")
    gate = configs["GateServer"]
    status = configs["StatusServer"]
    resource = configs["ResourceServer"]
    first, second = configs["ChatServer"], configs["ChatServer2"]
    check("client gateway matches HTTP listener",
          client["GateServer"]["port"] == gate["GateServer"]["Port"] == "8080")
    check("gateway verification spelling and fixed port match source",
          gate["VarifyServer"]["Port"] == "50051")
    check("status addresses match gateway and both chat nodes",
          all(config["StatusServer"]["Port"] == status["StatusServer"]["Port"] == "50052"
              for config in (gate, first, second)))
    check("resource address matches gateway",
          gate["ResServer"]["Port"] == resource["SelfServer"]["Port"] == "9090")
    check("status advertises correct client TCP ports and node names",
          status["chatserver1"]["Port"] == first["SelfServer"]["Port"] == "8090"
          and status["chatserver2"]["Port"] == second["SelfServer"]["Port"] == "8091"
          and first["SelfServer"]["Name"] == status["chatserver1"]["Name"] == "chatserver1"
          and second["SelfServer"]["Name"] == status["chatserver2"]["Name"] == "chatserver2"
          and status["chatservers"]["Name"] == "chatserver1,chatserver2")
    check("peer/resource connections use matching gRPC ports",
          first["chatserver2"]["Port"] == second["SelfServer"]["RPCPort"]
          == resource["chatserver2"]["Port"] == "50056"
          and second["chatserver1"]["Port"] == first["SelfServer"]["RPCPort"]
          == resource["chatserver1"]["Port"] == "50055")
    storage_parts = [Path(resource[section]["Path"]) for section in ("Output", "Static")]
    check("resource storage is a relative runtime path",
          all(not part.is_absolute() and ".." not in part.parts for part in storage_parts)
          and storage_parts == [Path("runtime"), Path("files")])
    node = json.loads((ROOT / "VarifyServer/config.json.example").read_text(encoding="utf-8"))
    check("Node template uses placeholders and shared Redis configuration",
          node["email"]["user"] == "sender@example.com"
          and node["email"]["pass"].startswith("CHANGE_ME_")
          and node["redis"]["passwd"] == gate["Redis"]["Passwd"]
          and str(node["redis"]["port"]) == gate["Redis"]["Port"] == "6379")
    project = (ROOT / "TianChat/TianChat.pro").read_text(encoding="utf-8")
    check("qmake does not list generated UI headers or duplicate resources",
          not re.search(r"(?m)^\s+ui_\w+\.h", project)
          and len(re.findall(r"(?m)^\s+rc\.qrc\s*", project)) == 1)
    # Check actual qmake source/form/resource inputs without invoking qmake/uic.
    project_inputs = re.findall(r"(?m)^\s+([A-Za-z0-9_./-]+\.(?:cpp|h|ui|qrc))\s*\\?\s*$", project)
    check("qmake declared source/form/resource inputs exist",
          bool(project_inputs) and all((ROOT / "TianChat" / name).is_file() for name in project_inputs))
    for form in sorted((ROOT / "TianChat").glob("*.ui")):
        ET.parse(form)
    resource_tree = ET.parse(ROOT / "TianChat/rc.qrc")
    resource_files = [entry.text for entry in resource_tree.findall(".//file")]
    check("Qt UI XML parses and all qrc resources exist",
          all((ROOT / "TianChat" / name).is_file() for name in resource_files))
    documents = [ROOT / "README.md", *sorted((ROOT / "docs/guides").glob("*.md"))]
    broken = []
    for document in documents:
        text = document.read_text(encoding="utf-8")
        for target in re.findall(r"\[[^\]]+\]\(([^)]+)\)", text):
            if target.startswith(("http://", "https://", "#")):
                continue
            target = target.split("#", 1)[0]
            if target and not (document.parent / target).exists():
                broken.append(document.relative_to(ROOT).as_posix())
    check("README and guide local links resolve", not broken)
    # Inspect literal mail options only: upstream author/license emails are retained.
    literal_mail = re.compile(r"\b(?:from|to)\s*:\s*['\"][^'\"]+@[^'\"]+['\"]")
    check("verification scripts contain no literal sender/recipient accounts",
          all(not literal_mail.search((ROOT / "VarifyServer" / name).read_text(encoding="utf-8"))
              for name in ("server.js", "test-email.js")))
    schema = (ROOT / "database/schema.sql").read_text(encoding="utf-8")
    expected_tables = {"chat_message", "chat_thread", "friend", "friend_apply", "group_chat",
                       "group_chat_member", "private_chat", "user", "user_id"}
    check("schema has project tables and the called registration procedure",
          set(re.findall(r"CREATE TABLE `([^`]+)`", schema)) == expected_tables
          and re.findall(r"CREATE\s+PROCEDURE `([^`]+)`", schema) == ["reg_user"])
    before_procedure = schema.split("DELIMITER ;;", 1)[0]
    check("schema has no account exports, destructive statements or personal-record seeds",
          not re.search(r"DEFINER\s*=|DROP\s+(?:TABLE|DATABASE|PROCEDURE)|CREATE\s+USER|GRANT\s", schema, re.I)
          and re.findall(r"(?m)^INSERT INTO[^;]+;", before_procedure)
          == ["INSERT INTO `user_id` (`id`) VALUES (1000);"])
    check("assistant notes/plans are outside the engineering directory",
          not any((ROOT / name).exists() for name in
                  ("LEARNING.md", "HANDOFF.md", "DEEPSEEK_HANDOFF.md", "docs/superpowers", "(Join-Path")))
    license_text = (ROOT / "LICENSE").read_text(encoding="utf-8")
    package = json.loads((ROOT / "VarifyServer/package.json").read_text(encoding="utf-8"))
    lock = json.loads((ROOT / "VarifyServer/package-lock.json").read_text(encoding="utf-8"))
    check("upstream GPL text and root package metadata are consistent",
          "GNU GENERAL PUBLIC LICENSE" in license_text
          and "Version 3, 29 June 2007" in license_text
          and (ROOT / "NOTICE.md").is_file()
          and package["license"] == lock["packages"][""]["license"] == "GPL-3.0")
    check("Node lockfile root dependencies match package.json",
          package["dependencies"] == lock["packages"][""]["dependencies"])
    # Only flag unambiguous key/token shapes; never print matched values.
    credential_shapes = re.compile(
        r"-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----"
        r"|\bgh[pousr]_[A-Za-z0-9]{30,}\b"
        r"|\bgithub_pat_[A-Za-z0-9_]{40,}\b")
    credential_paths = []
    for name in paths:
        path = ROOT / name
        if path.is_file() and path.suffix.lower() in {".cpp", ".h", ".js", ".json", ".md", ".py", ".yml"}:
            if credential_shapes.search(path.read_text(encoding="utf-8", errors="replace")):
                credential_paths.append(name)
    check("tracked source excludes recognizable private key/token literals", not credential_paths)
    for name in credential_paths:
        print(f"  inspect: {name}")
    check("database verification record is present and contains no credentials",
          (ROOT / "tests/share_prep/database_check.md").is_file()
          and not re.search(r"(?i)(password|passwd)\s*=\s*[^`\s]+", (ROOT / "tests/share_prep/database_check.md").read_text(encoding="utf-8")))
    print(f"TOTAL {checked - failed} passed, {failed} failed")
    print("Scope: current index and working files only; no build, secret-history scan or service startup.")
    return 1 if failed else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, configparser.Error, ET.ParseError,
            subprocess.CalledProcessError) as error:
        # Do not echo configuration contents or raw subprocess output.
        print(f"FAIL unable to complete static checks ({type(error).__name__})")
        sys.exit(1)
