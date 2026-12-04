#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace rdr2::channel {

// Status values shared with guests.
constexpr std::int32_t NoRequest = -1;
constexpr std::int32_t InvalidArgument = -2;
constexpr std::int32_t NotPermitted = -3;
constexpr std::int32_t NotOpen = -4;
constexpr std::int32_t OpenFailed = -5;
constexpr std::int32_t NoPendingRequest = -6;

// A local named pipe that carries one request line in and one reply line out.
// The pipe thread only moves bytes: it hands each request to the script thread
// and waits for that thread's reply, so no guest code runs off the script
// thread and the script thread never waits on the pipe.
class Channel {
public:
    // Creates \\.\pipe\<name>, or returns nullptr when the pipe already exists
    // or cannot be created. Remote clients are rejected.
    static std::unique_ptr<Channel> Open(const std::wstring& name);
    ~Channel();

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    // The request the script thread has not taken yet, if there is one.
    std::optional<std::string> PeekRequest();
    void TakeRequest();
    // False when no taken request is waiting, for instance because its client
    // has gone.
    bool Reply(std::string_view text);

private:
    explicit Channel(void* pipe);
    void Serve();
    void ServeClient();
    bool ReadLine(std::string& buffered, std::string& line);
    bool WriteAll(std::string_view bytes);
    bool ClientConnected();

    void* m_pipe;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::optional<std::string> m_request;
    std::optional<std::string> m_reply;
    bool m_taken = false;
    bool m_stop = false;
    std::atomic<bool> m_done{false};
    void* m_thread = nullptr;
};

} // namespace rdr2::channel
