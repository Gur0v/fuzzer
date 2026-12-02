#include "history.hpp"
#include <cassert>
#include <cerrno>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>

static bool fail_directory_sync = false;

extern "C" int fsync(int fd) {
    struct stat st;
    if (fail_directory_sync && fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
        errno = EIO;
        return -1;
    }
    return static_cast<int>(syscall(SYS_fsync, fd));
}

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
    fail_directory_sync = true;
    assert(!increment_history("foo.desktop", error));
    assert(error.find("history replaced but cannot sync history directory") != std::string::npos);
    fail_directory_sync = false;
    assert(read_history(history, error) && history.at("foo.desktop") == 3);
    assert(!increment_history("bad\nid", error) && !error.empty());
    {
        std::ofstream out(file, std::ios::binary);
        out << "foo.desktop\t2\nbroken\n";
    }
    assert(!read_history(history, error) && history.at("foo.desktop") == 3);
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
