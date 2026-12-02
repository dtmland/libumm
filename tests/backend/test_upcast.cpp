#include "read_base_checks.hpp"
#include "core/call_context.hpp"
#include "core/cast.hpp"
#include "core/selective.hpp"
#include "umm/umm.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace {

int fail(const char* message) { return raw_fail(message); }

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

std::filesystem::path work_dir() {
  const auto dir = std::filesystem::temp_directory_path() / "umm-test-upcast";
  std::filesystem::create_directories(dir);
  return dir;
}

std::vector<std::uint8_t> file_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string lang_default(const std::optional<umm::PropertyValue>& property) {
  if (!property) {
    return {};
  }
  const auto* alt = std::get_if<umm::LangAlt>(&property->value.data);
  if (!alt) {
    return {};
  }
  const auto it = alt->find("x-default");
  return it == alt->end() ? std::string{} : it->second;
}

const umm::DateTime* as_dt(const std::optional<umm::PropertyValue>& property) {
  if (!property) {
    return nullptr;
  }
  return std::get_if<umm::DateTime>(&property->value.data);
}

const std::vector<umm::Structure>* as_structs(
    const std::optional<umm::PropertyValue>& property) {
  if (!property) {
    return nullptr;
  }
  return std::get_if<std::vector<umm::Structure>>(&property->value.data);
}

double struct_number(const umm::Structure& fields, const char* name) {
  const auto it = fields.find(name);
  if (it == fields.end()) {
    return 0;
  }
  if (const auto* number = std::get_if<double>(&it->second.data)) {
    return *number;
  }
  return 0;
}

bool has_cast_source(const umm::PropertyValue& property, const char* group) {
  const std::string container = std::string("cast:") + group;
  for (const umm::SourceRef& source : property.sources) {
    if (source.container == container && !source.base_key.empty()) {
      return true;
    }
  }
  return false;
}

int check_iphone(const char* backend) {
  const auto path = raw_stem("video", "iphone-style", ".mov");
  const auto before = file_bytes(path);
  umm::ReadOptions options;
  options.backend = backend;
  options.report_casts = true;
  options.upcast = std::vector<std::string>{
      "capturePosition", "recordingDevice", "videoCreated"};
  const auto read = umm::read(path, options);
  if (!read.ok()) {
    std::fprintf(stderr, "iphone upcast %s: %s\n", backend,
                 read.error().message.c_str());
    return 1;
  }
  if (file_bytes(path) != before) {
    return fail("read-time upcast modified the file");
  }
  const umm::Metadata& meta = read.value();
  const auto date = meta.get("iptc.video.dateCreated");
  const umm::DateTime* dt = as_dt(date);
  if (!dt || dt->year != 2019 || dt->month != 9 || dt->day != 5) {
    return fail("videoCreated must not replace Keys CreationDate");
  }
  const auto shot = meta.get("iptc.video.locationShot");
  const auto* items = as_structs(shot);
  if (!items || items->empty() ||
      std::fabs(struct_number(items->front(), "gpsLatitude") - 12.58243889) >
          1e-4 ||
      std::fabs(struct_number(items->front(), "gpsLongitude") + 98.11848333) >
          1e-4) {
    return fail("capturePosition upcast GPS");
  }
  if (!shot || !has_cast_source(*shot, "capturePosition") ||
      shot->preferred_source.empty()) {
    return fail("capturePosition provenance");
  }
  const auto device = meta.get("iptc.video.recordingDevice");
  const auto* rec =
      device ? std::get_if<umm::Structure>(&device->value.data) : nullptr;
  if (!rec) {
    return fail("recordingDevice upcast");
  }
  const auto make = rec->find("manufacturer");
  const auto model = rec->find("modelName");
  const auto* make_text =
      make == rec->end() ? nullptr : std::get_if<std::string>(&make->second.data);
  const auto* model_text =
      model == rec->end() ? nullptr : std::get_if<std::string>(&model->second.data);
  if (!make_text || *make_text != "Apple" || !model_text ||
      *model_text != "iPhone X") {
    return fail("recordingDevice fields");
  }
  if (!device || !has_cast_source(*device, "recordingDevice")) {
    return fail("recordingDevice provenance");
  }
  bool applied = false;
  for (const umm::CastCandidate& candidate : meta.castCandidates()) {
    if (candidate.group == "capturePosition" &&
        candidate.status == umm::CastStatus::can_cast) {
      for (const std::string& note : candidate.notes) {
        if (note == "applied on read") {
          applied = true;
        }
      }
    }
  }
  if (!applied) {
    return fail("applied cast candidate note");
  }
  return 0;
}

int check_gopro(const char* backend) {
  umm::ReadOptions plain;
  plain.backend = backend;
  const auto without =
      umm::read(raw_stem("video", "gopro-style", ".mp4"), plain);
  if (!without.ok()) {
    std::fprintf(stderr, "gopro read %s: %s\n", backend,
                 without.error().message.c_str());
    return 1;
  }
  if (without.value().get("iptc.video.dateCreated")) {
    return fail("gopro dateCreated should be empty without upcast");
  }
  umm::ReadOptions options = plain;
  options.upcast = std::vector<std::string>{"videoCreated"};
  const auto read = umm::read(raw_stem("video", "gopro-style", ".mp4"), options);
  if (!read.ok()) {
    std::fprintf(stderr, "gopro upcast %s: %s\n", backend,
                 read.error().message.c_str());
    return 1;
  }
  const auto date = read.value().get("iptc.video.dateCreated");
  const umm::DateTime* dt = as_dt(date);
  if (!dt || dt->year != 2016 || dt->month != 1 || dt->day != 7 ||
      dt->hour != 20 || dt->minute != 5) {
    return fail("videoCreated upcast date");
  }
  if (!date || !has_cast_source(*date, "videoCreated")) {
    return fail("videoCreated provenance");
  }
  return 0;
}

int check_selective(const char* backend) {
  umm::ReadOptions options;
  options.backend = backend;
  options.properties = std::vector<std::string>{"iptc.video.locationShot"};
  options.upcast = std::vector<std::string>{"capturePosition", "recordingDevice"};
  const auto read =
      umm::read(raw_stem("video", "iphone-style", ".mov"), options);
  if (!read.ok()) {
    std::fprintf(stderr, "selective upcast %s: %s\n", backend,
                 read.error().message.c_str());
    return 1;
  }
  if (!read.value().dumpAll().empty() || !read.value().dumpUnmapped().empty()) {
    return fail("selective upcast must keep dumps empty");
  }
  if (!read.value().get("iptc.video.locationShot")) {
    return fail("selective upcast missed listed target");
  }
  if (read.value().get("iptc.video.recordingDevice")) {
    return fail("selective upcast applied an unlisted target");
  }
  return 0;
}

