// Native C++20 Read-Only GTA 6 ttdb_ui.ttpf (RDS5/ETPF + Zlib + BCPack BC1/BC7 + Gfx10) Extractor.
// Reads official mission artwork directly from the player's own local GTA 6 installation at runtime.
// Zero copyrighted game assets or encryption keys are bundled.
//
// Format & BCPack MDU rANS/BC1/BC7/Gfx10 decoder ported from:
// - bcpack-rs by Ahmet Dedeler (https://github.com/Ahmet-Dedeler/bcpack-rs), MIT OR Apache-2.0
// - Microsoft silicon-rans (https://github.com/microsoft/silicon-rans), MIT License
// - Mission ID catalog from ViceHook (https://github.com/0x000NULL/vicehook), MIT License
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "bcpack_tables.h"
#include "mission_catalog.h"

namespace fs = std::filesystem;

namespace ttdb {

// ---- 1. GTA 6 64-bit MurmurHash3 (seed 0, ASCII lowercased, '\' -> '/') ----
inline uint64_t Rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }

inline uint64_t Fmix64(uint64_t k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    k *= 0xc4ceb9fe1a85ec53ULL;
    k ^= k >> 33;
    return k;
}

inline uint64_t Mm3_64(const std::string& raw) {
    std::string s;
    s.reserve(raw.size());
    for (unsigned char c : raw) {
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        else if (c == '\\') c = '/';
        s.push_back((char)c);
    }
    const uint8_t* data = (const uint8_t*)s.data();
    const size_t len = s.size();
    const size_t nblocks = len / 16;
    const uint64_t c1 = 0x87c37b91114253d5ULL;
    const uint64_t c2 = 0x4cf5ad432745937fULL;
    uint64_t h1 = 0, h2 = 0;

    for (size_t i = 0; i < nblocks; ++i) {
        uint64_t k1 = 0, k2 = 0;
        std::memcpy(&k1, data + i * 16, 8);
        std::memcpy(&k2, data + i * 16 + 8, 8);
        k1 = Rotl64(k1 * c1, 31) * c2;
        h1 ^= k1;
        h1 = Rotl64(h1, 27) + h2;
        h1 = h1 * 5 + 0x52dce729ULL;
        k2 = Rotl64(k2 * c2, 33) * c1;
        h2 ^= k2;
        h2 = Rotl64(h2, 31) + h1;
        h2 = h2 * 5 + 0x38495ab5ULL;
    }

    const uint8_t* tail = data + nblocks * 16;
    uint64_t k1 = 0, k2 = 0;
    switch (len & 15) {
        case 15: k2 ^= (uint64_t)tail[14] << 48; [[fallthrough]];
        case 14: k2 ^= (uint64_t)tail[13] << 40; [[fallthrough]];
        case 13: k2 ^= (uint64_t)tail[12] << 32; [[fallthrough]];
        case 12: k2 ^= (uint64_t)tail[11] << 24; [[fallthrough]];
        case 11: k2 ^= (uint64_t)tail[10] << 16; [[fallthrough]];
        case 10: k2 ^= (uint64_t)tail[9] << 8;   [[fallthrough]];
        case 9:  k2 ^= (uint64_t)tail[8];
                 k2 = Rotl64(k2 * c2, 33) * c1; h2 ^= k2; [[fallthrough]];
        case 8:  k1 ^= (uint64_t)tail[7] << 56; [[fallthrough]];
        case 7:  k1 ^= (uint64_t)tail[6] << 48; [[fallthrough]];
        case 6:  k1 ^= (uint64_t)tail[5] << 40; [[fallthrough]];
        case 5:  k1 ^= (uint64_t)tail[4] << 32; [[fallthrough]];
        case 4:  k1 ^= (uint64_t)tail[3] << 24; [[fallthrough]];
        case 3:  k1 ^= (uint64_t)tail[2] << 16; [[fallthrough]];
        case 2:  k1 ^= (uint64_t)tail[1] << 8;  [[fallthrough]];
        case 1:  k1 ^= (uint64_t)tail[0];
                 k1 = Rotl64(k1 * c1, 31) * c2; h1 ^= k1;
        default: break;
    }
    h1 ^= (uint64_t)len;
    h2 ^= (uint64_t)len;
    h1 += h2;
    h2 += h1;
    h1 = Fmix64(h1);
    h2 = Fmix64(h2);
    return h1 + h2;
}

