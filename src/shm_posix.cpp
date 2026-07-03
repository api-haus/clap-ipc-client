#include "shm_segment.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>

ShmSegment ShmSegment::CreateHost(const char* name, std::size_t bytes)
{
    ShmSegment segment;
    const int fd = ::shm_open(name, O_CREAT | O_RDWR, 0600);
    if (fd < 0)
    {
        return segment;
    }
    if (::ftruncate(fd, static_cast<off_t>(bytes)) != 0)
    {
        ::close(fd);
        ::shm_unlink(name);
        return segment;
    }
    void* address = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (address == MAP_FAILED)
    {
        ::close(fd);
        ::shm_unlink(name);
        return segment;
    }
    segment.base_ = address;
    segment.bytes_ = bytes;
    segment.handle_ = fd;
    segment.owner_ = true;
    std::strncpy(segment.name_, name, sizeof(segment.name_) - 1);
    return segment;
}

ShmSegment ShmSegment::OpenClient(const char* name)
{
    ShmSegment segment;
    const int fd = ::shm_open(name, O_RDWR, 0600);
    if (fd < 0)
    {
        return segment;
    }
    struct stat info = {};
    if (::fstat(fd, &info) != 0 || info.st_size <= 0)
    {
        ::close(fd);
        return segment;
    }
    const std::size_t bytes = static_cast<std::size_t>(info.st_size);
    void* address = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (address == MAP_FAILED)
    {
        ::close(fd);
        return segment;
    }
    segment.base_ = address;
    segment.bytes_ = bytes;
    segment.handle_ = fd;
    segment.owner_ = false;
    return segment;
}

void ShmSegment::release() noexcept
{
    if (base_ != nullptr)
    {
        ::munmap(base_, bytes_);
    }
    if (handle_ >= 0)
    {
        ::close(static_cast<int>(handle_));
    }
    if (owner_ && name_[0] != '\0')
    {
        ::shm_unlink(name_);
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
