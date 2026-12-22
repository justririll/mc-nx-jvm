#!/bin/sh
set -eu

source_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
output=$1
classes=$(mktemp -d)
trap 'rm -rf "$classes"' EXIT
version=3.4.1
classpath=
for module in lwjgl lwjgl-glfw lwjgl-opengl lwjgl-openal; do
    path="$module/$version/$module-$version.jar"
    if [ -n "${LWJGL_JAVA_DIR:-}" ]; then
        dependency="$LWJGL_JAVA_DIR/$path"
    else
        dependency="legacy-deps/$path"
        if [ ! -s "$dependency" ]; then
            mkdir -p "$(dirname -- "$dependency")"
            curl --fail --silent --show-error --location \
                "https://libraries.minecraft.net/org/lwjgl/$path" --output "$dependency.part"
            mv "$dependency.part" "$dependency"
        fi
    fi
    classpath="${classpath:+$classpath:}$dependency"
done
find "$source_dir/src" -name '*.java' -print > "$classes/sources"
"${JAVAC:-javac}" --release 25 -classpath "$classpath" -d "$classes" @"$classes/sources"
"${JAR:-jar}" --create --file "$output.tmp" -C "$classes" net -C "$classes" org
mv "$output.tmp" "$output"
