#include "sharedfonts.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYSTEM_H

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <tuple>

namespace {

constexpr std::size_t kWorthIt = 64 * 1024;   // bytes of names

std::uint32_t be(const unsigned char *p, int bytes)
{
    std::uint32_t v = 0;
    while (bytes-- > 0)
        v = v << 8 | *p++;
    return v;
}

// Where the CFF INDEX at `at` ends (count, offset size, count + 1 offsets, data); 0 = broken
std::size_t indexEnd(const unsigned char *cff, std::size_t size, std::size_t at)
{
    if (at + 2 > size)
        return 0;
    const std::size_t count = be(cff + at, 2);
    if (!count)
        return at + 2;
    if (at + 3 > size)
        return 0;
    const int width = cff[at + 2];
    const std::size_t offsets = at + 3, data = offsets + (count + 1) * width;
    if (width < 1 || width > 4 || data > size)
        return 0;
    const std::size_t length = be(cff + offsets + count * width, width);   // offsets count from the byte before the data
    return length >= 1 && length - 1 <= size - data ? data + length - 1 : 0;
}

struct Mapping {
    unsigned char *base = nullptr;
    std::size_t size = 0;
    ~Mapping()
    {
        if (base)
            munmap(base, size);
    }
};

using Key = std::tuple<dev_t, ino_t, off_t, time_t, long>;

std::shared_ptr<Mapping> mapFont(const char *path)
{
    static std::mutex mutex;
    static auto &open = *new std::map<Key, std::weak_ptr<Mapping>>;   // never destroyed: threads may outlive main()
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    std::shared_ptr<Mapping> font;
    struct stat st;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0) {
        const std::lock_guard lock(mutex);
        std::erase_if(open, [](const auto &f) { return f.second.expired(); });
        auto &known = open[{st.st_dev, st.st_ino, st.st_size, st.st_mtim.tv_sec, st.st_mtim.tv_nsec}];
        font = known.lock();
        if (!font) {
            // private and writable: only the page or two dropGlyphNames() writes to become ours, the file never does
            void *p = mmap(nullptr, std::size_t(st.st_size), PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
            if (p != MAP_FAILED) {
                font = std::make_shared<Mapping>();
                font->base = static_cast<unsigned char *>(p);
                font->size = std::size_t(st.st_size);
                SharedFonts::dropGlyphNames(font->base, font->size, fd);
                mprotect(p, font->size, PROT_READ);
                known = font;
            }
        }
    }
    ::close(fd);
    return font;
}

struct FontStream {
    FT_StreamRec stream{};
    std::shared_ptr<Mapping> font;
};

} // namespace

bool SharedFonts::dropGlyphNames(unsigned char *font, std::size_t size, int fd)
{
    if (size < 12 || std::memcmp(font, "OTTO", 4) != 0)
        return false;
    const std::size_t tables = be(font + 4, 2);
    if (12 + tables * 16 > size)
        return false;
    const unsigned char *entry = font + 12;
    for (std::size_t i = 0; i < tables && std::memcmp(entry, "CFF ", 4) != 0; ++i)
        entry += 16;
    if (entry == font + 12 + tables * 16)
        return false;
    const std::size_t offset = be(entry + 8, 4), length = be(entry + 12, 4);
    if (offset > size || length > size - offset || length < 4)
        return false;
    const unsigned char *cff = font + offset;
    if (cff[0] != 1)
        return false;
    // header, then the name, Top DICT, string and global subroutine INDEX in a row; the rest is found by its offset
    const std::size_t top = indexEnd(cff, length, cff[2]);
    const std::size_t names = top ? indexEnd(cff, length, top) : 0;
    const std::size_t subrs = names ? indexEnd(cff, length, names) : 0;
    const std::size_t end = subrs ? indexEnd(cff, length, subrs) : 0;
    if (!end || subrs - names < kWorthIt)
        return false;

    // From here on positions in the file. The names become one string of less than a page that ends `shift` bytes
    // before the subroutines did, so these can be the file's own pages, mapped `shift` lower.
    constexpr std::size_t header = 11;   // count 1, offset size 4, two offsets
    const std::size_t page = std::size_t(sysconf(_SC_PAGESIZE));
    const std::size_t from = offset + names, oldSubrs = offset + subrs;
    const std::size_t shift = (oldSubrs - from - header) / page * page, newSubrs = oldSubrs - shift, newEnd = offset + end - shift;
    const auto up = [page](std::size_t v) { return (v + page - 1) / page * page; };
    const std::size_t mapFrom = up(newSubrs), mapTo = up(newEnd);
    if (mapTo > mapFrom
        && mmap(font + mapFrom, mapTo - mapFrom, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_FIXED, fd, off_t(mapFrom + shift)) == MAP_FAILED)
        return false;
    if (const ssize_t head = ssize_t(std::min(mapFrom, newEnd) - newSubrs);   // the page they start in is shared with the names
        pread(fd, font + newSubrs, std::size_t(head), off_t(oldSubrs)) != head) {
        mmap(font, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_FIXED, fd, 0);
        return false;
    }
    const std::uint32_t last = std::uint32_t(newSubrs - from - header) + 1;
    const unsigned char index[header] = {0, 1, 4, 0, 0, 0, 1, static_cast<unsigned char>(last >> 24), static_cast<unsigned char>(last >> 16),
                                         static_cast<unsigned char>(last >> 8), static_cast<unsigned char>(last)};
    std::memcpy(font + from, index, header);
    return true;
}

extern "C" __attribute__((visibility("default"))) FT_Error FT_New_Face(FT_Library library, const char *path, FT_Long index, FT_Face *face)
{
    static const auto original = reinterpret_cast<FT_Error (*)(FT_Library, const char *, FT_Long, FT_Face *)>(dlsym(RTLD_NEXT, "FT_New_Face"));
    static const bool off = [] {
        const auto zero = [](const char *name) { const char *v = std::getenv(name); return v && *v == '0'; };
        return zero("SHELF_SHARED_FONTS") || zero("SHELF_MEMORY_SAVERS");
    }();
    if (auto font = library && path && face && !off ? mapFont(path) : nullptr) {
        auto *s = new FontStream;
        s->font = std::move(font);
        s->stream.base = s->font->base;
        s->stream.size = static_cast<unsigned long>(s->font->size);
        s->stream.descriptor.pointer = s;
        s->stream.close = [](FT_Stream stream) { delete static_cast<FontStream *>(stream->descriptor.pointer); };   // also after an error
        FT_Open_Args args{};
        args.flags = FT_OPEN_STREAM;
        args.stream = &s->stream;
        if (FT_Open_Face(library, &args, index, face) == 0)
            return 0;
    }
    return original ? original(library, path, index, face) : FT_Err_Cannot_Open_Resource;
}
