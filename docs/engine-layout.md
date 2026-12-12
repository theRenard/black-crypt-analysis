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
- **tutti i 64.000 pixel dello schermo coincidono con PUAE**: muri,
  soffitto, pavimento, l'oggetto sul pavimento, la striscia di sinistra,
  pannelli e barra dei personaggi (questi ultimi non sono ridisegnati da
  questa routine, ma restano uguali);
- il disegno usa pochi blit (36 in tutto) per le forme mascherate; il
  grosso della vista è copiato dalla CPU.

**Un errore del runtime del kit, trovato e corretto.** Nella prima
versione mancavano l'oggetto e una striscia di 16 pixel a sinistra. Non
erano routine non chiamate: il blitter funzionale del kit maschera i
puntatori a 19 bit (`& 0x7fffe`, cioè 512 KB di chip RAM, come l'OCS) e
qui la chip RAM è da 2 MB. Le forme con sorgente sopra 512 KB (qui
`$0a0350`, `$0c2a66`) venivano lette da `$020350` e `$042a66`.
`translate-engine.sh` sostituisce la maschera con `MEMSZ - 2`.
`scripts/blit-test.c` ripete uno di quei blit da solo e lo confronta con
il modello `(A&B)|(~A&C)`.

Con argomento `0` la routine non termina (resta in un'attesa, da
capire: probabilmente un test di vertical blank o di un flag scritto da un
interrupt che qui non gira). Il driver risponde `0` ("non gestito") a ogni
lettura di registro custom non modellato.

## Frontend SDL

`sh scripts/build-sdl.sh` compila `scripts/engine-sdl.c` (SDL2) sul motore
tradotto e apre una finestra con la vista del dungeon. Frecce sinistra e
destra girano il gruppo (scrivono la direzione, `a4 + 5956`) e richiamano la
routine di disegno, `R` ridisegna, `Esc` esce. Con `--screenshot F.bmp
--turn N` disegna un frame e salva l'immagine senza aprire la finestra.

- Tutto ciò che tocca il sistema passa da SDL: finestra, texture, tastiera,
  file. Il motore tradotto non conosce macOS, quindi lo stesso codice si
  compila su Windows e Linux con `sdl2-config`.
- La conversione dello schermo legge i 6 plane dal buffer di disegno
  (tabella a `(1124,a5)`) e la palette dai registri `COLORxx` della copper
  list a `$056ee4`; l'half-bright dimezza il valore a 8 bit, come PUAE.
- Le quattro direzioni dal checkpoint danno viste diverse e plausibili
  (corridoio, muri, apertura buia). Non sono confrontate con PUAE: l'unico
  riferimento pixel per pixel resta il frame del checkpoint.
- **Non è ancora un gioco**: manca il ciclo principale, gli interrupt a
  50 Hz, l'input del gioco vero e l'audio. La finestra chiama a mano la
  routine di disegno.

## Ciclo di gioco

- Avvio: `$057100` salta a `$07f21a` (startup C), che chiama `main` (`$06425c`) e poi `$06450c`, `$071810` (prepara la schermata del dungeon) e `$0647d8`, il dispatcher degli eventi.
- Coda eventi: `$077024` accoda (d0 = tipo, d1 = codice; posizione del mouse da `266,a5` e `268,a5`), `$076e06` ritira. La coda sta in `318,a5`, indici in `322`, `324`, contatore in `326`. Quando è vuota il gioco aspetta a `$076e50`.
- Comandi del pannello: tabella a `344,a5`, 10 byte per riquadro (x1, y1, x2, y2, codice a +8, maschera tasti a +9). Il click sinistro ha maschera `$20`.
- Interrupt: `$075a28` mette in coda 11 task e li esegue a catena. Il flag di attesa dei cambi buffer è `1133,a5`.
- Nel frontend (`engine-sdl.c`) l'handler gira ogni 14.000 istruzioni tradotte, con INTENA a `$c020`, e il passo di gioco finisce quando si arriva a `$076e50` con la coda vuota.
- I comandi di movimento (`$064a3e`) aspettano un timer del gioco: se è occupato vanno in coda (`7868,a4`). Un passo deve durare qualche decina di quadri VBL (30 nel frontend) perché il comando parta.
- Nella finestra il gioco avanza in tempo reale (un quadro ogni 20 ms, mai più veloce del tempo reale); con `--press right,up,up` si provano i tasti a intervalli di 1 s anche senza schermo (`SDL_VIDEODRIVER=dummy`).
- Lo schermo da mostrare dopo un passo è il buffer visibile (`1128,a5`), non quello di disegno.

## Audio

- Task del VBL `$075ff0`: stati dei 4 canali a `$076080` (2 richiesta, 1 avvia, 0 silenzio); tabelle a `$076084` e `$076094`; banco campioni a `(40,a5)`. Richieste di suono: `$07dd64` e `$07ddee`.
- Il frontend segue i registri AUD di Paula e mescola a 44.100 Hz stereo (canali 0 e 3 a sinistra, 1 e 2 a destra). `--wav FILE` registra, `--sound ID,VOL,CANALE` prova un suono.

## Dimensioni della traduzione

- `translate-engine.sh` traduce due volte: la prima con tutti gli ingressi, poi `prune-roots.py` toglie quelli che sono etichette di case dentro un'altra funzione (e senza chiamanti né puntatori) e traduce di nuovo. 427.549 righe diventano 310.726.
- Tutto lo script dura circa 15 secondi con `-O0`; `OPT=-O1` ottimizza ma compila per circa 8 minuti.

## Chiamate di libreria

- Gli stub `lib_mN` chiamano `amiga_call(m, N)` (frontend); `a6` dice la libreria: exec `$9d5276`, dos `$9d9cc0`, intuition `$9d8d24`, graphics `$9d6e1e` (valori di questo checkpoint).
- Gestite: dos Open/Close/Read/Write/Seek/Lock/UnLock/DupLock/CurrentDir/IoErr/Delay; exec AllocMem/FreeMem/OpenLibrary/OldOpenLibrary/CloseLibrary. Le altre stampano "non gestita" e restituiscono 0.
- File: letture dai salvataggi poi dai dati (`--data`, `--saves`), scritture nei salvataggi. `--selftest` prova il livello.
- Messaggi di exec: `PutMsg` -366, `GetMsg` -372, `ReplyMsg` -378, `WaitPort` -384, con le liste delle porte nella memoria del gioco. I messaggi verso la porta del padre (`rd32(A4+7764)`) li serve `server_message`: registra il comando (`BC_TRACE=1`), scrive 6 a `msg+20` e rimanda il messaggio alla porta di risposta (`msg+14`). Comandi visti: 0, 1, 3, 8, 9, 10; il 10 ha parola e stringa (testo del pannello, solo registrato).
- Il cambio di livello apre `TempDungeons` (serve nei salvataggi, `--saves`) e il file dati del livello (`bcdfc`).
- Le routine che usano i file: lettura di livelli `f_06f952`, `f_074cc8`, `f_074e16`, `f_078f7e`; scritture `f_07010e` e simili; cambio livello `f_071678`.

## Mappa del dungeon

- Celle: tabella a `$9e643c`, 4 byte ciascuna, indice `y*64+x`; i 12 bit bassi sono il numero dell'oggetto (0 = niente).
- Oggetti: tabella a `$9e2d8c`, 20 byte ciascuno; byte 5 tipo, byte 7 numero collegato (non è per forza un livello), parole a +8, +12, +14, +16.
- Posizione e direzione del gruppo: `A4+5952` è la riga (y), `A4+5954` la colonna (x), `A4+5956` la direzione. Direzioni: 0 sud (y+1), 1 est (x+1), 2 nord (y-1), 3 ovest (x-1). Prima di una correzione gli strumenti li avevano scambiati.
- Oggetti di una cella: lista concatenata (parola a +18, 12 bit bassi). Tipo a +5: 17 muro/porta, 18 trasportatore (teletrasporto o scala), 20 variante. Per il tipo 18: parola +10 = 0 se attivo, +12 e +14 coordinate di arrivo, +16 sottotipo (2 e 3 fanno cambiare livello se il byte +7 non è zero, 4 solo sposta), byte +7 livello di destinazione.
- La scala del livello nel checkpoint: cella x=49, y=23 (oggetto 225, destinazione livello 2). Altri trasportatori senza livello: (5,18), (37,28).
- `engine-sdl --explore`, `--probe` e `--enter X,Y` provano senza finestra; `--go X,Y` entra nella cella e lascia lo stato per `--screenshot`.
- Cambio di livello verificato dalla scala (49,23): arrivo in x=27, y=20, tabella delle celle cambiata.

## Punti aperti

- Le ~100 funzioni C non raggiunte staticamente: trovare le tabelle di
  puntatori.
- Le 12 word non decodificabili raggiunte dal flusso: probabilmente dati
  dopo le jump table nella regione assembly.
- Gli altri moduli (`bcdfp` creazione del party, `bcdfu`) richiedono la
  stessa analisi.
