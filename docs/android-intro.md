# Title probe for Android arm64-v8a

> Technical terms are explained in the [glossary](glossary.md).

You need a JDK, Android SDK Platform 36 and Build Tools 36.0.0, plus the Android
NDK (r30 in the local build). Set `ANDROID_HOME` and `ANDROID_NDK_HOME`
if they differ from the paths in the build script. The APK supports Android
8.0 (API 26) and later.

```sh
sh scripts/probe-intro.sh
sh scripts/build-intro-android.sh
adb install -r inputs/android/build/black-crypt-intro.apk
```

Open **Black Crypt Intro** and select both `bcdfq` and `bcdfr` in the
system picker. They are found in `BlackCrypt/data/` inside the original archive.
The APK is signed locally with a debug key and contains no game files. It imports the
two selected files for later launches. The SHA-256 checks identify the
archive version used for the translation.

The debug APK was built and its signature verified. Installation and execution
were postponed when the work moved to macOS.
