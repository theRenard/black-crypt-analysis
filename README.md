# Black Crypt, port nativo universale

> I termini tecnici sono spiegati nel [glossario](docs/glossario.md).

L'obiettivo del progetto è un port nativo e multipiattaforma (tramite SDL) della versione
Amiga completa, che includa gli asset dall'archivio WHDLoad locale e salvi
su normali file. Il primo bersaglio verificato è macOS Apple Silicon. Il [piano di progetto](docs/project-plan.md) riporta
l'approccio tecnico, i controlli di accettazione e il passaggio di consegne da `bcdfp`.
L'attuale percorso giocabile
usa il gioco originale tramite PUAE. Il [probe del titolo su Android](docs/android-intro.md)
è in pausa.

La [ricerca Amiga e la traccia del titolo](docs/amiga-research.md) individuano il primo
percorso del titolo nell'esecuzione WHDLoad completa. L'eseguibile principale è
`BlackCrypt/data/BlackCrypt`. Carica e chiama `bcdfq`, che apre
`bcdfr`. Il bootstrap `bcdft` descritto più sotto è stato verificato separatamente.

## Stato del port

Il motore del dungeon (`bcdft`) è tradotto in C e gira in una finestra SDL
(`sh scripts/build-sdl.sh --saves DIR`): vista, movimento, audio, file e cambio
di livello dalle scale funzionano nel checkpoint del dungeon; manca ancora
l'avvio da zero. Vedi lo stato in [project-plan.md](docs/project-plan.md) e il
[diario](docs/diario/README.md).

## Giocare la copia locale su macOS

Con RetroArch e il suo core PUAE arm64 installati, questo comando avvia
l'archivio locale in una finestra di gioco usando i file WHDLoad e Kickstart
esistenti. Il launcher tiene configurazione e salvataggi in `inputs/play/`.

```sh
sh scripts/play-macos.sh
# Oppure indica un archivio in un altro percorso.
sh scripts/play-macos.sh "/path/to/Black Crypt.lha"
```

I percorsi predefiniti corrispondono a questo Mac. Se serve, sovrascrivi `RETROARCH_APP`, `PUAE_CORE` o
`WHDLOAD_DIR`. Il launcher usa l'emulazione e apre il programma originale completo.
Tiene i salvataggi di gioco in `inputs/play/save/PUAE/WHDSaves/`. Il prototipo
nativo del titolo descritto più sotto apre una propria finestra AppKit.

Verificato in PUAE su questo Mac: titolo, menu principale, creazione del party, salvataggio
nello slot A e ricaricamento di quel salvataggio nel dungeon. L'esecuzione nel dungeon conferma anche quando
l'originale avvia `bcdft`. [Note sulla traccia del gioco completo](docs/amiga-research.md#dal-titolo-a-un-dungeon-giocabile)


## Riprendere il dungeon di riferimento

```sh
sh scripts/play-macos.sh --checkpoint inputs/checkpoints/dungeon.state \
    inputs/checkpoints/original
```

Vedi [Checkpoint PUAE e memoria guest](docs/checkpoints.md) per registrare,
ripristinare e ispezionare una sessione da riga di comando.

## Avvio nativo e handshake del party

```sh
sh scripts/probe-main.sh
```

La build diagnostica esegue il parent tradotto, l'intro e l'inizio del
modulo di creazione del party dall'archivio locale. Scrive il titolo e il
primo menu principale in `inputs/main/title.ppm` e `inputs/main/menu.ppm`.
Poi seleziona **Create New Party** con un evento Intuition scriptato.
Il parent e il child tradotti si scambiano i messaggi di avvio e di display.
Il probe termina dopo che il child conferma il contesto di display. La
schermata di creazione dei personaggi e il dungeon nativo sono ancora in sviluppo.
Vedi l'[avvio del party misurato](docs/amiga-research.md#la-creazione-del-party-parte-in-un-processo-separato).

## Prototipo nativo del titolo

Il codice C condiviso esegue l'intro tradotta di `bcdfq` usando `bcdfq` e
`bcdfr` dall'archivio locale. Legge la grafica tramite i binding DOS
ed esegue le routine originali della palette e i 96 blit
che disegnano il logo di Black Crypt. Inizializza un piccolo ambiente di
display host all'ingresso dell'intro. L'avvio completo tramite l'eseguibile parent,
l'audio dell'intro, il menu interattivo e il gameplay sono fuori da questo prototipo.