int check_capture_companions() {
  auto* backend = umm::BackendManager::instance().get("exiftool");
  const auto jpeg = work_dir() / "capture-companion-gps.jpg";
  std::filesystem::copy_file(raw_jpeg("iphone-heic-layout.jpg"), jpeg,
                             std::filesystem::copy_options::overwrite_existing);
  umm::BaseChanges gps_changes;
  for (const auto& [key, value] : std::vector<std::pair<std::string, std::string>>{
           {"GPSLatitude", "23.5"}, {"GPSLatitudeRef", "S"},
           {"GPSLongitude", "87.5"}, {"GPSLongitudeRef", "W"},
           {"GPSAltitude", "12"}, {"GPSAltitudeRef", "Below Sea Level"}}) {
    gps_changes.upserts.push_back(
        {{"Exif", "Exif.GPSInfo." + key}, "string", value});
  }
  if (!backend->writeBase(jpeg, gps_changes).ok()) {
    return fail("write GPS companion fixture");
  }
  const auto full_doc = backend->readBase(jpeg);
  if (!full_doc.ok()) return fail("read full GPS companion fixture");
  std::vector<std::string> tags;
  umm::internal::append_upcast_source_tags(tags, {"capturePosition"});
  umm::Result<umm::BaseDocument> selective_doc = [&]() {
    umm::internal::SelectiveTagGuard guard(&tags);
    return backend->readBase(jpeg);
  }();
  if (!selective_doc.ok()) return fail("read selective GPS companion fixture");
  auto gps_result = [](const umm::BaseDocument& document) {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase(document.entries);
    umm::CastOptions options;
    options.groups = {"capturePosition"};
    auto candidates = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    umm::internal::apply_cast_candidates(metadata, candidates, options, nullptr);
    return std::pair{std::move(candidates), std::move(metadata)};
  };
  const auto full = gps_result(full_doc.value());
  const auto selective = gps_result(selective_doc.value());
  if (full.first.empty() || full.first != selective.first ||
      std::find(full.first.front().notes.begin(), full.first.front().notes.end(),
                "H20 extra GPS tags stay unmapped") == full.first.front().notes.end()) {
    return fail("selective GPS companion candidate differs from full");
  }
  const auto full_shot = full.second.get("iptc.video.locationShot");
  const auto selected_shot = selective.second.get("iptc.video.locationShot");
  const auto* location = as_structs(selected_shot);
  if (!full_shot || !selected_shot || full_shot->value != selected_shot->value ||
      !location || location->empty() ||
      std::fabs(struct_number(location->front(), "gpsLatitude") + 23.5) > 1e-4 ||
      std::fabs(struct_number(location->front(), "gpsLongitude") + 87.5) > 1e-4 ||
      std::fabs(struct_number(location->front(), "gpsAltitude") + 12) > 1e-4) {
    return fail("selective GPS companion coordinates differ from full");
  }

  const auto mov = work_dir() / "capture-companion-role.mov";
  std::filesystem::copy_file(raw_stem("video", "iphone-style", ".mov"), mov,
                             std::filesystem::copy_options::overwrite_existing);
  umm::ReadOptions base_options;
  base_options.backend = "exiftool";
  base_options.merge_sidecar = false;
  const auto base_read = umm::read(mov, base_options);
  if (!base_read.ok() ||
      !base_read.value().dumpValue({"QuickTime", "QuickTime.Keys.GPSCoordinates"})) {
    return fail("legacy Keys GPS base lookup");
  }
  umm::BaseChanges role;
  role.upserts.push_back(
      {{"QuickTime", "QuickTime.Keys.location.role"}, "string", "Real Location"});
  if (!backend->writeBase(mov, role).ok()) return fail("write role companion fixture");
  umm::ReadOptions options;
  options.backend = "exiftool";
  options.merge_sidecar = false;
  options.report_casts = true;
  const auto full_role = umm::read(mov, options);
  options.properties = std::vector<std::string>{"iptc.video.locationShot"};
  const auto selected_role = umm::read(mov, options);
  auto find_capture = [](const umm::Metadata& metadata) -> const umm::CastCandidate* {
    for (const auto& item : metadata.castCandidates()) {
      if (item.group == "capturePosition" && item.direction == umm::CastDirection::up) {
        return &item;
      }
    }
    return nullptr;
  };
  if (!full_role.ok() || !selected_role.ok() || find_capture(full_role.value()) ||
      find_capture(selected_role.value())) {
    return fail("nonshooting Keys must not produce capture candidate");
  }
  const auto bytes = file_bytes(mov);
  const auto byte_role = umm::read(std::as_bytes(std::span(bytes)), options);
  bool batch_matches = false;
  const std::vector<std::filesystem::path> paths{mov};
  const auto batch = umm::readMany(paths, options,
      [&](const auto&, umm::Result<umm::Metadata> result) {
        batch_matches = result.ok() && !find_capture(result.value());
      });
  if (!byte_role.ok() || find_capture(byte_role.value()) ||
      !batch.ok() || !batch_matches) {
    return fail("bytes or batch role candidate differs from full");
  }
  options.report_casts = false;
  options.upcast = std::vector<std::string>{"capturePosition"};
  const auto selected_upcast = umm::read(mov, options);
  options.properties.reset();
  const auto full_upcast = umm::read(mov, options);
  if (!selected_upcast.ok() || !full_upcast.ok() ||
      find_capture(selected_upcast.value()) || find_capture(full_upcast.value()) ||
      selected_upcast.value().get("iptc.video.locationShot") ||
      full_upcast.value().get("iptc.video.locationShot")) {
    return fail("nonshooting Keys must not upcast via Composite");
  }
  umm::BaseChanges loci;
  loci.upserts.push_back(
      {{"ExifTool", "ExifTool.UserData.LocationInformation"}, "string",
       "Independent Role=shooting Lat=30 Lon=20 Alt=5 Body=Earth Notes="});
  if (!backend->writeBase(mov, loci).ok()) return fail("write independent loci");
  const auto independent = umm::read(mov, options);
  const auto independent_shot = independent.ok()
      ? independent.value().get("iptc.video.locationShot") : std::nullopt;
  const auto* independent_locations = as_structs(independent_shot);
  if (!independent_locations || independent_locations->empty() ||
      std::fabs(struct_number(independent_locations->front(), "gpsLatitude") - 30) > 1e-4 ||
      std::fabs(struct_number(independent_locations->front(), "gpsLongitude") - 20) > 1e-4) {
    return fail("independent loci GPS must survive Keys role");
  }
  options.properties = std::vector<std::string>{"iptc.video.locationShot"};
  const auto independent_selective = umm::read(mov, options);
  const auto independent_selective_shot = independent_selective.ok()
      ? independent_selective.value().get("iptc.video.locationShot") : std::nullopt;
  if (!independent_selective_shot ||
      independent_selective_shot->value != independent_shot->value) {
    return fail("selective independent loci GPS differs from full read");
  }
  const auto independent_bytes = file_bytes(mov);
  const auto independent_buffer =
      umm::read(std::as_bytes(std::span(independent_bytes)), options);
  bool independent_batch_ok = false;
  const auto independent_batch = umm::readMany(paths, options, [&](const auto&, auto result) {
    const auto property = result.ok()
        ? result.value().get("iptc.video.locationShot") : std::nullopt;
    independent_batch_ok = property && property->value == independent_shot->value;
  });
  if (!independent_buffer.ok() ||
      !independent_buffer.value().get("iptc.video.locationShot") ||
      independent_buffer.value().get("iptc.video.locationShot")->value !=
          independent_shot->value ||
      !independent_batch.ok() || !independent_batch_ok) {
    return fail("buffer/batch independent loci GPS differs from full read");
  }
  for (const std::string role : {"real", "fictional"}) {
    loci.upserts.front().value =
        "Independent Role=" + role + " Lat=30 Lon=20 Alt=5 Body=Earth Notes=";
    if (!backend->writeBase(mov, loci).ok()) {
      return fail("write nonshooting independent loci");
    }
    const auto nonshooting = umm::read(mov, options);
    if (!nonshooting.ok() || nonshooting.value().get("iptc.video.locationShot")) {
      return fail("loci must honor its own nonshooting role");
    }
  }
  return 0;
}

