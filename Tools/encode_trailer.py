"""LAST EXIT - trailer frames -> one near-lossless mp4 per shot: blender -b -P encode_trailer.py -- <frames dir>"""
import os
import sys

import bpy

d = sys.argv[sys.argv.index("--") + 1]
names = sorted({f.rsplit("_", 1)[0] for f in os.listdir(d) if f.endswith(".jpg")})
for n in names:
    files = sorted(f for f in os.listdir(d) if f.rsplit("_", 1)[0] == n and f.endswith(".jpg"))
    # the engine writes PNG data whatever the name says
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    im = bpy.data.images.load(os.path.join(d, files[0]))
    r = sc.render
    r.resolution_x, r.resolution_y, r.resolution_percentage, r.fps = im.size[0], im.size[1], 100, 30
    sc.view_settings.view_transform = "Standard"
    sc.sequencer_colorspace_settings.name = "sRGB"
    ed = sc.sequence_editor_create()
    st = ed.sequences.new_image(n, os.path.join(d, files[0]), 1, 1)
    for f in files[1:]:
        st.elements.append(f)
    sc.frame_start, sc.frame_end = 1, len(files)
    r.use_sequencer = True
    r.image_settings.file_format = "FFMPEG"
    r.ffmpeg.format, r.ffmpeg.codec, r.ffmpeg.constant_rate_factor, r.ffmpeg.ffmpeg_preset, r.ffmpeg.gopsize = "MPEG4", "H264", "PERC_LOSSLESS", "GOOD", 15
    r.filepath = os.path.join(d, n + "_tmp.mp4")
    bpy.ops.render.render(animation=True)
    os.replace(r.filepath, os.path.join(d, n + ".mp4"))
open(os.path.join(d, "encoded.txt"), "w").write(" ".join(names))
