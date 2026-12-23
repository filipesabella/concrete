"""Makes the project's textures and materials from the scans and shaders beside this file.

Runs inside Unreal's editor: `make assets`, or `make assets ONLY=M_Water,M_Rain` for some materials.
Safe to run again; it replaces what it made.
"""

import os
from pathlib import Path

import unreal

ART = Path(__file__).parent
HOME = "/Game/Concrete"
ONLY = [name for name in os.environ.get("ONLY", "").split(",") if name]
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
Output = unreal.CustomMaterialOutputType
Property = unreal.MaterialProperty


# Textures ------------------------------------------------------------------------------

def is_current(path):
    made = Path(unreal.Paths.project_content_dir()) / f"Concrete/Scans/{path.stem}.uasset"
    return made.exists() and made.stat().st_mtime > path.stat().st_mtime


def import_texture(path):
    if is_current(path):
        return unreal.load_asset(f"{HOME}/Scans/{path.stem}")
    task = unreal.AssetImportTask()
    task.filename, task.destination_path = str(path), f"{HOME}/Scans"
    task.automated = task.replace_existing = True
    tools.import_asset_tasks([task])
    texture = unreal.load_asset(f"{HOME}/Scans/{path.stem}")
    kind = path.stem.split("_")[-1]
    compression = {
        "Color": unreal.TextureCompressionSettings.TC_BC7,
        "Normal": unreal.TextureCompressionSettings.TC_NORMALMAP,
        "Surface": unreal.TextureCompressionSettings.TC_MASKS,
    }[kind]
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("srgb", kind == "Color")
    assets.save_loaded_asset(texture)
    return texture


# Materials -----------------------------------------------------------------------------

def new_asset(name, kind, factory):
    path = f"{HOME}/{name}"
    if assets.does_asset_exist(path):
        return unreal.load_asset(path)
    return tools.create_asset(name, HOME, kind, factory)


def put(thing, **values):
    """Sets properties without telling the material, which would compile it every time."""
    for key, value in values.items():
        thing.set_editor_property(key, value, unreal.PropertyAccessChangeNotifyMode.NEVER)
    return thing


def node(material, kind, row, **values):
    return put(edit.create_material_expression(material, kind, -700, row * 90), **values)


def scalar(name, value):
    return lambda m, row: node(m, unreal.MaterialExpressionScalarParameter, row,
                               parameter_name=name, default_value=value)


def vector(name, *value):
    return lambda m, row: node(m, unreal.MaterialExpressionVectorParameter, row,
                               parameter_name=name, default_value=unreal.LinearColor(*value))


def texture(name, asset):
    kinds = unreal.MaterialSamplerType
    kind = {"Color": kinds.SAMPLERTYPE_COLOR, "Normal": kinds.SAMPLERTYPE_NORMAL,
            "Surface": kinds.SAMPLERTYPE_MASKS}[asset.get_name().split("_")[-1]]
    return lambda m, row: node(m, unreal.MaterialExpressionTextureObjectParameter, row,
                               parameter_name=name, texture=asset, sampler_type=kind)


def instance(index):
    return lambda m, row: node(m, unreal.MaterialExpressionPerInstanceCustomData3Vector, row,
                               data_index=index)


def simple(kind):
    return lambda m, row: node(m, kind, row)


POSITION = simple(unreal.MaterialExpressionWorldPosition)
NORMAL = simple(unreal.MaterialExpressionVertexNormalWS)
SECONDS = simple(unreal.MaterialExpressionTime)
ROOM = {"FloorLevel": scalar("FloorLevel", 0), "bRoom": scalar("bRoom", 0)}
SHELTER = {"ShelterMin": vector("ShelterMin", 0, 0, 0), "ShelterMax": vector("ShelterMax", 0, 0, 0)}
RAIN = {"Rain": scalar("Rain", 0), "Seconds": SECONDS, **SHELTER}


