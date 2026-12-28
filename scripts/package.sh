#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$root/build-deb"
jobs="${DNOTE_JOBS:-6}"

version="$(sed -n 's/^[[:space:]]*project(DNote[[:space:]]\+VERSION[[:space:]]\+\([^ )]\+\).*/\1/p' "$root/CMakeLists.txt" | head -n 1)"
if [[ -z "$version" ]]; then
    echo "failed to parse DNote version from CMakeLists.txt" >&2
    exit 1
fi
arch="$(dpkg --print-architecture)"

cmake -S "$root" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$build_dir" --parallel "$jobs"

ctest --test-dir "$build_dir" --output-on-failure
if ! smoke="$(QT_QPA_PLATFORM=offscreen "$build_dir/DNote" --smoke-test 2>/dev/null)"; then
    echo "build smoke test failed: $smoke" >&2
    exit 1
fi
if [[ "$smoke" != *"SMOKE OK"* ]]; then
    echo "unexpected build smoke output: $smoke" >&2
    exit 1
fi
echo "$smoke"
desktop-file-validate "$root/data/dnote.desktop"

cmake --build "$build_dir" --target package

package="$build_dir/dnote_${version}_${arch}.deb"
if [[ ! -f "$package" ]]; then
    echo "package not found: $package" >&2
    exit 1
fi

check_dir="$(mktemp -d "${TMPDIR:-/tmp}/dnote-package-check.XXXXXX")"
trap 'rm -rf "$check_dir"' EXIT
dpkg-deb -x "$package" "$check_dir"

package_listing="$(dpkg-deb -c "$package")"
if grep -Eq 'usr/bin/(dnote-qml-probe|tst_)' <<<"$package_listing"; then
    echo "package unexpectedly contains test/probe binaries" >&2
    grep -E 'usr/bin/(dnote-qml-probe|tst_)' <<<"$package_listing" >&2
    exit 1
fi

# Guard the source resource manifest and the packaged binary against removed
# optional/test resources. rcc stores resource tree paths as UTF-16LE, so the
# binary check must use `strings -el` (plain grep on the ELF is not reliable).
if ! command -v strings >/dev/null 2>&1; then
    echo "strings (binutils) is required for package resource checks" >&2
    exit 1
fi
removed_resources=(
    "icons/ui/file-markdown.svg"
    "icons/lucide/align-center.svg"
    "icons/lucide/align-left.svg"
    "icons/lucide/align-right.svg"
    "icons/lucide/archive.svg"
    "icons/lucide/check.svg"
    "icons/lucide/cloud.svg"
    "icons/lucide/database.svg"
    "icons/lucide/file-down.svg"
    "icons/lucide/file-up.svg"
    "icons/lucide/folder-open.svg"
    "icons/lucide/grip.svg"
    "icons/lucide/highlighter.svg"
    "icons/lucide/keyboard.svg"
    "icons/lucide/list-ordered.svg"
    "icons/lucide/power.svg"
    "icons/lucide/rotate-ccw.svg"
    "icons/lucide/settings-2.svg"
    "icons/lucide/sparkles.svg"
    "icons/lucide/table-2.svg"
    "icons/lucide/trash-2.svg"
    "icons/lucide/x.svg"
)
for removed in "${removed_resources[@]}"; do
    if grep -Fq "$removed" "$root/resources/dnote.qrc"; then
        echo "resources/dnote.qrc still references removed resource: $removed" >&2
        exit 1
    fi
done
strings -el "$check_dir/usr/bin/DNote" > "$check_dir/dnote-utf16.strings"
strings "$check_dir/usr/bin/DNote" > "$check_dir/dnote-plain.strings"
for removed in "${removed_resources[@]}"; do
    leaf="${removed##*/}"
    leaf_pattern="${leaf//./\\.}"
    if grep -Eq "(^|[^A-Za-z0-9_-])${leaf_pattern}($|[^A-Za-z0-9_.-])" \
        "$check_dir/dnote-utf16.strings"; then
        echo "packaged DNote binary still contains removed resource: $removed" >&2
        exit 1
    fi
done
if grep -Fq "ProbeWindow.qml" "$check_dir/dnote-plain.strings" \
    || grep -Fq "ProbeWindow.qml" "$check_dir/dnote-utf16.strings"; then
    echo "packaged DNote binary still contains probe QML: ProbeWindow.qml" >&2
    exit 1
fi

actual_version="$(QT_QPA_PLATFORM=offscreen "$check_dir/usr/bin/DNote" --version 2>/dev/null | tail -n 1)"
expected_version="DNote $version"
if [[ "$actual_version" != "$expected_version" ]]; then
    echo "version mismatch: expected '$expected_version', got '$actual_version'" >&2
    exit 1
fi
echo "$actual_version"

if ! package_smoke="$(QT_QPA_PLATFORM=offscreen "$check_dir/usr/bin/DNote" --smoke-test 2>/dev/null)"; then
    echo "package smoke test failed: $package_smoke" >&2
    exit 1
fi
if [[ "$package_smoke" != *"SMOKE OK"* ]]; then
    echo "unexpected package smoke output: $package_smoke" >&2
    exit 1
fi
echo "$package_smoke"
desktop-file-validate "$check_dir/usr/share/applications/dnote.desktop"

echo "package: $package"
ls -l "$package"
sha="$(sha256sum "$package" | awk '{print $1}')"
echo "$sha  $package"

dist_dir="$root/dist"
mkdir -p "$dist_dir"
manifest="$dist_dir/dnote_${version}_${arch}-update.json"
release_notes_file="${DNOTE_RELEASE_NOTES_FILE:-}"
notes_json='""'
if [[ -n "$release_notes_file" && -f "$release_notes_file" ]]; then
    if command -v python3 >/dev/null 2>&1; then
        notes_json="$(python3 -c 'import json,sys; print(json.dumps(open(sys.argv[1], encoding="utf-8").read().strip()))' "$release_notes_file")"
    fi
fi
package_size="$(stat -c %s "$package")"
published_at="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
cat > "$manifest" <<EOF
{
  "version": "$version",
  "channel": "${DNOTE_UPDATE_CHANNEL:-stable}",
  "platform": "linux",
  "arch": "$arch",
  "publishedAt": "$published_at",
  "mandatory": false,
  "package": {
    "url": "https://8.141.113.19/downloads/$(basename "$package")",
    "size": $package_size,
    "sha256": "$sha"
  },
  "releaseNotes": $notes_json
}
EOF
echo "update manifest: $manifest"
