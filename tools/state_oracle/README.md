# state oracle (O1 of the MEDIUM state layer)

Runs Mojang's 26.3 classes headless and writes `tests/fixtures/state/<scenario>.trace`,
the input of the C test of the client state layer (chat, tab list, scoreboard,
teams, boss bars, advancements, recipe book, stats, maps, commands, server links,
resource packs, chat suggestions).

    tools/state_oracle/run.sh            regenerate the fixtures
    tools/state_oracle/run.sh --check    regenerate twice (fresh JVMs), compare the two runs
                                         and the committed files

Needs Java 25 and the 26.3 client classpath (`../mcprotocol-ref/26.3/classpath.txt`
next to the main checkout, or `MC_REF_CLASSPATH`). Nothing of Mojang's is copied
into the repository, only generated traces. The registries/codecs come from
`tools/inventory_oracle/OracleEnv.java` (compiled together, not modified).
`STATE_ORACLE_IDS=<file> run.sh` also writes the packet ids the run used.

Method: real packet objects, encoded with the real `STREAM_CODEC`s over a
`RegistryFriendlyByteBuf` with the real registries; the bytes are decoded again
with the real clientbound codec and fed to the same Mojang objects the
`ClientPacketListener` handlers use (`LastSeenMessagesTracker`,
`MessageSignatureCache`, `Scoreboard`/`PlayerTeam`, `AdvancementTree`/
`AdvancementProgress`, `ClientRecipeBook`, `StatsCounter`, `MapItemSavedData`,
`LerpingBossEvent`, brigadier `CommandDispatcher` built through
`ClientboundCommandsPacket`, `SignableCommand`, `PlayerTabOverlay.PLAYER_COMPARATOR`).
Chat text uses the real en_us `Language`. Determinism: fixed times/salts/UUIDs/
signatures, sorted iteration of every hash map.

The modelled client has no Mojang services key (`enforcesSecureChat()==false`,
no signature validator): every `PlayerInfo` has no chat session and the
validator is `ACCEPT_UNSIGNED`. Operator permissions for command parsing.

## Trace grammar

```
mcstate 1
# comment
time <ms>                                   state clock (Util.getMillis equivalent; only boss lerp reads it, not dumped)
cfg <id> <hex>                              clientbound CONFIGURATION packet body (without packet id)
recv <id> <hex>                             clientbound PLAY packet body
send_chat <epoch_ms> <salt> <hex-utf8>
send_command <epoch_ms> <salt> <hex-utf8>   command without leading slash
send_input <epoch_ms> <salt> <hex-utf8>     chat box input: trimmed, normalizeSpace, 256 chars max; "/x" = command
request_stats | open_tab <hex-utf8 id or -> | resource_pack <uuid-hex32> <action 0..7>
recipe_seen <display id> | recipe_settings <book 0..3> <open 0|1> <filtering 0|1> | suggest <hex-utf8 text>
out <id> <hex>                              next expected serverbound packet of the preceding step, in order
no_out                                      nothing was sent by the preceding step
parse <hex-utf8 command> <valid 0|1> <signable 0|1>
dump <section> ... end                      exact expected dump text
```

Every `cfg`, `recv` and action step is followed by its `out` lines, or by one
`no_out` when it sent nothing (`parse` and `dump` are not steps). `recipe_settings`
also sets the local book settings (as the recipe book screen does) before sending.
`resource_pack` answers are sent with the PLAY id (50); answers produced while
handling a `cfg` resource pack push use the CONFIG id (6).

Ids used (verified against the real protocol templates): clientbound play
statistics 3, boss_bar 9, clear_titles 14, declare_commands 16, chat_suggestions 23,
hide_message 31, profileless_chat 33, map 52, player_chat 66, player_remove 70,
player_info 71, recipe_book_add 75, remove 76, settings 77, reset_score 80,
remove_resource_pack 81, add_resource_pack 82, select_advancement_tab 87, action_bar
89, display_objective 100, objective 108, teams 111, score 112, subtitle 114, title
116, title_time 117, system_chat 124, tab_list 125, advancements 133, update_recipes
136, server_links 140; config registry_data 7, reset_chat 6, add_resource_pack 9,
server_links 17; serverbound play ack 6, chat_command 7, chat_command_signed 8, chat 9,
client_command 12, command_suggestion 15, recipe_book settings 47 / seen 48,
resource_pack 50, seen_advancements 51. No id of the task's list was wrong.

## Dump grammar

Strings are `"..."` with `\\ \" \n` escapes; component text is `Component.getString()`.
UUIDs lowercase hyphenated; floats `0x%08x` raw bits.

* `chat`: `chat <system|player|disguised> text="" content="" sender="" type="" signed=<0|1> deleted=<0|1>`,
  last 100 lines, oldest first. `text` = displayed text (chat type decoration through the real
  en_us language), `content` = the undecorated content (`decoratedContent()` of the
  message, i.e. the unsigned content when the packet has one), `sender` = bound name text.
  System lines: sender="" type="". Overlay system chat and titles are not lines.
* `tab`: `header <"x"|none>`, `footer <"x"|none>`, `player <uuid> name="" mode= latency= listed= hat= order= display=`
  sorted by uuid string, `row <uuid> "<name>"` in `PLAYER_COMPARATOR` order (listed only, max 80);
  the name is the display name else team prefix + name + suffix.
