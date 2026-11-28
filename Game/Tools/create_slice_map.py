"""Creates the empty Continent_01_P map the vertical slice is built into at runtime.

UShadowGodsSliceWorldSubsystem builds the Emberfall Vale blockout into any game map that has no
PlayerStart, so Continent_01_P only needs to exist and stay empty. Run from Game/ with:

  UnrealEditor-Cmd.exe <path>/ShadowGods.uproject -run=pythonscript -script=<path>/Tools/create_slice_map.py -unattended -nullrhi

Re-running is a no-op once the map exists. Delete the asset first to regenerate it.
"""
import unreal

MAP_PATH = "/Game/Maps/Continent_01/Continent_01_P"

if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
    unreal.log("create_slice_map: {} already exists, nothing to do".format(MAP_PATH))
else:
    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    if not unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH):
        raise RuntimeError("create_slice_map: failed to save " + MAP_PATH)
    unreal.log("create_slice_map: created " + MAP_PATH)