### macOS arm64

```sh
sh scripts/probe-intro.sh --show
```

Questo compila e apre `inputs/intro/black-crypt`, che mostra il titolo
in una finestra AppKit. Ometti `--show` per un'esecuzione da riga di comando. Entrambi i punti
di ingresso scrivono `inputs/intro/frame.ppm` e `inputs/intro/raven.ppm`.

Il titolo corrisponde in tutti i 64.000 pixel al riferimento PUAE dopo aver ritagliato
i bordi e rimosso il raddoppio orizzontale dei pixel. Con Pillow installato,
riproduci il confronto dopo aver generato il [frame di riferimento](#emulazione-di-riferimento-e-confronto).

```sh
python3 - <<'PY2'
from PIL import Image, ImageChops

native = Image.open("inputs/intro/frame.ppm").convert("RGB")
original = Image.open("inputs/reference/original-title.png").crop((40, 18, 680, 218))
original = original.resize((320, 200), Image.Resampling.NEAREST).convert("RGB")
if ImageChops.difference(native, original).getbbox() is not None:
    raise SystemExit("Native title differs from PUAE")
print("64,000 pixels match")
PY2
```

## Input

L'archivio WHDLoad locale ha superato il controllo di integrità di 7-Zip. Tieni i file del gioco nella directory ignorata `inputs/` e i progetti Ghidra locali in `ghidra/`.

```sh
7zz t "/path/to/Black Crypt.lha"
7zz l "/path/to/Black Crypt.lha"
```

| Membro dell'archivio | Osservazione |
| --- | --- |
| `BlackCrypt/data/BlackCrypt` | 12.700 byte. Header Amiga Hunk. Contiene riferimenti a `bcdft`, `dos.library`, `graphics.library` e `intuition.library`. |
| `BlackCrypt/data/bcdft` | 85.684 byte. Header Amiga Hunk. Caricato e avviato dall'eseguibile principale. |
| `BlackCrypt/BlackCrypt.Slave` | 5.896 byte. Header Amiga Hunk e firma WHDLoad. |

## Risultati sull'avvio

Entrambi gli eseguibili sono stati importati correttamente con il loader Amiga Hunk di Ghidra 12.0.1. Gli indirizzi seguenti provengono da quell'import di `BlackCrypt`.

- La stringa `bcdft` a `0x00220540` è referenziata a `0x0021f0e8` e `0x0021f6b0`. Entrambi i punti chiamano l'helper a `0x0021f9d2`.
- A `0x0021f9f0` l'helper passa il nome del file in `D1` a `dos.library/LoadSeg`. Se il caricamento riesce, passa la segment list restituita in `D3` a `dos.library/CreateProc` a `0x0021fa1c`, con priorità 0 e uno stack di 4 KiB.
- L'[autodoc di CreateProc](https://developer.amigaos3.net/autodocs/dos.library/CreateProc.html) specifica che l'esecuzione parte dal primo hunk della segment list. L'entry point e lo scambio di messaggi lato parent sono descritti più sotto.

Il progetto Ghidra locale è `ghidra/projects/BlackCrypt.gpr`. Questi risultati derivano dall'analisi statica.

### Avvio del child e scambio di messaggi

```mermaid
flowchart LR
    A["BlackCrypt"] -->|"LoadSeg e CreateProc"| B["bcdft · hunk di ingresso da 80 byte"]
    B -->|"Chiamata indiretta"| C["bcdft · secondo hunk di codice"]
    A -->|"PutMsg verso la porta del child"| D["Porta messaggi del child"]
    A -->|"WaitPort poi GetMsg"| E["Porta di ricezione del parent"]
```

Gli indirizzi sono quelli dell'import di Ghidra. I due programmi usano spazi di indirizzi separati in Ghidra, quindi i loro indirizzi possono sovrapporsi.

| Programma e indirizzo | Osservazione statica |
| --- | --- |
| `bcdft` · `0x0021f00e` | Chiama indirettamente un secondo hunk di codice. L'helper a `0x0021f03c` segue la segment list e converte i BPTR AmigaDOS in indirizzi in byte. |
| `bcdft` · `0x00251ad0` | Il secondo hunk di codice legge il grande hunk di dati e contiene un ciclo che somma le basi dei segmenti agli offset in memoria. È un indizio di rilocazione a runtime. |
| `bcdft` · `0x0021f01e` | Chiama `exec.library/FreeMem` in un ciclo dopo il ritorno del secondo hunk di codice. |
| `BlackCrypt` · `0x0021fa58` | Chiama `exec.library/PutMsg` con la porta restituita da `CreateProc`. |
| `BlackCrypt` · `0x0021f9aa`, `0x0021f9bc` | Chiama `WaitPort` e `GetMsg` sulla porta di ricezione del parent. L'helper di avvio poi controlla un valore a 16 bit all'offset `0x14` del messaggio ricevuto. |

Il grande hunk di dati è di 84.976 byte nell'import di Ghidra. La sua codifica e l'entry point del codice preparato a runtime restano da verificare. Il codice lato child che gestisce il messaggio di avvio deve ancora essere individuato.

[Tabella dei vettori della Exec library](https://arisamiga.github.io/amiga-bootcamp/14_references/exec_lvo_table/)

### Esperimento di traduzione nativa

Amiga RE Kit 1.11.2 ha tradotto in C un programma 68000 sintetico di tre istruzioni. Clang ha prodotto un eseguibile Mach-O arm64, che è stato eseguito e ha lasciato in D0 il valore atteso di 43.

Per l'input `bcdft` locale, il kit ha letto tutti e sette gli hunk. La sua scansione approfondita delle firme non ha trovato blocchi Bytekiller o Atomik verificati.

La traduzione del bootstrap ha richiesto target espliciti per sei chiamate indirette e una dichiarazione esterna per la chiamata Exec `FreeMem` di Amiga. Con queste annotazioni, il kit ha generato C per 389 istruzioni su cinque entry. Clang lo ha compilato in un object Mach-O arm64. L'object richiede ancora un binding runtime Amiga per `FreeMem`. L'ambiente del processo, l'entry point spacchettato e la schermata di avvio restano da verificare.

[Amiga RE Kit](https://github.com/smikes75/amiga-re-kit)

## Probe riproducibili del bootstrap

Il bootstrap del child ora gira come C tradotto su macOS arm64. Il probe costruisce
una segment list AmigaDOS sintetica a partire dai sette hunk del `bcdft` locale.
Esegue l'unpacker, conserva per l'ispezione la memoria passata a `FreeMem` e
cattura il suo passaggio di controllo. Un secondo probe traduce l'entry rilocata e la esegue
attraverso il codice di avvio iniziale fino alla prima chiamata non supportata su questo percorso.

Esegui dalla root del repository con Amiga RE Kit 1.11.2, Python 3.11+, 7-Zip
(`7zz`, se devi estrarre l'archivio) e Apple Clang. Usa `AREK` per sovrascrivere
l'eseguibile locale del Kit se necessario.

```sh
# Se l'archivio è altrove, estrai solo bcdft prima di lanciare la probe.
# 7zz x -y -oinputs "/path/to/Black Crypt.lha" BlackCrypt/data/bcdft
mkdir -p inputs/bootstrap
sh scripts/probe-bootstrap.sh > inputs/bootstrap/probe.log 2>&1

# Per rilanciare i due eseguibili Mach-O per macOS dopo la generazione:
inputs/bootstrap/probe inputs/bootstrap/before.bin inputs/bootstrap/after.bin
inputs/bootstrap/probe-startup inputs/bootstrap/before.bin
```

Lo script genera entrambe le traduzioni C e un ADF diagnostico nella
directory ignorata `inputs/`. L'ADF avvia il bootstrap 68000 originale con gli
stessi indirizzi dei segmenti, registri dati e indirizzi azzerati (tranne A7) e
la stessa Exec base sintetica dell'host C. Il suo veneer Exec `FreeMem` ritorna subito
così gli hunk rilocati possono essere ispezionati.

### Emulazione di riferimento e confronto

L'archivio WHDLoad completo e l'ADF diagnostico sono stati eseguiti separatamente in PUAE.
Usa il core PUAE arm64 locale e copia i tuoi file Kickstart e WHDLoad
nella directory di riferimento ignorata. Lo script usa di default il percorso
del core RetroArch installato, con `--core` per sovrascriverlo. La cattura
del bootstrap controlla l'hash della build del core perché usa i registri
68000 interni e il dispatcher degli opcode del core.

```sh
whd="$HOME/Documents/RetroArch/saves/PUAE/WHDLoad"
ref=inputs/reference
mkdir -p "$ref/system" "$ref/save"
cp -R "$whd" "$ref/save/"
cp "$whd/Devs/Kickstarts/kick40068.A1200" "$ref/system/kick40068.A1200"
cp "$whd/Devs/Kickstarts/kick40068.A1200" "$ref/system/kick31.rom"
cp "$whd/Devs/Kickstarts/kick34005.A500" "$ref/system/kick34005.A500"
cp "$whd/Devs/Kickstarts/kick34005.A500" "$ref/system/kick13.rom"
python3 scripts/reference.py title "Black Crypt.lha" > "$ref/title.log"
python3 scripts/reference.py bootstrap inputs/bootstrap/bootstrap.adf > "$ref/bootstrap.log"
python3 - <<'PY'
from pathlib import Path

native = Path("inputs/bootstrap/after.bin").read_bytes()
for address, length in ((0x021000, 166676), (0x04A000, 40808), (0x055000, 4)):
    emulated = Path(f"inputs/reference/capture-{address:06x}.bin").read_bytes()
    if len(emulated) != length or emulated != native[address:address + length]:
        raise SystemExit(f"Divergence in hunk at {address:06x}")
    print(f"{address:06x}: {length} bytes match")
PY
```

Nell'ADF diagnostico, PUAE ha catturato l'`RTS` a `0x02003a` con
`A7 = 0x01f000` e tutti gli altri registri dati/indirizzi a zero, poi ha osservato
`PC = 0x021000`. La prima istruzione alla destinazione è
`JMP $04911a.l`. Tutti i 207.488 byte dei tre hunk confrontati corrispondono
all'esecuzione C. La traccia dell'emulatore è stata presa nell'ambiente
dell'ADF diagnostico. L'esecuzione WHDLoad ha prodotto separatamente `original-raven.png` e
`original-title.png` rispettivamente ai frame 400 e 1450. Sono i
riferimenti visivi per una futura esecuzione nativa.

[Documentazione del core PUAE](https://docs.libretro.com/library/puae/)

### Stato delle piattaforme

| Piattaforma | Verificato | Da fare |
| --- | --- | --- |
| macOS Apple Silicon | Entrambi gli eseguibili diagnostici arm64 del bootstrap del child sono stati eseguiti. Il probe di avvio è arrivato a `exec.library/FindTask` a `0x04924a` con `A1 = 0`. | Stato del processo Amiga e delle porte messaggi, esecuzione del parent, chiamate AmigaOS e hardware fino al rendering, e cattura nativa. |
| Android arm64-v8a | Entrambi i diagnostici del bootstrap del child sono stati cross-linkati come eseguibili PIE Android AArch64 con NDK r30 e API minima 21. | Esecuzione del diagnostico del bootstrap del child su hardware Android. |

```sh
# Usa aarch64-linux-android21-clang dal tuo NDK locale.
ndk_clang=/opt/homebrew/share/android-ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin/aarch64-linux-android21-clang
"$ndk_clang" -std=c11 -O2 -I inputs/bootstrap scripts/probe-bootstrap.c \
    -o inputs/bootstrap/probe-android
"$ndk_clang" -std=c11 -O2 -I inputs/bootstrap -DSTARTUP scripts/probe-bootstrap.c \
    -o inputs/bootstrap/probe-startup-android
```

Per proseguire l'esperimento isolato su `bcdft`, riprendi dalla chiamata tradotta
`FindTask(NULL)`. Il codice rilocato esamina
l'offset `0xac` del processo restituito e, in un ramo, usa la porta messaggi incorporata
all'offset `0x5c`. Ricostruisci lo stato del processo a questa chiamata nell'esecuzione
parent/child prima di implementarla. Il probe attuale fornisce un
handle `dos.library` sintetico e un'arena di allocazione limitata al probe.
Il prototipo nativo dell'intro descritto sopra arriva al titolo senza eseguire questo bootstrap del child.
