#include "json_formatter.hpp"
#include "test.hpp"
#include <limits>

using namespace dir;
namespace fs = std::filesystem;

static FileAttributes entry(std::string name, FileType type = FileType::Regular)
{
    FileAttributes f;
    f.name = std::move(name);
    f.type = type;
    f.size = 10;
    f.inode = 5;
    f.nlinks = 1;
    f.uid = 501;
    f.gid = 20;
    f.owner_name = std::make_shared<const std::string>("kim");
    f.group_name = std::make_shared<const std::string>("staff");
    f.permissions = detail::get_permissions(fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read
                                            | fs::perms::others_read);
    f.modify_time = std::time_t{ 0 };
    f.dir = std::make_shared<const fs::path>("/tmp/x");
    return f;
}

TEST(json_empty_list_is_empty_array) { CHECK_EQ(JsonFormatter::to_json({}), "[]\n"); }

TEST(json_single_entry_exact_output)
{
    std::string expected = R"([
  {
    "name": "a.txt",
    "path": "/tmp/x/a.txt",
    "type": "file",
    "size": 10,
    "mode": "-rw-r--r--",
    "links": 1,
    "inode": 5,
    "uid": 501,
    "gid": 20,
    "owner": "kim",
    "group": "staff",
    "modified": "1970-01-01T00:00:00Z",
    "modified_unix_ms": 0,
    "created": null,
    "created_unix_ms": null,
    "accessed": null,
    "accessed_unix_ms": null,
    "changed": null,
    "changed_unix_ms": null
  }
]
)";
    CHECK_EQ(JsonFormatter::to_json({ entry("a.txt") }), expected);
}

TEST(json_entries_are_comma_separated)
{
    auto doc = JsonFormatter::to_json({ entry("a"), entry("b", FileType::Directory) });
    CHECK(doc.find("  },\n  {\n") != std::string::npos);
    CHECK(doc.find("\"type\": \"directory\"") != std::string::npos);
    CHECK(doc.ends_with("  }\n]\n"));
}

TEST(json_dot_entries_use_their_own_path)
{
    auto dot = entry(".", FileType::Directory);
    auto doc = JsonFormatter::to_json({ dot });
    CHECK(doc.find("\"path\": \"/tmp/x\"") != std::string::npos);
}

TEST(json_missing_owner_and_ids_are_null)
{
    auto f = entry("a");
    f.owner_name.reset();
    f.uid.reset();
    auto doc = JsonFormatter::to_json({ f });
    CHECK(doc.find("\"owner\": null") != std::string::npos);
    CHECK(doc.find("\"uid\": null") != std::string::npos);
}

