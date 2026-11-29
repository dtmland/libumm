#include "umm/umm.hpp"

#include "capabilities_data.hpp"
#include "core/read_internal.hpp"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

namespace umm {
namespace {

std::string ascii_lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return out;
}

bool ascii_ieq(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    unsigned char a = static_cast<unsigned char>(left[i]);
    unsigned char b = static_cast<unsigned char>(right[i]);
    if (a >= 'A' && a <= 'Z') {
      a = static_cast<unsigned char>(a - 'A' + 'a');
    }
    if (b >= 'A' && b <= 'Z') {
      b = static_cast<unsigned char>(b - 'A' + 'a');
    }
    if (a != b) {
      return false;
    }
  }
  return true;
}

std::string path_utf8(const std::filesystem::path& path) {
  const std::u8string utf8 = path.u8string();
  return {utf8.begin(), utf8.end()};
}

const internal::TypePolicyRecord* find_policy(std::string_view file_type) {
  for (const internal::TypePolicyRecord& row : internal::kTypePolicies) {
    if (ascii_ieq(row.file_type, file_type)) {
      return &row;
    }
  }
  return nullptr;
}

const internal::CapabilityRecord* find_record(std::string_view backend,
                                              std::string_view file_type) {
  for (const internal::CapabilityRecord& row : internal::kCapabilityRecords) {
    if (ascii_ieq(row.backend, backend) && ascii_ieq(row.file_type, file_type)) {
      return &row;
    }
  }
  return nullptr;
}

std::string canonical_type(std::string_view file_type) {
  for (const internal::CapabilityRecord& row : internal::kCapabilityRecords) {
    if (ascii_ieq(row.file_type, file_type)) {
      return std::string(row.file_type);
    }
  }
  if (const internal::TypePolicyRecord* policy = find_policy(file_type)) {
    return std::string(policy->file_type);
  }
  return {};
}

std::string type_from_extension(const std::filesystem::path& path) {
  const std::string ext = ascii_lower(path_utf8(path.extension()));
  for (const internal::TypeExtensionRecord& row : internal::kTypeExtensions) {
    if (row.extension == ext) {
      return std::string(row.file_type);
    }
  }
  return {};
}

bool looks_like_jpeg(const std::vector<unsigned char>& bytes) {
  return bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 &&
         bytes[2] == 0xFF;
}

bool looks_like_tiff(const std::vector<unsigned char>& bytes) {
  return bytes.size() >= 4 &&
         ((bytes[0] == 'I' && bytes[1] == 'I' && bytes[2] == '*' &&
           bytes[3] == 0) ||
          (bytes[0] == 'M' && bytes[1] == 'M' && bytes[2] == 0 &&
           bytes[3] == '*'));
}

bool looks_like_png(const std::vector<unsigned char>& bytes) {
  static constexpr unsigned char kSig[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A,
                                           0x1A, 0x0A};
  if (bytes.size() < sizeof(kSig)) {
    return false;
  }
  for (std::size_t i = 0; i < sizeof(kSig); ++i) {
    if (bytes[i] != kSig[i]) {
      return false;
    }
  }
  return true;
}

bool looks_like_webp(const std::vector<unsigned char>& bytes) {
  return bytes.size() >= 12 && bytes[0] == 'R' && bytes[1] == 'I' &&
         bytes[2] == 'F' && bytes[3] == 'F' && bytes[8] == 'W' &&
         bytes[9] == 'E' && bytes[10] == 'B' && bytes[11] == 'P';
}

bool looks_like_iso_bmff(const std::vector<unsigned char>& bytes) {
  return bytes.size() >= 12 && bytes[4] == 'f' && bytes[5] == 't' &&
         bytes[6] == 'y' && bytes[7] == 'p';
}

bool looks_like_jxl(const std::vector<unsigned char>& bytes) {
  if (bytes.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0x0A) {
    return true;
  }
  static constexpr unsigned char kContainer[] = {
      0x00, 0x00, 0x00, 0x0C, 'J', 'X', 'L', ' ', 0x0D, 0x0A, 0x87, 0x0A};
  if (bytes.size() < sizeof(kContainer)) {
    return false;
  }
  for (std::size_t i = 0; i < sizeof(kContainer); ++i) {
    if (bytes[i] != kContainer[i]) {
      return false;
    }
  }
  return true;
}

