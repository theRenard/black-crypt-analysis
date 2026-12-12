# Black Crypt, port nativo universale

> I termini tecnici sono spiegati nel [glossario](glossario.md).

## Risultato atteso

Produrre un port nativo e multipiattaforma, giocabile dall'avvio a freddo
fino al finale. Il nucleo del gioco non deve dipendere da un sistema
operativo: display, audio, input e file passano per [SDL](glossario.md#sdl),
quindi lo stesso codice gira su macOS, Windows, Linux e, in prospettiva,
Android e iOS. macOS Apple Silicon (`Black Crypt.app`) è il primo bersaglio
verificato. L'app va compilata in locale a partire dal
`Black Crypt.lha` dell'utente e deve includere al suo interno la grafica,
l'audio e i dati di gioco originali. Una volta compilata, l'app deve
avviarsi senza l'archivio accanto. L'archivio sorgente, le ROM, gli asset
estratti e l'app assemblata restano fuori da Git. Android è in pausa.

Il requisito è la parità funzionale: regole, contenuti, progressione e
controlli devono corrispondere alla versione Amiga. Per display, audio, input
e accesso al filesystem si usa SDL, senza chiamate specifiche di una
piattaforma nel nucleo. PUAE
è il riferimento per il comportamento. I confronti di pixel, registri e
memoria aiutano a diagnosticare differenze specifiche. L'accettazione
dipende da quanto le differenze incidono sul gameplay.

Gli slot di salvataggio originali vanno esposti tramite i menu del gioco.
Le operazioni di salvataggio si appoggiano a normali file scrivibili,
in una directory di dati applicativi per utente (su SDL, `SDL_GetPrefPath`), separata
dall'archivio e dall'output della build. Un salvataggio deve sopravvivere
alla chiusura e al riavvio dell'eseguibile. Vanno verificati creazione,
sovrascrittura, caricamento e gestione degli errori, compresa la
conservazione del salvataggio precedente se la scrittura di quello nuovo
fallisce. L'importazione dei salvataggi da altre piattaforme è una
questione a parte.

## Approccio tecnico

1. **Inventariare la release locale.** Registrare l'impronta
   dell'archivio e identificare hunk eseguibili, entry point, overlay,
   rilocazioni e file di dati. Annotare la copertura di ogni modulo ed
   eventuali entry dinamiche non risolte. Usare Ghidra e i trace di PUAE
   per chiarire il control flow ambiguo.
2. **Scegliere l'approccio in base alle evidenze dei probe esistenti.**
   Confrontare traduzione meccanica, adattamento mirato e un approccio
   ibrido, usando copertura dei moduli, dipendenze di runtime e test
   differenziali. Riusare Amiga RE Kit dove la traduzione preserva il
   comportamento. Annotare perché un sottosistema viene tradotto o
   adattato e mantenerne la build riproducibile.
3. **Fornire un runtime riusabile.** Riusare il supporto già verificato
   per memoria guest, timing e comportamento del chipset. Modellare le
   chiamate AmigaOS che il programma usa davvero e collegare display,
   input, audio e operazioni sui file a SDL. Segnalare le operazioni non
   supportate con PC guest, modulo e contesto della chiamata, conservando
   abbastanza stato per riprodurle.
4. **Verificare in parallelo all'implementazione.** Usare replay
   deterministici dell'input, stati salvati e catture di registri, RAM,
   frame e audio in PUAE. Confrontare punti di esecuzione equivalenti.
   Usare i probe esistenti di avvio e del party come test di regressione.
   Organizzare l'implementazione attorno alla copertura dei moduli e alle
   interfacce del runtime. Annotare gli adattamenti intenzionali all'host
   separatamente dalle discrepanze.

## Riferimenti pubblici

- DMMac è il confronto più vicino. Documenta il port di un dungeon
  crawler Amiga su Apple Silicon, con test differenziali contro le
  routine 68000 originali e test su rendering, salvataggi e meccaniche.
  [DMMac engineering notes](https://github.com/peterkmet/dmmac#engineering)
- N64Recomp e Zelda 64: Recompiled mostrano l'architettura in pratica:
  un traduttore riusabile, servizi di runtime, un renderer host e
  un'immagine del gioco fornita in locale. La stessa separazione delle
  responsabilità va applicata alla toolchain Amiga.
  [N64Recomp](https://github.com/N64Recomp/N64Recomp),
  [Zelda 64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp)
- Amiga RE Kit è già installato in locale. Il suo metodo copre la
  rilocazione HUNK, la traduzione da 68000 a C, l'analisi dei salti
  indiretti e la verifica rispetto alle catture dell'emulatore.
  [Amiga RE Kit method](https://github.com/smikes75/amiga-re-kit/blob/main/docs/METHOD.md)

## Accettazione su un Mac Apple Silicon fisico

- Compilare `Black Crypt.app` con comandi documentati e verificare che il
  Mach-O sia arm64. Verificare che l'app si avvii con gli asset originali
  nel bundle e l'archivio sorgente conservato altrove.
- Avviare l'eseguibile da una sessione pulita e, con input reale, creare
  un party ed entrare nel dungeon.
- Giocare la campagna fino al finale originale. Mettere alla prova
  controlli, movimento, inventario, oggetti, combattimento, incantesimi,
  passaggi di livello, grafica e audio. Confrontare replay e stato di
  gioco rappresentativi con PUAE sullo stesso archivio.
- Salvare durante la partita, uscire, riaprire e caricare. Verificare che
  party, inventario, posizione e progressi sopravvivano al giro completo,
  anche dopo aver sovrascritto uno slot.
- Tenere nel repository i comandi riproducibili, gli scenari di test e lo
  stato. Tenere fuori da Git file di gioco, ROM, traduzioni generate, dump
  di memoria, catture e salvataggi. Distinguere le evidenze di sola build
  da esecuzione e gameplay verificati sul Mac.

## Ultimo prototipo verificato

Lanciare `sh scripts/probe-main.sh` per eseguire insieme il parent
tradotto, l'intro e il modulo del party. Il codice del gioco gestisce la
selezione scriptata nel menu, avvia il processo del party e crea e
consuma i messaggi. L'host fornisce display, binding DOS, fixture di
input e scheduling cooperativo. Il child riceve il contesto del display,
richiede il volume `GAMEDISK1:` e legge tutti i 63.010 byte di `bcdfo`.
Il probe attuale termina dopo la chiusura della risorsa al PC guest
`0x6521b2`. La successiva routine originale di setup hardware si trova a
`0x65222e` nella rilocazione del probe.

La schermata originale di Character Generation è ora disponibile come
checkpoint PUAE ripristinabile, con registri della CPU e dump di memoria.
Come riferimento usare l'[avvio e lo scambio di messaggi misurati](amiga-research.md)
e il [workflow dei checkpoint](checkpoints.md).

## Stato del motore del dungeon (`bcdft`)

Il motore è tradotto in C dalla memoria del checkpoint PUAE del dungeon e gira
dentro un frontend SDL (`scripts/build-sdl.sh`, circa 8 secondi a `-O0`).
Funziona: la vista identica a PUAE sull'intero schermo, ciclo di gioco a 50 Hz,
girare, avanzare e i click sul pannello, audio dei 4 canali di Paula (non
ascoltato né confrontato), file e salvataggi su SDL (`--saves`, `--data`), e il
cambio di livello dalla scala (49,23) con un processo padre nativo minimo.
Mancano: il testo del pannello (comando 10 del padre), i comandi 0, 1, 8, 9 del
padre, il confronto con PUAE del livello 2 e dell'audio, il salvataggio, il
mouse e la tastiera veri via registri, e la partenza da zero (menu, creazione
del party) senza checkpoint. Dettagli in [engine-layout.md](engine-layout.md)
e nel [diario](diario/README.md).

## Ripartire da questo checkout

- Leggere il [README](../README.md) e lanciare `git status --short` prima
  di modificare. Il checkout contiene già file di progetto non committati.
  Tenere le evidenze locali sotto `inputs/`. Non fare commit, push né
  pubblicare senza una richiesta esplicita di Daniele.
- Lanciare `sh scripts/probe-main.sh` e riprodurre il trace PUAE
  documentato. L'ultimo confronto ha trovato corrispondenti tutti i
  63.010 byte guest di `bcdfo`. Il buffer PUAE era a `0x05bb58` e il
  buffer guest del probe ARM64 era a `0x05c588`. Le evidenze locali sono
  in `inputs/checkpoints/bcdfp-read.zLMIdkuj/` e
  `inputs/main/bcdfp-bcdfo.bin`.
- Proseguire dallo stop voluto del probe esistente sulla Close del DOS.
  Il primo comportamento nativo non risolto è il setup grafico che porta
  alla schermata del party. Usare il checkpoint originale al frame 2.900
  come riferimento per lo schermo e controllare lo stato guest in punti di
  esecuzione equivalenti. Il probe ARM64 esistente verifica il confine del
  caricamento.
- Usare la creazione del party e l'ingresso in `bcdft` come milestone di
  integrazione. Proseguire con input reale, audio, progressione nel
  dungeon, salvataggi, ricaricamenti e finale. Riportare i risultati
  significativi e le prime divergenze. Fermarsi solo per un blocco
  concreto che richieda l'intervento di Daniele, indicando l'ultimo
  controllo riuscito e da dove ripartire.

Per il motore del dungeon: leggere l'ultima voce del [diario](diario/README.md)
e [engine-layout.md](engine-layout.md), poi lanciare
`sh scripts/translate-engine.sh` (circa 15 secondi) e
`sh scripts/build-sdl.sh --saves DIR`, con in `DIR` una copia dei salvataggi
WHDLoad. Prossimi passi: disegnare il testo del padre, capire i suoi altri
comandi e confrontare con PUAE.
