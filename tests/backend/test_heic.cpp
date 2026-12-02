#include "cross_backend.hpp"

#include <exiv2/exiv2.hpp>

#include <cstddef>
#include <exception>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

void configure_exiftool() {
#ifdef UMM_TEST_EXIFTOOL_SCRIPT
  umm::ExifToolConfig config;
  config.exiftool_script = std::filesystem::path(std::u8string(
      reinterpret_cast<const char8_t*>(UMM_TEST_EXIFTOOL_SCRIPT)));
  config.perl_interpreter = std::filesystem::path(std::u8string(
      reinterpret_cast<const char8_t*>(UMM_TEST_EXIFTOOL_PERL)));
  umm::BackendManager::instance().configureExifTool(config);
#endif
}

std::vector<std::byte> load_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
  std::vector<std::byte> bytes;
  bytes.reserve(text.size());
  for (const unsigned char c : text) {
    bytes.push_back(static_cast<std::byte>(c));
  }
  return bytes;
}

template <typename T>
bool contained(const umm::Result<T>& result) {
  return !result.ok() &&
         result.error().code == umm::ErrorCode::unsupported_capability &&
         result.error().backend == "exiv2" &&
         result.error().message.find("HEIC/HEIF") != std::string::npos;
}

int check_containment(const std::filesystem::path& path,
                      umm::Backend& exiv2) {
  umm::ReadOptions options;
  options.backend = "exiv2";
  options.merge_sidecar = false;
  const auto bytes = load_bytes(path);
  if (bytes.empty()) {
    return xbv::fail("could not load HEIC bytes");
  }
  if (!contained(exiv2.readBase(path)) ||
      !contained(exiv2.readBase(bytes, "HEIC")) ||
      !contained(umm::read(path, options)) ||
      !contained(umm::read(bytes, options, "HEIC")) ||
      !contained(umm::read(bytes, options, "JPEG"))) {
    return xbv::fail("HEIC path/buffer read did not report containment");
  }
  const std::vector<std::filesystem::path> paths{path, path};
  int callbacks = 0;
  bool all_contained = true;
  const auto many = umm::readMany(
      paths, options,
      [&](const std::filesystem::path&, umm::Result<umm::Metadata> result) {
        ++callbacks;
        all_contained = all_contained && contained(result);
      });
  if (!many.ok() || callbacks != 2 || !all_contained) {
    return xbv::fail("HEIC readMany did not report per-file containment");
  }
  return 0;
}

int check_default_read(const std::filesystem::path& path,
                       const umm::Metadata& expected) {
  umm::ReadOptions options;
  options.merge_sidecar = false;
  const auto result = umm::read(path, options);
  if (!result.ok()) {
    std::fprintf(stderr, "default HEIC read: %s (%s)\n",
                 result.error().message.c_str(), result.error().detail.c_str());
    return 1;
  }
  const auto mismatch = xbv::compare_written(
      {}, "HEIC", "exiftool", "exiftool", expected, result.value());
  if (!mismatch.empty()) {
    std::fprintf(stderr, "default embedded HEIC round trip: %s\n",
                 mismatch.c_str());
    return 1;
  }
  bool exif = false;
  bool xmp = false;
  for (const auto& entry : result.value().dumpAll()) {
    exif = exif || entry.key.family == "Exif";
    xmp = xmp || entry.key.family == "Xmp";
  }
  if (!exif || !xmp) {
    return xbv::fail("default HEIC read missed embedded EXIF or XMP");
  }
  for (const auto& id : expected.propertyIds()) {
    const auto property = result.value().get(id);
    if (!property || property->sources.empty()) {
      return xbv::fail("HEIC read missing property provenance");
    }
    for (const auto& source : property->sources) {
      if (source.backend != "exiftool" || source.container != "embedded") {
        return xbv::fail("default HEIC read did not use embedded ExifTool data");
      }
    }
  }
  return 0;
}

