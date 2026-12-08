# MEDIUM 26.3 — inventari, GUI, seconda mano e luci (sotto-progetti 2 e 3)

Data: 2026-12-08. Stesse regole del design della fisica
(`2026-12-08-medium-level-physics-design.md`): solo `api.c`/`api.h`, solo
protocollo 777, comportamento **identico al client vanilla 26.3** dimostrato
contro il codice Mojang, niente codice Mojang nel repo, niente dipendenze
runtime nuove.

## Richiesta dell'utente

"Implementa anche seconda mano, GUI inventari, dispenser, luci, ecc." su
richiesta di un client vero e proprio (senza grafica).

Interpretazione (decisioni di chi costruisce, l'utente può correggere):

- **Seconda mano:** slot offhand (inventario e menu del player, slot 45),
  scambio mano/seconda mano (`player_action SWAP_ITEM_WITH_OFFHAND` e click
  `SWAP` con button 40), uso degli oggetti nell'ordine vanilla delle mani
  (`InteractionHand.values()`: prima main, poi off), equipaggiamento.
- **GUI inventari:** la *logica* di ogni schermata, non la grafica: modello
  dell'inventario del player e di ogni menu aperto, applicazione dei pacchetti
  del server, e **click identici al client** — stesso risultato locale e
  stessi byte di `container_click` (slot cambiati e oggetto in mano come
  `HashedStack`, con hash dei componenti calcolati come `HashOps`).
  Tutti i 25 menu 26.3: `generic_9x1..9x6`, `generic_3x3` (**dispenser** e
  dropper), `crafter_3x3`, `anvil`, `beacon`, `blast_furnace`,
  `brewing_stand`, `crafting`, `enchantment`, `furnace`, `grindstone`,
  `hopper`, `lectern`, `loom`, `merchant`, `shulker_box`, `smithing`,
  `smoker`, `cartography_table`, `stonecutter`, più l'inventario del player
  (`InventoryMenu`, crafting 2x2, armatura, offhand). Tipi di click: PICKUP,
  QUICK_MOVE (shift-click con il `quickMoveStack` di ogni menu), SWAP,
  CLONE, THROW, QUICK_CRAFT (trascinamento), PICKUP_ALL (doppio click);
  bottoni dei menu (incantesimi, stonecutter, loom, lectern, merchant,
  beacon), dati sincronizzati (`container_set_data`), apertura/chiusura.
- **Dispenser:** la sua GUI (`generic_3x3`). Il comportamento del blocco
  (sparare oggetti) è del server: il client non lo simula.
- **Luci:** livelli di luce del cielo e dei blocchi per ogni posizione,
  identici al client: dati luce dai chunk e da `light_update`, più il motore
  di luce che il client ricalcola dopo ogni cambio di blocco
  (`LevelLightEngine`, `BlockLightEngine`, `SkyLightEngine`, eseguito a ogni
  tick come `ClientLevel` → `runLightUpdates`).
- **"ecc." — proposto come sotto-progetto 4, non in questo giro:** rottura e
  piazzamento blocchi con predizione (`MultiPlayerGameMode`: tempi di
  rottura, sequenze), attacchi e cooldown, tracciamento delle entità, salute
  e fame.

## Approccio

Lo stesso della fisica, scelto per la stessa ragione (è l'unico che prova
l'1:1): port fedele in C, dati estratti dal jar con uno strumento Java,
tracce di riferimento prodotte dal codice Mojang vero (oracolo headless) e
dal client vero (registratore Fabric già esistente), confronto esatto nei
test C, prova dal vivo sul server 26.3 locale.

## Struttura

- `api.h`: nuova sotto-sezione del MEDIUM dopo l'API della fisica, prima del
  banner HIGH.
- `api.c`: nuovi slot **dopo** lo slot `PUBLIC` della fisica, così i due
  branch si uniscono senza conflitti: `INV-PROTOTYPES`, `GENERATED-777-ITEMS`,
  `GENERATED-777-LIGHT`, `HASH`, `INVENTORY`, `MENUS-A`, `MENUS-B`,
  `GAMEMODE`, `LIGHT`, `INV-PUBLIC`.
- Dati: un estrattore Java separato da quello della fisica (componenti di
  default degli oggetti, tag usati dai menu, valori dei combustibili,
  proprietà di luce di ogni block state: emissione, attenuazione,
  `propagatesSkylightDown`, forme di occlusione).
- Branch `feat/medium-inventory-light`, base = scheletro della fisica + dati
  dei blocchi + server locale e registratore + sessione già finiti. Si unisce
  a `feat/medium-physics` quando la fisica ha finito la convergenza.

## Verifica

- Oracolo headless: menu Mojang veri con inventari veri, sequenze di click,
  stato degli slot dopo ogni click e i byte di `container_click` che il client
  costruirebbe (`MultiPlayerGameMode.handleInventoryMouseClick` +
  `HashedStack`); motore di luce Mojang su mondi di scenario.
- Registratore sul client vero: aprire cassa, dispenser, fornace, ecc. sul
  server locale, cliccare, registrare i pacchetti inviati e ricevuti.
- Test C: confronto esatto con entrambe le fonti; test dal vivo: nessuna
  risincronizzazione dal server dopo i click (il server rimanda il contenuto
  quando la predizione del client è sbagliata).

## Non obiettivi

Grafica, rendering delle schermate, ricette calcolate lato client (il
risultato del crafting arriva dal server anche nel client vanilla), libro
delle ricette oltre a quanto serve ai click, sotto-progetto 4.
