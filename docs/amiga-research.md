# Reverse engineering su Amiga e il percorso fino al titolo di Black Crypt

> I termini tecnici sono spiegati nel [glossario](glossario.md).

## Cosa insegnano i progetti Amiga

- **Turrican II.** Il playbook dell'Amiga RE Kit descrive come tracciare la catena
  di boot, confrontare ogni stadio scompattato con la RAM dell'emulatore e poi tradurre
  il codice residente e gli overlay. Un confronto che parte da uno stato catturato può
  non vedere i difetti di avvio, perché la cattura contiene già lo stato inizializzato.
  Anche Black Crypt va verificato partendo da un avvio a freddo.
  [Amiga RE Kit rebuild playbook](https://github.com/smikes75/amiga-re-kit/blob/main/docs/REBUILD-PLAYBOOK.md)
- **Superfrog.** Il Kit attribuisce a questo lavoro il lettore di Hunk e gli
  strumenti di confronto a livello di byte. Per Black Crypt, usa le basi reali dei segmenti
  lette dalla segment list emulata, riloca gli hunk locali a quegli
  indirizzi e confronta codice e dati prima di usarli come input per la
  traduzione. I due hunk possono essere molto distanti nella memoria guest.
  [Amiga RE Kit module provenance](https://github.com/smikes75/amiga-re-kit#modules)
- **Ambermoon.** L'analisi del codice originale documenta un flusso di lavoro con Ghidra e FS-UAE
  per ricondurre gli indirizzi live al modulo caricato.
  Ambermoon.net è una reimplementazione in C# che offre esempi utili di come
  documentare formati dei dati e comportamento del gioco. Il metodo applicabile qui è
  correlare un punto noto del runtime originale con il disassemblato locale.
  [Guida al reverse engineering](https://github.com/kermitfrog/Amiga-Re-Engineering)
  · [Ricerca sul gioco originale](https://github.com/Pyrdacor/Ambermoon)
  · [Implementazione in C#](https://github.com/Pyrdacor/Ambermoon.net)

## Cosa contiene questo archivio

`Black Crypt.lha` è un archivio LHA che contiene un'installazione WHDLoad
basata su file. Estrai i membri prima di classificarli. L'icona di Workbench
indica WHDLoad come tool e specifica `SLAVE=BlackCrypt.Slave`.
Lo slave è un modulo WHDLoad di caricamento e patch. La directory del gioco contiene
cinque file con header di eseguibili Amiga Hunk validi, verificati con Amiga RE Kit:
`BlackCrypt`, `bcdfp`, `bcdfq`, `bcdft` e `bcdfu`. I soli nomi dei file
non indicano l'ordine di avvio. La pagina pubblica di WHDLoad documenta questa installazione
e la sua dipendenza da Kickstart 1.3.
[Black Crypt WHDLoad install](https://www.whdload.de/games/BlackCrypt.html)
· [WHDLoad programming documentation](https://www.whdload.de/docs/en/howto.html)

L'archivio locale ha SHA-256
`b858537c2515e6f793136f72d7024e0c4d2fe9062a9e359a3e0d7af1d7f6c82e`.

## Esecuzione verificata fino al titolo

Un'esecuzione completa in PUAE dell'archivio WHDLoad ha registrato questa sequenza. I numeri
di frame possono variare tra un'esecuzione e l'altra. Gli indirizzi sono indirizzi runtime del guest.

| Evento | Posizione | Osservazione |
| --- | --- | --- |
| WHDLoad installa il gioco sotto Kickstart 1.3 | `0x9fe29e` | `LoadSeg("BlackCrypt")` |
| Parte l'eseguibile principale | `0x9ddec0` | Entry di `BlackCrypt/data/BlackCrypt` |
| L'eseguibile principale carica l'intro | `0x9de9c4` | `LoadSeg("bcdfq")`, al primo hunk di codice + `0xb04` |
| L'eseguibile principale chiama l'intro | `0x9de9ec` | `JSR (A1)` a hunk + `0xb2c`, destinazione `0x9e1b58`, argomento `A0 = 0x9e0ff4` |
| L'intro apre un file di dati | `0x9e1ee6` | `Open("bcdfr")` dall'hunk di codice di `bcdfq` |
| PUAE produce i frame di riferimento | Frame 400 e 1450 | Crediti Raven e titolo di Black Crypt |

Nell'esecuzione fino al titolo non è stata osservata alcuna chiamata che carichi `bcdft` fino al frame 1450.
Questo stabilisce il percorso per questo archivio e per lo scenario senza input.
L'esperimento precedente su `bcdft` resta un test di bootstrap verificato
in un ambiente sintetico. Inoltre, lo slave WHDLoad locale
ha una routine di patch all'offset di codice `0x1338` che sostituisce un handoff di bootstrap
di `bcdft` corrispondente con un salto al codice dello slave. Il test isolato su ADF
non ha questa patch.

Il probe nativo del titolo ora esegue l'intro `bcdfq` attraverso i suoi
cambi di palette e 96 blit. Il risultato a 320×200 coincide con PUAE pixel per
pixel. Usa uno stato del display inizializzato dall'host all'entry dell'intro.

Il trace completo dell'archivio registra lo stato all'entry e ogni distinto punto di chiamata
a libreria relativo ad A6 nel padre prima che chiami `bcdfq`. Nell'esecuzione
registrata, l'avvio comincia con `OldOpenLibrary("dos.library")` di Exec a
`0x9e07aa`, `AllocMem` a `0x9e0802` e `FindTask` a `0x9e086c`.
Le chiamate successive configurano file, grafica e Intuition. `LoadSeg("bcdfq")`
resta a `0x9de9c4`. Il loader qui sotto ha riprodotto i 12.496 byte di codice
e i 360 byte di dati del padre all'entry.

```sh
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/BlackCrypt
ghidra/arek-env/bin/arek hunk load inputs/BlackCrypt/data/BlackCrypt \
    --base 0x9ddec0 0x9e0f98 0x9e1108 -o inputs/reference/live-parent
cmp inputs/reference/blackcrypt-code.bin inputs/reference/live-parent_0_9ddec0.bin
cmp inputs/reference/blackcrypt-data.bin inputs/reference/live-parent_1_9e0f98.bin
```

## Dal titolo a un dungeon giocabile

Una seconda esecuzione in PUAE ha provato **Create New Party**, **Enter Crypt** e
**Save As Game A**. Dopo il clic sul prompt per iniziare, ha raggiunto il
dungeon con party, inventario e controlli di movimento visibili. Una nuova
sessione dell'emulatore ha caricato lo stesso slot ed è tornata nel dungeon. Il
test ha usato una propria directory di salvataggio. Questo trace esteso ha osservato
`LoadSeg("bcdft")` a `0x9de8b0`, dopo il salvataggio del party e prima che
comparisse il dungeon. Il suo offset nell'hunk di codice del padre è `0x09f0`.
Fa parte dell'avvio del gioco completo fino al gameplay.

Per la build nativa macOS, le milestone sono:

1. Eseguire il padre tradotto dalla sua entry fino al percorso del titolo già
   verificato. Confrontare le chiamate di libreria e gli argomenti dell'intro con PUAE.
2. Eseguire il menu e la creazione del party, poi avviare il processo `bcdft`
   tradotto con lo scambio di messaggi Exec misurato durante l'ingresso nel dungeon.
3. Confrontare con l'originale una sequenza nel dungeon con movimento, inventario, combattimento,
   audio e un ciclo completo di salvataggio/caricamento. Estendere i
   confronti all'intera campagna e al finale prima di considerare
   completo il gioco nativo.

## La creazione del party parte in un processo separato

Il clic registrato nel menu seleziona **Create New Party**. Nell'esecuzione originale
completa, l'eseguibile principale chiama `LoadSeg("bcdfp")` a `0x9de8b0` e crea
il processo **BC Game** con uno stack da 4 KiB a `0x9de8dc`. PUAE ha catturato
le entry del figlio a `0x9e1b88` (codice), `0x9e71a0` (dati), `0x9e12a8`
(BSS). Tutti i 25.756 byte di codice e dati coincidevano con il file locale rilocato a
quelle basi. Il processo figlio ha una porta a Process + 92 e un puntatore
CLI nullo.

Il padre invia un messaggio di startup a quella porta. Il figlio crea
`BCSub` e invia a `BCMain` un messaggio di 28 byte con codice 4 all'offset
`0x14`. Il padre risponde con codice 6 e invia a `BCSub` il suo contesto
di display da 98 byte. Il figlio riceve entrambi i messaggi e risponde al
messaggio di contesto. Nel messaggio di contesto, l'offset `0x14` fa parte
del puntatore alla bitmap. Confronta quel campo come puntatore tra layout
di memoria diversi invece di interpretarlo come codice di messaggio.

Il probe nativo riproduce questo scambio con uno scheduler cooperativo
che riprende il codice tradotto su ciascuno stack guest. L'hunk di codice del figlio
parte da `0x650000`, lasciando spazio per l'intro all'interno del layout
fisso del probe. Padre e figlio usano campi e code di messaggi guest reali,
e sono le routine originali a decidere cosa inviare dopo. Il
visualizzatore AppKit dell'intro è ancora il probe separato limitato al titolo. Il
probe integrato usa clic scriptati. Dopo aver ricevuto il contesto di
display, il figlio richiede `GAMEDISK1:` e il padre risponde attraverso
le stesse porte Exec. Il figlio poi apre e legge la risorsa `bcdfo` da 63.010 byte
nella chip memory del guest. Il probe termina alla Close di DOS
(PC guest `0x6521b2`) prima della configurazione del custom chipset.

L'originale chiama Read di DOS a `0x9e3d2e` e Close di DOS a
`0x9e3d3a`. I due probe esportano il buffer guest reale come
`bcdfp-bcdfo.bin`. PUAE lo colloca a `0x05bb58` e il probe tradotto
a `0x05c588`. Tutti i 63.010 byte coincidono tra queste
allocazioni. Questo confronto copre il caricamento della risorsa. La schermata
del party e il comportamento del chipset sono fuori dall'attuale probe nativo.

```sh
python3 scripts/reference.py launch 'Black Crypt.lha' --out inputs/reference \
    --frames 4101 --inputs scripts/scenarios/enter-dungeon.json \
    > inputs/reference/party-trace.log
sh scripts/probe-main.sh
cmp inputs/reference/bcdfp-bcdfo.bin inputs/main/bcdfp-bcdfo.bin
```

## Riprodurre il trace

Usa il core PUAE e le directory di riferimento documentate nel
[README](../README.md#emulazione-di-riferimento-e-confronto). Log, frame
e memoria catturata vengono generati sotto `inputs/`, che è ignorata.

```sh
7zz x -y -oinputs 'Black Crypt.lha' BlackCrypt/data/bcdfq BlackCrypt/data/bcdfr
python3 scripts/reference.py launch 'Black Crypt.lha' > inputs/reference/launch.log
ghidra/arek-env/bin/arek hunk load inputs/BlackCrypt/data/bcdfq \
    --base 0x9e1b58 0x057000 -o inputs/reference/title-verified
cmp inputs/reference/bcdfq-code.bin inputs/reference/title-verified_0_9e1b58.bin
cmp inputs/reference/bcdfq-data.bin inputs/reference/title-verified_1_057000.bin
```

I due confronti hanno trovato corrispondenza su tutti i 5.284 byte di codice e su tutti gli 81.700 byte
di dati. Se gli indirizzi dei segmenti cambiano, usa gli indirizzi di entry e dei dati
registrati nel trace e aggiorna i nomi dei file generati nei controlli.
