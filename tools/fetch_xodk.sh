#!/bin/sh
# Downloads the XODK SDK release the game is built with into third_party/xodk_sdk (not in git), checks its SHA-256 and
# unpacks it. Usage: tools/fetch_xodk.sh VERSION SHA256 DIR [ZIP]  (ZIP: a zip you already have, used instead).
set -e
version=$1
sha=$2
dir=$3
name=xodk_v${version}_linux_x86_64
file=$dir/$name.zip
mkdir -p "$dir"
if [ -n "$4" ]; then
    cp "$4" "$file"
elif [ ! -f "$file" ]; then
    url=https://github.com/kooscode/xodk/releases/download/v$version/$name.zip
    echo "XODK $version: downloading $url" >&2
    curl -fsSL --connect-timeout 20 --max-time 600 -o "$file.part" "$url" && mv "$file.part" "$file" || {
        rm -f "$file.part"
        echo "XODK $version: trying gh release download" >&2
        gh release download "v$version" --repo kooscode/xodk -p "$name.zip" -D "$dir" --clobber
    } || { echo "XODK $version: could not download it; get $name.zip and run make XODK_ZIP=FILE" >&2; exit 1; }
fi
echo "$sha  $file" | sha256sum -c --quiet - >&2 || { rm -f "$file"; echo "XODK $version: the zip's SHA-256 does not match; deleted it" >&2; exit 1; }
rm -rf "${dir:?}/$name"
(cd "$dir" && unzip -q "$name.zip")
echo "XODK $version is in $dir/$name/xodk" >&2
