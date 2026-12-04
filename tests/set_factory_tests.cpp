// SET record -> object entry lookup against interpreter observations
// (tests/data/set_factory_expectations.txt, emitted by scripts/probe_set_factory.py).
// Synthetic expectations, not retail parity.
#include "port/set_factory.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
namespace sf = port::set_factory;
int checks = 0;
void Check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
    ++checks;
}
} // namespace

int main(int argc, char** argv) {
    try {
        Check(argc == 2, "usage: set_factory_tests GOLDEN");
        std::ifstream file(argv[1]);
        Check(file.good(), "factory golden readable");
        std::string line;
        int rows = 0;
        while (std::getline(file, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream in(line);
            std::string tag;
            std::uint32_t flags_in = 0, flags_out = 0, rid = 0;
            int index = 0;
            in >> tag >> std::hex >> flags_in >> rid >> std::dec >> index >> std::hex >> flags_out;
            Check(tag == "lookup" && !in.fail(), "malformed lookup row");
            std::vector<sf::Entry> entries;
            int called = -1;
            std::uint32_t id;
            while (in >> std::hex >> id) {
                const int slot = static_cast<int>(entries.size());
                entries.push_back({static_cast<std::uint16_t>(id), [&called, slot] { called = slot; }});
            }
            std::uint32_t flags = flags_in;
            const int got = sf::Spawn(entries, static_cast<std::uint16_t>(rid), flags);
            Check(got == index, "lookup index");
            Check(flags == flags_out, "record flags after clear");
            Check(called == index, "create hook invoked for the found entry only");
            ++rows;
        }
        Check(rows == 7, "golden row count");
        std::vector<sf::Entry> none;
        std::uint32_t fl = 0xFFFFFFFF;
        Check(sf::Spawn(none, 1, fl) == -1 && fl == 0xF7FFFFBF, "empty list");
        std::printf("set_factory_tests: %d checks passed\n", checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAILED: %s\n", e.what());
        return 1;
    }
}
