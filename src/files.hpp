#pragma once
#include "core.hpp"
#include <filesystem>
#include <optional>

namespace shit {
using Path = std::filesystem::path;

class FileReader final : public Reader {
    void* handle;
    Count length;
public:
    explicit FileReader(const Path& path);
    ~FileReader() override;
    FileReader(const FileReader&) = delete;
    FileReader& operator=(const FileReader&) = delete;
    std::size_t read(std::span<Byte> dst) override;
    void rewind() override;
    Count size() const { return length; }
};
Archive readPackage(const Path& path);
void publish(const Path& output, const std::function<void(const Sink&)>& produce);

enum class Action : unsigned { pack=1, unpack=2, inspect=3, measure=4 };
struct Result {
    unsigned version=0;
    Count bytes=0;
    Count files=1;
    bool grouped=false;
    Digest digest{};
    v2::Metrics stats{};
};
Result process(Action action, const Path& input, const Path& reference={}, const Path& output={},
               const v2::Options& options={});
// paths = source roots on pack/measure, reference roots on unpack.
Result processMany(Action action, std::span<const Path> paths, const Path& archive,
                   const Path& output, const v2::Options& options={});

struct Member {
    Path source, relative;
    Count size;
};
struct Selection {
    std::vector<Member> members;
    std::vector<Path> directories;
    Count bytes=0;
    bool grouped=false;
    v2::Collection collection() const;
};
Selection enumerate(std::span<const Path> roots, const Path& exclude, const Progress& cb);
void publishDirectory(const Path& output, const Selection& selection,
                      const std::function<void(const Sink&)>& produce, const Progress& cb);
} // namespace shit
