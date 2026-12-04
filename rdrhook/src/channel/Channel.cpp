// Logger.h first: it carries this project's clang-cl fix for <thread>, which
// the standard mutex headers pull in.
#include "Logger.h"

#include "Channel.h"

#include <Windows.h>

#include <chrono>

namespace rdr2::channel {

namespace {

constexpr DWORD PipeBufferSize = 64 * 1024;
constexpr size_t MaxLine = 1024 * 1024;

} // namespace

std::unique_ptr<Channel> Channel::Open(const std::wstring& name) {
    const std::wstring path = L"\\\\.\\pipe\\" + name;
    const HANDLE pipe = CreateNamedPipeW(
        path.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT |
            PIPE_REJECT_REMOTE_CLIENTS,
        1, PipeBufferSize, PipeBufferSize, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return nullptr;
    auto channel = std::unique_ptr<Channel>(new Channel(pipe));
    return channel->m_thread ? std::move(channel) : nullptr;
}

Channel::Channel(void* pipe) : m_pipe(pipe) {
    m_thread = CreateThread(
        nullptr, 0,
        [](void* self) -> DWORD {
            static_cast<Channel*>(self)->Serve();
            return 0;
        },
        this, 0, nullptr);
}

Channel::~Channel() {
    if (m_thread) {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        // The pipe thread may be inside a blocking connect or read, or about
        // to start one; keep cancelling until it has left its loop.
        while (!m_done) {
            CancelSynchronousIo(m_thread);
            Sleep(1);
        }
        WaitForSingleObject(m_thread, INFINITE);
        CloseHandle(m_thread);
    }
    CloseHandle(m_pipe);
}

std::optional<std::string> Channel::PeekRequest() {
    std::lock_guard lock(m_mutex);
    if (!m_request || m_taken) return std::nullopt;
    return m_request;
}

void Channel::TakeRequest() {
    std::lock_guard lock(m_mutex);
    if (m_request) m_taken = true;
}

bool Channel::Reply(std::string_view text) {
    {
        std::lock_guard lock(m_mutex);
        if (!m_request || !m_taken || m_reply) return false;
        m_reply = std::string(text);
    }
    m_wake.notify_all();
    return true;
}

void Channel::Serve() {
    for (;;) {
        {
            std::lock_guard lock(m_mutex);
            if (m_stop) break;
        }
        if (!ConnectNamedPipe(m_pipe, nullptr)) {
            const DWORD error = GetLastError();
            if (error != ERROR_PIPE_CONNECTED) {
                if (error == ERROR_NO_DATA) DisconnectNamedPipe(m_pipe);
                else if (error != ERROR_OPERATION_ABORTED) Sleep(50);
                continue;
            }
        }
        ServeClient();
        DisconnectNamedPipe(m_pipe);
    }
    m_done = true;
}

void Channel::ServeClient() {
    std::string buffered;
    for (;;) {
        std::string line;
        if (!ReadLine(buffered, line)) return;
        if (line.empty()) continue;

        std::unique_lock lock(m_mutex);
        m_request = std::move(line);
        m_taken = false;
        m_reply.reset();
        while (!m_stop && !m_reply) {
            m_wake.wait_for(lock, std::chrono::milliseconds(100));
            if (!m_reply && !ClientConnected()) break;
        }
        const std::optional<std::string> reply = std::move(m_reply);
        m_request.reset();
        m_reply.reset();
        lock.unlock();

        if (!reply || !WriteAll(*reply + '\n')) return;
    }
}

bool Channel::ReadLine(std::string& buffered, std::string& line) {
    for (;;) {
        const size_t end = buffered.find('\n');
        if (end != std::string::npos) {
            line = buffered.substr(0, end);
            buffered.erase(0, end + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return true;
        }
        if (buffered.size() > MaxLine) return false;

        char chunk[4096];
        DWORD read = 0;
        if (!ReadFile(m_pipe, chunk, sizeof(chunk), &read, nullptr) ||
            read == 0) {
            return false;
        }
        buffered.append(chunk, read);
    }
}

bool Channel::WriteAll(std::string_view bytes) {
    while (!bytes.empty()) {
        DWORD written = 0;
        if (!WriteFile(m_pipe, bytes.data(), static_cast<DWORD>(bytes.size()),
                       &written, nullptr) ||
            written == 0) {
            return false;
        }
        bytes.remove_prefix(written);
    }
    return true;
}

bool Channel::ClientConnected() {
    DWORD available = 0;
    return PeekNamedPipe(m_pipe, nullptr, 0, nullptr, &available, nullptr) != 0;
}

} // namespace rdr2::channel
