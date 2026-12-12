---
title: Il percorso
description: Dove vogliamo arrivare e come.
---

## Dove vogliamo arrivare

Una `Black Crypt.app` per Apple Silicon, giocabile dal titolo al finale. Oggi il gioco completo gira già sul Mac tramite l'emulatore PUAE: il port nativo è la sfida.

## La strada

1. **Capire cosa abbiamo.** Solo il binario Amiga (68000), nessun sorgente. Si traccia l'avvio, si estrae il motore, si confronta ogni passo con la memoria dell'emulatore.
2. **Tradurre invece di emulare.** Il codice 68000 diventa C in automatico con l'Amiga RE Kit, come nei progetti di ricompilazione N64.
3. **Riscrivere solo l'hardware.** Dei 167 KB del motore, solo 39 routine toccano davvero i chip: quelle si sostituiscono con equivalenti macOS.
4. **Il primo frame del dungeon.** È il punto di decisione: se arriva in poche settimane si prosegue, altrimenti il gioco resta giocabile in PUAE.

## Perché pensiamo si possa fare

Rick Johnson, uno dei programmatori originali, scrisse nel 2003 di aver portato il gioco su OpenGL: logica in C, circa 28.000 righe di assembly per disegno, blitter e audio, sostituite da 8.500 righe di C. Le nostre misure sul binario confermano la struttura.

| Misura | Valore |
| --- | --- |
| Funzioni C da tradurre | 198 |
| Routine hardware da riscrivere | 39 |
| Routine blitter mappate | 20 |
| Chiamate C → assembly da studiare | 120 |
