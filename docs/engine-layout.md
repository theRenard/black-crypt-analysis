# Struttura del motore: logica di gioco in C e layer hardware in assembly

> I termini tecnici sono spiegati nel [glossario](glossario.md).

Analisi statica dell'immagine del motore `bcdft` decompressa
(`inputs/bootstrap/relocated.bin`, 166.676 byte, base `$21000`).
Si riproduce con `python3 scripts/engine-survey.py`. L'immagine proviene
dall'esecuzione sintetica del bootstrap ed è stata confrontata con la
memoria di PUAE (vedi [Confronto con PUAE](#confronto-con-puae)).

## Struttura

| Intervallo | Contenuto |
| --- | --- |
| `$21000`–`$3b710` | C compilato: 198 prologhi `LINK`. 98 sono raggiunti dal flusso statico; gli altri sono presumibilmente chiamati tramite puntatori a funzione. |
| `$3b710`–`$3eae4` | Stringhe e tabelle (90% stampabili): nomi degli oggetti, messaggi. |
| `$3eae4`–`$49b14` | Assembly scritto a mano: argomenti nei registri, prologhi `MOVEM`, `A6 = $DFF000`. |

Corrisponde alla descrizione di Rick Johnson del 2003: logica di gioco in
C, con il layer 68000 di Ben Gokey per disegno, blitting e suono.

## Il layer hardware

- **Takeover:** `$3eed0` salva lo stato del sistema operativo, disabilita
  interrupt e DMA, installa i propri vettori di livello 2 e 3 e configura
  le CIA. `$3ef7a` ripristina tutto.
- **Interrupt di frame:** `$3f928` esegue 11 task a ogni vertical blank,
  concatenati con `PEA`/`RTS`. Gestiscono aggiornamenti della copper list,
  palette, input (CIA, mouse), timer e audio.
- **Audio:** `$3fef0` avvia campioni sui 4 canali di Paula a partire da
  una tabella di trigger per canale. Sembrano effetti sonori, non un
  player musicale.
- **Blitter:** 294 scritture di registri in circa 25 routine. Disegnano
  muri, oggetti, sprite e testo.
- **Input:** `$407dc` legge il pulsante di fuoco; `$404e2` e `$40008`
  gestiscono tastiera e mouse.

## Numeri dell'interfaccia

| Misura | Valore |
| --- | --- |
| Routine assembly raggiunte | 207 (6.298 istruzioni) |
| Entry point assembly chiamati dal C | 120 |
| Routine che accedono direttamente all'hardware | 39 (2.112 istruzioni) |
| Accessi all'hardware | blitter 294, DMA/interrupt 59, CIA 10, copper 5, audio 1 blocco |

## Conseguenze per il port

Solo le 39 routine hardware richiedono un sostituto per macOS. Si
dividono in cinque famiglie: disegno col blitter, display (copper,
palette, bitplane), trigger audio, input e interrupt/timing. Tutto il
resto, cioè la logica in C e l'assembly che si limita a calcolare, può
passare per la traduzione automatica.

I 120 entry point C→assembly sono il confine da tracciare in PUAE:
registri degli argomenti, buffer ed effetti sullo schermo.

## Confronto con PUAE

Si riproduce così, partendo dal checkpoint del dungeon
([workflow](checkpoints.md)):

```sh
d=inputs/checkpoints/dungeon-mem
mkdir -p $d && cp -R inputs/checkpoints/original/system inputs/checkpoints/original/save $d/
python3 scripts/reference.py session 'Black Crypt.lha' --out $d \
    --load-state inputs/checkpoints/dungeon.state --frames 1 \
    --memory 0:0x200000 --memory 0x980000:0x80000
python3 scripts/compare-engine.py $d
```

- Nel checkpoint il motore sta a `$057100`, non a `$021000`: tutti gli
  indirizzi assoluti del probe sono spostati di `$36100`.
- Il 97,08% dei byte coincide. Le differenze sono rilocazioni a 32 bit
  (indirizzo + `$36100`), 81 byte nel C con lo schema `$08` → `$00` e
  1.504 byte nell'assembly, in gruppi (il più grande: 1.400 byte a
  `$4323c`).
- Gli 81 byte nel C sono sempre la word di estensione di una `move.l
  (d,a0,d0.w)`, dove il bit 11 (indice long) è spento in PUAE: sembra una
  patch dello slave WHDLoad (l'indice usa solo la word bassa). Da
  confermare leggendo lo slave.
- I gruppi nell'assembly sembrano variabili scritte a runtime dentro
  l'immagine, non codice modificato. Da confermare.
- Testi: nessuna differenza.

Conseguenza: per il port va usata l'immagine **come è in PUAE** (con le
patch), non quella sintetica, oppure applicare le patch.

## Traduzione in C

`sh scripts/translate-engine.sh` traduce il motore **come sta in PUAE**
(`$057100`–`$07fc14`, con le patch) in `inputs/engine/engine.c` con
`arek recomp`. Lo script lavora a passaggi: ogni rifiuto di `arek recomp`
elenca le frontiere, `scripts/engine-flow.py` le risolve e si ripete.

| Frontiera | Come si risolve |
| --- | --- |
| Switch del compilatore (`cmpi` + tabella di word + `jmp d(pc,d0)`) | 16 tabelle lette dalla RAM, passate a `--indirect` |
| `jsr (a0)`, `jmp (a0)`, `jsr (0,a0,d0)` | 5 siti risolti a runtime (`--dynamic`) |
| `jsr (-N,a6)` | 24 chiamate di libreria, ognuna uno stub `lib_mN` |

Punti di ingresso: ogni prologo `LINK` più i 783 puntatori a codice
trovati da `arek roots` (893 in tutto).

Risultato: 161.558 righe di C, 3 passaggi. Compila (circa 26 secondi) e si
collega con `scripts/engine-stubs.c`, i cui stub per ora si fermano con un
messaggio. Il runtime del kit contiene già il blitter e i registri custom:
non serve riscriverli. `scripts/engine-smoke.c` carica la RAM del
checkpoint e controlla il codice in memoria; **non esegue ancora nulla del
motore**, quindi la traduzione non è verificata.

Gli stub condividono il numero di spostamento tra librerie (per esempio
`-30` è `Supervisor` in exec e `Open` in dos): il runtime vero dovrà
guardare `a6`.

## Primo frame del dungeon

`scripts/engine-frame.c` (compilato da `translate-engine.sh`) carica nel
motore tradotto la RAM del checkpoint (chip e slow RAM), azzera la vista
nel buffer di disegno e chiama `f_059e46`, la routine C che disegna la
vista (`link a5,#-42`, un argomento word, chiama `$7a1a0` per pulire e poi
le routine di disegno). Va chiamata con `a4 = $9e9c06` (la base dei dati
del C, scritta da `lea $9e9c06,a4` a `$07f298`) e con uno stack valido.

Il doppio buffer sta nelle variabili dell'assembly (`a5 = $9ebb70`, letto
da `$077a9e`): `(1124,a5)` punta alla tabella dei plane su cui si disegna
(`$105b0`…), `(1128,a5)` a quella visibile (`$1c130`…).