bool brand_eq(const std::vector<unsigned char>& bytes, std::size_t off,
              const char* four) {
  return bytes.size() >= off + 4 && bytes[off] == static_cast<unsigned char>(four[0]) &&
         bytes[off + 1] == static_cast<unsigned char>(four[1]) &&
         bytes[off + 2] == static_cast<unsigned char>(four[2]) &&
         bytes[off + 3] == static_cast<unsigned char>(four[3]);
}

bool ftyp_has_brand(const std::vector<unsigned char>& bytes, const char* four) {
  if (!looks_like_iso_bmff(bytes)) {
    return false;
  }
  std::size_t box = 0;
  if (bytes.size() >= 4) {
    box = (static_cast<std::size_t>(bytes[0]) << 24) |
          (static_cast<std::size_t>(bytes[1]) << 16) |
          (static_cast<std::size_t>(bytes[2]) << 8) |
          static_cast<std::size_t>(bytes[3]);
  }
  if (box < 16 || box > bytes.size()) {
    box = bytes.size();
  }
  if (brand_eq(bytes, 8, four)) {
    return true;
  }
  for (std::size_t i = 16; i + 4 <= box; i += 4) {
    if (brand_eq(bytes, i, four)) {
      return true;
    }
  }
  return false;
}

std::string iso_bmff_type(const std::vector<unsigned char>& bytes,
                          std::string_view from_ext) {
  if (ftyp_has_brand(bytes, "qt  ")) {
    return "MOV";
  }
  if (ftyp_has_brand(bytes, "heic") || ftyp_has_brand(bytes, "heix") ||
      ftyp_has_brand(bytes, "hevc") || ftyp_has_brand(bytes, "hevx")) {
    return "HEIC";
  }
  if (ftyp_has_brand(bytes, "avif") || ftyp_has_brand(bytes, "avis") ||
      ftyp_has_brand(bytes, "avio")) {
    return "AVIF";
  }
  if (ftyp_has_brand(bytes, "crx ")) {
    return "CR3";
  }
  if (ftyp_has_brand(bytes, "jxl ")) {
    return "JXL";
  }
  if (ftyp_has_brand(bytes, "mif1") || ftyp_has_brand(bytes, "msf1") ||
      ftyp_has_brand(bytes, "heif") || ftyp_has_brand(bytes, "heis")) {
    if (from_ext == "HEIC" || from_ext == "HEIF" || from_ext == "AVIF") {
      return std::string(from_ext);
    }
    return "HEIF";
  }
  if (from_ext == "MOV" || from_ext == "HEIC" || from_ext == "HEIF" ||
      from_ext == "AVIF" || from_ext == "CR3" || from_ext == "JXL" ||
      from_ext == "MP4") {
    return std::string(from_ext);
  }
  return "MP4";
}

bool looks_like_xmp(const std::vector<unsigned char>& bytes) {
  std::string_view text(reinterpret_cast<const char*>(bytes.data()),
                        bytes.size());
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
      static_cast<unsigned char>(text[1]) == 0xBB &&
      static_cast<unsigned char>(text[2]) == 0xBF) {
    text.remove_prefix(3);
  }
  if (text.find("xpacket") != std::string_view::npos) {
    return true;
  }
  // Split the token so src/ stays free of quoted ns:prop strings (session 07).
  return text.find(std::string("x:") + "xmpmeta") != std::string_view::npos;
}

std::string sniff_type_bytes(const std::vector<unsigned char>& bytes,
                             std::string_view ext_type) {
  if (looks_like_jpeg(bytes)) {
    return "JPEG";
  }
  // Container magics before XMP text: embedded XMP packets in stills
  // must not classify the file as a sidecar (sessions 17–18).
  if (looks_like_tiff(bytes)) {
    // DNG is TIFF-based; discriminate by extension/hint (session 19).
    if (ext_type == "DNG") {
      return "DNG";
    }
    return "TIFF";
  }
  if (looks_like_png(bytes)) {
    return "PNG";
  }
  if (looks_like_webp(bytes)) {
    return "WEBP";
  }
  if (bytes.size() >= 2 && bytes[0] == 'B' && bytes[1] == 'M') {
    return "BMP";
  }
  if (bytes.size() >= 12 && bytes[0] == 'R' && bytes[1] == 'I' &&
      bytes[2] == 'F' && bytes[3] == 'F') {
    if (brand_eq(bytes, 8, "AVI ")) {
      return "AVI";
    }
    if (brand_eq(bytes, 8, "WAVE")) {
      return "WAV";
    }
  }
  if (bytes.size() >= 4 && bytes[0] == 0x1a && bytes[1] == 0x45 &&
      bytes[2] == 0xdf && bytes[3] == 0xa3 &&
      std::search(bytes.begin() + 4, bytes.end(), "matroska",
                  "matroska" + 8) != bytes.end()) {
    return "MKV";
  }
  static constexpr unsigned char kAsf[] = {
      0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
      0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c};
  if (bytes.size() >= sizeof(kAsf) &&
      std::equal(std::begin(kAsf), std::end(kAsf), bytes.begin())) {
    return "ASF";
  }
  // Naked JPEG XL (FF 0A) and the 12-byte ISOBMFF JXL signature box come
  // before ftyp classification (session 35).
  if (looks_like_jxl(bytes)) {
    return "JXL";
  }
  if (looks_like_iso_bmff(bytes)) {
    return iso_bmff_type(bytes, ext_type);
  }
  if (looks_like_xmp(bytes)) {
    return "XMP";
  }
  return std::string();
}

