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

**Tracce.** `make test-medium-inventory-traces` riproduce 132 tracce su 132
senza differenze: 112 di inventario (64 dell'oracolo headless con i menu
Mojang veri, 48 registrate dal client 26.3 vero) e 20 di luce (10 + 10).
`make test` comprende i test unitari (`test-medium-inventory`) e le tracce.
I valori attesi dei test unitari vengono da generatori nel repository
(`tools/unit_oracle/*/run.sh`, `tools/medium_extractor/run.sh --check`), che
eseguono le classi Mojang dal classpath esterno e confrontano byte per byte.

Le tracce coprono anche i menu che il catalogo all'inizio non apriva:
`generic_9x2/9x4/9x5` (oracolo, e client con apertura iniettata: nessun
blocco vanilla apre questi menu, quindi il registratore consegna al client
vero `open_screen` e `container_set_content` costruiti da sé, e il server
ignora i click di quel container), `crafter_3x3` (oracolo e un crafter vero:
`container_slot_state_changed`, il risultato mostrato dal server, un blocco
di redstone che lo attiva) e i menu delle cavalcature (oracolo: cavallo,
asino con cassa, lama, nautilus e un `mount_screen_open` per un'entità che
il livello non ha; client: cavallo, asino con cassa e nautilus aperti con
sneak + uso). Per questi ultimi il C segue l'entità della cavalcatura
(`add_entity`, `set_entity_data`, `remove_entities`) come
`ClientPacketListener.handleMountScreenOpen`.

**Prova dal vivo** (`make live-inventory`, `tools/live/inventory_live.c`;
server vanilla 26.3 locale, porta 25568, directory propria). Un bot su
`McSession` rigioca le 48 registrazioni del client alle coordinate
registrate. Apre i menu come il client vero: `use_item_on` sul blocco
(cassa, dispenser, dropper, fornace, affumicatoio, altoforno, tramoggia,
shulker, banchi di lavoro, incudine, faro, leggio, crafter, ...) e
`interact` sul villico e sulle cavalcature (con lo sneak, che rilascia
quando la schermata si apre, come `Minecraft.setScreen`). I menu iniettati
li applica al proprio inventario nello stesso punto. Poi esegue ogni click,
bottone e tasto tramite l'API MEDIUM al tick registrato. Risultato
dell'ultimo giro su un server nuovo:

- 48 scenari su 48 superati: **nessuna correzione dal server**. Coprono
  23 dei 25 tipi di menu (mancano solo `generic_9x1` e `generic_9x6`, che
  coprono l'oracolo e i test unitari), i menu del cavallo e del nautilus e
  l'inventario del giocatore. Ogni `container_set_content`/
  `container_set_slot`/`set_cursor_item`/`set_player_inventory` ricevuto
  dopo l'apertura è uno di quelli che ha ricevuto anche il client vero,
  cioè un risultato calcolato dal server (crafting, incudine, telaio,
  tagliapietre, villico, leggio, mappa, crafter). Nessun kick, e ogni
  azione restituisce quello che restituiva nella registrazione. La seconda
  mano funziona: il tasto di scambio e il click `SWAP` con button 40
  scambiano davvero l'oggetto.
- I pacchetti inviati sono uguali a quelli del client vero in 361 azioni su
  361; lo stato dopo ogni azione in 358 su 361. Le 3 differenze sono tutte
  in `enchanting_lapis_and_button`: gli incantesimi dipendono dal seme
  casuale del giocatore (`Player.enchantmentSeed`), quindi il piccone
  incantato è diverso da quello della registrazione. Il server non ha
  corretto nulla, e lo strumento lo segnala come differenza nota. Per i
  menu iniettati il server ignora i click: lì il confronto riguarda le
  predizioni e i pacchetti inviati.
- Luce: dopo aver piazzato una torcia (`use_item_on`), averla rotta
  (`player_action`) e aver costruito e tolto un tetto, `mc_world_light`
  coincide con i dati di luce che il server manda in 8 controlli su 8
  (31x31x16 posizioni, cielo e blocchi: 30752 valori ciascuno, 0
  differenze).
- Autoverifica: con `--self-check` ogni `container_click` parte con uno
  state id sbagliato e il server risincronizza dopo ogni click. Provato su
  5 scenari (cassa, dispenser, crafting, villico, seconda mano nel menu):
  il bot conta una correzione per click e tutti e 5 falliscono, come
  devono. I menu iniettati non possono fallire così, perché il server
  ignora i loro click.

**Limiti noti.** MEDIUM non mira ancora a blocchi ed entità
(sotto-progetto 4). L'applicazione invia da sé `use_item_on` e `interact`
e passa la sequenza a `mc_world_set_prediction_sequence`. Gli `Item.use`
non modellati vengono rifiutati con `MC_ERROR_INVALID_STATE` prima di
inviare qualcosa e restano al sotto-progetto 4: secchio vuoto, bottiglie,
mappe, occhio di ender, canna da pesca, canne con carota o fungo, corno di
capra, libri, uova di spawn, barche, ninfea, uova di rana, sacchetti,
consumabili istantanei, equipaggiabili di più oggetti, tridente con
riptide fuori dall'acqua (elenco nel README). La luce gira una volta per
tick (`mc_session_tick`), mentre il client vanilla esegue
`ClientLevel.update` a ogni frame; il README spiega come chiamare
`mc_world_light_update` per frame. `make test-sanitize` comprende i test
unitari dell'inventario e della luce e le tracce, sotto ASan e UBSan.

## Non obiettivi

Grafica, rendering delle schermate, ricette calcolate lato client (il
risultato del crafting arriva dal server anche nel client vanilla), libro
delle ricette oltre a quanto serve ai click, sotto-progetto 4.
