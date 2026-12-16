/* Posts synthetic keystrokes into the frontmost app, to drive build/high's chat
 * input by hand-free test: ./build/keytest T o l a Enter  (names or characters).
 * Needs the terminal to have accessibility permission; when it does not the
 * events are dropped silently and the test reports nothing happened. */
#import <Cocoa/Cocoa.h>
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <string.h>

static int keycode_of(const char *s)
{
    static const char *names[] = {"T", "/", "Enter", "Escape"};
    static const int codes[] = {17, 44, 36, 53};
    int i;

    for (i = 0; i < 4; i++) {
        if (strcasecmp(s, names[i]) == 0) return codes[i];
    }
    return -1;
}

static void post(int code, UniChar uni, int down)
{
    CGEventRef e = CGEventCreateKeyboardEvent(NULL, (CGKeyCode)(code < 0 ? 0 : code), down);

    if (code < 0 && e != NULL) CGEventKeyboardSetUnicodeString(e, 1, &uni);
    if (e != NULL) {
        CGEventPost(kCGSessionEventTap, e);
        CFRelease(e);
    }
    usleep(60000);
}

int main(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        int code = keycode_of(argv[i]);
        UniChar uni = 0;

        if (code < 0) {
            if (strlen(argv[i]) != 1) continue;
            uni = (UniChar)(unsigned char)argv[i][0];
        }
        post(code, uni, 1);
        post(code, uni, 0);
    }
    return 0;
}
