#include "archive_portable.h"
#include "_types.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <new>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

u32 crc32(const void*, u32);

namespace xrdb {
namespace {
using Bytes = std::vector<u8>;
constexpr u32 maxIndex = 16 * 1024 * 1024;
constexpr u32 maxSample = 4 * 1024 * 1024;

u32 word(const u8* p)
{
    return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24;
}

void readAt(int fd, u64 pos, u8* out, size_t length)
{
    while (length) {
        const ssize_t n = pread(fd, out, length, static_cast<off_t>(pos));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) throw io;
        out += n;
        pos += n;
        length -= n;
    }
}

// Adaptive Huffman tree from xrCore/LzHuf.cpp, with per-reader state.
struct Decoder {
    static constexpr int N_CHAR = 314, T = 627, R = 626, MAX_FREQ = 0x4000;
    unsigned freq[T + 1]{};
    int prnt[T + N_CHAR + 1]{}, son[T]{};
    struct Bits {
        const Bytes& input;
        size_t pos = 32;
        unsigned GetBit()
        {
            if (pos / 8 >= input.size()) throw index;
            const size_t bit = pos++;
            return (input[bit / 8] >> (7 - bit % 8)) & 1;
        }
        unsigned GetByte()
        {
            unsigned x = 0;
            for (int i = 0; i < 8; ++i) x = x * 2 + GetBit();
            return x;
        }
    } fs;
    explicit Decoder(const Bytes& src) : fs{src} {}
    static constexpr u8 d_code[256] = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
        0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
        0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03,
        0x03, 0x03, 0x03, 0x03, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05,
        0x05, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x08, 0x08,
        0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x0A, 0x0A, 0x0A, 0x0A, 0x0A,
        0x0A, 0x0A, 0x0A, 0x0B, 0x0B, 0x0B, 0x0B, 0x0B, 0x0B, 0x0B, 0x0B, 0x0C, 0x0C, 0x0C, 0x0C, 0x0D, 0x0D, 0x0D, 0x0D,
        0x0E, 0x0E, 0x0E, 0x0E, 0x0F, 0x0F, 0x0F, 0x0F, 0x10, 0x10, 0x10, 0x10, 0x11, 0x11, 0x11, 0x11, 0x12, 0x12, 0x12,
        0x12, 0x13, 0x13, 0x13, 0x13, 0x14, 0x14, 0x14, 0x14, 0x15, 0x15, 0x15, 0x15, 0x16, 0x16, 0x16, 0x16, 0x17, 0x17,
        0x17, 0x17, 0x18, 0x18, 0x19, 0x19, 0x1A, 0x1A, 0x1B, 0x1B, 0x1C, 0x1C, 0x1D, 0x1D, 0x1E, 0x1E, 0x1F, 0x1F, 0x20,
        0x20, 0x21, 0x21, 0x22, 0x22, 0x23, 0x23, 0x24, 0x24, 0x25, 0x25, 0x26, 0x26, 0x27, 0x27, 0x28, 0x28, 0x29, 0x29,
        0x2A, 0x2A, 0x2B, 0x2B, 0x2C, 0x2C, 0x2D, 0x2D, 0x2E, 0x2E, 0x2F, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36,
        0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    };

    static constexpr u8 d_len[256] = {
        0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03,
        0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04,
        0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04,
        0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04,
        0x04, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05,
        0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05,
        0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05,
        0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
        0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
        0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06,
        0x06, 0x06, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
        0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
        0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
        0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
    };

    /* initialization of tree */

    void StartHuff(void)
    {
        int i, j;

        for (i = 0; i < N_CHAR; i++)
        {
            freq[i] = 1;
            son[i] = i + T;
            prnt[i + T] = i;
        }
        i = 0;
        j = N_CHAR;
        while (j <= R)
        {
            freq[j] = freq[i] + freq[i + 1];
            son[j] = i;
            prnt[i] = prnt[i + 1] = j;
            i += 2;
            j++;
        }
        freq[T] = 0xffff;
        prnt[R] = 0;
    }

    /* reconstruction of tree */
    void reconst(void)
    {
        int i, j, k;
        unsigned f, l;

        /* collect leaf nodes in the first half of the table */
        /* and replace the freq by (freq + 1) / 2. */
        j = 0;
        for (i = 0; i < T; i++)
        {
            if (son[i] >= T)
            {
                freq[j] = (freq[i] + 1) / 2;
                son[j] = son[i];
                j++;
            }
        }
        /* begin constructing tree by connecting sons */
        for (i = 0, j = N_CHAR; j < T; i += 2, j++)
        {
            k = i + 1;
            f = freq[j] = freq[i] + freq[k];
            for (k = j - 1; f < freq[k]; k--)
                ;
            k++;
            l = (j - k) * sizeof(unsigned);
            memmove(&freq[k + 1], &freq[k], l);
            freq[k] = f;
            memmove(&son[k + 1], &son[k], l);
            son[k] = i;
        }
        /* connect prnt */
        for (i = 0; i < T; i++)
        {
            if ((k = son[i]) >= T)
            {
                prnt[k] = i;
            }
            else
            {
                prnt[k] = prnt[k + 1] = i;
            }
        }
    }

