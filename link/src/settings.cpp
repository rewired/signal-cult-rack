#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#else
#include <unistd.h>
#include <cstring>
#ifdef __APPLE__
#include <Security/Security.h>
#else
#include <dlfcn.h>
#include <optional>
#include <mutex>
#endif
#endif
#include <jansson.h>
#include <cstdio>
#include <filesystem>
#include "settings.hpp"
#include "engine.hpp"

namespace {
// Rack supplies UTF-8 paths. Use the same native name for JSON I/O and
// atomic replacement, including when the Windows profile contains non-ASCII text.
std::filesystem::path settingsPath(const std::string& path) {
#ifdef _WIN32
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
    if (!size)
        return {};
    std::wstring wide(size, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, wide.data(), size))
        return {};
    wide.pop_back();
    return wide;
#else
    return path;
#endif
}

json_t* readSettings(const std::string& path) {
#ifdef _WIN32
    const auto native = settingsPath(path);
    auto* file = native.empty() ? nullptr : _wfopen(native.c_str(), L"rb");
    if (!file)
        return nullptr;
    // Keep FILE operations in the plugin's C runtime, even when Rack supplies Jansson.
    auto* doc = json_load_callback([](void* data, size_t size, void* context) {
        return std::fread(data, 1, size, static_cast<FILE*>(context));
    }, file, JSON_REJECT_DUPLICATES, nullptr);
    if (std::ferror(file)) {
        json_decref(doc);
        doc = nullptr;
    }
    std::fclose(file);
    return doc;
#else
    return json_load_file(path.c_str(), JSON_REJECT_DUPLICATES, nullptr);
#endif
}

#ifdef _WIN32
struct LocalBlob : DATA_BLOB {
    LocalBlob() : DATA_BLOB{} {}
    ~LocalBlob() {
        if (pbData) {
            SecureZeroMemory(pbData, cbData);
            LocalFree(pbData);
        }
    }
};

std::string protect(std::string& key) {
    DATA_BLOB plain{DWORD(key.size()), reinterpret_cast<BYTE*>(key.data())};
    LocalBlob cipher;
    if (!CryptProtectData(&plain, L"Signal Cult Link", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &cipher))
        return {};
    DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, size = 0;
    if (!CryptBinaryToStringA(cipher.pbData, cipher.cbData, flags, nullptr, &size))
        return {};
    std::string encoded(size, 0);
    if (!CryptBinaryToStringA(cipher.pbData, cipher.cbData, flags, encoded.data(), &size))
        return {};
    encoded.resize(size);
    return encoded;
}

bool restore(Engine& engine, const char* text) {
    BYTE buffer[4096];
    DWORD size = sizeof(buffer);
    if (!text || !*text || !CryptStringToBinaryA(text, 0, CRYPT_STRING_BASE64, buffer, &size, nullptr, nullptr))
        return false;
    DATA_BLOB cipher{size, buffer};
    LocalBlob plain;
    if (!CryptUnprotectData(&cipher, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plain)
        || plain.cbData < 8 || plain.cbData > 128)
        return false;
    std::string key(reinterpret_cast<char*>(plain.pbData), plain.cbData);
    bool ok = engine.setSessionKey(key);
    crypto::secureZero(key.data(), key.size());
    return ok;
}
#else
// Store only an opaque, randomly generated keychain reference in the Rack profile.
#ifdef __APPLE__
// Keep the service and account of existing generic-password items.
CFMutableDictionaryRef keychainQuery(const char* id) {
    auto account = CFStringCreateWithCString(nullptr, id, kCFStringEncodingUTF8);
    if (!account) return nullptr;
    auto query = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
    if (query) {
        CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
        CFDictionarySetValue(query, kSecAttrService, CFSTR("Signal Cult Link"));
        CFDictionarySetValue(query, kSecAttrAccount, account);
    }
    CFRelease(account);
    return query;
}
#else
// The VCV Linux cross sysroot has no GNOME headers. Resolve the public
// libsecret-1 ABI lazily. Missing services must never enable plaintext storage.
struct SecretService {
    struct Schema;
    struct Cancellable;
    struct Error;
    using New = Schema* (*)(const char*, unsigned, ...);
    using Unref = void (*)(Schema*);
    using Store = int (*)(const Schema*, const char*, const char*, const char*, Cancellable*, Error**, ...);
    using Lookup = char* (*)(const Schema*, Cancellable*, Error**, ...);
    using Clear = int (*)(const Schema*, Cancellable*, Error**, ...);
    using Free = void (*)(char*);

