# DKC Lab: Auto Key

Key and BPM detector plugin (VST3; also AU on Mac). Audio passes through unchanged.

This is source code. Build it once to get the plugin.

## Windows
1. Install Visual Studio Community (tick **Desktop development with C++**), CMake and Git.
2. Unzip this folder and double-click `build_windows.bat` (first run downloads JUCE).
3. Copy `build\DKCAutoKey_artefacts\Release\VST3\DKC Lab Auto Key.vst3` (the whole folder)
   to `C:\Program Files\Common Files\VST3`.
4. Rescan plugins in your DAW.

## Mac
Install Xcode command line tools (`xcode-select --install`), CMake and Git, then run `sh build_mac.sh`.

## Build on GitHub (no software to install)
1. Create a new repository on github.com.
2. Choose **uploading an existing file** (or **Add file > Upload files**). Drag in everything from
   this folder, including the `Source` and `Tests` folders, then **Commit changes**.
   `CMakeLists.txt` must be at the top level of the repository.
3. Check that `.github/workflows/build.yml` is in the repository. Hidden folders are often skipped.
   If it is missing, choose **Add file > Create new file**, type `.github/workflows/build.yml`
   as the name, paste in the contents of that file, and commit.
4. Open the **Actions** tab. Pick **Build plugin** (press **Run workflow** if nothing is running).
5. When a job has a green tick, open the run and download it under **Artifacts**.
6. Windows: unzip, copy the `DKC Lab Auto Key.vst3` folder from `VST3` into
   `C:\Program Files\Common Files\VST3`.
   Mac: unzip both zips, copy the `.vst3` into `~/Library/Audio/Plug-Ins/VST3` and the
   `.component` into `~/Library/Audio/Plug-Ins/Components`.

Mac builds made this way are not notarised, so macOS may block them. If it does, run
`xattr -dr com.apple.quarantine` on each copied plugin in Terminal.

## Using it
Fastest way: drag a WAV, AIFF, MP3, FLAC or OGG file onto the plugin, or press **OPEN FILE**.
It analyses up to the first 10 minutes and turns **HOLD** on. Turn HOLD off to listen live again.
Dragging from inside a DAW's own browser may not work in every DAW; use OPEN FILE or drag from
your computer's file window.

Or listen live:
1. Put it on the track or master that plays your sample.
2. Play at least 15-20 seconds. A part with chords or bass gives the best key reading.
3. Press **HOLD** to freeze the result, **RESET** before a new song, **COPY** to copy key and BPM.
4. If the BPM reads half or double, press **1/2** or **x2**.

Key detection is an estimate. Relative major/minor can be confused, so check "Also check" and use your ears.
Songs that change key or tempo, and drum-only loops (for key), will be less reliable.
The file name has no colon because Windows does not allow it.

## Tests
`cmake -B build -DDKC_BUILD_TESTS=ON`, then build and run `AnalyzerTest`.

## Licence note
Built with JUCE, which is dual licensed (AGPLv3 or the JUCE licence). Check https://juce.com
before you sell or share the plugin.
