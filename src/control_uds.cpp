#include "control_channel.h"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace
{
class UdsChannel final : public IControlChannel
{
public:
    explicit UdsChannel(int fd) noexcept : fd_(fd) {}

    ~UdsChannel() override
    {
        if (fd_ >= 0)
        {
            ::close(fd_);
        }
    }

    UdsChannel(const UdsChannel&) = delete;
    UdsChannel& operator=(const UdsChannel&) = delete;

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

    bool good() const override { return fd_ >= 0; }

private:
    bool writeAll(const void* data, std::size_t n)
    {
        const auto* cursor = static_cast<const std::uint8_t*>(data);
        std::size_t done = 0;
        while (done < n)
        {
            const ssize_t written = ::send(fd_, cursor + done, n - done, MSG_NOSIGNAL);
            if (written > 0)
            {
                done += static_cast<std::size_t>(written);
            }
            else if (written < 0 && errno == EINTR)
            {
                continue;
            }
            else
            {
                return false;
            }
        }
        return true;
    }

    bool readAll(void* data, std::size_t n)
    {
        auto* cursor = static_cast<std::uint8_t*>(data);
        std::size_t done = 0;
        while (done < n)
        {
            const ssize_t got = ::recv(fd_, cursor + done, n - done, 0);
            if (got > 0)
            {
                done += static_cast<std::size_t>(got);
            }
            else if (got < 0 && errno == EINTR)
            {
                continue;
            }
            else
            {
                return false;
            }
        }
        return true;
    }

    int fd_;
};
}

std::unique_ptr<IControlChannel> mr_connect_control(const char* path)
{
    if (path == nullptr)
    {
        return nullptr;
    }
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
    {
        return nullptr;
    }
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, path, sizeof(address.sun_path) - 1);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
    {
        ::close(fd);
        return nullptr;
    }
    return std::make_unique<UdsChannel>(fd);
}
