# dist

This is the tooling I use to build and publish the Raven release packages.
https://github.com/agranlund/raven/releases

`make` build the release into the `out/` folder, creates the zip, but does not publish to github.

`make release` same as make but publishes the release to github

`make clean` clean temp and cache folders


It is written for my own development machine and may or may not work anywhere else without adjustments.

Each thing in the release is a small script in `packages/`. The folders in `packages/` only group them; each script says where its files go with `dst()`, where `c:/` maps to `drive_c/` in the output. `release.list` defines which packages are included.

## Contents
|||
|------|----------|
|`build.py`|Packaging script|
|`release.list`|Packages included in the release|
|`packages/`|One script per package|
|`3rdparty/`|Third-party software bundled into the release, kept as the original archives|
|`loose/`|Loose files that will end up in release|
|`release_notes.txt`|Changelog for current release only|
|`release_history.txt`|Changelog shipped with the package (`history.txt`)|

Bundled third-party software keeps their own readme and license.
