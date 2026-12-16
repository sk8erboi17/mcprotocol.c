/* macOS integration test. Reuse the auth fixture's Microsoft/Xbox responses
 * and encrypted loopback peer. No real sign-in, external browser or server. */
#define main high_main
#include "../render.m"
#undef main
#define main auth_main
#include "auth_test.c"
#undef main
#include <assert.h>

static void wait_for_sheet(BOOL (^ready)(void))
{
    double end = now_seconds() + 8.0;
    while (!ready() && now_seconds() < end)
        [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.03]];
    assert(ready());
}

static void test_high_account(void)
{
    Canned c = {.xsts_status = 200, .login_status = 200, .profile_status = 200,
        .join_status = 204, .bodies_ok = true, .polls = 2};
    mc_auth_set_transport(canned, &c);

    Options options = {.host = "127.0.0.1", .port = 1, .name = "OfflineUser", .premium = 1, .distance = 12};
    HighEngine *engine = [[HighEngine alloc] initWithOptions:options];
    [engine hmSetup];
    assert(!engine->account && ![engine connectToServer] && !engine->session);
    engine->opt.premium = 0;
    [engine hmProfile];
    assert(!strcmp(engine->opt.name, "OfflineUser") && !engine->hmUi.premium);

    HighAccountSheet *sheet = [[HighAccountSheet alloc] initWithName:engine->opt.name premium:NO];
    NSTextField *field = [sheet valueForKey:@"appId"];
    field.stringValue = @"invalid";
    [sheet signIn:nil];
    assert(![sheet valueForKey:@"pending"] && !c.log[0]);
    field.stringValue = @"00000000-0000-0000-0000-000000000001";
    [sheet signIn:nil];
    wait_for_sheet(^BOOL{ return [[sheet valueForKey:@"codeLabel"] stringValue].length > 0; });
    [sheet cancelOperation:nil];
    assert(!sheet.selection && ![HighAccount saved]);

    HighAccountSheet *next = [[HighAccountSheet alloc] initWithName:engine->opt.name premium:NO];
    ((NSTextField *)[next valueForKey:@"appId"]).stringValue = field.stringValue;
    [next signIn:nil];
    wait_for_sheet(^BOOL{ return next.selection != nil; });
    assert(c.polls == 3 && !strcmp(next.selection->profile.username, "Notch"));
    engine->account = [HighAccount saved];
    assert(engine->account && [engine->account->clientId isEqualToString:field.stringValue]);
    engine->opt.premium = 1;
    [engine hmProfile];
    assert(!strcmp(engine->opt.name, "Notch") && engine->hmUi.premium);
    engine->account->profile.expires_at = 0;

    char error[256] = "";
    McServer *server = mc_server_create("127.0.0.1", 0U, 4, error, sizeof(error));
    assert(server);
    engine->opt.port = mc_server_port(server);
    __block int result = -1;
    dispatch_group_t group = dispatch_group_create();
    dispatch_group_async(group, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        result = serve(server, 777, true, true);
    });
    /* serve verifies the profile UUID, key exchange and encrypted login
     * replies, then deliberately sends a login disconnect. */
    assert(![engine connectToServer]);
    dispatch_group_wait(group, DISPATCH_TIME_FOREVER);
    assert(result == 0 && strstr(c.log, "profile;join;") && engine->authLogin);
    assert(!strcmp([HighAccount saved]->profile.refresh_token, "refresh+2"));
    [engine destroySession];
    assert(!engine->authLogin && !engine->session);
    mc_server_destroy(server);
    engine->account = nil;
    engine->opt.premium = 0;
    [engine hmProfile];
    assert(!strcmp(engine->opt.name, "OfflineUser") && !engine->hmUi.premium);
    hm_ui_free(&engine->hmUi);
    mc_auth_set_transport(NULL, NULL);
}

int main(void)
{
    @autoreleasepool {
        char root[] = "/tmp/mcprotocol-accounts.XXXXXX";
        if (!mkdtemp(root) || chdir(root) || setenv("XDG_CONFIG_HOME", root, 1)
            || setenv("MC_AUTH_CLIENT_ID", "", 1)) return 1;
        if (![high_account_file(@"account.json") isEqualToString:
                [@(root) stringByAppendingPathComponent:@"mcprotocol/account.json"]]) return 1;
        [NSApplication sharedApplication];
        test_high_account();
        if (chdir("/") || ![NSFileManager.defaultManager removeItemAtPath:@(root) error:nil]) return 1;
        puts("PASS HIGH Microsoft sign-in, cancel, save, refresh, session join and offline");
    }
    return 0;
}