def material(name, shader, inputs, result, outputs, instanced=True, shared=("noise",),
             **settings):
    made = new_asset(name, unreal.Material, unreal.MaterialFactoryNew())
    if ONLY and name not in ONLY:
        return made
    edit.delete_all_material_expressions(made)
    put(made, used_with_instanced_static_meshes=instanced, **settings)
    code = edit.create_material_expression(made, unreal.MaterialExpressionCustom, -200, 0)

    def named(kind, key, **values):
        entry = kind()
        for k, v in {key[0]: key[1], **values}.items():
            entry.set_editor_property(k, v)
        return entry

    # The one loud change: the node only makes its output pins when it is told.
    code.set_editor_property("additional_outputs", [
        named(unreal.CustomOutput, ("output_name", key), output_type=kind)
        for key, (kind, _) in outputs.items()])
    put(code, description=name, output_type=Output.CMOT_FLOAT3,
        preamble="\n".join((ART / f"shaders/{s}.hlsl").read_text() for s in shared),
        code=(ART / f"shaders/{shader}.hlsl").read_text(),
        inputs=[named(unreal.CustomInput, ("input_name", key)) for key in inputs])
    for row, (key, make) in enumerate(inputs.items()):
        if not edit.connect_material_expressions(make(made, row), "", code, key):
            raise RuntimeError(f"{name}: cannot connect {key}")
    # A node with a single output leaves it unnamed.
    for key, target in [("return" if outputs else "", result)] + [(k, t) for k, (_, t) in outputs.items()]:
        if not edit.connect_material_property(code, key, target):
            raise RuntimeError(f"{name}: cannot connect output {key}")
    errors = edit.recompile_material(made)
    if errors:
        raise RuntimeError(f"{name}: {list(errors)}")
    unreal.log(f"Compiled {name}")
    assets.save_loaded_asset(made)
    return made


def sphere():
    """A metre across, and round enough to stand close to when it is three."""
    path = f"{HOME}/SM_Sphere"
    if assets.does_asset_exist(path):
        return
    steps = 48
    mesh = unreal.new_object(unreal.DynamicMesh)
    unreal.GeometryScript_Primitives.append_sphere_box(
        mesh, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), 50, steps, steps, steps)
    options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.set_editor_property("enable_recompute_tangents", True)
    options.set_editor_property("enable_collision", False)
    made, outcome = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(
        mesh, path, options)
    if not made:
        raise RuntimeError(f"SM_Sphere: {outcome}")
    unreal.log(f"Made SM_Sphere, {made.get_num_triangles(0)} triangles")
    assets.save_loaded_asset(made)


