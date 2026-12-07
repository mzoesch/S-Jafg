"""
Export the collections of a .blend file to glTF for the engine: one file per collection, next to the .blend file.

    <folder of the .blend>/<Collection>.glb             (glTF Binary)
    <folder of the .blend>/<Collection>.gltf + .bin     (glTF Separate, readable JSON)

Usage
-----
- In Blender: open this file in the Text Editor and press Run Script (Alt+P). A dialog asks for the format and lists
  the files it is going to write. Run Script again to export again.
- Headless:
      blender -b Ship.blend --python-exit-code 1 -P ExportCollections.py -- [--format glb|gltf] [--output-dir DIR]

What is exported
----------------
- Every collection directly below the Scene Collection becomes one file, named like the collection. Collections
  nested in it are part of that file.
- Objects directly in the Scene Collection (lights, collection instances of references, ...) are not exported.
- Nothing whose name starts with "_" is exported: no such collection, nothing in it, no such object and none of the
  objects below it (its children, grandchildren, ...).
- Everything else is exported, also when it is hidden, disabled in the viewport, or its collection is excluded from
  the view layer. The script enables what it needs for the export and restores it afterwards.

How it is exported
------------------
- +Y up. Modifiers applied as the viewport shows them (viewport levels of Subdivision, modifiers disabled in the
  viewport are not applied). UVs, normals and tangents.
- Materials as placeholders: no glTF materials, but one primitive per used material slot, in slot order. Material
  slots are how parts of a mesh are marked (glass, hull, ...): the custom property "materials" of each mesh lists the
  names of the materials of its primitives, which the engine reads (LStaticMesh::HostPrimitive::MaterialName), e.g.
      "extras": {"materials": ["Hull", "Glass"]}
  A slot without a material, or with a material whose name starts with "_", has an empty name, and the custom
  properties of an "_" material are not exported. A mesh whose names are all empty gets no "materials". Slots win
  over a "materials" property set by hand on the mesh (with a warning); a mesh whose names are all empty keeps its
  hand-set one, if it has one.
- Custom properties as glTF extras: of objects (nodes), of mesh data (meshes), of actions (animations), of the
  collection (the glTF scene, which is named like the collection), and of materials (the primitives that use them).
- The pose of frame 0 is the rest pose of the nodes.
- Animations: every action that an exported object plays or has in an NLA track is one glTF animation, named like
  the action. An action with slots for several objects is one animation for all of them. Each starts at t=0.
- Armatures with their skinned meshes, and shape keys (unless the mesh has modifiers other than Armature: applying
  them drops shape keys).
- No cameras and no lights.

Selection, active object, mode and frame are kept. Tested with Blender 5.3's bundled glTF exporter.
"""

import argparse
import json
import os
import re
import struct
import sys

import bpy
import numpy as np


FORMATS = {
    "GLB": ".glb",
    "GLTF_SEPARATE": ".gltf",
}
SKIP_PREFIX = "_"
#: Custom property of a mesh (glTF mesh extras): the material name of each primitive. Read by the engine.
MATERIALS_PROP = "materials"
#: Custom properties the glTF exporter never exports (io_scene_gltf2.blender.com.extras.BLACK_LIST).
EXTRAS_BLACK_LIST = {"cycles", "cycles_visibility", "cycles_curves", "glTF2ExportSettings"}

#: Blender appends .001, .002, ... to copies (Shift+D on an animated object also copies its action).
DUPLICATE_SUFFIX = re.compile(r"^(?P<base>.+)\.\d{3}$")
#: A path in a .lfs file. See Documentation/ContentFiles.md.
LFS_PATH = re.compile(r"^[a-zA-Z0-9/.,_-]+$")
#: Characters that cannot be in a file name on one of the platforms.
BAD_FILENAME_CHARS = re.compile(r'[/\\:*?"<>|]')


def _log(msg):
    print(f"[jgc-export] {msg}")


def _is_skipped(id_):
    return id_.name.startswith(SKIP_PREFIX)


