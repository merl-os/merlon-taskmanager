#pragma once

#include <QByteArrayView>

#include <optional>
#include <span>
#include <utility>

/**
 * A file of /proc or /sys that is read over and over. Opening and closing one costs several times
 * more than reading it, so it stays open: that takes about 5 KB of the kernel's memory. Without room
 * for more of them it still works, opening it each time.
 */
class KeptFile
{
public:
    KeptFile() = default;
    ~KeptFile();
    KeptFile(KeptFile &&other) noexcept;
    KeptFile &operator=(KeptFile &&other) noexcept;

    /**
     * Its content from the beginning, or as much of it as there is room for.
     * @param path to open it, which is done again when what it was about is gone: a process that
     * ended does not come back, but there may be another one in the same place
     */
    QByteArrayView read(const char *path, std::span<char> buffer);
    /** The size that a folder says it has. */
    std::optional<qint64> sizeOfFolder(const char *path);
    void close();

private:
    bool open(const char *path, int flags);

    int m_file = -1;
    bool m_kept = false;
};
