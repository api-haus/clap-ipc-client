#include "control_channel.h"

#include <windows.h>

#include <string>

namespace
{
std::string to_pipe_name(const char* path)
{
    const std::string prefix = "\\\\.\\pipe\\";
    const std::string given = path != nullptr ? path : "";
    if (given.rfind(prefix, 0) == 0)
    {
        return given;
    }
    std::string leaf = given;
    const std::size_t slash = leaf.find_last_of("/\\");
    if (slash != std::string::npos)
    {
        leaf = leaf.substr(slash + 1);
    }
    if (leaf.empty())
    {
        leaf = "music-router";
    }
    return prefix + leaf;
}

class PipeChannel final : public IControlChannel
{
public:
    explicit PipeChannel(HANDLE handle) noexcept : handle_(handle) {}

    ~PipeChannel() override
    {
        if (handle_ != INVALID_HANDLE_VALUE)
        {
            ::CloseHandle(handle_);
        }
    }

    PipeChannel(const PipeChannel&) = delete;
    PipeChannel& operator=(const PipeChannel&) = delete;

    bool send(const std::uint8_t* payload, std::size_t len) override
    {
        const std::uint32_t frame_len = static_cast<std::uint32_t>(len);
        if (!writeAll(&frame_len, sizeof(frame_len)))
        {
            return false;
        }
        return len == 0 || writeAll(payload, len);
    }

    bool recv(std::vector<std::uint8_t>& payload) override
    {
        std::uint32_t frame_len = 0;
        if (!readAll(&frame_len, sizeof(frame_len)))
        {
            return false;
        }
        payload.resize(frame_len);
        if (frame_len == 0)
        {
            return true;
        }
        return readAll(payload.data(), frame_len);
    }

    bool good() const override { return handle_ != INVALID_HANDLE_VALUE; }

private:
    bool writeAll(const void* data, std::size_t n)
    {
        const auto* cursor = static_cast<const std::uint8_t*>(data);
        std::size_t done = 0;
        while (done < n)
        {
            DWORD written = 0;
            if (::WriteFile(handle_, cursor + done, static_cast<DWORD>(n - done), &written, nullptr) == FALSE)
            {
                return false;
            }
            done += written;
        }
        return true;
    }

    bool readAll(void* data, std::size_t n)
    {
        auto* cursor = static_cast<std::uint8_t*>(data);
        std::size_t done = 0;
        while (done < n)
        {
            DWORD got = 0;
            if (::ReadFile(handle_, cursor + done, static_cast<DWORD>(n - done), &got, nullptr) == FALSE || got == 0)
            {
                return false;
            }
            done += got;
        }
        return true;
    }

    HANDLE handle_;
};
}

std::unique_ptr<IControlChannel> mr_connect_control(const char* path)
{
    const std::string pipe_name = to_pipe_name(path);
    HANDLE handle = ::CreateFileA(pipe_name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return nullptr;
    }
    return std::make_unique<PipeChannel>(handle);
}
