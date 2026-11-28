#!/bin/sh
# Needs: Xcode command line tools, CMake, Git
set -e
cd "$(dirname "$0")"
cmake -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --config Release --parallel
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components"
cp -R "build/DKCAutoKey_artefacts/Release/VST3/DKC Lab Auto Key.vst3" "$HOME/Library/Audio/Plug-Ins/VST3/"
cp -R "build/DKCAutoKey_artefacts/Release/AU/DKC Lab Auto Key.component" "$HOME/Library/Audio/Plug-Ins/Components/"
echo "Installed. Rescan plugins in your DAW."
