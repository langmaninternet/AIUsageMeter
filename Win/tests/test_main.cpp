#include "test.h"

#include <cstring>
#include <exception>
#include <fstream>
#include <sstream>

#ifndef AUM_FIXTURE_DIR
#error "AUM_FIXTURE_DIR must be defined"
#endif

namespace aumtest {

std::string fixturePath(const char* relative) {
    return std::string(AUM_FIXTURE_DIR) + "/" + relative;
}

std::string readFixture(const char* relative) {
    std::ifstream in(fixturePath(relative), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace aumtest

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const auto& c : aumtest::registry()) {
        if (filter && !std::strstr(c.name, filter)) {
            continue;
        }
        ++run;
        int before = aumtest::failures();
        try {
            c.fn();
        } catch (const aumtest::RequireFailed&) {
        } catch (const std::exception& e) {
            std::fprintf(stderr, "  EXCEPTION: %s\n", e.what());
            ++aumtest::failures();
        }
        std::printf("%s %s\n", aumtest::failures() == before ? "[ OK ]" : "[FAIL]", c.name);
    }
    std::printf("%d test case(s), %d failure(s)\n", run, aumtest::failures());
    return aumtest::failures() == 0 ? 0 : 1;
}
