# Hardware design review

## Original archived prototype

The KiCad source under hardware/kicad is the original revised prototype design, not a new layout. No net or trace was silently changed. The built sample is a single-sided hand-assembled board with insulated jumpers for front-layer traces and an external D4 switch added after the archive was drawn.

KiCad 10.0.8 CLI generated the [ERC report](../hardware/validation/erc-report.txt) and [DRC report](../hardware/validation/drc-report.txt) in the available local library configuration.

| Check | Result |
|---|---|
| Schematic ERC | 89 messages: 25 errors, 64 warnings |
| PCB DRC | 91 violations, 0 unconnected pads, 0 footprint errors in the reported connectivity subsection |
| Library checks | Unavailable symbol/footprint library links in the local KiCad configuration generate many messages |
| Known design issues | Unused pins without no-connect flags, pins and power not driven in ERC; dimensions on Edge.Cuts, overlapping courtyards, PTH pads under other component courtyards, silkscreen clearance and overlap in DRC |

A physical prototype has been built and tested, but **these are not clean ERC/DRC results**. Review all items, validate footprints, check clearance including the under-socket C4, maintain mechanical space, and reroute/move annotations as necessary before fabricated production use. Verify D4 retrofit wiring against the assembly guide. Original board traces and stored reports are provided for reproducibility; no clean-DRC or manufacturing badge is claimed.

The repository uses a static regression check for recorded component values and key PCB nets. The CI does not suppress KiCad findings or claim a clean CAD design; a full KiCad 10 installation with standard libraries must be used for future ERC/DRC revisions.

## Longitudinal handle layout

The alternate [handle PCB](../hardware/handle/README.md) has its own CAD sources, 3D previews, wiring instructions and ERC/DRC reports. The exact latest supplied hardware is preserved; its one reported GND disconnection is intentional and depends on the fitted Nano module. The +5V via clearance and mechanical findings remain open. The layout has not yet been bench-tested.