def build():
    sphere()
    scans = {p.stem: import_texture(p) for p in sorted((ART / "scans").glob("*.jpg"))}

    def scan(prefix, name):
        return {f"{prefix}{k}": texture(f"{prefix}{k}", scans[f"{name}_{k}"])
                for k in ("Color", "Normal", "Surface")}

    rough = {"Roughness": (Output.CMOT_FLOAT1, Property.MP_ROUGHNESS)}
    normal = {"WorldNormal": (Output.CMOT_FLOAT3, Property.MP_NORMAL)}
    concrete = material(
        "M_Concrete", "concrete",
        {"Position": POSITION, "VertexNormal": NORMAL, **ROOM, **RAIN,
         "Furniture": scalar("Furniture", 0), "Damp": scalar("Damp", 0.3), "Outside": scalar("Outside", 0),
         "Block": instance(0), "Center": instance(3), "Half": instance(6),
         "PourSize": vector("PourSize", 360, 270, 0), "ScanSize": scalar("ScanSize", 250),
         "WallContrast": scalar("WallContrast", 1), "Upright": scalar("Upright", 0),
         "ScanGrid": vector("ScanGrid", 0, 0, 0), "ScanStart": vector("ScanStart", 0, 0, 0),
         "FloorSize": scalar("FloorSize", 270), **scan("Wall", "Boards"),
         **scan("Floor", "Floor")},
        Property.MP_BASE_COLOR,
        {**rough, **normal, "Occlusion": (Output.CMOT_FLOAT1, Property.MP_AMBIENT_OCCLUSION)},
        tangent_space_normal=False)

    # How each kind of formwork repeats, in centimetres. The panel scan has joints of its
    # own, a quarter and a half of it apart, so it may only move by that much. The upright
    # boards differ so much from each other that at full contrast they look like planks, and the
    # others like tiles.
    formwork = {
        "Boards": (250, (360, 270), (0, 0), (0, 0), 0.8, 0),
        "UprightBoards": (360, (360, 360), (0, 0), (0, 0), 0.1, 1),
        "Panels": (360, (360, 360), (0.25, 0.5), (0.265, 0.29), 1, 0),
    }
    for name, (size, pour, grid, start, contrast, upright) in formwork.items():
        made = new_asset(f"MI_{name}", unreal.MaterialInstanceConstant,
                         unreal.MaterialInstanceConstantFactoryNew())
        edit.set_material_instance_parent(made, concrete)
        for key in ("Color", "Normal", "Surface"):
            edit.set_material_instance_texture_parameter_value(
                made, f"Wall{key}", scans[f"{name}_{key}"])
        for key, value in (("ScanSize", size), ("WallContrast", contrast), ("Upright", upright)):
            edit.set_material_instance_scalar_parameter_value(made, key, value)
        for key, (x, y) in (("PourSize", pour), ("ScanGrid", grid), ("ScanStart", start)):
            edit.set_material_instance_vector_parameter_value(
                made, key, unreal.LinearColor(x, y, 0, 0))
        edit.update_material_instance(made)
        assets.save_loaded_asset(made)

    material("M_Water", "water",
             {"Position": POSITION, "VertexNormal": NORMAL, **ROOM, **RAIN,
              "Dripping": scalar("Dripping", 0), "Drip": vector("Drip", 0, 0, 0)},
             Property.MP_BASE_COLOR, {**rough, **normal}, shared=("noise", "drops"),
             tangent_space_normal=False)
    material("M_Sphere", "sphere",
             {"Position": POSITION, "Center": simple(unreal.MaterialExpressionObjectPositionWS),
              "Radius": scalar("Radius", 100), "Lot": scalar("Lot", 0), **RAIN,
              "Dripping": scalar("Dripping", 0), "Landing": scalar("Landing", 0),
              **scan("Floor", "Floor")},
             Property.MP_BASE_COLOR,
             {**rough, **normal, "Occlusion": (Output.CMOT_FLOAT1, Property.MP_AMBIENT_OCCLUSION)},
             instanced=False, shared=("noise", "drops"), tangent_space_normal=False)
    material("M_Drops", "drops_falling",
             {"Position": POSITION, "Camera": simple(unreal.MaterialExpressionCameraPositionWS),
              "Seconds": SECONDS, "Axis": vector("Axis", 0, 0, 0), "Top": scalar("Top", 0),
              "Delay": scalar("Delay", 0)},
             Property.MP_BASE_COLOR,
             {**rough, **normal, "Opacity": (Output.CMOT_FLOAT1, Property.MP_OPACITY)},
             instanced=False, shared=("noise", "drops"), tangent_space_normal=False,
             blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT,
             translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    material("M_FallingWater", "falling_water",
             {"Position": POSITION, "VertexNormal": NORMAL, "Seconds": SECONDS},
             Property.MP_BASE_COLOR,
             {**rough, **normal, "Opacity": (Output.CMOT_FLOAT1, Property.MP_OPACITY)},
             tangent_space_normal=False, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT,
             translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    material("M_Sky", "sky",
             {"Position": POSITION, "Center": simple(unreal.MaterialExpressionObjectPositionWS),
              "Seconds": SECONDS, "Sun": vector("Sun", 1, 0, 0), "Dawn": scalar("Dawn", 0),
              "Nits": scalar("Nits", 20)},
             Property.MP_EMISSIVE_COLOR, {}, instanced=False, two_sided=True, is_sky=True,
             shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
    material("M_Rain", "rain",
             {"Position": POSITION, "Camera": simple(unreal.MaterialExpressionCameraPositionWS),
              "PixelDepth": simple(unreal.MaterialExpressionPixelDepth),
              "SceneDepth": simple(unreal.MaterialExpressionSceneDepth), "Seconds": SECONDS,
              "RoomMin": vector("RoomMin", 0, 0, 0), "RoomMax": vector("RoomMax", 0, 0, 0),
              **SHELTER, "WallsAhead": vector("WallsAhead", 0, 0, 0),
              "WallsBehind": vector("WallsBehind", 0, 0, 0), "Nits": scalar("Nits", 20)},
             Property.MP_EMISSIVE_COLOR,
             {"Opacity": (Output.CMOT_FLOAT1, Property.MP_OPACITY)},
             instanced=False, two_sided=True, disable_depth_test=True,
             use_translucency_vertex_fog=False, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT,
             shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
    unreal.log("Assets are ready")


build()
