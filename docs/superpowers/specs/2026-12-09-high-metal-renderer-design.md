# HIGH: client di rendering con Metal (primo prototipo)

Solo macOS, solo 26.3. Non entra in `api.c`: vive in `high/` e usa l'API
MEDIUM (`api.h`) come una libreria. Il livello LOW e MEDIUM restano senza
dipendenze grafiche.

## Perché

L'utente vuole arrivare a un client completo con grafica. Il MEDIUM già
tiene stato del mondo, luce, entità e giocatore e simula la fisica 1:1; il
HIGH li mostra e raccoglie l'input.

## Obiettivi del prototipo

- Finestra Metal (MTKView) con first-person guidato da `McLocalPlayer`
  (tastiera e mouse diventano `McPlayerInput`).
- Connessione a un server 26.3 con `McSession` MEDIUM; modalità senza
  rete: carica un mondo di prova, utile per i test.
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

## Verifica

Mesh: test unitari in C (numero di facce, UV, luce) senza GPU. Immagine:
rendering fuori schermo e confronto visivo con uno screenshot del client
vero della stessa scena (a occhio: non c'è oracolo bit per bit).
