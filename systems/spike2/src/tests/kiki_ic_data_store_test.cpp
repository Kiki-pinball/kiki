#include "ic_server/kiki_ic_service.h"
extern "C" {
#include "host/host_fs.h"
#include "host/sha256.h"
}

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {
int failures;
const char *player = "11111111-2222-4333-8444-555555555555";
const char *slot0 = "DND-offline-player-1-GS00";
const char *slot7 = "DND-offline-player-1-GS07";

void check(bool passed, const char *description) {
    std::cout << (passed ? "PASS: " : "FAIL: ") << description << std::endl;
    failures += !passed;
}

std::string read(const std::filesystem::path &path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot read test fixture: " + path.u8string());
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void write(const std::filesystem::path &path, const std::string &body) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream stream(path, std::ios::binary);
    stream << body;
    stream.close();
    if (!stream) throw std::runtime_error("Cannot write test fixture: " + path.u8string());
}

struct Result { int status; std::string body; };

Result request(const std::filesystem::path &root, const std::string &endpoint,
               const std::string &body, const char *uuid = player) {
    const auto directory = root.u8string();
    kiki_ic_service_config_t config{};
    config.struct_size = sizeof(config);
    config.local_ic_dir = directory.c_str();
    config.game_id = "DUNGEONS_AND_DRAGONS_LE";
    config.game_version = "1.10.0";
    config.player_uuid = uuid;
    const std::string url = "https://api.sternpinball.io/api/v1/game/" + endpoint;
    kiki_ic_service_request_t input{};
    input.struct_size = sizeof(input);
    input.method = "POST";
    input.url = url.c_str();
    input.body = body.c_str();
    kiki_ic_service_response_t output{};
    output.struct_size = sizeof(output);
    if (kiki_ic_service_handle(&config, &input, &output) != 0) return {};
    Result result{output.status, std::string(output.body, output.body_length)};
    kiki_ic_service_response_release(&output);
    return result;
}

std::string save(const char *key, unsigned gold) {
    return std::string("{\"key\":\"") + key +
        "\",\"checksum\":\"0\",\"opaque_seq\":10,\"payload\":{\"ver\":1,\"gold\":" +
        std::to_string(gold) + "},\"session_id\":123}";
}

std::string selection(const char *key) {
    return std::string("{\"key\":\"") + key + "\"}";
}

std::string expected(const char *key, unsigned gold) {
    return std::string("{\"") + key + "\":{\"ver\":1,\"gold\":" + std::to_string(gold) + "}}";
}

std::filesystem::path storedPath(const std::filesystem::path &root, const char *key) {
    char digest[KIKI_SHA256_HEX_CAPACITY];
    const std::string text(key);
    kiki_sha256_hex(text.data(), text.size(), digest);
    return root / "player_data" / (std::string(player) + ".data_store.d") /
        (std::string(digest) + ".json");
}
}