    /* increment frequency of given code by one, and update tree */
    void update(int c)
    {
        int i, j, k, l;

        if (freq[R] == MAX_FREQ)
        {
            reconst();
        }
        c = prnt[c + T];
        do
        {
            k = ++freq[c];

            /* if the order is disturbed, exchange nodes */
            if ((unsigned)k > freq[l = c + 1])
            {
                while ((unsigned)k > freq[++l])
                    ;
                l--;
                freq[c] = freq[l];
                freq[l] = k;

                i = son[c];
                prnt[i] = l;
                if (i < T)
                    prnt[i + 1] = l;

                j = son[l];
                son[l] = i;

                prnt[j] = c;
                if (j < T)
                    prnt[j + 1] = c;
                son[c] = j;

                c = l;
            }
        } while ((c = prnt[c]) != 0); /* repeat up to root */
    }
    int DecodeChar(void)
    {
        unsigned c;

        c = son[R];

        /* travel from root to leaf, */
        /* choosing the smaller child node (son[]) if the read bit is 0, */
        /* the bigger (son[]+1} if 1 */
        while (c < T)
        {
            c += fs.GetBit();
            c = son[c];
        }
        c -= T;
        update(c);
        return (int)c;
    }

    int DecodePosition(void)
    {
        unsigned i, j, c;

        /* recover upper 6 bits from table */
        i = fs.GetByte();
        c = (unsigned)d_code[i] << 6;
        j = d_len[i];

        /* read lower 6 bits verbatim */
        j -= 2;
        while (j--)
        {
            i = (i << 1) + fs.GetBit();
        }
        return (int)(c | (i & 0x3f));
    }
    Bytes decode()
    {
        if (fs.input.size() < 4) throw index;
        const size_t size = word(fs.input.data());
        if (size > maxIndex) throw limit;
        Bytes out(size);
        StartHuff();
        size_t used = 0;
        while (used < size) {
            const int c = DecodeChar();
            if (c < 256) {
                out[used++] = static_cast<u8>(c);
                continue;
            }
            const size_t distance = DecodePosition() + 1;
            const size_t length = c - 253;
            if (length > size - used || distance > used + 4036) throw index;
            for (size_t i = 0; i < length; ++i) {
                out[used] = used < distance ? 0x20 : out[used - distance];
                ++used;
            }
        }
        return out;
    }
};

// LZO1X as written by xrCompress. All offsets refer to already produced bytes.
Bytes unpack(const Bytes& in, size_t size)
{
    Bytes out(size);
    size_t p = 0, q = 0;
    auto byte = [&]() -> size_t {
        if (p == in.size()) throw payload;
        return in[p++];
    };
    auto length = [&](size_t n, size_t base) {
        if (n) return n;
        size_t b;
        while (!(b = byte())) {
            base += 255;
            if (base > size) throw payload;
        }
        return base + b;
    };
    auto literals = [&](size_t n) {
        if (n > in.size() - p || n > size - q) throw payload;
        if (n) std::memcpy(out.data() + q, in.data() + p, n);
        p += n;
        q += n;
    };
    size_t state = 0;
    if (!in.empty() && in.front() > 17) {
        const size_t n = byte() - 17;
        literals(n);
        state = std::min<size_t>(n, 4);
    }
    for (;;) {
        const size_t tag = byte();
        size_t count, distance, tail;
        if (tag < 16 && !state) {
            literals(length(tag, 15) + 3);
            state = 4;
            continue;
        }
        if (tag >= 64) {
            count = (tag >> 5) + 1;
            distance = 1 + ((tag >> 2) & 7) + (byte() << 3);
            tail = tag & 3;
        } else if (tag >= 16) {
            const bool far = tag < 32;
            const size_t mask = far ? 7 : 31;
            count = length(tag & mask, mask) + 2;
            const size_t lo = byte();
            const size_t offset = (lo >> 2) + (byte() << 6);
            tail = lo & 3;
            if (far && !(tag & 8) && !offset) {
                if (tag != 17 || tail || p != in.size() || q != size) throw payload;
                return out;
            }
            distance = offset + (far ? 16384 + ((tag & 8) << 11) : 1);
        } else {
            count = state == 4 ? 3 : 2;
            distance = 1 + (state == 4 ? 2048 : 0) + (tag >> 2) + (byte() << 2);
            tail = tag & 3;
        }
        if (distance > q || count > size - q) throw payload;
        while (count--) {
            out[q] = out[q - distance];
            ++q;
        }
        literals(tail);
        state = tail;
    }
}



