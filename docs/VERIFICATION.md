# PC release verification

## v1.3.0

The published launcher was installed over the previous public version in three
isolated game folders. Stock Battlefield 2 supplied 40 artwork entries, stock
with Special Forces supplied 45, and the full installation with DZB2 supplied
114. The full installation reproduced all 822 reference sounds. Its installed
runtime matched the reference installer in every PE section.

Each installation retained the existing settings and restored the previous
version successfully. The final Windows launcher also passed a UI check for
Main, Setup, Standalone and the existing PC-only notice. These were installer
and runtime comparisons. The final repackaging had no separate headset playtest.

## v1.2.0

The gameplay basis is saved r141, without a native runtime rebuild. Code ID
(.text VirtualSize bytes):
`25bda20576a04f0102262e5044ecaf830e1cc83160f7cb9aa35a7d9c0100b724`.

The distributed runtime has zero-filled game audio and sanitized PDB path metadata.
Setup rebuilds 822 sound resources from the owner's installed archives; code and
runtime sections are checked against r141. Stock-only and DZB2 startup probes,
fresh/upgrade installs, saved settings, separate shortcuts, rollback, optional
loader handling and embedded-resource checks are run in isolated fixtures.
See PACKAGE-VERIFICATION.txt and SHA256SUMS.txt in the release download.

The private r141 gameplay was tested and accepted. The final public package
has no separate headset playtest. No universal FPS claim is made; the prior
release's game/mod/hardware limitations still apply.
