# Arch release package

`metadata.sh` supplies the name, version, license, and runtime dependencies for
the pacman archive assembled by the shared GitHub Actions build workflow.

The workflow stages the installed application, writes `.PKGINFO` using this
metadata, and creates the release `.pkg.tar.zst`. Keep `pkgver` aligned with
`CMakeLists.txt` and reset `pkgrel` to `1` for a new release.

The AUR recipe is maintained separately. When publishing PlasmaSpan there,
use `plasmaspan` for the package and executable, update the source URL and
checksums, and declare the conflict with `wallpaper_splitter`.