    void* library = dlopen("libsecret-1.so.0", RTLD_NOW | RTLD_LOCAL);
    template<class T> T symbol(const char* name) const {
        return library ? reinterpret_cast<T>(dlsym(library, name)) : nullptr;
    }
    New create = symbol<New>("secret_schema_new");
    Unref unref = symbol<Unref>("secret_schema_unref");
    Store store = symbol<Store>("secret_password_store_sync");
    Lookup lookup = symbol<Lookup>("secret_password_lookup_sync");
    Clear clear = symbol<Clear>("secret_password_clear_sync");
    Free freePassword = symbol<Free>("secret_password_free");
    Schema* schema = nullptr;

    SecretService() {
        // SECRET_SCHEMA_NONE and SECRET_SCHEMA_ATTRIBUTE_STRING are both zero.
        if (create && unref && store && lookup && clear && freePassword)
            schema = create("org.signalcult.Link", 0, "id", 0, nullptr);
    }
    ~SecretService() {
        if (schema) unref(schema);
        if (library) dlclose(library);
    }
    SecretService(const SecretService&) = delete;
    SecretService& operator=(const SecretService&) = delete;
};

std::mutex serviceMutex;
std::optional<SecretService> service;

SecretService& keyring() {
    std::lock_guard lock(serviceMutex);
    if (!service) service.emplace();
    return *service;
}
#endif

std::string protect(std::string& key) {
    auto id = newId();
    if (!validId(id)) return {};
#ifdef __APPLE__
    auto query = keychainQuery(id.c_str());
    if (!query) return {};
    auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(key.data()), key.size());
    if (data) {
        CFDictionarySetValue(query, kSecValueData, data);
        CFRelease(data);
    }
    const bool stored = data && SecItemAdd(query, nullptr) == errSecSuccess;
    CFRelease(query);
    if (!stored) return {};
#else
    auto& api = keyring();
    if (!api.schema || !api.store(api.schema, "default", "Signal Cult Link", key.c_str(),
                                  nullptr, nullptr, "id", id.c_str(), nullptr)) return {};
#endif
    return id;
}

bool restore(Engine& engine, const char* text) {
    if (!text || !validId(text)) return false;
#ifdef __APPLE__
    auto query = keychainQuery(text);
    if (!query) return false;
    CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
    CFTypeRef result = nullptr;
    const auto status = SecItemCopyMatching(query, &result);
    CFRelease(query);
    if (status != errSecSuccess || !result) return false;
    auto data = static_cast<CFDataRef>(result);
    std::string key;
    if (CFGetTypeID(result) == CFDataGetTypeID() && CFDataGetLength(data) > 0)
        key.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), CFDataGetLength(data));
    CFRelease(result);
    if (key.empty()) return false;
#else
    auto& api = keyring();
    if (!api.schema) return false;
    char* value = api.lookup(api.schema, nullptr, nullptr, "id", text, nullptr);
    if (!value) return false;
    std::string key(value);
    api.freePassword(value);
#endif
    bool ok = engine.setSessionKey(key);
    crypto::secureZero(key.data(), key.size());
    return ok;
}

void discard(const std::string& id) {
    if (!validId(id)) return;
#ifdef __APPLE__
    if (auto query = keychainQuery(id.c_str())) {
        SecItemDelete(query);
        CFRelease(query);
    }
#else
    auto& api = keyring();
    if (api.schema) api.clear(api.schema, nullptr, nullptr, "id", id.c_str(), nullptr);
#endif
}
#endif
}

