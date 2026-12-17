#!/bin/sh
# Writes the Wild.Ui qmldir for every .qml file in a directory, so a new
# component only needs its file. Files that start with "pragma Singleton"
# are declared as singletons.
#   gen-qmldir.sh DIR
set -e
dir="$1"
{
    echo "module Wild.Ui"
    for f in "$dir"/*.qml; do
        n=$(basename "$f" .qml)
        if grep -q '^pragma Singleton' "$f"; then
            echo "singleton $n 1.0 $n.qml"
        else
            echo "$n 1.0 $n.qml"
        fi
    done
} > "$dir/qmldir"
