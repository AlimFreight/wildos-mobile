#!/usr/bin/env bash
# Static checks over everything we write: shell, YAML, and the house style rules.
set -euo pipefail
cd "$(dirname "$0")/../.."

# The repo is bind-mounted into the container under another uid, which git
# would otherwise refuse to read.
files() { git -c safe.directory='*' ls-files -co --exclude-standard "$@"; }

fail=0

echo "-- shellcheck"
mapfile -t scripts < <(files '*.sh')
if [ ${#scripts[@]} -gt 0 ]; then
    shellcheck -x "${scripts[@]}" || fail=1
fi

echo "-- yamllint"
# debos recipes are Go templates, so they are only valid YAML once rendered;
# lint the plain YAML files strictly and skip the templated recipes.
mapfile -t yamls < <(files '*.yml' '*.yaml' | grep -v -e '^image/' -e '^devices/' || true)
if [ ${#yamls[@]} -gt 0 ]; then
    yamllint -c ci/yamllint.yml "${yamls[@]}" || fail=1
fi

echo "-- house style"
mapfile -t all < <(files)
dash_hits="$(grep -nIP '\x{2013}|\x{2014}' "${all[@]}" || true)"
if [ -n "$dash_hits" ]; then
    echo "em or en dash found:"; echo "$dash_hits"; fail=1
fi
# Banned names are base64 encoded so this check does not match itself.
banned="$(printf '%s' 'Q2xhdWRl' | base64 -d)"
name_hits="$(grep -nIi "$banned" "${all[@]}" || true)"
if [ -n "$name_hits" ]; then
    echo "banned name found:"; echo "$name_hits"; fail=1
fi

if [ "$fail" = 0 ]; then echo "lint: ok"; else echo "lint: failed"; fi
exit "$fail"