int check_native_defect(const std::filesystem::path& path) {
  const auto bytes = load_bytes(path);
  if (bytes.empty()) {
    return xbv::fail("could not load rewritten HEIC for native Exiv2 probe");
  }
  try {
    auto image = Exiv2::ImageFactory::open(
        reinterpret_cast<const Exiv2::byte*>(bytes.data()), bytes.size());
    if (!image) {
      return xbv::fail("native Exiv2 could not open rewritten HEIC");
    }
    image->readMetadata();
    if (image->pixelWidth() != 1596 || image->pixelHeight() != 1064) {
      return xbv::fail("native HEIC defect probe: unexpected dimensions");
    }
    // Only the exact known omission is an expected failure. Parser errors,
    // different output, and recovered metadata all require investigation.
    if (!image->exifData().empty() || !image->xmpData().empty()) {
      return xbv::fail(
          "UNEXPECTED_SUCCESS: native Exiv2 recovered HEIC metadata; "
          "review containment and the defect expectation");
    }
    std::puts(
        "EXPECTED_FAILURE: native Exiv2 retains 1596x1064 dimensions but "
        "omits all EXIF and XMP after the verified ExifTool embedded write");
    return 0;
  } catch (const std::exception& error) {
    std::fprintf(stderr, "native HEIC defect probe unexpected error: %s\n",
                 error.what());
    return 1;
  }
}

struct WorkDirectory {
  std::filesystem::path path;
  ~WorkDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

int run(bool defect) {
  configure_exiftool();
  auto& manager = umm::BackendManager::instance();
  auto* exiv2 = manager.get("exiv2");
  auto* exiftool = manager.get("exiftool");
  if (!exiv2 || !exiv2->availability().available ||
      !exiftool || !exiftool->availability().available) {
    return xbv::fail("HEIC regression tests require both backends");
  }
  const auto source = raw_corpus("heic/quicktime.heic");
  if (!std::filesystem::is_regular_file(source)) {
    return xbv::fail("missing pinned Tier B HEIC sample");
  }
  WorkDirectory work{std::filesystem::current_path() /
                     (defect ? "umm-heic-defect" : "umm-heic-containment")};
  std::filesystem::create_directories(work.path);
  const auto path = work.path / "rewritten.heic";
  std::filesystem::copy_file(
      source, path, std::filesystem::copy_options::overwrite_existing);
  if (!defect && check_containment(path, *exiv2) != 0) {
    return 1;
  }

  const auto payload = xbv::stills_payload();
  umm::WriteOptions write_options;
  write_options.policy = umm::StoragePolicy::embedded_only;
  const auto written = umm::write(path, payload, write_options);
  if (!written.ok()) {
    std::fprintf(stderr, "default embedded HEIC write: %s (%s)\n",
                 written.error().message.c_str(),
                 written.error().detail.c_str());
    return 1;
  }
  if (written.value().decision.backend != "exiftool" ||
      written.value().decision.method != umm::StorageDecision::Method::embedded ||
      !xbv::has_family(written.value().decision.formats, "EXIF") ||
      !xbv::has_family(written.value().decision.formats, "XMP") ||
      std::filesystem::exists(work.path / "rewritten.xmp")) {
    return xbv::fail("default HEIC write was not embedded EXIF/XMP via ExifTool");
  }
  if (check_default_read(path, payload) != 0) {
    return 1;
  }
  if (defect) {
    return check_native_defect(path);
  }
  if (check_containment(path, *exiv2) != 0) {
    return 1;
  }
  const auto renamed = work.path / "renamed.jpg";
  std::filesystem::copy_file(
      path, renamed, std::filesystem::copy_options::overwrite_existing);
  if (check_containment(renamed, *exiv2) != 0) {
    return 1;
  }
  umm::ExifToolConfig unavailable;
  unavailable.exiftool_script = work.path / "missing-exiftool";
  manager.configureExifTool(unavailable);
  umm::ReadOptions options;
  options.merge_sidecar = false;
  if (!contained(umm::read(path, options))) {
    return xbv::fail("HEIC without ExifTool silently fell back to partial data");
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const bool defect =
        argc == 2 && std::string(argv[1]) == "--known-exiv2-defect";
    if (argc != 1 && !defect) {
      return xbv::fail("unknown HEIC test argument");
    }
    return run(defect);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "HEIC regression test failed: %s\n", error.what());
    return 1;
  }
}
