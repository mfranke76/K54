#!/bin/bash
echo "K-54 Synth wird entfernt (dein Mac-Passwort wird abgefragt)."
echo "Eigene Presets in ~/Music/Keller54 bleiben erhalten."
echo ""
sudo rm -rf "/Library/Audio/Plug-Ins/Components/K-54 Synth.component" \
            "/Library/Audio/Plug-Ins/VST3/K-54 Synth.vst3" \
            "/Applications/K-54 Synth.app"
rm -rf "$HOME/Library/Audio/Plug-Ins/Components/K-54 Synth.component" \
       "$HOME/Library/Audio/Plug-Ins/VST3/K-54 Synth.vst3"
sudo pkgutil --forget de.keller54.k54s >/dev/null 2>&1
killall -9 AudioComponentRegistrar 2>/dev/null
echo "Fertig. K-54 Synth wurde entfernt."
