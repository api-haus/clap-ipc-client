#include "shm_segment.h"

#include <windows.h>

#include <cstring>

ShmSegment ShmSegment::CreateHost(const char* name, std::size_t bytes)
{
    ShmSegment segment;
    const std::uint64_t width = static_cast<std::uint64_t>(bytes);
    const DWORD high = static_cast<DWORD>((width >> 32) & 0xFFFFFFFFu);
    const DWORD low = static_cast<DWORD>(width & 0xFFFFFFFFu);
    HANDLE mapping = ::CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, high, low, name);
    if (mapping == nullptr)
    {
        return segment;
    }
    void* address = ::MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
    if (address == nullptr)
    {
        ::CloseHandle(mapping);
        return segment;
    }
    segment.base_ = address;
    segment.bytes_ = bytes;
    segment.handle_ = reinterpret_cast<std::intptr_t>(mapping);
    segment.owner_ = true;
    std::strncpy(segment.name_, name, sizeof(segment.name_) - 1);
    return segment;
}

ShmSegment ShmSegment::OpenClient(const char* name)
{
    ShmSegment segment;
    HANDLE mapping = ::OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name);
    if (mapping == nullptr)
    {
        return segment;
    }
    void* address = ::MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (address == nullptr)
    {
        ::CloseHandle(mapping);
        return segment;
    }
    MEMORY_BASIC_INFORMATION region = {};
    std::size_t bytes = 0;
    if (::VirtualQuery(address, &region, sizeof(region)) != 0)
    {
        bytes = static_cast<std::size_t>(region.RegionSize);
    }
    segment.base_ = address;
    segment.bytes_ = bytes;
    segment.handle_ = reinterpret_cast<std::intptr_t>(mapping);
    segment.owner_ = false;
    return segment;
}

void ShmSegment::release() noexcept
{
    if (base_ != nullptr)
    {
        ::UnmapViewOfFile(base_);
    }
    if (handle_ != -1 && handle_ != 0)
    {
        ::CloseHandle(reinterpret_cast<HANDLE>(handle_));
    }
    base_ = nullptr;
    bytes_ = 0;
    handle_ = -1;
    owner_ = false;
    name_[0] = '\0';
}

ShmSegment::~ShmSegment()
{
    release();
}

ShmSegment::ShmSegment(ShmSegment&& other) noexcept
{
    base_ = other.base_;
    bytes_ = other.bytes_;
    handle_ = other.handle_;
    owner_ = other.owner_;
    std::memcpy(name_, other.name_, sizeof(name_));
    other.base_ = nullptr;
    other.bytes_ = 0;
    other.handle_ = -1;
    other.owner_ = false;
    other.name_[0] = '\0';
}

ShmSegment& ShmSegment::operator=(ShmSegment&& other) noexcept
{
    if (this != &other)
    {
        release();
        base_ = other.base_;
        bytes_ = other.bytes_;
        handle_ = other.handle_;
        owner_ = other.owner_;
        std::memcpy(name_, other.name_, sizeof(name_));
        other.base_ = nullptr;
        other.bytes_ = 0;
        other.handle_ = -1;
        other.owner_ = false;
        other.name_[0] = '\0';
    }
    return *this;
}
