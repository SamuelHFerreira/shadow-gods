"""
Imports SGDE's skinned garments into the ShadowGodsArt content plugin (Unreal editor Python, UE 5.8).

This file runs ONLY inside Unreal (it imports `unreal`); the rest of SGDE never imports it.
Run it in the builder project, with the plugin mounted:

    set UE_ADDITIONAL_PLUGIN_PATHS=J:\\ShadowGodsArt\\Plugins
    UnrealEditor-Cmd.exe <art root>/Builder/ArtBuilder.uproject -run=pythonscript
        -script="<engine>/sgde/skinning_ue.py" -unattended -nullrhi -nosplash -nop4

Reads <art root>/Source/Design/Garments/manifest.json (written by
`python3 -m sgde.generators.garment`) and, for every asset, imports the skinned .glb with
Interchange as a skeletal mesh on the mannequin's existing skeleton
(/ShadowGodsArt/Characters/Mannequins/Meshes/SK_Mannequin, never modified: no reference-pose
update, no new skeleton) into /ShadowGodsArt/Meshes/Garments/<asset>. The region-split body
(SKM_SGBody_<Body>) gets PA_Mannequin as its physics asset; garments get none.

Materials: every slot named after a blueprint family uses MI_SGDE_<Family>; the body's region
slots (Body_*) use MI_SGDE_Default (the game sets its own). M_SG_Kit, the instances' parent, is
flagged used_with_skeletal_mesh (harmless for the static kit). Missing MI_SGDE_<Family> instances
for the families in the manifest's "materials" (all Cloth_, Leather_ and Fur_ families) are
created with ue/import_meshes.py's own kit_instance(), loaded as module "sgde_import_meshes";
existing instances are left alone.

Re-imports only when a .glb's hash changes (metadata tag SGDEHash), unless SGDE_FORCE_REIMPORT is
set. Writes import_report.json next to the manifest: per asset its path, skeleton, slots and
materials, LOD and vertex counts; and exports every imported mesh back to glTF under
Garments/_verify/ so its reference pose can be compared with the source outside Unreal
(`python3 -m sgde.generators.garment --verify`).
"""
import importlib.util
import json
import os
import sys

import unreal

ROOT = os.environ.get("SHADOWGODS_ART_ROOT", "J:/ShadowGodsArt").replace("\\", "/")
GARMENTS = os.path.join(ROOT, "Source", "Design", "Garments")
MOUNT = "/ShadowGodsArt"
DEST = MOUNT + "/Meshes/Garments"
MAT_DIR = MOUNT + "/Materials"
SKELETON = MOUNT + "/Characters/Mannequins/Meshes/SK_Mannequin"
PHYSICS = MOUNT + "/Characters/Mannequins/Rigs/PA_Mannequin"
REFERENCE = MOUNT + "/Characters/Mannequins/Meshes/SKM_Manny_Simple"
FORCE = os.environ.get("SGDE_FORCE_REIMPORT", "") != ""
HERE = os.path.dirname(os.path.abspath(__file__))
IMPORT_MESHES = os.environ.get("SGDE_IMPORT_MESHES", os.path.join(os.path.dirname(HERE), "ue", "import_meshes.py"))

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary


def log(message):
    unreal.log("[SGDE garments] " + message)


def warn(message):
    unreal.log_warning("[SGDE garments] " + message)


def fail(message):
    unreal.log_error("[SGDE garments] " + message)
    raise RuntimeError(message)


def try_set(obj, name, value, report=None):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as error:  # property names move between engine versions
        warn(f"{type(obj).__name__}.{name} not set ({error})")
        if report is not None:
            report.append(f"{type(obj).__name__}.{name}: {error}")
        return False


def load_kit_module():
    spec = importlib.util.spec_from_file_location("sgde_import_meshes", IMPORT_MESHES)
    module = importlib.util.module_from_spec(spec)
    sys.modules["sgde_import_meshes"] = module
    spec.loader.exec_module(module)
    return module


