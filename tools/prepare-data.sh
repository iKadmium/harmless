#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Additional permission under GPLv3 section 7: see LICENSING.md

# prepare-data.sh: copy the game data HARMless needs out of the retail disc
# images into a folder laid out like an installed game.
#
#   tools/prepare-data.sh nolf1 <folder with the .iso files> [output]
#   tools/prepare-data.sh nolf2 <folder with the .iso files> [output]
#   tools/prepare-data.sh check <output> <retail-files.txt>
#
# The output defaults to <folder>/install. Discs are recognised by their
# contents, whatever the images are called.
#
# Copies archives (.rez), movies (.bik) and plain-text configuration. Leaves
# out the retail executables, DLLs and sound plugins: the port never loads
# them.
#
# check compares a prepared folder against a retail-files.txt from the
# nolffan projects (references/nolfsrc or references/nolf2src, at
# build/retail-files.txt): size and SHA-256 of every file it lists.
#
# Needs 7z and unshield, both in the dev container.

set -eu

die() {
    echo "prepare-data: $*" >&2
    exit 1
}

need() {
    command -v "$1" >/dev/null 2>&1 || die "needs $1 (use the dev container)"
}

# find_disc <folder> <path in image>: print the image holding that path.
find_disc() {
    for iso in "$1"/*.iso "$1"/*.ISO; do
        [ -f "$iso" ] || continue
        if 7z l -ba -slt "$iso" 2>/dev/null | grep -qix "Path = $2"; then
            echo "$iso"
            return 0
        fi
    done
    return 1
}

# extract <image> <output folder> <pattern>...: 7-Zip, case-insensitive,
# without the image's folders.
extract() {
    iso=$1
    dest=$2
    shift 2
    mkdir -p "$dest"
    7z e -y -ssc- -o"$dest" "$iso" "$@" >/dev/null || die "could not read $iso"
}

prepare_nolf1() {
    src=$1
    out=$2
    d1=$(find_disc "$src" Data/NOLFGOTY.REZ) || die "no NOLF1 GOTY disc 1 image in $src"
    d2=$(find_disc "$src" Data/NOLF.REZ) || die "no NOLF1 GOTY disc 2 image in $src"
    echo "disc 1: $d1"
    echo "disc 2: $d2"

    extract "$d1" "$out" 'Data/*.rez'
    extract "$d2" "$out" 'Data/*.rez' 'Game/*.cfg' 'Game/startup.txt'
    extract "$d2" "$out/Movies" 'Movies/*.bik'
}

prepare_nolf2() {
    src=$1
    out=$2
    d1=$(find_disc "$src" DATA1.HDR) || die "no NOLF2 disc 1 image in $src"
    d2=$(find_disc "$src" data3.cab) || die "no NOLF2 disc 2 image in $src"
    echo "disc 1: $d1"
    echo "disc 2: $d2"

    mkdir -p "$out"
    tmp=$(mktemp -d "$out/.prepare.XXXXXX")
    trap 'rm -rf "$tmp"' EXIT INT TERM

    # GAME.REZ is a plain file; the rest are in InstallShield 6 cabinets
    # split across both discs, which unshield needs side by side.
    extract "$d1" "$out" DATA/GAME.REZ
    echo "unpacking the installer cabinets (about 2 GB)..."
    extract "$d1" "$tmp/cab" DATA1.HDR DATA1.CAB DATA2.CAB
    extract "$d2" "$tmp/cab" data3.cab
    cab=$(find "$tmp/cab" -iname data1.cab | head -n 1)
    for group in "Resources" "Program Files"; do
        unshield -g "$group" -d "$tmp/files" x "$cab" >/dev/null ||
            die "unshield could not unpack the $group group"
    done
    rm -rf "$tmp/cab"

    find "$tmp/files" -type f -iname '*.rez' -exec mv {} "$out/" \;
    program=$(find "$tmp/files" -mindepth 1 -maxdepth 1 -type d -iname 'program*files' | head -n 1)
    [ -n "$program" ] || die "the installer cabinets had no program files"
    mkdir -p "$out/Movies" "$out/Profiles"
    mv "$program"/Movies/*.bik "$out/Movies/"
    mv "$program"/Profiles/* "$out/Profiles/"
    mv "$program/autoexec.cfg" "$out/"

    # The English 1.3 update: a self-extracting archive of an InstallShield
    # setup whose PatchEN group holds the new archive and configuration.
    update=$(find "$src" -maxdepth 1 -type f -iname 'nolf2-update_1x3.exe' | head -n 1)
    if [ -n "$update" ]; then
        echo "update: $update"
        7z x -y -o"$tmp/update" "$update" >/dev/null || die "could not read $update"
        ucab=$(find "$tmp/update" -ipath '*disk1/data1.cab' | head -n 1)
        [ -n "$ucab" ] || die "$update holds no installer cabinet"
        unshield -g PatchEN -d "$tmp/patch" x "$ucab" >/dev/null ||
            die "unshield could not unpack the update"
        patch=$(find "$tmp/patch" -mindepth 1 -maxdepth 1 -type d | head -n 1)
        mv "$patch/Update_v1x3.rez" "$patch/autoexec.cfg" "$out/"
        mv "$patch/Profiles/Default.prf" "$out/Profiles/"
    else
        echo "note: no nolf2-update_1x3.exe in $src, so the 1.3 update is not applied."
        echo "      Put the English 1.3 update there and run this again."
    fi
}

check() {
    dir=$1
    list=$2
    [ -d "$dir" ] || die "no folder $dir"
    [ -f "$list" ] || die "no file $list"
    sums=$(mktemp)
    trap 'rm -f "$sums"' EXIT INT TERM
    (cd "$dir" && find . -type f ! -path './.prepare.*' | sed 's|^\./||' | sort |
        while IFS= read -r f; do
            printf '%s\t%s\t%s\n' "$(sha256sum "$f" | cut -d' ' -f1)" \
                "$(wc -c <"$f" | tr -d ' ')" "$f"
        done) >"$sums"

    # Report every prepared file, and the listed data files not prepared.
    awk -F'\t' '
        NR == FNR { if ($1 == "F") { want[tolower($2)] = $4; size[tolower($2)] = $3; path[tolower($2)] = $2 } next }
        {
            k = tolower($3)
            if (!(k in want)) { print "extra    " $3; extra++ }
            else if (want[k] == $1 && size[k] == $2) { print "ok       " $3; ok++ }
            else { print "MISMATCH " $3; bad++ }
            seen[k] = 1
        }
        END {
            # Only what the port uses: not readmes or Sierra'"'"'s updater.
            for (k in want) {
                if (!(k in seen) && k ~ /\.(rez|bik|cfg|prf)$/ && k !~ /^sierra/) { print "missing  " path[k]; missing++ }
            }
            printf "%d ok, %d mismatched, %d missing, %d not in the list\n", ok, bad, missing, extra
            exit (bad > 0)
        }' "$list" "$sums"
}

[ $# -ge 2 ] || die "usage: prepare-data.sh nolf1|nolf2 <folder with .iso files> [output] | check <output> <retail-files.txt>"

case $1 in
nolf1 | nolf2)
    need 7z
    [ "$1" = nolf2 ] && need unshield
    src=$2
    out=${3:-$src/install}
    [ -d "$src" ] || die "no folder $src"
    "prepare_$1" "$src" "$out"
    echo "prepared $1 in $out"
    ;;
check)
    [ $# -eq 3 ] || die "usage: prepare-data.sh check <output> <retail-files.txt>"
    check "$2" "$3"
    ;;
*)
    die "unknown command $1"
    ;;
esac
