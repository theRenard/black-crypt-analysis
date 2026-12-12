#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
sdk=${ANDROID_HOME:-"$PWD/inputs/android/sdk"}
tools="$sdk/build-tools/36.0.0"
platform="$sdk/platforms/android-36/android.jar"
ndk=${ANDROID_NDK_HOME:-/opt/homebrew/share/android-ndk}
cc="$ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin/aarch64-linux-android26-clang"
out="$PWD/inputs/android/build"
mkdir -p "$out/java" "$out/dex" "$out/lib/arm64-v8a"
if [ ! -f inputs/intro/intro.c ]; then
    sh scripts/probe-intro.sh
fi
"$cc" -std=c11 -O2 -shared -fPIC -DINTRO_LIBRARY -I inputs/intro \
    scripts/probe-intro.c scripts/android/intro-jni.c -o "$out/lib/arm64-v8a/libintro.so"
javac --release 8 -classpath "$platform" -d "$out/java" scripts/android/IntroActivity.java
"$tools/d8" --min-api 26 --lib "$platform" --output "$out/dex" \
    "$out/java/local/blackcrypt/intro/IntroActivity.class"
"$tools/aapt2" link -I "$platform" --manifest scripts/android/AndroidManifest.xml \
    -o "$out/base.apk"
cp "$out/base.apk" "$out/unsigned.apk"
(cd "$out/dex" && zip -q "$out/unsigned.apk" classes.dex)
(cd "$out" && zip -q -0 unsigned.apk lib/arm64-v8a/libintro.so)
"$tools/zipalign" -f -P 16 4 "$out/unsigned.apk" "$out/aligned.apk"
if [ ! -f "$out/debug.keystore" ]; then
    keytool -genkeypair -keystore "$out/debug.keystore" -storepass android -keypass android \
        -alias blackcrypt-intro -dname "CN=Black Crypt Local Development" -keyalg RSA \
        -keysize 2048 -validity 3650
fi
"$tools/apksigner" sign --ks "$out/debug.keystore" --ks-pass pass:android \
    --out "$out/black-crypt-intro.apk" "$out/aligned.apk"
"$tools/apksigner" verify --verbose "$out/black-crypt-intro.apk"
