#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

class IControlChannel
{
public:
    virtual ~IControlChannel() = default;

    virtual bool send(const std::uint8_t* payload, std::size_t len) = 0;
    virtual bool recv(std::vector<std::uint8_t>& payload) = 0;
    virtual bool good() const = 0;
};

std::unique_ptr<IControlChannel> mr_connect_control(const char* path);