inline std::string SlugifyTitle(const std::string& raw) {
    std::string out;
    bool prev_u = false;
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out.push_back((char)c);
            prev_u = false;
        } else if (c >= 'A' && c <= 'Z') {
            out.push_back((char)(c - 'A' + 'a'));
            prev_u = false;
        } else if (!prev_u && !out.empty()) {
            out.push_back('_');
            prev_u = true;
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

// ---- 2. Clean-room RFC 1950 / 1951 Zlib Inflate ----
struct ZlibBitReader {
    const uint8_t* p = nullptr;
    size_t len = 0, pos = 0;
    uint32_t bitbuf = 0;
    int bitcnt = 0;

    bool fill(int n) {
        while (bitcnt < n) {
            if (pos >= len) return false;
            bitbuf |= (uint32_t)p[pos++] << bitcnt;
            bitcnt += 8;
        }
        return true;
    }
    uint32_t bits(int n) {
        if (!n) return 0;
        if (!fill(n)) return 0;
        uint32_t v = bitbuf & ((1u << n) - 1u);
        bitbuf >>= n;
        bitcnt -= n;
        return v;
    }
    void align() { bitbuf = 0; bitcnt = 0; }
};

struct ZlibHuff {
    uint16_t count[16]{};
    uint16_t sym[320]{};

    void build(const uint8_t* lens, int n) {
        std::memset(count, 0, sizeof(count));
        for (int i = 0; i < n; ++i) if (lens[i] < 16) count[lens[i]]++;
        count[0] = 0;
        uint16_t offs[16]{};
        for (int i = 1; i < 15; ++i) offs[i + 1] = (uint16_t)(offs[i] + count[i]);
        for (int i = 0; i < n; ++i) {
            if (lens[i] > 0 && lens[i] < 16) {
                uint16_t d = offs[lens[i]]++;
                if (d < 320) sym[d] = (uint16_t)i;
            }
        }
    }
    int decode(ZlibBitReader& br) const {
        int code = 0, first = 0, idx = 0;
        for (int len = 1; len <= 15; ++len) {
            if (!br.fill(1)) return -1;
            code |= (int)(br.bitbuf & 1u);
            br.bitbuf >>= 1;
            br.bitcnt--;
            int c = count[len];
            if (code - c < first) {
                int si = idx + (code - first);
                return (si >= 0 && si < 320) ? (int)sym[si] : -1;
            }
            idx += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return -1;
    }
};

inline bool ZlibInflate(const uint8_t* src, size_t src_len, std::vector<uint8_t>& out, size_t expected) {
    if (src_len < 6) return false;
    uint8_t cmf = src[0], flg = src[1];
    if ((cmf & 0x0F) != 8 || (((uint32_t)cmf * 256u + flg) % 31u) != 0) return false;
    size_t hdr = (flg & 0x20) ? 6 : 2;
    if (hdr >= src_len) return false;
    ZlibBitReader br{src + hdr, src_len - hdr};
    out.clear();
    if (expected <= 32u * 1024u * 1024u) out.reserve(expected);

    static const uint16_t kLB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t  kLE[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t kDB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t  kDE[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const uint8_t  kCO[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};

    bool bfinal = false;
    while (!bfinal) {
        if (!br.fill(3)) return false;
        bfinal = br.bits(1) != 0;
        uint32_t btype = br.bits(2);
        if (btype == 0) {
            br.align();
            if (br.pos + 4 > br.len) return false;
            uint16_t nl = (uint16_t)(br.p[br.pos] | (br.p[br.pos + 1] << 8));
            br.pos += 4;
            if (br.pos + nl > br.len) return false;
            out.insert(out.end(), br.p + br.pos, br.p + br.pos + nl);
            br.pos += nl;
        } else if (btype == 1 || btype == 2) {
            ZlibHuff lit, dist;
            if (btype == 1) {
                uint8_t ll[288], dl[32];
                for (int i = 0; i <= 143; ++i) ll[i] = 8;
                for (int i = 144; i <= 255; ++i) ll[i] = 9;
                for (int i = 256; i <= 279; ++i) ll[i] = 7;
                for (int i = 280; i <= 287; ++i) ll[i] = 8;
                for (int i = 0; i < 32; ++i) dl[i] = 5;
                lit.build(ll, 288);
                dist.build(dl, 32);
            } else {
                int hl = (int)br.bits(5) + 257;
                int hd = (int)br.bits(5) + 1;
                int hc = (int)br.bits(4) + 4;
                if (hc > 19 || hl > 288 || hd > 32) return false;
                uint8_t cl[19]{};
                for (int i = 0; i < hc; ++i) cl[kCO[i]] = (uint8_t)br.bits(3);
                ZlibHuff clh;
                clh.build(cl, 19);
                uint8_t lens[320]{};
                int tot = hl + hd, i = 0;
                while (i < tot) {
                    int s = clh.decode(br);
                    if (s < 0) return false;
                    if (s < 16) lens[i++] = (uint8_t)s;
                    else if (s == 16) {
                        if (i == 0) return false;
                        int r = (int)br.bits(2) + 3;
                        uint8_t v = lens[i - 1];
                        while (r-- && i < tot) lens[i++] = v;
                    } else if (s == 17) {
                        int r = (int)br.bits(3) + 3;
                        while (r-- && i < tot) lens[i++] = 0;
                    } else {
                        int r = (int)br.bits(7) + 11;
                        while (r-- && i < tot) lens[i++] = 0;
                    }
                }
                lit.build(lens, hl);
                dist.build(lens + hl, hd);
            }
            for (;;) {
                int s = lit.decode(br);
                if (s < 0) return false;
                if (s < 256) {
                    out.push_back((uint8_t)s);
                } else if (s == 256) {
                    break;
                } else {
                    int li = s - 257;
                    if (li >= 29) return false;
                    uint32_t ln = kLB[li] + br.bits(kLE[li]);
                    int di = dist.decode(br);
                    if (di < 0 || di >= 30) return false;
                    uint32_t d = kDB[di] + br.bits(kDE[di]);
                    if (d == 0 || d > out.size()) return false;
                    for (uint32_t k = 0; k < ln; ++k) out.push_back(out[out.size() - d]);
                }
                if (expected > 0 && out.size() > expected + 64) return false;
            }
        } else {
            return false;
        }
    }
    return true;
}

// ---- 3. MDU rANS Multi-Lane Decoder (ported from MIT bcpack-rs / Microsoft silicon-rans) ----
constexpr uint32_t kRansL = 1u << 24;
constexpr size_t kFeedWindow = 8;

inline bool IsLegalRansEnd(uint32_t x) {
    return x == kRansL || x == (kRansL >> 8) || x == (kRansL >> 16);
}

inline uint16_t RansInverse(uint8_t eab, uint8_t q, uint16_t cf16) {
    uint32_t cf = cf16;
    const auto& base = ttdb_tables::kBASE_TABLE[eab][q];
    int nseg = (int)eab + 2;
    int seg = 0;
    for (int k = nseg - 1; k > 0; --k) {
        if (cf >= base[k]) { seg = k; break; }
    }
    uint32_t base_x = (seg == 0) ? 0u : (1u << (seg - 1));
    uint32_t dist = (cf - (uint32_t)base[seg] + (uint32_t)ttdb_tables::kRN_TABLE[eab][q][seg]) & 0xFFFFu;
    uint32_t steps = (((dist * ttdb_tables::kRF_TABLE[eab][q][seg]) >> 15) >> ttdb_tables::kRS_TABLE[eab][q][seg]) & 0x1FFu;
    return (uint16_t)((base_x + steps) & 0x1FFu);
}

inline uint32_t RansAdvance(uint8_t eab, uint8_t q, uint32_t x, uint16_t sym) {
    uint32_t s = sym;
    int seg = (s == 0) ? 0 : (32 - __builtin_clz(s));
    uint32_t st = (seg == 0) ? 0u : (1u << (seg - 1));
    uint32_t fa = ttdb_tables::kFREQ_TABLE[eab][q][seg];
    uint32_t cfa = ((uint32_t)ttdb_tables::kBASE_TABLE[eab][q][seg] + fa * (s - st)) & 0xFFFFu;
    uint32_t f, cf;
    if (cfa == 0) {
        f = (fa - 1u) & 0xFFFFu;
        cf = 1u;
    } else {
        f = fa;
        cf = cfa;
    }
    return f * (x >> 16) + (x & 0xFFFFu) - cf;
}

struct RansLanesOut {
    size_t num_lanes = 0;
    size_t target = 0;
    std::vector<uint16_t> symbols;
    const uint16_t* lane(size_t i) const { return symbols.data() + i * target; }
};

inline bool DecodeRansLanes(const uint8_t* data, size_t data_len,
                            const uint8_t* alphabet_bits, size_t num_lanes,
                            size_t target, RansLanesOut& out) {
    if (num_lanes == 0 || num_lanes > 16 || target == 0) return false;
    out.num_lanes = num_lanes;
    out.target = target;
    out.symbols.assign(num_lanes * target, 0);

    enum : uint8_t { IDLE = 0, HDR0 = 1, HDR1 = 2, HDR2 = 3, PROC = 4, DRAIN = 5 };
    struct Lane {
        uint8_t ab = 0, state = IDLE, ib = 0, q = 0, eab = 0;
        bool ib_full = false, sym_full = false, hdr3 = false, flush = false;
        bool done = false, go = true, stall = false;
        uint16_t sym = 0;
        uint32_t target = 0, in_rem = 0, out_rem = 0, p0 = 0, p1 = 0, nsyms = 0, final_state = 0;
        bool need_byte() const {
            if (ib_full) return false;
            if (state == HDR0 || state == HDR1 || state == HDR2) return true;
            return state == PROC && in_rem > 0;
        }
    };

    Lane lanes[16]{};
    for (size_t i = 0; i < num_lanes; ++i) {
        lanes[i].ab = alphabet_bits[i];
        lanes[i].target = (uint32_t)target;
    }

    uint32_t slots = 0, exhausted = 0;
    size_t pos = 0;
    uint64_t cycle = 0, total_syms = 0, last_change = 0;
    uint64_t max_cycles = 64ULL * (num_lanes * target + data_len) + 1000ULL;
    size_t last_pos = SIZE_MAX;
    uint64_t last_syms = UINT64_MAX;
    uint32_t last_ssum = UINT32_MAX;

    while (cycle < max_cycles) {
        // Phase 0: forward update, feed, hand-off
        size_t served = 0;
        for (size_t i = 0; i < num_lanes; ++i) {
            Lane& ln = lanes[i];
            uint32_t bit = 1u << i;
            bool blocked_out = ln.sym_full && ((slots & bit) != 0);
            bool need = ln.need_byte();
            bool valid = false;
            uint8_t byte = 0;
            if (need && !blocked_out && served < kFeedWindow && ((exhausted & bit) == 0)) {
                if (pos < data_len) {
                    valid = true;
                    byte = data[pos++];
                } else {
                    exhausted |= bit;
                }
            }
            ln.stall = (need && !valid) || blocked_out;
            if (ln.stall) continue;

            if (ln.state == PROC || ln.state == DRAIN) {
                ln.p0 = ln.sym_full ? RansAdvance(ln.eab, ln.q, ln.p1, ln.sym) : ln.p1;
            }
            if (valid) {
                ln.ib = byte;
                ln.ib_full = true;
                served++;
            }
            if (ln.sym_full) {
                slots |= bit;
                if (ln.nsyms < target) out.symbols[i * target + ln.nsyms] = ln.sym;
                ln.nsyms++;
                total_syms++;
                ln.sym_full = false;
            }
        }

        // Phase 1: header FSM, renorm, decode
        uint32_t active = 0, ssum = 0;
        bool finished = true;
        for (size_t i = 0; i < num_lanes; ++i) {
            Lane& ln = lanes[i];
            if (!ln.stall) {
                switch (ln.state) {
                    case IDLE:
                        if (ln.go) {
                            ln.go = false;
                            ln.state = HDR0;
                            ln.out_rem = ln.target;
                            ln.p0 = 0;
                            ln.p1 = 0;
                        }
                        break;
                    case HDR0:
                        if (ln.ib_full) {
                            uint8_t b = ln.ib;
                            ln.ib_full = false;
                            ln.in_rem = 0;
                            ln.state = HDR1;
                            ln.q = b & 15u;
                            ln.hdr3 = (b & 0x20u) != 0;
                            ln.flush = (b & 0x10u) != 0;
                            int e = ((int)ln.ab - (int)(b >> 6)) & 15;
                            ln.eab = (e < 10) ? (uint8_t)e : 9u;
                            if (ln.eab > 8) return false;
                        }
                        break;
                    case HDR1:
                        if (ln.ib_full) {
                            ln.ib_full = false;
                            if (ln.hdr3) {
                                ln.in_rem = ln.ib;
                                ln.state = HDR2;
                            } else {
                                ln.in_rem = (uint32_t)ln.ib + 1u;
                                ln.state = PROC;
                            }
                        }
                        break;
                    case HDR2:
                        if (ln.ib_full) {
                            ln.ib_full = false;
                            ln.in_rem = (((uint32_t)ln.ib << 8) | (ln.in_rem & 0xFFu)) + 257u;
                            ln.state = PROC;
                        }
                        break;
                    default: {
                        bool is_proc = (ln.state == PROC);
                        bool will = is_proc && (ln.p0 < kRansL) && (ln.in_rem > 0) && ln.ib_full;
                        uint32_t x = will ? (((ln.p0 & 0xFFFFFFu) << 8) | ln.ib) : ln.p0;
                        bool nsf = (x > kRansL) && (ln.out_rem > 0);
                        if (nsf) {
                            ln.out_rem--;
                            ln.sym = RansInverse(ln.eab, ln.q, (uint16_t)(x & 0xFFFFu));
                        }
                        uint32_t new_out = ln.out_rem;
                        ln.p1 = x;
                        ln.sym_full = nsf;
                        if (is_proc) {
                            if (will) {
                                ln.in_rem--;
                                ln.ib_full = false;
                            }
                            if (ln.in_rem == 0) {
                                if (new_out > 0) {
                                    if (x == kRansL) {
                                        ln.state = HDR0;
                                        if (ln.flush) ln.p1 = 0;
                                    } else {
                                        ln.state = DRAIN;
                                    }
                                } else {
                                    ln.done = true;
                                    ln.state = IDLE;
                                    ln.final_state = nsf ? RansAdvance(ln.eab, ln.q, x, ln.sym) : x;
                                }
                            }
                        } else if (x <= kRansL) {
                            if (ln.flush && !IsLegalRansEnd(x)) return false;
                            if (new_out > 0) {
                                ln.state = HDR0;
                                if (ln.flush) { ln.p0 = 0; ln.p1 = 0; }
                            } else {
                                ln.state = IDLE;
                                ln.done = true;
                                ln.final_state = nsf ? RansAdvance(ln.eab, ln.q, x, ln.sym) : x;
                            }
                        }
                        break;
                    }
                }
            }
            uint32_t bit = 1u << i;
            if (!(ln.done && !ln.sym_full && ((slots & bit) == 0))) active |= bit;
            finished = finished && ln.done && !ln.sym_full;
            ssum += ln.state;
        }

        if (slots != 0 && (slots & active) == active) slots = 0;
        cycle++;

        if (finished) {
            for (size_t i = 0; i < num_lanes; ++i) {
                if (!IsLegalRansEnd(lanes[i].final_state)) return false;
            }
            return true;
        }
        if (pos != last_pos || total_syms != last_syms || ssum != last_ssum) {
            last_pos = pos;
            last_syms = total_syms;
            last_ssum = ssum;
            last_change = cycle;
        } else if (cycle - last_change > 64) {
            return false;
        }
    }
    return false;
}

// ---- 4. BCPack Helpers + BC1 & BC7 Block Rebuilders ----
inline int32_t Unzigzag(uint16_t v) {
    int32_t x = (int32_t)v;
    return (x & 1) ? -((x + 1) >> 1) : (x >> 1);
}

inline uint8_t ResidualU8(uint16_t v, int bits) {
    return (uint8_t)(Unzigzag(v) & ((1 << bits) - 1));
}

inline uint8_t InterleaveNibbles(uint16_t even, uint16_t odd) {
    uint8_t out = 0;
    for (int k = 0; k < 4; ++k) {
        out |= (uint8_t)(((even >> k) & 1u) << (2 * k));
        out |= (uint8_t)(((odd >> k) & 1u) << (2 * k + 1));
    }
    return out;
}

inline std::pair<uint16_t, uint16_t> DeinterleaveByte(uint8_t b) {
    uint16_t even = 0, odd = 0;
    for (int k = 0; k < 4; ++k) {
        even |= (uint16_t)(((b >> (2 * k)) & 1u) << k);
        odd |= (uint16_t)(((b >> (2 * k + 1)) & 1u) << k);
    }
    return {even, odd};
}

inline std::pair<size_t, size_t> BcPackRefs(uint8_t d, uint8_t x) {
    int32_t delta = Unzigzag(d);
    return {(size_t)(((int32_t)x + delta) & 0xFF), (size_t)x};
}

inline uint32_t Bc1CodesToLines(uint32_t w) {
    static const uint32_t kC2L[4] = {0, 3, 1, 2};
    uint32_t acc = 0;
    for (int p = 0; p < 16; ++p) acc |= kC2L[(w >> (2 * p)) & 3u] << (2 * p);
    return acc;
}

inline uint32_t Bc1LinesToCodes(uint32_t l) {
    static const uint32_t kL2C[4] = {0, 2, 3, 1};
    uint32_t acc = 0;
    for (int p = 0; p < 16; ++p) acc |= kL2C[(l >> (2 * p)) & 3u] << (2 * p);
    return acc;
}

inline uint32_t Bc1AddLines(uint32_t a, uint32_t b) {
    uint32_t acc = 0;
    for (int p = 0; p < 16; ++p) {
        acc |= (((a >> (2 * p)) + (b >> (2 * p))) & 3u) << (2 * p);
    }
    return acc;
}

inline bool DecodeBcPackBc1(const uint8_t* chunk, size_t chunk_len, size_t num_blocks, std::vector<uint8_t>& out_blocks) {
    static const uint8_t kAB[12] = {7,7,4,5,4,4,5,4,7,7,7,7};
    static const int kEW[6] = {5,6,5,5,6,5};
    RansLanesOut lanes;
    if (!DecodeRansLanes(chunk, chunk_len, kAB, 12, num_blocks, lanes)) return false;

    // Build quadrant bit masks once
    uint32_t qmasks[4][256]{};
    static const int kQO[4][2] = {{0,0},{2,0},{0,2},{2,2}};
    static const int kGP[4][2] = {{0,0},{1,0},{0,1},{1,1}};
    for (int q = 0; q < 4; ++q) {
        for (int s = 0; s < 256; ++s) {
            uint32_t w = 0;
            for (int k = 0; k < 4; ++k) {
                int x = kQO[q][0] + kGP[k][0], y = kQO[q][1] + kGP[k][1];
                w |= ((uint32_t)ttdb_tables::kBc1QuadCodes[s][k] & 3u) << (2 * (4 * y + x));
            }
            qmasks[q][s] = w;
        }
    }

    const uint16_t* l0 = lanes.lane(0);
    const uint16_t* l1 = lanes.lane(1);
    const uint16_t* res[6] = {lanes.lane(2), lanes.lane(3), lanes.lane(4), lanes.lane(5), lanes.lane(6), lanes.lane(7)};
    const uint16_t* idx[4] = {lanes.lane(8), lanes.lane(9), lanes.lane(10), lanes.lane(11)};

    uint8_t fields[256][6]{};
    uint32_t lines[256]{};
    out_blocks.assign(num_blocks * 8, 0);

    for (size_t i = 0; i < num_blocks; ++i) {
        auto [d, x] = BcPackRefs((uint8_t)l0[i], (uint8_t)l1[i]);
        uint8_t pred[6]{};
        if (d > 0) {
            if (d <= i) {
                std::memcpy(pred, fields[(i - d) & 255], 6);
            } else {
                size_t slot = (size_t)(((ptrdiff_t)i - (ptrdiff_t)d) & 255);
                std::memcpy(pred, ttdb_tables::kBc1Window[slot], 6);
            }
        }
        uint8_t e[6]{};
        for (int k = 0; k < 6; ++k) {
            int m = (1 << kEW[k]) - 1;
            e[k] = (uint8_t)(((int32_t)pred[k] + Unzigzag(res[k][i])) & m);
        }
        std::memcpy(fields[i & 255], e, 6);
        uint16_t c0 = (uint16_t)(((uint16_t)e[0] << 11) | ((uint16_t)e[1] << 5) | e[2]);
        uint16_t c1 = (uint16_t)(((uint16_t)e[3] << 11) | ((uint16_t)e[4] << 5) | e[5]);
        uint32_t qres = qmasks[0][idx[0][i] & 0xFF] | qmasks[1][idx[1][i] & 0xFF] |
                        qmasks[2][idx[2][i] & 0xFF] | qmasks[3][idx[3][i] & 0xFF];
        uint32_t ref_line = 0;
        if (x > 0) {
            if (x <= i) ref_line = lines[(i - x) & 255];
            else {
                size_t slot = (size_t)(((ptrdiff_t)i - (ptrdiff_t)x) & 255);
                ref_line = ttdb_tables::kBc1IndexHistory[slot];
            }
        }
        uint32_t line = Bc1AddLines(Bc1CodesToLines(qres), ref_line);
        lines[i & 255] = line;
        uint32_t w = Bc1LinesToCodes(line);
        uint8_t* o = out_blocks.data() + i * 8;
        std::memcpy(o, &c0, 2);
        std::memcpy(o + 2, &c1, 2);
        std::memcpy(o + 4, &w, 4);
    }
    return true;
}

// BC7 constants shared by pack & pixel decode
inline constexpr uint8_t kBc7Subsets[8] = {3,2,3,2,1,1,1,2};
inline constexpr uint8_t kBc7ChBits[8][4] = {{4,4,4,0},{6,6,6,0},{5,5,5,0},{7,7,7,0},{5,5,5,6},{7,7,7,8},{7,7,7,7},{5,5,5,5}};
inline constexpr uint8_t kBc7IdxBits[8][2] = {{3,0},{3,0},{2,0},{2,0},{3,2},{2,2},{4,0},{2,0}};
inline constexpr uint8_t kBc7PartBits[8] = {4,6,6,6,0,0,0,6};
inline constexpr uint8_t kBc7Anchor2[64] = {15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,2,8,2,2,8,8,15,2,8,2,2,8,8,2,2,15,15,6,8,2,8,15,15,2,8,2,2,2,15,15,6,6,2,6,8,15,15,2,2,15,15,15,15,15,2,2,15};
inline constexpr uint8_t kBc7Anchor3A[64]= {3,3,15,15,8,3,15,15,8,8,6,6,6,5,3,3,3,3,8,15,3,3,6,10,5,8,8,6,8,5,15,15,8,15,3,5,6,10,8,15,15,3,15,5,15,15,15,15,3,15,5,5,5,8,5,10,5,10,8,13,15,12,3,3};
inline constexpr uint8_t kBc7Anchor3B[64]= {15,8,8,3,15,15,3,8,15,15,15,15,15,15,15,8,15,8,15,3,15,8,15,8,3,15,6,10,15,15,10,8,15,3,15,10,10,8,9,10,6,15,8,15,3,6,6,8,15,3,15,15,15,15,15,15,15,15,15,15,3,15,15,8};

inline constexpr uint8_t kBc7Part2[64][16] = {
    {0,0,1,1,0,0,1,1,0,0,1,1,0,0,1,1},{0,0,0,1,0,0,0,1,0,0,0,1,0,0,0,1},{0,1,1,1,0,1,1,1,0,1,1,1,0,1,1,1},{0,0,0,1,0,0,1,1,0,0,1,1,0,1,1,1},
    {0,0,0,0,0,0,0,1,0,0,0,1,0,0,1,1},{0,0,1,1,0,1,1,1,0,1,1,1,1,1,1,1},{0,0,0,1,0,0,1,1,0,1,1,1,1,1,1,1},{0,0,0,0,0,0,0,1,0,0,1,1,0,1,1,1},
    {0,0,0,0,0,0,0,0,0,0,0,1,0,0,1,1},{0,0,1,1,0,1,1,1,1,1,1,1,1,1,1,1},{0,0,0,0,0,0,0,1,0,1,1,1,1,1,1,1},{0,0,0,0,0,0,0,0,0,0,0,1,0,1,1,1},
    {0,0,0,1,0,1,1,1,1,1,1,1,1,1,1,1},{0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1},{0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1},{0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1},
    {0,0,0,0,1,0,0,0,1,1,1,0,1,1,1,1},{0,1,1,1,0,0,0,1,0,0,0,0,0,0,0,0},{0,0,0,0,0,0,0,0,1,0,0,0,1,1,1,0},{0,1,1,1,0,0,1,1,0,0,0,1,0,0,0,0},
    {0,0,1,1,0,0,0,1,0,0,0,0,0,0,0,0},{0,0,0,0,1,0,0,0,1,1,0,0,1,1,1,0},{0,0,0,0,0,0,0,0,1,0,0,0,1,1,0,0},{0,1,1,1,0,0,1,1,0,0,1,1,0,0,0,1},
    {0,0,1,1,0,0,0,1,0,0,0,1,0,0,0,0},{0,0,0,0,1,0,0,0,1,0,0,0,1,1,0,0},{0,1,1,0,0,1,1,0,0,1,1,0,0,1,1,0},{0,0,1,1,0,1,1,0,0,1,1,0,1,1,0,0},
    {0,0,0,1,0,1,1,1,1,1,1,0,1,0,0,0},{0,0,0,0,1,1,1,1,1,1,1,1,0,0,0,0},{0,1,1,1,0,0,0,1,1,0,0,0,1,1,1,0},{0,0,1,1,1,0,0,1,1,0,0,1,1,1,0,0},
    {0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,1},{0,0,0,0,1,1,1,1,0,0,0,0,1,1,1,1},{0,1,0,1,1,0,1,0,0,1,0,1,1,0,1,0},{0,0,1,1,0,0,1,1,1,1,0,0,1,1,0,0},
    {0,0,1,1,1,1,0,0,0,0,1,1,1,1,0,0},{0,1,0,1,0,1,0,1,1,0,1,0,1,0,1,0},{0,1,1,0,1,0,0,1,0,1,1,0,1,0,0,1},{0,1,0,1,1,0,1,0,1,0,1,0,0,1,0,1},
    {0,1,1,1,0,0,1,1,1,1,0,0,1,1,1,0},{0,0,0,1,0,0,1,1,1,1,0,0,1,0,0,0},{0,0,1,1,0,0,1,0,0,1,0,0,1,1,0,0},{0,0,1,1,1,0,1,1,1,1,0,1,1,1,0,0},
    {0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0},{0,0,1,1,1,1,0,0,1,1,0,0,0,0,1,1},{0,1,1,0,0,1,1,0,1,0,0,1,1,0,0,1},{0,0,0,0,0,1,1,0,0,1,1,0,0,0,0,0},
    {0,1,0,0,1,1,1,0,0,1,0,0,0,0,0,0},{0,0,1,0,0,1,1,1,0,0,1,0,0,0,0,0},{0,0,0,0,0,0,1,0,0,1,1,1,0,0,1,0},{0,0,0,0,0,1,0,0,1,1,1,0,0,1,0,0},
    {0,1,1,0,1,1,0,0,1,0,0,1,0,0,1,1},{0,0,1,1,0,1,1,0,1,1,0,0,1,0,0,1},{0,1,1,0,0,0,1,1,1,0,0,1,1,1,0,0},{0,0,1,1,1,0,0,1,1,1,0,0,0,1,1,0},
    {0,1,1,0,1,1,0,0,1,1,0,0,1,0,0,1},{0,1,1,0,0,0,1,1,0,0,1,1,1,0,0,1},{0,1,1,1,1,1,1,0,1,0,0,0,0,0,0,1},{0,0,0,1,1,0,0,0,1,1,1,0,0,1,1,1},
    {0,0,0,0,1,1,1,1,0,0,1,1,0,0,1,1},{0,0,1,1,0,0,1,1,1,1,1,1,0,0,0,0},{0,0,1,0,0,0,1,0,1,1,1,0,1,1,1,0},{0,1,0,0,0,1,0,0,0,1,1,1,0,1,1,1}
};
inline constexpr uint8_t kBc7Part3[64][16] = {
    {0,0,1,1,0,0,1,1,0,2,2,1,2,2,2,2},{0,0,0,1,0,0,1,1,2,2,1,1,2,2,2,1},{0,0,0,0,2,0,0,1,2,2,1,1,2,2,1,1},{0,2,2,2,0,0,2,2,0,0,1,1,0,1,1,1},
    {0,0,0,0,0,0,0,0,1,1,2,2,1,1,2,2},{0,0,1,1,0,0,1,1,0,0,2,2,0,0,2,2},{0,0,2,2,0,0,2,2,1,1,1,1,1,1,1,1},{0,0,1,1,0,0,1,1,2,2,1,1,2,2,1,1},
    {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2},{0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2},{0,0,0,0,1,1,1,1,2,2,2,2,2,2,2,2},{0,0,1,2,0,0,1,2,0,0,1,2,0,0,1,2},
    {0,1,1,2,0,1,1,2,0,1,1,2,0,1,1,2},{0,1,2,2,0,1,2,2,0,1,2,2,0,1,2,2},{0,0,1,1,0,1,1,2,1,1,2,2,1,2,2,2},{0,0,1,1,2,0,0,1,2,2,0,0,2,2,2,0},
    {0,0,0,1,0,0,1,1,0,1,1,2,1,1,2,2},{0,1,1,1,0,0,1,1,2,0,0,1,2,2,0,0},{0,0,0,0,1,1,2,2,1,1,2,2,1,1,2,2},{0,0,2,2,0,0,2,2,0,0,2,2,1,1,1,1},
    {0,1,1,1,0,1,1,1,0,2,2,2,0,2,2,2},{0,0,0,1,0,0,0,1,2,2,2,1,2,2,2,1},{0,0,0,0,0,0,1,1,0,1,2,2,0,1,2,2},{0,0,0,0,1,1,0,0,2,2,1,0,2,2,1,0},
    {0,1,2,2,0,1,2,2,0,0,1,1,0,0,0,0},{0,0,1,2,0,0,1,2,1,1,2,2,2,2,2,2},{0,1,1,0,1,2,2,1,1,2,2,1,0,1,1,0},{0,0,0,0,0,1,1,0,1,2,2,1,1,2,2,1},
    {0,0,2,2,1,1,0,2,1,1,0,2,0,0,2,2},{0,1,1,0,0,1,1,0,2,0,0,2,2,2,2,2},{0,0,1,1,0,1,2,2,0,1,2,2,0,0,1,1},{0,0,0,0,2,0,0,0,2,2,1,1,2,2,2,1},
    {0,0,0,0,0,0,0,2,1,1,2,2,1,2,2,2},{0,2,2,2,0,0,2,2,0,0,1,2,0,0,1,1},{0,0,1,1,0,0,1,2,0,0,2,2,0,2,2,2},{0,1,2,0,0,1,2,0,0,1,2,0,0,1,2,0},
    {0,0,0,0,1,1,1,1,2,2,2,2,0,0,0,0},{0,1,2,0,1,2,0,1,2,0,1,2,0,1,2,0},{0,1,2,0,2,0,1,2,1,2,0,1,0,1,2,0},{0,0,1,1,2,2,0,0,1,1,2,2,0,0,1,1},
    {0,0,1,1,1,1,2,2,2,2,0,0,0,0,1,1},{0,1,0,1,0,1,0,1,2,2,2,2,2,2,2,2},{0,0,0,0,0,0,0,0,2,1,2,1,2,1,2,1},{0,0,2,2,1,1,2,2,0,0,2,2,1,1,2,2},
    {0,0,2,2,0,0,1,1,0,0,2,2,0,0,1,1},{0,2,2,0,1,2,2,1,0,2,2,0,1,2,2,1},{0,1,0,1,2,2,2,2,2,2,2,2,0,1,0,1},{0,0,0,0,2,1,2,1,2,1,2,1,2,1,2,1},
    {0,1,0,1,0,1,0,1,0,1,0,1,2,2,2,2},{0,2,2,2,0,1,1,1,0,2,2,2,0,1,1,1},{0,0,0,2,1,1,1,2,0,0,0,2,1,1,1,2},{0,0,0,0,2,1,1,2,2,1,1,2,2,1,1,2},
    {0,2,2,2,0,1,1,1,0,1,1,1,0,2,2,2},{0,0,0,2,1,1,1,2,1,1,1,2,0,0,0,2},{0,1,1,0,0,1,1,0,0,1,1,0,2,2,2,2},{0,0,0,0,0,0,0,0,2,1,1,2,2,1,1,2},
    {0,1,1,0,0,1,1,0,2,2,2,2,2,2,2,2},{0,0,2,2,0,0,1,1,0,0,1,1,0,0,2,2},{0,0,2,2,1,1,2,2,1,1,2,2,0,0,2,2},{0,0,0,0,0,0,0,0,0,0,0,0,2,1,1,2},
    {0,0,0,2,0,0,0,1,0,0,0,2,0,0,0,1},{0,2,2,2,1,2,2,2,0,2,2,2,1,2,2,2},{0,1,0,1,2,2,2,2,2,2,2,2,2,2,2,2},{0,1,1,1,2,0,1,1,2,2,0,1,2,2,2,0}
};

struct Bc7State {
    uint8_t subsets = 0;
    uint8_t ep[3][8]{};
    uint8_t ix[2][16]{};
};

inline int Bc7EndpointLane(int subsets, int row, int ch) {
    if ((row == 0 || row == 1) && ch == 3 && subsets == 3) return -1;
    if (row == 0) return 2 + ch;
    if (row == 1) return 6 + ch;
    if (row == 2 && ch == 0) return 10;
    if (row == 2 && ch == 1 && subsets == 3) return 5;
    if (row == 2 && ch == 2 && subsets == 3) return 9;
    return -1;
}

inline void PackBc7Block(uint8_t mode, uint8_t part, uint8_t rot, uint8_t isel,
                         const Bc7State& st, uint8_t out[16]) {
    unsigned __int128 v = 0;
    int at = 0;
    auto put = [&](uint32_t val, int n) {
        if (n > 0 && at < 128) v |= (((unsigned __int128)val) & (((unsigned __int128)1 << n) - 1)) << at;
        at += n;
    };
    int subsets = kBc7Subsets[mode];
    bool has_p = (mode == 0 || mode == 1 || mode == 3 || mode == 6 || mode == 7);
    uint8_t prec[4] = {kBc7ChBits[mode][0], kBc7ChBits[mode][1], kBc7ChBits[mode][2], kBc7ChBits[mode][3]};
    if (rot) std::swap(prec[3], prec[rot - 1]);
    else if (has_p) prec[0] += 1;
    int order[4] = {0, 1, 2, 3};
    if (rot) std::swap(order[3], order[rot - 1]);

    put(1u << mode, mode + 1);
    put(part, kBc7PartBits[mode]);
    if (mode == 4 || mode == 5) put(rot, 2);
    if (mode == 4) put(isel, 1);

    auto field = [&](int row, int col, int p) -> uint32_t { return (uint32_t)(st.ep[row][col] >> (8 - p)); };
    for (int ci = 0; ci < 4; ++ci) {
        int ch = order[ci], p = prec[ch];
        if (!p) continue;
        int drop = (ch == 0 && has_p) ? 1 : 0;
        for (int e = 0; e < 2 * subsets; ++e) {
            put(field(e / 2, 2 * ch + (e & 1), p) >> drop, p - drop);
        }
    }
    if (mode == 1) {
        for (int r = 0; r < subsets; ++r) put(field(r, 0, prec[0]) & 1u, 1);
    } else if (has_p) {
        for (int e = 0; e < 2 * subsets; ++e) put(field(e / 2, e & 1, prec[0]) & 1u, 1);
    }

    uint16_t anchors = 1;
    if (subsets == 2) anchors |= (uint16_t)(1u << kBc7Anchor2[part & 63]);
    else if (subsets == 3) anchors |= (uint16_t)((1u << kBc7Anchor3A[part & 63]) | (1u << kBc7Anchor3B[part & 63]));

    auto put_set = [&](int s) {
        int b = kBc7IdxBits[mode][s];
        for (int p = 0; p < 16; ++p) {
            int n = b - ((anchors >> p) & 1);
            put(st.ix[s][p] >> (4 - b), n);
        }
    };
    if (mode == 4) { put_set(1); put_set(0); }
    else if (mode == 5) { put_set(0); put_set(1); }
    else put_set(0);
    std::memcpy(out, &v, 16);
}

inline bool DecodeBcPackBc7(const uint8_t* chunk, size_t chunk_len, size_t num_blocks, std::vector<uint8_t>& out_blocks) {
    static const uint8_t kAB[16] = {3,3,7,7,7,7,7,6,6,4,5,7,7,7,7,4};
    static const int kIdxLanes[2][4] = {{11,12,13,14},{6,7,8,10}};
    RansLanesOut lanes;
    if (!DecodeRansLanes(chunk, chunk_len, kAB, 16, num_blocks * 2, lanes)) return false;

    out_blocks.assign(num_blocks * 16, 0);
    std::vector<Bc7State> hist(256);
    Bc7State zero{};
    const uint16_t* l0 = lanes.lane(0);
    const uint16_t* l1 = lanes.lane(1);
    const uint16_t* l15 = lanes.lane(15);

    auto load_dict = [](size_t k) -> Bc7State {
        Bc7State s{};
        if (k < 255) {
            const auto& d = ttdb_tables::kBc7Dict[k];
            s.subsets = d.subsets;
            std::memcpy(s.ep, d.ep, 24);
            std::memcpy(s.ix, d.ix, 32);
        }
        return s;
    };

    for (size_t i = 0; i < num_blocks; ++i) {
        uint8_t d0 = InterleaveNibbles(l0[2 * i], l0[2 * i + 1]);
        uint8_t x0 = InterleaveNibbles(l1[2 * i], l1[2 * i + 1]);
        auto [er, xr] = BcPackRefs(d0, x0);
        size_t code = ((size_t)(l15[2 * i + 1] & 15u) << 5) | (size_t)(l15[2 * i] & 31u);
        uint16_t ctl = ttdb_tables::kBc7Control[code & 511];
        if ((ctl & 0x8000u) == 0) {
            hist[i & 255] = zero;
            continue;
        }
        uint8_t mode = (uint8_t)(ctl & 7u);
        uint8_t part = (uint8_t)((ctl >> 3) & 63u);
        uint8_t rot  = (uint8_t)((ctl >> 9) & 3u);
        uint8_t isel = (uint8_t)((ctl >> 11) & 1u);

        Bc7State e_dict{}, x_dict{};
        const Bc7State* eref = &zero;
        if (er > 0) {
            if (er <= i) eref = &hist[(i - er) & 255];
            else { e_dict = load_dict(er - i - 1); eref = &e_dict; }
        }
        const Bc7State* xref = &zero;
        if (xr > 0) {
            if (xr <= i) xref = &hist[(i - xr) & 255];
            else { x_dict = load_dict(xr - i - 1); xref = &x_dict; }
        }

        int subsets = kBc7Subsets[mode];
        bool has_p = (mode == 0 || mode == 1 || mode == 3 || mode == 6 || mode == 7);
        uint8_t prec[4] = {kBc7ChBits[mode][0], kBc7ChBits[mode][1], kBc7ChBits[mode][2], kBc7ChBits[mode][3]};
        if (rot) std::swap(prec[3], prec[rot - 1]);
        else if (has_p) prec[0] += 1;

        Bc7State st{};
        st.subsets = (uint8_t)subsets;
        int common = std::min(subsets, (int)eref->subsets);
        for (int ch = 0; ch < 4; ++ch) {
            int p = prec[ch];
            if (!p) continue;
            uint8_t mask = (uint8_t)(0xFFu >> (8 - p));
            for (int row = 0; row < subsets; ++row) {
                int from = (row < common) ? row : 0;
                int ln = Bc7EndpointLane(subsets, row, ch);
                for (int e = 0; e < 2; ++e) {
                    int col = 2 * ch + e;
                    uint8_t res = (ln >= 0) ? ResidualU8(lanes.lane((size_t)ln)[2 * i + e], p) : 0;
                    uint8_t base = (uint8_t)(eref->ep[from][col] >> (8 - p));
                    st.ep[row][col] = (uint8_t)(((base + res) & mask) << (8 - p));
                }
            }
        }
        for (int s = 0; s < 2; ++s) {
            int b = kBc7IdxBits[mode][s];
            if (!b) continue;
            uint8_t mask = (uint8_t)(0xFu >> (4 - b));
            for (int row = 0; row < 4; ++row) {
                const uint16_t* il = lanes.lane((size_t)kIdxLanes[s][row]);
                for (int half = 0; half < 2; ++half) {
                    auto [ev, od] = DeinterleaveByte((uint8_t)il[2 * i + half]);
                    uint16_t pair[2] = {row < 3 ? od : ev, row < 3 ? ev : od};
                    for (int h = 0; h < 2; ++h) {
                        int p = 4 * row + 2 * half + h;
                        uint8_t res = ResidualU8(pair[h], b);
                        uint8_t base = (uint8_t)(xref->ix[s][p] >> (4 - b));
                        st.ix[s][p] = (uint8_t)(((base + res) & mask) << (4 - b));
                    }
                }
            }
        }
        PackBc7Block(mode, part, rot, isel, st, out_blocks.data() + i * 16);
        hist[i & 255] = st;
    }
    return true;
}

// ---- 5. BC1, BC3 & BC7 Block -> BGRA8 Pixel Decoders ----
inline void DecodeBc1Block(const uint8_t* b, uint8_t px[16][4], bool force_opaque = false) {
    uint16_t c0 = 0, c1 = 0;
    uint32_t idx = 0;
    std::memcpy(&c0, b, 2);
    std::memcpy(&c1, b + 2, 2);
    std::memcpy(&idx, b + 4, 4);
    auto c565 = [](uint16_t c, uint8_t out[4]) {
        uint32_t r = (c >> 11) & 31u, g = (c >> 5) & 63u, bl = c & 31u;
        out[0] = (uint8_t)((r << 3) | (r >> 2));
        out[1] = (uint8_t)((g << 2) | (g >> 4));
        out[2] = (uint8_t)((bl << 3) | (bl >> 2));
        out[3] = 255;
    };
    uint8_t pal[4][4]{};
    c565(c0, pal[0]);
    c565(c1, pal[1]);
    bool four = (c0 > c1) || force_opaque;
    for (int k = 0; k < 3; ++k) {
        if (four) {
            pal[2][k] = (uint8_t)((2u * pal[0][k] + pal[1][k] + 1u) / 3u);
            pal[3][k] = (uint8_t)((pal[0][k] + 2u * pal[1][k] + 1u) / 3u);
        } else {
            pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2u);
            pal[3][k] = 0;
        }
    }
    pal[2][3] = 255;
    pal[3][3] = four ? 255 : 0;
    for (int p = 0; p < 16; ++p) {
        const uint8_t* c = pal[(idx >> (2 * p)) & 3u];
        px[p][0] = c[0]; px[p][1] = c[1]; px[p][2] = c[2]; px[p][3] = c[3];
    }
}

inline void DecodeBc3Block(const uint8_t* b, uint8_t px[16][4]) {
    uint8_t a0 = b[0], a1 = b[1];
    uint8_t ap[8]{};
    ap[0] = a0; ap[1] = a1;
    if (a0 > a1) {
        for (int i = 2; i < 8; ++i) ap[i] = (uint8_t)(((8 - i) * (int)a0 + (i - 1) * (int)a1) / 7);
    } else {
        for (int i = 2; i < 6; ++i) ap[i] = (uint8_t)(((6 - i) * (int)a0 + (i - 1) * (int)a1) / 5);
        ap[6] = 0; ap[7] = 255;
    }
    uint64_t av = 0;
    std::memcpy(&av, b, 8);
    av >>= 16;
    DecodeBc1Block(b + 8, px, true);
    for (int p = 0; p < 16; ++p) {
        px[p][3] = ap[av & 7u];
        av >>= 3;
    }
}

inline void DecodeBc7Block(const uint8_t* blk, uint8_t px[16][4]) {
    static const uint32_t kW2[4] = {0,21,43,64};
    static const uint32_t kW3[8] = {0,9,18,27,37,46,55,64};
    static const uint32_t kW4[16]= {0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64};

    std::memset(px, 0, 64);
    unsigned __int128 v = 0;
    std::memcpy(&v, blk, 16);
    uint8_t lo = (uint8_t)v;
    if (!lo) return;
    int mode = __builtin_ctz((unsigned)lo);
    if (mode > 7) return;
    int at = mode + 1;
    auto take = [&](int n) -> uint32_t {
        if (!n) return 0;
        uint32_t x = (uint32_t)((v >> at) & (((unsigned __int128)1 << n) - 1));
        at += n;
        return x;
    };
    int part = (int)take(kBc7PartBits[mode]);
    int rot  = (mode == 4 || mode == 5) ? (int)take(2) : 0;
    int isel = (mode == 4) ? (int)take(1) : 0;
    int subsets = kBc7Subsets[mode];
    bool has_p = (mode == 0 || mode == 1 || mode == 3 || mode == 6 || mode == 7);
    uint8_t prec[4] = {kBc7ChBits[mode][0], kBc7ChBits[mode][1], kBc7ChBits[mode][2], kBc7ChBits[mode][3]};
    if (rot) std::swap(prec[3], prec[rot - 1]);
    else if (has_p) prec[0] += 1;
    int order[4] = {0, 1, 2, 3};
    if (rot) std::swap(order[3], order[rot - 1]);

    uint32_t raw[3][8]{};
    for (int ci = 0; ci < 4; ++ci) {
        int ch = order[ci], p = prec[ch];
        if (!p) continue;
        int drop = (ch == 0 && has_p) ? 1 : 0;
        for (int e = 0; e < 2 * subsets; ++e) raw[e / 2][2 * ch + (e & 1)] = take(p - drop) << drop;
    }
    if (mode == 1) {
        for (int r = 0; r < subsets; ++r) { uint32_t b = take(1); raw[r][0] |= b; raw[r][1] |= b; }
    } else if (has_p) {
        for (int e = 0; e < 2 * subsets; ++e) raw[e / 2][e & 1] |= take(1);
    }
    uint8_t ep[3][8]{};
    for (int r = 0; r < subsets; ++r)
        for (int c = 0; c < 8; ++c)
            if (prec[c / 2]) ep[r][c] = (uint8_t)(raw[r][c] << (8 - prec[c / 2]));

    uint16_t anc = 1;
    if (subsets == 2) anc |= (uint16_t)(1u << kBc7Anchor2[part & 63]);
    else if (subsets == 3) anc |= (uint16_t)((1u << kBc7Anchor3A[part & 63]) | (1u << kBc7Anchor3B[part & 63]));

    uint8_t ix[2][16]{};
    auto rset = [&](int s) {
        int b = kBc7IdxBits[mode][s];
        for (int p = 0; p < 16; ++p) {
            int n = b - ((anc >> p) & 1);
            ix[s][p] = (uint8_t)(take(n) << (4 - b));
        }
    };
    if (mode == 4) { rset(1); rset(0); }
    else if (mode == 5) { rset(0); rset(1); }
    else rset(0);

    auto rep = [](uint8_t top, int p) -> uint8_t { return p >= 8 ? top : (uint8_t)(top | (top >> p)); };
    uint8_t e8[3][4][2]{};
    for (int r = 0; r < subsets; ++r) {
        for (int ch = 0; ch < 4; ++ch) {
            for (int k = 0; k < 2; ++k) {
                uint8_t rw = ep[r][2 * ch + k];
                if (!has_p) {
                    int p = prec[ch];
                    e8[r][ch][k] = (p == 0) ? 255 : rep(rw, p);
                } else if (ch == 0) {
                    e8[r][ch][k] = rep(rw, prec[0]);
                } else {
                    int base = prec[ch];
                    if (base == 0) e8[r][ch][k] = 255;
                    else {
                        uint8_t pb = (ep[r][k] >> (8 - prec[0])) & 1;
                        uint8_t full = (uint8_t)((((rw >> (8 - base)) << 1) | pb) << (8 - base - 1));
                        e8[r][ch][k] = rep(full, base + 1);
                    }
                }
            }
        }
    }
    int cs = (mode == 4) ? (isel ? 0 : 1) : 0;
    int as = (mode == 4) ? (isel ? 1 : 0) : 1;
    static const int kSc[4] = {3, 0, 1, 2};
    int sc = kSc[rot & 3];
    for (int p = 0; p < 16; ++p) {
        int sub = (subsets == 3) ? kBc7Part3[part & 63][p] : (subsets == 2 ? kBc7Part2[part & 63][p] : 0);
        for (int ch = 0; ch < 4; ++ch) {
            int s = (kBc7IdxBits[mode][1] == 0) ? 0 : (ch == sc ? as : cs);
            int b = kBc7IdxBits[mode][s];
            const uint32_t* wt = (b == 2) ? kW2 : (b == 3 ? kW3 : kW4);
            uint32_t w = wt[(ix[s][p] >> (4 - b)) & ((1 << b) - 1)];
            px[p][ch] = (uint8_t)((e8[sub][ch][0] * (64 - w) + e8[sub][ch][1] * w + 32) >> 6);
        }
    }
}

// ---- 6. Read-Only Indexed RDS5/ETPF Store & Mission Artwork Extractor ----
struct Rds5Chunk {
    uint64_t foff = 0, flen = 0, pad = 0, vstart = 0, vlen = 0;
    uint8_t codec = 0;
};

struct EtpfTex {
    uint64_t hash = 0, vstart = 0;
    uint32_t w = 0, h = 0, mips = 1, non_tail = 0, dim = 1, dxgi = 0, arr = 1, tm = 0;
};

inline uint32_t ReadU32LE(const uint8_t* p, size_t o) {
    uint32_t v = 0;
    std::memcpy(&v, p + o, 4);
    return v;
}

inline bool SaveBgraAsJpg(const fs::path& dst, const uint8_t* bgra, int w, int h, ULONG quality = 92) {
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppARGB, (BYTE*)bgra);
    if (bmp.GetLastStatus() != Gdiplus::Ok) return false;
    UINT num = 0, sz = 0;
    Gdiplus::GetImageEncodersSize(&num, &sz);
    if (!sz) return false;
    std::vector<uint8_t> buf(sz);
    auto* enc = (Gdiplus::ImageCodecInfo*)buf.data();
    if (Gdiplus::GetImageEncoders(num, sz, enc) != Gdiplus::Ok) return false;
    CLSID clsid{};
    bool found = false;
    for (UINT i = 0; i < num; ++i) {
        if (enc[i].MimeType && wcscmp(enc[i].MimeType, L"image/jpeg") == 0) {
            clsid = enc[i].Clsid;
            found = true;
            break;
        }
    }
    if (!found) return false;
    Gdiplus::EncoderParameters ep{};
    ep.Count = 1;
    ep.Parameter[0].Guid = Gdiplus::EncoderQuality;
    ep.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
    ep.Parameter[0].NumberOfValues = 1;
    ep.Parameter[0].Value = &quality;
    fs::path tmp = dst;
    tmp += ".tmp";
    if (bmp.Save(tmp.wstring().c_str(), &clsid, &ep) != Gdiplus::Ok) {
        fs::remove(tmp, ec);
        return false;
    }
    fs::rename(tmp, dst, ec);
    if (ec) {
        fs::copy_file(tmp, dst, fs::copy_options::overwrite_existing, ec);
        fs::remove(tmp, ec);
    }
    return fs::is_regular_file(dst, ec);
}

inline fs::path ResolveTtdbPathFromGameDir(const fs::path& base) {
    std::error_code ec;
    if (base.empty()) return {};
    if (fs::is_regular_file(base, ec) && base.filename() == "ttdb_ui.ttpf") return base;
    fs::path cands[] = {
        base / "data" / "ttdb" / "ui" / "ttdb_ui.ttpf",
        base / "game" / "data" / "ttdb" / "ui" / "ttdb_ui.ttpf",
        base / "ttdb" / "ui" / "ttdb_ui.ttpf",
        base / "ui" / "ttdb_ui.ttpf",
        base / "ttdb_ui.ttpf",
    };
    for (const auto& c : cands) {
        if (fs::is_regular_file(c, ec)) return c;
    }
    return {};
}

inline std::string ReadSmallTextFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return "";
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s;
}

// Best-effort read-only discovery of GTA 6's local data/ttdb/ui/ttdb_ui.ttpf
inline fs::path DiscoverTtdbUiPath(const fs::path& custom_game_dir = {}, const fs::path& runner_dir = {}) {
    if (fs::path p = ResolveTtdbPathFromGameDir(custom_game_dir); !p.empty()) return p;

    // 1. Check LarpMoreBetter lmb.toml next to runner_dir or runner_dir/..
    auto try_extract_paths_from_text = [](const std::string& txt) -> fs::path {
        size_t pos = 0;
        while ((pos = txt.find(":\\", pos)) != std::string::npos || (pos = txt.find(":/", pos)) != std::string::npos) {
            if (pos == 0) { ++pos; continue; }
            size_t start = pos - 1;
            if (!((txt[start] >= 'A' && txt[start] <= 'Z') || (txt[start] >= 'a' && txt[start] <= 'z'))) { ++pos; continue; }
            size_t end = pos + 2;
            while (end < txt.size() && txt[end] != '"' && txt[end] != '\'' && txt[end] != '\r' && txt[end] != '\n') ++end;
            std::string raw = txt.substr(start, end - start);
            // Unescape JSON \\ -> \ if needed
            std::string clean;
            for (size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') { clean.push_back('\\'); ++i; }
                else clean.push_back(raw[i]);
            }
            fs::path cand = ResolveTtdbPathFromGameDir(fs::path(clean));
            if (!cand.empty()) return cand;
            pos = end;
        }
        return {};
    };

    if (!runner_dir.empty()) {
        for (const fs::path& cfg : {runner_dir / "lmb.toml", runner_dir.parent_path() / "lmb.toml", runner_dir / "vodka.toml"}) {
            std::error_code ec;
            if (fs::is_regular_file(cfg, ec)) {
                if (fs::path hit = try_extract_paths_from_text(ReadSmallTextFile(cfg)); !hit.empty()) return hit;
            }
        }
        if (fs::path p = ResolveTtdbPathFromGameDir(runner_dir); !p.empty()) return p;
        if (fs::path p = ResolveTtdbPathFromGameDir(runner_dir.parent_path()); !p.empty()) return p;
    }

    // 2. Check VODKA launcher-config.json (pure read-only!)
    wchar_t appdata[1024]{};
    if (ExpandEnvironmentStringsW(L"%APPDATA%", appdata, 1024) > 0) {
        fs::path vcfg = fs::path(appdata) / "app.skuza.vodka" / "launcher-config.json";
        std::error_code ec;
        if (fs::is_regular_file(vcfg, ec)) {
            if (fs::path hit = try_extract_paths_from_text(ReadSmallTextFile(vcfg)); !hit.empty()) return hit;
        }
    }

    // 3. Common Windows drive roots
    const char* drives[] = {"C:", "D:", "E:", "F:", "G:"};
    const char* subdirs[] = {
        "Grand Theft Auto VI",
        "GTA VI",
        "GTA6",
        "Games\\Grand Theft Auto VI",
        "Games\\GTA6",
        "Program Files\\Grand Theft Auto VI"
    };
    for (const char* d : drives) {
        for (const char* sd : subdirs) {
            if (fs::path p = ResolveTtdbPathFromGameDir(fs::path(d) / sd); !p.empty()) return p;
        }
    }
    return {};
}

class TtdbExtractor {
public:
    void Configure(const fs::path& custom_game_dir, const fs::path& runner_dir) {
        std::lock_guard<std::mutex> lk(mtx_);
        fs::path discovered = DiscoverTtdbUiPath(custom_game_dir, runner_dir);
        if (discovered != ttpf_path_) {
            ttpf_path_ = discovered;
            loaded_ = false;
            chunks_.clear();
            textures_.clear();
            attempted_slugs_.clear();
        }
    }

    bool IsAvailable() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return !ttpf_path_.empty();
    }

    fs::path TtpfPath() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return ttpf_path_;
    }

    // Looks up & caches official GTA 6 mission artwork to mission_art/official_<slug>.jpg.
    // Returns cached path on success, or empty path if unavailable / not found.
    fs::path EnsureMissionArtwork(const std::string& mission_title, const fs::path& mission_art_dir) {
        std::string slug = SlugifyTitle(mission_title);
        if (slug.empty()) return {};

        fs::path cached = mission_art_dir / ("official_" + slug + ".jpg");
        std::error_code ec;
        if (fs::is_regular_file(cached, ec) && fs::file_size(cached, ec) >= 8192) {
            return cached;
        }

        std::lock_guard<std::mutex> lk(mtx_);
        if (ttpf_path_.empty()) return {};
        if (attempted_slugs_.count(slug)) return {};
        attempted_slugs_.insert(slug);

        if (!loaded_ && !LoadIndexLocked()) return {};

        uint64_t hash = ResolveMissionHashLocked(slug);
        if (hash == 0) return {};

        if (ExtractTextureToJpgLocked(hash, cached)) {
            return cached;
        }
        return {};
    }

    // Direct decode by 64-bit ETPF hash (useful for unit tests & diagnostics).
    bool ExtractHashToJpg(uint64_t etpf_hash, const fs::path& dst_jpg) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (ttpf_path_.empty()) return false;
        if (!loaded_ && !LoadIndexLocked()) return false;
        return ExtractTextureToJpgLocked(etpf_hash, dst_jpg);
    }

