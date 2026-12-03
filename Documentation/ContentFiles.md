# lfs
Jafg has a simple solution to handle large files in Git repositories.

Large content files are not committed. A plugin's Content dir instead commits a `.lfs` file that lists every large file with its sha256:
```
# Comments and empty lines are allowed.
bda1eef47e826447314e390fd686d3a55775a5825feab12f8d790653c28e1b75  Models/Simple-SpaceShip.glb
```
This is the `sha256sum` format, so `grep -v '^#' .lfs | sha256sum -c` verifies a content dir by hand. Each path is relative to the Content dir and must fully match `^[a-zA-Z0-9/.,_-]+$`.

The content server stores each file once under its hash, at `<server>/objects/<sha256>`. Objects never change. That means:
- A commit pins the exact content it was made with. Checking out an older commit and configuring gives you that commit's content.
- No remote manifest, and no copy of the content per version, is needed.
- The server is any static file server; see `Programs/SetupContentServer.sh`.

## Getting content
Every CMake configure syncs the content dirs: missing files and files that differ from `.lfs` are downloaded, and each download is checked against its hash. A pull or checkout that changes a `.lfs` file reruns the configure step on the next build.

The sync remembers the size and mtime each file had when it last saw it, in `<Content>/.lfs.state` (git-ignored). A file whose size and mtime still match is not read again. A configure with up-to-date content therefore only stats each file and makes no network request.

A local file that differs from `.lfs` is replaced when the sync downloaded its current content itself, or when that content is still on the server. Either way nothing is lost. Any other local change (an asset you are editing, or one you tracked but did not push yet) is kept, and the configure warns about it.

If the server does not deliver an object (pruned, not pushed yet, or the server is unreachable):
- If a local version of the file exists, it is kept, the configure warns, and the build goes on with that version. Checking out a commit older than what the server keeps therefore still builds, with the newer content you already have.
- If there is no local version, the configure fails. Skip the sync with `-DJAFG_SKIP_CONTENT_INITIALIZATION=ON` (`-DJGC_SKIP_CONTENT_INITIALIZATION=ON` for Jgc) to build anyway.
- A download whose content does not match its hash always fails the configure.

- `JAFG_FORCE_CONTENT_UPDATE=1 cmake ...` rehashes every file instead of trusting `.lfs.state`, and replaces every file that differs from `.lfs`. This discards local changes.
- `-DJAFG_SKIP_CONTENT_INITIALIZATION=ON` (`-DJGC_SKIP_CONTENT_INITIALIZATION=ON` for Jgc) skips the sync.

## Changing content
```bash
# 1. Add a new file's path to Content/.lfs (a line without a hash), or edit a listed file.
# 2. Write the new hashes into .lfs.
Programs/Lfs.sh track Content
# 3. Upload the objects. <dest> is any rsync destination the server serves as <server>/objects/.
#    Objects that are already there are skipped.
Programs/Lfs.sh push Content user@host:/path/to/content/root/objects/
# 4. Commit the .lfs file.
git commit Content/.lfs
```
`Programs/Lfs.sh status Content` lists the entries whose local file differs from `.lfs`.

## Pruning the server
Every version of every file stays on the server until it is pruned. Prune by commit age, not by upload date, so that a file unchanged for a year is not deleted while the latest commit still uses it:
```bash
# Lists what would be deleted.
Programs/Lfs.sh prune Content user@host:/path/to/content/root/objects/ "3 months ago"
# Deletes it.
Programs/Lfs.sh prune Content user@host:/path/to/content/root/objects/ "3 months ago" --apply
```
This keeps every object that the working tree's `.lfs`, HEAD, or any commit on any branch since that date references, and deletes the rest. Only files named like an object (64 hex digits) are ever deleted, so a wrong destination cannot delete anything else.
- Run it from an up-to-date clone. Objects that only another clone's uncommitted `.lfs` references would be deleted.
- Give every content dir its own objects dir. Pruning one content dir deletes the objects that only another content dir's `.lfs` references.
- Commits older than the date then build with the newer local content, or not at all on a fresh clone; see above.
## Adding content to a plugin
Declare a `.lfs` file in the Content dir of your plugin and let your plugin's cmake script sync it:
```cmake
include_guard(_guard)
if(_guard)
    # <...>

    set(MY_PLUGIN_CONTENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Content" CACHE STRING "Content directory of MY_PLUGIN.")
    set(MY_PLUGIN_CONTENT_SERVER "https://myserver.com/my-plugin-content" CACHE STRING "Remote content server for MY_PLUGIN. Serves <url>/objects/<sha256>.")
    HandleContentDependencies(
        "${MY_PLUGIN_CONTENT_DIR}"
        "${MY_PLUGIN_CONTENT_SERVER}"
        )
endif()
```
