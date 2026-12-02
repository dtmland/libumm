#include "core/cast.hpp"

#include "umm/umm.hpp"

#include <cstdio>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

int fail(const char* message) {
  std::fprintf(stderr, "%s\n", message);
  return 1;
}

umm::BaseEntry entry(std::string family, std::string key, std::string value) {
  umm::BaseEntry out;
  out.key.family = std::move(family);
  out.key.key = std::move(key);
  out.value = std::move(value);
  return out;
}

const umm::CastCandidate* find_group(const std::vector<umm::CastCandidate>& list,
                                     std::string_view group) {
  for (const umm::CastCandidate& candidate : list) {
    if (candidate.group == group) {
      return &candidate;
    }
  }
  return nullptr;
}

bool has_note(const umm::CastCandidate& candidate, std::string_view needle) {
  for (const std::string& note : candidate.notes) {
    if (note.find(std::string(needle)) != std::string::npos) {
      return true;
    }
  }
  return false;
}

}  // namespace

int main() {
  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    metadata.assignBase({
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Name", "Alice"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Type", "Face"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[2]/mwg-rs:Name", "Pet"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[2]/mwg-rs:Type", "Pet"),
        entry("Xmp", "Xmp.MP.RegionInfo/MPRI:Regions[1]/MPReg:PersonDisplayName", "Bob"),
    });
    umm::Structure existing;
    existing.emplace("name", umm::Value{umm::LangAlt{{"x-default", "Alice"}}});
    existing.emplace("identifier", umm::Value{std::string{"urn:person:alice"}});
    if (!metadata.set("iptc.photo.personShownInTheImageWithDetails",
                      umm::Value{std::vector<umm::Structure>{existing}}).ok()) {
      return fail("set detailed person");
    }
    umm::CastOptions options;
    options.groups = {"regionsPeople"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr);
    const auto* candidate = find_group(preview, "regionsPeople");
    if (!candidate || candidate->status != umm::CastStatus::can_cast) {
      return fail("flattened regions preview without root");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    umm::internal::record_upcast_provenance(metadata, *candidate, "exiv2");
    const auto property = metadata.get("iptc.photo.personShownInTheImage");
    const auto* names =
        property ? std::get_if<std::vector<std::string>>(&property->value.data) : nullptr;
    const auto people_value = metadata.personShown();
    const auto* people = people_value
        ? std::get_if<std::vector<umm::Structure>>(&people_value->value.data) : nullptr;
    if (!names || *names != std::vector<std::string>{"Alice", "Bob"} ||
        property->sources.empty() || !people || people->size() != 2 ||
        (*people)[0] != existing) {
      return fail("flattened region names, provenance, or detailed person preservation");
    }
    for (const auto& source : property->sources) {
      if (source.base_key.find("RegionList[2]") != std::string::npos) {
        return fail("non-face regions must not contribute provenance");
      }
    }
    auto conflicted = *property;
    conflicted.resolution = umm::Resolution::conflict;
    if (!metadata.set("iptc.photo.personShownInTheImage", conflicted).ok() ||
        !metadata.personShown() ||
        metadata.personShown()->resolution != umm::Resolution::conflict) {
      return fail("personShown must retain flat-name conflicts alongside details");
    }
    const auto equal = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr);
    const auto* equal_candidate = find_group(equal, "regionsPeople");
    if (!equal_candidate || equal_candidate->status != umm::CastStatus::equal) {
      return fail("existing region names must be equal, not require force");
    }
    metadata.setMediaDomain(umm::MediaDomain::video);
    if (find_group(umm::internal::evaluate_casts(
                       metadata, umm::CastDirection::up, options, "MP4", nullptr),
                   "regionsPeople")) {
      return fail("regionsPeople must not apply to video");
    }
  }
  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    umm::BaseDocument embedded;
    embedded.entries = {
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Type", "Face"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[2]/mwg-rs:Name", "Embedded"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[3]/mwg-rs:Name", "Accepted"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[3]/mwg-rs:Type", "Face"),
    };
    umm::BaseDocument sidecar;
    sidecar.entries = {
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[1]/mwg-rs:Name", "Sidecar"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[2]/mwg-rs:Type", "Face"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[3]/mwg-rs:Name", "Pet"),
        entry("Xmp", "Xmp.mwg-rs.Regions/mwg-rs:RegionList[3]/mwg-rs:Type", "Pet"),
    };
    auto combined = embedded.entries;
    combined.insert(combined.end(), sidecar.entries.begin(), sidecar.entries.end());
    metadata.assignBase(std::move(combined));
    const umm::internal::CastCarriers carriers{&embedded, &sidecar};
    umm::internal::flag_cast_sources(metadata);
    umm::CastOptions options;
    options.groups = {"regionsPeople"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr, &carriers);
    const auto* candidate = find_group(preview, "regionsPeople");
    if (!candidate || candidate->source_preview != "Accepted") {
      return fail("flattened region fields must match within their own carrier");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr, &carriers);
    umm::internal::record_upcast_provenance(metadata, *candidate, "exiv2", &carriers);
    const auto property = metadata.get("iptc.photo.personShownInTheImage");
    if (!property || property->sources.size() != 2) {
      return fail("only accepted flattened name and type should supply provenance");
    }
    for (const auto& source : property->sources) {
      if (source.base_key.find("RegionList[3]") == std::string::npos) {
        return fail("rejected carrier entries must not supply provenance");
      }
    }
  }
  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({entry("QuickTime", "QuickTime.CreateDate",
                               "2020:01:02 03:04:05")});
    umm::internal::flag_cast_sources(metadata);
    bool flagged = false;
    for (const umm::BaseEntry& item : metadata.dumpUnmapped()) {
      if (item.key.key == "QuickTime.CreateDate" && item.cast_source) {
        flagged = true;
      }
    }
    if (!flagged) {
      return fail("CreateDate should be an unmapped cast source");
    }
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* created = find_group(preview, "videoCreated");
    if (!created || created->status != umm::CastStatus::can_cast ||
        !has_note(*created, "approximate")) {
      return fail("videoCreated dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    if (metadata.get("iptc.video.dateCreated")) {
      return fail("approximate videoCreated must not apply by default");
    }
    options.include_approximate = true;
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto date = metadata.get("iptc.video.dateCreated");
    const auto* dt =
        date ? std::get_if<umm::DateTime>(&date->value.data) : nullptr;
    if (!dt || dt->year != 2020 || dt->month != 1 || dt->day != 2) {
      return fail("videoCreated apply");
    }
    auto equal = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* equal_created = find_group(equal, "videoCreated");
    if (!equal_created || equal_created->status != umm::CastStatus::equal) {
      return fail("videoCreated equal");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    umm::DateTime have;
    have.year = 2021;
    have.month = 3;
    have.day = 4;
    if (!metadata.set("iptc.video.dateCreated", umm::Value{have}).ok()) {
      return fail("set dateCreated");
    }
    metadata.assignBase({entry("QuickTime", "QuickTime.CreateDate",
                               "2020:01:02 03:04:05")});
    umm::CastOptions options;
    options.include_approximate = true;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* created = find_group(preview, "videoCreated");
    if (!created || created->status != umm::CastStatus::needs_force) {
      return fail("videoCreated needs_force");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto still = metadata.get("iptc.video.dateCreated");
    const auto* dt =
        still ? std::get_if<umm::DateTime>(&still->value.data) : nullptr;
    if (!dt || dt->year != 2021) {
      return fail("needs_force without force must not overwrite");
    }
    options.force = true;
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto forced = metadata.get("iptc.video.dateCreated");
    const auto* forced_dt =
        forced ? std::get_if<umm::DateTime>(&forced->value.data) : nullptr;
    if (!forced_dt || forced_dt->year != 2020) {
      return fail("videoCreated force");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase(
        {entry("QuickTime", "QuickTime.CreateDate", "not-a-date")});
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* created = find_group(preview, "videoCreated");
    if (!created || created->status != umm::CastStatus::ambiguous) {
      return fail("videoCreated ambiguous");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    if (find_group(preview, "videoCreated")) {
      return fail("source_empty must be omitted from reports");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({entry("QuickTime", "QuickTime.Keys.location.ISO6709",
                               "+37.7749-122.4194/")});
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* pos = find_group(preview, "capturePosition");
    if (!pos || pos->status != umm::CastStatus::can_cast) {
      return fail("capturePosition up dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto shot = metadata.get("iptc.video.locationShot");
    const auto* list =
        shot ? std::get_if<std::vector<umm::Structure>>(&shot->value.data)
             : nullptr;
    if (!list || list->size() != 1) {
      return fail("capturePosition up apply size");
    }
    const auto lat = list->front().find("gpsLatitude");
    const auto* lat_v =
        lat == list->front().end() ? nullptr
                                   : std::get_if<double>(&lat->second.data);
    if (!lat_v || *lat_v < 37.77 || *lat_v > 37.78) {
      return fail("capturePosition up apply latitude");
    }
    umm::Structure other;
    other.emplace("gpsLatitude", umm::Value{10.0});
    other.emplace("gpsLongitude", umm::Value{20.0});
    if (!metadata
             .set("iptc.video.locationShot",
                  umm::Value{std::vector<umm::Structure>{other}})
             .ok()) {
      return fail("set conflicting locationShot");
    }
    auto forced = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* needs = find_group(forced, "capturePosition");
    if (!needs || needs->status != umm::CastStatus::needs_force ||
        !has_note(*needs, "H3")) {
      return fail("H3 merge never appends");
    }
  }

  for (const std::string role : {"", "0", "1", "2", " ", "invalid", "0junk", "0.5",
                                 "4294967296"}) {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    auto entries = std::vector<umm::BaseEntry>{
        entry("QuickTime", "QuickTime.Keys.location.ISO6709", "+37.0-122.0/"),
        entry("ExifTool", "ExifTool.Composite.GPSLatitude", "37"),
        entry("ExifTool", "ExifTool.Composite.GPSLongitude", "-122")};
    if (!role.empty()) {
      entries.push_back(entry("QuickTime", "QuickTime.Keys.location.role", role));
    }
    metadata.assignBase(entries);
    if (metadata.dumpValue({"QuickTime", "QuickTime.Keys.GPSCoordinates"}) !=
        std::optional<std::string>{"+37.0-122.0/"}) {
      return fail("legacy Keys GPS lookup alias");
    }
    auto legacy = entries;
    legacy.push_back(
        entry("QuickTime", "QuickTime.Keys.GPSCoordinates", "+10+20/"));
    metadata.assignBase(legacy);
    if (metadata.dumpValue({"QuickTime", "QuickTime.Keys.GPSCoordinates"}) !=
        std::optional<std::string>{"+10+20/"}) {
      return fail("exact legacy lookup must precede alias fallback");
    }
    metadata.assignBase(entries);
    const bool shooting = role.empty() || role == "0";
    umm::CastOptions options;
    options.groups = {"capturePosition"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    const auto* pos = find_group(preview, "capturePosition");
    if (shooting != (pos != nullptr)) {
      return fail("Composite GPS cannot bypass nonshooting or invalid Keys role");
    }
    for (const std::string loci_role : {"shooting", "real", "fictional",
                                       "unknown(9)", "invalid"}) {
      auto with_loci = entries;
      with_loci.push_back(entry("ExifTool", "ExifTool.UserData.LocationInformation",
          "Independent Role=" + loci_role +
          " Lat=37 Lon=-122 Alt=5 Body=Earth Notes="));
      metadata.assignBase(with_loci);
      preview = umm::internal::evaluate_casts(
          metadata, umm::CastDirection::up, options, "MOV", nullptr);
      pos = find_group(preview, "capturePosition");
      if ((shooting || loci_role == "shooting") != (pos != nullptr)) {
        return fail("loci role must be independent of Keys and Composite equality");
      }
      if (!shooting && loci_role == "shooting") {
        if (pos->source_id != "ExifTool.UserData.LocationInformation") {
          return fail("loci source identity");
        }
        umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
        umm::internal::record_upcast_provenance(metadata, *pos, "exiftool");
        const auto shot = metadata.get("iptc.video.locationShot");
        if (!shot || shot->sources.size() != 1 ||
            shot->sources.front().base_key != pos->source_id) {
          return fail("loci provenance must not include rejected Keys or Composite");
        }
        (void)metadata.remove("iptc.video.locationShot");
      }
    }
    metadata.assignBase(entries);
    umm::Structure gps{{"gpsLatitude", umm::Value{10.0}},
                       {"gpsLongitude", umm::Value{20.0}}};
    (void)metadata.set("iptc.video.locationShot",
                      umm::Value{std::vector<umm::Structure>{gps}});
    options.force = true;
    preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::down, options, "MOV", nullptr);
    umm::BaseChanges extra;
    umm::internal::apply_cast_candidates(metadata, preview, options, &extra);
    if (extra.upserts.size() != (shooting ? 2 : 1) ||
        extra.upserts.back().key.key != "QuickTime.UserData.GPSCoordinates") {
      return fail("downcast must preserve nonshooting/invalid Keys even with force");
    }
  }

  for (const std::string value : {
           "Place Role=shooting Lat=30junk Lon=20 Alt=5 Body=Earth Notes=",
           "Place Role=shooting Lat=999 Lon=20 Alt=5 Body=Earth Notes=",
           "Place Role=shooting Lat=30 Lon=20 Alt=5 Body=Moon Notes=",
           "Name Role=shooting Lat=30 Lon=20 Alt=5 Body=Earth Notes= "
           "Role=real Lat=10 Lon=10 Alt=0 Body=Earth Notes=",
           "Place Role=shooting Lat=30 Lon=20 Alt=5 Body=Earth Notes= Role=real"}) {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({
        entry("ExifTool", "ExifTool.UserData.LocationInformation", value)});
    umm::CastOptions options;
    options.groups = {"capturePosition"};
    const auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    if (find_group(preview, "capturePosition")) {
      return fail("malformed or ambiguous loci must fail closed");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({
        entry("QuickTime", "QuickTime.Keys.location.ISO6709", "+10+20/"),
        entry("QuickTime", "QuickTime.Keys.location.role", ""),
        entry("ExifTool", "ExifTool.Composite.GPSLatitude", "10"),
        entry("ExifTool", "ExifTool.Composite.GPSLongitude", "20")});
    umm::CastOptions options;
    options.groups = {"capturePosition"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    if (find_group(preview, "capturePosition")) {
      return fail("explicit empty Keys role is not absent");
    }
    umm::Structure gps{{"gpsLatitude", umm::Value{10.0}},
                       {"gpsLongitude", umm::Value{20.0}}};
    (void)metadata.set("iptc.video.locationShot",
                      umm::Value{std::vector<umm::Structure>{gps}});
    metadata.assignBase({
        entry("QuickTime", "QuickTime.Keys.location.ISO6709", "+10+20/"),
        entry("QuickTime", "QuickTime.UserData.GPSCoordinates", "+30+40/")});
    preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::down, options, "MOV", nullptr);
    const auto* pos = find_group(preview, "capturePosition");
    if (!pos || pos->status != umm::CastStatus::needs_force) {
      return fail("equal Keys must not conceal conflicting UserData");
    }
    metadata.assignBase({
        entry("QuickTime", "QuickTime.Keys.location.ISO6709", "+10+20/")});
    preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::down, options, "MOV", nullptr);
    pos = find_group(preview, "capturePosition");
    if (!pos || pos->status != umm::CastStatus::can_cast) {
      return fail("equal Keys must not suppress missing UserData");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({
        entry("QuickTime", "QuickTime.Keys.location.ISO6709", "+37.0-122.0/"),
        entry("QuickTime", "QuickTime.Keys.location.role", "1"),
        entry("QuickTime", "QuickTime.UserData.GPSCoordinates", "+10.0+20.0/"),
        entry("Exif", "Exif.GPSInfo.GPSLatitude", "30"),
        entry("Exif", "Exif.GPSInfo.GPSLongitude", "40")});
    umm::CastOptions options;
    options.groups = {"capturePosition"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    const auto* pos = find_group(preview, "capturePosition");
    if (!pos || pos->source_id != "QuickTime.UserData.GPSCoordinates" ||
        !has_note(*pos, "H18")) {
      return fail("nonzero role must skip Keys but allow independent UserData");
    }
    metadata.assignBase({
        entry("QuickTime", "QuickTime.Keys.location.ISO6709", "+37.0-122.0/"),
        entry("QuickTime", "QuickTime.Keys.location.role", "2"),
        entry("Exif", "Exif.GPSInfo.GPSLatitude", "30"),
        entry("Exif", "Exif.GPSInfo.GPSLongitude", "40")});
    preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    pos = find_group(preview, "capturePosition");
    if (!pos || pos->source_id != "Exif.GPSInfo.GPSLatitude" ||
        !has_note(*pos, "H18")) {
      return fail("nonzero role must allow independent EXIF GPS");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    umm::Structure loc;
    loc.emplace("gpsLatitude", umm::Value{37.7749});
    loc.emplace("gpsLongitude", umm::Value{-122.4194});
    if (!metadata
             .set("iptc.video.locationShot",
                  umm::Value{std::vector<umm::Structure>{loc}})
             .ok()) {
      return fail("set locationShot gps");
    }
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::down, options, "MP4", nullptr);
    const auto* pos = find_group(preview, "capturePosition");
    if (!pos || pos->status != umm::CastStatus::can_cast) {
      return fail("capturePosition down dry-run");
    }
    umm::BaseChanges extra;
    umm::internal::apply_cast_candidates(metadata, preview, options, &extra);
    if (extra.upserts.size() != 2) {
      return fail("capturePosition down extra keys");
    }
    umm::Capabilities caps;
    caps.file_type = "MP4";
    umm::BackendCapability row;
    row.backend = "exiftool";
    row.available = true;
    row.location.container_gps = umm::Access::none;
    caps.backends.push_back(row);
    auto blocked = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::down, options, "MP4", &caps);
    const auto* not_storable = find_group(blocked, "capturePosition");
    if (!not_storable ||
        not_storable->status != umm::CastStatus::target_not_storable) {
      return fail("capturePosition target_not_storable");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    if (!metadata.set("iptc.photo.cityLegacy", umm::Value{std::string("Paris")})
             .ok()) {
      return fail("set cityLegacy");
    }
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::side, options, "JPEG", nullptr);
    const auto* shown = find_group(preview, "locationShownLegacy");
    if (!shown || shown->status != umm::CastStatus::can_cast) {
      return fail("locationShownLegacy dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto list = metadata.get("iptc.photo.locationShownInTheImage");
    const auto* items =
        list ? std::get_if<std::vector<umm::Structure>>(&list->value.data)
             : nullptr;
    if (!items || items->size() != 1) {
      return fail("locationShownLegacy apply size");
    }
    const auto city = items->front().find("city");
    const auto* city_text =
        city == items->front().end()
            ? nullptr
            : std::get_if<std::string>(&city->second.data);
    if (!city_text || *city_text != "Paris") {
      return fail("locationShownLegacy apply city");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    if (!metadata
             .set("iptc.photo.personShownInTheImage",
                  umm::Value{std::vector<std::string>{"Alice"}})
             .ok()) {
      return fail("set personShown");
    }
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::side, options, "JPEG", nullptr);
    const auto* people = find_group(preview, "personShown");
    if (!people || people->status != umm::CastStatus::can_cast) {
      return fail("personShown dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto details =
        metadata.get("iptc.photo.personShownInTheImageWithDetails");
    const auto* items =
        details ? std::get_if<std::vector<umm::Structure>>(&details->value.data)
                : nullptr;
    if (!items || items->size() != 1) {
      return fail("personShown apply");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    if (!metadata
             .set("iptc.photo.creator",
                  umm::Value{std::vector<std::string>{"Jane"}})
             .ok()) {
      return fail("set creator");
    }
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::side, options, "JPEG", nullptr);
    const auto* group = find_group(preview, "creatorImageCreator");
    if (!group || group->status != umm::CastStatus::can_cast) {
      return fail("creatorImageCreator dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto creators = metadata.get("iptc.photo.imageCreator");
    const auto* items =
        creators ? std::get_if<std::vector<umm::Structure>>(&creators->value.data)
                 : nullptr;
    if (!items || items->size() != 1) {
      return fail("creatorImageCreator apply");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase(
        {entry("QuickTime", "QuickTime.Keys.Make", "Acme"),
         entry("QuickTime", "QuickTime.Keys.Model", "Cam 1")});
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* device = find_group(preview, "recordingDevice");
    if (!device || device->status != umm::CastStatus::can_cast) {
      return fail("recordingDevice dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto property = metadata.get("iptc.video.recordingDevice");
    const auto* fields =
        property ? std::get_if<umm::Structure>(&property->value.data) : nullptr;
    if (!fields) {
      return fail("recordingDevice apply");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({entry("QuickTime", "QuickTime.ModifyDate",
                               "2020:01:02 03:04:05")});
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const auto* modified = find_group(preview, "videoModified");
    if (!modified || modified->status != umm::CastStatus::can_cast) {
      return fail("videoModified dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto date = metadata.get("iptc.video.dateModified");
    const auto* dt =
        date ? std::get_if<umm::DateTime>(&date->value.data) : nullptr;
    if (!dt || dt->year != 2020) {
      return fail("videoModified apply");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr);
    if (find_group(preview, "capturePosition") ||
        find_group(preview, "videoCreated") ||
        find_group(preview, "videoTechnical")) {
      return fail("video groups must not apply on photo");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    if (metadata.technical().cameraMake || metadata.technical().orientation ||
        metadata.technical().pixelSize) {
      return fail("technical view is empty until values are filled");
    }
    metadata.assignBase({
        entry("QuickTime", "QuickTime.Duration", "0.10 s"),
        entry("ExifTool", "ExifTool.Track1.ImageWidth", "16"),
        entry("ExifTool", "ExifTool.Track1.ImageHeight", "16"),
        entry("ExifTool", "ExifTool.Track1.VideoFrameRate", "10"),
        entry("ExifTool", "ExifTool.Track1.CompressorID", "mp4v"),
        entry("ExifTool", "ExifTool.Track1.CompressorName", "mpeg4"),
        entry("ExifTool", "ExifTool.Track2.AudioSampleRate", "8000"),
        entry("ExifTool", "ExifTool.Track2.AudioChannels", "1"),
        entry("ExifTool", "ExifTool.Composite.Rotation", "90"),
        entry("ExifTool", "ExifTool.Track1.MatrixStructure",
              "0 1 0 -1 0 0 16 0 1"),
    });
    umm::CastOptions options;
    options.groups = {"videoTechnical"};
    options.include_approximate = true;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    const umm::CastCandidate* duration = nullptr;
    const umm::CastCandidate* frame = nullptr;
    const umm::CastCandidate* orientation = nullptr;
    for (const umm::CastCandidate& candidate : preview) {
      if (candidate.target_id == "iptc.video.fileDuration") {
        duration = &candidate;
      } else if (candidate.target_id == "iptc.video.frameSize") {
        frame = &candidate;
      } else if (candidate.target_id == "iptc.video.orientation") {
        orientation = &candidate;
      }
    }
    if (!duration || duration->status != umm::CastStatus::can_cast ||
        duration->source_id != "QuickTime.Duration" || !frame ||
        frame->status != umm::CastStatus::can_cast || !orientation ||
        orientation->source_id != "ExifTool.Composite.Rotation") {
      return fail("videoTechnical dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto stored = metadata.get("iptc.video.fileDuration");
    const auto* time =
        stored ? std::get_if<umm::Structure>(&stored->value.data) : nullptr;
    const auto time_value = time ? time->find("timeValue") : umm::Structure::const_iterator{};
    const auto* seconds =
        time && time_value != time->end()
            ? std::get_if<std::string>(&time_value->second.data)
            : nullptr;
    if (!time || !seconds || *seconds != "0.1") {
      return fail("videoTechnical duration");
    }
    const auto size = metadata.get("iptc.video.frameSize");
    const auto* frame_fields =
        size ? std::get_if<umm::Structure>(&size->value.data) : nullptr;
    const auto width = frame_fields ? frame_fields->find("widthPixels")
                                    : umm::Structure::const_iterator{};
    const auto* width_n =
        frame_fields && width != frame_fields->end()
            ? std::get_if<double>(&width->second.data)
            : nullptr;
    if (!width_n || *width_n != 16) {
      return fail("videoTechnical frame size");
    }
    const auto turned = metadata.get("iptc.video.orientation");
    const auto* turned_n =
        turned ? std::get_if<double>(&turned->value.data) : nullptr;
    if (!turned_n || *turned_n != 6) {
      return fail("videoTechnical rotation");
    }
    umm::internal::record_upcast_provenance(metadata, *orientation, "exiftool");
    const auto proven = metadata.get("iptc.video.orientation");
    bool width_leaked = false;
    bool rotation_source = false;
    if (proven) {
      for (const umm::SourceRef& source : proven->sources) {
        if (source.base_key.find("ImageWidth") != std::string::npos) {
          width_leaked = true;
        }
        if (source.base_key == "ExifTool.Composite.Rotation") {
          rotation_source = true;
        }
      }
    }
    if (width_leaked || !rotation_source) {
      return fail("videoTechnical provenance must stay on the target");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({
        entry("Xmp", "Xmp.video.Duration", "100"),
        entry("ExifTool", "ExifTool.Track1.MatrixStructure",
              "1 0 0 0 1 0 0 0 1"),
    });
    umm::CastOptions options;
    options.groups = {"videoTechnical"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto stored = metadata.get("iptc.video.fileDuration");
    const auto* time =
        stored ? std::get_if<umm::Structure>(&stored->value.data) : nullptr;
    const auto time_value = time ? time->find("timeValue") : umm::Structure::const_iterator{};
    const auto* seconds =
        time && time_value != time->end()
            ? std::get_if<std::string>(&time_value->second.data)
            : nullptr;
    if (!seconds || *seconds != "0.1") {
      return fail("Exiv2 duration is milliseconds");
    }
    const auto turned = metadata.get("iptc.video.orientation");
    const auto* turned_n =
        turned ? std::get_if<double>(&turned->value.data) : nullptr;
    if (!turned_n || *turned_n != 1) {
      return fail("identity matrix is orientation 1");
    }
    umm::BaseChanges extra =
        umm::internal::downcast_write_changes(metadata, {}, "MP4", nullptr);
    for (const umm::BaseEntry& item : extra.upserts) {
      if (item.key.key.rfind("Xmp.video.", 0) == 0 ||
          item.key.key.rfind("Xmp.audio.", 0) == 0) {
        return fail("downcast must not emit synthetic Exiv2 keys");
      }
    }
  }

  {
    const std::string cafe = "Caf\xC3\xA9 Title";
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    metadata.assignBase({
        entry("Exif", "Exif.Image.XPTitle",
              "67 0 97 0 102 0 233 0 32 0 84 0 105 0 116 0 108 0 101 0 0 0"),
        entry("Exif", "Exif.Image.XPComment", "Photo comment"),
        entry("Exif", "Exif.Image.XPSubject", "Other subject"),
        entry("Exif", "Exif.Image.XPKeywords", "alpha; beta"),
        entry("Exif", "Exif.Image.XPAuthor", "Ada; Grace"),
        entry("Exif", "Exif.Photo.UserComment", "charset=Ascii User note"),
    });
    umm::CastOptions options;
    options.groups = {"windowsXP", "exifUserComment"};
    options.include_approximate = true;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr);
    const umm::CastCandidate* title = nullptr;
    const umm::CastCandidate* description = nullptr;
    bool saw_user = false;
    for (const umm::CastCandidate& candidate : preview) {
      if (candidate.group == "windowsXP" &&
          candidate.target_id == "iptc.photo.title") {
        title = &candidate;
      }
      if (candidate.group == "windowsXP" &&
          candidate.target_id == "iptc.photo.description") {
        description = &candidate;
      }
      if (candidate.group == "exifUserComment") {
        saw_user = true;
      }
    }
    if (!title || title->status != umm::CastStatus::can_cast || !description ||
        !has_note(*description, "H17") || !saw_user) {
      return fail("windowsXP dry-run");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto stored_title = metadata.get("iptc.photo.title");
    const auto* alt =
        stored_title ? std::get_if<umm::LangAlt>(&stored_title->value.data)
                     : nullptr;
    const auto alt_it = alt ? alt->find("x-default") : umm::LangAlt::const_iterator{};
    if (!alt || alt_it == alt->end() || alt_it->second != cafe) {
      return fail("XPTitle UCS-2LE decode");
    }
    const auto stored_description = metadata.get("iptc.photo.description");
    const auto* desc =
        stored_description
            ? std::get_if<umm::LangAlt>(&stored_description->value.data)
            : nullptr;
    const auto desc_it =
        desc ? desc->find("x-default") : umm::LangAlt::const_iterator{};
    if (!desc || desc_it == desc->end() || desc_it->second != "Photo comment") {
      return fail("UserComment must not overwrite XPComment");
    }
    const auto keywords = metadata.get("iptc.photo.keywords");
    const auto* words =
        keywords ? std::get_if<std::vector<std::string>>(&keywords->value.data)
                 : nullptr;
    if (!words || words->size() != 2 || (*words)[0] != "alpha") {
      return fail("XPKeywords semicolon split");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    if (!metadata
             .set("iptc.photo.title",
                  umm::Value{umm::LangAlt{{"x-default", "Kept title"}}})
             .ok()) {
      return fail("set kept title");
    }
    metadata.assignBase(
        {entry("Exif", "Exif.Image.XPTitle", "XP title"),
         entry("Exif", "Exif.Image.XPComment", "Filled description")});
    umm::CastOptions options;
    options.groups = {"windowsXP"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr);
    const umm::CastCandidate* title = nullptr;
    for (const umm::CastCandidate& candidate : preview) {
      if (candidate.target_id == "iptc.photo.title") {
        title = &candidate;
      }
    }
    if (!title || title->status != umm::CastStatus::needs_force) {
      return fail("existing title needs_force");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto stored = metadata.get("iptc.photo.title");
    const auto* alt =
        stored ? std::get_if<umm::LangAlt>(&stored->value.data) : nullptr;
    const auto it = alt ? alt->find("x-default") : umm::LangAlt::const_iterator{};
    if (!alt || it == alt->end() || it->second != "Kept title") {
      return fail("needs_force must not apply on read");
    }
    const auto description = metadata.get("iptc.photo.description");
    const auto* desc =
        description ? std::get_if<umm::LangAlt>(&description->value.data)
                    : nullptr;
    const auto desc_it =
        desc ? desc->find("x-default") : umm::LangAlt::const_iterator{};
    if (!desc || desc_it == desc->end() || desc_it->second != "Filled description") {
      return fail("other windowsXP targets still fill");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    metadata.assignBase(
        {entry("Exif", "Exif.Photo.UserComment", "charset=\"JIS\" 27 36 66")});
    umm::CastOptions options;
    options.groups = {"exifUserComment"};
    options.include_approximate = true;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr);
    const auto* comment = find_group(preview, "exifUserComment");
    if (!comment || comment->status != umm::CastStatus::ambiguous) {
      return fail("JIS UserComment is ambiguous");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({
        entry("QuickTime", "QuickTime.Keys.Title", "Keys title"),
        entry("QuickTime", "QuickTime.UserData.Title", "UD title"),
        entry("QuickTime", "QuickTime.UserData.Artist", "UD Artist"),
        entry("QuickTime", "QuickTime.UserData.Description", "UD description"),
        entry("QuickTime", "QuickTime.UserData.ContentCreateDate",
              "2020:01:02 03:04:05+05:30"),
    });
    umm::CastOptions options;
    options.groups = {"quickTimeUserData"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MOV", nullptr);
    const umm::CastCandidate* title = nullptr;
    for (const umm::CastCandidate& candidate : preview) {
      if (candidate.target_id == "iptc.video.title") {
        title = &candidate;
      }
    }
    if (!title || title->source_id != "QuickTime.UserData.Title" ||
        title->source_preview != "UD title") {
      return fail("UserData title must not match Keys title");
    }
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto date = metadata.get("iptc.video.dateCreated");
    const auto* dt = date ? std::get_if<umm::DateTime>(&date->value.data) : nullptr;
    if (!dt || dt->year != 2020 || !dt->utc_offset_minutes ||
        *dt->utc_offset_minutes != 330) {
      return fail("user-data date keeps its offset");
    }
    const auto creators = metadata.get("iptc.video.creator");
    const auto* people =
        creators ? std::get_if<std::vector<umm::Structure>>(&creators->value.data)
                 : nullptr;
    if (!people || people->size() != 1) {
      return fail("user-data artist entity");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::video);
    metadata.assignBase({entry("QuickTime", "QuickTime.UserData.ContentCreateDate",
                               "2020:01:02")});
    umm::CastOptions options;
    options.groups = {"quickTimeUserData"};
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "MP4", nullptr);
    umm::internal::apply_cast_candidates(metadata, preview, options, nullptr);
    const auto date = metadata.get("iptc.video.dateCreated");
    const auto* dt = date ? std::get_if<umm::DateTime>(&date->value.data) : nullptr;
    if (!dt || dt->utc_offset_minutes) {
      return fail("date without offset must stay without offset");
    }
  }

  {
    umm::Metadata metadata;
    metadata.setMediaDomain(umm::MediaDomain::photo);
    metadata.assignBase(
        {entry("QuickTime", "QuickTime.UserData.Title", "not a photo")});
    umm::CastOptions options;
    auto preview = umm::internal::evaluate_casts(
        metadata, umm::CastDirection::up, options, "JPEG", nullptr);
    if (find_group(preview, "quickTimeUserData") ||
        find_group(preview, "windowsXP")) {
      return fail("container text groups must stay in their domain");
    }
  }

  return 0;
}