private:
    mutable std::mutex mtx_;
    fs::path ttpf_path_;
    bool loaded_ = false;
    std::vector<Rds5Chunk> chunks_;
    std::unordered_map<uint64_t, EtpfTex> textures_;
    std::unordered_set<std::string> attempted_slugs_;

    bool LoadIndexLocked() {
        loaded_ = true;
        chunks_.clear();
        textures_.clear();
        std::ifstream f(ttpf_path_, std::ios::binary);
        if (!f) return false;
        f.seekg(0, std::ios::end);
        uint64_t flen = (uint64_t)f.tellg();
        f.seekg(0, std::ios::beg);
        if (flen < 0x30) return false;

        uint8_t hdr[24]{};
        if (!f.read((char*)hdr, 24)) return false;
        if (std::memcmp(hdr, "RDS5", 4) != 0) return false;
        uint32_t n = ReadU32LE(hdr, 4);
        uint64_t etpf_off = (uint64_t)ReadU32LE(hdr, 16) << 8;
        if (n < 2 || etpf_off == 0 || etpf_off + 16 > flen) return false;
        if (24ULL + (uint64_t)n * 8ULL > etpf_off) {
            if (n < 3 || 24ULL + (uint64_t)n * 8ULL - 8ULL != etpf_off) return false;
            n--;
        }
        std::vector<uint8_t> tbl((size_t)n * 8);
        if (!f.read((char*)tbl.data(), (std::streamsize)tbl.size())) return false;
        if (n >= 3 && ReadU32LE(tbl.data(), (n - 1) * 8) == 0 && ReadU32LE(tbl.data(), (n - 1) * 8 + 4) == 0) {
            n--;
        }
        chunks_.reserve(n - 1);
        for (uint32_t i = 0; i + 1 < n; ++i) {
            uint32_t a = ReadU32LE(tbl.data(), i * 8), b = ReadU32LE(tbl.data(), i * 8 + 4);
            uint32_t a2 = ReadU32LE(tbl.data(), (i + 1) * 8), b2 = ReadU32LE(tbl.data(), (i + 1) * 8 + 4);
            uint64_t foff = (uint64_t)(a & 0x3FFFFFFu) << 8;
            uint64_t fend = (uint64_t)(a2 & 0x3FFFFFFu) << 8;
            uint64_t vs = (((uint64_t)(a >> 30)) | ((uint64_t)(b & 0xFFFFFu) << 2)) << 12;
            uint64_t ve = (((uint64_t)(a2 >> 30)) | ((uint64_t)(b2 & 0xFFFFFu) << 2)) << 12;
            uint64_t pad = b >> 20;
            if (fend < foff || ve < vs || fend > flen || pad > fend - foff) return false;
            chunks_.push_back({foff, fend - foff, pad, vs, ve - vs, (uint8_t)((a >> 24) & 0x3C)});
        }

        f.seekg((std::streamoff)etpf_off);
        uint8_t eh[16]{};
        if (!f.read((char*)eh, 16) || std::memcmp(eh, "ETPF", 4) != 0) return false;
        uint32_t tc = ReadU32LE(eh, 8);
        if (tc == 0 || etpf_off + 16ULL + (uint64_t)tc * 24ULL > flen) return false;
        std::vector<uint8_t> ed((size_t)tc * 24);
        if (!f.read((char*)ed.data(), (std::streamsize)ed.size())) return false;

        textures_.reserve(tc);
        for (uint32_t i = 0; i < tc; ++i) {
            uint32_t d0 = ReadU32LE(ed.data(), i * 16);
            uint32_t d1 = ReadU32LE(ed.data(), i * 16 + 4);
            uint32_t d2 = ReadU32LE(ed.data(), i * 16 + 8);
            uint64_t h = 0;
            std::memcpy(&h, ed.data() + (size_t)tc * 16 + (size_t)i * 8, 8);
            if (h == 0) continue;
            EtpfTex t;
            t.hash = h;
            t.w = (d0 & 0x3FFFu) + 1u;
            t.h = ((d0 >> 14) & 0x3FFFu) + 1u;
            t.mips = std::max(1u, (d0 >> 28) + (d1 & 7u));
            t.non_tail = d1 & 7u;
            t.dim = (d1 >> 21) & 3u;
            t.dxgi = (d1 & 0x3FFu) >> 3;
            t.arr = ((d1 >> 10) & 0x7FFu) + 1u;
            t.tm = (d1 >> 24) & 0xFu;
            t.vstart = ((uint64_t)(d2 & 0x1FFFFFu)) << 12;
            textures_[h] = t;
        }
        return !textures_.empty();
    }

    uint64_t ResolveMissionHashLocked(const std::string& slug) const {
        for (const auto& entry : ttdb_tables::kMissionArtKeys) {
            if (slug == entry.slug && textures_.count(entry.etpf_hash)) {
                return entry.etpf_hash;
            }
        }
        // Dynamic fallback for uncataloged missions or raw mission IDs
        const char* prefixes[] = {
            "grid_sml_l_ch1_", "grid_sml_l_ch2_", "grid_sml_l_ch3_",
            "grid_sml_l_ch4_", "grid_sml_l_ch5_", "grid_sml_l_"
        };
        for (const char* pre : prefixes) {
            uint64_t h = Mm3_64(std::string(pre) + slug);
            if (textures_.count(h)) return h;
        }
        return 0;
    }

    bool ExtractTextureToJpgLocked(uint64_t hash, const fs::path& dst_jpg) const {
        auto it = textures_.find(hash);
        if (it == textures_.end()) return false;
        const EtpfTex& t = it->second;
        if (t.dim != 1 || t.arr != 1 || t.tm > 3 || t.w == 0 || t.h == 0 || t.w > 4096 || t.h > 4096) {
            return false;
        }

        // Determine block mode & bytes per block from DXGI format
        int elem = 0;       // 8 for BC1, 16 for BC3/BC7
        int fmt_kind = 0;   // 1 = BC1, 3 = BC3, 7 = BC7
        if (t.dxgi >= 70 && t.dxgi <= 72)      { elem = 8;  fmt_kind = 1; }
        else if (t.dxgi >= 76 && t.dxgi <= 78) { elem = 16; fmt_kind = 3; }
        else if (t.dxgi >= 97 && t.dxgi <= 99) { elem = 16; fmt_kind = 7; }
        else return false;

        // Compute Gfx10 mip 0 layout (ported from MIT bcpack-rs ttpf.rs)
        const char* pat = (elem == 8)
                              ? (t.tm == 0 ? "xyxxyyxyxyxyx" : "xyyxxyxyx")
                              : (t.tm == 0 ? "xyxyyxyxyxyx"  : "yyxxyxyx");
        int plen = (int)std::strlen(pat);
        int xs = 0;
        for (int k = 0; k < plen; ++k) if (pat[k] == 'x') xs++;
        uint32_t bw = 1u << xs, bh = 1u << (plen - xs);
        uint64_t tile_bytes = (uint64_t)bw * bh * (uint64_t)elem;
        uint32_t max_tail = (t.tm == 0) ? 12u : 8u;

        uint32_t tail = t.mips;
        for (uint32_t m = t.non_tail; m < t.mips; ++m) {
            uint32_t ew = (std::max(1u, t.w >> m) + 3u) / 4u;
            uint32_t eh = (std::max(1u, t.h >> m) + 3u) / 4u;
            if (ew <= bw / 2 && eh <= bh && t.mips - m <= max_tail) { tail = m; break; }
        }
        uint64_t m0_off = 0, m0_len = 0;
        uint32_t pwb = 0, phb = 0, ox = 0, oy = 0;
        if (tail == 0) {
            uint32_t slot = max_tail - 1u;
            uint32_t at = (slot > 6) ? (16u << slot) : (slot << 8);
            uint32_t morton = at >> 8;
            uint32_t mx = 0, my = 0;
            for (int bit = 0; bit < 8; ++bit) {
                my |= ((morton >> (2 * bit)) & 1u) << bit;
                mx |= ((morton >> (2 * bit + 1)) & 1u) << bit;
            }
            ox = mx * (64u / (uint32_t)elem);
            oy = my * 4u;
            m0_off = 0;
            m0_len = tile_bytes;
            pwb = bw;
            phb = bh;
        } else {
            uint64_t pos = (tail < t.mips) ? tile_bytes : 0;
            for (int m = (int)tail - 1; m >= 0; --m) {
                uint32_t ew = (std::max(1u, t.w >> m) + 3u) / 4u;
                uint32_t eh = (std::max(1u, t.h >> m) + 3u) / 4u;
                uint32_t nx = (ew + bw - 1u) / bw;
                uint32_t ny = (eh + bh - 1u) / bh;
                uint64_t ln = (uint64_t)nx * ny * tile_bytes;
                if (m == 0) {
                    m0_off = pos;
                    m0_len = ln;
                    pwb = nx * bw;
                    phb = ny * bh;
                }
                pos += ln;
            }
        }
        if (m0_len == 0 || m0_len != (uint64_t)pwb * phb * (uint64_t)elem) return false;

        // Read & decompress chunks covering [t.vstart + m0_off, t.vstart + m0_off + m0_len)
        std::ifstream f(ttpf_path_, std::ios::binary);
        if (!f) return false;
        uint64_t va = t.vstart + m0_off, vb = va + m0_len, cur = va;
        std::vector<uint8_t> gfx;
        gfx.reserve((size_t)m0_len);

        while (cur < vb) {
            auto cit = std::upper_bound(chunks_.begin(), chunks_.end(), cur,
                                        [](uint64_t v, const Rds5Chunk& c) { return v < c.vstart; });
            if (cit == chunks_.begin()) return false;
            --cit;
            if (cit->vlen == 0 || cur >= cit->vstart + cit->vlen) return false;

            std::vector<uint8_t> unpacked;
            if (cit->codec == 0x00) {
                if (cit->flen - cit->pad != cit->vlen) return false;
                unpacked.resize((size_t)cit->vlen);
                f.seekg((std::streamoff)cit->foff);
                if (!f.read((char*)unpacked.data(), (std::streamsize)unpacked.size())) return false;
            } else if (cit->codec == 0x20) {
                std::vector<uint8_t> raw((size_t)(cit->flen - cit->pad));
                f.seekg((std::streamoff)cit->foff);
                if (!f.read((char*)raw.data(), (std::streamsize)raw.size())) return false;
                if (!ZlibInflate(raw.data(), raw.size(), unpacked, (size_t)cit->vlen)) return false;
            } else if (cit->codec == 0x04 && fmt_kind == 1) {
                // BCPack BC1 (pass full padded chunk as bcpack-rs does)
                std::vector<uint8_t> raw((size_t)cit->flen);
                f.seekg((std::streamoff)cit->foff);
                if (!f.read((char*)raw.data(), (std::streamsize)raw.size())) return false;
                if (cit->vlen % 8 != 0) return false;
                if (!DecodeBcPackBc1(raw.data(), raw.size(), (size_t)(cit->vlen / 8), unpacked)) return false;
            } else if (cit->codec == 0x1C && fmt_kind == 7) {
                // BCPack BC7
                std::vector<uint8_t> raw((size_t)cit->flen);
                f.seekg((std::streamoff)cit->foff);
                if (!f.read((char*)raw.data(), (std::streamsize)raw.size())) return false;
                if (cit->vlen % 16 != 0) return false;
                if (!DecodeBcPackBc7(raw.data(), raw.size(), (size_t)(cit->vlen / 16), unpacked)) return false;
            } else {
                return false;
            }

            uint64_t end = std::min(vb, cit->vstart + cit->vlen);
            size_t f0 = (size_t)(cur - cit->vstart);
            size_t f1 = (size_t)(end - cit->vstart);
            if (f1 > unpacked.size()) return false;
            gfx.insert(gfx.end(), unpacked.begin() + (ptrdiff_t)f0, unpacked.begin() + (ptrdiff_t)f1);
            cur = end;
        }
        if (gfx.size() != m0_len) return false;

        // Detile Gfx10 blocks into linear row-major order
        size_t nb = gfx.size() / (size_t)elem;
        int bits = 0;
        while ((size_t)(1ULL << (bits + 1)) <= nb) bits++;
        int tl = std::min(plen, bits);
        std::vector<uint32_t> lx(1u << tl), ly(1u << tl);
        int txs = 0;
        for (int k = 0; k < tl; ++k) if (pat[k] == 'x') txs++;
        uint32_t tw = 1u << txs, th = 1u << (tl - txs);
        for (uint32_t j = 0; j < (1u << tl); ++j) {
            uint32_t x = 0, y = 0, xi = 0, yi = 0;
            for (int b = 0; b < tl; ++b) {
                uint32_t bit = (j >> b) & 1u;
                if (pat[b] == 'x') x |= bit << xi++;
                else y |= bit << yi++;
            }
            lx[j] = x;
            ly[j] = y;
        }
        uint32_t tpr = std::max(1u, (pwb + tw - 1u) / tw);
        uint32_t mask = (1u << tl) - 1u;
        std::vector<uint8_t> lin((size_t)pwb * phb * (size_t)elem, 0);
        for (size_t k = 0; k < nb; ++k) {
            size_t ti = k >> tl;
            size_t x = (ti % tpr) * tw + lx[k & mask];
            size_t y = (ti / tpr) * th + ly[k & mask];
            if (x < pwb && y < phb) {
                std::memcpy(lin.data() + (y * pwb + x) * (size_t)elem, gfx.data() + k * (size_t)elem, (size_t)elem);
            }
        }

        // Decode cropped mip blocks -> BGRA8
        uint32_t out_bw = (t.w + 3u) / 4u, out_bh = (t.h + 3u) / 4u;
        if (ox + out_bw > pwb || oy + out_bh > phb) return false;
        std::vector<uint8_t> bgra((size_t)t.w * t.h * 4, 255);
        for (uint32_t by = 0; by < out_bh; ++by) {
            for (uint32_t bx = 0; bx < out_bw; ++bx) {
                const uint8_t* blk = lin.data() + ((size_t)(oy + by) * pwb + (ox + bx)) * (size_t)elem;
                uint8_t px[16][4];
                if (fmt_kind == 1) DecodeBc1Block(blk, px, false);
                else if (fmt_kind == 3) DecodeBc3Block(blk, px);
                else DecodeBc7Block(blk, px);

                for (int p = 0; p < 16; ++p) {
                    uint32_t gx = bx * 4u + (uint32_t)(p & 3);
                    uint32_t gy = by * 4u + (uint32_t)(p >> 2);
                    if (gx < t.w && gy < t.h) {
                        uint8_t* dst = bgra.data() + ((size_t)gy * t.w + gx) * 4;
                        dst[0] = px[p][2];  // B
                        dst[1] = px[p][1];  // G
                        dst[2] = px[p][0];  // R
                        dst[3] = 255;       // Opaque mission still
                    }
                }
            }
        }
        return SaveBgraAsJpg(dst_jpg, bgra.data(), (int)t.w, (int)t.h, 92);
    }
};

}  // namespace ttdb
