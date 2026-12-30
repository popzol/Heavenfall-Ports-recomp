#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <vector>

namespace saves {
// The documented MH4U little-endian save format (core/save/crypt.py). Only run off the write path.
struct Cipher {
    std::array<uint32_t, 1042> w{};
    void block(uint32_t& a, uint32_t& b, int i, int step) const {
        for (int n = 0; n < 16; ++n, i += step) {
            a ^= w[i];
            b ^= ((w[18 + (a >> 24)] + w[274 + ((a >> 16) & 255)]) ^ w[530 + ((a >> 8) & 255)]) + w[786 + (a & 255)];
            std::swap(a, b);
        }
        std::swap(a, b);
        a ^= w[i + step]; b ^= w[i];
    }
    Cipher() {
        // Initial P and S words from pi, using Machin's formula with two guard words.
        std::array<uint32_t, 1045> sum{}, term{}, part{};
        auto divide = [](auto& v, size_t start, uint64_t by) {
            uint64_t r = 0;
            for (size_t j = start; j < v.size(); ++j) {
                r = (r << 32) + v[j]; v[j] = uint32_t(r / by); r %= by;
            }
        };
        for (unsigned x : {5u, 239u}) {
            term[0] = x == 5 ? 16 : 4;
            divide(term, 0, x);
            size_t start = 0;
            for (unsigned k = 1; start < term.size(); k += 2) {
                part = term; divide(part, start, k);
                int64_t carry = 0;
                for (size_t j = sum.size(); j-- > 0;) {
                    carry += sum[j] + ((x == 5) == (k % 4 == 1) ? 1LL : -1LL) * part[j];
                    sum[j] = uint32_t(carry); carry >>= 32;
                }
                divide(term, start, x*x);
                while (start < term.size() && !term[start]) ++start;
            }
        }
        std::copy_n(sum.begin()+1, w.size(), w.begin());
        constexpr char key[] = "blowfish key iorajegqmrna4itjeangmb agmwgtobjteowhv9mope";
        for (unsigned i = 0; i < 72; ++i) w[i/4] ^= uint32_t(key[i % (sizeof(key)-1)]) << (24 - 8*(i%4));
        uint32_t a = 0, b = 0;
        for (size_t i = 0; i < w.size(); i += 2) { block(a,b,0,1); w[i] = a; w[i+1] = b; }
    }
};
inline uint64_t Check(const std::string& raw, size_t bytes) {
    static const Cipher cipher;
    if (raw.size() != bytes && !(bytes == 81408 && raw.size() == 0x14000 && raw.find_first_not_of('\0', bytes) == raw.npos))
        throw std::invalid_argument("Wrong save length");
    std::vector<uint32_t> data(bytes / 4);
    std::memcpy(data.data(),raw.data(),bytes);
    // The guild cards alone leave the first 24 bytes outside the block cipher.
    for (size_t i = bytes == 494592 ? 6 : 0; i < bytes/4; i += 2) cipher.block(data[i], data[i+1], 17, -1);
    auto* p = reinterpret_cast<unsigned char*>(data.data());
    unsigned seed = data[0] >> 16, sum = 0;
    for (size_t i = 4; i < bytes; i += 2) {
        seed = (seed ? seed : 1) * 176 % 0xff53;
        p[i] ^= seed & 255; p[i+1] ^= seed >> 8;
        if (i >= 8) sum += p[i] + p[i+1];
    }
    if ((data[0] & 65535) != 16 || data[1] != sum) throw std::invalid_argument("Damaged save");
    uint64_t identity = 0;
    if (bytes == 81408) std::memcpy(&identity, p + 0x12794, 8);
    return identity;
}
} // namespace saves
