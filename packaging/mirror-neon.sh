#!/usr/bin/env bash
# Copy the AppImage build environment without running it or changing the CI pin.
set -euo pipefail

source_image=invent-registry.kde.org/neon/docker-images/plasma
mirror=ghcr.io/kstorbakken/plasmaspan-neon
digest="${1:-}"

if (( $# > 1 )) || [[ -n "$digest" && ! "$digest" =~ ^sha256:[0-9a-f]{64}$ ]]; then
    echo "Usage: $0 [sha256:<64 lowercase hex digits>]" >&2
    exit 2
fi

if [[ -z "$digest" ]]; then
    digest="$(skopeo inspect --no-creds --no-tags --format '{{.Digest}}' "docker://$source_image:user")"
fi
[[ "$digest" =~ ^sha256:[0-9a-f]{64}$ ]]
source_ref="docker://$source_image@$digest"
platform="$(skopeo inspect --no-creds --no-tags --format '{{.Os}}/{{.Architecture}}' "$source_ref")"
if [[ "$platform" != linux/amd64 ]]; then
    echo "Expected linux/amd64, got $platform" >&2
    exit 1
fi

# Keep a tag per version so later refreshes do not orphan a pinned manifest.
tag="sha256-${digest#sha256:}"
skopeo copy --preserve-digests --src-no-creds "$source_ref" "docker://$mirror:$tag"
actual="$(skopeo inspect --raw "docker://$mirror:$tag" | sha256sum | cut -d' ' -f1)"
if [[ "sha256:$actual" != "$digest" ]]; then
    echo "The mirrored manifest does not match $digest" >&2
    exit 1
fi

echo "Verified $mirror@$digest"
if [[ -n "${GITHUB_STEP_SUMMARY:-}" ]]; then
    printf 'Verified `%s@%s`\n' "$mirror" "$digest" >> "$GITHUB_STEP_SUMMARY"
fi
