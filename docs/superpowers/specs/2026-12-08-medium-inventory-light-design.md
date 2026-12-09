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

## Stato (2026-12-09)

**Fatto.** Tutti gli slot sono implementati (`INV-PROTOTYPES`,
`GENERATED-777-ITEMS`, `GENERATED-777-LIGHT`, `HASH`, `INVENTORY`,
`MENUS-A`, `MENUS-B`, `GAMEMODE`, `LIGHT`, `INV-PUBLIC`) e integrati con la
fisica (INV-INT): `McSession` possiede un `McInventory` e gli passa ogni
pacchetto, il motore di luce vive in `McWorld` e gira alla fine di ogni
tick del client, la sequenza di predizione è una sola (quella del mondo), e
la fisica legge mani e armatura dall'inventario.

**Tracce.** `make test-medium-inventory-traces` riproduce 117 tracce su 117
senza differenze: 97 di inventario (56 dell'oracolo headless con i menu
Mojang veri, 41 registrate dal client 26.3 vero) e 20 di luce (10 + 10).
`make test` comprende i test unitari (`test-medium-inventory`) e le tracce.

**Prova dal vivo** (`make live-inventory`, `tools/live/inventory_live.c`;
server vanilla 26.3 locale, porta 25568, directory propria). Un bot su
`McSession` rigioca le 41 registrazioni del client alle coordinate
registrate. Apre i menu come il client vero: `use_item_on` sul blocco
(cassa, dispenser, dropper, fornace, affumicatoio, altoforno, tramoggia,
shulker, banchi di lavoro, incudine, faro, leggio, ...) e `interact` sul
villico. Poi esegue ogni click, bottone e tasto tramite l'API MEDIUM al
tick registrato. Risultato:

- 41 scenari su 41 superati: **nessuna correzione dal server**. Coprono
  19 dei 25 tipi di menu più l'inventario del giocatore; mancano
  `generic_9x1/9x2/9x4/9x5/9x6` e `crafter_3x3`, che il catalogo del
  client non apre (li coprono solo i test unitari dei menu). Ogni
  `container_set_content`/`container_set_slot`/`set_cursor_item`/
  `set_player_inventory` ricevuto dopo l'apertura è uno di quelli che ha
  ricevuto anche il client vero, cioè un risultato calcolato dal server
  (crafting, incudine, telaio, tagliapietre, villico, leggio, mappa).
  Nessun kick, e ogni azione restituisce quello che restituiva nella
  registrazione. La seconda mano funziona: il tasto di scambio e il click
  `SWAP` con button 40 scambiano davvero l'oggetto (5 controlli su 5).
- I pacchetti inviati e lo stato dopo ogni azione sono uguali a quelli del
  client vero in tutti i 41 scenari (ultimo `make live-inventory` su un
  server nuovo). `enchanting_lapis_and_button` può differire da un giro
  all'altro: gli incantesimi dipendono dal seme casuale del giocatore
  (`Player.enchantmentSeed`). Quando il piccone incantato è diverso, è
  diverso anche l'hash che il click successivo invia. In un giro precedente
  è successo: il server non ha corretto nulla, e lo strumento lo segnala
  come differenza nota.
- Luce: dopo aver piazzato una torcia (`use_item_on`), averla rotta
  (`player_action`) e aver costruito e tolto un tetto, `mc_world_light`
  coincide con i dati di luce che il server manda in 8 controlli su 8
  (31x31x16 posizioni, cielo e blocchi: 30752 valori ciascuno, 0
  differenze).
- Autoverifica: con `--self-check` ogni `container_click` parte con uno
  state id sbagliato e il server risincronizza dopo ogni click. Provato su
  5 scenari (cassa, dispenser, crafting, villico, seconda mano nel menu):
  il bot conta una correzione per click e tutti e 5 falliscono, come
  devono.

**Limiti noti.** MEDIUM non mira ancora a blocchi ed entità
(sotto-progetto 4). L'applicazione invia da sé `use_item_on` e `interact`
e passa la sequenza a `mc_world_set_prediction_sequence`. Gli `Item.use`
non modellati (mappa vuota, secchio vuoto, bottiglia, canna da pesca,
uova di spawn, barche, ...) vengono rifiutati con `MC_ERROR_INVALID_STATE`
prima di inviare qualcosa. `make test-sanitize` non comprende ancora i test
dell'inventario.

## Non obiettivi

Grafica, rendering delle schermate, ricette calcolate lato client (il
risultato del crafting arriva dal server anche nel client vanilla), libro
delle ricette oltre a quanto serve ai click, sotto-progetto 4.
