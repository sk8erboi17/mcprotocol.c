# render_compare: real 26.3 client vs the Metal renderer

For a scene (a small JSON file) this tool produces two screenshots of the same
server state, one from the unmodified Minecraft 26.3 client and one from
`build/high` (render.m), and compares them: per-pixel difference, MAE, PSNR,
SSIM, per-region metrics, a side-by-side PNG and a JSON report. It is a
development aid: pixel equality is not expected (different rasterizer, filtering,
text antialiasing), the numbers show where the renderer drifts and whether a
change moved them the right way.

    make high                                  # the renderer (macOS)
    python3 tools/render_compare/rc.py run     # all scenes
    make render-compare                        # same, prints the table
    make render-compare RC_ARGS="night daylight --keep-client --keep-server"
    python3 tools/render_compare/rc.py list

Needs macOS and a desktop session (the real client opens a window; mouse and
keyboard input to it is ignored). Nothing from Mojang is committed: the client is
read from `../mcprotocol-ref/26.3` (`MC_REF_DIR`), the Fabric libraries and
assets are linked from the physics recorder's `.work` when present, else
downloaded (`rc.py fetch`, sha1 checked) into the git-ignored
`tools/render_compare/.work`. The renderer assets come from `assets/`
(`RC_ASSETS` to override; `make high-data` writes `reports/blocks.json`).

## What a run does

1. Starts a fresh vanilla 26.3 server on **port 25580**
   (`tools/live/.work/render-compare`; `--keep-server` reuses it). Ports 25565
   and 25575 are never used.
2. Launches the real client with the capture mod (`mod/`, built with plain
   `javac` like the physics recorder's mod, a separate jar and game directory,
   control port 25603): offline name `RcBot`, FOV 70, render distance 8, GUI scale
   auto, view bobbing off, graphics preset fancy (`--graphics fast`), HUD as
   default. The window is sized so the framebuffer is exactly the image size
   (Retina: 640x360 points for 1280x720 pixels; the driver relaunches once to
   fix this, and the mod box-filters by an integer factor if it still differs).
3. Per scene: rebuilds the arena (own origin at x = 600 * (n + 1), a flat
   patch reset to grass), sets time and weather, teleports `RcBot` with yaw
   and pitch, gives items, health, food, experience, runs the scene commands.
   The mod pins yaw and pitch (real mouse input is dropped), opens the
   inventory or a chest when asked, can hold left-click on a block (break
   progress) or swing the arm, waits N client ticks and saves the main
   framebuffer with the client's own `Screenshot.takeScreenshot` (the HUD is
   included; the chat is cleared first so join and command messages do not show).
4. Disconnects the real client (it stays on the title screen). The server
   saved the player, so `build/high --name RcBot --yaw Y --pitch P` joins with the
   same position, game mode, inventory and stats and renders the same state.
5. `compare.py` writes `out/<scene>.{vanilla,ours,diff,compare}.png` and
   `out/<scene>.json`; `out/summary.json` has all rows. The exit status is 1
   when a threshold fails or a capture failed.

## Scene format

`scenes/<name>.json` (or `.py` defining `SCENE = {...}`):

| key | meaning |
|---|---|
| `description` | one line |
| `floor` | feet level of the scene (default -60, the flat world; the world bottom is -64, so deep pits raise it, e.g. -40: the patch is filled up with dirt) |
| `time`, `weather`, `difficulty` | `time set`, `weather ... 1000000`, `difficulty` (default 6000, clear, peaceful) |
| `setup` | server console commands for the world; `{x}`, `{y}`, `{z}`, `{x+3}`, `{z-2}` are relative to the scene origin (feet level on grass) |
| `player` | `pos` [dx,dy,dz], `yaw`, `pitch`, `gamemode`, `health`, `food`, `xp_level` |
| `items` | slot -> `item [count]`: `weapon.mainhand`, `weapon.offhand`, `hotbar.N`, `inventory.N`, `armor.head`... (`item replace entity`) |
| `commands` | more console commands after the player is set up (`@bot` = the player) |
| `screen` | `"inventory"` (E) or `"chest"` with `"chest": [dx,dy,dz]` |
| `break` | `{pos:[dx,dy,dz], face, ticks}` hold left-click on a block for N ticks |
| `swing` | `{after_ticks: N}` swing the arm, capture N ticks later |
| `wait_ticks`, `settle_s` | extra client ticks before the shot; seconds to wait for chunks and light (default 5) |
| `thresholds` | `max_mae`, `min_ssim`, `min_psnr` (defaults MAE 40, SSIM 0.2) |
| `ours_frames`, `ours_hold` | `--frames` and `--hold` for build/high |

## Metrics

RGB, 8 bit. `mae` is the mean absolute channel error, `psnr` from the RMSE,
`ssim` the mean SSIM of the luma over non-overlapping 8x8 blocks. Regions are
fractions of the image: `hud` is the bottom 14% (hotbar, hearts, hunger, xp),
`hand` the right 40% of the rows between 45% and 86%, `world` the rest.
`compare.py A.png B.png --out-dir DIR` works on any two PNGs of the same size.

## Known differences that are not bugs

- Dropped items and the entity animations depend on the entity age, so two
  captures never agree on bobbing and spin.
- The hand swing cannot be frozen to a tick (render partial time), so `swing`
  and `break` are approximate.
- The renderer joins after the real client left, so anything that only exists
  while another player is connected (break progress shown to others, the
  open container) is not reproduced for it.

## Temporal stability (flicker) of plants

`flicker.py` measures how stable the picture is from frame to frame, with the real
client as the oracle. It builds a flat world with stripes of short_grass,
tall_grass, fern, poppy, dandelion, cornflower, oak_leaves, sweet_berry_bush and
wheat from 3 to 44 blocks in front of the player (own server, port 25601, own
directory `tools/live/.work/flicker-server`), then captures numbered frame
sequences of one camera path from both clients (day, clear, FOV 70, HUD hidden):

    python3 tools/render_compare/flicker.py capture --out DIR [--only pan005 ...] [--no-real]
    cc -O2 -o /tmp/fm tools/render_compare/flicker_metrics.c -lz -lm
    /tmp/fm DIR/pan005/vanilla_ 60 8     # prefix, frame count, pitch

Sequences: `static` (no motion: any change is noise), `pan02` / `pan005` (yaw step 0.2
and 0.05 degrees per frame, the second one sub-pixel), `walk` and `walkside` (camera
moved 0.05 blocks per frame). The capture mod op `seq` renders every frame with the
pinned view for 3 frames before it reads the framebuffer; our side uses
`build/high --record PREFIX --record-step DEG --record-count N --record-walk DX,DZ`.
`flicker_metrics` prints per screen band (near/mid/far ground distance, plus above the
horizon) the A-B-A blip rate, the share of pixels that changed, the mean frame
change and the second difference of the plant-coloured coverage; run it on both
sequences and compare the rows (the real client shimmers too at distance, so the
target is its numbers, not zero).
