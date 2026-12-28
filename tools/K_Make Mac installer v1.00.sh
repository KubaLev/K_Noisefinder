#!/bin/bash
# Makes "Install K_Noisefinder.pkg", a normal macOS installer for the VST3 and the AU, and the zip for a friend.
#   bash "K_Make Mac installer v1.00.sh" <folder with K_Noisefinder.vst3 and K_Noisefinder.component> <READ ME.txt> <the zip to make>
set -e
IN=$1; NOTE=$2; ZIP=$3; T=$(mktemp -d); F="$T/K_Noisefinder for Mac"; mkdir -p "$F" "$T/res"
one() {      # one <bundle> <its folder on the Mac> <name>
  mkdir -p "$T/$3"; ditto "$IN/$1" "$T/$3/$1"; xattr -cr "$T/$3/$1"; codesign --verify --deep --strict "$T/$3/$1"
  pkgbuild --analyze --root "$T/$3" "$T/$3.plist" > /dev/null
  plutil -replace 0.BundleIsRelocatable -bool NO "$T/$3.plist"; plutil -replace 0.BundleIsVersionChecked -bool NO "$T/$3.plist"      # always into the plugin folder, and an older copy is always replaced
  pkgbuild --root "$T/$3" --component-plist "$T/$3.plist" --install-location "$2" --identifier "k.noisefinder.$3" --version 1.0.0 "$T/$3.pkg" > /dev/null
}
one K_Noisefinder.vst3 "/Library/Audio/Plug-Ins/VST3" vst3
one K_Noisefinder.component "/Library/Audio/Plug-Ins/Components" au
cat > "$T/res/welcome.html" <<'H'
<html><body style="font-family:-apple-system,sans-serif;font-size:13px"><p>This installs K_Noisefinder, an instrument for your music program (VST3 and Audio Unit).</p><p>Close your music program first.</p></body></html>
H
cat > "$T/res/done.html" <<'H'
<html><body style="font-family:-apple-system,sans-serif;font-size:13px"><p>K_Noisefinder is installed.</p><p>Open your music program and look for <b>K_Noisefinder</b> under instruments (maker: Slavic Uncle). If it's missing, scan for new plugins or restart the Mac.</p></body></html>
H
cat > "$T/d.xml" <<'X'
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>K_Noisefinder</title>
  <welcome file="welcome.html"/><conclusion file="done.html"/>
  <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <domains enable_localSystem="true" enable_currentUserHome="false" enable_anywhere="false"/>
  <allowed-os-versions><os-version min="11.0"/></allowed-os-versions>
  <choices-outline><line choice="vst3"/><line choice="au"/></choices-outline>
  <choice id="vst3" title="VST3" description="For Ableton Live, Cubase, FL Studio, Studio One, REAPER and others."><pkg-ref id="k.noisefinder.vst3"/></choice>
  <choice id="au" title="Audio Unit" description="For Logic and GarageBand."><pkg-ref id="k.noisefinder.au"/></choice>
  <pkg-ref id="k.noisefinder.vst3">vst3.pkg</pkg-ref><pkg-ref id="k.noisefinder.au">au.pkg</pkg-ref>
</installer-gui-script>
X
productbuild --distribution "$T/d.xml" --package-path "$T" --resources "$T/res" "$F/Install K_Noisefinder.pkg" > /dev/null
cp "$NOTE" "$F/READ ME.txt"; ditto -c -k --keepParent "$F" "$ZIP"; ls -l "$ZIP"