Risultato con argomento `1`, confrontando con il frame di PUAE
(`python3 scripts/frame-image.py inputs/engine inputs/checkpoints/dungeon-mem OUT.png`):

- la routine ritorna con lo stack bilanciato, in circa 1,17 milioni di
  cicli;
- nella vista (x 16–207, y 0–139) 25.717 pixel su 26.880 sono identici:
  muri, soffitto, pavimento e l'ornamento centrale;
- gli 1.163 pixel diversi stanno tutti in un riquadro (x 77–127, y 58–84):
  è l'oggetto sul pavimento, che questa routine non disegna;
- nelle prime due colonne di byte (x 0–15, righe 0–139) il buffer contiene
  rumore: da capire se è un residuo che la routine non sovrascrive o un
  errore del blitter funzionale con le maschere di bordo;
- pannelli e barra dei personaggi (fuori dalla vista) non cambiano.

Con argomento `0` la routine non termina (resta in un'attesa, da
capire: probabilmente un test di vertical blank o di un flag scritto da un
interrupt che qui non gira).

## Punti aperti

- Le ~100 funzioni C non raggiunte staticamente: trovare le tabelle di
  puntatori.
- Le 12 word non decodificabili raggiunte dal flusso: probabilmente dati
  dopo le jump table nella regione assembly.
- Gli altri moduli (`bcdfp` creazione del party, `bcdfu`) richiedono la
  stessa analisi.
