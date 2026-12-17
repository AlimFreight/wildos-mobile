#!/bin/sh
# Renders the animation for each supported screen width and writes the final
# theme script with every width's geometry; the script picks one at boot.
#   build-theme.sh OUT_DIR WIDTH...   (widths in ascending order)
set -e
here="$(cd "$(dirname "$0")" && pwd)"
out="$1"
shift
mkdir -p "$out"

geometry="$out/geometry.tmp"
: > "$geometry"
count=$#
i=0
for width in "$@"; do
    i=$((i + 1))
    python3 "$here/render-boot.py" "$out/$width" "$width" >/dev/null
    if [ "$i" = 1 ] && [ "$count" -gt 1 ]; then
        echo "if (Window.GetWidth() < $width * 1.2) {" >> "$geometry"
    elif [ "$i" -lt "$count" ]; then
        echo "else if (Window.GetWidth() < $width * 1.2) {" >> "$geometry"
    elif [ "$count" -gt 1 ]; then
        echo "else {" >> "$geometry"
    else
        echo "{" >> "$geometry"
    fi
    {
        echo "    prefix = \"$width/\";"
        sed -e '/^#/d' -e 's/^/    /' "$out/$width/geometry.script"
        echo "}"
    } >> "$geometry"
    rm "$out/$width/geometry.script"
done

sed -e "/#GEOMETRY#/r $geometry" -e '/#GEOMETRY#/d' "$here/../plymouth/wildos.script" > "$out/wildos.script"
rm "$geometry"
cp "$here/../plymouth/wildos.plymouth" "$out/"