def _special_collection_name():
    """Objects in this collection are never exported by the glTF exporter."""
    try:
        from io_scene_gltf2.blender.com.blender_default import BLENDER_GLTF_SPECIAL_COLLECTION
    except ImportError as e:
        raise RuntimeError(
            "The glTF exporter changed: io_scene_gltf2.blender.com.blender_default.BLENDER_GLTF_SPECIAL_COLLECTION "
            "is gone. This script uses it to leave out objects whose names start with '_'."
        ) from e
    return BLENDER_GLTF_SPECIAL_COLLECTION


# --------------------------------------------------------------------------- #
# What to export
# --------------------------------------------------------------------------- #

class Export:
    """One file: a collection and the objects that go into it."""

    def __init__(self, collection, collections, objects, path):
        self.collection = collection
        #: The collection and every collection nested in it that is exported (no "_" ones and none below them).
        self.collections = collections
        #: Exported objects, by name.
        self.objects = objects
        self.path = path

    def left_out(self):
        """Objects of the collection (or nested ones) that are not exported."""
        exported = set(self.objects)
        return [o for o in self.collection.all_objects if o not in exported]

    def actions(self):
        """Names of the actions that become animations (active actions and NLA strips of exported objects)."""
        names = set()
        for o in self.objects:
            for act in _actions_of(o):
                names.add(act.name)
        return sorted(names)


def _actions_of(obj):
    ad = obj.animation_data
    if ad is None:
        return []
    acts = [ad.action] if ad.action else []
    acts += [s.action for t in ad.nla_tracks for s in t.strips if s.action]
    return acts


def _nested_collections(coll):
    """`coll` and every collection nested in it, except "_" ones and everything below them. Parents first."""
    out = [coll]
    for child in coll.children:
        if not _is_skipped(child):
            out += [c for c in _nested_collections(child) if c not in out]
    return out


def _is_exported_object(obj):
    """False if the object or one of its parents starts with "_"."""
    while obj is not None:
        if _is_skipped(obj):
            return False
        obj = obj.parent
    return True


def plan(scene, fmt, out_dir):
    """Returns ([Export], [(collection name, why it is not exported)])."""
    exports, skipped = [], []
    for coll in scene.collection.children:
        if _is_skipped(coll):
            skipped.append((coll.name, f'starts with "{SKIP_PREFIX}"'))
            continue
        if coll.library is not None:
            skipped.append((coll.name, f"linked from {coll.library.filepath}, export it there"))
            continue
        if BAD_FILENAME_CHARS.search(coll.name):
            skipped.append((coll.name, 'not a file name, rename it (no / \\ : * ? " < > |)'))
            continue
        colls = _nested_collections(coll)
        objs = sorted({o for c in colls for o in c.objects if _is_exported_object(o)}, key=lambda o: o.name)
        if not objs:
            skipped.append((coll.name, "has nothing to export"))
            continue
        exports.append(Export(coll, colls, objs, os.path.join(out_dir, coll.name + FORMATS[fmt])))
    return exports, skipped


def default_output_dir():
    if not bpy.data.filepath:
        raise RuntimeError("Save the .blend file first: the files are written next to it.")
    return os.path.dirname(bpy.path.abspath(bpy.data.filepath))


# --------------------------------------------------------------------------- #
# Checks (warnings only)
# --------------------------------------------------------------------------- #

def _check_actions(export):
    """Copies of actions that Blender made by itself, e.g. Shift+D on an animated object."""
    warnings = []
    for o in export.objects:
        for act in _actions_of(o):
            m = DUPLICATE_SUFFIX.match(act.name)
            if m and m["base"] in bpy.data.actions:
                warnings.append(
                    f"{export.collection.name}: '{o.name}' plays '{act.name}', a copy of '{m['base']}' "
                    f"(Shift+D copies actions). It becomes its own animation. Clear it if the object should only "
                    f"follow its parent."
                )
    return warnings


def _find_lfs(directory):
    """The .lfs file of the content dir that contains `directory`, or None."""
    d = os.path.abspath(directory)
    while True:
        candidate = os.path.join(d, ".lfs")
        if os.path.isfile(candidate):
            return candidate
        parent = os.path.dirname(d)
        if parent == d:
            return None
        d = parent


