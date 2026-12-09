import com.mojang.authlib.GameProfile;
import com.mojang.brigadier.CommandDispatcher;
import com.mojang.brigadier.ParseResults;
import com.mojang.brigadier.builder.ArgumentBuilder;
import com.mojang.brigadier.builder.LiteralArgumentBuilder;
import com.mojang.brigadier.builder.RequiredArgumentBuilder;
import com.mojang.brigadier.arguments.ArgumentType;
import com.mojang.brigadier.tree.ArgumentCommandNode;
import com.mojang.brigadier.tree.CommandNode;
import com.mojang.brigadier.tree.RootCommandNode;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Instant;
import java.util.ArrayList;
import java.util.BitSet;
import java.util.Collection;
import java.util.Comparator;
import java.util.EnumSet;
import java.util.HashMap;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.TreeMap;
import java.util.UUID;
import net.minecraft.ChatFormatting;
import net.minecraft.client.gui.components.LerpingBossEvent;
import net.minecraft.client.multiplayer.ClientSuggestionProvider;
import net.minecraft.client.multiplayer.PlayerInfo;
import net.minecraft.commands.CommandBuildContext;
import net.minecraft.commands.Commands;
import net.minecraft.core.Holder;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.chat.ChatType;
import net.minecraft.network.chat.Component;
import net.minecraft.network.chat.LastSeenMessages;
import net.minecraft.network.chat.LastSeenMessagesTracker;
import net.minecraft.network.chat.MessageSignature;
import net.minecraft.network.chat.MessageSignatureCache;
import net.minecraft.network.chat.MutableComponent;
import net.minecraft.network.chat.SignableCommand;
import net.minecraft.network.chat.SignedMessageBody;
import net.minecraft.network.chat.SignedMessageChain;
import net.minecraft.network.chat.SignedMessageLink;
import net.minecraft.network.chat.PlayerChatMessage;
import net.minecraft.network.chat.FilterMask;
import net.minecraft.network.chat.Style;
import net.minecraft.network.chat.numbers.BlankFormat;
import net.minecraft.network.chat.numbers.FixedFormat;
import net.minecraft.network.chat.numbers.NumberFormat;
import net.minecraft.network.chat.numbers.StyledFormat;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.common.ClientboundResourcePackPopPacket;
import net.minecraft.network.protocol.common.ClientboundResourcePackPushPacket;
import net.minecraft.network.protocol.common.ClientboundServerLinksPacket;
import net.minecraft.network.protocol.common.ServerboundResourcePackPacket;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
import net.minecraft.network.protocol.configuration.ClientboundResetChatPacket;
import net.minecraft.network.protocol.game.*;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.ServerLinks;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.server.permissions.Permission;
import net.minecraft.server.permissions.PermissionCheck;
import net.minecraft.server.permissions.PermissionSet;
import net.minecraft.world.BossEvent;
import net.minecraft.world.level.GameType;
import net.minecraft.world.scores.DisplaySlot;
import net.minecraft.world.scores.Objective;
import net.minecraft.world.scores.PlayerScoreEntry;
import net.minecraft.world.scores.PlayerTeam;
import net.minecraft.world.scores.ScoreAccess;
import net.minecraft.world.scores.ScoreHolder;
import net.minecraft.world.scores.Scoreboard;
import net.minecraft.world.scores.TeamColor;
import net.minecraft.world.scores.Team;
import net.minecraft.world.scores.criteria.ObjectiveCriteria;

/**
 * O1 oracle of the MEDIUM state layer (chat, tab list, scoreboard, boss bars,
 * advancements, recipes, stats, maps, commands, links, resource packs): builds
 * real 26.3 packets, encodes them with the real stream codecs, runs the
 * client's own handler logic on Mojang objects and writes tests/fixtures/state/
 * &lt;scenario&gt;.trace ("mcstate 1", see README.md).
 *
 * Usage: StateOracle &lt;output dir&gt;
 */
public final class StateOracle {
    static OracleEnv env;
    static final TreeMap<String, String> IDS = new TreeMap<>();

