#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
namespace xrdb {
enum Error { ok, io, structure, index, limit, payload, checksum };
struct Report {
    Error error = ok;
    int files = 0;
    int compressed = 0;
    int verified = 0;
    bool system = false;
};
struct Entry {
    std::uint32_t crc, offset, real, stored;
    int source = -1;
};
using Catalog = std::unordered_map<std::string, Entry>;
Report inspect(int fd, Catalog* catalog = nullptr, int source = -1) noexcept;
std::vector<std::uint8_t> load(int fd, const Entry& entry, std::uint32_t maxBytes = 4u*1024*1024);
}
