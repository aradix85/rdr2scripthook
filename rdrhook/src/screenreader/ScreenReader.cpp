#include "ScreenReader.h"

#include "Logger.h"

#include <Windows.h>

#include <filesystem>
#include <optional>
#include <string>

namespace rdr2::screenreader {

namespace {

#ifdef RDR2_WASM_TEST
const Client* g_testClient = nullptr;
#endif

std::filesystem::path ClientPath() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&ClientPath), &module);
    std::wstring modulePath(32768, L'\0');
    modulePath.resize(GetModuleFileNameW(
        module, modulePath.data(), static_cast<DWORD>(modulePath.size())));
    return std::filesystem::path(modulePath).parent_path() / L"nvda" /
           L"nvdaControllerClient.dll";
}

std::optional<Client> LoadClient() {
    // A full path keeps the search away from the game directory and PATH.
    const HMODULE library = LoadLibraryExW(
        ClientPath().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!library) {
        spdlog::info("nvda/nvdaControllerClient.dll is not beside the runtime; "
                     "screen reader output is off");
        return std::nullopt;
    }

    const Client client{
        reinterpret_cast<StatusFunction>(
            GetProcAddress(library, "nvdaController_testIfRunning")),
        reinterpret_cast<TextFunction>(
            GetProcAddress(library, "nvdaController_speakText")),
        reinterpret_cast<StatusFunction>(
            GetProcAddress(library, "nvdaController_cancelSpeech")),
        reinterpret_cast<TextFunction>(
            GetProcAddress(library, "nvdaController_brailleMessage")),
    };
    if (!client.testIfRunning || !client.speakText || !client.cancelSpeech ||
        !client.brailleMessage) {
        spdlog::error("nvdaControllerClient.dll lacks an expected export; "
                      "screen reader output is off");
        return std::nullopt;
    }

    spdlog::info("Screen reader client loaded");
    return client;
}

const Client* ActiveClient() {
#ifdef RDR2_WASM_TEST
    if (g_testClient) return g_testClient;
#endif
    static const std::optional<Client> loaded = LoadClient();
    return loaded ? &*loaded : nullptr;
}

std::optional<std::wstring> ToWide(std::string_view utf8) {
    if (utf8.empty()) return std::wstring();
    const int size = static_cast<int>(utf8.size());
    const int length = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), size, nullptr, 0);
    if (length <= 0) return std::nullopt;

    std::wstring wide(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), size,
                        wide.data(), length);
    return wide;
}

std::int32_t SendText(TextFunction Client::* function, std::string_view utf8) {
    const Client* client = ActiveClient();
    if (!client) return ClientNotLoaded;
    const auto wide = ToWide(utf8);
    if (!wide) return InvalidArgument;
    return static_cast<std::int32_t>((client->*function)(wide->c_str()));
}

} // namespace

bool IsRunning() {
    const Client* client = ActiveClient();
    return client && client->testIfRunning() == 0;
}

std::int32_t Speak(std::string_view utf8) {
    return SendText(&Client::speakText, utf8);
}

std::int32_t Cancel() {
    const Client* client = ActiveClient();
    return client ? static_cast<std::int32_t>(client->cancelSpeech())
                  : ClientNotLoaded;
}

std::int32_t Braille(std::string_view utf8) {
    return SendText(&Client::brailleMessage, utf8);
}

#ifdef RDR2_WASM_TEST
void SetClientForTesting(const Client* client) {
    g_testClient = client;
}
#endif

} // namespace rdr2::screenreader
