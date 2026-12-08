/* MEDIUM floating-point contraction check.
 *
 * Java never fuses a * b + c into a multiply-add. A build of api.c that does
 * (clang -ffp-contract=fast ignores the pragmas inside api.c) computes some
 * physics values one bit off, so every MEDIUM constructor must refuse it
 * with MC_ERROR_FP_CONTRACTION. The Makefile builds this file twice:
 *
 * - with the normal flags: MEDIUM must be accepted;
 * - with -O2 -ffp-contract=fast and MC_TEST_FP_CONTRACT_FAST: MEDIUM must
 *   be refused wherever the target has fused multiply-add instructions
 *   (every arm64 target, x86-64 with FMA enabled). Without them the compiler
 *   cannot contract, the physics stays exact and MEDIUM must still be
 *   accepted.
 */
#include "api.h"

#include <stdio.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium fp contract (MEDIUM unavailable on this target)");
    return 0;
}

#else

#if defined(MC_TEST_FP_CONTRACT_FAST) && (defined(__aarch64__) \
    || defined(__ARM_FEATURE_FMA) || defined(__FMA__))
#define EXPECT_REFUSAL 1
#else
#define EXPECT_REFUSAL 0
#endif

static int failures;

static void check(int condition, const char *what)
{
    if (!condition) {
        failures++;
        fprintf(stderr, "FAIL medium fp contract: %s\n", what);
    }
}

static void expect_refusal(void)
{
    const char *message = mc_medium_build_error();
    check(message != NULL, "mc_medium_build_error reports the contraction");
    check(message != NULL && strstr(message, "-ffp-contract=off") != NULL,
        "the message names -ffp-contract=off");
    check(strcmp(mc_error_name(MC_ERROR_FP_CONTRACTION),
              "MC_ERROR_FP_CONTRACTION") == 0,
        "mc_error_name(MC_ERROR_FP_CONTRACTION)");

    McError error;
    McWorld *world = mc_world_create(-64, 384, &error);
    check(world == NULL, "mc_world_create refuses");
    check(error.code == MC_ERROR_FP_CONTRACTION,
        "mc_world_create reports MC_ERROR_FP_CONTRACTION");
    mc_world_destroy(world);

    McLocalPlayer *player = mc_local_player_create(NULL, &error);
    check(player == NULL, "mc_local_player_create refuses");
    check(error.code == MC_ERROR_FP_CONTRACTION,
        "mc_local_player_create reports MC_ERROR_FP_CONTRACTION");
    mc_local_player_destroy(player);

    char text[256] = "";
    McSession *session = mc_session_create(text, sizeof(text));
    check(session == NULL, "mc_session_create refuses");
    check(message != NULL && strcmp(text, message) == 0,
        "mc_session_create reports the message");
    mc_session_destroy(session);

    if (failures == 0) {
        printf("PASS medium fp contract (refused: %s)\n", message);
    }
}

static void expect_acceptance(void)
{
    const char *message = mc_medium_build_error();
    check(message == NULL, "mc_medium_build_error finds no contraction");
    if (message != NULL) fprintf(stderr, "  %s\n", message);

    McError error;
    McWorld *world = mc_world_create(-64, 384, &error);
    check(world != NULL && error.code == MC_ERROR_NONE, "mc_world_create");
    McLocalPlayer *player = world != NULL
        ? mc_local_player_create(world, &error) : NULL;
    check(player != NULL && error.code == MC_ERROR_NONE,
        "mc_local_player_create");
    mc_local_player_destroy(player);
    mc_world_destroy(world);

    char text[256] = "";
    McSession *session = mc_session_create(text, sizeof(text));
    check(session != NULL, "mc_session_create");
    if (session == NULL) fprintf(stderr, "  %s\n", text);
    mc_session_destroy(session);

    if (failures == 0) {
#if defined(MC_TEST_FP_CONTRACT_FAST)
        puts("PASS medium fp contract (-ffp-contract=fast: no FMA "
             "instructions on this target, accepted)");
#else
        puts("PASS medium fp contract (accepted)");
#endif
    }
}

int main(void)
{
    if (EXPECT_REFUSAL) {
        expect_refusal();
    } else {
        expect_acceptance();
    }
    return failures == 0 ? 0 : 1;
}

#endif /* MC_MEDIUM_AVAILABLE */
