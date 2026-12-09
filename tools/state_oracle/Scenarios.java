import java.util.ArrayList;
import java.util.EnumSet;
import java.util.List;
import java.util.Optional;
import java.util.UUID;
import net.minecraft.ChatFormatting;
import net.minecraft.client.gui.components.LerpingBossEvent;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.chat.ChatType;
import net.minecraft.network.chat.Component;
import net.minecraft.network.chat.FilterMask;
import net.minecraft.network.chat.LastSeenMessages;
import net.minecraft.network.chat.MessageSignature;
import net.minecraft.network.chat.MessageSignatureCache;
import net.minecraft.network.chat.MutableComponent;
import net.minecraft.network.chat.SignedMessageBody;
import net.minecraft.network.chat.Style;
import net.minecraft.network.chat.numbers.BlankFormat;
import net.minecraft.network.chat.numbers.FixedFormat;
import net.minecraft.network.chat.numbers.NumberFormat;
import net.minecraft.network.chat.numbers.StyledFormat;
import net.minecraft.network.protocol.common.ClientboundResourcePackPopPacket;
import net.minecraft.network.protocol.common.ClientboundResourcePackPushPacket;
import net.minecraft.network.protocol.common.ClientboundServerLinksPacket;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
import net.minecraft.network.protocol.configuration.ClientboundResetChatPacket;
import net.minecraft.network.protocol.game.*;
import net.minecraft.server.ServerLinks;
import net.minecraft.world.BossEvent;
import net.minecraft.world.level.GameType;
import net.minecraft.world.scores.DisplaySlot;
import net.minecraft.world.scores.Objective;
import net.minecraft.world.scores.PlayerTeam;
import net.minecraft.world.scores.Scoreboard;
import net.minecraft.world.scores.Team;
import net.minecraft.world.scores.TeamColor;
import net.minecraft.world.scores.criteria.ObjectiveCriteria;

import static net.minecraft.network.chat.ChatType.CHAT;

/** the chat, tab, scoreboard, team, boss bar, command and misc scenarios */
final class Scenarios {
    private Scenarios() {
    }

    // server side mirror of the signature cache and of the global chat index
    static final class Server {
        final MessageSignatureCache cache = MessageSignatureCache.createDefault();
        final List<MessageSignature> recent = new ArrayList<>();
        int global;
        int index;
        int sigSeed;

        ClientboundPlayerChatPacket signed(final UUID sender, final String text, final long millis, final long salt, final int refs,
                                           final net.minecraft.network.chat.ChatType.Bound type) {
            List<MessageSignature> seen = new ArrayList<>(recent.subList(Math.max(0, recent.size() - refs), recent.size()));
            SignedMessageBody body = new SignedMessageBody(text, java.time.Instant.ofEpochMilli(millis), salt, new LastSeenMessages(seen));
            MessageSignature sig = new MessageSignature(StateOracle.sig(++sigSeed));
            SignedMessageBody.Packed packed = body.pack(cache);
            cache.push(body, sig);
            recent.add(sig);
            return new ClientboundPlayerChatPacket(global++, sender, index++, Optional.of(sig), packed, Optional.empty(), FilterMask.PASS_THROUGH, type);
        }

        ClientboundPlayerChatPacket unsigned(final UUID sender, final String text, final long millis, final net.minecraft.network.chat.ChatType.Bound type,
                                             final Component unsignedContent) {
            SignedMessageBody body = new SignedMessageBody(text, java.time.Instant.ofEpochMilli(millis), 0L, LastSeenMessages.EMPTY);
            cache.push(body, null);
            return new ClientboundPlayerChatPacket(global++, sender, index++, Optional.empty(), body.pack(cache), Optional.ofNullable(unsignedContent),
                FilterMask.PASS_THROUGH, type);
        }
    }

    static void chatConfig(final StateOracle.S s) {
        List<ClientboundRegistryDataPacket> packets = new ArrayList<>();
        StateOracle.env.registryDataPackets(packets::add);
        for (ClientboundRegistryDataPacket p : packets) {
            if (p.registry().equals(Registries.CHAT_TYPE)) {
                s.cfg(p);
            }
        }
    }

