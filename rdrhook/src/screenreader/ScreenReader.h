#pragma once

#include <cstdint>
#include <string_view>

namespace rdr2::screenreader {

// Status values shared with guests. Positive values are the controller
// client's own RPC status, usually because NVDA is not running.
constexpr std::int32_t ClientNotLoaded = -1;
constexpr std::int32_t InvalidArgument = -2;

using StatusFunction = unsigned long (__stdcall*)();
using TextFunction = unsigned long (__stdcall*)(const wchar_t*);

// The four entry points of nvdaControllerClient.dll the host forwards to.
struct Client {
    StatusFunction testIfRunning;
    TextFunction speakText;
    StatusFunction cancelSpeech;
    TextFunction brailleMessage;
};

// The client is loaded on first use from nvda/nvdaControllerClient.dll beside
// this module. Without it every call below reports ClientNotLoaded.
bool IsRunning();
std::int32_t Speak(std::string_view utf8);
std::int32_t Cancel();
std::int32_t Braille(std::string_view utf8);

#ifdef RDR2_WASM_TEST
// Replaces the client for headless tests; nullptr restores the real library.
void SetClientForTesting(const Client* client);
#endif

} // namespace rdr2::screenreader