static bool writeSettings(Engine& engine, const std::string& path, bool replace) {
    auto key = engine.sessionKeyCopy();
    if (key.empty())
        return false;
#ifndef _WIN32
    std::string previous;
    if (replace) {
        auto* current = readSettings(path);
        auto* id = json_string_value(json_object_get(current, "protectedKey"));
        if (id && validId(id)) previous = id;
        json_decref(current);
    }
#endif
    auto encoded = protect(key);
    crypto::secureZero(key.data(), key.size());
    if (encoded.empty())
        return false;
    auto tmp = path + "." + newId() + ".tmp";
    auto* doc = json_pack("{s:i,s:s,s:s,s:b}", "version", 3, "protectedKey", encoded.c_str(),
                          "bindAddress", engine.currentBindAddress().c_str(),
                          "abletonLink", int(engine.abletonLinkEnabled.load()));
    const auto tempPath = settingsPath(tmp);
#ifdef _WIN32
    auto* file = doc && !tempPath.empty() ? _wfopen(tempPath.c_str(), L"wb") : nullptr;
    bool wrote = file && json_dump_callback(doc, [](const char* data, size_t size, void* context) {
        return std::fwrite(data, 1, size, static_cast<FILE*>(context)) == size ? 0 : -1;
    }, file, JSON_INDENT(2)) == 0;
    if (file && std::fclose(file) != 0)
        wrote = false;
#else
    bool wrote = doc && json_dump_file(doc, tmp.c_str(), JSON_INDENT(2)) == 0;
#endif
    json_decref(doc);
#ifdef _WIN32
    if (wrote && MoveFileExW(tempPath.c_str(), settingsPath(path).c_str(),
                             (replace ? MOVEFILE_REPLACE_EXISTING : 0) | MOVEFILE_WRITE_THROUGH))
        return true;
#else
    // link() publishes the initial settings without replacing another Rack process's file.
    bool saved = wrote && (replace ? ::rename(tmp.c_str(), path.c_str()) : ::link(tmp.c_str(), path.c_str())) == 0;
    discard(saved ? previous : encoded);
    if (saved && replace) return true;
#endif
    std::error_code ec;
    std::filesystem::remove(tempPath, ec);
#ifdef _WIN32
    return false;
#else
    return saved;
#endif
}

#ifdef __linux__
// Rack has removed the modules and still holds the plugin open. If libsecret
// is closed from a static destructor instead, glibc can unload this plugin
// inside dlclose() after the last video thread-local destructor has run.
void shutdownLinkKeyring() {
    std::lock_guard lock(serviceMutex);
    service.reset();
}
#endif

bool saveSecuritySettings(Engine& engine, const std::string& path) {
    return writeSettings(engine, path, true);
}

// Only called during initialization. Preserve unreadable files for recovery.
bool loadSecuritySettings(Engine& engine, const std::string& path) {
    auto* doc = readSettings(path);
    if (!doc) {
        std::error_code ec;
        if (std::filesystem::exists(settingsPath(path), ec) || ec)
            return false;
        auto key = crypto::generateRoomKey();
        bool ok = engine.setSessionKey(key);
        crypto::secureZero(key.data(), key.size());
        if (ok && writeSettings(engine, path, false))
            return true;
        engine.clearSessionKey();
        // Another Rack process may have initialized this profile concurrently.
        doc = readSettings(path);
        if (!doc)
            return false;
    }
    int version = 0, link = 0;
    const char* addr = nullptr;
    bool ok = json_unpack(doc, "{s:i,s:s,s:b}", "version", &version, "bindAddress", &addr,
                          "abletonLink", &link) == 0;
    if (ok && version == 2) {
        auto* legacy = json_string_value(json_object_get(doc, "sessionKey"));
        ok = legacy && !json_object_get(doc, "protectedKey") && engine.setSessionKey(legacy);
    } else {
        ok = ok && version == 3 && !json_object_get(doc, "sessionKey") &&
             restore(engine, json_string_value(json_object_get(doc, "protectedKey")));
    }
    if (ok)
        ok = engine.setBindAddress(addr);
    json_decref(doc);
    if (ok) {
        engine.abletonLinkEnabled = link != 0;
        if (version == 3 || saveSecuritySettings(engine, path))
            return true;
    }
    engine.clearSessionKey();
    engine.setBindAddress("127.0.0.1");
    engine.abletonLinkEnabled = false;
    return false;
}
