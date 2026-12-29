#!/bin/sh
set -eu

source_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
output=$1
classes=$(mktemp -d)
trap 'rm -rf "$classes"' EXIT

"${JAVAC:-javac}" --release 25 -d "$classes" "$source_dir/src/net/mcnx/Preload.java"
"${JAR:-jar}" --create --file "$output.tmp" -C "$classes" net
mv "$output.tmp" "$output"
