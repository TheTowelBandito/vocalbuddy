# VocalBuddy (first version)
A vocal plugin (VST3) for FL Studio. It has not been compiled or tried in FL Studio yet.

## Get the plugin without installing coding tools
1. Make a free account at github.com and create a new repository.
2. Upload everything in this folder, including the hidden `.github` folder.
   If the upload skips it: Add file > Create new file, name it `.github/workflows/build.yml`, paste the contents.
3. Open the Actions tab and wait for the build (about 10 minutes).
4. Download VocalBuddy-Windows or VocalBuddy-macOS and unzip it.
5. Put `VocalBuddy.vst3` in:
   - Windows: C:\Program Files\Common Files\VST3
   - Mac: /Library/Audio/Plug-Ins/VST3
6. In FL Studio: Options > Manage plugins > Find installed plugins, then add it to your vocal's mixer insert.

If the build shows a red X, open it, copy the error text and send it to Claude.
On Mac, an unsigned plugin may be blocked by macOS security the first time.

## Tabs
- Main: the basics.
- Layers: your voice, doubler, octaves and in-key harmonies.
- Ad-libs: a second set of settings. Easiest way: put a second VocalBuddy on your ad-lib track and leave ad-lib mode ON there.
- Extras: lo-fi, tape and mixing controls.

- Paint: brush effects onto your song. Press play once so the waveform appears, then drag across a row.
  Right-drag erases. The small bar next to each name sets its strength. If two distortion rows overlap, the top one wins.
  Each square is a 1/16 note (assumes 4/4). Paint follows the FL Studio song timeline, so record your vocal there.

Voice commands are optional and hidden until you press the button.

## Using it
1. Set the key and scale of your song.
2. Press a sound button.
3. Click the text box, dictate (Windows key + H, or Mac Dictation), press Enter.
   If FL Studio grabs your keystrokes, turn on "Send all keystrokes to plugin" in the plugin window's menu.

Deep Voice keeps your notes. Pitch Drop changes them, so it can clash with the beat.

Phrases: deeper, demon, pitched down, scream, higher octave, double it, more grit, less reverb, add echo, less harsh, muddy,
remove background noise, lil peep, suicideboys, lo-fi, tape wobble, vinyl crackle, muffled, louder, more autotune, key of A minor, radio pop, hard tune, reset.
