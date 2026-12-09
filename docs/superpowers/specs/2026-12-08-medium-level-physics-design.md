# Livello MEDIUM 26.3 — fisica del player identica al client vanilla

Data: 2026-12-08. Sotto-progetto 1 di 2 del livello MEDIUM (il 2 è casse/GUI,
vedi in fondo).

## Intento

`mcprotocol.c` oggi è solo protocollo: 52 versioni (1.7–26.3), codec, framing,
login. Il README dice esplicitamente che il gameplay appartiene
all'applicazione. L'utente cambia direzione: la libreria deve poter agire come
un client vanilla vero. Si introducono tre livelli di API:

- **LOW**: tutto ciò che esiste oggi, tutte le versioni, invariato.
- **MEDIUM**: un client vanilla simulato, per ora **solo 26.3 (protocollo
  777)**. Il player deve riprodurre la fisica del client **1:1**: stessi
  numeri, tick per tick, del codice Mojang. Poi casse e GUI (sotto-progetto 2).
- **HIGH**: comportamenti (pathfinding, ecc.), rimandati a dopo.

Decisioni dell'utente: fisica 1:1 ricavata dai jar Mojang; per ora "unica
classe", cioè il codice di produzione resta in `api.c` + `api.h`; il punto di
partenza lo sceglie chi costruisce (scelta fatta sotto, in "Fasi").

## Obiettivi

- Dato lo stesso mondo, lo stesso stato iniziale e gli stessi input per tick,
  la posizione (double), la velocità (double), rotazioni (float) e i flag
  (`onGround`, `horizontalCollision`, posa, sprint, nuoto, ecc.) calcolati dal
  C sono **identici al bit** a quelli del client 26.3.
- Il C manda al server **gli stessi pacchetti, nello stesso ordine e con gli
  stessi contenuti** che manderebbe il client vanilla in quel tick
  (`player_input`, `player_command` sprint, `position`/`position_look`/`look`/
  `flying`, `client_tick_end`, ecc.).
- Sul server di prova un bot che esegue gli scenari non riceve mai correzioni
  (`player_position` non richiesti) e il server non logga "moved wrongly" /
  "moved too quickly".

## Non obiettivi (per ora)

- Altre versioni oltre la 26.3 nel MEDIUM (il LOW resta multi-versione).
- Cavalcature (barche, cavalli, minecart), rendering, suoni, particelle,
  animazioni, IA dei mob, simulazione completa delle altre entità (si tracciano
  solo quelle che servono alla fisica del player).
- Livello HIGH.
- Pistoni in movimento e animazione del coperchio delle shulker box.

## Anti-obiettivi

- Una fisica "quasi uguale" che passa sul server perché il server tollera
  piccoli errori. Se il confronto con il codice Mojang non è identico, non è
  finito.
- Codice Mojang decompilato dentro il repository. Il riferimento decompilato
  vive fuori (`../mcprotocol-ref/26.3/`) e non viene mai committato; nel repo
  entra solo C scritto da noi e dati estratti.
- Dipendenze runtime nuove: chi usa la libreria continua a compilare solo
  `api.c` + `api.h` + zlib. Java serve solo agli strumenti di sviluppo.

## Vincoli

- Produzione solo in `api.c`/`api.h`; simboli non pubblici `static`; nuove
  funzioni pubbliche aggiunte a `tests/public_symbols.txt`.
- Il MEDIUM può allocare memoria (deve possedere il mondo); il LOW resta
  senza allocazioni come oggi. Ogni dimensione che arriva dalla rete va
  limitata prima di allocare.
