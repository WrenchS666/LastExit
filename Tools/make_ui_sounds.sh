#!/bin/sh
# LAST EXIT - interface sounds from Kenney "Impact Sounds" (CC0). make_ui_sounds.sh <folder with the .ogg files> <output folder>
K=$1; O=$2; E="-ac 1 -ar 48000 -sample_fmt s16"; f() { ffmpeg -y -loglevel error "$@" </dev/null; }
f -i $K/impactPlate_light_001.ogg -af "atrim=0:0.09,highpass=f=500,afade=t=out:st=0.02:d=0.07,volume=0.5" $E $O/S_UI_Move.wav
f -i $K/impactMetal_light_000.ogg -i $K/impactPlate_medium_000.ogg -filter_complex "[0]asetrate=44100*1.2,aresample=48000,atrim=0:0.25[a];[1]aresample=48000,atrim=0:0.25,volume=0.7[b];[a][b]amix=2:normalize=0,afade=t=out:st=0.08:d=0.17,volume=0.6" $E $O/S_UI_Accept.wav
f -i $K/impactPlate_medium_002.ogg -af "asetrate=44100*0.72,aresample=48000,lowpass=f=2600,atrim=0:0.25,afade=t=out:st=0.06:d=0.19,volume=0.7" $E $O/S_UI_Back.wav
f -i $K/impactPlate_heavy_001.ogg -i $K/impactBell_heavy_001.ogg -filter_complex "[0]asetrate=44100*0.7,aresample=48000,volume=0.9[a];[1]asetrate=44100*0.5,aresample=48000,volume=0.35,atrim=0:1.4[b];[a][b]amix=2:normalize=0:duration=longest,afade=t=out:st=0.6:d=0.8,volume=0.8" $E $O/S_UI_Start.wav
f -i $K/impactBell_heavy_002.ogg -af "asetrate=44100*0.8,aresample=48000,atrim=0:1.0,afade=t=out:st=0.3:d=0.7,volume=0.6" $E $O/S_UI_Alert.wav
