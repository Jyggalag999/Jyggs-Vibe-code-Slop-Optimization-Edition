NVGX PRESET CONVERTER

Turns a New Vegas Reloaded preset into an NVGX preset. Your original files are always kept.


HOW TO USE IT

1. Drag your preset onto the window. It can be:
     - the preset mod's folder (best: install the mod first, then drag its folder),
     - the downloaded .zip, .7z or .rar,
     - or a single NewVegasReloaded.dll.toml or preset .ini file.
   "Browse file" and "Browse folder" do the same: both open the normal Windows window, where you can also
   paste a path. Conversion starts at once.

2. When it says "Successful", you are done. A red message means a file could not be converted, and says why.

3. A folder or a single file is converted where it is. The converted file takes the old one's place and
   the old one is kept beside it with ".original" on the end, for example:
       MyPreset.ini             the new NVGX file (the game uses this one)
       MyPreset.ini.original    your file as it was (the game ignores it)
   A file that needs no change is left alone and gets no ".original". If you converted an installed mod's
   folder, you are done. To undo, delete the new file and remove ".original" from the old one's name.

4. An archive is not changed. Click "Open folder": the new files are in a folder called
   "<archive name> - NVGX" next to the archive. It holds ONLY the converted settings and presets. Textures,
   meshes, LUTs, plugins and lighting files are still in the archive, so keep the original mod installed.
     - Mod Organizer 2 (recommended): make a new empty mod, copy into it what is inside that folder
       (the nvse and Config folders), and let it load after the original mod so it wins.
     - The nvse and Config folders must sit at the top of the new mod. If the output has extra folders
       above them (many archives wrap everything in one folder), copy from inside those.
     - If the mod offers several versions (for example Low, Medium and High quality), copy only the one
       you use.


SHOW DETAILS (only if you are curious)

Press "Show details" to see what was done, and "Back" to leave it.

Renamed and fixed
   Settings NVGX calls by another name, and lines that were written in a way NVR could not read
   (for example 1 where a decimal number was needed). Each line says what it became. A fixed line now
   takes effect, so it can change the picture a little.

Not used
   Settings NVGX does not have. They are not deleted: in the new file they are comments that start with
   "removed:", with the reason. It is normal to see many of these.

Check these
   Things worth a look, such as a LUT file you need to have installed, or a file that could not be read.
   Most are information only.

Files
   Every .toml and .ini that was looked at. Other mods' .ini files, lighting presets and location lists
   are skipped on purpose: there is nothing to convert in them.

Click a row to read all of it under the list, and press Ctrl+C to copy it. A full list is saved as a
report next to the converted files ("Open full report").


NEW IN NVGX

After a conversion, "New in NVGX" lists features your preset does not switch on, what each does and where it
is in the menu. It is only advice: nothing is added to your files. "Still being tested" means the feature has
not been checked much in game yet.


THE SANDSTORM TICK BOX

Old presets often hold sandstorm values made for an older storm, which can make NVGX's storm look flat.
Tick "Replace old sandstorm settings" to turn those lines into comments, so NVGX's own storm look is used.
Leave it off to keep the preset author's values.


WHAT IT KEEPS

Every value NVGX still understands is kept exactly as it was. Settings your file leaves out are listed as
comments at the end of each new file; NVGX uses its own defaults for them.


IF SOMETHING GOES WRONG

"NVGX cannot read this file": the file has a typing mistake that makes NVR ignore all of it. The message
gives the line number. Fix that line in Notepad and convert again.

"Nothing was converted": the item holds no NVR settings file or preset.

An archive will not open: unpack it yourself and drag the folder in.

Converting again is safe. An ".original" file is never written over: if there is a different one already,
the next is called ".original2". For an archive, a different converted file already in the output folder is
saved with ".previous" on the end.


COMMAND LINE

NVGXPresetConverter.exe --cli <file, folder or archive> [--out <folder>] [--reset-sandstorm]
With --out the new files go to that folder and the originals are not touched.


Heading font: Rye, copyright (c) 2010 Sorkin Type Co, SIL Open Font License 1.1 (scripts.sil.org/OFL).
