# HIGH: client di rendering con Metal (primo prototipo)

Solo macOS, solo 26.3. Non entra in `api.c`: vive in un unico file,
`render.m` nella radice del repo (come MEDIUM vive solo in `api.c`/`api.h`), e
usa l'API MEDIUM (`api.h`) come una libreria. Il livello LOW e MEDIUM restano senza
dipendenze grafiche.

## Perché

L'utente vuole arrivare a un client completo con grafica. Il MEDIUM già
tiene stato del mondo, luce, entità e giocatore e simula la fisica 1:1; il
HIGH li mostra e raccoglie l'input.

## Obiettivi del prototipo

- Finestra Metal (MTKView) con first-person guidato da `McLocalPlayer`
  (tastiera e mouse diventano `McPlayerInput`).
- Connessione a un server 26.3 con `McSession` MEDIUM (`--connect host:port`,
  offline mode). Nessuna modalità demo per l'utente: il mondo di prova esiste
  solo nei test unitari del mesher.
- Terreno: mesh dei chunk dai modelli e blockstates veri (`assets/`),
  atlas delle texture, faccia nascosta rimossa, luce da `mc_world_light`,
  trasparenze e acqua semplici.
- Entità come riquadri colorati (modelli veri sono fase successiva).
- Cielo, nebbia, mirino e contorno del blocco mirato.
- Modalità `--screenshot out.png` fuori schermo, per verificare senza
  finestra.

## Non obiettivi (per ora)

Modelli e animazioni delle entità, particelle, suoni, interfaccia
(inventari, chat), ombre, shader dei pacchetti risorse, altre piattaforme.

## Anti-obiettivi

- Mai committare asset Mojang: stanno in `assets/` (ignorata da git),
  estratti dal client 26.3 locale. Il prototipo li legge a runtime.
- Nessuna logica di gioco nel renderer: tutto lo stato viene dal MEDIUM.
- Nessun codice di Mojang decompilato copiato; solo dati (json, png).

## Approcci

1. **Objective-C con Metal diretto, mesh costruite in C (scelto).** Il
   renderer è un modulo piccolo; la costruzione delle mesh è C puro e si
   prova senza GPU. Coerente con il repo (C11) e con il minimo di
   dipendenze.
2. **Swift/SwiftUI.** Più comodo per la finestra ma aggiunge un secondo
   linguaggio e il Makefile diventa più complesso. Scartato.
3. **Libreria portabile (wgpu/Vulkan+MoltenVK).** Fuori dallo scopo: l'utente
   vuole Metal.

## Architettura: un solo file, `render.m`

- Tutto il codice di produzione sta in `render.m`: JSON, PNG (zlib di sistema),
  tabella degli stati dei blocchi, mesher, atlas, Metal, finestra, input,
  connessione. Nessun altro sorgente o header.
- La parte in C puro sta tra i marcatori `BEGIN PURE C` e `END PURE C`; con
  `RENDER_NO_METAL` il resto (Objective-C) non viene compilato, così
  `tests/high_mesh_test.c` fa `#include "render.m"` senza Metal né AppKit, come i
  test MEDIUM includono `api.c`. `make test-high` (solo macOS) lo esegue; `make
  test` e la CI su Linux non cambiano. `make high` costruisce `build/high`.
- Gli shader sono una stringa dentro `render.m`, compilata a runtime con
  `newLibraryWithSource` (nessun file `.metal`). Le tre passate del terreno
  (opaca, cutout, traslucida) sono specializzazioni con function constant dello
  stesso fragment shader; pipeline e libreria si creano una volta all'avvio.
- Dati Mojang letti a runtime da `--assets`, `./assets` o `$MC_ASSETS`:
  `minecraft/{blockstates,models,textures}` e `reports/blocks.json` (tabella
  id di stato -> blocco e proprietà, prodotta da `make high-data` con il data
  generator del server 26.3; serve perché `api.h` non espone i nomi).
- Prestazioni (Apple GPU, memoria unificata): vertice da 16 byte (posizione a
  virgola fissa 1/512 rispetto all'origine della sezione, UV a 16 bit, luce
  cielo/blocco, colore), un buffer condiviso per sezione e un solo buffer di
  indici per tutti i disegni; atlas in memoria privata caricato con un blit;
  uniform in anello triplo con semaforo; il mesh si costruisce su una coda
  seriale in background (la lettura del mondo resta sul thread principale);
  si rifà solo la sezione cambiata (pacchetti di blocco, chunk e luce).
- `--stats` stampa ogni secondo fps, tempo CPU e GPU (timestamp del command
  buffer), ms di mesh per sezione, vertici e sezioni; con `--screenshot` stampa
  un riepilogo sugli N fotogrammi misurati.

## Verifica

Mesh: test unitari in C (numero di facce, UV, luce) senza GPU. Immagine:
rendering fuori schermo e confronto visivo con uno screenshot del client
vero della stessa scena (a occhio: non c'è oracolo bit per bit).
