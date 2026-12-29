"""Check documented electrical nets against the archived KiCad PCB.

This is not ERC/DRC, circuit simulation, or hardware validation.
The D4 switch is a documented external retrofit, not a routed PCB footprint.
"""
from pathlib import Path
import re
import csv

root = Path(__file__).resolve().parents[1]
pcb = root / "hardware/kicad/ARDUnia SpyScan.kicad_pcb"

def parse_sexpr(text):
    tokens = re.findall(r'"(?:\\.|[^"\\])*"|[()]|[^\s()]+', text)
    stack, tree = [], None
    for tok in tokens:
        if tok == "(":
            node = []
            if stack:
                stack[-1].append(node)
            stack.append(node)
        elif tok == ")":
            tree = stack.pop()
        else:
            stack[-1].append(tok[1:-1] if tok.startswith('"') else tok)
    assert not stack and tree
    return tree

def nodes(node, key):
    return [child for child in node if isinstance(child, list) and child and child[0] == key]

parts = {}
values = {}
for fp in nodes(parse_sexpr(pcb.read_text()), "footprint"):
    props = {p[1]: p[2] for p in nodes(fp, "property")}
    ref = props["Reference"]
    values[ref] = props["Value"]
    parts[ref] = {p[1]: nodes(p, "net")[0][-1] for p in nodes(fp, "pad") if p[1] and nodes(p, "net")}

def net(ref, pad):
    return parts[ref][str(pad)]

def same(*pins):
    ns = {net(r, p) for r, p in pins}
    assert len(ns) == 1, (pins, ns)

same(("IC1", 3), ("IC1", 5), ("R1", 2), ("R2", 1), ("C2", 1), ("C3", 1))
assert net("IC1", 4) == "GND" and net("IC1", 8) == "+5V"
same(("IC1", 2), ("R4", 1), ("R3", 1))
same(("IC1", 1), ("R4", 2), ("R5", 2))
same(("IC1", 6), ("R5", 1), ("R6", 2), ("C7", 1))
same(("IC1", 7), ("R6", 1), ("C7", 2), ("A1", 19))
same(("R3", 2), ("C1", 1))
same(("C1", 2), ("L1", 1))
assert net("L1", 2) == "GND"
same(("RV1", 2), ("A1", 20), ("C6", 1))
same(("A1", 23), ("U1", 4))
same(("A1", 24), ("U1", 3))
same(("A1", 10), ("R7", 2)); same(("R7", 1), ("D1", 2))
same(("A1", 11), ("R8", 2)); same(("R8", 1), ("D2", 2))
same(("A1", 12), ("R9", 2)); same(("R9", 1), ("BZ1", 1))
assert "unconnected" in net("A1", 7), "Update retrofit documentation if D4 is routed"
for ref, value in {"R1":"10k","R2":"10k","R3":"10k","R4":"100k","R5":"1k",
                   "R6":"4.7k","R7":"220R","R8":"220R","R9":"1k","RV1":"10k",
                   "C1":"1µF","C2":"10µF","C3":"100nF","C4":"100nF",
                   "C5":"100nF","C6":"100nF","C7":"10nF"}.items():
    assert values[ref] == value, (ref, values[ref])
with (root/"hardware/BOM.csv").open(newline="", encoding="utf-8") as f:
    rows = list(csv.DictReader(f))
assert all(row["Quantity"] for row in rows)
for f in ["README.md","README.fa.md","LICENSE","CHANGELOG.md","docs/assembly.md",
          "docs/test-results.md","docs/hardware-review.md","docs/images/prototype.webp",
          "docs/images/ferrite-probe.webp","hardware/exports/schematic.svg",
          "hardware/exports/pcb-bottom.svg","hardware/exports/pcb-component-jumpers.svg",
          "hardware/kicad/ARDUnia SpyScan.kicad_sch","hardware/kicad/ARDUnia SpyScan.kicad_pro",
          "firmware/ARDUnia_SpyScan/ARDUnia_SpyScan.ino"]:
    assert (root/f).is_file() and (root/f).stat().st_size, f
print("PASS: documented PCB nets, component values, D4 retrofit and project files")
