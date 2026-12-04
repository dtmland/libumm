#include "core/atomic_write.hpp"
#include "core/xmp_codec.hpp"
#include "generated/property_registry.hpp"
#include "read_base_checks.hpp"
#include "umm/umm.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

int fail(const char* message) {
  std::fprintf(stderr, "%s\n", message);
  return 1;
}

void maybe_configure_exiftool() {
#ifdef UMM_TEST_EXIFTOOL_SCRIPT
  umm::ExifToolConfig config;
  config.exiftool_script = std::filesystem::path(std::u8string(
      reinterpret_cast<const char8_t*>(UMM_TEST_EXIFTOOL_SCRIPT)));
  config.perl_interpreter = std::filesystem::path(std::u8string(
      reinterpret_cast<const char8_t*>(UMM_TEST_EXIFTOOL_PERL)));
  umm::BackendManager::instance().configureExifTool(config);
#endif
}

std::vector<std::uint8_t> read_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::uint16_t tiff_u16(const std::vector<std::uint8_t>& bytes, std::size_t off,
                       bool le) {
  if (off + 1 >= bytes.size()) {
    return 0;
  }
  if (le) {
    return static_cast<std::uint16_t>(bytes[off] |
                                      (static_cast<unsigned>(bytes[off + 1])
                                       << 8));
  }
  return static_cast<std::uint16_t>((static_cast<unsigned>(bytes[off]) << 8) |
                                    bytes[off + 1]);
}

std::uint32_t tiff_u32(const std::vector<std::uint8_t>& bytes, std::size_t off,
                       bool le) {
  if (off + 3 >= bytes.size()) {
    return 0;
  }
  if (le) {
    return static_cast<std::uint32_t>(bytes[off]) |
           (static_cast<std::uint32_t>(bytes[off + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[off + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[off + 3]) << 24);
  }
  return (static_cast<std::uint32_t>(bytes[off]) << 24) |
         (static_cast<std::uint32_t>(bytes[off + 1]) << 16) |
         (static_cast<std::uint32_t>(bytes[off + 2]) << 8) |
         static_cast<std::uint32_t>(bytes[off + 3]);
}

std::vector<std::uint32_t> tiff_values(const std::vector<std::uint8_t>& bytes,
                                       std::size_t field, std::uint16_t type,
                                       std::uint32_t count, bool le) {
  std::vector<std::uint32_t> out;
  const std::size_t elem = (type == 3) ? 2 : 4;
  std::size_t data = field;
  if (count * elem > 4) {
    data = tiff_u32(bytes, field, le);
  }
  out.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::size_t o = data + static_cast<std::size_t>(i) * elem;
    out.push_back(type == 3 ? tiff_u16(bytes, o, le)
                            : tiff_u32(bytes, o, le));
  }
  return out;
}

std::vector<std::uint8_t> tiff_strips(const std::vector<std::uint8_t>& bytes) {
  if (bytes.size() < 8) {
    return {};
  }
  const bool le = bytes[0] == 'I' && bytes[1] == 'I';
  const bool be = bytes[0] == 'M' && bytes[1] == 'M';
  if (!le && !be) {
    return {};
  }
  const std::uint32_t ifd = tiff_u32(bytes, 4, le);
  if (ifd + 2 > bytes.size()) {
    return {};
  }
  const std::uint16_t n = tiff_u16(bytes, ifd, le);
  bool have_off = false;
  bool have_count = false;
  std::uint16_t off_type = 0;
  std::uint16_t count_type = 0;
  std::uint32_t off_count = 0;
  std::uint32_t count_count = 0;
  std::size_t off_field = 0;
  std::size_t count_field = 0;
  for (std::uint16_t i = 0; i < n; ++i) {
    const std::size_t e = ifd + 2 + static_cast<std::size_t>(i) * 12;
    if (e + 12 > bytes.size()) {
      return {};
    }
    const std::uint16_t tag = tiff_u16(bytes, e, le);
    if (tag == 273) {
      off_type = tiff_u16(bytes, e + 2, le);
      off_count = tiff_u32(bytes, e + 4, le);
      off_field = e + 8;
      have_off = true;
    } else if (tag == 279) {
      count_type = tiff_u16(bytes, e + 2, le);
      count_count = tiff_u32(bytes, e + 4, le);
      count_field = e + 8;
      have_count = true;
    }
  }
  if (!have_off || !have_count || off_count == 0 || off_count != count_count) {
    return {};
  }
  const auto offsets = tiff_values(bytes, off_field, off_type, off_count, le);
  const auto lengths =
      tiff_values(bytes, count_field, count_type, count_count, le);
  if (offsets.size() != lengths.size()) {
    return {};
  }
  std::vector<std::uint8_t> payload;
  for (std::size_t i = 0; i < offsets.size(); ++i) {
    const std::size_t start = offsets[i];
    const std::size_t len = lengths[i];
    if (start + len > bytes.size()) {
      return {};
    }
    payload.insert(payload.end(), bytes.begin() + static_cast<std::ptrdiff_t>(start),
                   bytes.begin() + static_cast<std::ptrdiff_t>(start + len));
  }
  return payload;
}

std::vector<std::uint8_t> png_idat(const std::vector<std::uint8_t>& bytes) {
  if (bytes.size() < 8 || bytes[0] != 0x89 || bytes[1] != 'P') {
    return {};
  }
  std::vector<std::uint8_t> idat;
  std::size_t i = 8;
  while (i + 12 <= bytes.size()) {
    const std::uint32_t len = (static_cast<std::uint32_t>(bytes[i]) << 24) |
                              (static_cast<std::uint32_t>(bytes[i + 1]) << 16) |
                              (static_cast<std::uint32_t>(bytes[i + 2]) << 8) |
                              static_cast<std::uint32_t>(bytes[i + 3]);
    if (i + 12 + len > bytes.size()) {
      return {};
    }
    const char type[4] = {static_cast<char>(bytes[i + 4]),
                          static_cast<char>(bytes[i + 5]),
                          static_cast<char>(bytes[i + 6]),
                          static_cast<char>(bytes[i + 7])};
    if (type[0] == 'I' && type[1] == 'D' && type[2] == 'A' && type[3] == 'T') {
      idat.insert(idat.end(), bytes.begin() + static_cast<std::ptrdiff_t>(i + 8),
                  bytes.begin() + static_cast<std::ptrdiff_t>(i + 8 + len));
    }
    i += 12 + len;
  }
  return idat;
}

std::vector<std::uint8_t> webp_vp8l(const std::vector<std::uint8_t>& bytes) {
  if (bytes.size() < 12 || bytes[0] != 'R' || bytes[8] != 'W') {
    return {};
  }
  std::size_t i = 12;
  while (i + 8 <= bytes.size()) {
    const char type[4] = {static_cast<char>(bytes[i]),
                          static_cast<char>(bytes[i + 1]),
                          static_cast<char>(bytes[i + 2]),
                          static_cast<char>(bytes[i + 3])};
    const std::uint32_t len = static_cast<std::uint32_t>(bytes[i + 4]) |
                              (static_cast<std::uint32_t>(bytes[i + 5]) << 8) |
                              (static_cast<std::uint32_t>(bytes[i + 6]) << 16) |
                              (static_cast<std::uint32_t>(bytes[i + 7]) << 24);
    const std::size_t data = i + 8;
    if (data + len > bytes.size()) {
      return {};
    }
    if ((type[0] == 'V' && type[1] == 'P' && type[2] == '8' &&
         (type[3] == ' ' || type[3] == 'L')) ||
        (type[0] == 'V' && type[1] == 'P' && type[2] == '8' && type[3] == 'L')) {
      return {bytes.begin() + static_cast<std::ptrdiff_t>(data),
              bytes.begin() + static_cast<std::ptrdiff_t>(data + len)};
    }
    i = data + len + (len % 2);
  }
  return {};
}

std::vector<std::uint8_t> jpeg_sos(const std::vector<std::uint8_t>& bytes) {
  for (std::size_t i = 0; i + 1 < bytes.size(); ++i) {
    if (bytes[i] == 0xFF && bytes[i + 1] == 0xDA) {
      return {bytes.begin() + static_cast<std::ptrdiff_t>(i), bytes.end()};
    }
  }
  return {};
}

std::uint32_t be_u32(const std::vector<std::uint8_t>& bytes, std::size_t off) {
  if (off + 3 >= bytes.size()) {
    return 0;
  }
  return (static_cast<std::uint32_t>(bytes[off]) << 24) |
         (static_cast<std::uint32_t>(bytes[off + 1]) << 16) |
         (static_cast<std::uint32_t>(bytes[off + 2]) << 8) |
         static_cast<std::uint32_t>(bytes[off + 3]);
}

std::uint64_t be_u64(const std::vector<std::uint8_t>& bytes, std::size_t off) {
  return (static_cast<std::uint64_t>(be_u32(bytes, off)) << 32) |
         be_u32(bytes, off + 4);
}

bool fourcc_eq(const std::vector<std::uint8_t>& bytes, std::size_t off,
               const char* tag) {
  return off + 3 < bytes.size() && bytes[off] == static_cast<std::uint8_t>(tag[0]) &&
         bytes[off + 1] == static_cast<std::uint8_t>(tag[1]) &&
         bytes[off + 2] == static_cast<std::uint8_t>(tag[2]) &&
         bytes[off + 3] == static_cast<std::uint8_t>(tag[3]);
}

void collect_mdat(const std::vector<std::uint8_t>& bytes, std::size_t start,
                  std::size_t end, std::vector<std::uint8_t>& out) {
  std::size_t i = start;
  while (i + 8 <= end) {
    std::uint64_t box = be_u32(bytes, i);
    std::size_t header = 8;
    if (box == 1) {
      if (i + 16 > end) {
        return;
      }
      box = be_u64(bytes, i + 8);
      header = 16;
    } else if (box == 0) {
      box = end - i;
    }
    if (box < header || i + box > end) {
      return;
    }
    if (fourcc_eq(bytes, i + 4, "mdat")) {
      out.insert(out.end(),
                 bytes.begin() + static_cast<std::ptrdiff_t>(i + header),
                 bytes.begin() + static_cast<std::ptrdiff_t>(i + box));
    } else if (fourcc_eq(bytes, i + 4, "moov") ||
               fourcc_eq(bytes, i + 4, "trak") ||
               fourcc_eq(bytes, i + 4, "mdia") ||
               fourcc_eq(bytes, i + 4, "minf") ||
               fourcc_eq(bytes, i + 4, "stbl")) {
      collect_mdat(bytes, i + header, i + box, out);
    }
    i += static_cast<std::size_t>(box);
  }
}

// ISO BMFF / QuickTime media payload: concatenated `mdat` box contents.
std::vector<std::uint8_t> iso_mdat(const std::vector<std::uint8_t>& bytes) {
  std::vector<std::uint8_t> out;
  collect_mdat(bytes, 0, bytes.size(), out);
  return out;
}

bool looks_like_qt(const std::vector<std::uint8_t>& bytes) {
  return bytes.size() >= 8 &&
         (fourcc_eq(bytes, 4, "ftyp") || fourcc_eq(bytes, 4, "moov") ||
          fourcc_eq(bytes, 4, "mdat") || fourcc_eq(bytes, 4, "wide") ||
          fourcc_eq(bytes, 4, "free"));
}

std::vector<std::uint8_t> image_payload(const std::filesystem::path& path) {
  const auto bytes = read_bytes(path);
  if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8) {
    return jpeg_sos(bytes);
  }
  if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P') {
    return png_idat(bytes);
  }
  if (bytes.size() >= 12 && bytes[0] == 'R' && bytes[8] == 'W') {
    return webp_vp8l(bytes);
  }
  if (looks_like_qt(bytes)) {
    return iso_mdat(bytes);
  }
  return tiff_strips(bytes);
}

