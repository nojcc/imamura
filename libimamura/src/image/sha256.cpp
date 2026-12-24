#include "imamura/sha256.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>

namespace Imamura {
namespace {

constexpr std::uint32_t kRound[64] = {
    0x428A2F98, 0x71374491, 0xB5C0FBCF, 0xE9B5DBA5, 0x3956C25B, 0x59F111F1, 0x923F82A4, 0xAB1C5ED5,
    0xD807AA98, 0x12835B01, 0x243185BE, 0x550C7DC3, 0x72BE5D74, 0x80DEB1FE, 0x9BDC06A7, 0xC19BF174,
    0xE49B69C1, 0xEFBE4786, 0x0FC19DC6, 0x240CA1CC, 0x2DE92C6F, 0x4A7484AA, 0x5CB0A9DC, 0x76F988DA,
    0x983E5152, 0xA831C66D, 0xB00327C8, 0xBF597FC7, 0xC6E00BF3, 0xD5A79147, 0x06CA6351, 0x14292967,
    0x27B70A85, 0x2E1B2138, 0x4D2C6DFC, 0x53380D13, 0x650A7354, 0x766A0ABB, 0x81C2C92E, 0x92722C85,
    0xA2BFE8A1, 0xA81A664B, 0xC24B8B70, 0xC76C51A3, 0xD192E819, 0xD6990624, 0xF40E3585, 0x106AA070,
    0x19A4C116, 0x1E376C08, 0x2748774C, 0x34B0BCB5, 0x391C0CB3, 0x4ED8AA4A, 0x5B9CCA4F, 0x682E6FF3,
    0x748F82EE, 0x78A5636F, 0x84C87814, 0x8CC70208, 0x90BEFFFA, 0xA4506CEB, 0xBEF9A3F7, 0xC67178F2,
};

constexpr std::uint32_t kInitial[8] = {0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,
                                       0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19};

} // namespace

Sha256::Sha256() : pending{}, total(0) {
    std::copy(kInitial, kInitial + 8, state);
}

void Sha256::AddBlock(const unsigned char* block) {
    std::uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = std::uint32_t{block[4 * i]} << 24 | std::uint32_t{block[4 * i + 1]} << 16 |
               std::uint32_t{block[4 * i + 2]} << 8 | block[4 * i + 3];
    }
    for (int i = 16; i < 64; i++) {
        const std::uint32_t a = w[i - 15], b = w[i - 2];
        w[i] = w[i - 16] + w[i - 7] + (std::rotr(a, 7) ^ std::rotr(a, 18) ^ a >> 3) +
               (std::rotr(b, 17) ^ std::rotr(b, 19) ^ b >> 10);
    }
    std::uint32_t s[8];
    std::copy(state, state + 8, s);
    for (int i = 0; i < 64; i++) {
        const std::uint32_t first = s[7] + (std::rotr(s[4], 6) ^ std::rotr(s[4], 11) ^ std::rotr(s[4], 25)) +
                                    ((s[4] & s[5]) ^ (~s[4] & s[6])) + kRound[i] + w[i];
        const std::uint32_t second = (std::rotr(s[0], 2) ^ std::rotr(s[0], 13) ^ std::rotr(s[0], 22)) +
                                     ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        std::copy_backward(s, s + 7, s + 8);
        s[4] += first;
        s[0] = first + second;
    }
    for (int i = 0; i < 8; i++) {
        state[i] += s[i];
    }
}

void Sha256::Add(const void* data, unsigned long long size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    while (size > 0) {
        const unsigned long long used = total % 64;
        if (used == 0 && size >= 64) {
            AddBlock(bytes);
            bytes += 64, size -= 64, total += 64;
            continue;
        }
        const unsigned long long count = std::min(size, 64 - used);
        std::memcpy(pending + used, bytes, count);
        bytes += count, size -= count, total += count;
        if (total % 64 == 0) {
            AddBlock(pending);
        }
    }
}

void Sha256::Finish(unsigned char (&hash)[kSha256Size]) {
    const unsigned long long bits = total * 8;
    const unsigned char end[64] = {0x80};
    Add(end, 1 + (119 - total % 64) % 64);
    unsigned char length[8];
    for (int i = 0; i < 8; i++) {
        length[i] = static_cast<unsigned char>(bits >> (56 - 8 * i));
    }
    Add(length, 8);
    for (int i = 0; i < kSha256Size; i++) {
        hash[i] = static_cast<unsigned char>(state[i / 4] >> (24 - 8 * (i % 4)));
    }
}

} // namespace Imamura
