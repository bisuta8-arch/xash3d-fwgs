#!/bin/bash
set -euo pipefail

echo "Install Android build dependencies"
sudo apt-get update
sudo apt-get install -y clang-12 lld-12 llvm-12 llvm-12-tools p7zip-full wget unzip git

# Keep the compiler/linker versions expected by build_android.sh.
sudo ln -sf /usr/bin/lld-12 /usr/local/bin/lld
sudo ln -sf /usr/bin/ld.lld-12 /usr/local/bin/ld.lld
sudo ln -sf /usr/bin/llvm-ar-12 /usr/local/bin/llvm-ar
sudo ln -sf /usr/bin/llvm-ranlib-12 /usr/local/bin/llvm-ranlib

echo "Download HLSDK"
cd "$GITHUB_WORKSPACE"
git clone --depth 1 --recursive https://github.com/FWGS/hlsdk-xash3d -b mobile_hacks hlsdk

echo "Download and unpack Android SDK"
mkdir -p sdk
pushd sdk
wget -q "https://dl.google.com/android/repository/sdk-tools-linux-4333796.zip" -O sdk.zip
unzip -q sdk.zip
popd

echo "Download all needed tools and NDK"
yes | sdk/tools/bin/sdkmanager --licenses >/dev/null 2>&1 || true
sdk/tools/bin/sdkmanager --install "build-tools;36.0.0" "platform-tools" "platforms;android-36"

# NDK r20b provides the unified LLVM toolchain and libc++ for supported ABIs.
wget -q "https://dl.google.com/android/repository/android-ndk-r20b-linux-x86_64.zip" -O ndk.zip
unzip -q ndk.zip
mv android-ndk-r20b sdk/ndk-bundle

echo "Download Xash3D FWGS Android source"
git clone --depth 1 https://github.com/FWGS/xash3d-android-project -b waf android

# Patch the legacy Android build scripts for current SDK tooling.
python3 - <<'PY'
from pathlib import Path

compile_script = Path("android/compile.sh")
s = compile_script.read_text()
old = '\tif [ "$TOOLCHAIN" = "host" || "$TOOLCHAIN" = "llvm" ]; then'
new = '\tif [ "$TOOLCHAIN" = "host" ] || [ "$TOOLCHAIN" = "llvm" ]; then'
if old not in s:
    raise SystemExit("Expected malformed TOOLCHAIN condition was not found")
s = s.replace(old, new)

# NDK r20b's Clang does not ship Polly; do not pass the obsolete -polly flag.
s = s.replace('ENGINE_FLAGS="--enable-poly-opt"', 'ENGINE_FLAGS=""')
s = s.replace('SDK_FLAGS="--enable-poly-opt"', 'SDK_FLAGS=""')
compile_script.write_text(s)

manifest = Path("android/android/AndroidManifest.xml")
s = manifest.read_text()
if 'android:targetSdkVersion="29"' not in s:
    raise SystemExit("Expected targetSdkVersion 29 was not found")
manifest.write_text(s.replace('android:targetSdkVersion="29"', 'android:targetSdkVersion="36"'))

android_wscript = Path("android/android/wscript")
s = android_wscript.read_text()
if 'target_api = 29' not in s:
    raise SystemExit("Expected Android build target_api 29 was not found")
android_wscript.write_text(s.replace('target_api = 29', 'target_api = 36'))
PY

# The Android helper expects real directories, not symlinks.
rm -rf android/xash3d-fwgs android/hlsdk-xash3d android/xash-extras
mkdir -p android/xash3d-fwgs android/hlsdk-xash3d android/xash-extras
# Exclude build directories only; the source file public/build.h is required.
rsync -a --delete --exclude='.git' --exclude='/android/' --exclude='/sdk/' --exclude='hlsdk' --exclude='xash-extras' --exclude='build*/' "$GITHUB_WORKSPACE/" android/xash3d-fwgs/
rsync -a --delete --exclude='.git' "$GITHUB_WORKSPACE/hlsdk/" android/hlsdk-xash3d/
rsync -a --delete --exclude='.git' "$GITHUB_WORKSPACE/xash-extras/" android/xash-extras/
