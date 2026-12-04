#!/bin/bash
# Copyright mzoesch. All rights reserved.
#
# Publishing side of the content lfs. See Documentation/ContentFiles.md.
#
#   status <content-dir>         Lists entries whose local file differs from its hash in <content-dir>/.lfs.
#   track  <content-dir>         Writes the sha256 of every listed local file into <content-dir>/.lfs.
#   push   <content-dir> <dest>  Uploads the object of every entry to <dest>, which is any rsync destination that
#                                the server serves as <content-server>/objects/; e.g.
#                                user@host:/srv/http/get-jafg-content/objects/
#                                Objects never change, so ones that already exist are skipped.
#   prune  <content-dir> <dest> <since> [--apply]
#                                Deletes the objects in <dest> that neither the working tree's .lfs, HEAD, nor any
#                                commit on any branch since <since> (a git date, e.g. "3 months ago") references.
#                                Without --apply it only lists what it would delete. Only files named like an object
#                                are ever deleted. Run it from an up-to-date clone, and give every content dir its
#                                own <dest>: objects referenced by another content dir's .lfs would be deleted.
#
# A typical update of an asset:
#   Programs/Lfs.sh track Content
#   Programs/Lfs.sh push  Content user@host:/srv/http/get-jafg-content/objects/
#   git commit Content/.lfs

set -eo pipefail

usage()
{
    echo "Usage: $0 status <content-dir>"
    echo "       $0 track  <content-dir>"
    echo "       $0 push   <content-dir> <rsync-dest>"
    echo "       $0 prune  <content-dir> <rsync-dest> <since> [--apply]"
    exit 1
}

die()
{
    echo "$*" >&2
    exit 1
}

