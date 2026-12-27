#!/bin/bash
set -euo pipefail

export ANDROID_SDK_HOME=$GITHUB_WORKSPACE/sdk
export ANDROID_NDK_HOME=$ANDROID_SDK_HOME/ndk-bundle
export ANDROID_NDK_ROOT=$ANDROID_NDK_HOME

pushd android
if [[ "$GH_CPU_ARCH" == "32" ]]; then
	export ARCHS="armeabi-v7a x86"
elif [[ "$GH_CPU_ARCH" == "64" ]]; then
	export ARCHS="aarch64 x86_64"
elif [[ "$GH_CPU_ARCH" == "32&64" ]]; then
	export ARCHS="armeabi armeabi-v7a x86 aarch64 x86_64"
fi

export API=21
export TOOLCHAIN=llvm
# Use the target compiler and binutils supplied by the Android NDK.
sh compile.sh release

if [[ ! -f xashdroid.apk ]]; then
	echo "Android build completed without producing xashdroid.apk; see the compile.sh/Waf errors above." >&2
	exit 1
fi

if [[ "$GH_CPU_ARCH" == "64" ]]; then
	mv xashdroid.apk ../xashdroid-64.apk
else
	mv xashdroid.apk ../xashdroid-32.apk
fi
