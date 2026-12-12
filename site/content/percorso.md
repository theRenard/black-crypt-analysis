---
title: Il percorso
description: Dove vogliamo arrivare e come.
---

I termini tecnici sono spiegati nel [glossario](../note/glossario/).

## Dove vogliamo arrivare

Un port nativo e universale (via [SDL](../note/glossario/#sdl): macOS, Windows, Linux…), giocabile dal titolo al finale, con [Apple Silicon](../note/glossario/#apple-silicon) come primo bersaglio. Il gioco completo gira già sul Mac tramite l'[emulatore](../note/glossario/#emulatore) [PUAE](../note/glossario/#puae): il port nativo è la sfida.

## La strada

1. **Capire cosa abbiamo.** Solo il [binario](../note/glossario/#binario) Amiga ([68000](../note/glossario/#68000)), nessun sorgente. Si traccia l'avvio, si estrae il motore, si confronta ogni passo con la memoria dell'emulatore.
2. **Tradurre invece di emulare.** Il codice 68000 diventa C in automatico con l'[Amiga RE Kit](../note/glossario/#amiga-re-kit), come nei progetti di [ricompilazione](../note/glossario/#ricompilazione-statica) N64.
3. **Sostituire solo l'hardware.** Dei 167 KB del motore, solo 39 routine toccano davvero i [chip](../note/glossario/#chipset). Il disegno può restare quello originale grazie a un [blitter funzionale](../note/glossario/#blitter-funzionale); vanno scritti la conversione dello schermo, l'audio, l'input e i compiti di ogni [frame](../note/glossario/#frame).
4. **Il primo frame del dungeon.** È il punto di decisione: se arriva senza intoppi gravi si prosegue, altrimenti il gioco resta giocabile in PUAE.

![Il gioco originale e il port](./note/img/architettura-port.svg)

## Perché pensiamo si possa fare

Rick Johnson, uno dei programmatori originali, scrisse nel 2003 di aver portato il gioco su OpenGL: logica in C, circa 28.000 righe di [assembly](../note/glossario/#assembly) per disegno, [blitter](../note/glossario/#blitter) e audio, sostituite da 8.500 righe di C. Le nostre misure sul binario confermano la struttura.

| Misura | Valore |
| --- | --- |
| Funzioni C da tradurre | 198 |
| Routine hardware | 39 |
| Routine blitter mappate | 20 |
| Chiamate C → assembly da studiare | 120 |
