#include "sharedfonts.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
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
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <vector>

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

bool switchedOff()
{
    static const bool off = [] {
        const auto zero = [](const char *name) { const char *v = std::getenv(name); return v && *v == '0'; };
        return zero("SHELF_SHARED_FONTS") || zero("SHELF_MEMORY_SAVERS");
    }();
    return off;
}

// What FreeType works out while it opens a face (where each of 36,000 glyphs starts, and its name's number) is 0.7 MB,
// the same for every thread that opens the font. Such blocks get pages of their own, and once the face is open equal
// ones are the same pages of one memory file. Private mappings: should FreeType write to one, it gets its own copy.
class Tables
{
public:
    static constexpr std::size_t kBig = 32 * 1024;

    static Tables &get() { static auto *t = new Tables; return *t; }   // never destroyed: threads may outlive main()

    void *allocate(std::size_t size)
    {
        const std::size_t length = pages(size);
        void *p = mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED)
            return std::malloc(size);
        const std::lock_guard lock(m_mutex);
        m_blocks.emplace(p, Block{length, m_shared.end()});
        return p;
    }
    // false: not one of ours
    bool release(void *p)
    {
        if (reinterpret_cast<std::uintptr_t>(p) % pageSize())
            return false;
        const std::lock_guard lock(m_mutex);
        const auto it = m_blocks.find(p);
        if (it == m_blocks.end())
            return false;
        munmap(p, it->second.length);
        if (const auto same = it->second.same; same != m_shared.end() && --same->second.users == 0) {
            fallocate(m_file, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, same->second.offset, off_t(it->second.length));
            m_shared.erase(same);
        }
        m_blocks.erase(it);
        return true;
    }
    // The face is open and its blocks won't change any more. By the thread that opened it: nobody else knows them yet.
    void share(const std::vector<void *> &fresh)
    {
        const std::lock_guard lock(m_mutex);
        if (m_file < 0)
            m_file = memfd_create("shelf-font-tables", MFD_CLOEXEC);
        if (m_file < 0)
            return;
        for (void *p : fresh) {
            const auto block = m_blocks.find(p);
            if (block == m_blocks.end() || block->second.same != m_shared.end())
                continue;   // only needed while opening
            const std::size_t length = block->second.length;
            const std::string_view content(static_cast<const char *>(p), length);
            const std::size_t hash = std::hash<std::string_view>()(content);
            auto [it, last] = m_shared.equal_range(hash);
            while (it != last && !equals(it->second, content))
                ++it;
            if (it == last) {
                if (ftruncate(m_file, m_end + off_t(length)) != 0 || pwrite(m_file, p, length, m_end) != ssize_t(length))
                    return;
                it = m_shared.emplace(hash, Shared{m_end, length, 0});
                m_end += off_t(length);
            }
            if (mmap(p, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_FIXED, m_file, it->second.offset) == MAP_FAILED) {
                if (it->second.users == 0)
                    m_shared.erase(it);
                return;
            }
            ++it->second.users;
            block->second.same = it;
        }
    }

private:
    struct Shared {
        off_t offset;
        std::size_t length;
        int users;
    };
    using SharedMap = std::unordered_multimap<std::size_t, Shared>;
    struct Block {
        std::size_t length;
        SharedMap::iterator same;
    };
    static std::size_t pageSize() { static const auto s = std::size_t(sysconf(_SC_PAGESIZE)); return s; }
    static std::size_t pages(std::size_t size) { return (size + pageSize() - 1) / pageSize() * pageSize(); }
    bool equals(const Shared &s, std::string_view content) const
    {
        if (s.length != content.size())
            return false;
        void *p = mmap(nullptr, s.length, PROT_READ, MAP_SHARED, m_file, s.offset);
        if (p == MAP_FAILED)
            return false;
        const bool same = std::memcmp(p, content.data(), s.length) == 0;
        munmap(p, s.length);
        return same;
    }

    std::mutex m_mutex;
    std::unordered_map<void *, Block> m_blocks;
    SharedMap m_shared;
    int m_file = -1;
    off_t m_end = 0;
};

thread_local std::vector<void *> *t_opening = nullptr;   // the big blocks of the face this thread is opening

void *ftAlloc(FT_Memory, long size)
{
    if (!t_opening || size < long(Tables::kBig))
        return std::malloc(std::size_t(size));
    void *p = Tables::get().allocate(std::size_t(size));
    if (p)
        t_opening->push_back(p);
    return p;
}

void ftFree(FT_Memory, void *p)
{
    // Type 1 fonts grow their tables while they open. Off the list first: once it is unmapped, another thread may get the same
    // address for a table it is still filling, and share() would put an old picture of it back.
    if (t_opening)
        std::erase(*t_opening, p);
    if (!Tables::get().release(p))
        std::free(p);
}

void *ftRealloc(FT_Memory, long old, long size, void *p)
{
    if (reinterpret_cast<std::uintptr_t>(p) % 4096)
        return std::realloc(p, std::size_t(size));
    void *n = std::malloc(std::size_t(size));   // maybe one of ours
    if (n) {
        std::memcpy(n, p, std::size_t(std::min(old, size)));
        ftFree(nullptr, p);
    }
    return n;
}

FT_Error openShared(FT_Library library, const FT_Open_Args *args, FT_Long index, FT_Face *face)
{
    std::vector<void *> fresh;
    t_opening = &fresh;
    const FT_Error e = FT_Open_Face(library, args, index, face);
    t_opening = nullptr;
    if (!e && !fresh.empty())
        Tables::get().share(fresh);
    return e;
}

} // namespace

// What FreeType's own does (ftinit.c), with the memory functions above. FT_Done_FreeType gives the record to free().
extern "C" __attribute__((visibility("default"))) FT_Error FT_Init_FreeType(FT_Library *library)
{
    static const auto original = reinterpret_cast<FT_Error (*)(FT_Library *)>(dlsym(RTLD_NEXT, "FT_Init_FreeType"));
    auto *memory = switchedOff() || !library ? nullptr : static_cast<FT_Memory>(std::malloc(sizeof(FT_MemoryRec_)));
    if (!memory)
        return original ? original(library) : FT_Err_Unimplemented_Feature;
    *memory = {nullptr, ftAlloc, ftFree, ftRealloc};
    if (const FT_Error e = FT_New_Library(memory, library)) {
        std::free(memory);
        return e;
    }
    FT_Add_Default_Modules(*library);
    FT_Set_Default_Properties(*library);   // FREETYPE_PROPERTIES: the stem weight
    return 0;
}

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
    if (auto font = library && path && face && !switchedOff() ? mapFont(path) : nullptr) {
        auto *s = new FontStream;
        s->font = std::move(font);
        s->stream.base = s->font->base;
        s->stream.size = static_cast<unsigned long>(s->font->size);
        s->stream.descriptor.pointer = s;
        s->stream.close = [](FT_Stream stream) { delete static_cast<FontStream *>(stream->descriptor.pointer); };   // also after an error
        FT_Open_Args args{};
        args.flags = FT_OPEN_STREAM;
        args.stream = &s->stream;
        if (openShared(library, &args, index, face) == 0)
            return 0;
    }
    return original ? original(library, path, index, face) : FT_Err_Cannot_Open_Resource;
}
