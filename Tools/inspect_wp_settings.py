"""Read-only: dumps the World Partition runtime hash / HLOD setup of the open map to Saved/LE_WPReport.txt."""
import os
import unreal

out = []
world = unreal.EditorLevelLibrary.get_editor_world()
wp = world.get_world_settings().get_editor_property("world_partition")
out.append("world partition: %s" % wp)
if wp:
    for prop in ("runtime_hash", "default_hlod_layer", "editor_hash"):
        try:
            out.append("%s = %s" % (prop, wp.get_editor_property(prop)))
        except Exception as exc:
            out.append("%s: %s" % (prop, exc))
    try:
        rh = wp.get_editor_property("runtime_hash")
        out.append("runtime hash class: %s" % rh.get_class().get_name())
        out.append("dir: %s" % [d for d in dir(rh) if not d.startswith("_")])
        for prop in ("runtime_partitions", "streaming_grids"):
            try:
                val = rh.get_editor_property(prop)
                out.append("%s = %s" % (prop, val))
                for item in val:
                    out.append("  item dir: %s" % [d for d in dir(item) if not d.startswith("_")])
                    for sub in ("name", "class_", "main_layer", "hlod_setups", "cell_size", "loading_range", "hlod_layer"):
                        try:
                            out.append("    %s = %s" % (sub, item.get_editor_property(sub)))
                        except Exception as exc:
                            out.append("    %s: %s" % (sub, exc))
                    try:
                        for h in item.get_editor_property("hlod_setups"):
                            out.append("    hlod setup dir: %s" % [d for d in dir(h) if not d.startswith("_")])
                            for sub in ("name", "hlod_layers", "is_spatially_loaded", "partition_layer"):
                                try:
                                    out.append("      %s = %s" % (sub, h.get_editor_property(sub)))
                                except Exception as exc:
                                    out.append("      %s: %s" % (sub, exc))
                    except Exception as exc:
                        out.append("    hlod_setups: %s" % exc)
            except Exception as exc:
                out.append("%s: %s" % (prop, exc))
    except Exception as exc:
        out.append("runtime hash: %s" % exc)
with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_WPReport.txt"), "w") as f:
    f.write("\n".join(out))