* `scoreboard`: `objective <name> display="" render=<integer|hearts> format=<default|blank|styled|fixed:"x">`
  by name; `score <obj> <owner> value= display=<"x"|none> format=<none|blank|styled|fixed:"x">` by objective
  then owner (`#hidden` owners are included); `slot <0..18> <objective>` ascending.
* `teams`: `team <name> display="" prefix="" suffix="" color=<TeamColor id 0..15|-1> collision= nametag= options= members=a,b`
  by name; collision/nametag = enum ordinal, options = `packOptions()` (bit0 friendly fire, bit1 see invisible).
* `boss`: `boss <uuid> name="" progress=<bits of the target> color= overlay= darken= music= fog=` in insertion
  order (re-adding a known id replaces the bar in place). No lerp lines.
* `advancements`: `adv <id> parent= title= desc= frame=<0 task|1 challenge|2 goal> icon=<item id|-1> x= y= toast= hidden= done= criteria=<done>/<total>`
  by id (`x`/`y` are the bits of the node location sent in the packet); `tab <id|none>`.
* `recipes`: `recipe <display id> category=<registry id> group=<n|-1> highlight=` **sorted by display id**
  (ClientRecipeBook.known is a HashMap), `settings <0..3> open= filtering=` (crafting, furnace, blast_furnace, smoker),
  `propset <key> <item ids sorted, comma>` by key, `stonecutter <entry count>`.
* `stats`: `stat <type> <value registry id> <amount>` by type then value; type = id in the stat type registry
  (mined 0, crafted 1, used 2, broken 3, picked_up 4, dropped 5, killed 6, killed_by 7, custom 8).
* `maps`: `map <id> scale= locked= decorations= colors=<fnv1a-32 of the 16384 bytes>` by id,
  `deco <map id> <index> type=<registry id> x= y= rot= name=` (x, y signed bytes) in decoration order.
* `commands`: `commands nodes=<unique nodes incl. root, following redirects> roots=<sorted literal names>`.
* `misc`: `link <known type ordinal|-1> "<label>" "<url>"` (label = serialized known type name, e.g. report_bug, or the
  custom component text; entries whose url fails `Util.parseAndValidateUntrustedUri` are dropped; each packet
  replaces the list), `pack <uuid> "<url>" "<hash>" required= prompt=` in arrival order, `completions "a,b"` (sorted).

## Deviations and findings (what the real code does that differs from the task text)

1. **Chat lines are never `signed=1` nor `deleted=1`.** With no chat session the validator is
   `ACCEPT_UNSIGNED = PlayerChatMessage::removeSignature`, so the `GuiMessage` of a known sender has no signature, and the
   validation-error line of an unknown sender is added with `null` signature too. `ChatComponent.deleteMessage`
   therefore never finds a line: `delete_chat` only does `lastSeen.ignorePending` (and must reference a cached
   signature id, otherwise the real client disconnects). The fixtures keep `deleted=0`.
2. **The last-seen bitset is always empty.** The tracker is only fed by `markMessageAsProcessed(sig, false)` for unknown
   senders (a `null` entry), so `send_chat` shows offset + empty bitset + checksum byte 1; the offset is what varies.
   `message_acknowledgement` is sent when the pending offset exceeds 64 (65 in `chat_signed`). Equal consecutive
   signatures do not count (`addPending`).
3. Player chat of an unknown sender shows `decorate(chat.validation_error)` ("Chat validation error"); content is that text.
4. `reset_chat` (config) resets index, cache and tracker; the retained lines stay (the real client restores the chat state).
5. Resource packs: the real client delegates to `DownloadedPackSource`/screens (needs `Minecraft`); the oracle models the
   observable list (push appends, a push with a known uuid removes the old entry and appends the new one, pop one/all) and
   the `INVALID_URL` answer for non http(s) urls (`parseResourcePackUrl` logic). Not a Mojang object run.
6. `ClientAdvancements.update` needs `Minecraft` only for toasts/telemetry; the same code is repeated on the real
   `AdvancementTree`/`AdvancementProgress`. Progress for unknown advancements is ignored. `done` = `AdvancementProgress.isDone()`.
7. Recipe displays: real ones from the vanilla recipe manager (first display of each distinct shape, listed in comments) plus
   three synthetic ones (ids 5001-5003) because vanilla never emits composite / with_remainder / empty / any_fuel / dyed-demo
   slot displays. `update_recipes` is the real vanilla packet (property sets sorted, as the inventory oracle does).
8. Teams `color` prints the `TeamColor` id (26.3 sends `Optional<TeamColor>`, ids 0..15 equal the old formatting ids).
9. Command parsing is done as an operator (all permissions, restricted allowed); the tree is the real `Commands` dispatcher
   filtered with the OWNER permission set, sent through `ClientboundCommandsPacket`. `signable` follows `SignableCommand.of`
   (e.g. `execute as @a run say hi` is not signable: the redirect is not followed by the visitor).
10. Stats/maps/etc. dumps list only what was set (zero amounts sent by the server are kept as 0).
11. `time` is emitted but nothing dumped depends on it (boss lerp is not dumped).
