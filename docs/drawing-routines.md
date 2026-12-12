# Routine di disegno del motore

> I termini tecnici sono spiegati nel [glossario](glossario.md).

Passo 1 del piano: mappare le 20 routine del motore che programmano il
blitter. Si riproduce con `python3 scripts/blit-survey.py`. Gli indirizzi
si riferiscono a `inputs/bootstrap/relocated.bin` (base `$21000`), non
ancora verificato rispetto a PUAE.

## Lo schermo

- 320 pixel di larghezza, 40 byte per riga, **6 bitplane**. Ogni routine
  cicla sei volte sulla tabella dei puntatori ai plane in `A5+1124`.
- La copper list imposta `BPLCON0 = $6200`: 6 plane lowres senza HAM,
  quindi **Extra Half-Brite**, 64 colori (32 + 32 a metà luminosità).
- `A5` punta al blocco delle variabili globali del motore; `A6` contiene
  `$DFF000`.
- Ogni blit attende che il blitter abbia finito (`BTST #6,DMACONR`) prima
  del successivo. Nulla si basa sul blitter che lavora in parallelo alla CPU.

## Famiglie

| Famiglia | Routine | Cosa fanno |
| --- | --- | --- |
| Shape | `$45c6e`, `$45c76`, `$44d0c` | Disegno mascherato generico (minterm `$CA`, maschera, shape, schermo) con shift orizzontale e clipping. Riceve un descrittore in `A0`. Solo `$45c6e` ha 18 chiamanti. |
| Icone a dimensione fissa | `$41780`, `$4183a`, `$41914`, `$477b4` | Immagini di 48×24 e 48×29 pixel, probabilmente oggetti e ritratti. |
| Testo | `$41082`, `$41110`, `$41218` | Glifi composti in un buffer, poi disegnati con un colore per plane (minterm `$CA`/`$3A`). Due font: alti 5 e 8 pixel. `$41110` riceve gli argomenti sullo stack, quindi il C la chiama direttamente. |
| Riempimenti e pattern | `$4239e`, `$42236`, `$422ec`, `$45ad6`, `$45ade`, `$45b2e` | Rettangoli pieni e pattern di dithering (`$5555`/`$AAAA`, `$8888`/`$2222`). |
| Cancellazioni | `$440a0` | Cancella aree larghe 208 pixel (alte 140 e 42 righe): probabilmente la vista del dungeon. |
| Copie | `$4594a`, `$47482`, `$47538` | Copie di blocchi `A→D` (minterm `$F0`), per esempio da un buffer di lavoro allo schermo. |

## Descrittore di shape (`A0` in `$45c6e`)

| Offset | Significato (dedotto) |
| --- | --- |
| `+0` | Offset nella tabella delle globali: puntatore al banco grafico |
| `+2`, `+6`, `+10` | Offset di immagine, maschera e dimensione del plane nel banco |
| `+14` | `BLTSIZE` precalcolato |
| `+16` | Modulo dello schermo |
| `+18`, `+20` | X e Y sullo schermo |
| `+22` | Flag: bit 0 percorso con clipping, bit 1 ordine immagine/maschera invertito |
| `+26` | Altezza, per il clipping |

## Conseguenza: il blitter può restare

L'uso del blitter è semplice: blit sincroni, minterm standard, nessuna
line mode osservata, nessun trucco con la CPU che lavora in parallelo. Un
**blitter funzionale** in software (eseguito istantaneamente alla
scrittura di `BLTSIZE`, senza timing dei cicli) basta per far girare
queste 20 routine così come sono, tradotte automaticamente.

Amiga RE Kit ne include già uno (`run_blit` in `inputs/main/arek-host`),
insieme a un decoder del display che supporta EHB.

Quindi il lavoro di sostituzione si riduce ancora:

1. **Blitter:** funzionale, già disponibile. Le routine di disegno vengono
   tradotte senza riscriverle.
2. **Display:** a ogni frame, leggere i 6 plane e la palette dalla memoria
   guest e convertirli in un'immagine RGB per macOS.
3. **Il resto:** takeover e interrupt (emulati chiamando i task di frame a
   50 Hz), input e i 4 canali di Paula.

Riscrivere il disegno in C diventa facoltativo: serve solo se in futuro
vorremo cambiare il modo in cui il gioco viene renderizzato (risoluzione
più alta, filtri).

## Verifica nel checkpoint del dungeon

`python3 scripts/check-ehb.py DIR_SESSIONE` (stessa directory del
[confronto del motore](engine-layout.md#confronto-con-puae)) legge la
copper list dalla chip RAM e decodifica lo schermo.

- La copper list attiva comincia a `$056ee4` e scrive `BPLCON0 = $6200`:
  6 plane, lowres, senza HAM, cioè EHB. Finestra `DIWSTRT=$2881`,
  `DIWSTOP=$f0c1`, `DDFSTRT=$38`, `DDFSTOP=$d0`: 320×200.
- I plane stanno a `$1c130`, `$1e070`, `$1ffb0`, `$21ef0`, `$23e30`,
  `$25d70`: distanti `$1f40` = 8.000 byte = 40 byte × 200 righe.
- I 32 registri di colore sono tutti nella lista (RGB a 4 bit).
- Decodificando i 6 plane con la palette si ottiene il 99,20% dei pixel
  del frame di PUAE (63.491 su 64.000). Nota: PUAE dimezza i colori EHB sul
  valore a 8 bit (`(c×17)>>1`), non su quello a 4 bit.
- Restano 509 pixel diversi, sparsi tra le righe 70 e 195. Ipotesi, non
  verificata: cambi di palette a metà quadro fatti dal copper (la lista ha
  molti `WAIT`) e lo sprite del mouse.

## Punti aperti

- Il confronto con PUAE ha confermato lo schermo EHB (vedi sotto). Resta
  da spiegare l'0,8% di pixel diversi (509 su 64.000).
- Verificare che a runtime nessun blit usi la line mode (`BLTCON1` bit 0):
  in diverse routine `BLTCON1` viene calcolato a partire dai registri.
- Mappare i chiamanti C di ogni famiglia per dare un nome alle funzioni
  di gioco (disegno della vista, inventario, messaggi).