- **Aritmetica in virgola mobile identica a Java.** Java fa IEEE 754 stretto
  (float e double separati, niente FMA implicite). Quindi nel codice MEDIUM:
  `#pragma STDC FP_CONTRACT OFF` e `#pragma clang fp contract(off)` (clang di
  default fonde `a*b+c` in FMA su arm64); con GCC in modalità GNU serve
  `-ffp-contract=off`, da documentare e verificare con un test CI; se
  `FLT_EVAL_METHOD != 0` (x87 a 32 bit senza SSE2) il MEDIUM non compila
  (`#error`), il LOW sì. Niente `-ffast-math`. Ogni operazione usa lo stesso
  tipo (float/double) e lo stesso ordine del codice Java; `Mth.sin/cos` usano
  la tabella da 65536 valori di Mojang, da riprodurre identica; dove Java usa
  `Math.sin/cos/atan2` va verificato caso per caso.
- Verifica eseguibile senza Java: le tracce di riferimento sono fixture
  committate; Java serve solo per rigenerarle.

## Approcci considerati

1. **Scelto — port fedele in C + dati estratti dal jar + verifica bit a bit
   contro il codice Mojang.** Si legge il codice 26.3 decompilato (dalla 26.1
   Mojang distribuisce jar non offuscati), si riscrive in C la stessa
   sequenza di calcoli, si estraggono i dati (forme di collisione ecc.) con uno
   strumento Java che usa le classi del jar, e si confronta il C con tracce
   prodotte dal codice Mojang stesso. È l'unico modo per *dimostrare* l'1:1.
2. Partire da reimplementazioni esistenti (prismarine-physics di Mineflayer,
   motore di predizione di Grim). Scartato: sono indietro rispetto alla 26.3,
   prismarine-physics è approssimata, Grim è GPL.
3. Eseguire il codice Mojang vero da C (JVM incorporata/JNI). 1:1 per
   costruzione, ma richiede Java e il jar a runtime: rompe la distribuzione
   "solo `api.c` + `api.h`". Scartato.
4. Port a mano verificato solo sul server di prova. Scartato: il server
   tollera errori, quindi non prova l'1:1 (vedi anti-obiettivi).

## Design

### Struttura in `api.h` / `api.c`