int check_location_roles() {
  auto* backend = umm::BackendManager::instance().get("exiftool");
  for (const std::string role : {"", "0", "1", "2", "99"}) {
    const auto path = work_dir() / ("location-role-" + role + ".mov");
    std::filesystem::copy_file(raw_stem("video", "minimal", ".mov"), path,
                              std::filesystem::copy_options::overwrite_existing);
    umm::BaseChanges seed;
    seed.upserts.push_back(
        {{"QuickTime", "QuickTime.Keys.location.ISO6709"}, "string", "+37-122/"});
    if (!role.empty()) {
      // The # suffix bypasses ExifTool PrintConv, including unknown role 99.
      seed.upserts.push_back(
          {{"QuickTime", "QuickTime.Keys.LocationRole#"}, "string", role});
    }
    if (!backend->writeBase(path, seed).ok()) {
      return fail("seed Keys role matrix");
    }
    const bool shooting = role.empty() || role == "0";
    for (const bool upcast : {false, true}) {
      for (const bool selective : {false, true}) {
        umm::ReadOptions options;
        options.backend = "exiftool";
        options.merge_sidecar = false;
        options.report_casts = true;
        if (upcast) options.upcast = std::vector<std::string>{"capturePosition"};
        if (selective) {
          options.properties = std::vector<std::string>{"iptc.video.locationShot"};
        }
        auto check = [&](const umm::Result<umm::Metadata>& result) {
          if (!result.ok()) return false;
          const auto& metadata = result.value();
          const auto property = metadata.get("iptc.video.locationShot");
          if (property.has_value() != (shooting && upcast)) return false;
          bool candidate = false;
          for (const auto& item : metadata.castCandidates()) {
            if (item.group == "capturePosition") {
              candidate = true;
              if (item.source_id != "QuickTime.Keys.location.ISO6709") return false;
            }
          }
          if (candidate != shooting) return false;
          if (!selective) {
            for (const auto& entry : metadata.dumpAll()) {
              if (entry.key.key.rfind("Exif.GPSInfo.", 0) == 0) return false;
            }
            if (!metadata.dumpValue({"QuickTime", "QuickTime.Keys.GPSCoordinates"})) {
              return false;
            }
          }
          return true;
        };
        const auto full = umm::read(path, options);
        const auto bytes = file_bytes(path);
        const auto buffer = umm::read(std::as_bytes(std::span(bytes)), options);
        bool batch_ok = false;
        const std::vector<std::filesystem::path> paths{path};
        const auto batch = umm::readMany(paths, options, [&](const auto&, auto result) {
          batch_ok = check(result);
        });
        if (!check(full) || !check(buffer) || !batch.ok() || !batch_ok) {
          return fail("Keys role matrix failed path/buffer/batch or selective read");
        }
      }
    }

    // A caller-created payload has no base snapshot: protect the live role.
    umm::Metadata payload;
    payload.setMediaDomain(umm::MediaDomain::video);
    if (role == "2") {
      payload.assignBase({
          {{"QuickTime", "QuickTime.Keys.location.role"}, "string", "0"}});
    }
    umm::Structure gps{{"gpsLatitude", umm::Value{shooting ? 37.0 : 10.0}},
                       {"gpsLongitude", umm::Value{shooting ? -122.0 : 20.0}}};
    (void)payload.set("iptc.video.locationShot",
                      umm::Value{std::vector<umm::Structure>{gps}});
    umm::WriteOptions write_options;
    write_options.backend = "exiftool";
    const auto written = umm::write(path, payload, write_options);
    if (!written.ok()) return fail("write role-protected location");
    umm::ReadOptions read_options;
    read_options.backend = "exiftool";
    read_options.merge_sidecar = false;
    const auto after = umm::read(path, read_options);
    if (!after.ok()) return fail("read role-protected location");
    const auto keys = after.value().dumpValue(
        {"QuickTime", "QuickTime.Keys.location.ISO6709"});
    const auto userdata = after.value().dumpValue(
        {"QuickTime", "QuickTime.UserData.GPSCoordinates"});
    if (!keys || !userdata ||
        (!shooting && *keys != "37 -122") ||
        userdata->find(shooting ? "37" : "10") == std::string::npos ||
        after.value().dumpValue({"QuickTime", "QuickTime.Keys.location.role"}) !=
            (role.empty() ? std::nullopt : std::optional<std::string>{role})) {
      return fail("write must preserve nonshooting Keys/role and allow independent xyz");
    }
  }
  return 0;
}

