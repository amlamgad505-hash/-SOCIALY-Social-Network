#pragma once
// Self-contained SHA-256, HMAC-SHA256, PBKDF2 and random helpers (no OpenSSL needed on Windows).
#include <cstdint>
#include <cstring>
#include <random>
#include <string>

namespace crypto {

struct Sha256 {
    uint32_t h[8];
    uint64_t len = 0;
    unsigned char buf[64];
    size_t bl = 0;
    static uint32_t rr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    Sha256() { reset(); }
    void reset() {
        static const uint32_t i[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        memcpy(h, i, sizeof h); len = 0; bl = 0;
    }
    void block(const unsigned char* p) {
        static const uint32_t K[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)p[i*4] << 24 | (uint32_t)p[i*4+1] << 16 | (uint32_t)p[i*4+2] << 8 | p[i*4+3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rr(w[i-15],7) ^ rr(w[i-15],18) ^ (w[i-15] >> 3);
            uint32_t s1 = rr(w[i-2],17) ^ rr(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = rr(e,6) ^ rr(e,11) ^ rr(e,25), ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rr(a,2) ^ rr(a,13) ^ rr(a,22), mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    void update(const void* data, size_t n) {
        const unsigned char* p = (const unsigned char*)data;
        len += n;
        while (n) {
            size_t t = 64 - bl; if (t > n) t = n;
            memcpy(buf + bl, p, t); bl += t; p += t; n -= t;
            if (bl == 64) { block(buf); bl = 0; }
        }
    }
    void final(unsigned char out[32]) {
        uint64_t bits = len * 8;
        unsigned char pad = 0x80; update(&pad, 1);
        unsigned char z = 0; while (bl != 56) update(&z, 1);
        unsigned char lb[8]; for (int i = 0; i < 8; i++) lb[i] = (unsigned char)(bits >> (56 - 8 * i));
        update(lb, 8);
        for (int i = 0; i < 8; i++) { out[i*4]=h[i]>>24; out[i*4+1]=h[i]>>16; out[i*4+2]=h[i]>>8; out[i*4+3]=h[i]; }
    }
};

inline void hmac(const std::string& key, const unsigned char* msg, size_t n, unsigned char out[32]) {
    unsigned char k[64] = {0};
    if (key.size() > 64) { Sha256 s; s.update(key.data(), key.size()); s.final(k); }
    else memcpy(k, key.data(), key.size());
    unsigned char ip[64], op[64];
    for (int i = 0; i < 64; i++) { ip[i] = k[i] ^ 0x36; op[i] = k[i] ^ 0x5c; }
    unsigned char inner[32];
    Sha256 a; a.update(ip, 64); a.update(msg, n); a.final(inner);
    Sha256 b; b.update(op, 64); b.update(inner, 32); b.final(out);
}

// PBKDF2-HMAC-SHA256, one 32-byte output block.
inline void pbkdf2(const std::string& pw, const std::string& salt, int iters, unsigned char out[32]) {
    std::string s = salt; s.push_back(0); s.push_back(0); s.push_back(0); s.push_back(1);
    unsigned char u[32], t[32];
    hmac(pw, (const unsigned char*)s.data(), s.size(), u);
    memcpy(t, u, 32);
    for (int i = 1; i < iters; i++) {
        hmac(pw, u, 32, u);
        for (int j = 0; j < 32; j++) t[j] ^= u[j];
    }
    memcpy(out, t, 32);
}

inline std::string toHex(const unsigned char* d, size_t n) {
    static const char* hx = "0123456789abcdef";
    std::string r;
    for (size_t i = 0; i < n; i++) { r.push_back(hx[d[i] >> 4]); r.push_back(hx[d[i] & 15]); }
    return r;
}
inline std::string fromHex(const std::string& h) {
    std::string r;
    for (size_t i = 0; i + 1 < h.size(); i += 2) r.push_back((char)std::stoi(h.substr(i, 2), nullptr, 16));
    return r;
}
inline std::string randomHex(int bytes) {
    std::random_device rd;
    std::string r;
    for (int i = 0; i < bytes; i++) { unsigned char b = (unsigned char)(rd() & 0xff); r += toHex(&b, 1); }
    return r;
}

static const int ITERATIONS = 60000;

inline std::string hashPassword(const std::string& pw) {
    std::string salt = randomHex(16);
    unsigned char out[32];
    pbkdf2(pw, fromHex(salt), ITERATIONS, out);
    return "pbkdf2$" + std::to_string(ITERATIONS) + "$" + salt + "$" + toHex(out, 32);
}

inline bool verifyPassword(const std::string& pw, const std::string& stored) {
    size_t a = stored.find('$'), b = stored.find('$', a + 1), c = stored.find('$', b + 1);
    if (a == std::string::npos || b == std::string::npos || c == std::string::npos) return false;
    int iters = std::atoi(stored.substr(a + 1, b - a - 1).c_str());
    if (iters < 1) return false;
    std::string salt = fromHex(stored.substr(b + 1, c - b - 1));
    std::string want = stored.substr(c + 1);
    unsigned char out[32];
    pbkdf2(pw, salt, iters, out);
    std::string got = toHex(out, 32);
    if (got.size() != want.size()) return false;
    unsigned char diff = 0;                       // constant-time compare
    for (size_t i = 0; i < got.size(); i++) diff |= (unsigned char)(got[i] ^ want[i]);
    return diff == 0;
}

}  // namespace crypto
