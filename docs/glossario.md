# Glossario

Spiegazioni brevi dei termini tecnici usati nel diario e nelle note.
Le voci sono raggruppate per argomento. Le immagini sono schemi
illustrativi, non grafica del gioco; si rigenerano con
`python3 scripts/make-glossary-images.py`.

## L'Amiga e il suo hardware

### Amiga

Famiglia di computer Commodore (1985–1996), molto diffusa in Europa per
i giochi. Black Crypt gira sui modelli con chipset originale, come
l'Amiga 500. La sua forza erano i chip dedicati alla grafica e al suono,
che lavorano accanto al processore.

### 68000

Il processore dell'Amiga, un Motorola 68000 a circa 7 MHz. Il gioco è
scritto in istruzioni per questo processore; un Mac Apple Silicon usa
invece istruzioni [arm64](#arm64), quindi il codice va tradotto o emulato.

### Chipset

I chip custom dell'Amiga: **Agnus** (accesso alla memoria, con dentro
[blitter](#blitter) e [copper](#copper)), **Denise** (produce
l'immagine) e **Paula** (audio, dischi, interrupt). Il processore li
comanda scrivendo nei loro [registri](#registri-custom).

### Registri custom

Indirizzi di memoria speciali, a partire da `$DFF000`, che non
contengono dati ma comandano i chip: scrivere un valore in un registro
avvia un'operazione o cambia un'impostazione. Nel codice di Black Crypt
il registro `A6` punta quasi sempre a `$DFF000`.

### Chip RAM

La parte di memoria che i chip custom possono leggere e scrivere da soli.
Schermo, grafica e suoni devono stare lì perché blitter, Denise e Paula
li vedano.

### DMA

*Direct Memory Access*: un chip legge o scrive la memoria da solo, senza
il processore. Sull'Amiga quasi tutto passa dal DMA: lo schermo, il
blitter, l'audio.

### Blitter

Il chip che copia e combina blocchi di memoria grafica molto più in
fretta del processore. Riceve fino a tre sorgenti (A, B, C) e scrive il
risultato in una destinazione (D). Black Crypt lo usa per disegnare muri,
oggetti, mostri e testo.

![Il blitter combina maschera, forma e sfondo](./img/blitter-cookie-cut.svg)

### Minterm

Il valore che dice al [blitter](#blitter) come combinare le sorgenti A,
B e C, bit per bit. Per esempio `$F0` copia A così com'è, mentre `$CA`
fa il disegno mascherato dell'immagine sopra: dove la maschera è piena
prende la forma, altrove lascia lo sfondo. È anche detto *cookie-cut*.

### Maschera

Un'immagine a due colori (pieno o vuoto) che indica quali pixel di una
forma vanno disegnati. Serve a disegnare oggetti di forma irregolare
sopra uno sfondo senza coprirlo con un rettangolo.

### Copper

Un piccolo coprocessore che esegue una lista di istruzioni (la
*copper list*) sincronizzata con il [pennello](#raster) dello schermo.
Può cambiare colori e impostazioni a una certa riga. Black Crypt lo usa
per impostare lo schermo e la palette.

### Paula

Il chip del suono: 4 canali che riproducono campioni digitali a 8 bit
direttamente dalla [chip RAM](#chip-ram). Black Crypt lo usa per gli
effetti sonori.

### CIA

Due chip di supporto (*Complex Interface Adapter*) che gestiscono
tastiera, joystick, pulsanti del mouse, porte e timer.

## Lo schermo

### Raster

L'immagine sullo schermo a tubo catodico veniva disegnata da un pennello
elettronico, riga per riga, dall'alto in basso. I chip dell'Amiga sono
sincronizzati con questo pennello.

### Frame

Un'immagine completa dello schermo. In Europa (PAL) lo schermo si
ridisegna 50 volte al secondo, quindi un frame dura 1/50 di secondo.

### Vertical blank

Il breve momento in cui il pennello torna dall'ultima riga alla prima e
non disegna nulla (in breve VBL). È il momento giusto per aggiornare lo
schermo senza sfarfallii; l'Amiga genera un [interrupt](#interrupt) a
ogni vertical blank.

![Frame e vertical blank](./img/frame-vbl.svg)

### Bitplane

Il modo in cui l'Amiga memorizza le immagini. Invece di un byte per
pixel, l'immagine è divisa in più "piani": ogni piano contiene un bit
per pixel, e i bit dello stesso pixel presi da tutti i piani formano il
numero del suo colore. Con *n* piani si hanno 2ⁿ colori. Black Crypt usa
6 bitplane.

![Come i bitplane formano i colori](./img/bitplane.svg)

### Palette

La tabella dei colori in uso. L'Amiga originale ha 32 registri di
colore, ognuno con 4 bit per rosso, verde e blu (4096 colori possibili).
Il numero calcolato dai [bitplane](#bitplane) sceglie un colore nella
palette.

### EHB

*Extra Half-Brite*: una modalità con 6 bitplane. I primi 5 scelgono uno
dei 32 colori della palette; il sesto, se acceso, mostra lo stesso
colore a metà luminosità. Così si hanno 64 colori con soli 32 registri.
È la modalità che usa Black Crypt.

![La palette Extra Half-Brite](./img/ehb.svg)

### Lowres

La risoluzione bassa dell'Amiga, 320 pixel per riga, quella usata da
quasi tutti i giochi.

### Sprite

Piccole immagini che i chip sovrappongono allo schermo da soli, senza
toccare i bitplane, come il puntatore del mouse.

### Dithering

Alternare pixel di due colori in uno schema fitto (per esempio a
scacchiera) per far sembrare un colore intermedio o un'area velata.
Alcune routine di Black Crypt riempiono rettangoli con questi schemi.

## Il codice

### Binario

Il programma in forma eseguibile, cioè le istruzioni macchina che il
processore legge. Di Black Crypt abbiamo solo il binario, non il codice
sorgente scritto dai programmatori.

### Assembly

Il linguaggio più vicino alla macchina: ogni riga è un'istruzione del
processore. Lo strato hardware di Black Crypt è scritto a mano in
assembly 68000.

### C compilato

Codice scritto nel linguaggio C e trasformato in istruzioni macchina da
un compilatore. Si riconosce nel binario da schemi ripetitivi, come il
[prologo](#prologo) `LINK` all'inizio di ogni funzione. La logica di
gioco di Black Crypt è C compilato.

### Prologo

Le prime istruzioni di una funzione, che preparano lo spazio per le sue
variabili. I compilatori C dell'epoca usavano l'istruzione `LINK`; il
codice assembly scritto a mano di solito usa `MOVEM` per salvare i
registri.

### Registro

Una piccola cella di memoria dentro il processore. Il 68000 ne ha 8 per
i dati (`D0`–`D7`) e 8 per gli indirizzi (`A0`–`A7`). Le routine
assembly ricevono spesso i loro argomenti nei registri.

### Routine

Un pezzo di codice con un compito preciso, chiamato da altre parti del
programma; nel C si chiama *funzione*.

### Entry point

L'indirizzo da cui parte l'esecuzione di un programma o di una routine.

### Puntatore a funzione

Un indirizzo di routine salvato in memoria e chiamato più tardi,
invece di essere scritto direttamente nell'istruzione di chiamata.
L'analisi statica non sa dove porta finché non si trova la tabella che
lo contiene: per questo circa 100 funzioni C restano da collegare.

### Jump table

Una tabella di indirizzi usata per saltare a una routine scelta in base
a un numero, come uno `switch` del C.

### Interrupt

Un segnale che interrompe il processore per eseguire subito una routine
speciale (il *gestore*), per esempio a ogni [vertical
blank](#vertical-blank) o quando si preme un tasto. Poi il programma
riprende da dove era.

### Takeover

Quando un gioco spegne il sistema operativo e prende il controllo
diretto dei chip, installando i propri gestori di interrupt. Black Crypt
lo fa con la routine `$3eed0` e ripristina tutto con `$3ef7a`.

### Hunk

Il formato dei file eseguibili di AmigaOS: il programma è diviso in
blocchi (*hunk*) di codice, dati o spazio vuoto, che il sistema carica
in memoria e collega tra loro.

### Rilocazione

Quando un programma viene caricato a un indirizzo diverso da quello
previsto, gli indirizzi scritti al suo interno vanno corretti. Il
caricatore di AmigaOS lo fa con le tabelle contenute negli
[hunk](#hunk).

### Decompressore

Codice che espande dati compressi. Il motore di Black Crypt (`bcdft`) è
salvato compresso: un piccolo decompressore lo espande in memoria prima
di eseguirlo.

### Overlay

Un pezzo di programma caricato da disco solo quando serve, per
risparmiare memoria. Black Crypt carica così l'intro, la creazione del
party e il motore del dungeon.

### Processo

Un programma in esecuzione gestito dal sistema operativo. Black Crypt
avvia la creazione del party e il motore come processi separati, che
parlano con il programma principale scambiandosi messaggi.

## AmigaOS

### AmigaOS

Il sistema operativo dell'Amiga. È fatto di **librerie** (exec, dos,
graphics, intuition…) che i programmi chiamano per aprire file, finestre,
allocare memoria.

### Kickstart

La ROM dell'Amiga che contiene il nucleo di AmigaOS. Gli emulatori ne
hanno bisogno per avviare i programmi.

### Libreria

Una raccolta di funzioni di sistema. I programmi la aprono e chiamano le
sue funzioni a un offset fisso, per esempio `JSR -30(A6)`. Il motore di
Black Crypt chiama 29 funzioni di sistema diverse.

### Exec, DOS, Intuition

Le librerie principali di AmigaOS: **exec** gestisce memoria, processi
e messaggi; **dos** i file; **intuition** finestre, schermi e input.

### WHDLoad

Un programma che permette di installare su hard disk i giochi Amiga
nati per floppy. Il nostro archivio di Black Crypt è una versione
WHDLoad: contiene i file del gioco e un piccolo programma (lo *slave*)
che lo adatta.

### ADF

*Amiga Disk File*: l'immagine di un floppy Amiga in un file.

## Strumenti e metodo

### Emulatore

Un programma che imita un altro computer, chip per chip, così il
software originale ci gira sopra senza modifiche. Funziona bene ma il
gioco resta "chiuso": non si può cambiare né migliorare facilmente.

### PUAE

L'emulatore Amiga che usiamo, sotto forma di *core* per RetroArch. È il
nostro riferimento: ogni risultato del port si confronta con quello che
fa il gioco originale in PUAE.

### RetroArch

Un'applicazione che fa da contenitore comune per molti emulatori
(*core*), con gestione di finestre, controlli e salvataggi.

### Checkpoint

Uno stato completo dell'emulatore salvato in un file (detto anche *save
state*): processore, memoria, chip. Permette di ripartire esattamente
da un punto del gioco, per esempio dentro il dungeon, e di leggere la
memoria in quel momento.

### Trace

La registrazione di cosa succede durante l'esecuzione: quali istruzioni,
quali chiamate di sistema, quali valori. Serve a capire il percorso del
programma e a confrontarlo con il port.

### Probe

Un piccolo programma di prova che esegue una parte del gioco tradotto e
si ferma in un punto preciso, per verificare che fin lì tutto
corrisponda all'originale.

### Reverse engineering

Ricostruire come funziona un programma partendo dal binario, senza
avere il codice sorgente.

### Disassemblatore

Uno strumento che trasforma i byte del binario in istruzioni
[assembly](#assembly) leggibili.

### Ghidra

Uno strumento gratuito di reverse engineering della NSA: disassembla e
prova a ricostruire il codice in forma simile al C.

### Amiga RE Kit

Un insieme di strumenti per il reverse engineering di giochi Amiga:
legge gli [hunk](#hunk), disassembla, traduce il codice 68000 in C e
confronta i risultati con l'emulatore. È la base del nostro lavoro.

### Analisi statica

Studiare il binario senza eseguirlo, seguendo le istruzioni e i salti.
È veloce ma non vede ciò che si decide solo durante l'esecuzione, come i
[puntatori a funzione](#puntatore-a-funzione). Il contrario è l'analisi
dinamica, con [trace](#trace) ed emulatore.

### Ricompilazione statica

Tradurre in anticipo, una volta per tutte, il codice di una macchina in
codice per un'altra, invece di interpretarlo istruzione per istruzione
mentre gira come fa un emulatore. È la tecnica di progetti come
[N64Recomp](#n64recomp) e quella che usiamo noi: il 68000 diventa C, il
C diventa [arm64](#arm64).

### Runtime

Il codice di supporto che il gioco tradotto si aspetta di trovare: la
memoria dell'Amiga simulata, le funzioni di sistema usate, il blitter
software, la conversione dello schermo, l'audio.

### Blitter funzionale

Una versione software del [blitter](#blitter) che esegue ogni
operazione all'istante, senza riprodurre i tempi del chip vero. Basta
per Black Crypt perché il gioco aspetta sempre la fine di ogni
operazione.

### Memoria guest

La memoria dell'Amiga simulata dentro il programma che gira sul Mac.
*Guest* è la macchina imitata, *host* quella vera.

### N64Recomp

Un progetto che ricompila i giochi Nintendo 64 per PC e altre
piattaforme. Ha reso possibile, per esempio, Zelda 64: Recompiled.

## Il port

### Port

Adattare un programma perché giri su una piattaforma diversa da quella
originale.

### Apple Silicon

I processori Apple della serie M, usati nei Mac dal 2020.

### arm64

L'insieme di istruzioni dei processori Apple Silicon (e di molti
telefoni). È completamente diverso dal 68000.

### Mach-O

Il formato dei file eseguibili su macOS, l'equivalente degli
[hunk](#hunk) per AmigaOS.

### AppKit

La libreria di Apple per finestre, menu e disegno sullo schermo nelle
applicazioni macOS.

### Copper list

Il programma del *copper*, il coprocessore grafico dell'Amiga: una
lista di istruzioni «scrivi questo valore in quel registro» e «aspetta
questa riga dello schermo». Il gioco la usa per impostare modalità,
palette e puntatori ai bitplane, e per cambiare la palette a metà quadro.

### Rilocazione

Quando un programma viene caricato a un indirizzo diverso da quello
previsto, gli indirizzi assoluti scritti nel codice vanno corretti sommando
lo spostamento. Nel confronto con PUAE il motore è spostato di `$36100`.

### Frontiera (della traduzione)

Un punto in cui il traduttore non sa dove va il codice, per esempio un
salto tramite registro. Va risolto a mano o con una regola prima di poter
continuare.

### Stub

Una funzione segnaposto al posto di una chiamata al sistema operativo. Per
ora ferma il programma dicendo cosa manca; poi viene scritta davvero.

### SDL

Libreria libera e multipiattaforma per finestra, grafica, audio, tastiera,
mouse, gamepad e file. Lo stesso codice gira su macOS, Windows, Linux,
Android e iOS: sostituisce [AppKit](#appkit) e le altre API di sistema.

![Il gioco originale e il port](./img/architettura-port.svg)

### VBL
Vertical blank: l'intervallo in cui il raggio dello schermo torna in alto. Sull'Amiga scatta 50 volte al secondo (PAL) e genera un interrupt di livello 3. Il gioco lo usa come orologio: l'handler (`$075a28`) aggiorna i contatori, legge l'input e cambia i puntatori dei bitplane.

### CIA
Chip di ingresso/uscita dell'Amiga (due, A e B). Il gioco legge da CIA-A il tasto sinistro del mouse e la tastiera, che arriva byte per byte su una porta seriale.

### Evento (di input)
Voce di 8 byte nella coda a 128 posti del gioco: tipo (2 = click sinistro su un riquadro, 4 = destro, 1024 e 2048 = eventi a tempo, ...), codice del comando e posizione del mouse. Li accoda `$077024`, li ritira `$076e06`.

### Volume (GAMEDISK1:)
Su AmigaOS un nome come `GAMEDISK1:bcdfa` indica il disco (volume) e il file. Il port scarta il volume e cerca il file nella cartella dei dati, ignorando le maiuscole; i file scritti vanno nella cartella dei salvataggi.

### AllocMem
Chiamata di exec che riserva memoria. Nel port la memoria viene da una zona libera della chip RAM del checkpoint e non viene mai restituita.

### Paula
Il chip audio dell'Amiga: quattro canali a campioni a 8 bit letti dalla memoria con il DMA. Per ogni canale si scrivono indirizzo, lunghezza in parole, periodo (più è piccolo, più è acuto) e volume 0-64. A fine campione Paula ricarica indirizzo e lunghezza dai registri.

### Processo padre
Il programma principale `BlackCrypt` (porta `BCMain`), che nell'Amiga lancia il motore come processo figlio e lo serve con messaggi: carica i dati, scrive il testo del pannello. Nel port lo sostituisce una funzione nativa che risponde ai messaggi.

### Messaggio (exec)
Una struttura che un processo manda a una porta con `PutMsg` e un altro riceve con `WaitPort` e `GetMsg`. Chi lo riceve lo restituisce con `ReplyMsg` alla porta di risposta indicata nel messaggio.
