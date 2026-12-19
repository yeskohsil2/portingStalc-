#pragma once
namespace xrdb {
enum Error { ok, io, structure, index, limit, payload, checksum };
struct Report {
    Error error = ok;
    int files = 0;
    int compressed = 0;
    int verified = 0;
    bool system = false;
};
Report inspect(int fd) noexcept;
}
