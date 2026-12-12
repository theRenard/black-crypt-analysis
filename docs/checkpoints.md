# Checkpoint PUAE e memoria guest

> I termini tecnici sono spiegati nel [glossario](glossario.md).

## Riprendere la creazione dei personaggi

Il replay degli input raggiunge la schermata originale di Character Generation a
2.900 frame. Catturala in una directory nuova usando le directory di riferimento
`system/` e `save/` del replay del dungeon.

```sh
party=$(mktemp -d inputs/checkpoints/party-state.XXXXXXXX)
cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save "$party/"
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out "$party" --frames 2900 --inputs scripts/scenarios/enter-dungeon.json \
    --save-state "$party/party.state" --memory 0:0x100000 --memory 0x980000:0x80000
sh scripts/play-macos.sh --checkpoint "$party/party.state" "$party"
```

La cattura include il frame originale, i registri della CPU e i due
intervalli di memoria. Una nuova esecuzione headless di PUAE ha ripristinato la schermata
di Character Generation e RetroArch ha registrato un ripristino riuscito su macOS.

Per confrontare ripristini indipendenti, esegui quanto segue due volte. Ogni esecuzione
usa la propria copia della directory di salvataggio del checkpoint.

```sh
restored=$(mktemp -d inputs/checkpoints/party-restored.XXXXXXXX)
cp -R "$party/system" "$party/save" "$restored/"
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out "$restored" --load-state "$party/party.state" --frames 12 \
    --memory 0:0x100000 --memory 0x980000:0x80000
```

Nel test registrato, le due esecuzioni ripristinate coincidevano su tutti i 206.640 pixel
RGB, sui registri della CPU e su entrambi i dump di memoria. Il frame ripristinato e
il frame catturato prima del salvataggio differivano di 270 pixel. Confronta le esecuzioni
allo stesso offset di frame dopo il ripristino.

## Riprendere il dungeon registrato

Il checkpoint locale è `inputs/checkpoints/dungeon.state`. Contiene
lo stato macchina serializzato di PUAE. Tieni insieme a esso il `.state.json`
associato e la directory del checkpoint. Il gioco scrive anche normali file Amiga,
che il launcher copia in una directory di sessione RetroArch separata.

```sh
sh scripts/play-macos.sh --checkpoint inputs/checkpoints/dungeon.state \
    inputs/checkpoints/original
```

Questo carica il checkpoint in RetroArch usando core, ROM e
archivio del gioco locali. Apre una sessione isolata con i propri file di salvataggio e
log. Il launcher verifica i valori SHA-256 di core e archivio registrati al
momento della cattura. Lo stato macchina grezzo è legato alla build di PUAE usata qui.

## Cattura e ispezione

L'esempio usa il core e le directory di riferimento indicate nel README.
Parti da una `inputs/checkpoints/original/` nuova che contenga il
contenuto di riferimento di `system/` e una directory `save/` con i file
di supporto di WHDLoad. Esegui il replay degli input per l'archivio locale.

```sh
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out inputs/checkpoints/original --frames 8501 \
    --inputs scripts/scenarios/enter-dungeon.json \
    --save-state inputs/checkpoints/dungeon.state \
    --memory 0:0x100000 --memory 0x980000:0x80000
```

Il dump `memory-000000-100000.bin` copre il primo MiB di memoria
guest. `memory-980000-80000.bin` copre l'intervallo che contiene il
programma padre, le librerie e lo stato dei processi in questa esecuzione di riferimento.
`session-registers.json` contiene il program counter e D0–D7/A0–A7,
e `session.png` è il frame. In Ghidra usa un loader raw con
l'indirizzo iniziale presente nel nome del file di memoria come base. Per dare
un'occhiata veloce all'entry del padre nel dump alto:

```sh
xxd -s 0x5dec0 -l 64 inputs/checkpoints/original/memory-980000-80000.bin
```

Usa una directory di output nuova con copie sia di `system/` sia di `save/`
del checkpoint prima di ricaricare con il driver headless.

```sh
mkdir -p inputs/checkpoints/resumed
cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save \
    inputs/checkpoints/resumed/
python3 scripts/reference.py session 'Black Crypt.lha' \
    --out inputs/checkpoints/resumed --load-state inputs/checkpoints/dungeon.state \
    --frames 12 --memory 0:0x100000 --memory 0x980000:0x80000
```

Le righe di input sono `[first_frame, end_frame, device, key, value]`. Il
frame finale è escluso. I numeri di frame sono relativi all'esecuzione e partono
da zero in una sessione ripristinata. Il mouse è il device 2. I tasti 0, 1 e 2
sono il delta orizzontale, il delta verticale e il pulsante sinistro.

L'immagine del dungeon coincideva byte per byte dopo il ripristino e l'esecuzione di
12 frame senza input. Un secondo controllo ha ripristinato lo stesso stato in due
processi nuovi, ha applicato un identico movimento del mouse ed eseguito 30
frame. I due screenshot risultanti, gli snapshot dei registri della CPU ed entrambi
i dump di memoria coincidevano byte per byte. L'immagine dopo il movimento differiva
da quella del checkpoint originale. Questo verifica la ripetibilità del replay
per il percorso testato. La parità completa di CPU/RAM a ogni checkpoint tra PUAE
e codice nativo resta un controllo di accettazione separato.

Il probe nativo dell'avvio e dell'handshake del party si esegue con
`sh scripts/probe-main.sh`. Vedi il [trace dell'avvio e la mappatura degli hunk](amiga-research.md)
per il percorso nativo attuale e per i punti in cui l'originale e il probe usano
indirizzi guest diversi.
