# MEDIUM: azioni sul mondo e sulle entità (sotto-progetto 4)

Solo 26.3, protocollo 777, solo in `api.c`/`api.h`. Stesse regole dei
sotto-progetti 1-3: ogni comportamento replica il client vanilla 1:1 ed è
verificato contro il codice di Mojang (oracolo O1), il client vero (O2) e
un bot su server vanilla locale.

## Perché

L'utente vuole un client completo. Oggi MEDIUM si muove, apre menu e vede
la luce, ma non sa cosa sta guardando, non rompe, non piazza e non attacca:
l'applicazione deve costruire a mano `use_item_on` e `interact`.

## Obiettivi

- Mira: raggio dall'occhio, blocco o entità colpiti, faccia e punto di
  impatto, con le forme di contorno (non quelle di collisione) e i liquidi.
- Rottura: avanzamento per tick, attrezzo, incantesimi, effetti, acqua,
  aria, creativa, ritardo tra blocchi, pacchetti `player_action`
  START/ABORT/STOP_DESTROY_BLOCK, previsione e rollback con la sequenza.
- Piazzamento e uso su blocco: stato del blocco piazzato (`getStateForPlacement`),
  controllo `canSurvive`/ostacoli, previsione, `use_item_on`; poi gli
  `Item.use` oggi rifiutati.
- Entità e attacchi: mira sulle entità, `interact`/`attack`, ricarica del
  colpo, spinta tra entità, stato di equipaggiamento, team.
- Verifica su tre livelli come per fisica e inventario; il bot live
  rompe e piazza su un server vanilla e non deve causare correzioni.

## Non obiettivi

Grafica, suoni, particelle, veicoli (sotto-progetto 5), pistoni in
movimento, IA dei mob, chat e scoreboard (sotto-progetto 6).

## Anti-obiettivi

- Nessun codice decompilato di Mojang nel repo: i dati si estraggono con
  strumenti che girano sul client in `../mcprotocol-ref/26.3`.
- Nessuna previsione "quasi giusta": se non si replica, si rifiuta con
  `MC_ERROR_INVALID_STATE` prima di inviare, come per gli `Item.use`.

## Approcci

1. **Tabelle generate più logica in C, fasi in sequenza (scelto).** Si
   estraggono dal client forme di contorno, durezza, attrezzi e regole di
   piazzamento in tabelle in `api.c`, la logica sta in C, e il lavoro va per
   fasi (mira+rottura, piazzamento, entità). Stesso schema che ha funzionato
   per fisica e inventario; ogni fase si verifica da sola.
2. **Tutto in un solo giro.** Meno integrazione tra fasi ma una revisione
   enorme e il rischio di non poter isolare i difetti. Scartato.
3. **Piazzamento come tabella di regole per blocco, non logica.** Non
   regge: `getStateForPlacement` ha centinaia di casi con codice proprio.
   Si generano solo i dati (proprietà, forme) e si scrive la logica per
   famiglie di blocchi, con elenco esplicito delle famiglie non coperte.

## Fasi

1. **Mira e rottura.** Estrattore di forme di contorno, durezza, `isCorrectToolForDrops`,
   velocità attrezzi, tag. Raycast `Level.clip` e `ProjectileUtil`. Macchina
   di rottura di `MultiPlayerGameMode` con sequenza e previsione. Tracce
   O1 e O2, test unitari, bot live.
2. **Piazzamento e Item.use.** Dati di piazzamento per famiglia, logica C,
   riduzione dell'elenco dei rifiuti.
3. **Entità e attacchi.** Interpolazione dei movimenti, spinta tra entità,
   equipaggiamento, team, ricarica colpo, `interact`/`attack`.

Un piano per fase; ognuna si fonde su `main` solo con test, sanitizer, CI
e controllo live verdi.

## Scelte del builder

Nomi delle funzioni pubbliche, formato delle tracce (`mcworld 1`),
organizzazione dei file dell'estrattore, famiglie di blocchi in cui
dividere il piazzamento (con elenco esplicito di quelle non coperte).
