# Probe del titolo per Android arm64-v8a

> I termini tecnici sono spiegati nel [glossario](glossario.md).

Servono JDK, Android SDK Platform 36 e Build Tools 36.0.0, più l'Android
NDK (r30 nella build locale). Imposta `ANDROID_HOME` e `ANDROID_NDK_HOME`
se differiscono dai percorsi nello script di build. L'APK supporta Android
8.0 (API 26) e successivi.

```sh
sh scripts/probe-intro.sh
sh scripts/build-intro-android.sh
adb install -r inputs/android/build/black-crypt-intro.apk
```

Apri **Black Crypt Intro** e seleziona sia `bcdfq` sia `bcdfr` nel
selettore di sistema. Si trovano in `BlackCrypt/data/` dentro l'archivio originale.
L'APK è firmato localmente in debug e non contiene file del gioco. Importa i
due file selezionati per gli avvii successivi. I controlli SHA-256 identificano
la versione dell'archivio usata per la traduzione.

L'APK di debug è stato compilato e la sua firma verificata. Installazione ed esecuzione
sono state rimandate quando il lavoro si è spostato su macOS.
