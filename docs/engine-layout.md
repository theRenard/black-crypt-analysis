# Struttura del motore: logica di gioco in C e layer hardware in assembly

> I termini tecnici sono spiegati nel [glossario](glossario.md).

Analisi statica dell'immagine del motore `bcdft` decompressa
(`inputs/bootstrap/relocated.bin`, 166.676 byte, base `$21000`).
Si riproduce con `python3 scripts/engine-survey.py`. L'immagine proviene
dall'esecuzione sintetica del bootstrap e non è ancora stata confrontata
con la memoria di PUAE.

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

## Punti aperti

- Le ~100 funzioni C non raggiunte staticamente: trovare le tabelle di
  puntatori.
- Le 12 word non decodificabili raggiunte dal flusso: probabilmente dati
  dopo le jump table nella regione assembly.
- Gli altri moduli (`bcdfp` creazione del party, `bcdfu`) richiedono la
  stessa analisi.