struct Table {
    Report report;
    Entry sample{};
    Catalog files;
};

Table parse(const Bytes& data, bool sized, u64 begin, u64 end, int source, size_t budget)
{
    Table result;
    size_t p = 0;
    while (p < data.size()) {
        const u8* start = data.data() + p;
        const size_t left = data.size() - p;
        Entry e{};
        size_t n;
        if (sized) {
            if (left < 19) throw index;
            const size_t record = start[0] + (start[1] << 8);
            if (record < 17 || record > left - 2) throw index;
            n = record - 16;
            e = {word(start + 10), word(start + 14 + n), word(start + 2), word(start + 6)};
            start += 14;
            p += record + 2;
        } else {
            const auto* zero = static_cast<const u8*>(std::memchr(start, 0, std::min<size_t>(left, 520)));
            if (!zero) throw index;
            n = zero - start;
            if (left < n + 17) throw index;
            e = {word(zero + 1), word(zero + 5), word(zero + 9), word(zero + 13)};
            p += n + 17;
        }
        if (!n || n >= 520 || std::memchr(start, 0, n)) throw index;
        std::string name(reinterpret_cast<const char*>(start), n);
        for (char& c : name) {
            if (c == '\\') c = '/';
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        }
        if (name.front() == '/' || name.find(':') != std::string::npos ||
            ("/" + name + "/").find("/../") != std::string::npos) throw index;
        if (!e.real && !e.stored && name.back() == '/') continue;
        if (e.real < e.stored || (e.real && !e.stored) ||
            (e.stored && (e.offset < begin || u64(e.offset) + e.stored > end))) throw index;
        if (source >= 0) {
            if (name.compare(0, 9, "gamedata/") == 0) name.erase(0, 9);
            if (name.empty() || name.front() == '/' || name.find("//") != std::string::npos ||
                ("/" + name + "/").find("/./") != std::string::npos) throw index;
            if (result.files.size() >= budget) throw limit;
            e.source = source;
            result.files.insert_or_assign(name, e);
        }
        ++result.report.files;
        if (e.real != e.stored) ++result.report.compressed;
        const bool system = name == "config/system.ltx" || name == "gamedata/config/system.ltx";
        if (e.real && e.real <= maxSample && (system || !result.sample.real)) {
            result.sample = e;
            result.report.system = system;
        }
    }
    return result;
}

Report check(int fd, Catalog* catalog, int source)
{
    struct stat st{};
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0) throw io;
    const u64 size = st.st_size;
    u64 begin = 0, end = 0, pos = 0, table = 0;
    u32 length = 0;
    bool compressed = false;
    for (unsigned chunks = 0; pos < size; ++chunks) {
        if (chunks >= 1024 || size - pos < 8) throw structure;
        u8 header[8];
        readAt(fd, pos, header, sizeof(header));
        pos += 8;
        const u32 type = word(header), len = word(header + 4);
        if (len > size - pos) throw structure;
        if (type == 0) {
            if (begin) throw structure;
            begin = pos;
            end = pos + len;
        } else if ((type & 0x7fffffff) == 1) {
            if (table) throw structure;
            table = pos;
            length = len;
            compressed = type >> 31;
        }
        pos += len;
    }
    if (!table || !begin || !length) throw structure;
    if (length > maxIndex) throw limit;
    Bytes data(length);
    readAt(fd, table, data.data(), length);
    if (compressed) data = Decoder(data).decode();
    constexpr size_t maxEntries = 100000;
    if (catalog && catalog->size() >= maxEntries) throw limit;
    const size_t budget = catalog ? maxEntries - catalog->size() : 0;
    if (!catalog) source = -1;
    Table entries;
    try {
        entries = parse(data, false, begin, end, source, budget);
    } catch (Error error) {
        if (error != index) throw;
        entries = parse(data, true, begin, end, source, budget);
    }
    const Entry e = entries.sample;
    if (e.real) {
        load(fd, e);
        entries.report.verified = 1;
    }
    if (catalog) {
        catalog->reserve(catalog->size() + entries.files.size());
        for (const auto& item : entries.files) catalog->erase(item.first);
        catalog->merge(entries.files);
    }
    return entries.report;
}
}

Bytes load(int fd, const Entry& e, u32 maxBytes)
{
    if (e.real > maxBytes || e.stored > e.real) throw limit;
    Bytes file(e.stored);
    readAt(fd, e.offset, file.data(), e.stored);
    if (e.real != e.stored) file = unpack(file, e.real);
    if (crc32(file.data(), e.real) != e.crc) throw checksum;
    return file;
}

Report inspect(int fd, Catalog* catalog, int source) noexcept
{
    try { return check(fd, catalog, source); }
    catch (Error error) { return {error}; }
    catch (const std::bad_alloc&) { return {limit}; }
    catch (...) { return {structure}; }
}
}