bool decision_has_format(const umm::StorageDecision& decision,
                         std::string_view format) {
  for (const std::string& item : decision.formats) {
    if (item == format) {
      return true;
    }
  }
  return false;
}

std::filesystem::path work_dir() {
  const auto dir = std::filesystem::temp_directory_path() / "umm-write-tests";
  std::filesystem::create_directories(dir);
  return dir;
}

std::filesystem::path copy_fixture(const std::filesystem::path& source,
                                   const std::string& name) {
  const auto dest = work_dir() / name;
  std::filesystem::copy_file(
      source, dest, std::filesystem::copy_options::overwrite_existing);
  return dest;
}

umm::WriteOptions opts(const std::string& backend) {
  umm::WriteOptions options;
  options.backend = backend;
  return options;
}

umm::WriteOptions opts_embedded(const std::string& backend) {
  umm::WriteOptions options;
  options.backend = backend;
  options.policy = umm::StoragePolicy::embedded_only;
  return options;
}

umm::ReadOptions ropts(const std::string& backend) {
  umm::ReadOptions options;
  options.backend = backend;
  return options;
}

const std::vector<std::string>* as_list(const umm::PropertyValue& property) {
  return std::get_if<std::vector<std::string>>(&property.value.data);
}

const umm::LangAlt* as_lang(const umm::PropertyValue& property) {
  return std::get_if<umm::LangAlt>(&property.value.data);
}

using MakerEntries = std::multiset<std::pair<std::string, std::string>>;

MakerEntries maker_entries(const std::vector<umm::BaseEntry>& entries) {
  MakerEntries result;
  for (const auto& entry : entries) {
    if (entry.key.key.find("MakerNote") != std::string::npos ||
        entry.key.key.find("Canon") != std::string::npos) {
      result.emplace(entry.key.key, entry.value);
    }
  }
  return result;
}

int test_maker_entries() {
  const std::vector<umm::BaseEntry> before = {
      {{"Exif", "Exif.Canon.0x0000"}, "", "first"},
      {{"Exif", "Exif.Canon.0x0000"}, "", "second"},
      {{"Exif", "Exif.Canon.0x0000"}, "", "second"},
      {{"Xmp", "Xmp.dc.title"}, "", "unrelated"}};
  auto after = before;
  std::swap(after[0], after[1]);
  after[3].value = "changed";
  const auto expected = maker_entries(before);
  if (expected.size() != 3 || maker_entries(after) != expected) {
    return fail("MakerNote multiset rejected reordered entries");
  }
  after.erase(after.begin() + 2);
  if (maker_entries(after) == expected) {
    return fail("MakerNote multiset missed a removed duplicate");
  }
  after = before;
  after[1].value = "changed";
  if (maker_entries(after) == expected) {
    return fail("MakerNote multiset missed an altered value");
  }
  after = before;
  after.push_back(before[1]);
  if (maker_entries(after) == expected) {
    return fail("MakerNote multiset missed an added duplicate");
  }
  return 0;
}