int check_write_follows(const char* backend) {
  const auto dest = work_dir() / "upcast-write.mov";
  std::filesystem::copy_file(raw_stem("video", "iphone-style", ".mov"), dest,
                             std::filesystem::copy_options::overwrite_existing);
  umm::ReadOptions options;
  options.backend = backend;
  options.upcast = std::vector<std::string>{"capturePosition"};
  const auto read = umm::read(dest, options);
  if (!read.ok()) {
    return fail("upcast before write");
  }
  umm::WriteOptions write_options;
  write_options.backend = backend;
  const auto written = umm::write(dest, read.value(), write_options);
  if (!written.ok()) {
    std::fprintf(stderr, "write upcast metadata: %s\n",
                 written.error().message.c_str());
    return 1;
  }
  umm::ReadOptions plain;
  plain.backend = backend;
  const auto again = umm::read(dest, plain);
  if (!again.ok() || !again.value().get("iptc.video.locationShot")) {
    return fail("write of upcast metadata did not persist locationShot");
  }
  return 0;
}

const umm::Structure* as_struct(const std::optional<umm::PropertyValue>& property) {
  if (!property) {
    return nullptr;
  }
  return std::get_if<umm::Structure>(&property->value.data);
}

const std::string* struct_text(const umm::Structure* fields, const char* name) {
  if (!fields) {
    return nullptr;
  }
  const auto it = fields->find(name);
  if (it == fields->end()) {
    return nullptr;
  }
  return std::get_if<std::string>(&it->second.data);
}

int check_technical(const char* backend) {
  const char* files[] = {"technical.mp4", "technical-rotated.mp4", "technical.mov",
                         "technical-rotated.mov"};
  for (const char* name : files) {
    const auto path = raw_stem("video", name, "");
    std::vector<std::uint8_t> before = file_bytes(path);
    umm::ReadOptions options;
    options.backend = backend;
    options.upcast = std::vector<std::string>{"videoTechnical"};
    const auto read = umm::read(path, options);
    if (!read.ok()) {
      std::fprintf(stderr, "technical upcast %s %s: %s\n", backend, name,
                   read.error().message.c_str());
      return 1;
    }
    if (file_bytes(path) != before) {
      return fail("videoTechnical read modified the file");
    }
    const umm::Metadata& meta = read.value();
    if (std::string(backend) == "exiftool") {
      const auto& size = meta.technical().pixelSize;
      if (!size || size->value.width != 16 || size->value.height != 16) {
        return fail("technical view pixel size");
      }
    }
    const auto duration_property = meta.get("iptc.video.fileDuration");
    const auto frame_property = meta.get("iptc.video.frameSize");
    const auto* duration = as_struct(duration_property);
    const std::string* seconds = struct_text(duration, "timeValue");
    const auto* frame = as_struct(frame_property);
    const auto width = frame ? frame->find("widthPixels") : umm::Structure::const_iterator{};
    const auto height = frame ? frame->find("heightPixels") : umm::Structure::const_iterator{};
    const double* width_n =
        frame && width != frame->end() ? std::get_if<double>(&width->second.data)
                                       : nullptr;
    const double* height_n =
        frame && height != frame->end()
            ? std::get_if<double>(&height->second.data)
            : nullptr;
    const auto orientation = meta.get("iptc.video.orientation");
    const double* turned =
        orientation ? std::get_if<double>(&orientation->value.data) : nullptr;
    const bool rotated = std::string(name).find("rotated") != std::string::npos;
    if (!seconds || std::fabs(std::stod(*seconds) - 0.1) > 1e-6 || !width_n ||
        *width_n != 16 || !height_n || *height_n != 16 || !turned ||
        *turned != (rotated ? 6.0 : 1.0)) {
      std::fprintf(stderr, "technical values %s\n", name);
      return fail("videoTechnical fixture values");
    }
    const auto rate = meta.get("iptc.video.videoFrameRate");
    const double* rate_n = rate ? std::get_if<double>(&rate->value.data) : nullptr;
    const auto audio = meta.get("iptc.video.audioSampleRate");
    const double* audio_n =
        audio ? std::get_if<double>(&audio->value.data) : nullptr;
    if (!rate_n || *rate_n != 10 || !audio_n || *audio_n != 8000) {
      return fail("videoTechnical rate");
    }
    if (!orientation->preferred_source.empty() &&
        orientation->preferred_source.find("Rotation") == std::string::npos &&
        orientation->preferred_source.find("MatrixStructure") == std::string::npos) {
      return fail("videoTechnical orientation provenance");
    }
  }

  umm::ReadOptions selective;
  selective.backend = backend;
  selective.upcast = std::vector<std::string>{"videoTechnical"};
  selective.properties = std::vector<std::string>{"iptc.video.fileDuration",
                                                   "technical.orientation"};
  const auto partial =
      umm::read(raw_stem("video", "technical.mp4", ""), selective);
  if (!partial.ok() || !partial.value().get("iptc.video.fileDuration")) {
    return fail("selective videoTechnical duration");
  }
  if (!partial.value().dumpAll().empty()) {
    return fail("selective videoTechnical dump");
  }
  umm::ReadOptions unknown = selective;
  unknown.properties = std::vector<std::string>{"technical.notAField"};
  const auto rejected = umm::read(raw_stem("video", "technical.mp4", ""), unknown);
  if (rejected.ok() || rejected.error().code != umm::ErrorCode::unknown_property) {
    return fail("unknown technical pseudo-id");
  }
  return 0;
}

int check_exiv2_gap() {
  umm::Backend* exiv2 = umm::BackendManager::instance().get("exiv2");
  if (!exiv2 || !exiv2->availability().available) {
    return 0;
  }
  umm::ReadOptions options;
  options.backend = "exiv2";
  options.upcast = std::vector<std::string>{"videoTechnical"};
  const auto read = umm::read(raw_stem("video", "technical-rotated.mp4", ""), options);
  if (!read.ok()) {
    if (read.error().code == umm::ErrorCode::unsupported_type ||
        read.error().code == umm::ErrorCode::format_unrecognized) {
      return 0;
    }
    std::fprintf(stderr, "exiv2 technical read: %s\n", read.error().message.c_str());
    return 1;
  }
  if (read.value().get("iptc.video.fileDuration") ||
      read.value().get("iptc.video.frameSize") ||
      read.value().get("iptc.video.orientation")) {
    return fail("bundled Exiv2 must not report videoTechnical values");
  }
  return 0;
}

