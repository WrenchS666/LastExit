"""
LAST EXIT - standalone 2-process zombie load test (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_zombie_perf.py"

Starts two game processes of the project on /Game/LastExit/Maps/L_City_PostApo: a listen server and a client that
joins it (each 960x540 windowed, uncooked -game). Once both players are in and the nav mesh is built the server runs
le.Zombies.PerfRun: 8, 16, 24, 32 zombies and 48 with extraction pressure attack the gathered players (players take
no damage). For every stage the server logs a "[LE PerfStage] result" line (fps, frame time avg/p95/p99/max, AI and
director cost, path requests, network out/in, memory) and records a CSV profile (game / render thread, GPU); the client
logs a "[LE Perf]" sample every 5 s. Both processes share this PC's CPU and GPU (and the editor stays open), so the
absolute numbers are pessimistic; the trend between stages is what matters.

The server quits when the run is done; this script then closes the client and writes Saved/LE_ZombiePerf.txt with the
server stage lines, the client samples grouped by the zombie count they saw, and the CSV averages per stage.
"""

import csv
import glob
import os
import subprocess
import time

import unreal

MAP = "/Game/LastExit/Maps/L_City_PostApo"
SAVED = os.path.abspath(unreal.Paths.project_saved_dir())
SERVER_LOG = os.path.join(SAVED, "Logs", "LE_PerfServer.log")
CLIENT_LOG = os.path.join(SAVED, "Logs", "LE_PerfClient.log")
OUT = os.path.join(SAVED, "LE_ZombiePerf.txt")
STATE = {}


def launch():
    exe = os.path.abspath(os.path.join(unreal.Paths.engine_dir(), "Binaries", "Win64", "UnrealEditor.exe"))
    project = os.path.abspath(unreal.Paths.get_project_file_path())
    for p in (SERVER_LOG, CLIENT_LOG):
        if os.path.exists(p):
            os.remove(p)
    csv_dir = os.path.join(SAVED, "Profiling", "CSV")
    STATE["csv_before"] = set(glob.glob(os.path.join(csv_dir, "*.csv")))
    common = "-game -windowed -ResX=960 -ResY=540 -nosound -csvGpuStats -NoVerifyGC"
    server_cmds = "le.Zombies.PerfRunAuto 2,le.Zombies.PerfQuitWhenDone 1,le.Zombies.PerfLog 1,t.MaxFPS 0"
    client_cmds = "le.Zombies.PerfLog 1,t.MaxFPS 0"
    server = '"%s" "%s" %s?listen %s -WinX=0 -WinY=40 -abslog="%s" -ExecCmds="%s"' % (exe, project, MAP, common, SERVER_LOG, server_cmds)
    client = '"%s" "%s" 127.0.0.1 %s -WinX=970 -WinY=40 -abslog="%s" -ExecCmds="%s"' % (exe, project, common, CLIENT_LOG, client_cmds)
    STATE["server"] = subprocess.Popen(server)
    STATE["t0"] = time.time()
    STATE["client_cmd"] = client
    unreal.log("LE perf: server started")


def read(path):
    try:
        with open(path, "r", encoding="utf-8", errors="ignore") as f:
            return f.read()
    except OSError:
        return ""


def csv_summary(path):
    """Average of the main timing columns of one csvprofile capture."""
    cols = ("FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime", "RHIThreadTime")
    sums, n = {}, 0
    try:
        with open(path, newline="", encoding="utf-8", errors="ignore") as f:
            rows = list(csv.reader(f))
        header = rows[0]
        idx = {c: header.index(c) for c in cols if c in header}
        for row in rows[1:]:
            if len(row) != len(header):
                continue
            try:
                vals = {c: float(row[i]) for c, i in idx.items()}
            except ValueError:
                continue
            for c, v in vals.items():
                sums[c] = sums.get(c, 0.0) + v
            n += 1
    except Exception as exc:
        return "unreadable (%r)" % (exc,)
    return " ".join("%s=%.2fms" % (c, sums[c] / n) for c in cols if c in sums) + " frames=%d" % n if n else "empty"


def finish():
    lines = ["LAST EXIT standalone zombie load test (server + client processes on one PC)", ""]
    server_log = read(SERVER_LOG)
    client_log = read(CLIENT_LOG)
    lines.append("SERVER")
    for l in server_log.splitlines():
        if "[LE PerfStage]" in l or "[LE PerfRun]" in l or "Scenario:" in l or "Horde director" in l or "nav mesh ready" in l:
            lines.append("  " + l.split("LogLastExitGame: Display: ")[-1])
    lines.append("")
    lines.append("CLIENT samples (5 s windows), grouped by the zombies the client had")
    groups = {}
    for l in client_log.splitlines():
        if "[LE Perf]" in l:
            body = l.split("[LE Perf] ")[-1]
            kv = dict(p.split("=", 1) for p in body.split() if "=" in p)
            z = round(float(kv.get("zombies", "0")))
            groups.setdefault(z, []).append(kv)
            lines.append("  " + body)
    lines.append("")
    lines.append("CLIENT averages by zombie count")
    for z in sorted(groups):
        g = groups[z]
        def avg(k):
            vals = [float(x.get(k, 0)) for x in g]
            return sum(vals) / len(vals)
        lines.append("  zombies~%d (%d samples): fps %.1f avg_ms %.2f p95_ms %.2f max_ms %.2f net_in_kbps %.1f mem_mb %.0f" % (
            z, len(g), avg("fps"), avg("avg_ms"), avg("p95_ms"), avg("max_ms"), avg("net_in_kbps"), avg("mem_mb")))
    lines.append("")
    lines.append("SERVER CSV profiles (one per stage, in order)")
    csv_dir = os.path.join(SAVED, "Profiling", "CSV")
    new = sorted(set(glob.glob(os.path.join(csv_dir, "*.csv"))) - STATE.get("csv_before", set()), key=os.path.getmtime)
    for p in new:
        lines.append("  %s: %s" % (os.path.basename(p), csv_summary(p)))
    with open(OUT, "w") as f:
        f.write("\n".join(lines) + "\n")
    unreal.log("LE perf: results in " + OUT)


def tick(dt):
    try:
        now = time.time() - STATE["t0"]
        if "client" not in STATE and now > 35.0:
            STATE["client"] = subprocess.Popen(STATE["client_cmd"])
            unreal.log("LE perf: client started")
        if now - STATE.get("last_check", 0.0) < 2.0:
            return
        STATE["last_check"] = now
        server_done = STATE["server"].poll() is not None
        log = read(SERVER_LOG)
        if server_done or "[LE PerfRun] done" in log or now > 900.0:
            if not server_done:
                time.sleep(2.0)
            for key in ("client", "server"):
                p = STATE.get(key)
                if p and p.poll() is None:
                    p.terminate()
            finish()
            unreal.unregister_slate_post_tick_callback(STATE["handle"])
    except Exception as exc:
        import traceback
        unreal.log_error("LE perf: %r %s" % (exc, traceback.format_exc()))
        unreal.unregister_slate_post_tick_callback(STATE["handle"])


launch()
STATE["handle"] = unreal.register_slate_post_tick_callback(tick)
