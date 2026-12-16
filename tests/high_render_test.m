/* Offscreen Metal regression scenes. Hold the game tick fixed and simulate
 * a chunk worker winning every nonblocking mesher lock for alternate frames. */
#include <pthread.h>
#include <errno.h>
#include <assert.h>

static pthread_mutex_t *busy_lock;
static int render_trylock(pthread_mutex_t *mutex)
{
    return mutex == busy_lock ? EBUSY : pthread_mutex_trylock(mutex);
}
#define pthread_mutex_trylock render_trylock
#define main high_main
#include "../render.m"
#undef main
#undef pthread_mutex_trylock

enum { W = 640, H = 360 };
static int failures;
static void check_scene(bool condition, const char *what)
{
    printf("%s %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) failures++;
}

static void scene_packet(HighEngine *engine, int id, const unsigned char *data, size_t length)
{
    McError error;
    assert(mc_world_apply_packet(mc_session_world(engine->session), id, data, length, &error));
    [engine packet:id state:MC_STATE_PLAY payload:data size:length];
}

static void add_entity_at(HighEngine *engine, int entity, int type, double y, double z)
{
    unsigned char bytes[128];
    McPacket p;
    McUuid uuid = {{(uint8_t)entity}};
    mc_packet_init(&p, bytes, sizeof(bytes));
    assert(mc_packet_varint(&p, entity) && mc_packet_uuid(&p, &uuid) && mc_packet_varint(&p, type)
        && mc_packet_double(&p, 0) && mc_packet_double(&p, y) && mc_packet_double(&p, z)
        && mc_packet_u8(&p, 0) && mc_packet_u8(&p, 0) && mc_packet_u8(&p, 0)
        && mc_packet_u8(&p, 0) && mc_packet_varint(&p, 0));
    scene_packet(engine, PKT_ADD_ENTITY, bytes, p.length);
}

static void add_entity(HighEngine *engine, int entity, int type)
{
    add_entity_at(engine, entity, type, 65.2, 2.0);
}

static void add_drop(HighEngine *engine)
{
    unsigned char bytes[128];
    McPacket p;
    add_entity(engine, 7, HM_ET_ITEM);
    mc_packet_init(&p, bytes, sizeof(bytes));
    assert(mc_packet_varint(&p, 7) && mc_packet_u8(&p, 8) && mc_packet_varint(&p, 7)
        && mc_packet_varint(&p, 1) && mc_packet_varint(&p, hud_item_by_key("minecraft:diamond_block"))
        && mc_packet_varint(&p, 0) && mc_packet_varint(&p, 0) && mc_packet_u8(&p, 255));
    scene_packet(engine, PKT_SET_ENTITY_DATA, bytes, p.length);
    assert(engine->entityCount == 1 && engine->entityItem[0] > 0);
}

static void test_rider_label(HighEngine *engine)
{
    unsigned char bytes[128];
    McPacket p;
    McError error;
    McUuid uuid = {{8}};
    mc_packet_init(&p, bytes, sizeof(bytes));
    assert(mc_packet_u8(&p, 1) && mc_packet_varint(&p, 1) && mc_packet_uuid(&p, &uuid) &&
        mc_packet_string(&p, "PassengerTest") && mc_packet_varint(&p, 0));
    assert(mc_client_state_apply_packet(mc_session_state(engine->session), MC_STATE_PLAY, 71, bytes, p.length, &error));
    add_entity(engine, 8, HM_ET_PLAYER);
    add_entity(engine, 9, EMT_COW);
    const uint8_t riders[] = {8, 1, 9}, remove[] = {1, 9};
    scene_packet(engine, 109, riders, sizeof(riders));
    [engine buildHudWidth:W height:H];
    HWorldLabel *label = &engine->entityLabel[0];
    check_scene(label->profile_name[0] && label->has_passengers && !label->name_visible, "passenger hides unteamed name tag");
    scene_packet(engine, PKT_REMOVE_ENTITIES, remove, sizeof(remove));
    [engine buildHudWidth:W height:H];
    check_scene(!label->has_passengers && label->name_visible && label->mesh.n,
        "name tag returns after last passenger despawns");
    add_entity(engine, 10, HM_ET_TEXT_DISPLAY);
    const uint8_t attach[] = {42, 1, 10}, detach[] = {42, 0};
    scene_packet(engine, 109, attach, sizeof(attach));
    check_scene(engine->entityLabel[1].rides_local, "display follows the local player without a remote player entry");
    scene_packet(engine, 109, detach, sizeof(detach));
    check_scene(!engine->entityLabel[1].rides_local, "empty passenger list releases the display");
}

static NSData *capture(HighEngine *engine, MTLRenderPassDescriptor *pass, BOOL busy, const char *name)
{
    id<MTLCommandBuffer> cb = [engine->queue commandBuffer];
    busy_lock = busy ? &engine->mesher->lock : NULL;
    [engine renderToPass:pass width:W height:H drawable:nil commandBuffer:cb];
    busy_lock = NULL;
    [cb commit];
    [cb waitUntilCompleted];
    assert(cb.status == MTLCommandBufferStatusCompleted);
    NSMutableData *data = [NSMutableData dataWithLength:W*H*4];
    uint8_t *pixels = data.mutableBytes;
    [pass.colorAttachments[0].texture getBytes:pixels bytesPerRow:W*4 fromRegion:MTLRegionMake2D(0,0,W,H) mipmapLevel:0];
    for (size_t i = 0; i < W*H; i++) {
        uint8_t b = pixels[i*4];
        pixels[i*4] = pixels[i*4+2];
        pixels[i*4+2] = b;
        pixels[i*4+3] = 255;
    }
    const char *out = getenv("HIGH_RENDER_OUT");
    if (out && name) {
        char file[1024];
        snprintf(file, sizeof(file), "%s/%s.png", out, name);
        assert(!hpng_write(file, pixels, W, H));
    }
    return data;
}

static int changed_pixels(NSData *a, NSData *b)
{
    const uint32_t *p = a.bytes, *q = b.bytes;
    int count = 0;
    for (int i = 0; i < W*H; i++) if (p[i] != q[i]) count++;
    return count;
}

static void test_inventory_key(HighEngine *engine, MTLRenderPassDescriptor *pass, NSData *empty)
{
    McEntityAction action;
    check_scene(!high_inventory_action(engine->session, 42, &action), "on foot E opens the local inventory");
    add_entity(engine, -3, HM_ET_BLOCK_DISPLAY);
    add_entity(engine, -2, 37); /* donkey */
    /* The test session has not received a login and its local id is zero. */
    const uint8_t seat[] = {254,255,255,255,15, 1,0};
    const uint8_t parent[] = {253,255,255,255,15, 1,254,255,255,255,15};
    const uint8_t hide[] = {254,255,255,255,15, 0,0,32,255};
    const uint8_t remove[] = {2,253,255,255,255,15,254,255,255,255,15};
    scene_packet(engine, PKT_SET_ENTITY_DATA, hide, sizeof(hide));
    scene_packet(engine, 109, parent, sizeof(parent));
    scene_packet(engine, 109, seat, sizeof(seat));
    unsigned char bytes[16];
    McPacket packet;
    mc_packet_init(&packet, bytes, sizeof(bytes));
    check_scene(high_inventory_action(engine->session, 42, &action) &&
        mc_packet_entity_action(&packet, 777, &action) && packet.length == 3 &&
        bytes[0] == 42 && bytes[1] == 5 && bytes[2] == 0,
        "E on a nested camera seat sends OPEN_INVENTORY for the player");
    check_scene([empty isEqualToData:capture(engine, pass, NO, "seat")], "invisible seat has no fallback box");
    scene_packet(engine, PKT_REMOVE_ENTITIES, remove, sizeof(remove));
    check_scene(!high_inventory_action(engine->session, 42, &action), "leaving the seat restores the local inventory");
}

static void test_item_display(HighEngine *engine, MTLRenderPassDescriptor *pass, NSData *empty)
{
    unsigned char bytes[128];
    McPacket p;
    add_entity(engine, 20, HM_ET_ITEM_DISPLAY);
    mc_packet_init(&p, bytes, sizeof(bytes));
    assert(mc_packet_varint(&p, 20) && mc_packet_u8(&p, 23) && mc_packet_varint(&p, 7)
        && mc_packet_varint(&p, 1) && mc_packet_varint(&p, hud_item_by_key("minecraft:diamond_block"))
        && mc_packet_varint(&p, 0) && mc_packet_varint(&p, 0)
        && mc_packet_u8(&p, 24) && mc_packet_varint(&p, 0) && mc_packet_u8(&p, 8) && mc_packet_u8(&p, 255));
    scene_packet(engine, PKT_SET_ENTITY_DATA, bytes, p.length);
    NSData *shot = capture(engine, pass, NO, "display");
    check_scene(changed_pixels(empty, shot) > 100 && [shot isEqualToData:capture(engine, pass, YES, "display-busy")],
        "item display stays visible when the mesher is busy");
    mc_packet_init(&p, bytes, sizeof(bytes));
    assert(mc_packet_varint(&p, 20) && mc_packet_u8(&p, 8) && mc_packet_varint(&p, 1) && mc_packet_varint(&p, 0)
        && mc_packet_u8(&p, 9) && mc_packet_varint(&p, 1) && mc_packet_varint(&p, 2)
        && mc_packet_u8(&p, 11) && mc_packet_varint(&p, 39)
        && mc_packet_float(&p, 1) && mc_packet_float(&p, 0) && mc_packet_float(&p, 0) && mc_packet_u8(&p, 255));
    scene_packet(engine, PKT_SET_ENTITY_DATA, bytes, p.length);
    HItemDisplay *d = &engine->entityDisplay[0];
    hd_pose(d, &engine->entityLabel[0].transform, 5, 0);
    hd_pose(d, &engine->entityLabel[0].transform, 6, 0);
    check_scene(d->shown.translation[0] == 0.5f, "item display blends two poses over its configured duration");
    const uint8_t clear[] = {20, 23, 7, 0, 255}, remove[] = {1, 20};
    scene_packet(engine, PKT_SET_ENTITY_DATA, clear, sizeof(clear));
    check_scene([empty isEqualToData:capture(engine, pass, NO, "display-cleared")] && d->faces == NULL,
        "an empty display releases the old mesh");
    scene_packet(engine, PKT_REMOVE_ENTITIES, remove, sizeof(remove));
    const char json[] = "{\"elements\":[]}";
    HJson *model = hjson_parse(json, sizeof(json)-1);
    HItemMesh mesh = {0};
    check_scene(hud_pack_elements(model, &mesh) && mesh.np == 0, "empty pack model suppresses the base item");
    hjson_free(model);
}

static void test_camera(HighEngine *engine, MTLRenderPassDescriptor *pass, NSData *arm)
{
    const uint8_t invisible[] = {42, 0, 0, 32, 255}, visible[] = {42, 0, 0, 0, 255};
    const uint8_t attach[] = {11}, remove[] = {2, 11, 7};
    const size_t normal = engine->hudMain.n;
    add_drop(engine);
    add_entity_at(engine, 11, EMT_ARMOR_STAND, 64, 0);
    scene_packet(engine, PKT_SET_ENTITY_DATA, invisible, sizeof(invisible));
    scene_packet(engine, 95, attach, sizeof(attach));
    [engine buildHudWidth:W height:H];
    NSData *shot = capture(engine, pass, NO, "camera");
    check_scene(engine->hudMain.n < normal && changed_pixels(arm, shot) > 10000,
        "stand camera with invisible player hides empty hand and player bars");
    engine->yaw = 180;
    engine->pitch = 45;
    engine->prevState.x = engine->curState.x = 8;
    [engine buildHudWidth:W height:H];
    check_scene([shot isEqualToData:capture(engine, pass, NO, "camera-turned")],
        "moving and turning the controller leaves the stand camera fixed");
    scene_packet(engine, PKT_REMOVE_ENTITIES, remove, sizeof(remove));
    scene_packet(engine, PKT_SET_ENTITY_DATA, visible, sizeof(visible));
    engine->yaw = engine->pitch = 0;
    engine->prevState.x = engine->curState.x = 0;
    [engine buildHudWidth:W height:H];
    check_scene([arm isEqualToData:capture(engine, pass, NO, "camera-end")],
        "despawning the camera restores hand, player bars and local view");
}

/* Two new effect textures in separate rows must reach all five levels of
 * the private Metal texture without rebuilding the space between them. */
static void test_atlas_upload(HighEngine *engine)
{
    HMesher *m = engine->mesher;
    id<MTLCommandBuffer> cb = [engine->queue commandBuffer];
    [engine uploadAtlas:cb];
    int x[2] = {23, ATLAS_CELLS - 1}, y[2] = {19, ATLAS_CELLS - 1};
    pthread_mutex_lock(&m->lock);
    for (int i = 0; i < 2; i++) {
        for (int row = 0; row < 16; row++) {
            size_t pixel = (size_t)(16 * y[i] + row) * ATLAS_SIZE + (size_t)x[i] * 16;
            memset(m->atlas + pixel * 4, 80 + i, 64);
        }
        atlas_changed(m, x[i], y[i], 1, 1);
    }
    AtlasRect rects[ATLAS_CELLS];
    size_t bytes;
    check_scene(atlas_regions(m, rects, &bytes) == 2 && bytes == 2 * (256 + 64 + 16 + 4 + 1) * 4,
        "only the two new tiles and their mips are staged");
    pthread_mutex_unlock(&m->lock);
    [engine uploadAtlas:cb];
    id<MTLBuffer> result = [engine->device newBufferWithLength:2560 options:MTLResourceStorageModeShared];
    id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
    for (int i = 0; i < 2; i++) for (int l = 0; l <= 4; l++) {
        MTLOrigin origin = MTLOriginMake((NSUInteger)x[i] * (16U >> l), (NSUInteger)y[i] * (16U >> l), 0);
        [blit copyFromTexture:engine->atlasTexture sourceSlice:0 sourceLevel:(NSUInteger)l
            sourceOrigin:origin sourceSize:MTLSizeMake(1,1,1) toBuffer:result
            destinationOffset:(NSUInteger)(5*i + l)*256 destinationBytesPerRow:256 destinationBytesPerImage:256];
    }
    [blit endEncoding];
    [cb commit];
    [cb waitUntilCompleted];
    bool ok = cb.status == MTLCommandBufferStatusCompleted;
    const uint8_t *pixels = result.contents;
    for (int i = 0; i < 10; i++) ok = ok && pixels[i*256] == 80 + i/5;
    check_scene(ok && engine->atlasUploaded == m->version, "every new mip reaches its atlas position");
}

int main(void)
{
    @autoreleasepool {
        Options options = {.name="Xarvyne", .assets=getenv("HIGH_ASSETS"), .distance=8, .width=W, .height=H,
            .fov=70, .hurt=-1, .death=-1, .no_hud=1};
        HighEngine *engine = [[HighEngine alloc] initWithOptions:options];
        assert([engine setup]);
        engine->session = mc_session_create(NULL, 0);
        assert(engine->session);
        engine->curState.y = 64;
        engine->prevState = engine->curState;
        engine->gotPosition = 1;
        engine->localEntityId = 42;
        engine->ticks = 1;
        engine->opt.no_hud = 1;
        MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:engine->colorFormat
            width:W height:H mipmapped:NO];
        d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        d.storageMode = MTLStorageModeShared;
        id<MTLTexture> tex = [engine->device newTextureWithDescriptor:d];
        MTLRenderPassDescriptor *pass = [engine passForColor:tex depth:[engine newDepthForColor:tex]];
        [engine skFrame];
        [engine buildHudWidth:W height:H];
        NSData *empty = capture(engine, pass, NO, "empty");
        add_drop(engine);
        NSData *cold = capture(engine, pass, YES, "drop-cold");
        NSData *drop = capture(engine, pass, NO, "drop");
        NSData *loaded = capture(engine, pass, YES, "drop-busy");
        printf("drop visible %d, changed under load %d pixels\n", changed_pixels(empty, drop), changed_pixels(drop, loaded));
        check_scene(changed_pixels(empty, drop) > 100 && [drop isEqualToData:loaded], "dropped item remains visible under load");
        check_scene([drop isEqualToData:cold], "first frame of a new drop under load");
        const uint8_t take[] = {7,42,1}, remove[] = {1,7};
        [engine packet:PKT_TAKE_ITEM_ENTITY state:MC_STATE_PLAY payload:take size:sizeof(take)];
        scene_packet(engine, PKT_REMOVE_ENTITIES, remove, sizeof(remove));
        assert(engine->pickupCount == 1 && !engine->entityCount);
        engine->ticks++;
        NSData *pickup = capture(engine, pass, NO, "pickup");
        NSData *pickupLoaded = capture(engine, pass, YES, "pickup-busy");
        printf("pickup visible %d, changed under load %d pixels\n", changed_pixels(empty, pickup), changed_pixels(pickup, pickupLoaded));
        check_scene(changed_pixels(empty, pickup) > 100 && [pickup isEqualToData:pickupLoaded], "pickup remains visible under load");
        engine->ticks += 2;
        NSData *after = capture(engine, pass, YES, "after");
        check_scene([empty isEqualToData:after] && !engine->pickupCount, "pickup retires on time under load");
        test_inventory_key(engine, pass, empty);
        test_item_display(engine, pass, empty);
        engine->opt.no_hud = 0;
        engine->hands.h[0] = engine->hands.oh[0] = 1.0f;
        const uint8_t login[] = {0, 0, 0, 42};
        [engine packet:PKT_LOGIN state:MC_STATE_PLAY payload:login size:sizeof(login)];
        engine->gotPosition = 1;
        int32_t equipment[8] = {0};
        pm_tick(&engine->pm, engine->mesher, mc_session_world(engine->session), mc_session_player(engine->session),
            &engine->curState, 1, equipment);
        int skin = engine->pm.local.skin;
        char expected[40];
        snprintf(expected, sizeof(expected), "%s%s", PM_SKIN_NAMES[skin % 9], pm_skin_slim(skin) ? ":slim" : "");
        printf("F5 skin %s\n", expected);
        [engine buildHudWidth:W height:H];
        NSData *arm = capture(engine, pass, NO, "first-person");
        engine->opt.skin = expected;
        [engine buildHudWidth:W height:H];
        NSData *reference = capture(engine, pass, NO, "expected-arm");
        printf("first-person arm vs F5 skin %d pixels\n", changed_pixels(arm, reference));
        check_scene(changed_pixels(empty, reference) > 10000 && [arm isEqualToData:reference], "hand matches the F5 skin");
        engine->opt.no_hud = 1;
        busy_lock = &engine->mesher->lock;
        [engine buildHudWidth:W height:H];
        busy_lock = NULL;
        NSData *hidden = capture(engine, pass, YES, "hidden");
        check_scene(!engine->hudMain.n && !engine->hudCross.n && [hidden isEqualToData:empty], "F1 hides HUD under load");
        engine->opt.no_hud = 0;
        engine->opt.skin = NULL;
        busy_lock = &engine->mesher->lock;
        [engine buildHudWidth:W height:H];
        busy_lock = NULL;
        check_scene([arm isEqualToData:capture(engine, pass, YES, "restored")], "F1 restores HUD under load");
        test_camera(engine, pass, arm);
        test_rider_label(engine);
        engine->account = [HighAccount new];
        engine->account->profile.profile_id.bytes[15] = 15;
        [engine packet:PKT_LOGIN state:MC_STATE_PLAY payload:login size:sizeof(login)];
        pm_tick(&engine->pm, engine->mesher, mc_session_world(engine->session), mc_session_player(engine->session),
            &engine->curState, 1, equipment);
        check_scene(engine->pm.local.skin == 15 && !memcmp(engine->pm.local.uuid, engine->account->profile.profile_id.bytes, 16),
            "authenticated UUID determines the local default skin");
        test_atlas_upload(engine);
        [engine shutdown];
    }
    return failures ? 1 : 0;
}
