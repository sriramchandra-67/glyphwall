# Building the next Windows preview

The existing release tags and assets are historical records. Do not move an old
tag to repair a provenance mismatch. For a future preview:

1. Update the version in `CMakeLists.txt` and review version-specific packaging
   documentation in the release commit. Wait for the shared CI workflow on that
   exact commit, then create a new `vMAJOR.MINOR.PATCH` tag at the tested commit.
2. The [Windows candidate workflow](../.github/workflows/windows-release.yml)
   runs on version tags (or by dispatch **at a tag**). It fails on a mismatch
   between the tag, GitHub event commit, checked-out commit, CMake version,
   configured build, or installer product version. It builds both Windows
   presets and runs hosted, non-GPU tests. It does **not** run interactive
   desktop tests or publish a GitHub release.
3. Create a dated [desktop acceptance record](preview-acceptance-record.md). Download the candidate artifact from its Actions run. It contains the
   **unsigned** installer, `SHA256SUMS`, and `provenance.json` with its source
   commit, build run and attempt, compiler package/version, and dependency-lock
   hash. Verify the extracted installer against `SHA256SUMS`.
4. Run [interactive acceptance](windows-acceptance.md) on that **same
   installer**. Record the outcome and tested hardware/OS. If it fails, fix the
   bug and use a new tag; never substitute a different binary under the old one.
5. In GitHub Releases, prepare a preview against the candidate tag. Attach the
   same installer, checksum and provenance files together. Link the exact
   source commit, Actions run and interactive results in the notes. Keep the
   unsigned warning and the OS/monitor limitations next to the download.

The compiler archive and project dependency archives are pinned, but the
hosted Windows image and MSYS2 compiler system dependencies may change.
The build record is evidence of origin, not a promise of byte-identical builds.
