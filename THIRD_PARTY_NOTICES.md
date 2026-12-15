# Third-party notices and provenance

ro-Control declares `GPL-3.0-or-later` in the project documentation, RPM specs,
desktop entry, and AppStream project metadata. The AppStream metadata itself
declares `CC0-1.0`. The entries below record file-specific evidence and review
items.

## Ro-Theme snapshots

[The snapshot manifest](data/theme/upstream.json) records
[Project-Ro-ASD/Ro-Theme](https://github.com/Project-Ro-ASD/Ro-Theme) at
`6d15eadf96b19afdab6b58ae6e14e372050c08ca` as the source of:

- [data/theme/colors.dark.json](data/theme/colors.dark.json)
- [data/theme/colors.light.json](data/theme/colors.light.json)
- [src/qml/style/RoTokens.qml](src/qml/style/RoTokens.qml)

All three local SHA-256 values match the manifest. The local `RoTokens.qml`
header names Project Ro-ASD and declares `GPL-3.0-or-later`. Preserve this
header and the GPL license text when redistributing the file under that
declaration. The JSON snapshots carry no separate file-level license
declaration. `src/qml/style/Palettes.js` is generated locally from the snapshots
by `tools/sync-theme.py` and inherits their unresolved provenance review.

GitHub returned 404 for the recorded revision's LICENSE lookup. Obtain the
exact revision through the upstream maintainers and compare the original files.
Confirm the upstream license scope, copyright ownership, local differences,
required notices, and compatibility, particularly for the JSON inputs and
their generated derivative.

## Bundled artwork

| Exact paths | Evidence and outstanding review |
| --- | --- |
| `src/qml/assets/navigation/` files `applications-science.svg`, `battery.svg`, `computer.svg`, `configure.svg`, `cpu.svg`, `drive-harddisk.svg`, `media-memory.svg`, `package-x-generic.svg`, `preferences-system.svg`, `sidebar-show.svg`, `system-run.svg`, `system-shutdown.svg`, `system-software-update.svg`, `text-x-log.svg`, `utilities-system-monitor.svg`, `video-display.svg`, `view-dashboard.svg`, `weather-windy.svg` | Local headers name Project Ro-ASD and declare `GPL-3.0-or-later`. Preserve those notices and the GPL text. The local history records introductions in `c3c1b22` and later UI commits. The maintainer should confirm original authorship and any upstream source URL, revision, or adaptations. |
| `src/qml/assets/navigation/office-chart-line.svg`, `src/qml/assets/navigation/view-processes.svg` | Local headers declare `GPL-3.0-or-later`. Copyright holder, original upstream revision, local modifications, and further attribution remain unverified. |
| `src/qml/assets/icon-language.svg`, `src/qml/assets/icon-refresh-light.svg`, `src/qml/assets/icon-refresh.svg`, `src/qml/assets/icon-settings.svg`, `src/qml/assets/icon-theme.svg` | File-specific license, rightsholder, source revision, and derivation remain unverified. Preserve existing artwork pending provenance review. |
| `src/qml/assets/ro-control-logo.svg`, `data/icons/hicolor/scalable/apps/ro-control.svg`, `data/icons/hicolor/scalable/apps/ro-control-symbolic.svg`, `data/icons/hicolor/256x256/apps/ro-control.png` | The first two SVGs are byte-identical. The paths serve QML and desktop packaging. Confirm the original artwork, license and trademark permissions, including derivation of the symbolic and raster artwork. |
| `docs/roc-diag-001/example-report.json`, `docs/roc-diag-001/example-report.md` and tracked PNG, WebP and WebM evidence under `docs/` | Confirm capture ownership, rights to embedded desktop artwork, and diagnostic data origin before reusing the material outside its evidence context. |

## System dependencies and release follow-up

Qt 6, KDE Frameworks and the desktop style, D-Bus, Polkit, systemd, and
Fedora tools are resolved as system dependencies by the
[full RPM spec](packaging/rpm/ro-control.spec) and
[preview spec](packaging/rpm/ro-control-preview.spec). Inspect the actual Fedora
dependency resolution for module-level licenses in the release SBOM.
NVIDIA/RPM Fusion and optional OEM tooling have their own distribution terms.
A runtime integration or fixture does not establish redistribution rights.
The maintainer should resolve file-specific terms above and package required
notices or license texts through the normal release process.