int check_windows_xp(const char* backend) {
  const auto path = raw_stem("jpeg", "windows-xp", ".jpg");
  const auto before = file_bytes(path);
  umm::ReadOptions options;
  options.backend = backend;
  options.report_casts = true;
  options.upcast = std::vector<std::string>{"windowsXP", "exifUserComment"};
  const auto read = umm::read(path, options);
  if (!read.ok()) {
    std::fprintf(stderr, "windows xp %s: %s\n", backend, read.error().message.c_str());
    return 1;
  }
  if (file_bytes(path) != before) {
    return fail("windows xp upcast modified the file");
  }
  if (lang_default(read.value().get("iptc.photo.title")) != "Caf\xC3\xA9 Title") {
    return fail("windows xp title");
  }
  if (lang_default(read.value().get("iptc.photo.description")) != "Photo comment") {
    return fail("windows xp description");
  }
  const auto keywords = read.value().get("iptc.photo.keywords");
  const auto* words =
      keywords ? std::get_if<std::vector<std::string>>(&keywords->value.data)
               : nullptr;
  if (!words || words->size() != 2) {
    return fail("windows xp keywords");
  }
  const auto creators = read.value().get("iptc.photo.creator");
  const auto* names =
      creators ? std::get_if<std::vector<std::string>>(&creators->value.data)
               : nullptr;
  if (!names || names->size() != 2) {
    return fail("windows xp creator");
  }
  const auto title = read.value().get("iptc.photo.title");
  if (!title || !has_cast_source(*title, "windowsXP") ||
      title->preferred_source != "Exif.Image.XPTitle") {
    return fail("windows xp provenance");
  }
  bool windows_xp_listed = false;
  bool user_comment_listed = false;
  for (const umm::CastCandidate& candidate : read.value().castCandidates()) {
    if (candidate.group == "windowsXP") {
      windows_xp_listed = true;
    } else if (candidate.group == "exifUserComment") {
      user_comment_listed = true;
    }
  }
  if (!windows_xp_listed || !user_comment_listed) {
    return fail("castCandidates must list windowsXP and exifUserComment");
  }
  return 0;
}

int check_windows_xp_kept(const char* backend) {
  umm::ReadOptions options;
  options.backend = backend;
  options.upcast = std::vector<std::string>{"windowsXP"};
  options.report_casts = true;
  const auto read = umm::read(raw_stem("jpeg", "windows-xp-kept", ".jpg"), options);
  if (!read.ok()) {
    std::fprintf(stderr, "windows xp kept %s: %s\n", backend,
                 read.error().message.c_str());
    return 1;
  }
  if (lang_default(read.value().get("iptc.photo.title")) != "Kept title") {
    return fail("existing XMP title must win");
  }
  if (lang_default(read.value().get("iptc.photo.description")) !=
      "Filled description") {
    return fail("kept title must not block description");
  }
  bool needs = false;
  for (const umm::CastCandidate& candidate : read.value().castCandidates()) {
    if (candidate.target_id == "iptc.photo.title" &&
        candidate.status == umm::CastStatus::needs_force) {
      needs = true;
    }
  }
  if (!needs) {
    return fail("kept title must be needs_force");
  }
  return 0;
}

int check_windows_xp_selective(const char* backend) {
  umm::ReadOptions options;
  options.backend = backend;
  options.properties = std::vector<std::string>{"iptc.photo.title"};
  options.upcast = std::vector<std::string>{"windowsXP"};
  const auto read = umm::read(raw_stem("jpeg", "windows-xp", ".jpg"), options);
  if (!read.ok()) {
    return fail("selective windows xp");
  }
  if (!read.value().dumpAll().empty() || !read.value().dumpUnmapped().empty()) {
    return fail("selective windows xp dumps");
  }
  if (lang_default(read.value().get("iptc.photo.title")).empty()) {
    return fail("selective windows xp missed title");
  }
  if (read.value().get("iptc.photo.keywords")) {
    return fail("selective windows xp applied keywords");
  }
  return 0;
}

int check_png_text(const char* backend) {
  const auto path = raw_stem("png", "text-chunks", ".png");
  const auto before = file_bytes(path);
  umm::ReadOptions options;
  options.backend = backend;
  options.report_casts = true;
  options.upcast = std::vector<std::string>{"pngText"};
  const auto read = umm::read(path, options);
  if (!read.ok()) {
    std::fprintf(stderr, "png text %s: %s\n", backend, read.error().message.c_str());
    return 1;
  }
  if (file_bytes(path) != before) {
    return fail("png text upcast modified the file");
  }
  if (std::string(backend) == "exiftool") {
    if (lang_default(read.value().get("iptc.photo.title")) != "PNG Title" ||
        lang_default(read.value().get("iptc.photo.description")) !=
            "PNG Description" ||
        lang_default(read.value().get("iptc.photo.copyrightNotice")) !=
            "PNG Copyright") {
      return fail("exiftool png text");
    }
    const auto creators = read.value().get("iptc.photo.creator");
    const auto* names =
        creators ? std::get_if<std::vector<std::string>>(&creators->value.data)
                 : nullptr;
    if (!names || names->size() != 1 || (*names)[0] != "PNG Author") {
      return fail("exiftool png author");
    }
  } else if (lang_default(read.value().get("iptc.photo.description")) !=
                 "PNG Description" ||
             read.value().get("iptc.photo.title")) {
    return fail("exiv2 png text is description only");
  }
  bool listed = false;
  for (const umm::CastCandidate& candidate : read.value().castCandidates()) {
    if (candidate.group == "pngText") {
      listed = true;
    }
  }
  if (!listed) {
    return fail("castCandidates must list pngText");
  }
  umm::ReadOptions unicode;
  unicode.backend = backend;
  unicode.report_casts = true;
  unicode.upcast = std::vector<std::string>{"pngText"};
  const auto itxt = umm::read(raw_stem("png", "text-itxt", ".png"), unicode);
  if (!itxt.ok()) {
    return fail("png itxt read");
  }
  if (std::string(backend) == "exiftool" &&
      lang_default(itxt.value().get("iptc.photo.title")) != "T\xC3\xADtulo") {
    return fail("png itxt title");
  }
  return 0;
}

