# dist

This is the tooling I use to build and publish the Raven release packages.
https://github.com/agranlund/raven/releases
It is written for my own dev machine, may or may not work anywhere else without adjustments.

`make` build the release into the `out/` folder, creates the zip, but does not publish to github.
`make release` same as make but publishes the release to github
`make clean` clean temp and cache folders
`make nobuild` (debug option) does not rebuild anything from source