int main() {
    auto root = std::filesystem::absolute("kiki-ic-data-store-test-state");
#ifdef _WIN32
    // Hash-named records can exceed MAX_PATH in colocated worktrees. Match the
    // production filesystem layer's long-path support in the fixture helpers.
    root = std::filesystem::path(L"\\\\?\\" + root.native());
#endif
    std::error_code error;
    std::filesystem::remove_all(root, error);
    const auto legacyPath = root / "player_data" / (std::string(player) + ".data_store.json");
    const std::string original = save(slot0, 176);
    const std::string legacy = "{\"schema\":1,\"updated_unix\":1,\"user_uuid\":\"" +
        std::string(player) + "\",\"request\":" + original + ",\"data\":" + original +
        ",\"items\":[],\"persistent_player_data\":{}}\n";
    write(legacyPath, legacy);
    check(request(root, "data_retrieve", selection(slot0)).body == expected(slot0, 176),
          "legacy slot loads as the guest's key-to-payload response");
    check(request(root, "data_retrieve", selection(slot7)).body == "{}",
          "missing slot never receives another slot's legacy progress");
    check(request(root, "data_store", save(slot7, 1315)).status == 200,
          "save a second campaign slot");
    check(read(legacyPath) == legacy,
          "saving slot seven preserves existing slot zero legacy bytes");
    check(request(root, "data_retrieve", selection(slot7)).body == expected(slot7, 1315) &&
          request(root, "data_retrieve", selection(slot0)).body == expected(slot0, 176),
          "independent handler instances retrieve both campaign slots");
    check(request(root, "data_store", save(slot0, 200)).status == 200 &&
          request(root, "data_retrieve", selection(slot0)).body == expected(slot0, 200) &&
          request(root, "data_retrieve", selection(slot7)).body == expected(slot7, 1315),
          "a new save replaces only its own slot and supersedes its legacy fallback");
    check(read(legacyPath) == legacy, "migration leaves the original legacy save recoverable");

    const char *secondPlayer = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee";
    check(request(root, "data_retrieve", selection(slot0), secondPlayer).body == "{}" &&
          request(root, "data_store", save(slot0, 900), secondPlayer).status == 200 &&
          request(root, "data_retrieve", selection(slot0), secondPlayer).body == expected(slot0, 900) &&
          request(root, "data_retrieve", selection(slot0)).body == expected(slot0, 200),
          "same key remains isolated between players");

    // Keep a real roster in this fixture even on a clean CI machine.
    // Its default differs from the player whose campaign is running.
    const auto mixed = root / "mixed";
    write(mixed / "player_store.conf", "insider-connected-players.json");
    write(mixed / "insider-connected-players.json",
          std::string(R"({"schema":1,"active_player_id":"other","players":[{"id":"other","user_uuid":")") +
          secondPlayer + R"("}]})");
    check(request(mixed, "data_store", save(slot0, 23), player).status == 200 &&
          request(mixed, "data_retrieve", selection(slot0), secondPlayer).body == "{}" &&
          request(mixed, "data_retrieve", selection(slot0), player).body == expected(slot0, 23),
          "the configured campaign owner takes precedence over the cabinet default");
    check(request(mixed, std::string("data_store?user_uuid=") + secondPlayer, save(slot0, 77), player).status == 200 &&
          request(mixed, "data_retrieve", selection(slot0), nullptr).body == expected(slot0, 77) &&
          request(mixed, "data_retrieve", selection(slot0), player).body == expected(slot0, 23),
          "an explicit save owner wins and the roster is only a fallback");

    const auto slotFile = storedPath(root, slot0);
    const std::string saved = read(slotFile);
    for (const std::string invalid : {
            "{\"key\":3,\"payload\":{}}", "{\"key\":\"\",\"payload\":{}}",
            "{\"key\":\"x\",\"key\":\"y\",\"payload\":{}}",
            "{\"key\":\"x\",\"payload\":null}", "{\"key\":\"x\",\"payload\":{}}trailing"}) {
        check(request(root, "data_store", invalid).status == 400,
              "malformed campaign request fails visibly");
    }
    check(read(slotFile) == saved, "invalid requests preserve saved progress");
    check(request(root, std::string("data_store?user_uuid=") + player,
                  std::string("{\"user_uuid\":\"") + secondPlayer + "\",\"key\":\"x\",\"payload\":{}}").status == 400,
          "conflicting explicit player identities are rejected");

    // A lock holder must prevent a second writer from sharing the staging file.
    kiki_host_fs_root_t confined{};
    kiki_host_fs_lock_t held{};
    const auto rootText = root.u8string();
    check(kiki_host_fs_root_init(&confined, rootText.c_str(), 0) == 0 &&
          kiki_host_fs_lock(&confined,
              ("player_data/" + std::string(player) + ".data_store.lock").c_str(), &held) == 0,
          "acquire existing player writer lock");
    check(request(root, "data_store", save(slot0, 999)).status == 500 && read(slotFile) == saved,
          "lock contention cannot acknowledge or overwrite a save");
    kiki_host_fs_unlock(&held);
    kiki_host_fs_root_destroy(&confined);

    const auto staged = std::filesystem::path(slotFile.string() + ".tmp");
    std::filesystem::create_directory(staged);
    check(request(root, "data_store", save(slot0, 999)).status == 500 && read(slotFile) == saved,
          "failed staging preserves the previous committed record");
    std::filesystem::remove(staged);
    const auto otherSlot = storedPath(root, slot7);
    const auto otherSaved = read(otherSlot);
    std::filesystem::create_hard_link(otherSlot, staged);
    check(request(root, "data_store", save(slot0, 200)).status == 200 &&
          read(otherSlot) == otherSaved &&
          request(root, "data_retrieve", selection(slot7)).body == expected(slot7, 1315),
          "stale staging hard link cannot truncate another campaign slot");
    write(slotFile, "{broken");
    check(request(root, "data_retrieve", selection(slot0)).status == 500 &&
          request(root, "data_store", save(slot0, 999)).status == 500 && read(slotFile) == "{broken",
          "corrupt current record is preserved and never replaced by stale legacy data");
    write(slotFile, saved);
    std::string wrongIdentity = saved;
    const auto identity = wrongIdentity.find(player);
    wrongIdentity.replace(identity, std::string(player).size(), secondPlayer);
    write(slotFile, wrongIdentity);
    check(request(root, "data_retrieve", selection(slot0)).status == 500 &&
          request(root, "data_store", save(slot0, 999)).status == 500 && read(slotFile) == wrongIdentity,
          "mismatched record identity cannot leak or overwrite another player's data");
    write(slotFile, saved);

    // Key spelling is decoded before hashing; path-like keys never become paths.
    check(request(root, "data_retrieve", "{\"key\":\"DND-offline-player-1-GS\\u0030\\u0030\"}").body == expected(slot0, 200),
          "equivalent JSON-escaped key selects the same slot");
    check(request(root, "data_store", save("../outside", 42)).status == 200 &&
          request(root, "data_retrieve", selection("../outside")).body == expected("../outside", 42) &&
          !std::filesystem::exists(root / "outside"), "opaque keys cannot escape their hash-named storage");

    const auto defaultRoot = root / "unkeyed";
    const std::string unkeyed = "{\"data\":{\"progress\":9},\"items\":[1],\"persistent_player_data\":{\"flag\":true}}";
    check(request(defaultRoot, "data_store", unkeyed).status == 200,
          "legacy unkeyed object contract remains writable");
    const auto unkeyedReply = request(defaultRoot, "data_retrieve", "{}");
    check(unkeyedReply.status == 200 && unkeyedReply.body.find("\"data\":{\"progress\":9}") != std::string::npos &&
          unkeyedReply.body.find("\"items\":[1]") != std::string::npos,
          "unkeyed object fields retain their wire values");
    check(request(defaultRoot, "data_store", save(slot7, 5)).status == 200 &&
          request(defaultRoot, "data_retrieve", "{}").body == unkeyedReply.body,
          "keyed saves do not overwrite the unkeyed default");
    for (const std::string scalar : {"\"\"", "\"{}\"", "[1,2]", "null"}) {
        check(request(defaultRoot, "data_store", scalar).status == 200 &&
              request(defaultRoot, "data_retrieve", "{}").body.find("\"data\":" + scalar + ",\"items\":") != std::string::npos,
              "keyless scalar and array saves round-trip unchanged");
    }

    const auto upperRoot = root / "uppercase";
    const char *upper = "ABCDEFAB-CDEF-4ABC-8DEF-ABCDEFABCDEF";
    const char *lower = "abcdefab-cdef-4abc-8def-abcdefabcdef";
    const auto upperPath = upperRoot / "player_data" / (std::string(upper) + ".data_store.json");
    auto upperLegacy = legacy;
    upperLegacy.replace(upperLegacy.find(player), std::string(player).size(), upper);
    write(upperPath, upperLegacy);
    check(request(upperRoot, "data_retrieve", selection(slot0), lower).body == expected(slot0, 176) &&
          read(upperPath) == upperLegacy, "mixed-case legacy UUID filename remains readable without renaming");
    const auto lowerPath = upperRoot / "player_data" / (std::string(lower) + ".data_store.json");
    if (!std::filesystem::exists(lowerPath)) {
        write(lowerPath, upperLegacy);
        check(request(upperRoot, "data_retrieve", selection(slot0), lower).status == 500,
              "ambiguous case-equivalent legacy saves fail instead of selecting arbitrary progress");
    }
    std::filesystem::remove_all(root, error);
    return failures ? 1 : 0;
}