int check_hierarchical_keywords(const char* backend) {
  const auto path = raw_stem("jpeg", "hierarchical-keywords", ".jpg");
  const auto before = file_bytes(path);
  umm::ReadOptions options;
  options.backend = backend;
  options.report_casts = true;
  options.upcast = std::vector<std::string>{"hierarchicalKeywords"};
  const auto read = umm::read(path, options);
  if (!read.ok()) {
    std::fprintf(stderr, "hierarchical keywords %s: %s\n", backend,
                 read.error().message.c_str());
    return 1;
  }
  if (file_bytes(path) != before) {
    return fail("hierarchical keywords upcast modified the file");
  }
  const auto keywords = read.value().get("iptc.photo.keywords");
  const auto* words =
      keywords ? std::get_if<std::vector<std::string>>(&keywords->value.data)
               : nullptr;
  // Existing flat keywords [alpha, beta] keep their order; the leaf terms of
  // lr:hierarchicalSubject (Paris, Tree) are appended; the overlapping "alpha"
  // leaf is deduped (H4 union, H6 leaf term).
  const std::vector<std::string> expected = {"alpha", "beta", "Paris", "Tree"};
  if (!words || *words != expected) {
    return fail("hierarchical keywords union");
  }
  if (!has_cast_source(*keywords, "hierarchicalKeywords")) {
    return fail("hierarchical keywords provenance");
  }
  bool listed = false;
  for (const umm::CastCandidate& candidate : read.value().castCandidates()) {
    if (candidate.group == "hierarchicalKeywords") {
      listed = true;
    }
  }
  if (!listed) {
    return fail("castCandidates must list hierarchicalKeywords");
  }
  return 0;
}

int check_people_regions(const char* backend, const char* fixture,
                         const std::vector<std::string>& expected) {
  const auto path = raw_stem("jpeg", fixture, ".jpg");
  const auto before = file_bytes(path);
  umm::ReadOptions options;
  options.backend = backend;
  const auto plain = umm::read(path, options);
  if (!plain.ok() || plain.value().personShown()) {
    return fail("region names must not be cast without opt-in");
  }
  options.upcast = std::vector<std::string>{"regionsPeople"};
  options.report_casts = true;
  for (const bool selective : {false, true}) {
    if (selective) {
      options.properties = std::vector<std::string>{"iptc.photo.personShownInTheImage"};
    }
    const auto read = umm::read(path, options);
    if (!read.ok()) {
      std::fprintf(stderr, "regionsPeople %s %s: %s\n", backend, fixture,
                   read.error().message.c_str());
      return 1;
    }
    const auto property = read.value().get("iptc.photo.personShownInTheImage");
    const auto* names =
        property ? std::get_if<std::vector<std::string>>(&property->value.data) : nullptr;
    if (!names || *names != expected || !has_cast_source(*property, "regionsPeople")) {
      return fail("regionsPeople name union or provenance");
    }
    const auto people_value = read.value().personShown();
    const auto* people = as_structs(people_value);
    if (!people || people->size() != expected.size()) {
      return fail("personShown must expose region names");
    }
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto name = (*people)[i].find("name");
      const auto* alt = name == (*people)[i].end()
                            ? nullptr
                            : std::get_if<umm::LangAlt>(&name->second.data);
      if (!alt || alt->find("x-default") == alt->end() ||
          alt->at("x-default") != expected[i]) {
        return fail("personShown name differs from canonical name");
      }
    }
    if (selective && !read.value().dumpAll().empty()) {
      return fail("selective region upcast must not retain base entries");
    }
  }
  const auto copy = work_dir() / (std::string(fixture) + "-" + backend + ".jpg");
  std::filesystem::copy_file(path, copy, std::filesystem::copy_options::overwrite_existing);
  umm::CastOptions cast_options;
  cast_options.groups = {"regionsPeople"};
  cast_options.dry_run = false;
  const auto casted = umm::cast(copy, umm::CastDirection::up, cast_options);
  if (!casted.ok() || !casted.value().metadata.personShown()) {
    return fail("explicit regionsPeople cast must expose names through personShown");
  }
  const auto after = umm::read(copy, umm::ReadOptions{.backend = backend});
  if (!after.ok()) return fail("read explicit region cast output");
  auto region_entries = [](const umm::Metadata& metadata) {
    std::vector<std::pair<std::string, std::string>> entries;
    for (const auto& entry : metadata.dumpAll()) {
      if (entry.key.key.rfind("Xmp.mwg-rs.Regions", 0) == 0 ||
          entry.key.key.rfind("Xmp.MP.RegionInfo", 0) == 0) {
        entries.emplace_back(entry.key.key, entry.value);
      }
    }
    return entries;
  };
  if (region_entries(plain.value()).empty() ||
      region_entries(plain.value()) != region_entries(after.value())) {
    return fail("explicit cast must preserve the region source");
  }
  if (file_bytes(path) != before) return fail("region upcast modified the file");
  return 0;
}

int check_selective_region_previews() {
  const std::vector<std::filesystem::path> paths = {
      raw_stem("jpeg", "mwg-people-regions", ".jpg"),
      raw_stem("jpeg", "microsoft-people-regions", ".jpg")};
  const std::vector<std::string> previews = {"Alice; Bob", "Carol; Dave"};
  constexpr auto target = "iptc.photo.personShownInTheImage";
  auto candidate = [](const umm::Metadata& metadata) -> const umm::CastCandidate* {
    for (const auto& item : metadata.castCandidates()) {
      if (item.group == "regionsPeople" && item.direction == umm::CastDirection::up) {
        return &item;
      }
    }
    return nullptr;
  };
  umm::ReadOptions options;
  options.backend = "exiftool";
  options.merge_sidecar = false;
  options.report_casts = true;
  std::vector<umm::CastCandidate> expected;
  std::vector<umm::Value> expected_values;
  for (std::size_t i = 0; i < paths.size(); ++i) {
    const auto full = umm::read(paths[i], options);
    if (!full.ok() || !candidate(full.value()) || !full.value().get(target)) {
      return fail("full region preview fixture");
    }
    expected.push_back(*candidate(full.value()));
    expected_values.push_back(full.value().get(target)->value);
    if (expected.back().source_preview != previews[i] ||
        expected.back().status != umm::CastStatus::can_cast) {
      return fail("full region preview content");
    }
  }
  options.properties = std::vector<std::string>{target};
  auto check = [&](const umm::Result<umm::Metadata>& result, std::size_t i) {
    if (!result.ok() || !candidate(result.value()) ||
        *candidate(result.value()) != expected[i] || !result.value().get(target) ||
        result.value().get(target)->value != expected_values[i] ||
        !result.value().dumpAll().empty() || !result.value().dumpUnmapped().empty() ||
        result.value().get("iptc.photo.creator")) {
      return false;
    }
    return true;
  };
  for (bool empty_upcast : {false, true}) {
    if (empty_upcast) options.upcast = std::vector<std::string>{};
    for (std::size_t i = 0; i < paths.size(); ++i) {
      const auto bytes = file_bytes(paths[i]);
      if (!check(umm::read(paths[i], options), i) ||
          !check(umm::read(std::as_bytes(std::span(bytes)), options), i)) {
        return fail("selective path or bytes region preview");
      }
    }
    std::size_t count = 0;
    bool matched = true;
    const auto batch = umm::readMany(
        paths, options, [&](const auto& path, umm::Result<umm::Metadata> result) {
          if (count >= paths.size() || path != paths[count] || !check(result, count)) {
            matched = false;
          }
          ++count;
        });
    if (!batch.ok() || !matched || count != paths.size()) {
      return fail("selective batch region preview");
    }
  }
  options.properties = std::vector<std::string>{"iptc.photo.creator"};
  const auto unrelated = umm::read(paths[0], options);
  if (!unrelated.ok() || !candidate(unrelated.value()) ||
      candidate(unrelated.value())->source_preview != previews[0] ||
      !candidate(unrelated.value())->target_preview.empty() ||
      unrelated.value().get(target) || !unrelated.value().dumpAll().empty()) {
    return fail("unrelated selective property must not be reconciled");
  }
  options.report_casts = false;
  const auto no_report = umm::read(paths[0], options);
  if (!no_report.ok() || !no_report.value().castCandidates().empty() ||
      no_report.value().get(target)) {
    return fail("disabled report must not apply or report region casts");
  }
  return 0;
}

