/* main.m — WebKit (WKWebView) launcher for mcprotocol.c.
 *
 * Loads launcher/index.html and bridges JS -> C so the UI can pick a player
 * name and a version; the version selects the protocol *and* its physics
 * backend through mc_physics_by_name(). "Avvia" runs a short offline movement
 * sim for the chosen backend and streams the positions back to the page.
 *
 * Build (from the project root):
 *   clang -fobjc-arc -std=c11 -I. launcher/main.m api.c -lz \
 *         -framework Cocoa -framework WebKit -o build/launcher
 * Run from the project root so launcher/index.html resolves.
 */

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

#include "api.h"

static WKWebView *g_webview;

/* Escape a C string for a single-quoted JS string literal. */
static NSString *js_quote(const char *s)
{
    NSMutableString *out = [NSMutableString string];
    [out appendString:@"'"];
    for (const char *p = s; *p; p++) {
        if (*p == '\\' || *p == '\'') [out appendString:@"\\"];
        [out appendFormat:@"%c", *p];
    }
    [out appendString:@"'"];
    return out;
}

static void sim_log(const char *msg)
{
    NSString *text = [NSString stringWithUTF8String:msg];
    dispatch_async(dispatch_get_main_queue(), ^{
        NSString *js = [NSString stringWithFormat:@"window.onConsole(%@)", js_quote(text.UTF8String)];
        [g_webview evaluateJavaScript:js completionHandler:nil];
    });
}

static void sim_done(void)
{
    dispatch_async(dispatch_get_main_queue(), ^{
        [g_webview evaluateJavaScript:@"window.onDone()" completionHandler:nil];
    });
}

/* Offline movement demo: proves the selected backend ticks. 1.8.8 walks on a
 * stone floor; 26.3 free-falls on an empty world (no floor needed). */
static void run_sim(const char *name, const char *version, const char *host, int port)
{
    const McPhysics *ph = mc_physics_by_name(version);
    if (ph == NULL) {
        sim_log("versione sconosciuta");
        return;
    }

    char buf[256];
    snprintf(buf, sizeof(buf), "backend %s · protocollo %d · server %s:%d",
        ph->name, ph->protocol, host, port);
    sim_log(buf);

    McError error;
    McPhysicsWorld *w = ph->world_create(&error);
    if (w == NULL) {
        sim_log("creazione mondo fallita");
        return;
    }
    if (ph->protocol == 47) {
        for (int x = -16; x <= 16; x++)
            for (int z = -16; z <= 16; z++)
                ph->world_set_block(w, x, 0, z, 16, &error); /* stone (id 1, meta 0) */
    }

    McPhysicsPlayer *p = ph->player_create(w, &error);
    if (p == NULL) {
        sim_log("creazione giocatore fallita");
        ph->world_destroy(w);
        return;
    }

    McPhysicsState s;
    memset(&s, 0, sizeof(s));
    s.x = 0.5;
    s.y = (ph->protocol == 47) ? 1.0 : 100.0;
    s.z = 0.5;
    s.yaw = 0;
    s.on_ground = (ph->protocol == 47);
    ph->player_reset(p, &s);

    McPhysicsInput in;
    memset(&in, 0, sizeof(in));
    if (ph->protocol == 47) {
        in.forward = true;
        in.sprint = true;
    }

    for (int t = 1; t <= 60; t++) {
        ph->player_tick(p, &in, NULL, NULL, &error);
        if (t % 15 == 0) {
            ph->player_state(p, &s);
            snprintf(buf, sizeof(buf), "  tick %2d  %s=%.2f  y=%.2f  vy=%.3f  %s",
                t,
                (ph->protocol == 47) ? "z" : "y",
                (ph->protocol == 47) ? s.z : s.y,
                s.y, s.motion_y,
                s.on_ground ? "a terra" : "in aria");
            sim_log(buf);
        }
    }
    snprintf(buf, sizeof(buf), "giocatore \"%s\" fermato", name);
    sim_log(buf);

    ph->player_destroy(p);
    ph->world_destroy(w);
    sim_done();
}

@interface Handler : NSObject <WKScriptMessageHandler>
@end

@implementation Handler
- (void)userContentController:(WKUserContentController *)cc
       didReceiveScriptMessage:(WKScriptMessage *)message
{
    if (![message.name isEqualToString:@"launch"]) return;
    NSDictionary *d = message.body;
    NSString *name = d[@"name"] ?: @"Player";
    NSString *version = d[@"version"] ?: @"1.8.8";
    NSString *host = d[@"host"] ?: @"localhost";
    int port = [d[@"port"] intValue] ?: 25565;

    const char *n = name.UTF8String;
    const char *v = version.UTF8String;
    const char *h = host.UTF8String;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        run_sim(n, v, h, port);
    });
}
@end

int main(int argc, const char *argv[])
{
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];

        WKWebViewConfiguration *cfg = [WKWebViewConfiguration new];
        WKUserContentController *ucc = [WKUserContentController new];
        Handler *handler = [Handler new];

        /* JS bridge: window.mc.launch(...) -> native. */
        NSString *bridge = @"window.mc = { launch: (n,v,h,p) => "
            "webkit.messageHandlers.launch.postMessage({name:n, version:v, host:h, port:p}) };";
        [ucc addUserScript:[[WKUserScript alloc] initWithSource:bridge
            injectionTime:WKUserScriptInjectionTimeAtDocumentStart
            forMainFrameOnly:YES]];
        [ucc addScriptMessageHandler:handler name:@"launch"];
        cfg.userContentController = ucc;

        g_webview = [[WKWebView alloc] initWithFrame:NSMakeRect(0, 0, 560, 760)
            configuration:cfg];

        NSWindow *window = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(0, 0, 560, 760)
            styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                       NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
            backing:NSBackingStoreBuffered defer:NO];
        [window setTitle:@"mcprotocol.c Launcher"];
        [window center];
        window.contentView = g_webview;

        NSString *path = [[NSFileManager defaultManager]
            currentDirectoryPath];
        NSString *html = [path stringByAppendingPathComponent:@"launcher/index.html"];
        [g_webview loadFileURL:[NSURL fileURLWithPath:html]
            allowingReadAccessToURL:[NSURL fileURLWithPath:[path
                stringByAppendingPathComponent:@"launcher"]]];

        [window makeKeyAndOrderFront:nil];
        [app activateIgnoringOtherApps:YES];
        [app run];
    }
    return 0;
}
