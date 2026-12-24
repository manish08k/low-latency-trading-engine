#include "common/cli.hpp"
int main(int argc, char** argv) {
  if (argc < 2) { std::fprintf(stderr, "usage: trading <feed.itch> [options]\n"); return 2; }
  auto data = ts::read_file(argv[1]);
  ts::print_result(ts::run_pipeline(data.data(), data.size(), ts::parse_args(argc, argv, 0)));
}
