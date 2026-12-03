# JAsset (.jasset)

This file type is used by Jafg for its automatic analysis on dependencies. It will find all jassets in the engine paths and clients can use it to quickly and type safely query for it and load said assets. 

The file format specification can be found at `Content/Asset.hexpat`. You may inspect / edit jassets outside of the Jafg editor with xxd or with the mentioned specification in ImHex.

# Update content
Content follows the committed `.lfs` files and every configure syncs it, so a pull that changes content updates it on the next build. See `ContentFiles.md`.

Note, that content is not per build configuration, but project wide. Updating one build dir will affect all other builds too. If you want separate content you will have to use different jafg root dirs.

To discard local changes to content files, or to repair an invalid local state, force an update of all files:
```bash
JAFG_FORCE_CONTENT_UPDATE=1 cmake -B build
```