int check_region_carriers(const char* backend) {
  const auto jpeg = work_dir() / (std::string("regions-carriers-") + backend + ".jpg");
  std::filesystem::copy_file(raw_jpeg("mwg-people-regions.jpg"), jpeg,
                             std::filesystem::copy_options::overwrite_existing);
  const auto sidecar = umm::sidecarPath(jpeg);
  {
    std::ofstream out(sidecar, std::ios::binary | std::ios::trunc);
    out << R"XML(<x:xmpmeta xmlns:x="adobe:ns:meta/">
<rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#">
<rdf:Description rdf:about="" xmlns:mwg-rs="http://www.metadataworkinggroup.com/schemas/regions/">
<mwg-rs:Regions rdf:parseType="Resource"><mwg-rs:RegionList><rdf:Bag>
<rdf:li rdf:parseType="Resource"><mwg-rs:Name>Leaked name</mwg-rs:Name></rdf:li>
<rdf:li rdf:parseType="Resource"><mwg-rs:Name>Sidecar face</mwg-rs:Name><mwg-rs:Type>Face</mwg-rs:Type></rdf:li>
<rdf:li rdf:parseType="Resource"><mwg-rs:Name>Sidecar pet</mwg-rs:Name><mwg-rs:Type>Pet</mwg-rs:Type></rdf:li>
</rdf:Bag></mwg-rs:RegionList></mwg-rs:Regions>
</rdf:Description></rdf:RDF></x:xmpmeta>)XML";
    if (!out) return fail("write region sidecar");
  }
  const std::vector<std::string> expected = {"Alice", "Existing", "Bob", "Sidecar face"};
  umm::ReadOptions options;
  options.backend = backend;
  options.report_casts = true;
  options.upcast = std::vector<std::string>{"regionsPeople"};
  for (const bool selective : {false, true}) {
    if (selective) options.properties = std::vector<std::string>{"iptc.photo.personShownInTheImage"};
    const auto read = umm::read(jpeg, options);
    if (!read.ok()) {
      std::fprintf(stderr, "region carrier read %s: %s\n", backend,
                   read.error().message.c_str());
      return 1;
    }
    const auto property = read.value().get("iptc.photo.personShownInTheImage");
    const auto* names =
        property ? std::get_if<std::vector<std::string>>(&property->value.data) : nullptr;
    if (!names || *names != expected) return fail("region carrier mixing on read");
    for (const auto& source : property->sources) {
      if (source.container == "cast:regionsPeople" &&
          source.base_key.find("RegionList[3]") != std::string::npos) {
        return fail("non-face provenance on read");
      }
    }
  }
  umm::CastOptions cast_options;
  cast_options.groups = {"regionsPeople"};
  const auto preview = umm::cast(jpeg, umm::CastDirection::up, cast_options);
  if (!preview.ok() || preview.value().candidates.size() != 1 ||
      preview.value().candidates[0].source_preview != "Alice; Bob; Sidecar face") {
    return fail("region carrier mixing in cast preview");
  }
  const auto description = umm::describe("iptc.photo.personShownInTheImage", jpeg);
  if (!description.ok()) return fail("describe region carrier fixture");
  bool found = false;
  for (const auto& property : description.value().properties) {
    for (const auto& candidate : property.layers.cast_groups) {
      if (candidate.group == "regionsPeople") {
        found = true;
        if (candidate.source_preview != "Alice; Bob; Sidecar face") {
          return fail("region carrier mixing in describe");
        }
      }
    }
  }
  if (!found) return fail("describe missing regionsPeople candidate");
  cast_options.dry_run = false;
  const auto applied = umm::cast(jpeg, umm::CastDirection::up, cast_options);
  if (!applied.ok()) return fail("apply region carrier cast");
  const auto property = applied.value().metadata.get("iptc.photo.personShownInTheImage");
  const auto* names =
      property ? std::get_if<std::vector<std::string>>(&property->value.data) : nullptr;
  if (!names || *names != expected) return fail("region carrier mixing in applied cast");
  std::filesystem::remove(sidecar);
  return 0;
}

int check_user_data(const char* backend) {
  if (std::string(backend) != "exiftool") {
    return 0;
  }
  const auto path = raw_stem("video", "user-data", ".mov");
  const auto before = file_bytes(path);
  umm::ReadOptions options;
  options.backend = backend;
  options.report_casts = true;
  options.upcast = std::vector<std::string>{"quickTimeUserData"};
  const auto read = umm::read(path, options);
  if (!read.ok()) {
    std::fprintf(stderr, "user data %s: %s\n", backend, read.error().message.c_str());
    return 1;
  }
  if (file_bytes(path) != before) {
    return fail("user data upcast modified the file");
  }
  if (lang_default(read.value().get("iptc.video.title")) != "UD title" ||
      lang_default(read.value().get("iptc.video.description")) != "UD description") {
    return fail("user data text");
  }
  const auto created = read.value().get("iptc.video.dateCreated");
  const auto* date = as_dt(created);
  if (!date || date->year != 2020 || date->month != 1 || date->day != 2) {
    return fail("user data date");
  }
  if (date->utc_offset_minutes && *date->utc_offset_minutes != 0) {
    return fail("user data date invented a nonzero offset");
  }
  const auto creator = read.value().get("iptc.video.creator");
  const auto* people = as_structs(creator);
  if (!people || people->size() != 1) {
    return fail("user data artist");
  }
  bool listed = false;
  for (const umm::CastCandidate& candidate : read.value().castCandidates()) {
    if (candidate.group == "quickTimeUserData") {
      listed = true;
    }
  }
  if (!listed) {
    return fail("castCandidates must list quickTimeUserData");
  }
  const auto mp4 = umm::read(raw_stem("video", "user-data", ".mp4"), options);
  if (!mp4.ok() || lang_default(mp4.value().get("iptc.video.title")) != "UD title") {
    return fail("user data mp4");
  }
  return 0;
}

