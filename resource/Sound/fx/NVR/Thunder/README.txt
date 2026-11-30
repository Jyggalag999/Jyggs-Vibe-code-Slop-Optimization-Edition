Thunder sound files for the Lightning effect (Data\Sound\fx\NVR\Thunder\).

The Lightning effect scans this folder when it starts and plays one file per strike through the game's own audio (so the game's volume
sliders, pause and menus apply), after distance / 343 seconds. It works without any file here: strikes are then silent (nvse / NVR log says
"no thunder files").

Name the files by the distance they suit (.wav, .ogg or .mp3):
  near_01.wav, near_02.wav ...   under 1 km: a sharp crack, then a rumble
  mid_01.wav ...                 1 to 4 km: a rolling rumble (also used for any file with another name)
  far_01.wav ...                 over 4 km: a low, long rumble
6-10 files in all give enough variety. Mono is best (the game places a mono sound in 3D; stereo files are played flat).

Only free-to-ship sounds go here: CC0 (public domain), e.g. freesound.org with the "Creative Commons 0" licence filter, or
opengameart.org CC0 filter. For every file added, put its title, author, link and licence in THIRD-PARTY-NOTICES.txt.
Shipped here: near_01-11, mid_01-14, far_01-14 (mono Ogg Vorbis, 20 CC0 Freesound recordings, rain removed, levelled per class with
near the loudest). Credits: THIRD-PARTY-NOTICES.txt. Rebuild or change them with Source Code	ools\Thunder\make_thunder.py.