    static void join(final StateOracle.S s, final UUID id, final String name, final GameType mode) {
        s.recv(StateOracle.infoPacket(
            EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.ADD_PLAYER, ClientboundPlayerInfoUpdatePacket.Action.INITIALIZE_CHAT,
                ClientboundPlayerInfoUpdatePacket.Action.UPDATE_GAME_MODE, ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LISTED,
                ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LATENCY, ClientboundPlayerInfoUpdatePacket.Action.UPDATE_DISPLAY_NAME,
                ClientboundPlayerInfoUpdatePacket.Action.UPDATE_HAT, ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LIST_ORDER),
            List.of(StateOracle.entry(id, name, true, 25, mode, null, true, 0))));
    }

    // ------------------------------------------------------------------ chat

    static void chatUnsigned(final StateOracle.S s) {
        s.time(1000);
        s.comment("config: the chat_type registry (entry order gives the holder ids of player_chat / profileless_chat)");
        chatConfig(s);
        s.comment("the command tree an operator receives");
        s.recv(StateOracle.commandsPacket());
        UUID steve = StateOracle.uid(1);
        UUID alex = StateOracle.uid(2);
        join(s, steve, "Steve", GameType.SURVIVAL);
        join(s, alex, "Alex", GameType.CREATIVE);
        Server server = new Server();
        s.recv(new ClientboundSystemChatPacket(StateOracle.lit("Welcome to the server"), false));
        s.recv(new ClientboundSystemChatPacket(StateOracle.lit("overlay is not a chat line"), true));
        s.recv(new ClientboundSystemChatPacket(StateOracle.lit("[Server] ").append(StateOracle.lit("restart in 5 minutes").withStyle(ChatFormatting.RED)), false));
        s.comment("hud packets: no chat line, nothing sent");
        s.recv(new ClientboundSetActionBarTextPacket(StateOracle.lit("action bar")));
        s.recv(new ClientboundSetTitleTextPacket(StateOracle.lit("Title")));
        s.recv(new ClientboundSetSubtitleTextPacket(StateOracle.lit("Subtitle")));
        s.recv(new ClientboundSetTitlesAnimationPacket(10, 70, 20));
        s.recv(new ClientboundClearTitlesPacket(true));
        s.comment("profileless chat (disguised): say, msg, emote, team msg bindings");
        s.recv(new ClientboundDisguisedChatPacket(StateOracle.lit("hello from the console"), StateOracle.bound(ChatType.SAY_COMMAND, StateOracle.lit("Server"))));
        s.recv(new ClientboundDisguisedChatPacket(StateOracle.lit("psst"), StateOracle.bound(ChatType.MSG_COMMAND_INCOMING, StateOracle.lit("Alex"), StateOracle.lit("Steve"))));
        s.recv(new ClientboundDisguisedChatPacket(StateOracle.lit("psst back"), StateOracle.bound(ChatType.MSG_COMMAND_OUTGOING, StateOracle.lit("Alex"), StateOracle.lit("Steve"))));
        s.recv(new ClientboundDisguisedChatPacket(StateOracle.lit("waves"), StateOracle.bound(ChatType.EMOTE_COMMAND, StateOracle.lit("Alex"))));
        s.recv(new ClientboundDisguisedChatPacket(StateOracle.lit("red team rocks"),
            StateOracle.bound(ChatType.TEAM_MSG_COMMAND_INCOMING, StateOracle.lit("Alex"), StateOracle.lit("Red"))));
        s.recv(new ClientboundDisguisedChatPacket(StateOracle.lit("sent to red"),
            StateOracle.bound(ChatType.TEAM_MSG_COMMAND_OUTGOING, StateOracle.lit("Alex"), StateOracle.lit("Red"))));
        s.comment("player chat from known players, no signature (the C client has no profile key: signature is dropped anyway)");
        s.recv(server.unsigned(steve, "hi everyone", 1700000000000L, StateOracle.bound(CHAT, StateOracle.lit("Steve")), null));
        s.recv(server.unsigned(alex, "hello", 1700000001000L,
            StateOracle.bound(CHAT, StateOracle.lit("[Admin] ").append(StateOracle.lit("Alex").withStyle(ChatFormatting.GREEN))), StateOracle.lit("hello (edited by the server)")));
        s.recv(server.signed(steve, "signed but shown unsigned", 1700000002000L, 77L, 0, StateOracle.bound(CHAT, StateOracle.lit("Steve"))));
        s.dump("chat");
        s.comment("serverbound chat: the unsigned encoder sends no signature, last seen update from the tracker");
        s.sendChat(1700000010000L, 1111L, "plain message");
        s.sendCommand(1700000011000L, 2222L, "say hi");
        s.sendCommand(1700000012000L, 3333L, "gamemode creative");
        s.sendCommand(1700000013000L, 4444L, "msg Alex secret words");
        s.sendInput(1700000014000L, 5555L, "/say   hello    there  ");
        s.sendInput(1700000015000L, 6666L, "   just chatting  ");
        s.sendInput(1700000016000L, 7777L, "/tp @s 1 2 3");
        s.comment("the 256 character limit of the chat box (StringUtil.trimChatMessage)");
        s.sendInput(1700000017000L, 8888L, "x".repeat(300));
        s.parse("say hi");
        s.parse("gamemode creative");
        s.parse("gamemode nope");
        s.dump("chat");
    }

    static void chatSigned(final StateOracle.S s) {
        s.time(2000);
        chatConfig(s);
        s.recv(StateOracle.commandsPacket());
        UUID steve = StateOracle.uid(1);
        UUID ghost = StateOracle.uid(9);
        join(s, steve, "Steve", GameType.SURVIVAL);
        Server server = new Server();
        ChatType.Bound steveType = StateOracle.bound(CHAT, StateOracle.lit("Steve"));
        ChatType.Bound ghostType = StateOracle.bound(CHAT, StateOracle.lit("Ghost"));
        s.comment("signed message of a known player: shown without signature, the tracker stays empty, the cache is fed");
        s.recv(server.signed(steve, "first", 1700000100000L, 1L, 0, steveType));
        s.comment("signed messages of a sender without player_info: validation error line, tracker offset grows");
        s.recv(server.signed(ghost, "second", 1700000101000L, 2L, 1, ghostType));
        s.recv(server.signed(ghost, "third", 1700000102000L, 3L, 2, ghostType));
        s.recv(server.signed(ghost, "fourth", 1700000103000L, 4L, 3, ghostType));
        s.dump("chat");
        s.sendChat(1700000110000L, 10L, "after three");
        s.sendChat(1700000111000L, 11L, "again");
        s.comment("delete_chat of a cached signature (packed id 0 = the newest): ignorePending, no line changes");
        s.recv(new ClientboundDeleteChatPacket(new MessageSignature.Packed(0)));
        s.dump("chat");
        s.comment("more than 64 pending messages: message_acknowledgement once the offset passes 64");
        for (int i = 0; i < 70; i++) {
            s.recv(server.signed(ghost, "bulk " + i, 1700000200000L + i * 100L, 100L + i, Math.min(i, 20), ghostType));
        }
        s.sendCommand(1700000300000L, 12L, "say after the burst");
        s.sendChat(1700000301000L, 13L, "last");
        s.dump("chat");
        s.comment("reset_chat (configuration): index, cache and tracker restart");
        s.cfg(ClientboundResetChatPacket.INSTANCE);
        Server fresh = new Server();
        s.recv(fresh.signed(ghost, "after reset", 1700000400000L, 5L, 0, ghostType));
        s.sendChat(1700000401000L, 14L, "post reset");
        s.dump("chat");
    }

    // ------------------------------------------------------------------- tab

    static void tab(final StateOracle.S s) {
        s.time(3000);
        UUID a = StateOracle.uid(1);
        UUID b = StateOracle.uid(2);
        UUID c = StateOracle.uid(3);
        UUID d = StateOracle.uid(4);
        s.comment("full add of four players");
        s.recv(StateOracle.infoPacket(
            EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.ADD_PLAYER, ClientboundPlayerInfoUpdatePacket.Action.INITIALIZE_CHAT,
                ClientboundPlayerInfoUpdatePacket.Action.UPDATE_GAME_MODE, ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LISTED,
                ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LATENCY, ClientboundPlayerInfoUpdatePacket.Action.UPDATE_DISPLAY_NAME,
                ClientboundPlayerInfoUpdatePacket.Action.UPDATE_HAT, ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LIST_ORDER),
            List.of(
                StateOracle.entry(a, "Zed", true, 12, GameType.SURVIVAL, null, true, 0),
                StateOracle.entry(b, "alice", true, 40, GameType.CREATIVE, StateOracle.lit("Queen Alice").withStyle(ChatFormatting.GOLD), false, 0),
                StateOracle.entry(c, "Bob", true, 150, GameType.SPECTATOR, null, true, 0),
                StateOracle.entry(d, "Carl", false, 300, GameType.ADVENTURE, null, true, 5))));
        s.dump("tab");
        s.comment("update game mode / latency / listed / display name / hat / list order in separate packets");
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_GAME_MODE),
            List.of(StateOracle.entry(a, null, false, 0, GameType.SPECTATOR, null, true, 0))));
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LATENCY),
            List.of(StateOracle.entry(c, null, false, 77, GameType.SURVIVAL, null, true, 0))));
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LISTED),
            List.of(StateOracle.entry(d, null, true, 0, GameType.SURVIVAL, null, true, 0))));
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_DISPLAY_NAME),
            List.of(StateOracle.entry(c, null, false, 0, GameType.SURVIVAL, StateOracle.lit("Builder ").append(StateOracle.lit("Bob")), true, 0))));
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_HAT),
            List.of(StateOracle.entry(b, null, false, 0, GameType.SURVIVAL, null, true, 0))));
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LIST_ORDER),
            List.of(StateOracle.entry(b, null, false, 0, GameType.SURVIVAL, null, true, 9), StateOracle.entry(a, null, false, 0, GameType.SURVIVAL, null, true, -3))));
        s.dump("tab");
        s.comment("an update for an unknown player is ignored");
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LATENCY),
            List.of(StateOracle.entry(StateOracle.uid(77), null, false, 5, GameType.SURVIVAL, null, true, 0))));
        s.recv(StateOracle.infoPacket(EnumSet.of(ClientboundPlayerInfoUpdatePacket.Action.UPDATE_LIST_ORDER),
            List.of(StateOracle.entry(b, null, false, 0, GameType.SURVIVAL, null, true, 0), StateOracle.entry(a, null, false, 0, GameType.SURVIVAL, null, true, 0),
                StateOracle.entry(d, null, false, 0, GameType.SURVIVAL, null, true, 0))));
        s.comment("teams sort the rows (team name before player name, case insensitive names inside a team)");
        Scoreboard sb = new Scoreboard();
        PlayerTeam ta = sb.addPlayerTeam("b_team");
        ta.setPlayerPrefix(StateOracle.lit("[B] "));
        ta.setPlayerSuffix(StateOracle.lit(" <"));
        ta.setColor(Optional.of(TeamColor.RED));
        sb.addPlayerToTeam("Zed", ta);
        sb.addPlayerToTeam("Bob", ta);
        PlayerTeam tb = sb.addPlayerTeam("a_team");
        tb.setPlayerPrefix(StateOracle.lit("(A) "));
        sb.addPlayerToTeam("Carl", tb);
        s.recv(ClientboundSetPlayerTeamPacket.createAddOrModifyPacket(ta, true));
        s.recv(ClientboundSetPlayerTeamPacket.createAddOrModifyPacket(tb, true));
        s.dump("tab");
        s.comment("remove players");
        s.recv(new ClientboundPlayerInfoRemovePacket(List.of(a, StateOracle.uid(55))));
        s.dump("tab");
        s.comment("header / footer set, then cleared with empty components");
        s.recv(new ClientboundTabListPacket(StateOracle.lit("Header line 1\nline 2"), StateOracle.lit("Footer").withStyle(ChatFormatting.YELLOW)));
        s.dump("tab");
        s.recv(new ClientboundTabListPacket(Component.empty(), Component.empty()));
        s.dump("tab");
        s.recv(new ClientboundTabListPacket(StateOracle.lit("only header"), Component.empty()));
        s.dump("tab");
    }

    // ------------------------------------------------------------ scoreboard

    static void scoreboard(final StateOracle.S s) {
        s.time(4000);
        Scoreboard srv = new Scoreboard();
        s.comment("objectives: add / change / remove, number formats");
        Objective kills = srv.addObjective("kills", ObjectiveCriteria.DUMMY, StateOracle.lit("Kills").withStyle(ChatFormatting.RED), ObjectiveCriteria.RenderType.INTEGER, false, null);
        Objective hp = srv.addObjective("health", ObjectiveCriteria.DUMMY, StateOracle.lit("Health"), ObjectiveCriteria.RenderType.HEARTS, false, BlankFormat.INSTANCE);
        Objective styled = srv.addObjective("styled", ObjectiveCriteria.DUMMY, StateOracle.lit("Styled"), ObjectiveCriteria.RenderType.INTEGER, false,
            new StyledFormat(Style.EMPTY.withColor(ChatFormatting.GOLD)));
        Objective fixed = srv.addObjective("fixed", ObjectiveCriteria.DUMMY, StateOracle.lit("Fixed"), ObjectiveCriteria.RenderType.INTEGER, false,
            new FixedFormat(StateOracle.lit("many")));
        Objective tmp = srv.addObjective("tmp", ObjectiveCriteria.DUMMY, StateOracle.lit("Temporary"), ObjectiveCriteria.RenderType.INTEGER, false, null);
        for (Objective o : List.of(kills, hp, styled, fixed, tmp)) {
            s.recv(new ClientboundSetObjectivePacket(o, 0));
        }
        s.dump("scoreboard");
        kills.setDisplayName(StateOracle.lit("Kills!"));
        kills.setRenderType(ObjectiveCriteria.RenderType.HEARTS);
        kills.setNumberFormat(new FixedFormat(StateOracle.lit("lots")));
        s.recv(new ClientboundSetObjectivePacket(kills, 2));
        s.recv(new ClientboundSetObjectivePacket(tmp, 1));
        s.comment("scores: set with display and number format overrides, then reset");
        s.recv(new ClientboundSetScorePacket("Steve", "kills", 5, Optional.empty(), Optional.empty()));
        s.recv(new ClientboundSetScorePacket("Alex", "kills", -3, Optional.of(StateOracle.lit("Alex the great")), Optional.empty()));
        s.recv(new ClientboundSetScorePacket("Alex", "health", 20, Optional.empty(), Optional.of(new FixedFormat(StateOracle.lit("full")))));
        s.recv(new ClientboundSetScorePacket("Steve", "styled", 123456, Optional.empty(), Optional.of(BlankFormat.INSTANCE)));
        s.recv(new ClientboundSetScorePacket("Steve", "fixed", 1, Optional.empty(), Optional.of(new StyledFormat(Style.EMPTY.withBold(true)))));
        s.recv(new ClientboundSetScorePacket("#hidden", "kills", 1, Optional.empty(), Optional.empty()));
        s.comment("score for an unknown objective is ignored");
        s.recv(new ClientboundSetScorePacket("Steve", "nothere", 1, Optional.empty(), Optional.empty()));
        s.recv(new ClientboundSetScorePacket("Steve", "kills", 6, Optional.empty(), Optional.empty()));
        s.dump("scoreboard");
        s.recv(new ClientboundResetScorePacket("Steve", "kills"));
        s.recv(new ClientboundResetScorePacket("Alex", null));
        s.dump("scoreboard");
        s.comment("display slots, incl. a team sidebar slot (id 15 = sidebar.team.red)");
        s.recv(new ClientboundSetDisplayObjectivePacket(DisplaySlot.SIDEBAR, kills));
        s.recv(new ClientboundSetDisplayObjectivePacket(DisplaySlot.LIST, hp));
        s.recv(new ClientboundSetDisplayObjectivePacket(DisplaySlot.BELOW_NAME, styled));
        s.recv(new ClientboundSetDisplayObjectivePacket(DisplaySlot.TEAM_RED, fixed));
        s.recv(new ClientboundSetDisplayObjectivePacket(DisplaySlot.TEAM_WHITE, kills));
        s.dump("scoreboard");
        s.comment("removing an objective clears its slots and scores; an empty name clears a slot");
        s.recv(new ClientboundSetObjectivePacket(styled, 1));
        s.recv(new ClientboundSetDisplayObjectivePacket(DisplaySlot.SIDEBAR, null));
        s.dump("scoreboard");
    }

    // ----------------------------------------------------------------- teams

    static void teams(final StateOracle.S s) {
        s.time(5000);
        Scoreboard srv = new Scoreboard();
        PlayerTeam red = srv.addPlayerTeam("red");
        red.setDisplayName(StateOracle.lit("Red Team"));
        red.setPlayerPrefix(StateOracle.lit("[R] "));
        red.setPlayerSuffix(StateOracle.lit(" *"));
        red.setColor(Optional.of(TeamColor.RED));
        red.setAllowFriendlyFire(true);
        red.setSeeFriendlyInvisibles(false);
        red.setNameTagVisibility(Team.Visibility.HIDE_FOR_OTHER_TEAMS);
        red.setCollisionRule(Team.CollisionRule.PUSH_OWN_TEAM);
        srv.addPlayerToTeam("Steve", red);
        srv.addPlayerToTeam("Alex", red);
        PlayerTeam blue = srv.addPlayerTeam("blue");
        blue.setColor(Optional.of(TeamColor.BLUE));
        blue.setSeeFriendlyInvisibles(true);
        PlayerTeam plain = srv.addPlayerTeam("plain");
        s.comment("add three teams (with members), then modify, join, leave, remove");
        s.recv(ClientboundSetPlayerTeamPacket.createAddOrModifyPacket(red, true));
        s.recv(ClientboundSetPlayerTeamPacket.createAddOrModifyPacket(blue, true));
        s.recv(ClientboundSetPlayerTeamPacket.createAddOrModifyPacket(plain, true));
        s.dump("teams");
        red.setDisplayName(StateOracle.lit("Reds"));
        red.setColor(Optional.empty());
        red.setNameTagVisibility(Team.Visibility.NEVER);
        red.setCollisionRule(Team.CollisionRule.NEVER);
        red.setAllowFriendlyFire(false);
        red.setSeeFriendlyInvisibles(true);
        s.recv(ClientboundSetPlayerTeamPacket.createAddOrModifyPacket(red, false));
        s.recv(ClientboundSetPlayerTeamPacket.createPlayerPacket(blue, "Bob", ClientboundSetPlayerTeamPacket.Action.ADD));
        s.recv(ClientboundSetPlayerTeamPacket.createPlayerPacket(blue, "Carl", ClientboundSetPlayerTeamPacket.Action.ADD));
        s.recv(ClientboundSetPlayerTeamPacket.createPlayerPacket(red, "Alex", ClientboundSetPlayerTeamPacket.Action.REMOVE));
        s.dump("teams");
        s.comment("a player switching team: joining another team removes it from the first one");
        s.recv(ClientboundSetPlayerTeamPacket.createPlayerPacket(blue, "Steve", ClientboundSetPlayerTeamPacket.Action.ADD));
        s.recv(ClientboundSetPlayerTeamPacket.createRemovePacket(plain));
        s.dump("teams");
        s.comment("an update for an unknown team is ignored");
        s.recv(ClientboundSetPlayerTeamPacket.createPlayerPacket(plain, "Dan", ClientboundSetPlayerTeamPacket.Action.ADD));
        s.dump("teams");
    }

    // ------------------------------------------------------------------ boss

    static void boss(final StateOracle.S s) {
        s.time(6000);
        UUID u1 = StateOracle.uid(1);
        UUID u2 = StateOracle.uid(2);
        LerpingBossEvent e1 = new LerpingBossEvent(u1, StateOracle.lit("Ender Dragon").withStyle(ChatFormatting.DARK_PURPLE), 1.0F, BossEvent.BossBarColor.PINK,
            BossEvent.BossBarOverlay.PROGRESS, true, true, false);
        LerpingBossEvent e2 = new LerpingBossEvent(u2, StateOracle.lit("Wither"), 0.25F, BossEvent.BossBarColor.PURPLE,
            BossEvent.BossBarOverlay.NOTCHED_20, false, false, true);
        s.recv(ClientboundBossEventPacket.createAddPacket(e1));
        s.recv(ClientboundBossEventPacket.createAddPacket(e2));
        s.dump("boss");
        s.time(6050);
        e1.setProgress(0.5F);
        s.recv(ClientboundBossEventPacket.createUpdateProgressPacket(e1));
        e2.setName(StateOracle.lit("Wither (angry)"));
        s.recv(ClientboundBossEventPacket.createUpdateNamePacket(e2));
        e2.setColor(BossEvent.BossBarColor.WHITE);
        e2.setOverlay(BossEvent.BossBarOverlay.NOTCHED_6);
        s.recv(ClientboundBossEventPacket.createUpdateStylePacket(e2));
        e1.setDarkenScreen(false);
        e1.setPlayBossMusic(false);
        e1.setCreateWorldFog(true);
        s.recv(ClientboundBossEventPacket.createUpdatePropertiesPacket(e1));
        s.dump("boss");
        s.comment("re-adding a known id replaces the bar but keeps its position in the insertion order");
        LerpingBossEvent e1b = new LerpingBossEvent(u1, StateOracle.lit("Dragon again"), 0.125F, BossEvent.BossBarColor.GREEN,
            BossEvent.BossBarOverlay.NOTCHED_12, true, false, false);
        s.recv(ClientboundBossEventPacket.createAddPacket(e1b));
        s.dump("boss");
        s.recv(ClientboundBossEventPacket.createRemovePacket(u1));
        s.dump("boss");
        LerpingBossEvent e3 = new LerpingBossEvent(StateOracle.uid(3), StateOracle.lit("Third"), 0.0F, BossEvent.BossBarColor.YELLOW,
            BossEvent.BossBarOverlay.NOTCHED_10, false, true, true);
        s.recv(ClientboundBossEventPacket.createAddPacket(e3));
        s.recv(ClientboundBossEventPacket.createRemovePacket(u2));
        s.dump("boss");
    }

    // -------------------------------------------------------------- commands

    static final String[] PARSE = {
        "say hello world", "msg Steve hi there", "tell Steve hi", "w Steve hi", "me waves", "teammsg red go go", "tm red go",
        "tp @s 1 2 3", "tp Steve", "tp Steve Alex", "tp @s ~ ~1 ~", "teleport @a 0 64 0 90 0", "give @s minecraft:diamond 5", "give @s stick",
        "execute as @a run say hi", "execute as @a at @s run tp ~ ~1 ~", "execute if entity @e[type=pig] run say pig",
        "scoreboard players set Steve kills 5", "scoreboard players add @a kills 1", "scoreboard objectives list",
        "tellraw @a {\"text\":\"hi\"}", "title @a title {\"text\":\"T\"}", "title @a times 10 70 20", "gamemode creative", "gamemode survival Steve",
        "time set day", "time set 1000", "effect give @s minecraft:speed 30 1", "summon minecraft:zombie ~ ~ ~ {NoAI:1b}",
        "gamemode creativ", "say", "unknowncmd 1 2", "tp @s 1 2", "effect give", "data get entity @s Health", "kill @e[type=item]",
        "setblock 0 64 0 minecraft:stone", "fill 0 0 0 1 1 1 minecraft:air replace", "help", "list", "seed",
    };

    static void commands(final StateOracle.S s) {
        s.time(7000);
        s.comment("declare_commands of the real server dispatcher (operator view) sent through ClientboundCommandsPacket");
        s.recv(StateOracle.commandsPacket());
        s.dump("commands");
        for (String c : PARSE) {
            s.parse(c);
        }
        s.comment("what the chat box would send (command_chat vs signed command)");
        s.sendCommand(1700000500000L, 1L, "say hello world");
        s.sendCommand(1700000501000L, 2L, "tp @s 1 2 3");
        s.sendCommand(1700000502000L, 3L, "tellraw @a {\"text\":\"hi\"}");
        s.sendCommand(1700000503000L, 4L, "msg Steve hi there");
        s.sendCommand(1700000504000L, 5L, "me waves");
        s.sendCommand(1700000505000L, 6L, "teammsg red go go");
        s.sendCommand(1700000506000L, 7L, "execute as @a run say hi");
        s.sendCommand(1700000507000L, 8L, "gamemode creativ");
        s.comment("tab completion request");
        s.suggest(1, "gamemode ");
    }

    // ------------------------------------------------------------------ misc

    static void misc(final StateOracle.S s) {
        s.time(8000);
        s.comment("server links in the configuration state (known + custom, one invalid dropped)");
        s.cfg(new ClientboundServerLinksPacket(List.of(
            new ServerLinks.UntrustedEntry(com.mojang.datafixers.util.Either.left(ServerLinks.KnownLinkType.BUG_REPORT), "https://example.com/bugs"),
            new ServerLinks.UntrustedEntry(com.mojang.datafixers.util.Either.left(ServerLinks.KnownLinkType.WEBSITE), "https://example.com/"),
            new ServerLinks.UntrustedEntry(com.mojang.datafixers.util.Either.right(StateOracle.lit("Our Discord").withStyle(ChatFormatting.AQUA)), "https://discord.example.com/invite/x"),
            new ServerLinks.UntrustedEntry(com.mojang.datafixers.util.Either.left(ServerLinks.KnownLinkType.NEWS), "ftp://example.com/not-http"))));
        s.dump("misc");
        s.comment("server links in play replace the configuration ones");
        s.recv(new ClientboundServerLinksPacket(List.of(
            new ServerLinks.UntrustedEntry(com.mojang.datafixers.util.Either.left(ServerLinks.KnownLinkType.ANNOUNCEMENTS), "https://example.com/ann"),
            new ServerLinks.UntrustedEntry(com.mojang.datafixers.util.Either.right(StateOracle.lit("Shop")), "https://shop.example.com/"))));
        s.dump("misc");
        s.comment("resource packs: push with / without prompt, an invalid url is answered, pop one, pop all");
        UUID p1 = StateOracle.uid(0x11);
        UUID p2 = StateOracle.uid(0x22);
        UUID p3 = StateOracle.uid(0x33);
        s.cfg(new ClientboundResourcePackPushPacket(p1, "https://example.com/pack1.zip", "0123456789abcdef0123456789abcdef01234567", true,
            Optional.of(StateOracle.lit("Please accept").withStyle(ChatFormatting.BOLD))));
        s.recv(new ClientboundResourcePackPushPacket(p2, "https://example.com/pack2.zip", "", false, Optional.empty()));
        s.recv(new ClientboundResourcePackPushPacket(p3, "file:///etc/passwd", "", false, Optional.empty()));
        s.dump("misc");
        s.recv(new ClientboundResourcePackPopPacket(Optional.of(p1)));
        s.dump("misc");
        s.recv(new ClientboundResourcePackPushPacket(p1, "https://example.com/pack1b.zip", "ffffffffffffffffffffffffffffffffffffffff", false, Optional.empty()));
        s.recv(new ClientboundResourcePackPopPacket(Optional.empty()));
        s.dump("misc");
        s.comment("chat suggestions: ADD, REMOVE, SET");
        s.recv(new ClientboundCustomChatCompletionsPacket(ClientboundCustomChatCompletionsPacket.Action.ADD, List.of("alpha", "beta", "gamma")));
        s.dump("misc");
        s.recv(new ClientboundCustomChatCompletionsPacket(ClientboundCustomChatCompletionsPacket.Action.REMOVE, List.of("beta", "nothere")));
        s.dump("misc");
        s.recv(new ClientboundCustomChatCompletionsPacket(ClientboundCustomChatCompletionsPacket.Action.SET, List.of("delta", "epsilon")));
        s.dump("misc");
        s.comment("client answers to the pack (play state ids)");
        s.resourcePack(p2, 3);
        s.resourcePack(p2, 0);
    }
}
