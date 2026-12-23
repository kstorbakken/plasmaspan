# PlasmaSpan

C++20, Qt 6 Widgets and KDE Frameworks 6 for Plasma 6 on Wayland.
See [DEVELOPMENT.md](DEVELOPMENT.md) for setup, packaging and the AppImage mirror.

## Development

- Check `git status -sb` and preserve unrelated changes. Use a focused branch
  from `main`, including when moving uncommitted work off `main`.
- Add regression tests and update the relevant [guide](docs/) when behavior
  changes. Check UI layouts at default and maximized sizes.
- Group related changes into logical commits. Target PRs at `main`, summarize
  changes and tests, and check CI. The maintainer normally merges on GitHub.

## Local testing

Refresh `./build/plasmaspan` in place for desktop testing. Reuse the existing
build directory and generator. For a fresh build, add `-G Ninja`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

Use temporary test data. Report test results and any checks that need a real
Plasma session. The maintainer runs the shared binary on the host.

## Releases

Handle preparation, publication and AUR updates separately unless requested together.

1. **Prepare** a [release PR](DEVELOPMENT.md#preparing-a-release) from
   `release/<version>` based on updated `main`. Review changes since the last
   tag, update CMake, Arch and AppStream metadata, and verify all four CI packages.
2. **Publish** after merge by tagging the verified merge or squash commit on
   `origin/main` with an annotated `v<version>` tag. Push only that tag.
   Monitor [Release packages](.github/workflows/packages.yml) and verify the
   Debian, RPM, Arch and AppImage downloads.
3. **Release notes** should cover user-visible changes, fixes and upgrade steps
   since the previous tag. Link to the tagged guides and full changelog.

## AUR

Use the separate Git checkout at `packages/plasmaspan-aur/`. Sync `master`,
update `PKGBUILD` with the release archive checksum and reset `pkgrel=1` for
a new `pkgver`. Regenerate `.SRCINFO` with `makepkg --printsrcinfo > .SRCINFO`.
Run `makepkg --verifysource` and `makepkg --cleanbuild`, then verify the packaged
binary's version. Commit both files, push `master` and check the
[public listing](https://aur.archlinux.org/packages/plasmaspan).
