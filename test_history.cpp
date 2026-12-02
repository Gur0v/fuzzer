#include "history.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>

int main() {
    char dir[] = "/tmp/fuzzer-history-XXXXXX";
    assert(mkdtemp(dir));
    assert(setenv("XDG_CACHE_HOME", dir, 1) == 0);
    std::string file = std::string(dir) + "/fuzzer/history", error;
    History history{{"old", 5}};
    assert(read_history(history, error) && history.empty());
    assert(increment_history("foo.desktop", error));
    assert(increment_history("other desktop", error));
    assert(increment_history("foo.desktop", error));
    assert(read_history(history, error));
    assert(history.size() == 2 && history.at("foo.desktop") == 2 && history.at("other desktop") == 1);
    assert(!increment_history("bad\nid", error) && !error.empty());
    {
        std::ofstream out(file, std::ios::binary);
        out << "foo.desktop\t2\nbroken\n";
    }
    assert(!read_history(history, error) && history.at("foo.desktop") == 2);
    assert(!increment_history("foo.desktop", error));
    std::ifstream in(file, std::ios::binary);
    assert(std::string((std::istreambuf_iterator<char>(in)), {}) == "foo.desktop\t2\nbroken\n");
    in.close();
    {
        std::ofstream out(file);
        out << "foo.desktop\t18446744073709551615\n";
    }
    assert(!increment_history("foo.desktop", error));
    assert(read_history(history, error) && history.at("foo.desktop") == UINT64_MAX);
    std::filesystem::remove_all(dir);
}