# Parses one .lfs line into ENTRY_HASH (empty when the entry has none yet) and ENTRY_PATH. Returns 1 for empty lines
# and comments.
parse_line()
{
    local line="${1%$'\r'}"
    ENTRY_HASH=""
    ENTRY_PATH="$line"
    [[ "$line" =~ ^[[:space:]]*(#.*)?$ ]] && return 1
    if [[ "$line" =~ ^([0-9a-f]+)[[:space:]]+(.+)$ ]]; then
        ENTRY_HASH="${BASH_REMATCH[1]}"
        ENTRY_PATH="${BASH_REMATCH[2]}"
        [[ "$ENTRY_HASH" =~ ^[0-9a-f]{64}$ ]] || die "$LFS: Invalid sha256 in line [$line]."
    fi
    if [[ ! "$ENTRY_PATH" =~ ^[A-Za-z0-9/.,_-]+$ || "$ENTRY_PATH" == /* || "$ENTRY_PATH" =~ (^|/)\.\.(/|$) ]]; then
        die "$LFS: Invalid line [$line]. Paths are relative to the content dir, may not contain [..] and must fully match [A-Za-z0-9/.,_-]+."
    fi
    return 0
}

hash_of()
{
    sha256sum "$1" | cut -d' ' -f1
}

cmd_status()
{
    local line actual dirty=0
    while IFS= read -r line || [ -n "$line" ]; do
        parse_line "$line" || continue
        if [ ! -f "$DIR/$ENTRY_PATH" ]; then
            echo "missing   $ENTRY_PATH"
            dirty=1
        elif [ -z "$ENTRY_HASH" ]; then
            echo "unhashed  $ENTRY_PATH"
            dirty=1
        else
            actual="$(hash_of "$DIR/$ENTRY_PATH")"
            if [ "$actual" != "$ENTRY_HASH" ]; then
                echo "modified  $ENTRY_PATH"
                dirty=1
            fi
        fi
    done < "$LFS"
    [ "$dirty" -eq 0 ] && echo "$LFS: Every entry matches its local file."
    return 0
}

# Rewrites .lfs with fresh hashes and its entries sorted by path in byte order, so the file is the same on every
# machine. Comments before the first entry stay on top; any other comment moves with the entry below it. Empty lines
# between entries and repeated paths are dropped.
cmd_track()
{
    local line hash changed=0 tmp header="" pending="" seen_entry=0
    local -a records=()
    tmp="$(mktemp)"
    trap 'rm -f "$tmp"' EXIT
    while IFS= read -r line || [ -n "$line" ]; do
        line="${line%$'\r'}"
        if ! parse_line "$line"; then
            if [ "$seen_entry" -eq 0 ]; then
                header+="$line"$'\n'
            elif [[ "$line" =~ ^[[:space:]]*# ]]; then
                pending+="$line"$'\n'
            fi
            continue
        fi
        seen_entry=1
        if [ ! -f "$DIR/$ENTRY_PATH" ]; then
            [ -n "$ENTRY_HASH" ] || die "$DIR/$ENTRY_PATH: No such file."
            echo "$DIR/$ENTRY_PATH: No such file; keeping its hash." >&2
            hash="$ENTRY_HASH"
        else
            hash="$(hash_of "$DIR/$ENTRY_PATH")"
            if [ "$hash" != "$ENTRY_HASH" ]; then
                echo "updated   $ENTRY_PATH" >&2
                changed=$((changed + 1))
            fi
        fi
        # <path> TAB <comments above the entry><entry>
        records+=("$ENTRY_PATH"$'\t'"$pending$hash  $ENTRY_PATH"$'\n')
        pending=""
    done < "$LFS"
    {
        printf '%s' "$header"
        if [ "${#records[@]}" -gt 0 ]; then
            printf '%s\0' "${records[@]}" \
                | LC_ALL=C sort -z -s -u -t $'\t' -k1,1 \
                | sed -z 's/^[^\t]*\t//' \
                | tr -d '\0'
        fi
        # Comments after the last entry.
        printf '%s' "$pending"
    } > "$tmp"
    # Rewrite in place to keep the file's permissions.
    cat "$tmp" > "$LFS"
    echo "$LFS: $changed hashes updated; entries sorted by path."
}

cmd_push()
{
    local dest="$1" line actual staging
    [ -n "$dest" ] || usage
    staging="$(mktemp -d)"
    trap 'rm -rf "$staging"' EXIT
    while IFS= read -r line || [ -n "$line" ]; do
        parse_line "$line" || continue
        [ -n "$ENTRY_HASH" ] || die "$ENTRY_PATH: Has no hash. Run: $0 track $DIR"
        [ -f "$DIR/$ENTRY_PATH" ] || die "$DIR/$ENTRY_PATH: No such file."
        actual="$(hash_of "$DIR/$ENTRY_PATH")"
        [ "$actual" == "$ENTRY_HASH" ] || die "$DIR/$ENTRY_PATH: Differs from $LFS. Run: $0 track $DIR"
        ln -sf "$(realpath "$DIR/$ENTRY_PATH")" "$staging/$ENTRY_HASH"
    done < "$LFS"
    # No --partial or --inplace: an interrupted upload must never leave a truncated file under an object's name,
    # because --ignore-existing would then skip it forever.
    rsync -rtLv --progress --ignore-existing --chmod=D755,F644 "$staging/" "$dest"
}

cmd_prune()
{
    local dest="$1" since="$2" apply="$3" prefix keep staging count hash object_pattern
    prefix="$(git -C "$DIR" rev-parse --show-prefix)" || die "$DIR: Not inside a git repository."
    keep="$(mktemp)"
    staging="$(mktemp -d)"
    trap 'rm -rf "$keep" "$staging"' EXIT

    {
        cat "$LFS"
        git -C "$DIR" cat-file blob "HEAD:${prefix}.lfs" 2>/dev/null || true
        # The .lfs file of every commit on any branch since <since>; most commits share the same few blobs.
        git -C "$DIR" rev-list --since="$since" --branches --remotes \
            | sed "s|\$|:${prefix}.lfs|" \
            | git -C "$DIR" cat-file --batch-check='%(objectname) %(objecttype)' \
            | awk '$2 == "blob" { print $1 }' \
            | sort -u \
            | while read -r blob; do git -C "$DIR" cat-file blob "$blob"; done
    } | sed -nE 's/^([0-9a-f]{64})[[:space:]]+.*$/\1/p' | sort -u > "$keep"

    count="$(wc -l < "$keep")"
    [ "$count" -gt 0 ] || die "No object is referenced; refusing to prune everything."
    echo "Keeping the $count objects referenced since [$since]."

    # Placeholders named like the objects to keep. --existing with --ignore-existing transfers nothing, so rsync only
    # deletes; the filter limits that to files named like an object.
    while read -r hash; do
        : > "$staging/$hash"
    done < "$keep"
    object_pattern="$(printf '[0-9a-f]%.0s' $(seq 64))"
    local flags=(-rv --delete --existing --ignore-existing --include="/$object_pattern" --exclude='*')
    if [ "$apply" != "--apply" ]; then
        flags+=(--dry-run)
        echo "Dry run; nothing is deleted. Append --apply to delete."
    fi
    rsync "${flags[@]}" "$staging/" "$dest"
}

[ "$#" -ge 2 ] || usage
CMD="$1"
DIR="${2%/}"
LFS="$DIR/.lfs"
[ -d "$DIR" ] || die "$DIR: No such directory."
[ -f "$LFS" ] || die "$LFS: No such file."

case "$CMD" in
    status) [ "$#" -eq 2 ] || usage; cmd_status ;;
    track)  [ "$#" -eq 2 ] || usage; cmd_track ;;
    push)   [ "$#" -eq 3 ] || usage; cmd_push "$3" ;;
    prune)  [ "$#" -eq 4 ] || [ "$#" -eq 5 ] || usage; cmd_prune "$3" "$4" "$5" ;;
    *)      usage ;;
esac
