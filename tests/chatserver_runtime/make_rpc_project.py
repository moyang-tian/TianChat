"""Reuse the local service's MSBuild dependencies for a small real RPC client."""
import argparse
from pathlib import Path
import xml.etree.ElementTree as ET

parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parents[2]
namespace = "http://schemas.microsoft.com/developer/msbuild/2003"
ET.register_namespace("", namespace)
ns = {"m": namespace}
tag = lambda name: "{" + namespace + "}" + name
tree = ET.parse(root / "ChatServer/ChatServer.vcxproj")
element = tree.getroot()
for group in element.findall("m:ItemGroup", ns):
    for item in list(group):
        if item.tag in (tag("ClCompile"), tag("ClInclude"), tag("None")):
            group.remove(item)
for item in element.findall(".//m:Import", ns):
    if item.get("Project") == "PropertySheet.props":
        item.set("Project", str(root / "ChatServer/PropertySheet.props"))
group = ET.SubElement(element, tag("ItemGroup"))
for file in (root / "tests/chatserver_runtime/rpc_probe.cpp",
             root / "ChatServer/message.pb.cc", root / "ChatServer/message.grpc.pb.cc"):
    ET.SubElement(group, tag("ClCompile"), Include=str(file))
for compile_settings in element.findall("m:ItemDefinitionGroup/m:ClCompile", ns):
    ET.SubElement(compile_settings, tag("AdditionalIncludeDirectories")).text = (
        str(root / "ChatServer") + ";%(AdditionalIncludeDirectories)")
args.output.parent.mkdir(parents=True, exist_ok=True)
tree.write(args.output, encoding="utf-8", xml_declaration=True)
