# Diario del port di Black Crypt

Una voce per ogni tappa del lavoro. Ogni voce spiega cosa abbiamo
fatto, perché, cosa abbiamo scoperto e da dove si riparte. I dettagli
tecnici stabili restano in `docs/`; il diario racconta il percorso. I termini tecnici sono spiegati nel
[glossario](../glossario.md).

Il nome dei file serve solo a tenere le voci in ordine.

| Voce | Tema |
| --- | --- |
| [Ha senso? Sì, ma cambiando strada](2026-12-12.md) | Rimessa in discussione del progetto, analisi del motore, nuovo piano, mappa delle routine di disegno |
| [Il motore in PUAE e lo schermo EHB](2026-12-12-b.md) | Confronto del motore con la memoria di PUAE, conferma dello schermo EHB |
| [Il motore diventa C](2026-12-12-c.md) | Traduzione del motore con l'Amiga RE Kit, frontiere risolte a passaggi, primo collegamento |
| [Il primo frame del dungeon](2026-12-12-d.md) | Il motore tradotto disegna la vista: pixel identici a PUAE, tranne gli oggetti a terra |
| [Il blitter del kit e la memoria a 2 MB](2026-12-12-e.md) | Un errore di maschera nel blitter del kit: dopo la correzione lo schermo coincide pixel per pixel |
| [La finestra SDL](2026-12-12-f.md) | Un frontend SDL2 mostra il frame del motore e gira la vista con le frecce |
| [Il ciclo di gioco](2026-12-12-g.md) | Interrupt a 50 Hz, input del gioco e dispatcher degli eventi nel frontend SDL; girare e avanzare funzionano |
| [File e salvataggi](2026-12-12-h.md) | Livello dos e volume GAMEDISK1: su SDL, provato con un autotest; nessun percorso reale del gioco ancora raggiunto |
| [Alla ricerca di una scala](2026-12-12-i.md) | Esplorazione automatica e sonda sulla mappa: nessun percorso raggiunge i file, scala non trovata |
| [Perché 430.000 righe](2026-12-12-j.md) | Da dove viene la duplicazione del C tradotto e come si è ridotta del 27% |
| [L'audio](2026-12-12-k.md) | I 4 canali di Paula con un mixer SDL; suoni verificati nei registri e nella durata, non ascoltati |
| [La scala e il processo padre](2026-12-12-l.md) | Trovata la scala (49,23); il cambio di livello richiede il processo padre via messaggi Exec; assi corretti |
| [Il cambio di livello](2026-12-12-m.md) | Un padre nativo minimo risponde ai messaggi del motore; la scala carica il livello 2 e la mappa cambia |
