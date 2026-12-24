// Checks the adapter + book against (1) your order book's own decoder and (2) your handler's BookBuilder.
#include "common/cli.hpp"
#include "itch.hpp"
#include "book.hpp"
using namespace ts;
int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: verify_book <file> lob|fh [locate]\n"); return 2; }
  auto d = read_file(argv[1]); const bool lobfmt = !std::strcmp(argv[2], "lob");
  const u16 loc = u16(argc > 3 ? std::atoi(argv[3]) : 1);
  FeedHandler feed(d.data(), d.size(), loc); Book mine(1u << 20); NullSink ns; MarketEvent e; size_t bad = 0, n = 0;
  if (lobfmt) {
    while (feed.next(e)) { apply(mine, e, ns); ++n; }
    Book ref(1u << 20); std::vector<lob::Cmd> cmds; lob::itch::decode_all(d.data(), d.size(), cmds);
    for (auto& c : cmds) ref.process(c, ns);
    bad = mine.state_hash() != ref.state_hash();
    std::printf("events %zu  hash %016llx  standalone %016llx\n", n, (unsigned long long)mine.state_hash(), (unsigned long long)ref.state_hash());
  } else {
    fh::BookBuilder bb(1u << 21, 64u << 20); fh::itch::ParseStats st; const u8* p = d.data(); const u8* end = p + d.size();
    while (feed.next(e)) {
      apply(mine, e, ns); ++n;
      for (;;) {                                  // advance BookBuilder to the same message
        const u32 len = fh::ld16(p); const u8* m = p + 2; p += 2 + len;
        fh::itch::dispatch<fh::BookBuilder, false>(m, len, bb, st);
        const bool ours = fh::ld16(m + 1) == loc && std::strchr("AFECXDU", m[0]);
        if (ours || p + 2 > end) break;
      }
      uint32_t bp = 0, ap = 0; uint64_t q; bb.best(loc, 0, bp, q); bb.best(loc, 1, ap, q);
      bad += mine.best_bid() != bp / 100 || mine.best_ask() != ap / 100;
    }
    std::printf("events %zu  BBO mismatches %zu\n", n, bad);
  }
  std::puts(bad ? "FAIL" : "PASS"); return bad != 0;
}
