"""Compile real queue method bodies with lightweight test-only service data."""
import argparse
from pathlib import Path
import re


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("template", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    raw = args.source.read_bytes()
    try:
        source = raw.decode("utf-8")
    except UnicodeDecodeError:
        source = raw.decode("gbk")
    methods = []
    for name in ("~LogicSystem", "PostMsgToQue", "DealMsg"):
        return_type = "" if name.startswith("~") else "void "
        pattern = (r"(?ms)^" + re.escape(return_type + "LogicSystem::" + name)
                   + r"\([^\n]*\)\s*\{.*?^\}")
        matches = re.findall(pattern, source)
        if len(matches) != 1:
            raise RuntimeError(f"Expected one active definition of {name}, found {len(matches)}")
        methods.append(matches[0])
    fixture = args.template.read_text(encoding="utf-8")
    args.output.write_text(fixture.replace("// PRODUCTION_METHODS", "\n\n".join(methods)),
                           encoding="utf-8")


if __name__ == "__main__":
    main()
