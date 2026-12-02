#include "umm/umm.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace {

int fail(const char* message) {
  std::fprintf(stderr, "%s\n", message);
  return 1;
}

const umm::BackendCapability* find_backend(const umm::Capabilities& caps,
                                           std::string_view id) {
  for (const umm::BackendCapability& row : caps.backends) {
    if (row.backend == id) {
      return &row;
    }
  }
  return nullptr;
}

}  // namespace

int main() {
  const auto jpeg = umm::capabilitiesForType("JPEG");
  if (!jpeg.ok()) {
    return fail("JPEG capabilities");
  }
  if (jpeg.value().file_type != "JPEG" ||
      jpeg.value().preferred_backend != "exiv2" ||
      jpeg.value().sidecar_recommended) {
    return fail("JPEG policy");
  }
  const umm::BackendCapability* exiv2 = find_backend(jpeg.value(), "exiv2");
  const umm::BackendCapability* exiftool = find_backend(jpeg.value(), "exiftool");
  if (!exiv2 || !exiftool) {
    return fail("JPEG backends");
  }
  if (exiv2->identify_only || exiv2->categories.exif != umm::Access::read_write ||
      exiv2->categories.iptc_iim != umm::Access::read_write ||
      exiv2->categories.xmp != umm::Access::read_write ||
      exiv2->categories.icc != umm::Access::read_write ||
      exiv2->categories.thumbnail != umm::Access::read_write) {
    return fail("JPEG Exiv2 categories");
  }
  if (exiv2->location.gps_exif != umm::Access::read_write ||
      exiv2->location.named_place != umm::Access::read_write ||
      exiv2->location.xmp_location != umm::Access::read_write ||
      exiv2->location.container_gps != umm::Access::none) {
    return fail("JPEG GPS vs named place");
  }
  if (exiftool->location.gps_exif != umm::Access::read_write ||
      exiftool->location.named_place != umm::Access::read_write) {
    return fail("JPEG ExifTool location");
  }

  const auto lower = umm::capabilitiesForType("jpeg");
  if (!lower.ok() || lower.value().file_type != "JPEG") {
    return fail("case-insensitive type");
  }

  const auto xmp = umm::capabilitiesForType("XMP");
  if (!xmp.ok() || xmp.value().preferred_backend != "exiv2") {
    return fail("XMP policy");
  }
  const umm::BackendCapability* xmp_exiv2 = find_backend(xmp.value(), "exiv2");
  const umm::BackendCapability* xmp_et = find_backend(xmp.value(), "exiftool");
  if (!xmp_exiv2 || xmp_exiv2->location.gps_exif != umm::Access::none ||
      xmp_exiv2->location.named_place != umm::Access::read_write ||
      xmp_exiv2->categories.xmp != umm::Access::read_write) {
    return fail("XMP Exiv2 location split");
  }
  if (!xmp_et || xmp_et->categories.xmp != umm::Access::create ||
      xmp_et->location.named_place != umm::Access::create) {
    return fail("XMP ExifTool create");
  }

  const auto png = umm::capabilitiesForType("PNG");
  if (!png.ok()) {
    return fail("PNG capabilities");
  }
  const umm::BackendCapability* png_exiv2 = find_backend(png.value(), "exiv2");
  const umm::BackendCapability* png_et = find_backend(png.value(), "exiftool");
  if (!png_exiv2 || png_exiv2->categories.exif != umm::Access::none ||
      png_exiv2->location.gps_exif != umm::Access::none ||
      png_exiv2->categories.iptc_iim != umm::Access::read_write ||
      png_exiv2->categories.xmp != umm::Access::read_write ||
      png_exiv2->location.named_place != umm::Access::read_write) {
    return fail("PNG Exiv2 has no EXIF GPS");
  }
  if (!png_et || png_et->categories.exif != umm::Access::read_write ||
      png_et->location.gps_exif != umm::Access::read_write) {
    return fail("PNG ExifTool EXIF GPS");
  }

  const auto webp = umm::capabilitiesForType("WEBP");
  if (!webp.ok() || webp.value().preferred_backend != "exiv2") {
    return fail("WEBP policy");
  }
  const umm::BackendCapability* webp_exiv2 = find_backend(webp.value(), "exiv2");
  const umm::BackendCapability* webp_et = find_backend(webp.value(), "exiftool");
  if (!webp_exiv2 || webp_exiv2->categories.iptc_iim != umm::Access::none ||
      webp_exiv2->categories.exif != umm::Access::read_write ||
      webp_exiv2->categories.xmp != umm::Access::read_write) {
    return fail("WEBP Exiv2 has no IPTC");
  }
  if (!webp_et || webp_et->categories.iptc_iim != umm::Access::none ||
      webp_et->categories.exif != umm::Access::read_write ||
      webp_et->categories.xmp != umm::Access::read_write) {
    return fail("WEBP ExifTool Exif/XMP, no IPTC");
  }

  const auto cr3 = umm::capabilitiesForType("CR3");
  if (!cr3.ok() || cr3.value().preferred_backend != "exiftool" ||
      !cr3.value().sidecar_recommended) {
    return fail("CR3 preferred ExifTool");
  }
  const umm::BackendCapability* cr3_exiv2 = find_backend(cr3.value(), "exiv2");
  if (!cr3_exiv2 || cr3_exiv2->categories.exif != umm::Access::read ||
      cr3_exiv2->notes.find("BMFF") == std::string::npos) {
    return fail("CR3 BMFF note");
  }

  const auto tiff = umm::capabilitiesForType("TIFF");
  if (!tiff.ok() || tiff.value().file_type != "TIFF" ||
      tiff.value().preferred_backend != "exiv2" ||
      tiff.value().sidecar_recommended) {
    return fail("TIFF policy");
  }
  const umm::BackendCapability* tiff_exiv2 = find_backend(tiff.value(), "exiv2");
  const umm::BackendCapability* tiff_et = find_backend(tiff.value(), "exiftool");
  if (!tiff_exiv2 || tiff_exiv2->categories.exif != umm::Access::read_write ||
      tiff_exiv2->categories.iptc_iim != umm::Access::read_write ||
      tiff_exiv2->categories.xmp != umm::Access::read_write ||
      tiff_exiv2->location.gps_exif != umm::Access::read_write ||
      tiff_exiv2->location.named_place != umm::Access::read_write) {
    return fail("TIFF Exiv2 categories");
  }
  if (!tiff_et || tiff_et->categories.exif != umm::Access::read_write ||
      tiff_et->categories.iptc_iim != umm::Access::read_write ||
      tiff_et->categories.xmp != umm::Access::read_write) {
    return fail("TIFF ExifTool categories");
  }

  const auto by_path = umm::capabilities(std::filesystem::path("photo.jpg"));
  if (!by_path.ok() || by_path.value().file_type != "JPEG") {
    return fail("path extension JPEG");
  }
  const auto by_tif = umm::capabilities(std::filesystem::path("photo.tif"));
  const auto by_tiff = umm::capabilities(std::filesystem::path("photo.tiff"));
  if (!by_tif.ok() || by_tif.value().file_type != "TIFF" || !by_tiff.ok() ||
      by_tiff.value().file_type != "TIFF") {
    return fail("path extension TIFF");
  }
  const auto by_png = umm::capabilities(std::filesystem::path("photo.png"));
  const auto by_webp = umm::capabilities(std::filesystem::path("photo.webp"));
  if (!by_png.ok() || by_png.value().file_type != "PNG" || !by_webp.ok() ||
      by_webp.value().file_type != "WEBP") {
    return fail("path extension PNG/WEBP");
  }
  for (const char* type : {"BMP", "MKV", "AVI", "WAV", "ASF"}) {
    const auto caps = umm::capabilitiesForType(type);
    if (!caps.ok() || !caps.value().sidecar_recommended ||
        caps.value().preferred_backend != "exiftool") {
      return fail("read-only type sidecar policy");
    }
    const auto* et = find_backend(caps.value(), "exiftool");
    const bool xmp = std::string_view(type) == "AVI" ||
                     std::string_view(type) == "WAV" ||
                     std::string_view(type) == "ASF";
    if (!et || et->categories.xmp != (xmp ? umm::Access::read : umm::Access::none)) {
      return fail("read-only embedded XMP capability");
    }
  }
  {
    const auto dir = std::filesystem::temp_directory_path() / "umm-sniff-read-only";
    std::filesystem::create_directories(dir);
    for (const auto& pair : {
             std::pair{"BMP", std::string("BM")},
             std::pair{"AVI", std::string("RIFF\0\0\0\0AVI ", 12)},
             std::pair{"WAV", std::string("RIFF\0\0\0\0WAVE", 12)},
             std::pair{"MKV", std::string("\x1a\x45\xdf\xa3matroska", 12)},
             std::pair{"ASF", std::string("\x30\x26\xb2\x75\x8e\x66\xcf\x11\xa6\xd9\x00\xaa\x00\x62\xce\x6c", 16)},
         }) {
      const auto path = dir / (std::string(pair.first) + ".bin");
      std::ofstream out(path, std::ios::binary | std::ios::trunc);
      out << pair.second << "xpacket";
      out.close();
      const auto caps = umm::capabilities(path);
      if (!caps.ok() || caps.value().file_type != pair.first) {
        return fail("read-only magic before embedded XMP");
      }
    }
  }
  const auto by_dng = umm::capabilities(std::filesystem::path("photo.dng"));
  if (!by_dng.ok() || by_dng.value().file_type != "DNG" ||
      by_dng.value().preferred_backend != "exiv2" ||
      by_dng.value().sidecar_recommended) {
    return fail("path extension DNG");
  }

  const auto dng = umm::capabilitiesForType("DNG");
  if (!dng.ok() || dng.value().file_type != "DNG" ||
      dng.value().preferred_backend != "exiv2" ||
      dng.value().sidecar_recommended) {
    return fail("DNG policy");
  }
  const umm::BackendCapability* dng_exiv2 = find_backend(dng.value(), "exiv2");
  const umm::BackendCapability* dng_et = find_backend(dng.value(), "exiftool");
  if (!dng_exiv2 || dng_exiv2->categories.exif != umm::Access::read_write ||
      dng_exiv2->categories.iptc_iim != umm::Access::read_write ||
      dng_exiv2->categories.xmp != umm::Access::read_write) {
    return fail("DNG Exiv2 categories");
  }
  if (!dng_et || dng_et->categories.exif != umm::Access::read_write ||
      dng_et->categories.iptc_iim != umm::Access::read_write ||
      dng_et->categories.xmp != umm::Access::read_write) {
    return fail("DNG ExifTool categories");
  }

  {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "umm-sniff-tiff-xmp";
    std::filesystem::create_directories(dir);
    const std::filesystem::path tiff_xmp = dir / "packet.tif";
    std::string bytes(256, '\0');
    bytes[0] = 'I';
    bytes[1] = 'I';
    bytes[2] = '*';
    bytes[3] = '\0';
    bytes.replace(212, 7, "xpacket");
    std::ofstream out(tiff_xmp, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    const auto sniffed = umm::capabilities(tiff_xmp);
    if (!sniffed.ok() || sniffed.value().file_type != "TIFF") {
      return fail("TIFF magic before embedded XMP text");
    }
    const std::filesystem::path dng_xmp = dir / "packet.dng";
    std::ofstream dng_out(dng_xmp, std::ios::binary | std::ios::trunc);
    dng_out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    dng_out.close();
    const auto sniffed_dng = umm::capabilities(dng_xmp);
    if (!sniffed_dng.ok() || sniffed_dng.value().file_type != "DNG") {
      return fail("TIFF magic with .dng extension is DNG");
    }
  }
  {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "umm-sniff-png-webp-xmp";
    std::filesystem::create_directories(dir);
    const std::filesystem::path png_xmp = dir / "packet.png";
    std::string png(256, '\0');
    png[0] = static_cast<char>(0x89);
    png[1] = 'P';
    png[2] = 'N';
    png[3] = 'G';
    png[4] = '\r';
    png[5] = '\n';
    png[6] = 0x1A;
    png[7] = '\n';
    png.replace(64, 7, "xpacket");
    std::ofstream png_out(png_xmp, std::ios::binary | std::ios::trunc);
    png_out.write(png.data(), static_cast<std::streamsize>(png.size()));
    png_out.close();
    const auto sniffed_png = umm::capabilities(png_xmp);
    if (!sniffed_png.ok() || sniffed_png.value().file_type != "PNG") {
      return fail("PNG magic before embedded XMP text");
    }
    const std::filesystem::path webp_xmp = dir / "packet.webp";
    std::string webp(256, '\0');
    webp.replace(0, 4, "RIFF");
    webp.replace(8, 4, "WEBP");
    webp.replace(64, 7, "xpacket");
    std::ofstream webp_out(webp_xmp, std::ios::binary | std::ios::trunc);
    webp_out.write(webp.data(), static_cast<std::streamsize>(webp.size()));
    webp_out.close();
    const auto sniffed_webp = umm::capabilities(webp_xmp);
    if (!sniffed_webp.ok() || sniffed_webp.value().file_type != "WEBP") {
      return fail("WEBP magic before embedded XMP text");
    }
  }
  const auto by_xmp = umm::capabilities(std::filesystem::path("photo.xmp"));
  if (!by_xmp.ok() || by_xmp.value().file_type != "XMP") {
    return fail("path extension XMP");
  }

  const auto mp4 = umm::capabilitiesForType("MP4");
  if (!mp4.ok() || mp4.value().file_type != "MP4" ||
      mp4.value().preferred_backend != "exiftool" ||
      mp4.value().sidecar_recommended) {
    return fail("MP4 policy");
  }
  const umm::BackendCapability* mp4_exiv2 = find_backend(mp4.value(), "exiv2");
  const umm::BackendCapability* mp4_et = find_backend(mp4.value(), "exiftool");
  if (!mp4_et || mp4_et->categories.xmp != umm::Access::read_write ||
      mp4_et->categories.exif != umm::Access::none ||
      mp4_et->location.container_gps != umm::Access::read_write ||
      mp4_et->location.gps_exif != umm::Access::none) {
    return fail("MP4 ExifTool categories");
  }
  if (!mp4_exiv2 || mp4_exiv2->categories.xmp != umm::Access::none ||
      mp4_exiv2->location.container_gps != umm::Access::none ||
      mp4_exiv2->notes.find("rudimentary") == std::string::npos) {
    return fail("MP4 Exiv2 rudimentary");
  }
  const auto mov = umm::capabilitiesForType("mov");
  if (!mov.ok() || mov.value().file_type != "MOV" ||
      mov.value().preferred_backend != "exiftool") {
    return fail("MOV policy");
  }
  const auto by_mp4 = umm::capabilities(std::filesystem::path("clip.mp4"));
  const auto by_mov = umm::capabilities(std::filesystem::path("clip.mov"));
  if (!by_mp4.ok() || by_mp4.value().file_type != "MP4" || !by_mov.ok() ||
      by_mov.value().file_type != "MOV") {
    return fail("path extension MP4/MOV");
  }
  {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "umm-sniff-mp4-mov-xmp";
    std::filesystem::create_directories(dir);
    const std::filesystem::path mp4_xmp = dir / "packet.mp4";
    std::string mp4(256, '\0');
    mp4.replace(4, 4, "ftyp");
    mp4.replace(8, 4, "isom");
    mp4.replace(64, 7, "xpacket");
    std::ofstream mp4_out(mp4_xmp, std::ios::binary | std::ios::trunc);
    mp4_out.write(mp4.data(), static_cast<std::streamsize>(mp4.size()));
    mp4_out.close();
    const auto sniffed_mp4 = umm::capabilities(mp4_xmp);
    if (!sniffed_mp4.ok() || sniffed_mp4.value().file_type != "MP4") {
      return fail("MP4 ftyp before embedded XMP text");
    }
    const std::filesystem::path mov_xmp = dir / "packet.mov";
    std::string mov_bytes(256, '\0');
    mov_bytes.replace(4, 4, "ftyp");
    mov_bytes.replace(8, 4, "qt  ");
    mov_bytes.replace(64, 7, "xpacket");
    std::ofstream mov_out(mov_xmp, std::ios::binary | std::ios::trunc);
    mov_out.write(mov_bytes.data(),
                  static_cast<std::streamsize>(mov_bytes.size()));
    mov_out.close();
    const auto sniffed_mov = umm::capabilities(mov_xmp);
    if (!sniffed_mov.ok() || sniffed_mov.value().file_type != "MOV") {
      return fail("MOV qt brand before embedded XMP text");
    }
  }

  const auto heic = umm::capabilitiesForType("HEIC");
  if (!heic.ok() || heic.value().file_type != "HEIC" ||
      heic.value().preferred_backend != "exiftool" ||
      !heic.value().sidecar_recommended) {
    return fail("HEIC policy");
  }
  const umm::BackendCapability* heic_exiv2 = find_backend(heic.value(), "exiv2");
  const umm::BackendCapability* heic_et = find_backend(heic.value(), "exiftool");
  if (!heic_exiv2 || !heic_exiv2->identify_only ||
      heic_exiv2->categories != umm::CategoryAccess{} ||
      heic_exiv2->location != umm::LocationAccess{} ||
      heic_exiv2->notes.find("unsupported_capability") == std::string::npos) {
    return fail("HEIC Exiv2 conservative read containment");
  }
  if (!heic_et || heic_et->categories.exif != umm::Access::read_write ||
      heic_et->categories.xmp != umm::Access::read_write ||
      heic_et->location.gps_exif != umm::Access::read_write) {
    return fail("HEIC ExifTool write coverage");
  }
  const auto heif = umm::capabilitiesForType("HEIF");
  const auto avif = umm::capabilitiesForType("AVIF");
  const auto jxl = umm::capabilitiesForType("JXL");
  if (!heif.ok() || heif.value().preferred_backend != "exiftool" ||
      !heif.value().sidecar_recommended || !avif.ok() ||
      avif.value().preferred_backend != "exiftool" ||
      !avif.value().sidecar_recommended || !jxl.ok() ||
      jxl.value().preferred_backend != "exiftool" ||
      !jxl.value().sidecar_recommended) {
    return fail("HEIF/AVIF/JXL sidecar_recommended ExifTool");
  }
  const auto* heif_exiv2 = find_backend(heif.value(), "exiv2");
  if (!heif_exiv2 || !heif_exiv2->identify_only ||
      heif_exiv2->categories != umm::CategoryAccess{} ||
      heif_exiv2->location != umm::LocationAccess{}) {
    return fail("HEIF Exiv2 conservative read containment");
  }
  const auto by_heic = umm::capabilities(std::filesystem::path("photo.heic"));
  const auto by_heif = umm::capabilities(std::filesystem::path("photo.heif"));
  const auto by_avif = umm::capabilities(std::filesystem::path("photo.avif"));
  const auto by_cr3 = umm::capabilities(std::filesystem::path("photo.cr3"));
  const auto by_jxl = umm::capabilities(std::filesystem::path("photo.jxl"));
  if (!by_heic.ok() || by_heic.value().file_type != "HEIC" || !by_heif.ok() ||
      by_heif.value().file_type != "HEIF" || !by_avif.ok() ||
      by_avif.value().file_type != "AVIF" || !by_cr3.ok() ||
      by_cr3.value().file_type != "CR3" || !by_jxl.ok() ||
      by_jxl.value().file_type != "JXL") {
    return fail("path extension BMFF stills");
  }
  {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "umm-sniff-bmff-brands";
    std::filesystem::create_directories(dir);
    auto write_ftyp = [&](const char* name, const char* brand,
                          const char* compat = nullptr) {
      const std::filesystem::path path = dir / name;
      std::string bytes(256, '\0');
      bytes.replace(4, 4, "ftyp");
      bytes.replace(8, 4, brand);
      if (compat) {
        bytes.replace(16, 4, compat);
      }
      bytes.replace(64, 7, "xpacket");
      std::ofstream out(path, std::ios::binary | std::ios::trunc);
      out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
      out.close();
      return path;
    };
    const auto sniffed_heic =
        umm::capabilities(write_ftyp("packet.heic", "heic"));
    if (!sniffed_heic.ok() || sniffed_heic.value().file_type != "HEIC") {
      return fail("HEIC heic brand before embedded XMP text");
    }
    const auto sniffed_heix =
        umm::capabilities(write_ftyp("packet.heix.heic", "heix"));
    if (!sniffed_heix.ok() || sniffed_heix.value().file_type != "HEIC") {
      return fail("HEIC heix brand");
    }
    const auto sniffed_avif =
        umm::capabilities(write_ftyp("packet.avif", "avif"));
    if (!sniffed_avif.ok() || sniffed_avif.value().file_type != "AVIF") {
      return fail("AVIF avif brand before embedded XMP text");
    }
    const auto sniffed_cr3 =
        umm::capabilities(write_ftyp("packet.cr3", "crx "));
    if (!sniffed_cr3.ok() || sniffed_cr3.value().file_type != "CR3") {
      return fail("CR3 crx brand");
    }
    const auto sniffed_mif1 =
        umm::capabilities(write_ftyp("packet.heif", "mif1"));
    if (!sniffed_mif1.ok() || sniffed_mif1.value().file_type != "HEIF") {
      return fail("HEIF mif1 brand");
    }
    const auto sniffed_mif1_heic =
        umm::capabilities(write_ftyp("compat.heic", "mif1", "heic"));
    if (!sniffed_mif1_heic.ok() ||
        sniffed_mif1_heic.value().file_type != "HEIC") {
      return fail("mif1 major with heic compatible brand is HEIC");
    }
    const auto sniffed_unknown =
        umm::capabilities(write_ftyp("unknown.heic", "xxxx"));
    if (!sniffed_unknown.ok() || sniffed_unknown.value().file_type != "HEIC") {
      return fail("unrecognized BMFF brand falls back to extension");
    }
    const std::filesystem::path jxl_naked = dir / "naked.jxl";
    std::string naked(256, '\0');
    naked[0] = static_cast<char>(0xFF);
    naked[1] = 0x0A;
    naked.replace(64, 7, "xpacket");
    std::ofstream naked_out(jxl_naked, std::ios::binary | std::ios::trunc);
    naked_out.write(naked.data(), static_cast<std::streamsize>(naked.size()));
    naked_out.close();
    const auto sniffed_jxl = umm::capabilities(jxl_naked);
    if (!sniffed_jxl.ok() || sniffed_jxl.value().file_type != "JXL") {
      return fail("JXL naked codestream signature");
    }
    const std::filesystem::path jxl_box = dir / "box.jxl";
    std::string box(256, '\0');
    static constexpr unsigned char kJxl[] = {
        0x00, 0x00, 0x00, 0x0C, 'J', 'X', 'L', ' ', 0x0D, 0x0A, 0x87, 0x0A};
    for (std::size_t i = 0; i < sizeof(kJxl); ++i) {
      box[i] = static_cast<char>(kJxl[i]);
    }
    box.replace(12, 4, std::string("\0\0\0\x14", 4));
    box.replace(16, 4, "ftyp");
    box.replace(20, 4, "jxl ");
    box.replace(64, 7, "xpacket");
    std::ofstream box_out(jxl_box, std::ios::binary | std::ios::trunc);
    box_out.write(box.data(), static_cast<std::streamsize>(box.size()));
    box_out.close();
    const auto sniffed_jxl_box = umm::capabilities(jxl_box);
    if (!sniffed_jxl_box.ok() || sniffed_jxl_box.value().file_type != "JXL") {
      return fail("JXL ISOBMFF signature box");
    }
  }

  const auto unknown = umm::capabilitiesForType("NO_SUCH_TYPE");
  if (unknown.ok() || unknown.error().code != umm::ErrorCode::unsupported_type) {
    return fail("unknown type");
  }
  const auto empty = umm::capabilities(std::filesystem::path{});
  if (empty.ok() || empty.error().code != umm::ErrorCode::io_not_found) {
    return fail("empty path");
  }

  umm::Backend* exiv2_backend = umm::BackendManager::instance().get("exiv2");
  if (exiv2_backend && exiv2_backend->availability().available) {
    const auto ok = exiv2_backend->typeCapabilities("JPEG");
    if (!ok.ok()) {
      return fail("Exiv2 typeCapabilities JPEG");
    }
  }
  return 0;
}
