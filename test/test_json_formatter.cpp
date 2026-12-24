#include "json_formatter.hpp"
#include "test.hpp"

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
    f.owner_name = "kim";
    f.group_name = "staff";
    f.permissions = detail::get_permissions(fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read |
                                            fs::perms::others_read);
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
    f.uid = -1;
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
    CHECK(doc.find("\"modified\": \"2020-01-02T03:04:05Z\",\n    \"modified_unix_ms\": 1577934245000,") !=
          std::string::npos);
}

TEST(json_unix_ms_handles_pre_epoch)
{
    auto f = entry("a");
    f.modify_time = std::time_t{ -86400 };
    auto doc = JsonFormatter::to_json({ f });
    CHECK(doc.find("\"modified_unix_ms\": -86400000") != std::string::npos);
}
