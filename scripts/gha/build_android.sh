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

# The legacy Android project produces a v1-only SHA-1 signed APK.
# Re-sign it with a stable debug key and modern APK Signature Schemes so
# Android 16 accepts it. This is a public test key, not a production key.
APKSIGNER="$ANDROID_SDK_HOME/build-tools/36.0.0/apksigner"
KEYSTORE="$RUNNER_TEMP/xash3d-debug.keystore"
if [[ ! -x "$APKSIGNER" ]]; then
	echo "Android apksigner not found: $APKSIGNER" >&2
	exit 1
fi
mkdir -p "$RUNNER_TEMP"
base64 --decode "$GITHUB_WORKSPACE/scripts/gha/android-debug.keystore.b64" > "$KEYSTORE"
"$APKSIGNER" sign \
	--ks "$KEYSTORE" \
	--ks-key-alias xash3d-debug \
	--ks-pass pass:android \
	--key-pass pass:android \
	--v1-signing-enabled true \
	--v2-signing-enabled true \
	--v3-signing-enabled true \
	--v4-signing-enabled false \
	--out xashdroid-signed.apk \
	xashdroid.apk
"$APKSIGNER" verify --verbose --print-certs xashdroid-signed.apk
mv xashdroid-signed.apk xashdroid.apk

if [[ "$GH_CPU_ARCH" == "64" ]]; then
	mv xashdroid.apk ../xashdroid-64.apk
else
	mv xashdroid.apk ../xashdroid-32.apk
fi
