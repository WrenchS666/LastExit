"""
LAST EXIT - standalone performance capture (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_perf_test.py" [map] [frames]

Starts the project as a separate game process (-game, 1280x720 windowed, single player) on the given map
(default /Game/LastExit/Maps/L_Grayhollow). The player sprints with the test driver while the CSV profiler
captures <frames> frames (default 1800) with GPU stats ("csvprofile frames=N"). The log goes to
Saved/Logs/LE_PerfTest.log and names the CSV file it wrote. Close the game window when the capture is done.
Nothing in the project is modified.
"""

import os
import subprocess
import sys

import unreal

args = [a for a in sys.argv[1:]]
map_path = args[0] if args else "/Game/LastExit/Maps/L_Grayhollow"
frames = int(args[1]) if len(args) > 1 else 1800

exe = os.path.abspath(os.path.join(unreal.Paths.engine_dir(), "Binaries", "Win64", "UnrealEditor.exe"))
project = os.path.abspath(unreal.Paths.get_project_file_path())
saved = os.path.abspath(unreal.Paths.project_saved_dir())
log_path = os.path.join(saved, "Logs", "LE_PerfTest.log")
cmds = "stat unit,le.Test.Target 0,le.Test.AutoRun 2,csvprofile frames=%d" % frames
cmdline = ('"%s" "%s" %s -game -SkipMenu -windowed -ResX=1280 -ResY=720 -nosound -csvGpuStats -abslog="%s" '
           '-ExecCmds="%s"') % (exe, project, map_path, log_path, cmds)
unreal.log("LastExit perf test: " + cmdline)
subprocess.Popen(cmdline)
