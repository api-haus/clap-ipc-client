#pragma once

#include <cstddef>
#include <cstdint>

#include <music_router/control.h>

class ShmSegment
{
public:
    static ShmSegment CreateHost(const char* name, std::size_t bytes);
    static ShmSegment OpenClient(const char* name);

    ShmSegment() noexcept = default;
    ~ShmSegment();

    ShmSegment(ShmSegment&& other) noexcept;
    ShmSegment& operator=(ShmSegment&& other) noexcept;
    ShmSegment(const ShmSegment&) = delete;
    ShmSegment& operator=(const ShmSegment&) = delete;

    void* base() const noexcept { return base_; }
    std::size_t bytes() const noexcept { return bytes_; }
    bool valid() const noexcept { return base_ != nullptr; }

private:
    void release() noexcept;

    void* base_ = nullptr;
    std::size_t bytes_ = 0;
    std::intptr_t handle_ = -1;
    bool owner_ = false;
    char name_[MR_SHM_NAME_MAX] = {};
};
