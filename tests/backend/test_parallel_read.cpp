#include "umm/umm.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

int fail(const char* message) {
  std::cerr << message << '\n';
  return 1;
}

std::string dump_text(const umm::Metadata& metadata) {
  std::string text;
  for (const umm::BaseEntry& entry : metadata.dumpAll()) {
    text += entry.key.family;
    text += '\t';
    text += entry.key.key;
    text += '\t';
    text += entry.value;
    text += '\n';
  }
  for (const std::string& id : metadata.propertyIds()) {
    const auto property = metadata.get(id);
    text += id;
    text += '=';
    text += property ? property->value.toString() : "";
    text += '\n';
  }
  return text;
}

int read_parallel(const std::vector<std::filesystem::path>& media,
                  const std::string& backend, int threads) {
  umm::ReadOptions options;
  options.backend = backend;
  options.merge_sidecar = true;
  std::vector<std::string> expected;
  expected.reserve(media.size());
  for (const std::filesystem::path& path : media) {
    const auto baseline = umm::read(path, options);
    if (!baseline.ok()) {
      std::cerr << path.string() << ": " << baseline.error().message << '\n';
      return fail("baseline read failed");
    }
    expected.push_back(dump_text(baseline.value()));
  }
  std::vector<std::string> errors(static_cast<std::size_t>(threads));
  std::vector<std::thread> workers;
  const auto started = std::chrono::steady_clock::now();
  for (int i = 0; i < threads; ++i) {
    workers.emplace_back([&, i] {
      const std::size_t index = static_cast<std::size_t>(i) % media.size();
      const auto read = umm::read(media[index], options);
      if (!read.ok()) {
        errors[static_cast<std::size_t>(i)] = read.error().message;
        return;
      }
      if (dump_text(read.value()) != expected[index]) {
        errors[static_cast<std::size_t>(i)] = "parallel read diverged";
      }
    });
  }
  for (std::thread& worker : workers) {
    worker.join();
  }
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - started);
  std::cerr << "parallel " << backend << " x" << threads << " " << elapsed.count()
            << " ms\n";
  if (elapsed > std::chrono::seconds{60}) {
    return fail("parallel read exceeded 60s");
  }
  for (const std::string& error : errors) {
    if (!error.empty()) {
      std::cerr << error << '\n';
      return fail("parallel read failed");
    }
  }
  return 0;
}

}  // namespace

int main() {
  const std::filesystem::path root{UMM_FIXTURES_DIR};
  const std::vector<std::filesystem::path> exiv2_media = {
      root / "jpeg/minimal.jpg", root / "png/minimal.png",
      root / "webp/minimal.webp"};
  const std::vector<std::filesystem::path> exiftool_media = {
      root / "jpeg/minimal.jpg", root / "png/minimal.png",
      root / "webp/minimal.webp", root / "video/minimal.mp4",
      root / "video/minimal.mov"};
  constexpr int kThreads = 8;

  if (const int rc = read_parallel(exiv2_media, "exiv2", kThreads); rc != 0) {
    return rc;
  }
  umm::WriteOptions dry;
  dry.dry_run = true;
  umm::Metadata metadata;
  umm::Value headline;
  headline.data = std::string{"umm"};
  (void)metadata.set("iptc.photo.headline", headline);
  const auto preview = umm::write(exiv2_media.front(), metadata, dry);
  if (!preview.ok()) {
    return fail("dry-run write failed");
  }
  const auto caps = umm::capabilities(exiv2_media.front());
  if (!caps.ok()) {
    return fail("capabilities failed");
  }

#ifdef UMM_TEST_EXIFTOOL_SCRIPT
  umm::ExifToolConfig config;
  config.exiftool_script = std::filesystem::path(std::u8string(
      reinterpret_cast<const char8_t*>(UMM_TEST_EXIFTOOL_SCRIPT)));
  config.perl_interpreter = std::filesystem::path(std::u8string(
      reinterpret_cast<const char8_t*>(UMM_TEST_EXIFTOOL_PERL)));
  config.max_processes = 1;
  umm::BackendManager::instance().configureExifTool(config);
  if (const int rc = read_parallel(exiftool_media, "exiftool", kThreads);
      rc != 0) {
    return rc;
  }
  const auto started = std::chrono::steady_clock::now();
  config.max_processes = 4;
  umm::BackendManager::instance().configureExifTool(config);
  if (const int rc = read_parallel(exiftool_media, "exiftool", kThreads);
      rc != 0) {
    return rc;
  }
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - started);
  std::cerr << "exiftool max_processes=4 suite " << elapsed.count() << " ms\n";
#endif
  return 0;
}
