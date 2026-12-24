"""LAST EXIT - frames of film_play.py -> play.mp4: blender -b -P encode_play.py -- <dir>"""
import os, sys  # noqa: E401
import bpy
d = sys.argv[sys.argv.index("--") + 1]; files = sorted(f for f in os.listdir(d) if f.startswith("f_") and f.endswith(".jpg"))
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene; im = bpy.data.images.load(os.path.join(d, files[0])); r = sc.render
r.resolution_x, r.resolution_y, r.resolution_percentage, r.fps = im.size[0], im.size[1], 100, 30
sc.view_settings.view_transform = "Standard"; sc.sequencer_colorspace_settings.name = "sRGB"; ed = sc.sequence_editor_create()
strips = ed.strips if hasattr(ed, "strips") else ed.sequences; st = strips.new_image("p", os.path.join(d, files[0]), 1, 1)
for f in files[1:]: st.elements.append(f)
sc.frame_start, sc.frame_end, r.use_sequencer = 1, len(files), True
if hasattr(r.image_settings, "media_type"): r.image_settings.media_type = "VIDEO"
r.image_settings.file_format = "FFMPEG"; q = r.ffmpeg; q.format, q.codec, q.constant_rate_factor, q.ffmpeg_preset, q.gopsize = "MPEG4", "H264", "HIGH", "GOOD", 30
r.filepath = os.path.join(d, "play_tmp.mp4"); bpy.ops.render.render(animation=True); os.replace(r.filepath, os.path.join(d, "play.mp4")); open(os.path.join(d, "encoded.txt"), "w").write(str(len(files)))
