#include "ModLoader.h"

#include "Logger.h"

#include <chrono>
#include <system_error>

#include <toml.hpp>

namespace rdr2wasm {

ModLoader& GetModLoader() {
    static ModLoader loader;
    return loader;
}

ModLoader::~ModLoader() {
    UnloadAllMods();
}

bool ModLoader::Initialize(const std::wstring& basePath) {
    if (m_initialized) return true;

    m_basePath = std::filesystem::path(basePath);
    m_modsPath = m_basePath / L"mods";
    try {
        std::filesystem::create_directories(m_modsPath);
    } catch (const std::exception& exception) {
        spdlog::error("[WASM] Failed to create mods directory '{}': {}",
                      m_modsPath.string(), exception.what());
        return false;
    }

    m_initialized = true;
    spdlog::info("[WASM] Mod directory: {}", m_modsPath.string());
    return true;
}

bool ModLoader::ParseManifest(const std::filesystem::path& path,
                              ModManifest& out) {
    try {
        const auto data = toml::parse(path.string());
        if (data.contains("mod")) {
            const auto& mod = toml::find(data, "mod");
            if (mod.contains("name"))
                out.name = toml::find<std::string>(mod, "name");
            if (mod.contains("version"))
                out.version = toml::find<std::string>(mod, "version");
            if (mod.contains("author"))
                out.author = toml::find<std::string>(mod, "author");
            if (mod.contains("description"))
                out.description = toml::find<std::string>(mod, "description");
            if (mod.contains("entrypoint"))
                out.entrypoint = toml::find<std::string>(mod, "entrypoint");
            if (mod.contains("runtime"))
                out.runtime = toml::find<std::string>(mod, "runtime");
        }
        if (data.contains("permissions")) {
            const auto& permissions = toml::find(data, "permissions");
            if (permissions.contains("channel"))
                out.channel = toml::find<bool>(permissions, "channel");
        }
        out.modPath = path.parent_path();

        if (!out.IsValid()) {
            spdlog::error("[WASM] Invalid manifest (name and entrypoint are required): {}",
                          path.string());
            return false;
        }
        if (!FindGuestProfile(out.runtime)) {
            spdlog::error("[WASM] Invalid runtime '{}' in {}",
                          out.runtime, path.string());
            return false;
        }
        return true;
    } catch (const std::exception& exception) {
        spdlog::error("[WASM] Failed to parse '{}': {}", path.string(),
                      exception.what());
        return false;
    }
}

bool ModLoader::LoadOneMod(const std::filesystem::path& modDirectory) {
    ModManifest manifest;
    if (!ParseManifest(modDirectory / "mod.toml", manifest)) return false;
    std::error_code error;
    manifest.entrypointWritten = std::filesystem::last_write_time(
        manifest.modPath / manifest.entrypoint, error);

    spdlog::info("[WASM] Loading {} v{} by {}", manifest.name,
                 manifest.version, manifest.author);
    const auto* profile = FindGuestProfile(manifest.runtime);
    if (!profile) return false;
    auto mod = std::make_unique<Mod>(GetRuntime(), std::move(manifest),
                                     *profile);
    if (!mod->LoadEntrypoint()) return false;

    spdlog::info("[WASM] Loaded {}", mod->Manifest().name);
    m_mods.push_back(std::move(mod));
    return true;
}

int ModLoader::LoadAllMods() {
    if (!m_initialized) {
        spdlog::error("[WASM] Mod loader is not initialized");
        return 0;
    }

    int loaded = 0;
    try {
        for (const auto& entry : std::filesystem::directory_iterator(m_modsPath)) {
            if (!entry.is_directory()) continue;
            if (!std::filesystem::exists(entry.path() / "mod.toml")) continue;
            if (LoadOneMod(entry.path())) ++loaded;
        }
    } catch (const std::exception& exception) {
        spdlog::error("[WASM] Failed to scan mods directory: {}", exception.what());
    }

    spdlog::info("[WASM] Loaded {} mod(s)", loaded);
    return loaded;
}

void ModLoader::TickAll() {
    for (auto& mod : m_mods) mod->Tick();
    if (--m_ticksUntilCheck > 0) return;
    m_ticksUntilCheck = TicksBetweenChecks;
    ReloadChanged();
}

// Loads again the first mod whose entrypoint was written since it was loaded,
// once the write is a second old so a copy in progress is not read half. The
// old instance is shut down and releases what it owned first.
void ModLoader::ReloadChanged() {
    using namespace std::chrono_literals;
    const auto settled = std::filesystem::file_time_type::clock::now() - 1s;
    for (auto mod = m_mods.begin(); mod != m_mods.end(); ++mod) {
        const auto& manifest = (*mod)->Manifest();
        std::error_code error;
        const auto written = std::filesystem::last_write_time(
            manifest.modPath / manifest.entrypoint, error);
        if (error || written == manifest.entrypointWritten || written > settled)
            continue;

        const auto directory = manifest.modPath;
        spdlog::info("[WASM] {} changed on disk; loading it again", manifest.name);
        m_mods.erase(mod);
        if (!LoadOneMod(directory))
            spdlog::error("[WASM] Could not load {} again", directory.string());
        return;
    }
}

void ModLoader::OnKeyDownAll(uint32_t key) {
    for (auto& mod : m_mods) mod->OnKeyDown(key);
}

void ModLoader::OnKeyUpAll(uint32_t key) {
    for (auto& mod : m_mods) mod->OnKeyUp(key);
}

void ModLoader::UnloadAllMods() {
    for (const auto& mod : m_mods) {
        spdlog::info("[WASM] Unloading {}", mod->Manifest().name);
    }
    m_mods.clear();
}

} // namespace rdr2wasm