TEST(json_escapes_special_characters)
{
    auto doc = JsonFormatter::to_json({ entry("q\"b\\n\n\t\x01") });
    CHECK(doc.find(R"("name": "q\"b\\n\n\t\u0001")") != std::string::npos);
}

TEST(json_keeps_valid_utf8_and_replaces_invalid)
{
    auto doc = JsonFormatter::to_json({ entry("caf\xC3\xA9"), entry("bad\xFF\xC3") });
    CHECK(doc.find("\"name\": \"caf\xC3\xA9\"") != std::string::npos);
    CHECK(doc.find("\"name\": \"bad\\ufffd\\ufffd\"") != std::string::npos);
}

TEST(json_symlink_has_target)
{
    test::TempDir dir;
    dir.write("real", "x");
    fs::create_symlink("real", dir.path() / "link");
    FileAttributes f = entry("link", FileType::Symlink);
    f.dir = std::make_shared<const fs::path>(dir.path());
    auto doc = JsonFormatter::to_json({ f });
    CHECK(doc.find("\"target\": \"real\"") != std::string::npos);
}

TEST(json_unix_ms_twin_matches_iso_date)
{
    auto f = entry("a");
    f.modify_time = std::time_t{ 1577934245 }; // 2020-01-02T03:04:05Z
    auto doc = JsonFormatter::to_json({ f });
    CHECK(doc.find("\"modified\": \"2020-01-02T03:04:05Z\",\n    \"modified_unix_ms\": 1577934245000,")
          != std::string::npos);
}

TEST(json_unix_ms_handles_pre_epoch)
{
    auto f = entry("a");
    f.modify_time = std::time_t{ -86400 };
    auto doc = JsonFormatter::to_json({ f });
    CHECK(doc.find("\"modified_unix_ms\": -86400000") != std::string::npos);
}

// Timestamps gmtime_r cannot convert print as null, not a bogus epoch string
// paired with an overflowing ms value
TEST(json_unrepresentable_timestamp_is_null)
{
    auto f = entry("a");
    f.modify_time = std::numeric_limits<std::time_t>::max();
    auto doc = JsonFormatter::to_json({ f });
    CHECK(doc.find("\"modified\": null") != std::string::npos);
    CHECK(doc.find("\"modified_unix_ms\": null") != std::string::npos);
}

static bool has_name(const std::string& doc, const std::string& escaped)
{
    return doc.find("\"name\": \"" + escaped + "\"") != std::string::npos;
}

// Boundary values of every valid multi-byte range are kept as is
TEST(json_keeps_boundary_utf8_sequences)
{
    const std::string two = "\xC2\x80";
    const std::string three = "\xE2\x82\xAC";
    const std::string three_min = "\xE0\xA0\x80";
    const std::string three_max_before_surrogates = "\xED\x9F\xBF";
    const std::string four = "\xF0\x9F\x98\x80";
    const std::string four_min = "\xF0\x90\x80\x80";
    const std::string four_max = "\xF4\x8F\xBF\xBF";

    auto doc = JsonFormatter::to_json({ entry(two), entry(three), entry(three_min), entry(three_max_before_surrogates),
                                        entry(four), entry(four_min), entry(four_max) });
    for (const auto& s : { two, three, three_min, three_max_before_surrogates, four, four_min, four_max })
    {
        CHECK(has_name(doc, s));
    }
}

// Overlong forms, surrogates and code points past U+10FFFF are replaced byte by byte
TEST(json_replaces_overlong_surrogate_and_out_of_range_utf8)
{
    auto doc = JsonFormatter::to_json({ entry("\xE0\x80\x80"),        // overlong 3-byte
                                        entry("\xED\xA0\x80"),        // UTF-16 surrogate
                                        entry("\xF0\x80\x80\x80"),    // overlong 4-byte
                                        entry("\xF4\x90\x80\x80") }); // > U+10FFFF
    CHECK(has_name(doc, "\\ufffd\\ufffd\\ufffd"));
    CHECK(has_name(doc, "\\ufffd\\ufffd\\ufffd\\ufffd"));
}

TEST(json_replaces_truncated_and_malformed_utf8)
{
    auto doc = JsonFormatter::to_json({ entry("a\xE2\x82"),     // cut off at the end
                                        entry("\xE2\x82X"),     // bad continuation byte
                                        entry("\xF0\x9F\x98Y"), // 4-byte with a bad 4th byte
                                        entry("\x80"),          // lone continuation byte
                                        entry("\xC0\xAF") });   // never valid lead byte
    CHECK(has_name(doc, "a\\ufffd\\ufffd"));
    CHECK(has_name(doc, "\\ufffd\\ufffdX"));
    CHECK(has_name(doc, "\\ufffd\\ufffd\\ufffdY"));
    CHECK(has_name(doc, "\\ufffd"));
    CHECK(has_name(doc, "\\ufffd\\ufffd"));
}

TEST(json_escapes_backspace_formfeed_and_carriage_return)
{
    auto doc = JsonFormatter::to_json({ entry("a\b\f\rb") });
    CHECK(has_name(doc, "a\\b\\f\\rb"));
}

TEST(json_type_names)
{
    struct Case
    {
        FileType type;
        const char* name;
    };
    const Case cases[] = {
        { FileType::Regular, "file" },
        { FileType::Directory, "directory" },
        { FileType::Symlink, "symlink" },
        { FileType::Socket, "socket" },
        { FileType::FIFO, "fifo" },
        { FileType::BlockDevice, "block_device" },
        { FileType::CharDevice, "char_device" },
        { FileType::Unknown, "unknown" },
    };
    for (const auto& c : cases)
    {
        auto doc = JsonFormatter::to_json({ entry("x", c.type) });
        CHECK(doc.find(std::string("\"type\": \"") + c.name + "\"") != std::string::npos);
    }
}

// A symlink whose target can't be read has a null target instead of failing
TEST(json_symlink_with_unreadable_target_is_null)
{
    test::TempDir dir;
    FileAttributes f = entry("missing", FileType::Symlink);
    f.dir = std::make_shared<const fs::path>(dir.path());
    auto doc = JsonFormatter::to_json({ f });
    CHECK(doc.find("\"target\": null") != std::string::npos);
}

TEST(json_replaces_continuation_byte_above_bf)
{
    // E2 82 then C0: the third byte is not a continuation byte
    auto doc = JsonFormatter::to_json({ entry("\xE2\x82\xC0") });
    CHECK(has_name(doc, "\\ufffd\\ufffd\\ufffd"));
}

TEST(json_escapes_delete_character) { CHECK(has_name(JsonFormatter::to_json({ entry("a\x7f") }), "a\\u007f")); }

TEST(json_unknown_type_value_is_unknown)
{
    auto doc = JsonFormatter::to_json({ entry("x", static_cast<FileType>(99)) });
    CHECK(doc.find("\"type\": \"unknown\"") != std::string::npos);
}

// Without a dir the link is read relative to the current directory
TEST(json_symlink_without_dir_reads_relative_to_cwd)
{
    test::TempDir dir;
    dir.write("real", "x");
    fs::create_symlink("real", dir.path() / "link");

    auto old_cwd = fs::current_path();
    fs::current_path(dir.path());
    FileAttributes f = entry("link", FileType::Symlink);
    f.dir = nullptr;
    auto doc = JsonFormatter::to_json({ f });
    fs::current_path(old_cwd);

    CHECK(doc.find("\"target\": \"real\"") != std::string::npos);
}
