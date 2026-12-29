#!/bin/sh
# Run with: make test

set -eu

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir "$work/sub"
echo same > "$work/one"
echo same > "$work/sub/two"
echo diff > "$work/same-size"
echo unique-file > "$work/unique"
ln "$work/one" "$work/one-hard-link"
ln -s "$work/one" "$work/symlink"
: > "$work/empty-one"
: > "$work/empty-two"

expected="5 bytes each:
  $work/one
  $work/sub/two

5 files scanned, 0.0 MB used by extra copies"

actual=$(./duplicate-finder "$work")
if [ "$actual" != "$expected" ]; then
    printf 'Expected:\n%s\n\nGot:\n%s\n' "$expected" "$actual"
    exit 1
fi
echo "All tests passed"