def ensure_materials(manifest, report):
    kit_module = load_kit_module()
    defaults = {}
    for kind in ("BC", "N", "ORM"):
        texture = EAL.load_asset(f"{MOUNT}/Textures/T_Default_{kind}")
        if not texture:
            fail(f"{MOUNT}/Textures/T_Default_{kind} missing: run the textures step once first")
        defaults[kind] = texture
    kit_module.ORM_SAMPLER[0] = kit_module.orm_sampler(defaults["ORM"])
    kit = kit_module.build_kit_material(defaults)
    if not kit.get_editor_property("used_with_skeletal_mesh"):
        kit.set_editor_property("used_with_skeletal_mesh", True)
        MEL.recompile_material(kit)
        EAL.save_loaded_asset(kit, False)
        log("M_SG_Kit: used_with_skeletal_mesh set")
        report["kit_flag_set"] = True
    created = []
    for family, hint in sorted((manifest.get("materials") or {}).items()):
        if EAL.does_asset_exist(f"{MAT_DIR}/MI_SGDE_{family}"):
            continue
        kit_module.kit_instance(family, hint, kit, defaults)
        created.append(family)
    if not EAL.does_asset_exist(f"{MAT_DIR}/MI_SGDE_Default"):
        kit_module.kit_instance("Default", None, kit, defaults)
        created.append("Default")
    report["materials_created"] = created
    log(f"materials: {len(created)} instance(s) created")


def make_pipeline(entry, skeleton, physics, notes):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    try_set(pipeline, "use_source_name_for_asset", False, notes)
    try_set(pipeline, "asset_name", entry["name"], notes)
    mesh = pipeline.get_editor_property("mesh_pipeline")
    try_set(mesh, "import_static_meshes", False, notes)
    try_set(mesh, "import_skeletal_meshes", True, notes)
    try_set(mesh, "import_morph_targets", False, notes)
    try_set(mesh, "build_nanite", False, notes)
    try_set(mesh, "update_skeleton_reference_pose", False, notes)
    try_set(mesh, "create_physics_asset", False, notes)
    if physics is not None:
        try_set(mesh, "physics_asset", physics, notes)
    try_set(mesh, "use_high_precision_skin_weights", True, notes)
    common = pipeline.get_editor_property("common_meshes_properties")
    force = getattr(getattr(unreal, "InterchangeForceMeshType", None), "IFMT_SKELETAL_MESH", None)
    if force is not None:
        try_set(common, "force_all_mesh_as_type", force, notes)
    else:
        notes.append("InterchangeForceMeshType.IFMT_SKELETAL_MESH unavailable")
    try_set(common, "vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE, notes)
    try_set(common, "recompute_normals", False, notes)
    try_set(common, "recompute_tangents", True, notes)
    try_set(common, "use_mikk_t_space", True, notes)
    try_set(common, "import_lods", False, notes)
    try_set(common, "keep_sections_separate", True, notes)
    skel = pipeline.get_editor_property("common_skeletal_meshes_and_animations_properties")
    try_set(skel, "skeleton", skeleton, notes)
    try_set(skel, "import_only_animations", False, notes)
    try_set(skel, "use_t0_as_ref_pose", False, notes)
    try_set(skel, "add_curve_metadata_to_skeleton", False, notes)
    anim = pipeline.get_editor_property("animation_pipeline")
    try_set(anim, "import_animations", False, notes)
    materials = pipeline.get_editor_property("material_pipeline")
    try_set(materials, "import_materials", False, notes)
    try:
        try_set(materials.get_editor_property("texture_pipeline"), "import_textures", False, notes)
    except Exception:
        pass
    return pipeline


def list_dir(path):
    return [p.split(".")[0] for p in EAL.list_assets(path, False, False)]


def import_one(entry, skeleton, physics, notes):
    glb = os.path.join(GARMENTS, entry["glb"]).replace("\\", "/")
    before = set(list_dir(DEST)) if EAL.does_directory_exist(DEST) else set()
    pipeline = make_pipeline(entry, skeleton, physics, notes)
    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    params.set_editor_property("replace_existing", True)
    params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(pipeline.get_path_name())])
    source = unreal.InterchangeManager.create_source_data(glb)
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    if not manager.import_asset(DEST, source, params):
        fail(f"Interchange import failed: {glb}")
    target = f"{DEST}/{entry['name']}"
    after = set(list_dir(DEST))
    new = sorted(after - before)
    if not EAL.does_asset_exist(target):
        meshes = [p for p in new if isinstance(EAL.load_asset(p), unreal.SkeletalMesh)]
        if not meshes:
            fail(f"imported {glb} but found no skeletal mesh named {entry['name']} (new assets: {new})")
        if not EAL.rename_asset(meshes[0], target):
            fail(f"could not rename {meshes[0]} to {target}")
        new = [target if p == meshes[0] else p for p in new]
    extra = [p for p in new if p != target]
    mesh = EAL.load_asset(target)
    if not isinstance(mesh, unreal.SkeletalMesh):
        fail(f"{target} is not a skeletal mesh ({type(mesh).__name__})")
    return mesh, extra


