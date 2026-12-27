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
NDK_BUNDLE="ndk-bundle"
if [[ "$ANDROID_NDK_VER" == "r10e" ]]; then
    NDK_BUNDLE=""
fi
sdk/tools/bin/sdkmanager --install "build-tools;29.0.1" "platform-tools" "platforms;android-29" $NDK_BUNDLE

if [[ "$ANDROID_NDK_VER" == "r10e" ]]; then
    wget -q "https://dl.google.com/android/repository/android-ndk-r10e-linux-x86_64.zip" -O ndk.zip
    unzip -q ndk.zip
    mv android-ndk-r10e sdk/ndk-bundle
fi

echo "Download Xash3D FWGS Android source"
git clone --depth 1 https://github.com/FWGS/xash3d-android-project -b waf android
# Fix a malformed test in the upstream Android helper (POSIX sh).
sed -i 's/if \[ "$TOOLCHAIN" = "host" || "$TOOLCHAIN" = "llvm" \]; then/if [ "$TOOLCHAIN" = "host" ] || [ "$TOOLCHAIN" = "llvm" ]; then/' android/compile.sh
pushd android

mv xash3d-fwgs xash3d-fwgs-sub
ln -s "$GITHUB_WORKSPACE" xash3d-fwgs

mv hlsdk-xash3d hlsdk-xash3d-sub
ln -s "$GITHUB_WORKSPACE/hlsdk" hlsdk-xash3d

mv xash-extras xash-extras-sub
ln -s "$GITHUB_WORKSPACE/xash-extras" xash-extras

popd