int check_exiv2_text_gaps() {
  umm::Backend* exiv2 = umm::BackendManager::instance().get("exiv2");
  if (!exiv2 || !exiv2->availability().available) {
    return 0;
  }
  umm::ReadOptions options;
  options.backend = "exiv2";
  options.upcast = std::vector<std::string>{"quickTimeUserData"};
  const auto read = umm::read(raw_stem("video", "user-data", ".mov"), options);
  if (read.ok() && (read.value().get("iptc.video.title") ||
                    read.value().get("iptc.video.dateCreated"))) {
    return fail("bundled Exiv2 must not report user-data text");
  }
  return 0;
}

// Collect base entries whose key contains `needle`, as sorted "key=value"
// strings, using a plain (no-upcast) read so legacy carriers appear verbatim.
std::vector<std::string> legacy_entries(const std::filesystem::path& path,
                                        const char* backend,
                                        const char* needle) {
  umm::ReadOptions options;
  options.backend = backend;
  const auto read = umm::read(path, options);
  std::vector<std::string> out;
  if (!read.ok()) {
    return out;
  }
  for (const umm::BaseEntry& entry : read.value().dumpAll()) {
    if (entry.key.key.find(needle) != std::string::npos) {
      out.push_back(entry.key.key + "=" + entry.value);
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

// F12 write-sync policy: a canonical write never updates or removes the legacy
// carriers (lr:hierarchicalSubject, XP*, PNG text, QuickTime user data). The
// disagreement stays visible through casts instead.
int check_write_sync_policy(const char* backend) {
  struct Carrier {
    const char* folder;
    const char* stem;
    const char* ext;
    const char* needle;
    const char* target;
    bool exiftool_only;
  };
  const Carrier carriers[] = {
      {"jpeg", "hierarchical-keywords", ".jpg", "ierarchicalSubject",
       "iptc.photo.keywords", false},
      {"jpeg", "windows-xp", ".jpg", "XP", "iptc.photo.title", false},
      {"png", "text-chunks", ".png", "PNG.", "iptc.photo.title", true},
      {"video", "user-data", ".mov", "UserData.", "iptc.photo.title", true},
  };
  for (const Carrier& carrier : carriers) {
    if (carrier.exiftool_only && std::string(backend) != "exiftool") {
      continue;
    }
    const auto source = raw_stem(carrier.folder, carrier.stem, carrier.ext);
    const auto dest = work_dir() / (std::string("write-sync-") + carrier.stem +
                                    carrier.ext);
    std::filesystem::copy_file(
        source, dest, std::filesystem::copy_options::overwrite_existing);
    const auto before = legacy_entries(dest, backend, carrier.needle);
    if (before.empty()) {
      return fail("write-sync fixture missing legacy carrier");
    }
    umm::Metadata metadata;
    if (std::string(carrier.target) == "iptc.photo.keywords") {
      (void)metadata.set(carrier.target,
                         umm::Value{std::vector<std::string>{"gamma"}});
    } else {
      (void)metadata.set(carrier.target,
                         umm::Value{umm::LangAlt{{"x-default", "Canonical"}}});
    }
    umm::WriteOptions write_options;
    write_options.backend = backend;
    const auto written = umm::write(dest, metadata, write_options);
    if (!written.ok()) {
      std::fprintf(stderr, "write-sync %s %s: %s\n", backend, carrier.stem,
                   written.error().message.c_str());
      return 1;
    }
    const auto after = legacy_entries(dest, backend, carrier.needle);
    if (after != before) {
      return fail("canonical write changed a legacy carrier");
    }
  }
  return 0;
}

int check_rejected() {
  umm::ReadOptions options;
  options.upcast = std::vector<std::string>{"not-a-group"};
  const auto read = umm::read(raw_stem("jpeg", "minimal", ".jpg"), options);
  if (read.ok() || read.error().code != umm::ErrorCode::invalid_value) {
    return fail("unknown upcast group");
  }
  options.upcast = std::vector<std::string>{};
  if (!umm::read(raw_stem("jpeg", "minimal", ".jpg"), options).ok()) {
    return fail("empty upcast list should read");
  }
  return 0;
}

}  // namespace

int main() {
  maybe_configure_exiftool();
  umm::Backend* exiftool = umm::BackendManager::instance().get("exiftool");
  if (!exiftool || !exiftool->availability().available) {
    return 0;
  }
  if (check_rejected() != 0 || check_iphone("exiftool") != 0 ||
      check_gopro("exiftool") != 0 || check_selective("exiftool") != 0 ||
      check_capture_companions() != 0 ||
      check_location_roles() != 0 ||
      check_write_follows("exiftool") != 0 ||
      check_technical("exiftool") != 0 || check_exiv2_gap() != 0 ||
      check_windows_xp("exiftool") != 0 || check_windows_xp_kept("exiftool") != 0 ||
      check_windows_xp_selective("exiftool") != 0 ||
      check_png_text("exiftool") != 0 || check_user_data("exiftool") != 0 ||
      check_hierarchical_keywords("exiftool") != 0 ||
      check_people_regions("exiftool", "mwg-people-regions", {"Alice", "Existing", "Bob"}) != 0 ||
      check_people_regions("exiftool", "microsoft-people-regions", {"Carol", "Existing", "Dave"}) != 0 ||
      check_selective_region_previews() != 0 ||
      check_region_carriers("exiftool") != 0 ||
      check_write_sync_policy("exiftool") != 0) {
    return 1;
  }
  umm::Backend* exiv2 = umm::BackendManager::instance().get("exiv2");
  if (exiv2 && exiv2->availability().available) {
    if (check_windows_xp("exiv2") != 0 || check_windows_xp_kept("exiv2") != 0 ||
        check_windows_xp_selective("exiv2") != 0 || check_png_text("exiv2") != 0 ||
        check_hierarchical_keywords("exiv2") != 0 ||
        check_people_regions("exiv2", "mwg-people-regions", {"Alice", "Existing", "Bob"}) != 0 ||
        check_people_regions("exiv2", "microsoft-people-regions", {"Carol", "Existing", "Dave"}) != 0 ||
        check_region_carriers("exiv2") != 0 ||
        check_write_sync_policy("exiv2") != 0 ||
        check_exiv2_text_gaps() != 0) {
      return 1;
    }
  }
  return 0;
}
