#pragma once

#include <string>
#include <vector>

namespace umm::internal {

// ExifTool -TAG arguments derived from registry representations of the
// listed ids (generated tables plus the existing base-key converters).
// Empty when no token converts. Does not validate ids.
std::vector<std::string> exiftool_tags_for_properties(
    const std::vector<std::string>& property_ids);

// Source tags for named upcast groups, so a selective read can still apply
// them. Skips synthetic Exiv2 Xmp.video / Xmp.audio keys.
void append_upcast_source_tags(std::vector<std::string>& tags,
                               const std::vector<std::string>& groups);

// Include upcast sources when reporting previews, even without an upcast opt-in.
void append_cast_report_source_tags(std::vector<std::string>& tags);

// Source-table tags for requested technical.* pseudo-ids (session 66).
// Includes File:ImageWidth/ImageHeight when technical.pixelSize is listed.
void append_technical_source_tags(std::vector<std::string>& tags,
                                  const std::vector<std::string>& property_ids);

}  // namespace umm::internal
