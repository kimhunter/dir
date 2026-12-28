#include "json_formatter.hpp"
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string_view>

using namespace std;

namespace dir
{

namespace
{

constexpr string_view indent = "  ";

void append_hex4(string& out, unsigned v)
{
    static constexpr char digits[] = "0123456789abcdef";
    out += "\\u";
    for (int shift = 12; shift >= 0; shift -= 4)
        out += digits[(v >> shift) & 0xF];
}

// Length of the valid UTF-8 sequence starting at s[i], or 0 if invalid
size_t utf8_length(string_view s, size_t i)
{
    auto c = static_cast<unsigned char>(s[i]);
    size_t len = 0;
    unsigned char lo = 0x80, hi = 0xBF; // allowed range of the second byte
    if (c >= 0xC2 && c <= 0xDF)
        len = 2;
    else if (c >= 0xE0 && c <= 0xEF)
    {
        len = 3;
        if (c == 0xE0)
            lo = 0xA0;
        if (c == 0xED)
            hi = 0x9F; // no surrogates
    }
    else if (c >= 0xF0 && c <= 0xF4)
    {
        len = 4;
        if (c == 0xF0)
            lo = 0x90;
        if (c == 0xF4)
            hi = 0x8F; // <= U+10FFFF
    }
    else
        return 0;

    if (i + len > s.size())
        return 0;
    auto b1 = static_cast<unsigned char>(s[i + 1]);
    if (b1 < lo || b1 > hi)
        return 0;
    for (size_t k = 2; k < len; ++k)
    {
        auto b = static_cast<unsigned char>(s[i + k]);
        if (b < 0x80 || b > 0xBF)
            return 0;
    }
    return len;
}

void append_string(string& out, string_view s)
{
    out += '"';
    for (size_t i = 0; i < s.size();)
    {
        auto c = static_cast<unsigned char>(s[i]);
        if (c >= 0x80)
        {
            size_t len = utf8_length(s, i);
            if (len == 0)
            {
                out += "\\ufffd";
                ++i;
            }
            else
            {
                out.append(s.substr(i, len));
                i += len;
            }
            continue;
        }
        switch (c)
        {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (c < 0x20 || c == 0x7F)
                    append_hex4(out, c);
                else
                    out += static_cast<char>(c);
        }
        ++i;
    }
    out += '"';
}

string_view type_name(FileType type)
{
    switch (type)
    {
        case FileType::Regular:
            return "file";
        case FileType::Directory:
            return "directory";
        case FileType::Symlink:
            return "symlink";
        case FileType::Socket:
            return "socket";
        case FileType::FIFO:
            return "fifo";
        case FileType::BlockDevice:
            return "block_device";
        case FileType::CharDevice:
            return "char_device";
        case FileType::Unknown:
        default:
            return "unknown";
    }
}

// Writes one `"key": value` line of an entry object
class ObjectWriter
{
  public:
    explicit ObjectWriter(string& out) : out_(out) {}

    void key(string_view k)
    {
        out_ += first_ ? "\n" : ",\n";
        first_ = false;
        out_ += indent;
        out_ += indent;
        append_string(out_, k);
        out_ += ": ";
    }

    void str(string_view k, string_view v)
    {
        key(k);
        append_string(out_, v);
    }

    void num(string_view k, uintmax_t v)
    {
        key(k);
        out_ += to_string(v);
    }

    void null(string_view k)
    {
        key(k);
        out_ += "null";
    }

    // Accepts an optional<string> or a shared_ptr<const string>: a null /
    // disengaged value prints as null
    template <typename Name> void opt_str(string_view k, const Name& v)
    {
        if (v)
            str(k, *v);
        else
            null(k);
    }

    void opt_id(string_view k, std::optional<decay_t<uid_t>> v)
    {
        if (v)
            num(k, *v);
        else
            null(k);
    }

    // Writes `k` (ISO8601 UTC string) followed by `k_unix_ms` (integer milliseconds since the
    // epoch). Timestamps are stored with one-second resolution, so the milliseconds are always a
    // multiple of 1000. A timestamp that cannot be converted (gmtime_r fails) or
    // formatted (strftime fails) is reported as null rather than a bogus value.
    void opt_time(string_view k, const optional<time_t>& v)
    {
        const string ms_key = string(k) + "_unix_ms";
        if (!v)
        {
            null(k);
            null(ms_key);
            return;
        }
        tm tm_info{};
        time_t t = *v;
        char buf[32];
        if (gmtime_r(&t, &tm_info) == nullptr || strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm_info) == 0)
        {
            null(k);
            null(ms_key);
            return;
        }
        str(k, buf);
        key(ms_key);
        out_ += to_string(static_cast<long long>(t) * 1000);
    }

  private:
    string& out_;
    bool first_ = true;
};

} // namespace

string JsonFormatter::to_json(const vector<FileAttributes>& files)
{
    if (files.empty())
        return "[]\n";

    string out = "[\n";
    bool first_entry = true;
    for (const auto& file : files)
    {
        out += first_entry ? "" : ",\n";
        first_entry = false;
        out += indent;
        out += '{';

        ObjectWriter w(out);
        w.str("name", file.name);

        w.key("path");
        string path;
        detail::append_full_path(path, file);
        append_string(out, path);

        w.str("type", type_name(file.type));
        w.num("size", file.size);
        w.str("mode", detail::permission_string(file.type, file.permissions));
        w.num("links", file.nlinks);
        w.num("inode", file.inode);
        w.opt_id("uid", file.uid);
        w.opt_id("gid", file.gid);
        w.opt_str("owner", file.owner_name);
        w.opt_str("group", file.group_name);
        w.opt_time("modified", file.modify_time);
        w.opt_time("created", file.create_time);
        w.opt_time("accessed", file.access_time);
        w.opt_time("changed", file.change_time);

        if (file.is_symlink())
        {
            error_code ec;
            auto target = filesystem::read_symlink(file.dir ? *file.dir / file.name : filesystem::path(file.name), ec);
            if (ec)
                w.null("target");
            else
                w.str("target", target.string());
        }

        out += '\n';
        out += indent;
        out += '}';
    }
    out += "\n]\n";
    return out;
}

// Only writes the document to stdout; to_json is what the tests cover
void JsonFormatter::format(const vector<FileAttributes>& files) NO_COVERAGE
{
    string doc = to_json(files);
    cout.write(doc.data(), static_cast<streamsize>(doc.size()));
}

} // namespace dir
