#pragma once
#include "common/messages.hpp"
#include "util.hpp"
#include <vector>
struct Itch {                       // hand-made ITCH 5.0 frames for locate 1
  std::vector<uint8_t> b;
  uint8_t* frame(char type, unsigned len, uint64_t t, uint16_t loc = 1) {
    size_t o = b.size(); b.resize(o + 2 + len, 0); fh::st16(&b[o], uint16_t(len));
    uint8_t* m = &b[o + 2]; m[0] = uint8_t(type); fh::st16(m + 1, loc); fh::st48(m + 5, t); return m;
  }
  void add(uint64_t t, uint64_t ref, char side, uint32_t qty, uint32_t ticks) {
    auto m = frame('A', 36, t); fh::st64(m + 11, ref); m[19] = uint8_t(side); fh::st32(m + 20, qty); fh::st32(m + 32, ticks * 100);
  }
  void exec(uint64_t t, uint64_t ref, uint32_t qty) { auto m = frame('E', 31, t); fh::st64(m + 11, ref); fh::st32(m + 19, qty); }
  void del(uint64_t t, uint64_t ref) { auto m = frame('D', 19, t); fh::st64(m + 11, ref); }
};
