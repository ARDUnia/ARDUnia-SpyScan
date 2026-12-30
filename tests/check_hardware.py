"""Check documented pad assignments and jumper endpoints for both KiCad PCB layouts.

This is not ERC/DRC, copper connectivity/geometry verification or hardware validation.
The handle PCB has a documented GND return through the installed Nano module.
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

def assignments(tree):
    parts, values = {}, {}
    for fp in nodes(tree, "footprint"):
        props = {p[1]: p[2] for p in nodes(fp, "property")}
        ref = props["Reference"]
        values[ref] = props["Value"]
        parts[ref] = {p[1]: nodes(p, "net")[0][-1] for p in nodes(fp, "pad") if p[1] and nodes(p, "net")}
    return parts, values

parts, values = assignments(parse_sexpr(pcb.read_text()))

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


# Handle layout: every original pad and component value must remain the same
# except the previously unused Nano D4 pad and the newly routed SW1.
handle = root / "hardware/handle"
handle_tree = parse_sexpr((handle / "kicad/ARDUnia SpyScan-l.kicad_pcb").read_text())
handle_parts, handle_values = assignments(handle_tree)
assert set(handle_parts) == set(parts) | {"SW1"}
assert set(handle_values) == set(values) | {"SW1"}
for ref in parts:
    assert values[ref] == handle_values[ref], (ref, values[ref], handle_values[ref])
    for pad, expected in parts[ref].items():
        if (ref, pad) == ("A1", "7"):
            continue
        assert handle_parts[ref][pad] == expected, (ref, pad, expected, handle_parts[ref][pad])
    assert set(handle_parts[ref]) == set(parts[ref]), ref
assert handle_values["SW1"] == "SW_Push"
assert handle_parts["SW1"] == {"1": "GND", "2": handle_parts["A1"]["7"]}
assert handle_parts["A1"]["7"] == "Net-(A1-D4)"
assert handle_parts["C6"]["1"] == handle_parts["A1"]["20"]
assert handle_parts["C6"]["2"] == "GND"

# The module-dependent GND connection must be documented. This only checks
# the pad-net declarations, not the physical internal Nano connection.
assert handle_parts["C5"]["2"] == handle_parts["A1"]["29"] == handle_parts["A1"]["4"] == "GND"

def xy(node, key):
    return tuple(round(float(y), 2) for y in nodes(node, key)[0][1:3])

vias = {}
for via in nodes(handle_tree, "via"):
    name = nodes(via, "net")[0][-1]
    vias.setdefault(name, set()).add(xy(via, "at"))
assert vias == {
    "/VREF": {(153.29, 51.18), (164.03, 51.03)},
    "+5V": {(105.36, 36.28), (105.36, 43.77), (172.66, 41.68), (185.05, 41.64)},
    "Net-(IC1-2IN-)": {(169.76, 54.90), (171.41, 50.14)},
    "Net-(A1-D4)": {(101.90, 56.86), (128.24, 55.87)},
}, vias
# Check that the front-layer paths actually bridge each documented pair.
graphs = {}
for segment in nodes(handle_tree, "segment"):
    if nodes(segment, "layer")[0][1] != "F.Cu":
        continue
    name = nodes(segment, "net")[0][-1]
    graph = graphs.setdefault(name, {})
    a, b = xy(segment, "start"), xy(segment, "end")
    graph.setdefault(a, set()).add(b)
    graph.setdefault(b, set()).add(a)
assert set(graphs) == set(vias)
for name, pairs in {
    "/VREF": [((153.29, 51.18), (164.03, 51.03))],
    "+5V": [((105.36, 36.28), (105.36, 43.77)), ((172.66, 41.68), (185.05, 41.64))],
    "Net-(IC1-2IN-)": [((169.76, 54.90), (171.41, 50.14))],
    "Net-(A1-D4)": [((101.90, 56.86), (128.24, 55.87))],
}.items():
    for start, end in pairs:
        seen, pending = set(), [start]
        while pending:
            point = pending.pop()
            if point not in seen:
                seen.add(point)
                pending.extend(graphs[name].get(point, set()) - seen)
        assert end in seen, (name, start, end)
for name in ["README.md", "README.fa.md",
             "kicad/ARDUnia SpyScan-l.kicad_sch", "kicad/ARDUnia SpyScan-l.kicad_pro",
             "exports/schematic.svg", "exports/pcb-bottom.svg", "exports/pcb-component-jumpers.svg",
             "exports/3d-front.png", "exports/3d-bottom.png",
             "validation/erc-report.txt", "validation/drc-report.txt", "validation/drc-single-sided-report.txt"]:
    assert (handle / name).is_file() and (handle / name).stat().st_size, name
print("PASS: handle PCB component values, unchanged original pad nets, routed D4 switch, C6, five jumper paths and project files")
