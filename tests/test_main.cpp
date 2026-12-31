#include "test_main.hpp"

namespace obsidian::test {

std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

}  // namespace obsidian::test

int main() {
    int failed = 0;
    for (const auto& c : obsidian::test::registry()) {
        try {
            c.fn();
            std::printf("[ PASS ] %s\n", c.name);
        } catch (const obsidian::test::Failure& f) {
            ++failed;
            std::printf("[ FAIL ] %s: %s\n", c.name, f.message.c_str());
        } catch (const std::exception& e) {
            ++failed;
            std::printf("[ FAIL ] %s: unexpected exception: %s\n", c.name, e.what());
        }
    }
    std::printf("%zu tests, %d failed\n", obsidian::test::registry().size(), failed);
    return failed == 0 ? 0 : 1;
}
