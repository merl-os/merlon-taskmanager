#include "keptfile.h"

#include <algorithm>
#include <atomic>

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
/**
 * A program may only have this many files open unless it asks for more, because select() does not
 * work with a number over it. Ours go from here up, so that the libraries still find theirs below.
 */
constexpr int s_usual = 1024;
constexpr int s_most = 4096;
std::atomic<int> s_kept = 0;

/** @return the same file with a number that is not in the way of anybody, or -1 */
int moveUp(int file)
{
    // Only for a moment: the programs that are started from here would inherit the new limit.
    rlimit usual = {};
    if (getrlimit(RLIMIT_NOFILE, &usual) != 0) {
        return -1;
    }
    rlimit more = usual;
    more.rlim_cur = std::max(usual.rlim_cur, std::min<rlim_t>(usual.rlim_max, s_usual + s_most));
    setrlimit(RLIMIT_NOFILE, &more);
    const int result = fcntl(file, F_DUPFD_CLOEXEC, s_usual);
    setrlimit(RLIMIT_NOFILE, &usual);
    return result;
}
}

KeptFile::~KeptFile()
{
    close();
}

KeptFile::KeptFile(KeptFile &&other) noexcept
    : m_file(std::exchange(other.m_file, -1))
    , m_kept(std::exchange(other.m_kept, false))
{
}

KeptFile &KeptFile::operator=(KeptFile &&other) noexcept
{
    std::swap(m_file, other.m_file);
    std::swap(m_kept, other.m_kept);
    return *this;
}

bool KeptFile::open(const char *path, int flags)
{
    close();
    m_file = ::open(path, flags | O_CLOEXEC);
    if (m_file < 0) {
        return false;
    }
    if (s_kept < s_most) {
        const int moved = moveUp(m_file);
        if (moved >= 0) {
            ::close(m_file);
            m_file = moved;
            m_kept = true;
            ++s_kept;
        }
    }
    return true;
}

void KeptFile::close()
{
    if (m_file >= 0) {
        ::close(m_file);
        s_kept -= m_kept ? 1 : 0;
    }
    m_file = -1;
    m_kept = false;
}

QByteArrayView KeptFile::read(const char *path, std::span<char> buffer)
{
    ssize_t size = m_file < 0 ? -1 : pread(m_file, buffer.data(), buffer.size(), 0);
    if (size < 0 && open(path, O_RDONLY)) {
        size = pread(m_file, buffer.data(), buffer.size(), 0);
    }
    if (size < 0 || !m_kept) {
        close();
    }
    return QByteArrayView(buffer.data(), std::max<ssize_t>(0, size));
}

std::optional<qint64> KeptFile::sizeOfFolder(const char *path)
{
    struct stat status = {};
    bool known = m_file >= 0 && fstat(m_file, &status) == 0;
    if (!known && open(path, O_PATH | O_DIRECTORY)) {
        known = fstat(m_file, &status) == 0;
    }
    if (!known || !m_kept) {
        close();
    }
    return known ? std::optional<qint64>(status.st_size) : std::nullopt;
}