`api.h` viene diviso in sezioni con intestazioni esplicite:
`LOW LEVEL` (tutto l'esistente), `MEDIUM LEVEL — protocol 777 only`,
`HIGH LEVEL — reserved`. Stesso ordine in `api.c`. Il MEDIUM usa il LOW
(`McClient`, reader tipizzati, iteratori di chunk) e mai il contrario.

Nomi (proposta del builder, da confermare in fase di piano): prefisso
`mc_` come oggi, con tipi distinti per il MEDIUM, per esempio:

- `McWorld`: mondo posseduto (chunk 26.3, blocchi, bordo del mondo, entità
  rilevanti per la fisica).
- `McLocalPlayer`: stato del player locale (posizione, velocità, rotazioni,
  flag, attributi, effetti, abilities, gamemode, opzioni client).
- `McPlayerInput`: input di un tick, modellato sul `ClientInput` di Mojang:
  `forward, backward, left, right, jump, shift, sprint` + `yaw`, `pitch`.
- `McSession`: possiede `McClient` + `McWorld` + `McLocalPlayer`, applica i
  pacchetti in ingresso e manda quelli in uscita.
- Una funzione di simulazione **pura**, senza rete, del tipo
  `mc_local_player_tick(world, player, input, out_packets)`: è quella che i test
  confrontano con le tracce. `McSession` la chiama una volta per tick.

Il tick è guidato dall'applicazione (una chiamata ogni 50 ms), come il client
vanilla che fa 20 tick al secondo; la libreria non crea thread.

### Mondo

- Chunk 26.3 da `map_chunk` (si riusano `mc_chunk_section_iterator_*`),
  `block_change`, `multi_block_change`, `unload_chunk`, `respawn`/`login`
  (cambio dimensione = mondo nuovo), altezza minima/massima della dimensione
  dai dati di registro ricevuti in CONFIGURATION.
- Bordo del mondo (`initialize_world_border` e varianti): entra nelle
  collisioni.
- Entità con collisione (barche, shulker) e quelle che spingono il player:
  tracciamento minimo dalla fase 3.

### Dati estratti dal jar

Uno strumento Java in `tools/` (sorgenti nostri, compilati con `javac` contro
il jar 26.3 scaricato da Mojang con verifica sha1, mai committato) fa il
bootstrap dei registri e produce per **ogni block state** 26.3:

- forma di collisione (lista di box) quando non dipende dal contesto, oppure
  un marcatore "dipende dal contesto" con il tipo (scaffolding, powder snow,
  ecc.) che il C gestisce a parte;
- `friction`, `speedFactor`, `jumpFactor`, fluido contenuto (tipo, livello,
  falling), appartenenza ai tag che servono alla fisica (`climbable`, ecc.),
  e gli altri valori che il codice di movimento interroga.

L'output va in un JSON sotto `schema/derived/` e da lì
`tools/schema_compiler.py` (o un generatore gemello) scrive una nuova regione
generata in `api.c` (tabelle `static const` compatte, forme deduplicate).
`make generate-check` verifica che la regione corrisponda al JSON.

### Simulazione del player

Port fedele, nello stesso ordine, di: `LocalPlayer.tick/aiStep/applyInput/
modifyInput/move/sendPosition`, `Player.tick/aiStep/travel/
maybeBackOffFromEdge/updateSwimming/tryToStartFallFlying`, `LivingEntity.aiStep/
travel*/jumpFromGround/handleRelativeFrictionAndCalculateMovement/
handleOnClimbable`, `Entity.move/collide/checkInsideBlocks/
updateFluidHeightAndDoFluidPushing`, e le classi di supporto (`Shapes`,
`VoxelShape`, `AABB`, `Mth`, `Vec3`). Ogni funzione C cita in commento la
classe e il metodo Mojang da cui deriva.

Opzioni client che cambiano la fisica (toggle sprint/sneak, auto-jump,
finestra del doppio tocco per lo sprint) sono parte dello stato con i default
vanilla 26.3.

Pacchetti in ingresso che toccano il player: `player_position` (teleport con
flag relativi; la conferma automatica del LOW va coordinata), `entity_velocity`
sul proprio id, knockback delle esplosioni, `update_attributes` /
`entity_effect` / `remove_entity_effect` del proprio id, `abilities`,
`game_state_change` (gamemode), metadata del proprio id.

### Verifica

1. **Oracolo O1 (principale, automatico, senza schermo).** Un harness Java
   (in `tools/`) carica le classi del jar 26.3 ed esegue la fisica vera di
   `Player`/`LivingEntity`/`Entity` (come il `makeMockPlayer` di
   `GameTestHelper`) dentro un mondo costruito dallo scenario. Produce tracce
   tick per tick (input, posizione, velocità, flag) salvate come fixture.
   Primo lavoro della fase 0 è uno *spike*: costruire un `Level` minimo in
   Java; se costa troppo, si ripiega sul server GameTest headless incluso nel
   jar (`net.minecraft.gametest.Main`).
2. **Oracolo O2 (client vero, per la parte `LocalPlayer`).** Ciò che sta solo
   nel client (input → movimento, regole dello sprint, auto-jump,
   `moveTowardsClosestSpace`, quando mandare quali pacchetti) non gira in O1.
   Un piccolo mod Fabric (Fabric supporta la 26.3, loader 0.20.1) sul client
   vero, collegato al server di prova, esegue input scriptati e registra stato
   per tick, pacchetti inviati e blocchi intorno. Richiede uno schermo (il Mac
   dell'utente); le registrazioni diventano fixture.
3. **Test C** (`make test`): rigiocano ogni traccia O1/O2 e confrontano al
   bit ogni tick; più i soliti test di troncamento/limiti sui nuovi parser.
4. **Test live**: un programma C esegue gli scenari sul server di prova
   (`45.138.200.200:25566`) e controlla zero correzioni e log del server
   puliti. Non fa parte di `make test` (richiede rete).

### Server di prova

Vanilla 26.3 su `45.138.200.200:25566`, mondo piatto, offline + whitelist
(`CClient`, `PhysBot1-3`), già attivo. Gli scenari costruiscono le arene con
comandi (`/fill`, `/setblock`, `/effect`, `/attribute`, ...). La macchina è
condivisa e in produzione: si tocca solo `/opt/mcprotocol-test`.

## Fasi (scelta del punto di partenza)

Ogni fase finisce con tracce O1 (e O2 dove serve) identiche al bit, `make
test` + sanitizer verdi e scenario live pulito.

0. **Fondamenta.** Sezioni LOW/MEDIUM in `api.h`; regole floating point;
   `Mth` (tabella seno), `Vec3`/`AABB`/`VoxelShape`; strumento di estrazione
   e regione generata; `McWorld` 26.3; `McSession` con ciclo di tick e
   pacchetti per tick; spike dell'oracolo O1. Criterio: un player fermo cade,
   tocca terra e da lì manda esattamente i pacchetti del client vanilla.
1. **A terra.** Camminare, sprint, sneak (con arresto sul bordo), salto,
   caduta, scalino, collisioni, attrito e blocchi speciali di superficie
   (ghiaccio, soul sand, miele, slime), posa accovacciata,
   `moveTowardsClosestSpace`, attributi ed effetti (velocità, lentezza,
   jump boost, slow falling, levitazione), teleport e velocità dal server.
2. **Fluidi.** Acqua e lava, nuoto (posa da nuoto con sprint), spinta della
   corrente, colonne di bolle, blocchi waterlogged, salto nei fluidi,
   attributi di efficienza in acqua (depth strider), dolphin's grace.
3. **Blocchi speciali.** Scale/rampicanti/scaffolding, ragnatele/bacche/neve
   polverosa, rimbalzo su letti/slime, scivolata sul miele, bordo del mondo,
   entità con collisione, rallentamento durante l'uso di un oggetto.
4. **Volo.** Elitre (avvio, planata, razzi), volo creativo/spettatore,
   riptide.

Ordine scelto: 0 → 1 → 2, poi il **sotto-progetto 2 (casse/GUI)**, poi 3 → 4.
Motivo: camminare e nuotare sono ciò che l'utente ha nominato; casse e GUI
subito dopo perché richieste; i movimenti più rari per ultimi.

## Decisioni dopo la revisione (scelte di chi costruisce, l'utente ha delegato)

1. **Oracolo O2:** gli agent possono avviare da soli il client Fabric 26.3 su
   questo Mac (offline, nome in whitelist), anche prendendo il focus dello
   schermo durante la registrazione. Nessuna sessione manuale con l'utente.
2. **Server per i test automatici:** un server vanilla 26.3 **locale** su
   questo Mac (`localhost`, porta 25567), avviato dagli script di test con la
   console su stdin: op, comandi, log e reset del mondo sono sotto controllo
   completo. Il server remoto (`45.138.200.200:25566`) serve solo per la
   conferma finale quando l'accesso SSH sarà di nuovo disponibile.
3. **Versioni:** il MEDIUM implementa solo la 26.3, ma tabelle generate,
   fixture e funzioni portano il protocollo nel nome o nei controlli
   (`777`), così una versione successiva si aggiunge accanto senza
   riscrivere.
4. **Più sessioni per processo:** `McWorld` è un oggetto separato e il player
   lo riferisce senza possederlo, così più player possono condividere un mondo
   in futuro. Le sezioni dei chunk si memorizzano compatte (palette + bit
   packed come vanilla), non come array da 4096 interi.
5. **Pistoni in movimento e shulker box che si aprono:** fuori ambito in
   questo giro (non obiettivo). Il mondo memorizza solo block state; le loro
   forme usano lo stato statico.

Verifica preliminare fatta: con il classpath del client 26.3
(`../mcprotocol-ref/26.3/classpath.txt`) `Bootstrap.bootStrap()` gira senza
schermo; 26.3 ha 35723 block state.

## Lasciato al builder

- Nomi esatti di tipi e funzioni pubbliche, layout delle strutture.
- Come rappresentare le forme di collisione nelle tabelle generate.
- Struttura del JSON estratto e del formato delle tracce (purché leggibile
  da test C senza Java).
- Come costruire il `Level` minimo per O1, o il ripiego GameTest.
- Organizzazione del mod Fabric O2 e degli script degli scenari.
- Come coordinare le risposte automatiche del LOW (teleport, chunk batch)
  con il MEDIUM.

## Stato (2026-12-08, fine della fisica)

Fasi 0-4 fatte, tutte in `api.c`/`api.h`. Copertura del catalogo del piano
(`docs/superpowers/plans/2026-12-08-medium-physics.md`):

| Verifica | Scenari | Esito |
| --- | --- | --- |
| O1 (`make test-medium-traces`, codice `Player` di Mojang senza schermo) | 45 tracce: tutto il catalogo O1 | 45/45 identiche al bit, ogni tick |
| O2 (`make test-medium-traces`, client 26.3 vero via mod Fabric) | 16 tracce: tutto il catalogo O2 | 16/16 identiche al bit: stato e byte dei pacchetti inviati |
| Live (`make live-physics`, server vanilla 26.3 locale, porta 25567) | 60 dei 61 scenari: tutti tranne `void_fall` | 60/60 PASS: 0 correzioni non chieste, 0 avvisi nel log. I 16 O2 sono uguali alla registrazione a ogni tick, stato finale compreso (`move_towards_closest_space` al secondo tentativo, vedi sotto) |

Il controllo live verifica tre cose:

- nessun `player_position` dal server oltre ai teleport chiesti dallo
  scenario;
- nessuna riga "moved wrongly", "moved too quickly" o di kick nel log;
- per gli O2, lo stato di ogni tick uguale a quello registrato.

Gli scenari O1 non hanno lo strato `LocalPlayer`, quindi dal vivo
controllano solo il verdetto del server.

Non fatto o fatto diversamente:

- **`void_fall` non gira dal vivo.** Il server vanilla uccide il player 64
  blocchi sotto `min_y` e lo fa rinascere. Lo copre solo la traccia O1.
- **`knockback_velocity` dal vivo usa una wind charge.** Il server manda la
  spinta con un pacchetto `explosion`. Nella traccia O1 la velocità è invece
  impostata direttamente.
- **`elytra_glide` ed `elytra_dive` dal vivo partono da un salto in aria.**
  La traccia O1 parte già in planata, cosa che un client non può fare. Dal
  vivo il player cade per un tick, poi preme salto in aria: il client manda
  `START_FALL_FLYING`.
- **Tempi decisi dal server.** Il tick su cui il server consegna i propri
  pacchetti (fine di una planata, risposta a un uso, blocco di un comando
  da console) dipende dalla fase tra il suo orologio e quello del client.
  Quando i tick non coincidono con la registrazione, il bot ripete lo
  scenario, fino a 5 volte. A ogni tentativo sposta il proprio orologio di
  10 ms e anticipa o ritarda i comandi da console. Per `elytra_firework`
  fissa il `LifeTime` del razzo, che sul server è casuale, al valore
  registrato. Una differenza di stato con gli stessi pacchetti del server
  sui tick precedenti resta un errore.
- **Il server remoto `45.138.200.200:25566` non è stato usato.** Vale la
  decisione 2: conferma finale quando tornerà l'accesso SSH.
- **API aggiunta rispetto al piano: `mc_session_set_callbacks`.** Con essa
  l'applicazione vede ogni pacchetto dopo che la sessione lo ha applicato.
  Serve al bot live per contare le correzioni e leggere i kick.
- **Fuori ambito, come deciso:** veicoli, pistoni in movimento, coperchio
  delle shulker box, livello HIGH.

## Sotto-progetto 2 (dopo la fase 2): casse e GUI

Da progettare a parte. Già noto: dalla 1.21.5 il click in un container manda
il risultato previsto (`HashedStack` per slot cambiati e oggetto in mano,
con hash dei componenti calcolati da `HashOps`), quindi va replicata 1:1 la
logica `AbstractContainerMenu.clicked` per ogni tipo di menu e l'hashing dei
componenti.