def assign_materials(mesh, entry):
    materials = list(mesh.get_editor_property("materials"))
    slots = []
    default = EAL.load_asset(f"{MAT_DIR}/MI_SGDE_Default")
    for index, skeletal_material in enumerate(materials):
        slot = str(skeletal_material.get_editor_property("material_slot_name"))
        path = f"{MAT_DIR}/MI_SGDE_{slot}"
        material = EAL.load_asset(path) if (not slot.startswith("Body_") and EAL.does_asset_exist(path)) else default
        skeletal_material.set_editor_property("material_interface", material)
        materials[index] = skeletal_material
        slots.append({"slot": slot, "material": material.get_path_name() if material else None})
    mesh.set_editor_property("materials", materials)
    return slots


def mesh_info(mesh):
    info = {"skeleton": mesh.skeleton.get_path_name() if mesh.skeleton else None}
    try:
        info["physics_asset"] = mesh.get_editor_property("physics_asset").get_path_name() if mesh.get_editor_property("physics_asset") else None
    except Exception as error:
        info["physics_asset_error"] = str(error)
    try:
        sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    except Exception:
        sub = None
    for name, fn in (("lods", "get_lod_count"), ("vertices_lod0", "get_num_verts")):
        try:
            if sub is not None and hasattr(sub, fn):
                info[name] = getattr(sub, fn)(mesh, 0) if fn == "get_num_verts" else getattr(sub, fn)(mesh)
            else:
                info[name] = getattr(unreal.SkeletalMeshEditorSubsystem, fn)(mesh, 0) if fn == "get_num_verts" else getattr(unreal.SkeletalMeshEditorSubsystem, fn)(mesh)
        except Exception as error:
            info[name + "_error"] = str(error)
    return info


def ref_pose_check(mesh, expected):
    """Bone positions of the imported mesh's reference pose (a component with no animation, in
    the editor world) against the source's bind pose ({bone: [x, y, z]} cm). Returns the worst
    error and the samples, or the reason it couldn't run."""
    out = {}
    actor = None
    try:
        actor = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, -100000.0))
        comp = actor.get_editor_property("skeletal_mesh_component")
        if hasattr(comp, "set_skeletal_mesh_asset"):
            comp.set_skeletal_mesh_asset(mesh)
        else:
            comp.set_skeletal_mesh(mesh)
        worst = 0.0
        for bone, position in expected.items():
            xf = comp.get_socket_transform(bone, unreal.RelativeTransformSpace.RTS_COMPONENT)
            t = xf.translation
            err = max(abs(t.x - position[0]), abs(t.y - position[1]), abs(t.z - position[2]))
            out[bone] = [round(t.x, 3), round(t.y, 3), round(t.z, 3)]
            worst = max(worst, err)
        out["max_error_cm"] = round(worst, 4)
    except Exception as error:
        out["error"] = str(error)
    finally:
        if actor is not None:
            try:
                actor.destroy_actor()
            except Exception:
                pass
    return out


def export_for_verify(mesh, name):
    out = os.path.join(GARMENTS, "_verify")
    os.makedirs(out, exist_ok=True)
    try:
        options = unreal.GLTFExportOptions()
        options.set_editor_property("bake_material_inputs", unreal.GLTFMaterialBakeMode.DISABLED)
        options.set_editor_property("texture_image_format", unreal.GLTFTextureImageFormat.NONE)
        options.set_editor_property("export_vertex_skin_weights", True)
        unreal.GLTFExporter.export_to_gltf(mesh, os.path.join(out, name + ".glb").replace("\\", "/"), options, set())
        return True
    except Exception as error:
        warn(f"verify export of {name} failed: {error}")
        return False