int test_payload(const std::string& backend, const char* folder,
                 const char* ext) {
  const auto file = copy_fixture(raw_stem(folder, "minimal", ext),
                                 backend + "-payload" + ext);
  const auto before = image_payload(file);
  if (before.empty()) {
    return fail("payload fixture missing image data");
  }
  umm::Metadata metadata;
  if (!metadata.setHeadline("payload-test").ok()) {
    return fail("setHeadline");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "payload write failed: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  const auto after = image_payload(file);
  if (before != after) {
    return fail("image payload changed after metadata write");
  }
  return 0;
}

int test_unknown(const std::string& backend) {
  const auto file = copy_fixture(raw_jpeg("unknown-tags.jpg"),
                                 backend + "-unknown.jpg");
  umm::Backend* raw = umm::BackendManager::instance().get(backend);
  if (!raw) {
    return fail("unknown-tags missing backend");
  }
  const auto before = raw->readBase(file);
  if (!before.ok()) {
    return fail("unknown-tags read before write");
  }
  const auto widget =
      base_value_of(before.value(), "Xmp.libummtest.UnknownWidget");
  const auto exif = base_value_of(before.value(), "Exif.Image.LibummUnknownExif");
  umm::Metadata metadata;
  if (!metadata.setHeadline("unrelated").ok()) {
    return fail("setHeadline unrelated");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "unknown write failed: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  const auto after = raw->readBase(file);
  if (!after.ok()) {
    return fail("unknown-tags read after write");
  }
  if (widget && base_value_of(after.value(), "Xmp.libummtest.UnknownWidget") !=
                    widget) {
    return fail("unknown XMP tag was altered");
  }
  if (exif && base_value_of(after.value(), "Exif.Image.LibummUnknownExif") !=
                  exif) {
    return fail("unknown EXIF tag was altered");
  }
  if (!widget && !exif) {
    // Still require at least one vendor key to survive if present under
    // another name.
    bool any = false;
    for (const auto& entry : after.value().entries) {
      if (entry.value.find("vendor-widget") != std::string::npos ||
          entry.value.find("vendor-exif") != std::string::npos) {
        any = true;
      }
    }
    if (!any) {
      return fail("vendor tags missing after unrelated write");
    }
  }
  const auto makernote = raw_jpeg("makernote.jpg");
  const bool have_makernote = std::filesystem::exists(makernote);
#ifdef UMM_TIER_B
  if (!have_makernote) {
    return fail("Tier B makernote.jpg missing");
  }
#endif
  if (have_makernote) {
    const auto mn = copy_fixture(makernote, backend + "-makernote.jpg");
    const auto mn_before = raw->readBase(mn);
    if (!mn_before.ok()) {
      return fail("makernote read before write");
    }
    const auto maker_before = maker_entries(mn_before.value().entries);
    if (maker_before.empty()) {
      return fail("makernote sample has no MakerNote tags");
    }
    umm::Metadata extra;
    if (!extra.setHeadline("unrelated-mn").ok()) {
      return fail("makernote setHeadline");
    }
    const auto mn_written = umm::write(mn, extra, opts(backend));
    if (!mn_written.ok()) {
      std::fprintf(stderr, "makernote write failed: %s (%s)\n",
                   mn_written.error().message.c_str(),
                   mn_written.error().detail.c_str());
      return fail("makernote write failed");
    }
    const auto mn_after = raw->readBase(mn);
    if (!mn_after.ok()) {
      return fail("makernote read after write");
    }
    const auto maker_after = maker_entries(mn_after.value().entries);
    if (maker_before != maker_after) {
      for (const auto& entry : maker_before) {
        if (maker_before.count(entry) != maker_after.count(entry)) {
          std::fprintf(stderr, "MakerNote key altered: %s\n",
                       entry.first.c_str());
          return fail("makernote tags were altered");
        }
      }
      return fail("makernote tags were added");
    }
  }
  return 0;
}

int test_atomicity(const std::string& backend, const char* folder,
                   const char* ext) {
  const auto file = copy_fixture(raw_stem(folder, "minimal", ext),
                                 backend + "-atomic" + ext);
  const auto before = read_bytes(file);
  umm::internal::set_atomic_write_fault_for_test(
      umm::internal::AtomicWriteFault::before_rename);
  umm::Metadata metadata;
  (void)metadata.setHeadline("atomic-should-not-commit");
  const auto written = umm::write(file, metadata, opts(backend));
  umm::internal::set_atomic_write_fault_for_test(
      umm::internal::AtomicWriteFault::none);
  if (written.ok()) {
    return fail("injected atomic failure succeeded");
  }
  if (read_bytes(file) != before) {
    return fail("injected atomic failure mutated the original");
  }
  return 0;
}

int test_encoding(const std::string& backend,
                  const std::vector<std::string>& readers, const char* folder,
                  const char* ext) {
  static constexpr char8_t kJurgen[] = {
      'J', 0xC3, 0xBC, 'r', 'g', 'e', 'n', ' ', 'M', 0xC3, 0xBC, 'l', 'l',
      'e', 'r', 0};
  static constexpr char8_t kCafe[] = {
      'c', 'a', 'f', 0xC3, 0xA9, ' ', 0xE2, 0x80, 0x94, ' ', 0xE6, 0x97,
      0xA5, 0xE6, 0x9C, 0xAC, 0xE8, 0xAA, 0x9E, 0};
  const std::string jurgen = raw_from_u8(kJurgen);
  const std::string cafe = raw_from_u8(kCafe);

  const auto file = copy_fixture(raw_stem(folder, "minimal", ext),
                                 backend + "-encoding" + ext);
  umm::Metadata metadata;
  if (!metadata.setCreator({jurgen}).ok()) {
    return fail("set unicode creator");
  }
  umm::LangAlt description;
  description.emplace("x-default", cafe);
  if (!metadata.setDescription(description).ok()) {
    return fail("set unicode description");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "encoding write failed: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  for (const std::string& reader : readers) {
    const auto read = umm::read(file, ropts(reader));
    if (!read.ok()) {
      std::fprintf(stderr, "encoding read (%s) failed: %s\n", reader.c_str(),
                   read.error().message.c_str());
      return 1;
    }
    const auto creator = read.value().creator();
    const auto desc = read.value().description();
    const auto* names = creator ? as_list(*creator) : nullptr;
    const auto* lang = desc ? as_lang(*desc) : nullptr;
    if (!names || names->empty() || names->front() != jurgen) {
      std::fprintf(stderr, "encoding creator mismatch via %s\n", reader.c_str());
      return 1;
    }
    if (!lang) {
      return fail("encoding description missing");
    }
    const auto it = lang->find("x-default");
    const std::string text =
        it != lang->end() ? it->second : lang->begin()->second;
    if (text.find(cafe) == std::string::npos) {
      std::fprintf(stderr, "encoding description mismatch via %s\n",
                   reader.c_str());
      return 1;
    }
  }

  const std::string uname = std::string("\xC3\xBC""b\xC3\xBCng-write") + ext;
  const auto unicode_path =
      work_dir() / std::filesystem::path(std::u8string(
                       reinterpret_cast<const char8_t*>(uname.c_str())));
  std::filesystem::copy_file(
      raw_stem(folder, "minimal", ext), unicode_path,
      std::filesystem::copy_options::overwrite_existing);
  const auto unicode_written =
      umm::write(unicode_path, metadata, opts(backend));
  if (!unicode_written.ok()) {
    std::fprintf(stderr, "unicode path write failed: %s (%s)\n",
                 unicode_written.error().message.c_str(),
                 unicode_written.error().detail.c_str());
    return 1;
  }
  const auto unicode_read = umm::read(unicode_path, ropts(backend));
  if (!unicode_read.ok()) {
    return fail("unicode path read failed");
  }
  const auto u_creator = unicode_read.value().creator();
  const auto* u_names = u_creator ? as_list(*u_creator) : nullptr;
  if (!u_names || u_names->front() != jurgen) {
    return fail("unicode path creator mismatch");
  }
  return 0;
}

int test_roundtrip(const std::string& backend,
                   const std::vector<std::string>& readers, const char* folder,
                   const char* ext) {
  const auto file = copy_fixture(raw_stem(folder, "full-agreeing", ext),
                                 backend + "-roundtrip" + ext);
  const auto original = umm::read(file, ropts(backend));
  if (!original.ok()) {
    return fail("roundtrip initial read");
  }
  umm::Metadata metadata = original.value();
  umm::LangAlt description;
  description.emplace("x-default", "Updated description");
  if (!metadata.setDescription(description).ok()) {
    return fail("roundtrip setDescription");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "roundtrip write failed: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  bool saw_xmp = false;
  bool saw_iim = false;
  bool saw_exif = false;
  for (const umm::BaseKey& key : written.value().written) {
    if (key.key == "Xmp.dc.description") {
      saw_xmp = true;
    }
    if (key.key == "Iptc.Application2.Caption") {
      saw_iim = true;
    }
    if (key.key == "Exif.Image.ImageDescription") {
      saw_exif = true;
    }
  }
  const bool want_xmp = decision_has_format(written.value().decision, "XMP");
  const bool want_iim =
      decision_has_format(written.value().decision, "IPTC-IIM");
  const bool want_exif = decision_has_format(written.value().decision, "EXIF");
  if (want_xmp != saw_xmp || want_iim != saw_iim || want_exif != saw_exif) {
    return fail("roundtrip WriteReport families do not match storage decision");
  }
  if (written.value().written.empty()) {
    return fail("roundtrip silently dropped description");
  }
  for (const std::string& reader : readers) {
    const auto read = umm::read(file, ropts(reader));
    if (!read.ok()) {
      std::fprintf(stderr, "roundtrip read (%s) failed: %s\n", reader.c_str(),
                   read.error().message.c_str());
      return 1;
    }
    const auto desc = read.value().description();
    const auto* lang = desc ? as_lang(*desc) : nullptr;
    if (!lang) {
      return fail("roundtrip description missing");
    }
    const auto it = lang->find("x-default");
    const std::string text =
        it != lang->end() ? it->second : lang->begin()->second;
    if (text.find("Updated description") == std::string::npos) {
      return fail("roundtrip description not updated");
    }
    const auto creator = read.value().creator();
    const auto* names = creator ? as_list(*creator) : nullptr;
    if (!names || names->empty() || names->front() != "Agreeing Creator") {
      return fail("roundtrip creator changed");
    }
  }
  return 0;
}

umm::Structure location_gps(double lat, double lon,
                            std::optional<double> alt = {}) {
  umm::Structure loc;
  loc.emplace("gpsLatitude", umm::Value{lat});
  loc.emplace("gpsLongitude", umm::Value{lon});
  if (alt) {
    loc.emplace("gpsAltitude", umm::Value{std::fabs(*alt)});
    loc.emplace("gpsAltitudeRef", umm::Value{std::int64_t{*alt < 0 ? 1 : 0}});
  }
  return loc;
}

bool location_gps_is(const umm::Metadata& metadata, double lat, double lon) {
  const auto loc = metadata.locationCreated();
  const auto* list =
      loc ? std::get_if<std::vector<umm::Structure>>(&loc->value.data) : nullptr;
  if (!list || list->empty()) {
    return false;
  }
  const auto la = list->front().find("gpsLatitude");
  const auto lo = list->front().find("gpsLongitude");
  if (la == list->front().end() || lo == list->front().end()) {
    return false;
  }
  const auto* lat_n = std::get_if<double>(&la->second.data);
  const auto* lon_n = std::get_if<double>(&lo->second.data);
  return lat_n && lon_n && std::fabs(*lat_n - lat) <= 1e-4 &&
         std::fabs(*lon_n - lon) <= 1e-4;
}

int test_png_gps_write(const std::string& backend) {
  const auto file =
      copy_fixture(raw_stem("png", "minimal", ".png"), backend + "-png-gps.png");
  umm::Metadata metadata;
  if (!metadata.setLocationCreated({location_gps(37.7749, -122.4194)}).ok()) {
    return fail("setLocationCreated png gps");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "png gps write failed: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  bool saw_xmp = false;
  bool saw_exif = false;
  for (const umm::BaseKey& key : written.value().written) {
    if (key.key == "Xmp.exif.GPSLatitude") {
      saw_xmp = true;
    }
    if (key.key == "Exif.GPSInfo.GPSLatitude") {
      saw_exif = true;
    }
  }
  if (!saw_xmp) {
    return fail("png gps write dropped XMP GPS");
  }
  const bool want_exif =
      decision_has_format(written.value().decision, "EXIF");
  if (want_exif != saw_exif) {
    return fail("png gps EXIF write did not follow capability formats");
  }
  const auto read = umm::read(file, ropts(backend));
  if (!read.ok() || !location_gps_is(read.value(), 37.7749, -122.4194)) {
    return fail("png gps write was not readable");
  }
  return 0;
}

int test_webp_no_iptc_write(const std::string& backend) {
  const auto file = copy_fixture(raw_stem("webp", "minimal", ".webp"),
                                 backend + "-webp-creator.webp");
  umm::Metadata metadata;
  if (!metadata.setCreator({"WebP Creator"}).ok()) {
    return fail("setCreator webp");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "webp creator write failed: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  bool saw_xmp = false;
  bool saw_exif = false;
  bool saw_iptc = false;
  for (const umm::BaseKey& key : written.value().written) {
    if (key.family == "Xmp") {
      saw_xmp = true;
    }
    if (key.family == "Exif") {
      saw_exif = true;
    }
    if (key.family == "Iptc") {
      saw_iptc = true;
    }
  }
  if (!saw_xmp || !saw_exif) {
    return fail("webp creator write dropped XMP or EXIF");
  }
  if (saw_iptc || decision_has_format(written.value().decision, "IPTC-IIM")) {
    return fail("webp creator write listed IPTC");
  }
  const auto read = umm::read(file, ropts(backend));
  if (!read.ok() || !read.value().creator()) {
    return fail("webp creator write was not readable");
  }
  return 0;
}

umm::Value lang_value(const std::string& text) {
  umm::Value value;
  value.data = umm::LangAlt{{"x-default", text}};
  return value;
}

umm::Value creator_value(const std::string& name) {
  umm::Value name_value;
  name_value.data = umm::LangAlt{{"x-default", name}};
  umm::Structure entity;
  entity.emplace("name", std::move(name_value));
  umm::Value value;
  value.data = std::vector<umm::Structure>{std::move(entity)};
  return value;
}

bool lang_is(const umm::Metadata& metadata, std::string_view id,
             std::string_view expected) {
  const auto property = metadata.get(id);
  const auto* lang = property ? as_lang(*property) : nullptr;
  if (!lang) {
    return false;
  }
  const auto it = lang->find("x-default");
  const std::string text =
      it != lang->end() ? it->second : lang->begin()->second;
  return text.find(std::string(expected)) != std::string::npos;
}

int test_avif_exiv2_embedded_rejected() {
  umm::Backend* backend = umm::BackendManager::instance().get("exiv2");
  if (!backend || !backend->availability().available) {
    return 0;
  }
  const auto file =
      copy_fixture(raw_stem("avif", "minimal", ".avif"), "exiv2-avif.avif");
  umm::Metadata metadata;
  if (!metadata.setHeadline("nope").ok()) {
    return fail("exiv2 avif setHeadline");
  }
  const auto written = umm::write(file, metadata, opts_embedded("exiv2"));
  if (written.ok() ||
      written.error().code != umm::ErrorCode::unsupported_capability) {
    return fail("exiv2 AVIF embedded_only must be unsupported_capability");
  }
  return 0;
}

int test_avif_exiftool_embedded() {
  umm::Backend* backend = umm::BackendManager::instance().get("exiftool");
  if (!backend || !backend->availability().available) {
    return 0;
  }
  const auto file = copy_fixture(raw_stem("avif", "minimal", ".avif"),
                                 "exiftool-avif-embedded.avif");
  umm::Metadata metadata;
  if (!metadata.setHeadline("AVIF headline").ok()) {
    return fail("avif setHeadline");
  }
  if (!metadata.setLocationCreated({location_gps(37.7749, -122.4194)}).ok()) {
    return fail("avif setLocationCreated gps");
  }
  const auto written = umm::write(file, metadata, opts_embedded("exiftool"));
  if (!written.ok()) {
    std::fprintf(stderr, "avif embedded write failed: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  if (written.value().decision.method != umm::StorageDecision::Method::embedded ||
      written.value().decision.backend != "exiftool") {
    return fail("avif embedded_only decision");
  }
  bool saw_xmp = false;
  bool saw_exif = false;
  for (const umm::BaseKey& key : written.value().written) {
    if (key.family == "Xmp") {
      saw_xmp = true;
    }
    if (key.family == "Exif") {
      saw_exif = true;
    }
  }
  if (!saw_xmp || !saw_exif) {
    return fail("avif embedded write dropped XMP or EXIF");
  }
  for (const umm::BaseKey& key : written.value().written) {
    if (key.family == "Iptc") {
      return fail("avif embedded write listed IPTC");
    }
  }
  if (decision_has_format(written.value().decision, "IPTC-IIM")) {
    return fail("avif embedded write listed IPTC");
  }
  const auto round = umm::read(file, ropts("exiftool"));
  if (!round.ok() || !round.value().headline() ||
      !location_gps_is(round.value(), 37.7749, -122.4194)) {
    return fail("avif embedded write was not readable via ExifTool");
  }
  umm::Backend* exiv2 = umm::BackendManager::instance().get("exiv2");
  if (exiv2 && exiv2->availability().available) {
    const auto via_exiv2 = umm::read(file, ropts("exiv2"));
    if (!via_exiv2.ok() || !via_exiv2.value().headline()) {
      return fail("avif ExifTool write was not readable via Exiv2");
    }
  }
  return 0;
}

int test_video_exiv2_rejected() {
  umm::Backend* backend = umm::BackendManager::instance().get("exiv2");
  if (!backend || !backend->availability().available) {
    return 0;
  }
  const auto file =
      copy_fixture(raw_stem("video", "minimal", ".mp4"), "exiv2-video.mp4");
  umm::Metadata metadata;
  if (!metadata.set("iptc.video.title", lang_value("nope")).ok()) {
    return fail("exiv2 video set title");
  }
  const auto written = umm::write(file, metadata, opts("exiv2"));
  if (written.ok() ||
      written.error().code != umm::ErrorCode::unsupported_capability) {
    return fail("exiv2 video write must be unsupported_capability");
  }
  return 0;
}

int test_video_container(const char* ext) {
  const std::string backend = "exiftool";
  const auto file = copy_fixture(raw_stem("video", "minimal", ext),
                                 std::string("exiftool-video") + ext);
  const auto before_bytes = read_bytes(file);
  const auto before_payload = image_payload(file);
  const bool have_payload = !before_payload.empty();
  if (!have_payload && std::string_view(ext) != ".mov") {
    return fail("video mdat payload missing");
  }

  umm::WriteOptions dry = opts(backend);
  dry.dry_run = true;
  umm::Metadata preview;
  if (!preview.set("iptc.video.title", lang_value("Dry Title")).ok()) {
    return fail("video dry set title");
  }
  const auto dry_written = umm::write(file, preview, dry);
  if (!dry_written.ok()) {
    return fail("video dry-run write");
  }
  if (!decision_has_format(dry_written.value().decision, "XMP") ||
      !decision_has_format(dry_written.value().decision, "QuickTime")) {
    return fail("video dry-run formats");
  }
  if (read_bytes(file) != before_bytes) {
    return fail("video dry-run mutated file");
  }

  umm::Metadata metadata;
  if (!metadata.set("iptc.video.title", lang_value("Written Title")).ok() ||
      !metadata.set("iptc.video.description", lang_value("Written description"))
           .ok() ||
      !metadata.set("iptc.video.creator", creator_value("Written Creator"))
           .ok()) {
    return fail("video set descriptive");
  }
  umm::DateTime when;
  when.year = 2020;
  when.month = 1;
  when.day = 2;
  when.hour = 3;
  when.minute = 4;
  when.second = 5;
  umm::Value date_value;
  date_value.data = when;
  if (!metadata.set("iptc.video.dateCreated", date_value).ok()) {
    return fail("video set date");
  }
  if (!metadata
           .set("iptc.video.locationShot",
                umm::Value{std::vector<umm::Structure>{
                    location_gps(37.7749, -122.4194, 10.0)}})
           .ok()) {
    return fail("video set locationShot gps");
  }

  umm::internal::set_atomic_write_fault_for_test(
      umm::internal::AtomicWriteFault::before_rename);
  const auto failed = umm::write(file, metadata, opts(backend));
  umm::internal::set_atomic_write_fault_for_test(
      umm::internal::AtomicWriteFault::none);
  if (failed.ok()) {
    return fail("video injected atomic failure succeeded");
  }
  if (read_bytes(file) != before_bytes) {
    return fail("video injected atomic failure mutated the original");
  }

  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "video write failed (%s): %s (%s)\n", ext,
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  bool saw_title_xmp = false;
  bool saw_title_qt = false;
  bool saw_gps_qt = false;
  bool saw_gps_xmp = false;
  bool saw_exif = false;
  for (const umm::BaseKey& key : written.value().written) {
    if (key.key == "Xmp.dc.title") {
      saw_title_xmp = true;
    }
    if (key.key == "QuickTime.Title" || key.key == "QuickTime.Keys.Title") {
      saw_title_qt = true;
    }
    if (key.key.find("GPSCoordinates") != std::string::npos ||
        key.key.find("location.ISO6709") != std::string::npos) {
      saw_gps_qt = true;
    }
    if (key.key == "Xmp.Iptc4xmpExt.LocationCreated") {
      saw_gps_xmp = true;
    }
    if (key.family == "Exif") {
      saw_exif = true;
    }
  }
  if (!saw_title_xmp || !saw_title_qt || !saw_gps_xmp) {
    return fail("video WriteReport missing QuickTime/XMP");
  }
  if (!saw_gps_qt) {
    return fail("locationShot GPS must downcast QuickTime GPS by default");
  }
  if (saw_exif || decision_has_format(written.value().decision, "EXIF")) {
    return fail("video write listed EXIF");
  }
  if (written.value().decision.backend != "exiftool") {
    return fail("video write backend");
  }
  if (have_payload && image_payload(file) != before_payload) {
    return fail("video mdat payload changed after metadata write");
  }

  const auto round = umm::read(file, ropts(backend));
  if (!round.ok()) {
    std::fprintf(stderr, "video read-back failed (%s): %s\n", ext,
                 round.error().message.c_str());
    return 1;
  }
  if (!lang_is(round.value(), "iptc.video.title", "Written Title") ||
      !lang_is(round.value(), "iptc.video.description",
               "Written description")) {
    return fail("video title/description round-trip");
  }
  const auto creator = round.value().get("iptc.video.creator");
  const auto* entities =
      creator ? std::get_if<std::vector<umm::Structure>>(&creator->value.data)
              : nullptr;
  if (!entities || entities->empty()) {
    return fail("video creator round-trip shape");
  }
  const auto name = entities->front().find("name");
  const auto* name_lang =
      name == entities->front().end()
          ? nullptr
          : std::get_if<umm::LangAlt>(&name->second.data);
  if (!name_lang || name_lang->count("x-default") == 0 ||
      name_lang->at("x-default") != "Written Creator") {
    return fail("video creator round-trip name");
  }
  const auto date = round.value().get("iptc.video.dateCreated");
  const auto* dt = date ? std::get_if<umm::DateTime>(&date->value.data) : nullptr;
  if (!dt || dt->year != 2020 || dt->month != 1 || dt->day != 2) {
    return fail("video date round-trip");
  }
  if (!location_gps_is(round.value(), 37.7749, -122.4194)) {
    return fail("video gps round-trip");
  }

  umm::Backend* exiv2 = umm::BackendManager::instance().get("exiv2");
  if (exiv2 && exiv2->availability().available) {
    const auto exiv2_read = umm::read(file, ropts("exiv2"));
    if (exiv2_read.ok()) {
      (void)exiv2_read.value().locationCreated();
    }
  }

  static constexpr char8_t kCafe[] = {
      'c', 'a', 'f', 0xC3, 0xA9, ' ', 0xE2, 0x80, 0x94, ' ', 0xE6, 0x97,
      0xA5, 0xE6, 0x9C, 0xAC, 0xE8, 0xAA, 0x9E, 0};
  const std::string cafe = raw_from_u8(kCafe);
  umm::Metadata unicode;
  if (!unicode.set("iptc.video.title", lang_value(cafe)).ok()) {
    return fail("video unicode title");
  }
  const std::string uname = std::string("\xC3\xBC""b\xC3\xBCng-video") + ext;
  const auto unicode_path =
      work_dir() / std::filesystem::path(std::u8string(
                       reinterpret_cast<const char8_t*>(uname.c_str())));
  std::filesystem::copy_file(
      raw_stem("video", "minimal", ext), unicode_path,
      std::filesystem::copy_options::overwrite_existing);
  const auto unicode_written = umm::write(unicode_path, unicode, opts(backend));
  if (!unicode_written.ok()) {
    std::fprintf(stderr, "video unicode write failed: %s (%s)\n",
                 unicode_written.error().message.c_str(),
                 unicode_written.error().detail.c_str());
    return 1;
  }
  const auto unicode_read = umm::read(unicode_path, ropts(backend));
  if (!unicode_read.ok() ||
      !lang_is(unicode_read.value(), "iptc.video.title", cafe)) {
    return fail("video unicode round-trip");
  }
  return 0;
}

int test_video_write() {
  umm::Backend* backend = umm::BackendManager::instance().get("exiftool");
  if (!backend || !backend->availability().available) {
    return 0;
  }
  if (const int rc = test_video_container(".mp4"); rc != 0) {
    return rc;
  }
  return test_video_container(".mov");
}

bool id_ends(std::string_view id, std::string_view suffix) {
  return id.size() >= suffix.size() &&
         id.substr(id.size() - suffix.size()) == suffix;
}

std::string_view xmp_local_name(std::string_view property) {
  const auto colon = property.rfind(':');
  if (colon == std::string_view::npos) {
    return property;
  }
  return property.substr(colon + 1);
}

std::string sample_struct_field_name(const umm::PropertyDef& def) {
  const std::string_view local =
      xmp_local_name(def.representations.xmp_property);
  std::string first;
  std::string named;
  std::string titled;
  std::string city;
  std::string cvid;
  auto consider = [&](std::string_view from, std::string_view to) {
    if (to.empty()) {
      return;
    }
    if (first.empty()) {
      first = std::string(to);
    }
    if (from == "cvId" || to == "CvId") {
      cvid = std::string(to);
    }
    if (from == "city" || to == "City") {
      city = std::string(to);
    }
    if (from == "title") {
      titled = std::string(to);
    }
    if (from == "name" && to.find("Copyright") == std::string_view::npos &&
        to.find("Licensor") == std::string_view::npos) {
      named = std::string(to);
    }
  };
  for (const umm::internal::ExifToolStructFieldAlias& row :
       umm::internal::kExifToolStructFieldAliases) {
    if (row.xmp_local == local) {
      consider(row.from_field, row.to_field);
    }
  }
  for (const umm::internal::StructFieldRepresentation& row :
       umm::internal::kStructFieldRepresentations) {
    if (row.struct_name == local) {
      consider(row.struct_property, row.et_tag);
    }
  }
  if (!named.empty()) {
    return named;
  }
  if (!titled.empty()) {
    return titled;
  }
  if (!city.empty()) {
    return city;
  }
  if (!cvid.empty()) {
    return cvid;
  }
  if (!first.empty()) {
    return first;
  }
  return "Name";
}

umm::Value sample_video_value(const umm::PropertyDef& def) {
  umm::Value value;
  switch (def.datatype) {
    case umm::Datatype::lang_alt:
      value.data = umm::LangAlt{{"x-default", "Shape text"}};
      return value;
    case umm::Datatype::date_time: {
      umm::DateTime when;
      when.year = 2020;
      when.month = 1;
      when.day = 2;
      when.hour = 3;
      when.minute = 4;
      when.second = 5;
      value.data = when;
      return value;
    }
    case umm::Datatype::text_list:
      value.data = std::vector<std::string>{"Shape text"};
      return value;
    case umm::Datatype::integer:
      value.data = id_ends(def.id, "orientation") ? std::int64_t{1}
                                                  : std::int64_t{42};
      return value;
    case umm::Datatype::real:
      value.data = 4.0;
      return value;
    case umm::Datatype::boolean:
      value.data = true;
      return value;
    case umm::Datatype::structure:
    case umm::Datatype::structure_list: {
      umm::Structure fields;
      if (def.id == "iptc.photo.locationCreated") {
        fields.emplace("city", umm::Value{std::string("Shape City")});
      } else if (id_ends(def.id, "digitalSourceType") ||
          id_ends(def.id, "modelReleaseStatus") ||
          id_ends(def.id, "propertyReleaseStatus") ||
          id_ends(def.id, "genre") ||
          id_ends(def.id, "cvTermAboutTheContent") ||
          id_ends(def.id, "cvTermAboutImage") ||
          id_ends(def.id, "contentWarning") ||
          id_ends(def.id, "workflowTag")) {
        fields.emplace("CvId", umm::Value{std::string("http://example.com/cv/shape")});
      } else if (id_ends(def.id, "dataDisplayedOnScreen")) {
        fields.emplace("RegionText", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "dopesheetLink") ||
                 id_ends(def.id, "transcriptLink") ||
                 id_ends(def.id, "snapshotLink")) {
        fields.emplace("Link", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "episode") || id_ends(def.id, "season") ||
                 id_ends(def.id, "series") || id_ends(def.id, "shotType") ||
                 id_ends(def.id, "personHeard") ||
                 id_ends(def.id, "planningReference") ||
                 id_ends(def.id, "fileFormat") ||
                 id_ends(def.id, "metadataAuthority") ||
                 id_ends(def.id, "metadataEditor") ||
                 id_ends(def.id, "shownEvent") ||
                 id_ends(def.id, "audioCoding") ||
                 id_ends(def.id, "videoCoding")) {
        fields.emplace("Name", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "publicationEvent")) {
        fields.emplace("Name", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "temporalCoverage")) {
        fields.emplace("TempCoverageFrom",
                       umm::Value{std::string("2020-01-02")});
      } else if (id_ends(def.id, "recordingDevice")) {
        fields.emplace("ModelName", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "fileDuration")) {
        fields.emplace("value", umm::Value{std::string("42")});
      } else if (id_ends(def.id, "frameSize")) {
        fields.emplace("w", umm::Value{std::string("16")});
      } else if (def.id == std::string_view("iptc.video.rating") ||
                 id_ends(def.id, "reviewRating")) {
        fields.emplace("RatingValue", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "objectShown")) {
        fields.emplace("AOTitle", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "locationShot") ||
                 id_ends(def.id, "locationShown") ||
                 id_ends(def.id, "locationShownInTheImage")) {
        fields.emplace("City", umm::Value{std::string("Shape City")});
      } else if (id_ends(def.id, "personShown")) {
        fields.emplace("PersonName", umm::Value{std::string("Shape Person")});
      } else if (id_ends(def.id, "productShown")) {
        fields.emplace("ProductName", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "registryEntry")) {
        fields.emplace("RegOrgId", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "embeddedEncodedRightsExpression")) {
        fields.emplace("EncRightsExpr", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "linkedEncodedRightsExpression")) {
        fields.emplace("LinkedRightsExpr", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "licensor")) {
        fields.emplace("LicensorName", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "supplier")) {
        fields.emplace("ImageSupplierName", umm::Value{std::string("Shape Name")});
      } else if (id_ends(def.id, "featuredOrganisation")) {
        fields.emplace("name",
                       umm::Value{umm::LangAlt{{"x-default", "Shape Org"}}});
      } else if (id_ends(def.id, "copyrightOwner")) {
        fields.emplace("CopyrightOwnerName",
                       umm::Value{std::string("Shape Owner")});
      } else {
        fields.emplace(sample_struct_field_name(def),
                       umm::Value{std::string("Shape Name")});
      }
      if (def.datatype == umm::Datatype::structure) {
        value.data = std::move(fields);
      } else {
        value.data = std::vector<umm::Structure>{std::move(fields)};
      }
      return value;
    }
    default:
      if (id_ends(def.id, "displayAspectRatio") ||
          id_ends(def.id, "signalAspectRatio")) {
        value.data = std::string("1.78");
        return value;
      }
      value.data = std::string("Shape text");
      return value;
  }
}

bool value_has_text(const umm::Value& value, const std::string& needle) {
  if (const auto* text = std::get_if<std::string>(&value.data)) {
    return text->find(needle) != std::string::npos;
  }
  if (const auto* alt = std::get_if<umm::LangAlt>(&value.data)) {
    for (const auto& [lang, text] : *alt) {
      if (text.find(needle) != std::string::npos) {
        return true;
      }
    }
    return false;
  }
  if (const auto* list = std::get_if<std::vector<std::string>>(&value.data)) {
    for (const std::string& item : *list) {
      if (item.find(needle) != std::string::npos) {
        return true;
      }
    }
    return false;
  }
  if (const auto* dt = std::get_if<umm::DateTime>(&value.data)) {
    return needle == "2020" && dt->year == 2020;
  }
  if (const auto* number = std::get_if<std::int64_t>(&value.data)) {
    return needle == std::to_string(*number);
  }
  if (const auto* number = std::get_if<double>(&value.data)) {
    return needle == "4" && *number == 4.0;
  }
  if (const auto* flag = std::get_if<bool>(&value.data)) {
    return needle == (*flag ? "true" : "false");
  }
  if (const auto* fields = std::get_if<umm::Structure>(&value.data)) {
    for (const auto& [name, field] : *fields) {
      if (value_has_text(field, needle)) {
        return true;
      }
    }
    return false;
  }
  if (const auto* items = std::get_if<std::vector<umm::Structure>>(&value.data)) {
    for (const umm::Structure& item : *items) {
      umm::Value wrapped;
      wrapped.data = item;
      if (value_has_text(wrapped, needle)) {
        return true;
      }
    }
  }
  return false;
}

std::string sample_needle(const umm::PropertyDef& def) {
  if (def.datatype == umm::Datatype::date_time) {
    return "2020";
  }
  if (def.datatype == umm::Datatype::integer) {
    return id_ends(def.id, "orientation") ? "1" : "42";
  }
  if (def.datatype == umm::Datatype::real) {
    return "4";
  }
  if (def.datatype == umm::Datatype::boolean) {
    return "true";
  }
  if (id_ends(def.id, "displayAspectRatio") ||
      id_ends(def.id, "signalAspectRatio")) {
    return "1.78";
  }
  if (id_ends(def.id, "fileDuration")) {
    return "42";
  }
  if (id_ends(def.id, "temporalCoverage")) {
    return "2020";
  }
  if (id_ends(def.id, "frameSize")) {
    return "16";
  }
  if ((def.datatype == umm::Datatype::structure ||
       def.datatype == umm::Datatype::structure_list) &&
      (id_ends(def.id, "digitalSourceType") ||
       id_ends(def.id, "modelReleaseStatus") ||
       id_ends(def.id, "propertyReleaseStatus") ||
       id_ends(def.id, "genre") ||
       id_ends(def.id, "cvTermAboutTheContent") ||
       id_ends(def.id, "cvTermAboutImage") ||
       id_ends(def.id, "contentWarning") ||
       id_ends(def.id, "workflowTag"))) {
    return "example.com/cv/shape";
  }
  if (id_ends(def.id, "locationCreated") || id_ends(def.id, "locationShot") ||
      id_ends(def.id, "locationShown") ||
      id_ends(def.id, "locationShownInTheImage")) {
    return "Shape City";
  }
  if (id_ends(def.id, "personShown")) {
    return "Shape Person";
  }
  if (id_ends(def.id, "featuredOrganisation")) {
    return "Shape Org";
  }
  if (id_ends(def.id, "copyrightOwner")) {
    return "Shape Owner";
  }
  if (def.datatype == umm::Datatype::structure ||
      def.datatype == umm::Datatype::structure_list) {
    return "Shape Name";
  }
  return "Shape text";
}

bool exiftool_lacks_tag(std::string_view id) {
  // ExifTool 13.59 has no writable tag for these IPTC Video properties.
  // Marker-filtered xmpDM duration properties are not a single ExifTool tag.
  return id == "iptc.video.contentWarning" ||
         id == "iptc.video.reviewRating" || id == "iptc.video.timedTextLink" ||
         id == "iptc.video.visualColour" ||
         id == "iptc.video.editorialDuration" ||
         id == "iptc.video.editorialDurationEnd" ||
         id == "iptc.video.editorialDurationStart" ||
         id == "iptc.video.markers" ||
         id == "iptc.video.orientation";
}

int test_video_mapped_container(const char* ext) {
  int index = 0;
  for (std::string_view id : umm::internal::mapped_video_property_ids()) {
    if (exiftool_lacks_tag(id)) {
      continue;
    }
    const auto found = umm::registry().find(id);
    if (!found) {
      std::fprintf(stderr, "mapped missing registry %s\n",
                   std::string(id).c_str());
      return 1;
    }
    const umm::PropertyDef& def = *found;
    const std::string name =
        std::string("mapped-") + std::to_string(index++) + ext;
    const auto file = copy_fixture(raw_stem("video", "minimal", ext), name);
    umm::Metadata metadata;
    if (!metadata.set(std::string(def.id), sample_video_value(def)).ok()) {
      std::fprintf(stderr, "set %s failed\n", std::string(def.id).c_str());
      return 1;
    }
    const auto written = umm::write(file, metadata, opts("exiftool"));
    if (!written.ok()) {
      std::fprintf(stderr, "mapped write %s (%s): %s (%s)\n",
                   std::string(def.id).c_str(), ext,
                   written.error().message.c_str(),
                   written.error().detail.c_str());
      return 1;
    }
    const auto round = umm::read(file, ropts("exiftool"));
    if (!round.ok()) {
      std::fprintf(stderr, "mapped read %s (%s): %s\n",
                   std::string(def.id).c_str(), ext,
                   round.error().message.c_str());
      return 1;
    }
    const auto got = round.value().get(std::string(def.id));
    if (!got || !value_has_text(got->value, sample_needle(def))) {
      std::fprintf(stderr, "mapped mismatch %s on %s\n",
                   std::string(def.id).c_str(), ext);
      return 1;
    }
  }
  return 0;
}

int test_video_mapped_roundtrip() {
  umm::Backend* backend = umm::BackendManager::instance().get("exiftool");
  if (!backend || !backend->availability().available) {
    return 0;
  }
  if (const int rc = test_video_mapped_container(".mp4"); rc != 0) {
    return rc;
  }
  return test_video_mapped_container(".mov");
}

int test_photo_mapped_roundtrip(const std::string& backend) {
  int index = 0;
  for (std::string_view id : umm::internal::mapped_photo_property_ids()) {
    const auto found = umm::registry().find(id);
    if (!found) {
      std::fprintf(stderr, "mapped photo missing registry %s\n",
                   std::string(id).c_str());
      return 1;
    }
    const umm::PropertyDef& def = *found;
    const std::string name =
        backend + "-mapped-" + std::to_string(index++) + ".jpg";
    const auto file = copy_fixture(raw_stem("jpeg", "minimal", ".jpg"), name);
    umm::Metadata metadata;
    if (!metadata.set(std::string(def.id), sample_video_value(def)).ok()) {
      std::fprintf(stderr, "set %s failed\n", std::string(def.id).c_str());
      return 1;
    }
    const auto written = umm::write(file, metadata, opts(backend));
    if (!written.ok()) {
      std::fprintf(stderr, "mapped photo write %s (%s): %s (%s)\n",
                   std::string(def.id).c_str(), backend.c_str(),
                   written.error().message.c_str(),
                   written.error().detail.c_str());
      return 1;
    }
    const auto round = umm::read(file, ropts(backend));
    if (!round.ok()) {
      std::fprintf(stderr, "mapped photo read %s (%s): %s\n",
                   std::string(def.id).c_str(), backend.c_str(),
                   round.error().message.c_str());
      return 1;
    }
    const auto got = round.value().get(std::string(def.id));
    if (!got || !value_has_text(got->value, sample_needle(def))) {
      std::fprintf(stderr, "mapped photo mismatch %s on %s\n",
                   std::string(def.id).c_str(), backend.c_str());
      return 1;
    }
  }
  return 0;
}

int test_dng_ifd0_datetimeoriginal(const std::string& backend) {
  umm::Backend* adapter = umm::BackendManager::instance().get(backend);
  if (!adapter || !adapter->availability().available) {
    return 0;
  }
  const auto file = copy_fixture(raw_stem("raw", "minimal", ".dng"),
                                 backend + "-ifd0-dto.dng");
  umm::BaseChanges changes;
  umm::BaseEntry entry;
  entry.key.family = "Exif";
  entry.key.key = "Exif.Image.DateTimeOriginal";
  entry.value = "2020:01:02 03:04:05";
  changes.upserts.push_back(std::move(entry));
  const auto written = adapter->writeBase(file, changes);
  if (!written.ok()) {
    std::fprintf(stderr, "DNG IFD0 writeBase (%s): %s (%s)\n", backend.c_str(),
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  const auto round = umm::read(file, ropts(backend));
  if (!round.ok()) {
    std::fprintf(stderr, "DNG IFD0 read (%s): %s\n", backend.c_str(),
                 round.error().message.c_str());
    return 1;
  }
  const auto date = round.value().dateCreated();
  const auto* dt = date ? std::get_if<umm::DateTime>(&date->value.data)
                        : nullptr;
  if (!dt || dt->year != 2020 || dt->month != 1 || dt->day != 2) {
    std::fprintf(stderr, "DNG IFD0 DateTimeOriginal missing on %s\n",
                 backend.c_str());
    return 1;
  }
  return 0;
}

umm::Structure sample_person() {
  umm::Value name;
  name.data = umm::LangAlt{{"x-default", "Pat Contributor"}};
  umm::Structure person;
  person.emplace("name", std::move(name));
  return person;
}

umm::Structure sample_genre() {
  umm::Value cv;
  cv.data = std::string("http://example.com/cv/news");
  umm::Structure term;
  term.emplace("cvId", std::move(cv));
  return term;
}

int test_tier1_accessor_roundtrip(const std::string& backend, const char* folder,
                                  const char* ext, umm::MediaDomain domain) {
  const auto file = copy_fixture(raw_stem(folder, "minimal", ext),
                                 backend + std::string("-tier1") + ext);
  umm::Metadata metadata;
  metadata.setMediaDomain(domain);
  umm::LangAlt title{{"x-default", "Tier1 Title"}};
  if (!metadata.setTitle(title).ok() ||
      !metadata.setContributor({sample_person()}).ok() ||
      !metadata.setGenre({sample_genre()}).ok() ||
      !metadata.setDataMining("http://example.com/data-mining").ok() ||
      !metadata.setAiSystemUsed("libumm-test-ai").ok()) {
    return fail("tier1 set accessors");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "tier1 write failed (%s %s): %s (%s)\n", folder, ext,
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  const auto round = umm::read(file, ropts(backend));
  if (!round.ok()) {
    std::fprintf(stderr, "tier1 read failed (%s %s): %s\n", folder, ext,
                 round.error().message.c_str());
    return 1;
  }
  const umm::Metadata& got = round.value();
  if (!lang_is(got, domain == umm::MediaDomain::video ? "iptc.video.title"
                                                     : "iptc.photo.title",
               "Tier1 Title")) {
    return fail("tier1 title round-trip");
  }
  if (!got.title() || !got.contributor() || !got.genre() || !got.dataMining() ||
      !got.aiSystemUsed()) {
    std::fprintf(stderr,
                 "tier1 accessors after read title=%d contributor=%d genre=%d "
                 "dataMining=%d aiSystemUsed=%d\n",
                 got.title().has_value(), got.contributor().has_value(),
                 got.genre().has_value(), got.dataMining().has_value(),
                 got.aiSystemUsed().has_value());
    return fail("tier1 accessors missing after read");
  }
  const auto mining = got.dataMining();
  const auto ai = got.aiSystemUsed();
  if (!mining || !ai || !value_has_text(mining->value, "data-mining") ||
      !value_has_text(ai->value, "libumm-test-ai")) {
    std::fprintf(stderr, "tier1 scalars mining=%s ai=%s\n",
                 mining ? mining->value.toString().c_str() : "(missing)",
                 ai ? ai->value.toString().c_str() : "(missing)");
    return fail("tier1 scalar round-trip");
  }
  const auto contributor = got.contributor();
  const auto genre = got.genre();
  if (!contributor || !genre ||
      !value_has_text(contributor->value, "Pat Contributor") ||
      !value_has_text(genre->value, "example.com/cv/news")) {
    std::fprintf(stderr, "tier1 structs contributor=%s genre=%s\n",
                 contributor ? contributor->value.toString().c_str()
                             : "(missing)",
                 genre ? genre->value.toString().c_str() : "(missing)");
    return fail("tier1 struct round-trip");
  }
  return 0;
}

int test_tier2_accessor_roundtrip(const std::string& backend, const char* folder,
                                  const char* ext, umm::MediaDomain domain) {
  const auto file = copy_fixture(raw_stem(folder, "minimal", ext),
                                 backend + std::string("-tier2") + ext);
  umm::Metadata metadata;
  metadata.setMediaDomain(domain);
  const std::string dst =
      "http://cv.iptc.org/newscodes/digitalsourcetype/digitalCapture";
  if (!metadata.setCreator({"Tier2 Creator", "Second Creator"}).ok() ||
      !metadata.setHeadline("Tier2 Headline").ok() ||
      !metadata.setKeywords({"alpha", "beta"}).ok() ||
      !metadata.setDigitalSourceType(dst).ok()) {
    return fail("tier2 set accessors");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "tier2 write failed (%s %s): %s (%s)\n", folder, ext,
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  const auto round = umm::read(file, ropts(backend));
  if (!round.ok()) {
    std::fprintf(stderr, "tier2 read failed (%s %s): %s\n", folder, ext,
                 round.error().message.c_str());
    return 1;
  }
  const umm::Metadata& got = round.value();
  if (!got.creator() || !got.headline() || !got.keywords() ||
      !got.digitalSourceType()) {
    return fail("tier2 accessors missing after read");
  }
  if (!value_has_text(got.creator()->value, "Tier2 Creator") ||
      !value_has_text(got.headline()->value, "Tier2 Headline") ||
      !value_has_text(got.keywords()->value, "alpha") ||
      !value_has_text(got.digitalSourceType()->value, "digitalCapture")) {
    return fail("tier2 value round-trip");
  }
  if (domain == umm::MediaDomain::video) {
    if (!std::get_if<std::vector<umm::Structure>>(
            &got.get("iptc.video.creator")->value.data) ||
        !std::get_if<umm::LangAlt>(
            &got.get("iptc.video.headline")->value.data) ||
        !std::get_if<umm::LangAlt>(
            &got.get("iptc.video.keywords")->value.data) ||
        !std::get_if<umm::Structure>(
            &got.get("iptc.video.digitalSourceType")->value.data)) {
      return fail("tier2 video stored domain shapes");
    }
  }
  if (got.creator()->value != metadata.creator()->value ||
      got.headline()->value != metadata.headline()->value ||
      got.keywords()->value != metadata.keywords()->value ||
      got.digitalSourceType()->value != metadata.digitalSourceType()->value ||
      !std::get_if<std::vector<std::string>>(&got.creator()->value.data) ||
      !std::get_if<std::string>(&got.headline()->value.data) ||
      !std::get_if<std::vector<std::string>>(&got.keywords()->value.data) ||
      !std::get_if<std::string>(&got.digitalSourceType()->value.data)) {
    return fail("tier2 cross-media semantic round-trip");
  }
  return 0;
}

int test_tier3_accessor_roundtrip(const std::string& backend, const char* folder,
                                  const char* ext, umm::MediaDomain domain) {
  const auto file = copy_fixture(raw_stem(folder, "minimal", ext),
                                 backend + std::string("-tier3") + ext);
  umm::Metadata metadata;
  metadata.setMediaDomain(domain);
  umm::Value city;
  city.data = std::string("Tier3 City");
  umm::Structure location;
  location.emplace("city", city);
  umm::Value person_name;
  person_name.data = umm::LangAlt{{"x-default", "Tier3 Person"}};
  umm::Structure person;
  person.emplace("name", person_name);
  const umm::LangAlt event_name{{"x-default", "Tier3 Event"}};
  const std::vector<std::string> event_ids{"http://example.com/event/tier3"};
  if (!metadata.setLocationCreated({location}).ok() ||
      !metadata.setPersonShown({person}).ok() ||
      !metadata.setShownEvent(event_name, event_ids).ok() ||
      !metadata.setAssetIdentifier("tier3-guid-001").ok()) {
    return fail("tier3 set accessors");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    std::fprintf(stderr, "tier3 write failed (%s %s): %s (%s)\n", folder, ext,
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  const auto round = umm::read(file, ropts(backend));
  if (!round.ok()) {
    std::fprintf(stderr, "tier3 read failed (%s %s): %s\n", folder, ext,
                 round.error().message.c_str());
    return 1;
  }
  const umm::Metadata& got = round.value();
  if (!got.locationCreated() || !got.personShown() || !got.shownEvent() ||
      !got.assetIdentifier()) {
    return fail("tier3 accessors missing after read");
  }
  if (!value_has_text(got.locationCreated()->value, "Tier3 City") ||
      !value_has_text(got.personShown()->value, "Tier3 Person") ||
      !value_has_text(got.shownEvent()->value, "Tier3 Event") ||
      !value_has_text(got.assetIdentifier()->value, "tier3-guid-001")) {
    std::fprintf(stderr,
                 "tier3 values location=%s person=%s event=%s asset=%s\n",
                 got.locationCreated()->value.toString().c_str(),
                 got.personShown()->value.toString().c_str(),
                 got.shownEvent()->value.toString().c_str(),
                 got.assetIdentifier()->value.toString().c_str());
    return fail("tier3 value round-trip");
  }
  if (domain == umm::MediaDomain::video) {
    if (!got.get("iptc.video.locationShot") ||
        !got.get("iptc.video.personShown") ||
        !got.get("iptc.video.shownEvent") ||
        !got.get("iptc.video.videoIdentifier")) {
      return fail("tier3 video full ids missing");
    }
  } else {
    if (!got.get("iptc.photo.locationCreated") ||
        !got.get("iptc.photo.personShownInTheImageWithDetails") ||
        !got.get("iptc.photo.eventName") ||
        !got.get("iptc.photo.eventIdentifier") ||
        !got.get("iptc.photo.digitalImageGuid")) {
      return fail("tier3 photo full ids missing");
    }
  }
  return 0;
}

int test_photo_location_structs(const std::string& backend, const char* folder,
                                const char* ext) {
  const auto file = copy_fixture(raw_stem(folder, "minimal", ext),
                                 backend + std::string("-location") + ext);
  umm::Metadata metadata;
  umm::Structure loc;
  loc.emplace("name", umm::Value{std::string("Studio")});
  loc.emplace("identifiers",
              umm::Value{std::string("https://example.com/loc")});
  loc.emplace("sublocation", umm::Value{std::string("Le Marais")});
  loc.emplace("city", umm::Value{std::string("Paris")});
  loc.emplace("provinceState", umm::Value{std::string("IDF")});
  loc.emplace("countryName", umm::Value{std::string("France")});
  loc.emplace("countryCode", umm::Value{std::string("FR")});
  loc.emplace("worldRegion", umm::Value{std::string("Europe")});
  loc.emplace("gpsLatitude", umm::Value{37.7749});
  loc.emplace("gpsLongitude", umm::Value{-122.4194});
  loc.emplace("gpsAltitude", umm::Value{16.5});
  loc.emplace("gpsAltitudeRef", umm::Value{std::int64_t{0}});
  umm::Structure shown;
  shown.emplace("city", umm::Value{std::string("Lyon")});
  shown.emplace("gpsLatitude", umm::Value{45.7640});
  if (!metadata.setLocationCreated({loc}).ok() ||
      !metadata.setLocationShown({shown}).ok()) {
    return fail("set photo Location structs");
  }
  const auto written = umm::write(file, metadata, opts(backend));
  if (!written.ok()) {
    if (written.error().code == umm::ErrorCode::unsupported_capability ||
        written.error().code == umm::ErrorCode::unsupported_type) {
      return 0;
    }
    std::fprintf(stderr, "location write failed (%s %s %s): %s (%s)\n",
                 backend.c_str(), folder, ext, written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  bool saw_created = false;
  bool saw_shown = false;
  bool saw_legacy = false;
  for (const umm::BaseKey& key : written.value().written) {
    if (key.key == "Xmp.Iptc4xmpExt.LocationCreated") {
      saw_created = true;
    }
    if (key.key == "Xmp.Iptc4xmpExt.LocationShown") {
      saw_shown = true;
    }
    if (key.key == "Xmp.photoshop.City" ||
        key.key == "Iptc.Application2.City") {
      saw_legacy = true;
    }
  }
  if (!saw_created || !saw_shown) {
    std::fprintf(stderr, "location write missing XMP structs (%s %s)\n",
                 backend.c_str(), folder);
    return 1;
  }
  if (saw_legacy) {
    return fail("location write leaked legacy city fields");
  }
  const auto round = umm::read(file, ropts(backend));
  if (!round.ok()) {
    std::fprintf(stderr, "location read failed (%s %s): %s\n", backend.c_str(),
                 folder, round.error().message.c_str());
    return 1;
  }
  const auto created = round.value().locationCreated();
  const auto shown_prop = round.value().locationShown();
  const auto* created_list =
      created ? std::get_if<std::vector<umm::Structure>>(&created->value.data)
              : nullptr;
  const auto* shown_list =
      shown_prop
          ? std::get_if<std::vector<umm::Structure>>(&shown_prop->value.data)
          : nullptr;
  if (!created_list || created_list->empty() || !shown_list ||
      shown_list->empty()) {
    return fail("location round-trip missing structs");
  }
  const umm::Structure& got = created_list->front();
  auto text = [&](std::string_view name, std::string_view expected) {
    const auto it = got.find(std::string(name));
    const auto* value =
        it == got.end() ? nullptr : std::get_if<std::string>(&it->second.data);
    return value && *value == expected;
  };
  auto gps = [&](std::string_view name, double expected, double eps) {
    const auto it = got.find(std::string(name));
    if (it == got.end()) {
      return false;
    }
    if (const auto* d = std::get_if<double>(&it->second.data)) {
      return std::fabs(*d - expected) <= eps;
    }
    if (const auto* i = std::get_if<std::int64_t>(&it->second.data)) {
      return std::fabs(static_cast<double>(*i) - expected) <= eps;
    }
    return false;
  };
  auto identifiers = [&]() {
    const auto it = got.find("identifiers");
    if (it == got.end()) {
      return false;
    }
    if (const auto* value = std::get_if<std::string>(&it->second.data)) {
      return *value == "https://example.com/loc";
    }
    if (const auto* list =
            std::get_if<std::vector<std::string>>(&it->second.data)) {
      for (const std::string& item : *list) {
        if (item == "https://example.com/loc") {
          return true;
        }
      }
    }
    return false;
  };
  if (!text("name", "Studio") || !identifiers() ||
      !text("sublocation", "Le Marais") || !text("city", "Paris") ||
      !text("provinceState", "IDF") || !text("countryName", "France") ||
      !text("countryCode", "FR") || !text("worldRegion", "Europe") ||
      !gps("gpsLatitude", 37.7749, 1e-5) ||
      !gps("gpsLongitude", -122.4194, 1e-5) ||
      !gps("gpsAltitude", 16.5, 0.5) || !gps("gpsAltitudeRef", 0, 0.5)) {
    std::fprintf(stderr, "locationCreated round-trip fields (%s %s): %s\n",
                 backend.c_str(), folder,
                 created->value.toString().c_str());
    for (const umm::BaseEntry& item : round.value().dumpAll()) {
      if (item.key.key.find("Location") != std::string::npos ||
          item.key.key.find("GPS") != std::string::npos ||
          item.key.key.find("Gps") != std::string::npos) {
        std::fprintf(stderr, "  base %s = %s\n", item.key.key.c_str(),
                     item.value.c_str());
      }
    }
    return 1;
  }
  const auto shown_city = shown_list->front().find("city");
  const auto* shown_city_text =
      shown_city == shown_list->front().end()
          ? nullptr
          : std::get_if<std::string>(&shown_city->second.data);
  if (!shown_city_text || *shown_city_text != "Lyon") {
    return fail("locationShown city round-trip");
  }
  const auto shown_lat = shown_list->front().find("gpsLatitude");
  const auto* shown_lat_n =
      shown_lat == shown_list->front().end()
          ? nullptr
          : std::get_if<double>(&shown_lat->second.data);
  if (!shown_lat_n || std::fabs(*shown_lat_n - 45.7640) > 1e-5) {
    return fail("locationShown GPS round-trip");
  }
  return 0;
}

int check_backend(const std::string& backend,
                  const std::vector<std::string>& readers) {
  if (const int rc = test_payload(backend, "jpeg", ".jpg"); rc != 0) {
    return rc;
  }
  if (const int rc = test_payload(backend, "tiff", ".tif"); rc != 0) {
    return rc;
  }
  if (const int rc = test_payload(backend, "png", ".png"); rc != 0) {
    return rc;
  }
  if (const int rc = test_payload(backend, "webp", ".webp"); rc != 0) {
    return rc;
  }
  if (const int rc = test_payload(backend, "raw", ".dng"); rc != 0) {
    return rc;
  }
  if (const int rc = test_payload(backend, "avif", ".avif"); rc != 0) {
    return rc;
  }
  if (const int rc = test_unknown(backend); rc != 0) {
    return rc;
  }
  if (const int rc = test_atomicity(backend, "jpeg", ".jpg"); rc != 0) {
    return rc;
  }
  if (const int rc = test_atomicity(backend, "tiff", ".tif"); rc != 0) {
    return rc;
  }
  if (const int rc = test_atomicity(backend, "png", ".png"); rc != 0) {
    return rc;
  }
  if (const int rc = test_atomicity(backend, "webp", ".webp"); rc != 0) {
    return rc;
  }
  if (const int rc = test_atomicity(backend, "raw", ".dng"); rc != 0) {
    return rc;
  }
  if (const int rc = test_atomicity(backend, "avif", ".avif"); rc != 0) {
    return rc;
  }
  if (const int rc = test_encoding(backend, readers, "jpeg", ".jpg"); rc != 0) {
    return rc;
  }
  if (const int rc = test_encoding(backend, readers, "tiff", ".tif"); rc != 0) {
    return rc;
  }
  if (const int rc = test_encoding(backend, readers, "png", ".png"); rc != 0) {
    return rc;
  }
  if (const int rc = test_encoding(backend, readers, "webp", ".webp");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_encoding(backend, readers, "raw", ".dng"); rc != 0) {
    return rc;
  }
  if (const int rc = test_encoding(backend, readers, "avif", ".avif");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_roundtrip(backend, readers, "jpeg", ".jpg");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_roundtrip(backend, readers, "tiff", ".tif");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_roundtrip(backend, readers, "png", ".png"); rc != 0) {
    return rc;
  }
  if (const int rc = test_roundtrip(backend, readers, "webp", ".webp");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_roundtrip(backend, readers, "raw", ".dng"); rc != 0) {
    return rc;
  }
  if (const int rc = test_png_gps_write(backend); rc != 0) {
    return rc;
  }
  if (const int rc = test_webp_no_iptc_write(backend); rc != 0) {
    return rc;
  }
  if (const int rc = test_tier1_accessor_roundtrip(
          backend, "jpeg", ".jpg", umm::MediaDomain::photo);
      rc != 0) {
    return rc;
  }
  if (const int rc = test_tier2_accessor_roundtrip(
          backend, "jpeg", ".jpg", umm::MediaDomain::photo);
      rc != 0) {
    return rc;
  }
  if (const int rc = test_tier3_accessor_roundtrip(
          backend, "jpeg", ".jpg", umm::MediaDomain::photo);
      rc != 0) {
    return rc;
  }
  if (const int rc = test_photo_mapped_roundtrip(backend); rc != 0) {
    return rc;
  }
  if (const int rc = test_photo_location_structs(backend, "jpeg", ".jpg");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_photo_location_structs(backend, "tiff", ".tif");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_photo_location_structs(backend, "png", ".png");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_photo_location_structs(backend, "webp", ".webp");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_photo_location_structs(backend, "raw", ".dng");
      rc != 0) {
    return rc;
  }
  if (const int rc = test_photo_location_structs(backend, "avif", ".avif");
      rc != 0) {
    return rc;
  }
  return test_dng_ifd0_datetimeoriginal(backend);
}

}  // namespace

int main() {
  if (const int rc = test_maker_entries(); rc != 0) {
    return rc;
  }
  maybe_configure_exiftool();
  umm::BackendManager& manager = umm::BackendManager::instance();
  std::vector<std::string> available;
  for (const std::string& id : {"exiv2", "exiftool"}) {
    umm::Backend* backend = manager.get(id);
    if (backend && backend->availability().available) {
      available.push_back(id);
    }
  }
  if (available.empty()) {
    return fail("no backend available for test_write");
  }
  for (const std::string& id : available) {
    if (const int rc = check_backend(id, available); rc != 0) {
      std::fprintf(stderr, "backend %s write tests failed\n", id.c_str());
      return rc;
    }
  }
  if (const int rc = test_avif_exiv2_embedded_rejected(); rc != 0) {
    return rc;
  }
  if (const int rc = test_avif_exiftool_embedded(); rc != 0) {
    return rc;
  }
  if (const int rc = test_video_exiv2_rejected(); rc != 0) {
    return rc;
  }
  if (const int rc = test_video_write(); rc != 0) {
    return rc;
  }
  if (const int rc = test_video_mapped_roundtrip(); rc != 0) {
    return rc;
  }
  umm::Backend* exiftool = manager.get("exiftool");
  if (exiftool && exiftool->availability().available) {
    if (const int rc = test_tier1_accessor_roundtrip(
            "exiftool", "video", ".mp4", umm::MediaDomain::video);
        rc != 0) {
      return rc;
    }
    if (const int rc = test_tier2_accessor_roundtrip(
            "exiftool", "video", ".mp4", umm::MediaDomain::video);
        rc != 0) {
      return rc;
    }
    return test_tier3_accessor_roundtrip("exiftool", "video", ".mp4",
                                        umm::MediaDomain::video);
  }
  return 0;
}