    private StateOracle() {
    }

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            System.err.println("usage: StateOracle <output dir>");
            System.exit(2);
        }
        env = OracleEnv.load();
        Path dir = Path.of(args[0]);
        Files.createDirectories(dir);
        Map<String, java.util.function.Consumer<S>> scenarios = new LinkedHashMap<>();
        scenarios.put("chat_unsigned", Scenarios::chatUnsigned);
        scenarios.put("chat_signed", Scenarios::chatSigned);
        scenarios.put("tab", Scenarios::tab);
        scenarios.put("scoreboard", Scenarios::scoreboard);
        scenarios.put("teams", Scenarios::teams);
        scenarios.put("boss", Scenarios::boss);
        scenarios.put("advancements", Scenarios2::advancements);
        scenarios.put("recipes", Scenarios2::recipes);
        scenarios.put("stats", Scenarios2::stats);
        scenarios.put("maps", Scenarios2::maps);
        scenarios.put("commands", Scenarios::commands);
        scenarios.put("misc", Scenarios::misc);
        for (Map.Entry<String, java.util.function.Consumer<S>> e : scenarios.entrySet()) {
            S s = new S(e.getKey());
            e.getValue().accept(s);
            Files.writeString(dir.resolve(e.getKey() + ".trace"), s.o.toString(), StandardCharsets.UTF_8);
        }
        for (Map.Entry<String, String> e : IDS.entrySet()) {
            System.err.println("id " + e.getValue() + " " + e.getKey());
        }
        System.err.println("state oracle: " + scenarios.size() + " traces");
        System.exit(0);
    }

    // ------------------------------------------------------------ helpers

    static String hex(final byte[] b) {
        if (b.length == 0) {
            return "-";
        }
        StringBuilder sb = new StringBuilder();
        for (byte x : b) {
            sb.append(Character.forDigit((x >> 4) & 15, 16)).append(Character.forDigit(x & 15, 16));
        }
        return sb.toString();
    }

    static String hexs(final String s) {
        return hex(s.getBytes(StandardCharsets.UTF_8));
    }

    static String q(final String s) {
        return "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n") + "\"";
    }

    static String qc(final Component c) {
        return q(c.getString());
    }

    static String qn(final Component c) {
        return c == null ? "none" : qc(c);
    }

    static String fbits(final float f) {
        return String.format("0x%08x", Float.floatToRawIntBits(f));
    }

    static UUID uid(final int n) {
        return UUID.fromString(String.format("%08x-0000-4000-8000-%012x", n, n));
    }

    static MutableComponent lit(final String s) {
        return Component.literal(s);
    }

    static byte[] sig(final int n) {
        byte[] b = new byte[256];
        for (int i = 0; i < 256; i++) {
            b[i] = (byte)(n * 31 + i * 7 + (i >> 3));
        }
        return b;
    }

    static ChatType.Bound bound(final ResourceKey<ChatType> key, final Component name) {
        return new ChatType.Bound(env.registries.lookupOrThrow(Registries.CHAT_TYPE).getOrThrow(key), name, Optional.empty());
    }

    static ChatType.Bound bound(final ResourceKey<ChatType> key, final Component name, final Component target) {
        return new ChatType.Bound(env.registries.lookupOrThrow(Registries.CHAT_TYPE).getOrThrow(key), name, Optional.of(target));
    }

    static String typeId(final ChatType.Bound b) {
        return b.chatType().unwrapKey().orElseThrow().identifier().toString();
    }

    // ------------------------------------------------------- reflection

    @SuppressWarnings("unchecked")
    static <T> T get(final Object o, final Class<?> c, final String name) {
        try {
            Field f = c.getDeclaredField(name);
            f.setAccessible(true);
            return (T)f.get(o);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    static void set(final Object o, final Class<?> c, final String name, final Object value) {
        try {
            Field f = c.getDeclaredField(name);
            f.setAccessible(true);
            f.set(o, value);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    static ClientboundPlayerInfoUpdatePacket infoPacket(final EnumSet<ClientboundPlayerInfoUpdatePacket.Action> actions,
                                                        final List<ClientboundPlayerInfoUpdatePacket.Entry> entries) {
        try {
            Field uf = Class.forName("sun.misc.Unsafe").getDeclaredField("theUnsafe");
            uf.setAccessible(true);
            sun.misc.Unsafe unsafe = (sun.misc.Unsafe)uf.get(null);
            ClientboundPlayerInfoUpdatePacket p = (ClientboundPlayerInfoUpdatePacket)unsafe.allocateInstance(ClientboundPlayerInfoUpdatePacket.class);
            Field a = ClientboundPlayerInfoUpdatePacket.class.getDeclaredField("actions");
            a.setAccessible(true);
            a.set(p, actions);
            Field e = ClientboundPlayerInfoUpdatePacket.class.getDeclaredField("entries");
            e.setAccessible(true);
            e.set(p, List.copyOf(entries));
            return p;
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    static ClientboundPlayerInfoUpdatePacket.Entry entry(final UUID id, final String name, final boolean listed, final int latency,
                                                         final GameType mode, final Component display, final boolean hat, final int order) {
        return new ClientboundPlayerInfoUpdatePacket.Entry(id, name == null ? null : new GameProfile(id, name), listed, latency, mode, display, hat, order, null);
    }

    // ------------------------------------------------------- player info

    static final class OInfo extends PlayerInfo {
        final Scoreboard scoreboard;

        OInfo(final GameProfile profile, final Scoreboard scoreboard) {
            super(profile, false);
            this.scoreboard = scoreboard;
        }

        @Override
        public PlayerTeam getTeam() {
            return this.scoreboard.getPlayersTeam(this.getProfile().name());
        }

        void mode(final GameType g) {
            this.setGameMode(g);
        }

        void latency(final int l) {
            this.setLatency(l);
        }

        void clearSession() {
            this.clearChatSession(false);
        }
    }

    // ------------------------------------------------------- the trace

    /** one scenario: the trace being written and the client state it drives */
    static final class S {
        final String name;
        final StringBuilder o = new StringBuilder();
        final Client c = new Client();

        S(final String name) {
            this.name = name;
            this.o.append("mcstate 1\n# scenario ").append(name).append("\n");
        }

        void line(final String s) {
            this.o.append(s).append('\n');
        }

        void comment(final String s) {
            this.o.append("# ").append(s).append('\n');
        }

        void time(final long ms) {
            line("time " + ms);
            this.c.now = ms;
        }

        void flushOut() {
            if (this.c.out.isEmpty()) {
                line("no_out");
            }
            for (OracleEnv.Encoded e : this.c.out) {
                line("out " + e.id() + " " + hex(e.payload()));
            }
            this.c.out.clear();
        }

        void cfg(final Packet<?> p) {
            @SuppressWarnings("unchecked")
            Packet<? super net.minecraft.network.protocol.configuration.ClientConfigurationPacketListener> pp =
                (Packet<? super net.minecraft.network.protocol.configuration.ClientConfigurationPacketListener>)(Packet)p;
            OracleEnv.Encoded e = OracleEnv.encodeClientboundConfiguration(pp);
            IDS.put("cfg:" + p.getClass().getSimpleName(), "" + e.id());
            line("cfg " + e.id() + " " + hex(e.payload()));
            this.c.onPacket(p, true);
            flushOut();
        }

        void recv(final Packet<?> p) {
            @SuppressWarnings("unchecked")
            Packet<? super ClientGamePacketListener> pp = (Packet<? super ClientGamePacketListener>)(Packet)p;
            OracleEnv.Encoded e = env.encodeClientboundPlay(pp);
            IDS.put("play:" + p.getClass().getSimpleName(), "" + e.id());
            line("recv " + e.id() + " " + hex(e.payload()));
            Packet<? super ClientGamePacketListener> decoded = env.decodeClientboundPlay(e);
            this.c.onPacket(decoded, false);
            flushOut();
        }

        void dump(final String section) {
            line("dump " + section);
            this.o.append(this.c.dump(section));
            line("end");
        }

        void sendChat(final long epochMs, final long salt, final String text) {
            line("send_chat " + epochMs + " " + salt + " " + hexs(text));
            this.c.sendChat(epochMs, salt, text);
            flushOut();
        }

        void sendCommand(final long epochMs, final long salt, final String text) {
            line("send_command " + epochMs + " " + salt + " " + hexs(text));
            this.c.sendCommand(epochMs, salt, text);
            flushOut();
        }

        void sendInput(final long epochMs, final long salt, final String text) {
            line("send_input " + epochMs + " " + salt + " " + hexs(text));
            this.c.sendInput(epochMs, salt, text);
            flushOut();
        }

        void parse(final String command) {
            boolean[] r = this.c.parse(command);
            line("parse " + hexs(command) + " " + (r[0] ? 1 : 0) + " " + (r[1] ? 1 : 0));
        }

        void resourcePack(final UUID id, final int action) {
            line("resource_pack " + id.toString().replace("-", "") + " " + action);
            this.c.sendConfigOrPlay(new ServerboundResourcePackPacket(id, ServerboundResourcePackPacket.Action.values()[action]), false);
            flushOut();
        }

        void requestStats() {
            line("request_stats");
            this.c.send(new ServerboundClientCommandPacket(ServerboundClientCommandPacket.Action.REQUEST_STATS));
            flushOut();
        }

        void openTab(final String id) {
            line("open_tab " + (id == null ? "-" : hexs(id)));
            this.c.send(id == null ? ServerboundSeenAdvancementsPacket.closedScreen()
                : ServerboundSeenAdvancementsPacket.openedTab(new net.minecraft.advancements.AdvancementHolder(Identifier.parse(id), null)));
            flushOut();
        }

        void recipeSettings(final int book, final boolean open, final boolean filtering) {
            line("recipe_settings " + book + " " + (open ? 1 : 0) + " " + (filtering ? 1 : 0));
            net.minecraft.world.inventory.RecipeBookType type = net.minecraft.world.inventory.RecipeBookType.values()[book];
            this.c.layers.book.setBookSetting(type, open, filtering);
            this.c.send(new ServerboundRecipeBookChangeSettingsPacket(type, open, filtering));
            flushOut();
        }

        void recipeSeen(final int displayId) {
            line("recipe_seen " + displayId);
            this.c.layers.book.removeHighlight(new net.minecraft.world.item.crafting.display.RecipeDisplayId(displayId));
            this.c.send(new ServerboundRecipeBookSeenRecipePacket(new net.minecraft.world.item.crafting.display.RecipeDisplayId(displayId)));
            flushOut();
        }

        void suggest(final int transaction, final String text) {
            line("suggest " + hexs(text));
            this.c.send(new ServerboundCommandSuggestionPacket(transaction, text));
            flushOut();
        }
    }

    // ------------------------------------------------------- the client

    static final class Client {
        long now;
        // chat (ClientPacketListener fields)
        int nextChatIndex;
        LastSeenMessagesTracker lastSeen = new LastSeenMessagesTracker(20);
        MessageSignatureCache cache = MessageSignatureCache.createDefault();
        final SignedMessageChain.Encoder encoder = SignedMessageChain.Encoder.UNSIGNED;
        final List<String[]> chat = new ArrayList<>();
        final List<OracleEnv.Encoded> out = new ArrayList<>();
        // players / tab
        final Map<UUID, OInfo> players = new HashMap<>();
        final List<OInfo> listed = new ArrayList<>();
        Component header;
        Component footer;
        // scoreboard / boss
        final Scoreboard scoreboard = new Scoreboard();
        final Map<UUID, LerpingBossEvent> bosses = new LinkedHashMap<>();
        // commands
        CommandDispatcher<ClientSuggestionProvider> commands = new CommandDispatcher<>();
        final ClientSuggestionProvider suggestions = new ClientSuggestionProvider(null, null, PermissionSet.ALL_PERMISSIONS);
        final ClientSuggestionProvider restricted = new ClientSuggestionProvider(null, null, PermissionSet.NO_PERMISSIONS);
        // misc
        final List<String> links = new ArrayList<>();
        final List<String[]> packs = new ArrayList<>();
        final java.util.Set<String> completions = new java.util.HashSet<>();
        // other layers
        final Layers layers = new Layers(this);

        static final Permission RESTRICTED = Permission.Atom.create("client/commands/restricted");
        static final PermissionCheck RESTRICTED_CHECK = new PermissionCheck.Require(RESTRICTED);

        void send(final Packet<?> p) {
            @SuppressWarnings("unchecked")
            Packet<? super ServerGamePacketListener> pp = (Packet<? super ServerGamePacketListener>)(Packet)p;
            OracleEnv.Encoded e = env.encodeServerboundPlay(pp, false);
            IDS.put("serverbound:" + p.getClass().getSimpleName(), "" + e.id());
            this.out.add(e);
        }

        void sendConfigOrPlay(final Packet<?> p, final boolean config) {
            if (!config) {
                @SuppressWarnings("unchecked")
                Packet<? super ServerGamePacketListener> pp = (Packet<? super ServerGamePacketListener>)(Packet)p;
                send(p);
            } else {
                OracleEnv.Encoded e = encodeServerboundConfig(p);
                IDS.put("serverbound-config:" + p.getClass().getSimpleName(), "" + e.id());
                this.out.add(e);
            }
        }

        @SuppressWarnings({"unchecked", "rawtypes"})
        static OracleEnv.Encoded encodeServerboundConfig(final Packet<?> p) {
            ByteBuf buf = Unpooled.buffer();
            ((net.minecraft.network.ProtocolInfo)net.minecraft.network.protocol.configuration.ConfigurationProtocols.SERVERBOUND).codec().encode(buf, p);
            int id = OracleEnv.readVarInt(buf);
            byte[] payload = new byte[buf.readableBytes()];
            buf.readBytes(payload);
            return new OracleEnv.Encoded(id, payload);
        }

        // ---- dispatch

        void onPacket(final Packet<?> p, final boolean config) {
            if (p instanceof ClientboundSystemChatPacket x) {
                if (!x.overlay()) {
                    chat.add(new String[] {"system", x.content().getString(), x.content().getString(), "", "", "0", "0"});
                }
            } else if (p instanceof ClientboundPlayerChatPacket x) {
                playerChat(x);
            } else if (p instanceof ClientboundDisguisedChatPacket x) {
                ChatType.Bound b = x.chatType();
                chat.add(new String[] {"disguised", b.decorate(x.message()).getString(), x.message().getString(), b.name().getString(), typeId(b), "0", "0"});
            } else if (p instanceof ClientboundDeleteChatPacket x) {
                Optional<MessageSignature> sig = x.messageSignature().unpack(cache);
                if (sig.isEmpty()) {
                    throw new IllegalStateException("delete_chat with unknown signature id");
                }
                lastSeen.ignorePending(sig.get());
                // ChatComponent.deleteMessage: marks GuiMessages whose signature equals; the lines kept here never carry one
            } else if (p instanceof ClientboundResetChatPacket) {
                nextChatIndex = 0;
                lastSeen = new LastSeenMessagesTracker(20);
                cache = MessageSignatureCache.createDefault();
                // the retained chat lines are kept by the real client (ChatState), only the signature state is reset
            } else if (p instanceof ClientboundRegistryDataPacket) {
                // registry data: nothing the state needs beyond the registry access the oracle already holds
            } else if (p instanceof ClientboundPlayerInfoUpdatePacket x) {
                playerInfoUpdate(x);
            } else if (p instanceof ClientboundPlayerInfoRemovePacket x) {
                for (UUID id : x.profileIds()) {
                    OInfo info = players.remove(id);
                    if (info != null) {
                        listed.remove(info);
                    }
                }
            } else if (p instanceof ClientboundTabListPacket x) {
                header = x.header().getString().isEmpty() ? null : x.header();
                footer = x.footer().getString().isEmpty() ? null : x.footer();
            } else if (p instanceof ClientboundSetObjectivePacket x) {
                setObjective(x);
            } else if (p instanceof ClientboundSetScorePacket x) {
                setScore(x);
            } else if (p instanceof ClientboundResetScorePacket x) {
                ScoreHolder holder = ScoreHolder.forNameOnly(x.owner());
                if (x.objectiveName() == null) {
                    scoreboard.resetAllPlayerScores(holder);
                } else {
                    Objective objective = scoreboard.getObjective(x.objectiveName());
                    if (objective != null) {
                        scoreboard.resetSinglePlayerScore(holder, objective);
                    }
                }
            } else if (p instanceof ClientboundSetDisplayObjectivePacket x) {
                String n = x.getObjectiveName();
                scoreboard.setDisplayObjective(x.getSlot(), n == null ? null : scoreboard.getObjective(n));
            } else if (p instanceof ClientboundSetPlayerTeamPacket x) {
                setTeam(x);
            } else if (p instanceof ClientboundBossEventPacket x) {
                boss(x);
            } else if (p instanceof ClientboundCommandsPacket x) {
                commands = new CommandDispatcher<>(x.getRoot(CommandBuildContext.simple(env.registries, env.features), NODE_BUILDER));
            } else if (p instanceof ClientboundServerLinksPacket x) {
                links.clear();
                for (ServerLinks.UntrustedEntry e : x.links()) {
                    try {
                        java.net.URI uri = net.minecraft.util.Util.parseAndValidateUntrustedUri(e.link());
                        ServerLinks.Entry t = new ServerLinks.Entry(e.type(), uri);
                        int known = t.type().map(k -> k.ordinal(), r -> -1);
                        String label = t.type().map(k -> serialized(k), r -> r.getString());
                        links.add("link " + known + " " + q(label) + " " + q(uri.toString()));
                    } catch (Exception ex) {
                        // dropped as ClientCommonPacketListenerImpl.handleServerLinks does
                    }
                }
            } else if (p instanceof ClientboundResourcePackPushPacket x) {
                java.net.URL url = null;
                try {
                    url = new java.net.URL(x.url());
                    if (!"http".equals(url.getProtocol()) && !"https".equals(url.getProtocol())) {
                        url = null;
                    }
                } catch (java.net.MalformedURLException ex) {
                    url = null;
                }
                if (url == null) {
                    sendConfigOrPlay(new ServerboundResourcePackPacket(x.id(), ServerboundResourcePackPacket.Action.INVALID_URL), config);
                } else {
                    String[] pack = {x.id().toString(), x.url(), x.hash(), x.required() ? "1" : "0", x.prompt().map(c -> q(c.getString())).orElse("none")};
                    packs.removeIf(e -> e[0].equals(pack[0]));
                    packs.add(pack);
                }
            } else if (p instanceof ClientboundResourcePackPopPacket x) {
                if (x.id().isPresent()) {
                    packs.removeIf(e -> e[0].equals(x.id().get().toString()));
                } else {
                    packs.clear();
                }
            } else if (p instanceof ClientboundCustomChatCompletionsPacket x) {
                switch (x.action()) {
                    case ADD -> completions.addAll(x.entries());
                    case REMOVE -> x.entries().forEach(completions::remove);
                    case SET -> {
                        completions.clear();
                        completions.addAll(x.entries());
                    }
                }
            } else if (p instanceof ClientboundSetActionBarTextPacket || p instanceof ClientboundSetTitleTextPacket
                || p instanceof ClientboundSetSubtitleTextPacket || p instanceof ClientboundSetTitlesAnimationPacket
                || p instanceof ClientboundClearTitlesPacket) {
                // hud only
            } else if (!layers.onPacket(p)) {
                throw new IllegalStateException("unhandled packet " + p.getClass());
            }
        }

        static String serialized(final ServerLinks.KnownLinkType k) {
            return get(k, ServerLinks.KnownLinkType.class, "name");
        }

        // ---- chat

        void playerChat(final ClientboundPlayerChatPacket packet) {
            int expected = nextChatIndex++;
            if (packet.globalIndex() != expected) {
                throw new IllegalStateException("chat index " + packet.globalIndex() + " expected " + expected);
            }
            Optional<SignedMessageBody> body = packet.body().unpack(cache);
            if (body.isEmpty()) {
                throw new IllegalStateException("player_chat references an unknown signature id");
            }
            MessageSignature signature = packet.signature().orElse(null);
            cache.push(body.get(), signature);
            UUID senderId = packet.sender();
            OInfo sender = players.get(senderId);
            ChatType.Bound b = packet.chatType();
            if (sender == null) {
                // handleChatMessageError: the shown line is the validation error, the tracker is fed with wasShown=false
                if (signature != null) {
                    markProcessed(signature, false);
                }
                Component error = Component.translatable("chat.validation_error").withStyle(ChatFormatting.RED, ChatFormatting.ITALIC);
                chat.add(new String[] {"player", b.decorate(error).getString(), error.getString(), b.name().getString(), typeId(b), "0", "0"});
            } else {
                // no chat session and no secure chat: SignedMessageValidator.ACCEPT_UNSIGNED = removeSignature
                SignedMessageLink link = SignedMessageLink.unsigned(senderId);
                PlayerChatMessage m = new PlayerChatMessage(link, signature, body.get(), packet.unsignedContent().orElse(null), packet.filterMask());
                m = m.removeSignature();
                Component content = m.decoratedContent();
                // ChatListener.showMessageToPlayer then markMessageAsProcessed only when message.signature() != null: never here
                chat.add(new String[] {"player", b.decorate(content).getString(), content.getString(), b.name().getString(), typeId(b), "0", "0"});
            }
            while (chat.size() > 100) {
                chat.remove(0);
            }
        }

        void markProcessed(final MessageSignature signature, final boolean wasShown) {
            if (lastSeen.addPending(signature, wasShown) && lastSeen.offset() > 64) {
                int offset = lastSeen.getAndClearOffset();
                if (offset > 0) {
                    send(new ServerboundChatAckPacket(offset));
                }
            }
        }

        void sendChat(final long epochMs, final long salt, final String content) {
            Instant ts = Instant.ofEpochMilli(epochMs);
            LastSeenMessagesTracker.Update u = lastSeen.generateAndApplyUpdate();
            MessageSignature signature = encoder.pack(new SignedMessageBody(content, ts, salt, u.lastSeen()));
            send(new ServerboundChatPacket(content, ts, salt, Optional.ofNullable(signature), u.update()));
        }

        void sendCommand(final long epochMs, final long salt, final String command) {
            SignableCommand<ClientSuggestionProvider> signable = SignableCommand.of(commands.parse(command, suggestions));
            if (signable.arguments().isEmpty()) {
                send(new ServerboundChatCommandPacket(command));
            } else {
                Instant ts = Instant.ofEpochMilli(epochMs);
                LastSeenMessagesTracker.Update u = lastSeen.generateAndApplyUpdate();
                net.minecraft.commands.arguments.ArgumentSignatures sigs = net.minecraft.commands.arguments.ArgumentSignatures.signCommand(signable, argument -> {
                    SignedMessageBody b = new SignedMessageBody(argument, ts, salt, u.lastSeen());
                    return encoder.pack(b);
                });
                send(new ServerboundChatCommandSignedPacket(command, ts, salt, sigs, u.update()));
            }
        }

        void sendInput(final long epochMs, final long salt, final String raw) {
            String msg = org.apache.commons.lang3.StringUtils.normalizeSpace(raw.trim());
            msg = net.minecraft.util.StringUtil.trimChatMessage(msg);
            if (msg.isEmpty()) {
                return;
            }
            if (msg.startsWith("/")) {
                sendCommand(epochMs, salt, msg.substring(1));
            } else {
                sendChat(epochMs, salt, msg);
            }
        }

        boolean[] parse(final String command) {
            ParseResults<ClientSuggestionProvider> r = commands.parse(command, suggestions);
            boolean valid = !r.getReader().canRead() && r.getExceptions().isEmpty() && r.getContext().getLastChild().getCommand() != null;
            boolean signable = !SignableCommand.of(r).arguments().isEmpty();
            return new boolean[] {valid, signable};
        }

        static final net.minecraft.network.protocol.game.ClientboundCommandsPacket.NodeBuilder<ClientSuggestionProvider> NODE_BUILDER =
            new net.minecraft.network.protocol.game.ClientboundCommandsPacket.NodeBuilder<ClientSuggestionProvider>() {
                @Override
                public ArgumentBuilder<ClientSuggestionProvider, ?> createLiteral(final String id) {
                    return LiteralArgumentBuilder.literal(id);
                }

                @Override
                public ArgumentBuilder<ClientSuggestionProvider, ?> createArgument(final String id, final ArgumentType<?> type, final Identifier suggestionId) {
                    RequiredArgumentBuilder<ClientSuggestionProvider, ?> b = RequiredArgumentBuilder.argument(id, type);
                    if (suggestionId != null) {
                        b.suggests(net.minecraft.commands.synchronization.SuggestionProviders.getProvider(suggestionId));
                    }
                    return b;
                }

                @Override
                public ArgumentBuilder<ClientSuggestionProvider, ?> configure(final ArgumentBuilder<ClientSuggestionProvider, ?> b, final boolean executable, final boolean restrictedNode) {
                    if (executable) {
                        b.executes(c -> 0);
                    }
                    if (restrictedNode) {
                        b.requires(Commands.hasPermission(RESTRICTED_CHECK));
                    }
                    return b;
                }
            };

        // ---- player info

        void playerInfoUpdate(final ClientboundPlayerInfoUpdatePacket packet) {
            for (ClientboundPlayerInfoUpdatePacket.Entry e : packet.newEntries()) {
                players.putIfAbsent(e.profileId(), new OInfo(e.profile(), scoreboard));
            }
            for (ClientboundPlayerInfoUpdatePacket.Entry e : packet.entries()) {
                OInfo info = players.get(e.profileId());
                if (info == null) {
                    continue;
                }
                for (ClientboundPlayerInfoUpdatePacket.Action a : packet.actions()) {
                    switch (a) {
                        case INITIALIZE_CHAT -> info.clearSession();
                        case UPDATE_GAME_MODE -> info.mode(e.gameMode());
                        case UPDATE_LISTED -> {
                            if (e.listed()) {
                                if (!listed.contains(info)) {
                                    listed.add(info);
                                }
                            } else {
                                listed.remove(info);
                            }
                        }
                        case UPDATE_LATENCY -> info.latency(e.latency());
                        case UPDATE_DISPLAY_NAME -> info.setTabListDisplayName(e.displayName());
                        case UPDATE_HAT -> info.setShowHat(e.showHat());
                        case UPDATE_LIST_ORDER -> info.setTabListOrder(e.listOrder());
                        default -> { }
                    }
                }
            }
        }

        // ---- scoreboard

        void setObjective(final ClientboundSetObjectivePacket packet) {
            String name = packet.getObjectiveName();
            if (packet.getMethod() == 0) {
                scoreboard.addObjective(name, ObjectiveCriteria.DUMMY, packet.getDisplayName(), packet.getRenderType(), false, packet.getNumberFormat().orElse(null));
            } else {
                Objective o = scoreboard.getObjective(name);
                if (o != null) {
                    if (packet.getMethod() == 1) {
                        scoreboard.removeObjective(o);
                    } else if (packet.getMethod() == 2) {
                        o.setRenderType(packet.getRenderType());
                        o.setDisplayName(packet.getDisplayName());
                        o.setNumberFormat(packet.getNumberFormat().orElse(null));
                    }
                }
            }
        }

        void setScore(final ClientboundSetScorePacket packet) {
            ScoreHolder holder = ScoreHolder.forNameOnly(packet.owner());
            Objective o = scoreboard.getObjective(packet.objectiveName());
            if (o != null) {
                ScoreAccess s = scoreboard.getOrCreatePlayerScore(holder, o, true);
                s.set(packet.score());
                s.display(packet.display().orElse(null));
                s.numberFormatOverride(packet.numberFormat().orElse(null));
            }
        }

        void setTeam(final ClientboundSetPlayerTeamPacket packet) {
            ClientboundSetPlayerTeamPacket.Action ta = packet.getTeamAction();
            PlayerTeam team;
            if (ta == ClientboundSetPlayerTeamPacket.Action.ADD) {
                team = scoreboard.addPlayerTeam(packet.getName());
            } else {
                team = scoreboard.getPlayerTeam(packet.getName());
                if (team == null) {
                    return;
                }
            }
            packet.getParameters().ifPresent(p -> {
                team.setDisplayName(p.displayName());
                team.setColor(p.color());
                team.unpackOptions(p.options());
                team.setNameTagVisibility(p.nameTagVisibility());
                team.setCollisionRule(p.collisionRule());
                team.setPlayerPrefix(p.playerPrefix());
                team.setPlayerSuffix(p.playerSuffix());
            });
            ClientboundSetPlayerTeamPacket.Action pa = packet.getPlayerAction();
            if (pa == ClientboundSetPlayerTeamPacket.Action.ADD) {
                for (String pl : packet.getPlayers()) {
                    scoreboard.addPlayerToTeam(pl, team);
                }
            } else if (pa == ClientboundSetPlayerTeamPacket.Action.REMOVE) {
                for (String pl : packet.getPlayers()) {
                    scoreboard.removePlayerFromTeam(pl, team);
                }
            }
            if (ta == ClientboundSetPlayerTeamPacket.Action.REMOVE) {
                scoreboard.removePlayerTeam(team);
            }
        }

        // ---- boss

        void boss(final ClientboundBossEventPacket packet) {
            packet.dispatch(new ClientboundBossEventPacket.Handler() {
                @Override
                public void add(final UUID id, final Component name, final float progress, final BossEvent.BossBarColor color,
                                final BossEvent.BossBarOverlay overlay, final boolean darken, final boolean music, final boolean fog) {
                    bosses.put(id, new LerpingBossEvent(id, name, progress, color, overlay, darken, music, fog));
                }

                @Override
                public void remove(final UUID id) {
                    bosses.remove(id);
                }

                @Override
                public void updateProgress(final UUID id, final float progress) {
                    bosses.get(id).setProgress(progress);
                }

                @Override
                public void updateName(final UUID id, final Component name) {
                    bosses.get(id).setName(name);
                }

                @Override
                public void updateStyle(final UUID id, final BossEvent.BossBarColor color, final BossEvent.BossBarOverlay overlay) {
                    LerpingBossEvent e = bosses.get(id);
                    e.setColor(color);
                    e.setOverlay(overlay);
                }

                @Override
                public void updateProperties(final UUID id, final boolean darken, final boolean music, final boolean fog) {
                    LerpingBossEvent e = bosses.get(id);
                    e.setDarkenScreen(darken);
                    e.setPlayBossMusic(music);
                    e.setCreateWorldFog(fog);
                }
            });
        }

        // ---- dumps

        @SuppressWarnings("unchecked")
        static final Comparator<PlayerInfo> PLAYER_COMPARATOR = comparator();

        @SuppressWarnings("unchecked")
        static Comparator<PlayerInfo> comparator() {
            try {
                Field f = net.minecraft.client.gui.components.PlayerTabOverlay.class.getDeclaredField("PLAYER_COMPARATOR");
                f.setAccessible(true);
                return (Comparator<PlayerInfo>)f.get(null);
            } catch (ReflectiveOperationException e) {
                throw new IllegalStateException(e);
            }
        }

        String dump(final String section) {
            StringBuilder sb = new StringBuilder();
            switch (section) {
                case "chat" -> {
                    for (String[] l : chat) {
                        sb.append("chat ").append(l[0]).append(" text=").append(q(l[1])).append(" content=").append(q(l[2]))
                            .append(" sender=").append(q(l[3])).append(" type=").append(q(l[4]))
                            .append(" signed=").append(l[5]).append(" deleted=").append(l[6]).append('\n');
                    }
                }
                case "tab" -> dumpTab(sb);
                case "scoreboard" -> dumpScoreboard(sb);
                case "teams" -> dumpTeams(sb);
                case "boss" -> dumpBoss(sb);
                case "commands" -> dumpCommands(sb);
                case "misc" -> {
                    for (String l : links) {
                        sb.append(l).append('\n');
                    }
                    for (String[] p : packs) {
                        sb.append("pack ").append(p[0]).append(' ').append(q(p[1])).append(' ').append(q(p[2])).append(" required=").append(p[3])
                            .append(" prompt=").append(p[4]).append('\n');
                    }
                    List<String> sorted = new ArrayList<>(completions);
                    java.util.Collections.sort(sorted);
                    sb.append("completions ").append(q(String.join(",", sorted))).append('\n');
                }
                default -> sb.append(layers.dump(section));
            }
            return sb.toString();
        }

        void dumpTab(final StringBuilder sb) {
            sb.append("header ").append(qn(header)).append('\n');
            sb.append("footer ").append(qn(footer)).append('\n');
            List<UUID> ids = new ArrayList<>(players.keySet());
            ids.sort(Comparator.comparing(UUID::toString));
            for (UUID id : ids) {
                OInfo i = players.get(id);
                sb.append("player ").append(id).append(" name=").append(q(i.getProfile().name())).append(" mode=").append(i.getGameMode().getId())
                    .append(" latency=").append(i.getLatency()).append(" listed=").append(listed.contains(i) ? 1 : 0)
                    .append(" hat=").append(i.showHat() ? 1 : 0).append(" order=").append(i.getTabListOrder())
                    .append(" display=").append(qn(i.getTabListDisplayName())).append('\n');
            }
            List<PlayerInfo> rows = new ArrayList<>(listed);
            rows.sort(PLAYER_COMPARATOR);
            for (PlayerInfo i : rows.subList(0, Math.min(80, rows.size()))) {
                Component name = i.getTabListDisplayName() != null
                    ? i.getTabListDisplayName().copy()
                    : PlayerTeam.formatNameForTeam(i.getTeam(), Component.literal(i.getProfile().name()));
                sb.append("row ").append(i.getProfile().id()).append(' ').append(qc(name)).append('\n');
            }
        }

        static String fmt(final NumberFormat f) {
            if (f == null) {
                return "default";
            }
            if (f instanceof BlankFormat) {
                return "blank";
            }
            if (f instanceof StyledFormat) {
                return "styled";
            }
            return "fixed:" + qc(((FixedFormat)f).value());
        }

        void dumpScoreboard(final StringBuilder sb) {
            List<Objective> objs = new ArrayList<>(scoreboard.getObjectives());
            objs.sort(Comparator.comparing(Objective::getName));
            for (Objective o : objs) {
                sb.append("objective ").append(o.getName()).append(" display=").append(qc(o.getDisplayName())).append(" render=")
                    .append(o.getRenderType() == ObjectiveCriteria.RenderType.HEARTS ? "hearts" : "integer").append(" format=").append(fmt(o.numberFormat())).append('\n');
            }
            for (Objective o : objs) {
                List<PlayerScoreEntry> es = new ArrayList<>(scoreboard.listPlayerScores(o));
                es.sort(Comparator.comparing(PlayerScoreEntry::owner));
                for (PlayerScoreEntry e : es) {
                    sb.append("score ").append(o.getName()).append(' ').append(e.owner()).append(" value=").append(e.value())
                        .append(" display=").append(qn(e.display())).append(" format=").append(e.numberFormatOverride() == null ? "none" : fmt(e.numberFormatOverride())).append('\n');
                }
            }
            for (DisplaySlot s : DisplaySlot.values()) {
                Objective o = scoreboard.getDisplayObjective(s);
                if (o != null) {
                    sb.append("slot ").append(s.id()).append(' ').append(o.getName()).append('\n');
                }
            }
        }

        void dumpTeams(final StringBuilder sb) {
            List<PlayerTeam> teams = new ArrayList<>(scoreboard.getPlayerTeams());
            teams.sort(Comparator.comparing(PlayerTeam::getName));
            for (PlayerTeam t : teams) {
                List<String> m = new ArrayList<>(t.getPlayers());
                java.util.Collections.sort(m);
                sb.append("team ").append(t.getName()).append(" display=").append(qc(t.getDisplayName())).append(" prefix=").append(qc(t.getPlayerPrefix()))
                    .append(" suffix=").append(qc(t.getPlayerSuffix())).append(" color=").append(t.getColor().map(TeamColor::ordinal).orElse(-1))
                    .append(" collision=").append(t.getCollisionRule().ordinal()).append(" nametag=").append(t.getNameTagVisibility().ordinal())
                    .append(" options=").append(t.packOptions()).append(" members=").append(String.join(",", m)).append('\n');
            }
        }

        void dumpBoss(final StringBuilder sb) {
            for (LerpingBossEvent e : bosses.values()) {
                float target = get(e, LerpingBossEvent.class, "targetPercent");
                sb.append("boss ").append(e.getId()).append(" name=").append(qc(e.getName())).append(" progress=").append(fbits(target))
                    .append(" color=").append(e.getColor().ordinal()).append(" overlay=").append(e.getOverlay().ordinal())
                    .append(" darken=").append(e.shouldDarkenScreen() ? 1 : 0).append(" music=").append(e.shouldPlayBossMusic() ? 1 : 0)
                    .append(" fog=").append(e.shouldCreateWorldFog() ? 1 : 0).append('\n');
            }
        }

        void dumpCommands(final StringBuilder sb) {
            IdentityHashMap<CommandNode<?>, Boolean> seen = new IdentityHashMap<>();
            java.util.ArrayDeque<CommandNode<?>> q = new java.util.ArrayDeque<>();
            q.add(commands.getRoot());
            while (!q.isEmpty()) {
                CommandNode<?> n = q.poll();
                if (seen.put(n, Boolean.TRUE) != null) {
                    continue;
                }
                q.addAll(n.getChildren());
                if (n.getRedirect() != null) {
                    q.add(n.getRedirect());
                }
            }
            List<String> roots = new ArrayList<>();
            for (CommandNode<ClientSuggestionProvider> n : commands.getRoot().getChildren()) {
                if (n instanceof com.mojang.brigadier.tree.LiteralCommandNode<ClientSuggestionProvider>) {
                    roots.add(n.getName());
                }
            }
            java.util.Collections.sort(roots);
            sb.append("commands nodes=").append(seen.size()).append(" roots=").append(String.join(",", roots)).append('\n');
        }
    }

    /** a real server command tree sent as the declare_commands packet an operator receives */
    static ClientboundCommandsPacket commandsPacket() {
        try {
            Commands commands = new Commands(Commands.CommandSelection.DEDICATED, CommandBuildContext.simple(env.registries, env.features));
            CommandDispatcher<net.minecraft.commands.CommandSourceStack> d = commands.getDispatcher();
            net.minecraft.commands.CommandSourceStack source = Commands.createCompilationContext(LevelBasedPermissionSet.OWNER);
            RootCommandNode<net.minecraft.commands.CommandSourceStack> root = new RootCommandNode<>();
            Map<CommandNode<net.minecraft.commands.CommandSourceStack>, CommandNode<net.minecraft.commands.CommandSourceStack>> map = new HashMap<>();
            map.put(d.getRoot(), root);
            Method fill = Commands.class.getDeclaredMethod("fillUsableCommands", CommandNode.class, CommandNode.class, Object.class, Map.class);
            fill.setAccessible(true);
            fill.invoke(null, d.getRoot(), root, source, map);
            Field fi = Commands.class.getDeclaredField("COMMAND_NODE_INSPECTOR");
            fi.setAccessible(true);
            @SuppressWarnings("unchecked")
            ClientboundCommandsPacket.NodeInspector<net.minecraft.commands.CommandSourceStack> inspector =
                (ClientboundCommandsPacket.NodeInspector<net.minecraft.commands.CommandSourceStack>)fi.get(null);
            return new ClientboundCommandsPacket(root, inspector);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }
}