def _check_lfs(paths):
    """Written files must be listed in the .lfs file of their content dir, or nobody else gets them."""
    if not paths:
        return []
    lfs = _find_lfs(os.path.dirname(paths[0]))
    if lfs is None:
        return []
    root = os.path.dirname(lfs)
    listed = set()
    with open(lfs, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#"):
                listed.add(line.split()[-1])
    warnings = []
    for p in paths:
        rel = os.path.relpath(p, root).replace(os.sep, "/")
        if rel.startswith(".."):
            continue
        if not LFS_PATH.match(rel):
            warnings.append(f"'{rel}' cannot be tracked by lfs (allowed: a-z A-Z 0-9 / . , _ -): rename the collection.")
        elif rel not in listed:
            warnings.append(f"'{rel}' is not in {lfs}: add the path, then run Programs/Lfs.sh track.")
    return warnings


# --------------------------------------------------------------------------- #
# Material names (placeholder materials keep no names, so they are written into the file afterwards)
# --------------------------------------------------------------------------- #

def _primitive_materials(obj, depsgraph):
    """The material of every primitive the exporter writes for `obj`, in order, or None if it writes no mesh.

    The exporter (io_scene_gltf2 primitive_extract.py) writes one primitive per used material index of the evaluated
    mesh, sorted. Each gets the material that Blender shows for that index: the slot of the evaluated object, which
    also knows materials linked to the object, and those that modifiers add (Solidify offsets, Geometry Nodes). An
    index past the last slot gets the last one, as in Blender.
    """
    if obj.type not in {"MESH", "CURVE", "SURFACE", "FONT"}:
        return None
    evaluated = obj.evaluated_get(depsgraph)
    mats = [s.material.original if s.material else None for s in evaluated.material_slots]
    owner = None
    if obj.type == "MESH" and not obj.modifiers:
        mesh = obj.data
    else:
        owner = evaluated
        mesh = owner.to_mesh()
        if mesh is None:
            owner.to_mesh_clear()
            return None
    try:
        indices = np.empty(len(mesh.polygons), dtype=np.int32)
        mesh.polygons.foreach_get("material_index", indices)
        used = np.unique(indices)
    finally:
        if owner is not None:
            owner.to_mesh_clear()
    if not mats:
        return [None] * len(used)
    return [mats[i] if i < len(mats) else mats[-1] for i in used]


def _json_value(value):
    """A custom property as JSON, or None if it has no JSON form. Data-blocks become their names."""
    if isinstance(value, bpy.types.ID):
        return value.name
    if isinstance(value, (str, int, float, bool)):
        return value
    if hasattr(value, "to_dict"):
        value = value.to_dict()
    elif hasattr(value, "to_list"):
        value = value.to_list()
    if isinstance(value, dict):
        out = {k: _json_value(v) for k, v in value.items()}
        return {k: v for k, v in out.items() if v is not None}
    if isinstance(value, (list, tuple)):
        return [_json_value(v) for v in value]
    return None


def _custom_properties(id_):
    out = {}
    for key in id_.keys():
        if key in EXTRAS_BLACK_LIST or key.startswith("gltf"):
            continue
        value = _json_value(id_[key])
        if value is not None:
            out[key] = value
    return out


def _read_gltf(path):
    """(document, write function) of a .gltf or .glb file. Writing keeps the binary chunk of a .glb as it is and
    encodes the JSON as the exporter does."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"glTF":
        def write_gltf(doc):
            with open(path, "w", encoding="utf8", newline="\n") as f:
                f.write(json.dumps(doc, indent="\t", separators=(",", ":"), allow_nan=False))
                f.write("\n")
        return json.loads(data), write_gltf

    version, = struct.unpack_from("<I", data, 4)
    json_length, json_type = struct.unpack_from("<I4s", data, 12)
    if json_type != b"JSON":
        raise RuntimeError(f"{path}: the first chunk is not JSON")
    rest = data[20 + json_length:]          # the BIN chunk, with its header

    def write_glb(doc):
        js = json.dumps(doc, separators=(",", ":"), allow_nan=False).encode()
        js += b" " * (-len(js) % 4)
        with open(path, "wb") as f:
            f.write(b"glTF" + struct.pack("<II", version, 12 + 8 + len(js) + len(rest)))
            f.write(struct.pack("<I", len(js)) + b"JSON" + js + rest)
    return json.loads(data[20:20 + json_length]), write_glb


def _write_material_names(export, depsgraph):
    """Writes the material names of the primitives into the mesh extras of the exported file, and the custom
    properties of the materials into the extras of the primitives. Returns warnings."""
    doc, write = _read_gltf(export.path)
    meshes = doc.get("meshes", [])
    objects = {o.name: o for o in export.objects}
    done = {}                               # glTF mesh index -> names
    warnings = []
    for node in doc.get("nodes", []):
        if "mesh" not in node:
            continue
        # Nodes of objects in collection instances are not in the export list.
        obj = objects.get(node.get("name")) or bpy.data.objects.get(node.get("name"))
        mats = _primitive_materials(obj, depsgraph) if obj is not None else None
        if mats is None:
            continue
        index = node["mesh"]
        mesh = meshes[index]
        prims = mesh["primitives"]
        if len(prims) != len(mats):
            warnings.append(f"{export.collection.name}: '{obj.name}' has {len(prims)} primitives but "
                            f"{len(mats)} used material slots. Its material names are not written.")
            continue
        mats = [None if m is not None and _is_skipped(m) else m for m in mats]   # "_" materials are not exported
        names = [m.name if m else "" for m in mats]
        if index in done:
            if done[index] != names:
                warnings.append(f"{export.collection.name}: mesh '{mesh.get('name')}' is shared by objects with "
                                f"different materials ({done[index]} and {names} on '{obj.name}'). Kept the first.")
            continue
        done[index] = names
        if not any(names):
            continue
        extras = mesh.setdefault("extras", {})
        old = extras.get(MATERIALS_PROP)
        if old is not None and old != names:
            warnings.append(f"{export.collection.name}: the custom property '{MATERIALS_PROP}' {old} of mesh "
                            f"'{mesh.get('name')}' was replaced by its material slots {names}.")
        extras[MATERIALS_PROP] = names
        for prim, mat in zip(prims, mats):
            props = _custom_properties(mat) if mat else {}
            if props:
                prim["extras"] = props
    if any(any(n) for n in done.values()):
        write(doc)
    return warnings


# --------------------------------------------------------------------------- #
# Export
# --------------------------------------------------------------------------- #

def _layer_collection(view_layer, path):
    lc = view_layer.layer_collection
    for name in path:
        lc = lc.children[name]
    return lc


def _enable_for_export(view_layer, export, undo):
    """Excluded collections, and collections and objects disabled in the viewport, are not evaluated, so the
    exporter would leave them out (or export them without modifiers). Enables them. Hidden objects (the eye) are
    evaluated and need nothing.

    Pushes the reverting steps onto `undo`. Layer collections are found again by their path when reverting, as
    excluding re-creates them.
    """
    wanted = set(export.collections)

    def walk(lc, path):
        for child in lc.children:
            if child.collection not in wanted:
                continue
            child_path = path + (child.name,)
            if child.exclude:
                child.exclude = False
                undo.append(lambda p=child_path: setattr(_layer_collection(view_layer, p), "exclude", True))
            walk(child, child_path)

    walk(view_layer.layer_collection, ())

    for c in export.collections:
        if c.hide_viewport:
            c.hide_viewport = False
            undo.append(lambda c=c: setattr(c, "hide_viewport", True))
    for o in export.objects:
        if o.hide_viewport:
            o.hide_viewport = False
            undo.append(lambda o=o: setattr(o, "hide_viewport", True))
    view_layer.update()


def _leave_out(objs, undo):
    """Links `objs` into the exporter's special collection, so they are not exported."""
    name = _special_collection_name()
    special = bpy.data.collections.get((name, None))
    if special is None:
        special = bpy.data.collections.new(name)
        undo.append(lambda: bpy.data.collections.remove(special))
    already = set(special.objects)
    for o in objs:
        if o not in already:
            special.objects.link(o)
            undo.append(lambda o=o: special.objects.unlink(o))


def _export_file(export, fmt):
    bpy.ops.export_scene.gltf(
        filepath=export.path,
        check_existing=False,
        export_format=fmt,
        # Do not store these settings in the scene (the File > Export dialog would show them).
        will_save_settings=False,

        # What. Objects of the collection (and nested ones), minus those in the special collection.
        collection=export.collection.name,
        collection_center_mode="WORLD_ORIGIN",
        use_selection=False,
        use_visible=False,
        use_renderable=False,
        use_active_collection=False,
        use_active_scene=False,
        export_hierarchy_full_collections=False,
        export_hierarchy_flatten_objs=False,
        export_cameras=False,
        export_lights=False,
        export_gpu_instances=False,
        export_gn_mesh=False,

        # Meshes.
        export_yup=True,
        export_apply=True,
        export_texcoords=True,
        export_normals=True,
        # The engine reads tangents for normal mapping. Without them it uses zero tangents.
        export_tangents=True,
        export_vertex_color="MATERIAL",
        export_attributes=False,
        use_mesh_edges=False,
        use_mesh_vertices=False,
        export_shared_accessors=False,
        export_draco_mesh_compression_enable=False,
        export_meshopt_compression_enable=False,
        export_use_gltfpack=False,
        export_materials="PLACEHOLDER",
        export_extras=True,

        # Animations.
        export_animations=True,
        export_animation_mode="ACTIONS",
        export_merge_animation="ACTION",
        export_action_filter=False,
        export_current_frame=False,         # frame 0 is the rest pose
        export_frame_range=False,
        export_force_sampling=True,
        export_frame_step=1,
        export_optimize_animation_size=True,
        export_anim_slide_to_zero=True,     # every animation starts at t=0
        export_negative_frame="SLIDE",
        export_bake_animation=False,
        export_extra_animations=False,
        export_pointer_animation=False,

        # Armatures and shape keys.
        export_skins=True,
        export_def_bones=False,
        export_rest_position_armature=True,
        export_reset_pose_bones=True,
        export_morph=True,
        export_morph_normal=True,
        export_morph_tangent=False,
        export_morph_animation=True,
    )


class Result:
    def __init__(self):
        self.written = []
        self.warnings = []
        self.errors = []
        self.skipped = []


def export_all(context, fmt="GLB", out_dir=None):
    """Exports every collection of the scene. Returns a Result; raises only if nothing can be exported at all."""
    if fmt not in FORMATS:
        raise ValueError(f"unknown format {fmt!r}, expected one of {', '.join(FORMATS)}")
    if not hasattr(bpy.ops.export_scene, "gltf"):
        raise RuntimeError("Enable the glTF 2.0 add-on (Preferences > Add-ons).")
    out_dir = out_dir or default_output_dir()
    os.makedirs(out_dir, exist_ok=True)

    scene, view_layer = context.scene, context.view_layer
    exports, skipped = plan(scene, fmt, out_dir)
    res = Result()
    res.skipped = skipped
    for name, why in skipped:
        _log(f"skipped collection '{name}': {why}")
    if not exports:
        raise RuntimeError("Nothing to export: no collection below the Scene Collection has objects to export.")

    prev_active = view_layer.objects.active
    prev_mode = prev_active.mode if prev_active is not None else "OBJECT"
    try:
        for export in exports:
            res.warnings += _check_actions(export)
            undo = []
            try:
                _enable_for_export(view_layer, export, undo)
                _leave_out(export.left_out(), undo)
                _export_file(export, fmt)
                # While everything is still enabled: the same evaluated meshes the exporter saw.
                res.warnings += _write_material_names(export, context.evaluated_depsgraph_get())
            except Exception as e:  # noqa: BLE001 - one broken collection must not stop the others
                res.errors.append(f"{export.collection.name}: {e}")
                _log(f"ERROR: {export.collection.name}: {e}")
                continue
            finally:
                for step in reversed(undo):
                    step()
                view_layer.update()
            res.written.append(export.path)
            if fmt == "GLTF_SEPARATE":
                res.written.append(os.path.splitext(export.path)[0] + ".bin")
            acts = export.actions()
            _log(f"wrote {export.path}  ({len(export.objects)} objects"
                 + (f"; animations: {', '.join(acts)}" if acts else "") + ")")
    finally:
        _restore_active_and_mode(view_layer, prev_active, prev_mode)

    res.warnings += _check_lfs(res.written)
    for w in res.warnings:
        _log(f"WARNING: {w}")
    return res


def _restore_active_and_mode(view_layer, active, mode):
    if active is None or active.name not in view_layer.objects:
        return
    view_layer.objects.active = active
    if mode != "OBJECT" and active.mode != mode:
        try:
            bpy.ops.object.mode_set(mode=mode)
        except RuntimeError as e:
            _log(f"could not go back to {mode} mode: {e}")


# --------------------------------------------------------------------------- #
# Dialog (Text Editor > Run Script)
# --------------------------------------------------------------------------- #

class JGC_OT_export_collections(bpy.types.Operator):
    """Export every collection as <Collection>.glb or .gltf next to the .blend file"""
    bl_idname = "jgc.export_collections"
    bl_label = "Export Collections"
    bl_options = {"REGISTER"}

    file_format: bpy.props.EnumProperty(
        name="Format",
        items=[
            ("GLB", "glTF Binary (.glb)", "One file"),
            ("GLTF_SEPARATE", "glTF Separate (.gltf + .bin)", "Readable JSON and a binary buffer"),
        ],
        default="GLB",
    )

    def invoke(self, context, event):
        return context.window_manager.invoke_props_dialog(self, width=460, confirm_text="Export")

    def draw(self, context):
        layout = self.layout
        layout.prop(self, "file_format")
        try:
            out_dir = default_output_dir()
        except RuntimeError as e:
            layout.label(text=str(e), icon="ERROR")
            return
        exports, skipped = plan(context.scene, self.file_format, out_dir)
        box = layout.box()
        box.label(text=f"Into {out_dir}", icon="FILE_FOLDER")
        for e in exports:
            box.label(text=f"{os.path.basename(e.path)}    {len(e.objects)} objects, "
                           f"{len(e.actions())} animations", icon="EXPORT")
        for name, why in skipped:
            box.label(text=f"{name}: {why}", icon="BLANK1")

    def execute(self, context):
        try:
            res = export_all(context, self.file_format)
        except Exception as e:  # noqa: BLE001
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        for w in res.warnings:
            self.report({"WARNING"}, w)
        for err in res.errors:
            self.report({"ERROR"}, err)
        if res.written:
            self.report({"INFO"}, "Exported " + ", ".join(os.path.basename(p) for p in res.written))
        return {"FINISHED"} if res.written else {"CANCELLED"}


def _register():
    old = getattr(bpy.types, JGC_OT_export_collections.__name__, None)
    if old is not None:
        bpy.utils.unregister_class(old)
    bpy.utils.register_class(JGC_OT_export_collections)


# --------------------------------------------------------------------------- #
# Entry
# --------------------------------------------------------------------------- #

def _cli_args():
    """Arguments after "--" on the command line, or None if there are none."""
    if "--" not in sys.argv:
        return None
    p = argparse.ArgumentParser(prog="ExportCollections.py")
    p.add_argument("--format", choices=["glb", "gltf"], default="glb")
    p.add_argument("--output-dir", help="default: the folder of the .blend file")
    return p.parse_args(sys.argv[sys.argv.index("--") + 1:])


def main():
    args = _cli_args()
    if args is None and not bpy.app.background and bpy.context.window is not None:
        _register()
        bpy.ops.jgc.export_collections("INVOKE_DEFAULT")
        return
    fmt = "GLTF_SEPARATE" if args is not None and args.format == "gltf" else "GLB"
    out_dir = args.output_dir if args is not None else None
    res = export_all(bpy.context, fmt, out_dir)
    if res.errors:
        raise RuntimeError(f"{len(res.errors)} collection(s) failed: " + "; ".join(res.errors))


if __name__ == "__main__":
    main()
