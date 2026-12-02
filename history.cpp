#include "history.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

namespace {
bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}

bool path(std::string& result, std::string& error) {
    const char* xdg = std::getenv("XDG_CACHE_HOME");
    const char* home = std::getenv("HOME");
    if (xdg && xdg[0] == '/') result = std::string(xdg) + "/fuzzer";
    else if (home && home[0] == '/') result = std::string(home) + "/.cache/fuzzer";
    else return fail(error, "no absolute cache directory");
    return true;
}

bool load(const std::string& file, History& history, std::string& error) {
    errno = 0;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (errno == ENOENT) { history.clear(); return true; }
        return fail(error, file + ": cannot open history: " + std::strerror(errno));
    }
    History parsed;
    std::string line;
    while (std::getline(in, line)) {
        auto tab = line.find('\t');
        if (tab == std::string::npos || tab == 0 || tab + 1 == line.size())
            return fail(error, file + ": malformed history");
        std::uint64_t count = 0;
        for (size_t i = tab + 1; i < line.size(); ++i) {
            unsigned char c = line[i];
            if (c < '0' || c > '9' || count > (UINT64_MAX - (c - '0')) / 10)
                return fail(error, file + ": malformed history");
            count = count * 10 + c - '0';
        }
        if (!parsed.emplace(line.substr(0, tab), count).second)
            return fail(error, file + ": duplicate history ID");
    }
    if (in.bad()) return fail(error, file + ": error reading history");
    history = std::move(parsed);
    return true;
}
}

bool read_history(History& history, std::string& error) {
    error.clear();
    std::string dir;
    return path(dir, error) && load(dir + "/history", history, error);
}

bool increment_history(const std::string& id, std::string& error) {
    error.clear();
    if (id.empty() || id.find_first_of("\t\n\r") != std::string::npos || id.find('\0') != std::string::npos)
        return fail(error, "invalid history ID");
    std::string dir;
    if (!path(dir, error)) return false;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return fail(error, dir + ": " + ec.message());
    int lock = open((dir + "/history.lock").c_str(), O_CREAT | O_RDWR, 0600);
    if (lock < 0) return fail(error, "cannot open history lock: " + std::string(std::strerror(errno)));
    if (flock(lock, LOCK_EX) < 0) {
        error = "cannot lock history: " + std::string(std::strerror(errno));
        close(lock);
        return false;
    }
    History history;
    std::string file = dir + "/history";
    bool ok = load(file, history, error);
    if (ok && history[id] == UINT64_MAX) ok = fail(error, "history count overflow");
    if (ok) {
        ++history[id];
        std::string data;
        for (const auto& entry : history) data += entry.first + '\t' + std::to_string(entry.second) + '\n';
        std::string tmp = dir + "/.history-XXXXXX";
        int fd = mkstemp(&tmp[0]);
        if (fd < 0) ok = fail(error, "cannot create history temporary file: " + std::string(std::strerror(errno)));
        else {
            size_t pos = 0;
            while (pos < data.size()) {
                ssize_t n = write(fd, data.data() + pos, data.size() - pos);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) { ok = fail(error, "cannot write history: " + std::string(std::strerror(errno))); break; }
                pos += static_cast<size_t>(n);
            }
            if (ok && fsync(fd) < 0) ok = fail(error, "cannot sync history: " + std::string(std::strerror(errno)));
            if (close(fd) < 0 && ok) ok = fail(error, "cannot close history: " + std::string(std::strerror(errno)));
            if (ok && rename(tmp.c_str(), file.c_str()) < 0) ok = fail(error, "cannot replace history: " + std::string(std::strerror(errno)));
            if (!ok) unlink(tmp.c_str());
            else {
                int dirfd = open(dir.c_str(), O_RDONLY | O_DIRECTORY);
                if (dirfd < 0) ok = fail(error, "history replaced but cannot open history directory for sync: " + std::string(std::strerror(errno)));
                else {
                    if (fsync(dirfd) < 0) ok = fail(error, "history replaced but cannot sync history directory: " + std::string(std::strerror(errno)));
                    if (close(dirfd) < 0 && ok) ok = fail(error, "history replaced but cannot close history directory: " + std::string(std::strerror(errno)));
                }
            }
        }
    }
    close(lock);
    return ok;
}