def main():
    manifest_path = os.path.join(GARMENTS, "manifest.json")
    if not os.path.exists(manifest_path):
        fail(f"no garments manifest at {manifest_path}: run `python3 -m sgde.generators.garment`")
    with open(manifest_path, "r", encoding="utf-8") as handle:
        manifest = json.load(handle)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous([MOUNT], True)
    skeleton = EAL.load_asset(SKELETON)
    physics = EAL.load_asset(PHYSICS)
    if not isinstance(skeleton, unreal.Skeleton):
        fail(f"{SKELETON} missing")
    report = {"skeleton": SKELETON, "assets": []}
    ensure_materials(manifest, report)
    imported = []
    for entry in manifest.get("assets", []):
        notes = []
        target = f"{DEST}/{entry['name']}"
        row = {"name": entry["name"], "target": target}
        try:
            if not FORCE and EAL.does_asset_exist(target):
                existing = EAL.load_asset(target)
                if existing is not None and EAL.get_metadata_tag(existing, "SGDEHash") == entry["hash"]:
                    row["status"] = "unchanged"
                    row.update(mesh_info(existing))
                    row["slots"] = [{"slot": str(m.get_editor_property("material_slot_name")),
                                     "material": m.get_editor_property("material_interface").get_path_name() if m.get_editor_property("material_interface") else None}
                                    for m in existing.get_editor_property("materials")]
                    report["assets"].append(row)
                    imported.append((entry, existing))
                    continue
            is_body = entry.get("kind") == "body"
            mesh, extra = import_one(entry, skeleton, physics if is_body else None, notes)
            if is_body and physics is not None:
                mesh.set_editor_property("physics_asset", physics)
            row["slots"] = assign_materials(mesh, entry)
            EAL.set_metadata_tag(mesh, "SGDEHash", entry["hash"])
            EAL.save_loaded_asset(mesh, False)
            row.update(mesh_info(mesh))
            row["extra_assets"] = extra
            row["status"] = "imported"
            imported.append((entry, mesh))
            if row.get("skeleton") != skeleton.get_path_name():
                row["status"] = "wrong skeleton"
                warn(f"{target}: skeleton {row.get('skeleton')} instead of {skeleton.get_path_name()}")
            log(f"{target}: {row['status']}, skeleton {row.get('skeleton')}, extra {extra}")
        except Exception as error:
            row["status"] = "failed"
            row["error"] = str(error)
            unreal.log_error(f"[SGDE garments] {entry['name']}: {error}")
        row["pipeline_notes"] = notes
        report["assets"].append(row)
    rows = {r["name"]: r for r in report["assets"]}
    for entry, mesh in imported:
        if entry.get("check_bones"):
            rows[entry["name"]]["ref_pose"] = ref_pose_check(mesh, entry["check_bones"])
            log(f"{entry['name']}: ref pose {rows[entry['name']]['ref_pose'].get('max_error_cm', rows[entry['name']]['ref_pose'].get('error'))}")
    write_report(report)
    ok = sum(1 for r in report["assets"] if r.get("status") in ("imported", "unchanged"))
    log(f"done: {ok}/{len(report['assets'])} skeletal meshes ok")
    # Optional: export the imports back to glTF for an exact comparison outside Unreal. UE 5.8's
    # GLTFExporter asserts (array index out of bounds in its skin export) on some
    # Interchange-imported meshes, which kills the process, so it runs last, one mesh at a time,
    # and the report is written before each attempt.
    which = os.environ.get("SGDE_VERIFY_EXPORT", "")
    if which:
        for entry, mesh in imported:
            if which != "all" and entry["name"] not in which.split(","):
                continue
            report.setdefault("verify_exports", {})[entry["name"]] = "attempted"
            write_report(report)
            report["verify_exports"][entry["name"]] = export_for_verify(mesh, entry["name"])
            write_report(report)


def write_report(report):
    with open(os.path.join(GARMENTS, "import_report.json"), "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1)


if __name__ != "sgde_skinning_ue":
    main()
