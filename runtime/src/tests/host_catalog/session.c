#include "kiki_host_catalog.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (0)
#define INIT(type) { sizeof(type), KIKI_HOST_ABI }

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    kiki_host_options options = INIT(kiki_host_options);
    kiki_host_status status = INIT(kiki_host_status);
    kiki_host_profile profile = INIT(kiki_host_profile);
    kiki_host_session *session = NULL;
    CHECK(kiki_host_profile_at(0, &profile) == KIKI_HOST_OK);
    CHECK(profile.capabilities & KIKI_HOST_CAP_SWITCH);
    CHECK(!(profile.capabilities & KIKI_HOST_CAP_MOTION));
    options.profile_id = profile.profile_id;
    options.game_path = argv[1];
    /* The deliberately failed start must not create a real player's save. */
    options.state_path = argv[2];
    options.system_id = "unlinked";
    CHECK(kiki_host_open(&options, &session) == KIKI_HOST_NOT_FOUND && !session);
    options.system_id = NULL;
    options.size--;
    CHECK(kiki_host_open(&options, &session) == KIKI_HOST_INCOMPATIBLE && !session);
    options.size++;
    options.abi++;
    CHECK(kiki_host_open(&options, &session) == KIKI_HOST_INCOMPATIBLE && !session);
    options.abi--;
    options.required_capabilities = KIKI_HOST_CAP_MOTION;
    CHECK(kiki_host_open(&options, &session) == KIKI_HOST_UNSUPPORTED && !session);
    options.required_capabilities = KIKI_HOST_CAP_SWITCH | KIKI_HOST_CAP_CPU_FRAME;
    CHECK(kiki_host_open(&options, &session) == KIKI_HOST_OK && session);
    kiki_host_session *saved = session;
    CHECK(kiki_host_open(&options, &session) == KIKI_HOST_INVALID && session == saved);
    status.size--;
    CHECK(kiki_host_get_status(session, &status) == KIKI_HOST_INCOMPATIBLE);
    status.size++;
    CHECK(kiki_host_get_status(session, &status) == KIKI_HOST_OK);
    CHECK(status.state == KIKI_HOST_OPENED && status.capabilities == profile.capabilities);
    CHECK(kiki_host_set_switch(session, 20, 0) == KIKI_HOST_WRONG_STATE);
    CHECK(kiki_host_start(session) < 0);
    CHECK(kiki_host_get_status(session, &status) == KIKI_HOST_OK);
    CHECK(status.state == KIKI_HOST_FAULTED && status.native_code < 0);
    CHECK(status.error && *status.error);
    char original[1024];
    snprintf(original, sizeof(original), "%s", status.error);
    CHECK(kiki_host_start(session) == KIKI_HOST_WRONG_STATE);
    CHECK(kiki_host_destroy(session) == KIKI_HOST_WRONG_STATE);
    CHECK(kiki_host_stop(session) == KIKI_HOST_OK);
    CHECK(kiki_host_stop(session) == KIKI_HOST_OK);
    CHECK(kiki_host_get_status(session, &status) == KIKI_HOST_OK);
    CHECK(status.state == KIKI_HOST_STOPPED && status.error && !strcmp(original, status.error));
    CHECK(kiki_host_destroy(session) == KIKI_HOST_OK);
    session = NULL;
    options.state_path = NULL;
    CHECK(kiki_host_open(&options, &session) == KIKI_HOST_OK && session);
    CHECK(kiki_host_stop(session) == KIKI_HOST_OK);
    CHECK(kiki_host_destroy(session) == KIKI_HOST_OK);
#ifdef KIKI_HOST_SPIKE_ROM
    if (!strcmp(profile.system_id, "spike2")) {
        /* Derive a modified set name from the linked catalog. No ZIP or
           private game data is needed for the usual filename path. */
        char name[256];
        int n = snprintf(name, sizeof(name), "%s_mod.zip", profile.profile_id);
        CHECK(n > 0 && (size_t)n < sizeof(name));
        char *separator = strchr(name, '/');
        CHECK(separator);
        *separator = '-';
        kiki_host_profile inferred = INIT(kiki_host_profile);
        CHECK(kiki_host_spike_resolve_rom(name, NULL, &inferred) == KIKI_HOST_OK);
        CHECK(!strcmp(inferred.profile_id, profile.profile_id));
        session = NULL;
        options.game_path = name;
        options.profile_id = NULL;
        CHECK(kiki_host_open(&options, &session) == KIKI_HOST_OK && session);
        CHECK(kiki_host_stop(session) == KIKI_HOST_OK);
        CHECK(kiki_host_destroy(session) == KIKI_HOST_OK);
        session = NULL;
        options.system_id = "unlinked";
        options.profile_id = "unlisted";
        CHECK(kiki_host_open(&options, &session) == KIKI_HOST_NOT_FOUND && !session);
        options.system_id = "";
        CHECK(kiki_host_open(&options, &session) == KIKI_HOST_OK && session);
        CHECK(kiki_host_stop(session) == KIKI_HOST_OK);
        CHECK(kiki_host_destroy(session) == KIKI_HOST_OK);
    }
#endif
    return 0;
}
