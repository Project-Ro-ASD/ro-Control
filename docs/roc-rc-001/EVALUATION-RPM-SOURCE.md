# RC1 evaluation RPM source correspondence

The [v1.4.0-rc.1 source tag](https://github.com/Project-Ro-ASD/ro-Control/tree/v1.4.0-rc.1)
resolves to `de6fc96e2854f99b5fdca028cc0b7bda1ca81eab`. GitHub's release lookup
for that tag returned 404 on 15 December 2026. The published
[rpm-v1.4.0-rc.1-eval prerelease](https://github.com/Project-Ro-ASD/ro-Control/releases/tag/rpm-v1.4.0-rc.1-eval)
points to the same commit and provides four binary RPMs and `SHA256SUMS`.

## Verified packages

All filenames start with `ro-control-1.4.0-0.1.rc1.`. EVR is
`0:1.4.0-0.1.rc1.fc44` or `0:1.4.0-0.1.rc1.fc45` with an implicit epoch of 0.

| Fedora | Filename suffix | Source RPM suffix | SHA-256 |
| --- | --- | --- | --- |
| 44 | `fc44.aarch64.rpm` | `fc44.src.rpm` | `e23077f81ac559bf0ab7a42764fae5d6e4064cf88bfef424c4b89f131e8033aa` |
| 44 | `fc44.x86_64.rpm` | `fc44.src.rpm` | `da1200597b6801fffd7e1803b32ed5bd135d60237bca485c64e960bc9ae7cac7` |
| 45 | `fc45.aarch64.rpm` | `fc45.src.rpm` | `ea4e79a50d83718c1d6a732d4653160f8df9bae0b79459a2c6f609a2ab12bbbd` |
| 45 | `fc45.x86_64.rpm` | `fc45.src.rpm` | `a4e9a5bf7aa0f31360d1adacd5a70f9306ba8894966ae2868f112cfb09ca2097` |
| 44 | `fc44.src.rpm` | same | `6a1984191af1d8ea65fea021b364c6c9349f49d1b09f8a7eed904bda15bd056b` |
| 45 | `fc45.src.rpm` | same | `e604d82fadab3dbcf892134b1998bc6e80d4f69ebe7de8857a944b428894ff69` |

The release binaries match the Actions bundle byte for byte. Binary headers
identify the SRPM for their Fedora target. Both SRPMs came from the x86_64
jobs and carry identical source payloads. Each contains only
`ro-control-1.4.0.tar.gz` and `ro-control.spec`. The tarball SHA-256 is
`b0628b282be88e2b7b4448c58df243913a55805b15c1bd73857fa6e57de9a0dd`.
The archive entries, file modes, symlinks and file bytes match a Git archive
of the source commit. The spec matches
`packaging/rpm/ro-control.spec` at that commit byte for byte, with SHA-256
`45c49fa7410805713c4e1cfb25c436a59c23dd0260a07f9c278db8727765d292`.
There are no separate RPM patches.

[Actions run 49560639624](https://github.com/Project-Ro-ASD/ro-Control/actions/runs/49560639624)
used workflow commit `1af2c4708488e35903072dddb72383e919173398`. It checked the
source commit explicitly. To rebuild, use the workflow's Fedora 44/45
containers for the corresponding architecture and install the build
dependencies from its build job. The relevant build steps were:

```bash
git checkout --detach de6fc96e2854f99b5fdca028cc0b7bda1ca81eab
TOPDIR="$PWD/rpmbuild"
mkdir -p "$TOPDIR"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
git archive --format=tar.gz --prefix=ro-control-1.4.0/ \
  --output="$TOPDIR/SOURCES/ro-control-1.4.0.tar.gz" HEAD
cp packaging/rpm/ro-control.spec "$TOPDIR/SPECS/"
# Set to 45 when building inside the Fedora 45 target.
FEDORA_RELEASE=44
rpmbuild -ba "$TOPDIR/SPECS/ro-control.spec" \
  --define "_topdir $TOPDIR" --define "upstream_version 1.4.0" \
  --define "dist .fc${FEDORA_RELEASE}"
```

All four build and clean-install jobs succeeded. The six RPM headers declare
`GPL-3.0-or-later` and contain digests. Header inspection found no OpenPGP
signature. The release asset set contains no provenance attestation or SBOM.
Matching hashes establish artifact identity. Build reproduction at byte level
was outside this verification.

## Publication and distribution decision

1. Preserve the two exact SRPMs, the bundle checksum manifest, and the build
   receipt in maintainer-controlled storage. Verified local copies were captured
   before the bundle's 14 January 2027 14:29 UTC expiration. The Actions download
   requires GitHub access and is temporary.
2. With maintainer approval, offer both exact SRPMs at the binary distribution
   point or link from there to an equivalent durable source download without an
   additional charge. Publish the mapping and checksums above. Verify download
   and checksum as an ordinary recipient. A newer SRPM would describe a
   different build.
3. Review the complete Corresponding Source scope with the maintainer, including
   build and installation scripts, interface definitions, third-party source
   and notices, and installation information where applicable. Apply
   [GPLv3 section 6](https://www.gnu.org/licenses/gpl-3.0.html#section6).
   Keep source obtainable for recipients while resolving asset custody and
   durability.
4. Pending physical thermal and timing review, restrict the project's public
   distribution of these control-enabled evaluation binaries. Keep them out of
   production and ensure any distribution decision preserves recipients' GPL
   rights. [Release blockers](KNOWN-ISSUES-AND-RELEASE-BLOCKERS.md)

The four packages contain the full product with authorized control. The
separate read-only preview has its own acceptance gate and is outside the
prerelease bundle. Physical thermal safety (#84), preview safety (#85),
daemon timing (#86), production security (#88), and production packaging (#89)
remain open.