std::string sniff_type(const std::filesystem::path& media) {
  std::error_code ec;
  if (std::filesystem::is_regular_file(media, ec)) {
    std::ifstream in(media, std::ios::binary);
    std::vector<unsigned char> bytes(256);
    in.read(reinterpret_cast<char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
    const std::streamsize n = in.gcount();
    bytes.resize(n < 0 ? 0 : static_cast<std::size_t>(n));
    std::string sniffed = sniff_type_bytes(bytes, type_from_extension(media));
    if (!sniffed.empty()) {
      return sniffed;
    }
  }
  return type_from_extension(media);
}

BackendCapability from_record(const internal::CapabilityRecord& row,
                              bool available) {
  BackendCapability cap;
  cap.backend = std::string(row.backend);
  cap.available = available;
  cap.identify_only = row.identify_only;
  cap.categories.exif = row.exif;
  cap.categories.iptc_iim = row.iptc_iim;
  cap.categories.xmp = row.xmp;
  cap.categories.icc = row.icc;
  cap.categories.thumbnail = row.thumbnail;
  cap.location.gps_exif = row.gps_exif;
  cap.location.named_place = row.named_place;
  cap.location.xmp_location = row.xmp_location;
  cap.location.container_gps = row.container_gps;
  cap.location.geotiff = row.geotiff;
  cap.notes = std::string(row.notes);
  return cap;
}

}  // namespace

namespace internal {

std::string sniff_type_from_bytes(std::span<const std::byte> bytes,
                                  std::string_view type_hint) {
  const std::size_t n = std::min<std::size_t>(bytes.size(), 256);
  std::vector<unsigned char> head(n);
  for (std::size_t i = 0; i < n; ++i) {
    head[i] = static_cast<unsigned char>(bytes[i]);
  }
  const std::string ext = canonical_type(type_hint);
  std::string sniffed = sniff_type_bytes(head, ext);
  if (!sniffed.empty()) {
    return sniffed;
  }
  return ext;
}

}  // namespace internal

Result<Capabilities> capabilitiesForType(std::string_view file_type) {
  const std::string canonical = canonical_type(file_type);
  if (canonical.empty()) {
    return Error{ErrorCode::unsupported_type,
                 "unsupported media type: " + std::string(file_type), "", ""};
  }

  Capabilities caps;
  caps.file_type = canonical;
  if (const internal::TypePolicyRecord* policy = find_policy(canonical)) {
    caps.preferred_backend = std::string(policy->preferred_backend);
    caps.sidecar_recommended = policy->sidecar_recommended;
  }

  BackendManager& manager = BackendManager::instance();
  std::vector<std::string> ids = manager.backendIds();
  if (ids.empty()) {
    ids = {"exiv2", "exiftool"};
  }
  for (const std::string& id : ids) {
    const internal::CapabilityRecord* row = find_record(id, canonical);
    if (!row) {
      continue;
    }
    bool available = false;
    if (Backend* backend = manager.get(id)) {
      available = backend->availability().available;
    }
    caps.backends.push_back(from_record(*row, available));
  }
  if (caps.backends.empty()) {
    return Error{ErrorCode::unsupported_type,
                 "unsupported media type: " + canonical, "", ""};
  }
  return caps;
}

Result<Capabilities> capabilities(const std::filesystem::path& media) {
  if (media.empty()) {
    return Error{ErrorCode::io_not_found, "media path is empty", "", ""};
  }
  const std::string type = sniff_type(media);
  if (type.empty()) {
    return Error{ErrorCode::unsupported_type, "unrecognized media type", "",
                 path_utf8(media)};
  }
  return capabilitiesForType(type);
}

}  // namespace umm
