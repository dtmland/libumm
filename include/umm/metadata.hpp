// Canonical, reconciled metadata for one asset (media file + any sidecar).
// Typed accessors follow IPTC Photo Core/Extension and Video Metadata Hub
// ids. Camera GPS is Location GPS on `locationCreated` / `locationShot` (C8).
// Thread-safety: a Metadata instance is not synchronized. Concurrent reads of
// distinct instances are fine; do not share one instance across threads.
#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "umm/provenance.hpp"
#include "umm/result.hpp"
#include "umm/value.hpp"

namespace umm {

// Media domain for cross-media setters (Phase 2). Getters probe both photo and
// video property ids and do not require this. Default `unknown` preserves
// Phase 1 setter semantics (accessors resolve to `iptc.photo.*`).
enum class MediaDomain { photo, video, unknown };

// Base metadata (C13, C18): entries as stored in a file, before mapping to
// canonical properties. Standardized metadata gets standardized semantics;
// everything else remains accessible without a fake definition.
struct BaseKey {
  std::string family;  // "Exif" | "Iptc" | "Xmp" | "QuickTime"
  std::string key;     // e.g. "Exif.Nikon3.LensType", "Xmp.vendor.SomeProperty"

  bool operator==(const BaseKey&) const = default;
};

struct BaseEntry {
  BaseKey key;
  std::string type_hint;  // backend type name, informational
  std::string value;      // textual form; binary blobs base64 (documented per family)
  // C13: true when a canonical property consumed this entry as a cast source.
  // dumpUnmapped() still lists it; dumpAll() is unchanged.
  bool cast_source = false;

  bool operator==(const BaseEntry&) const = default;
};

enum class CastDirection { up, down, side };

enum class CastStatus {
  can_cast,
  needs_force,
  equal,
  source_empty,
  target_not_storable,
  ambiguous,
};

struct CastCandidate {
  std::string group;
  CastDirection direction = CastDirection::up;
  CastStatus status = CastStatus::source_empty;
  std::string source_id;
  std::string target_id;
  std::string source_preview;
  std::string target_preview;
  std::vector<std::string> notes;

  bool operator==(const CastCandidate&) const = default;
};

// Read-only technical view (F11). Not a canonical property and not written.
// umm::read fills it from the generated source table (session 66).
template <typename T>
struct TechnicalValue {
  T value{};
  BaseKey source;

  bool operator==(const TechnicalValue&) const = default;
};

// EXIF orientation 1–8, or video rotation in degrees plus a mirror flag.
struct Orientation {
  int exif = 0;
  double degrees = 0;
  bool mirror = false;

  bool operator==(const Orientation&) const = default;
};

struct PixelSize {
  int width = 0;
  int height = 0;

  bool operator==(const PixelSize&) const = default;
};

struct TechnicalInfo {
  std::optional<TechnicalValue<std::string>> cameraMake;
  std::optional<TechnicalValue<std::string>> cameraModel;
  std::optional<TechnicalValue<std::string>> lensModel;
  std::optional<TechnicalValue<Orientation>> orientation;
  std::optional<TechnicalValue<PixelSize>> pixelSize;

  bool operator==(const TechnicalInfo&) const = default;
};

// Pseudo-ids for ReadOptions::properties (F7). Not registry property ids.
inline constexpr std::string_view kTechnicalPropertyIds[] = {
    "technical.cameraMake", "technical.cameraModel", "technical.lensModel",
    "technical.orientation", "technical.pixelSize",
};

inline bool isTechnicalPropertyId(std::string_view id) noexcept {
  for (const std::string_view item : kTechnicalPropertyIds) {
    if (item == id) {
      return true;
    }
  }
  return false;
}

class Metadata {
 public:
  MediaDomain mediaDomain() const;
  void setMediaDomain(MediaDomain domain);

  // --- Generic access by registry property id -------------------------------
  std::optional<PropertyValue> get(std::string_view property_id) const;
  Result<void> set(std::string_view property_id, Value value);
  Result<void> set(std::string_view property_id, PropertyValue value);
  Result<void> remove(std::string_view property_id);
  std::vector<std::string> propertyIds() const;  // properties present

  // --- Typed convenience accessors ------------------------------------------
  // Cross-media getters probe iptc.photo.* then iptc.video.* and do not need
  // mediaDomain(). Cross-media setters resolve through the generated
  // CrossMediaAccessorDef table; unknown domain writes the photo id (Phase 1).
  //
  // rating() is Tier 1 (iptc.photo.imageRating ↔ iptc.video.workflowRating).
  // Tier 2/3 setters transpose photo-native values into the domain shape;
  // getters return the stored domain value except shownEvent(), which
  // assembles name+identifiers from the photo pair or the video Entity list.
  // objectShown is deferred (too lossy: title↔name only).
  std::optional<PropertyValue> creator() const;          // cross-media: names ↔ EntityWRole.name
  std::optional<PropertyValue> description() const;      // cross-media: iptc.photo.description / iptc.video.description
  std::optional<PropertyValue> headline() const;         // cross-media: string ↔ x-default lang-alt
  std::optional<PropertyValue> dateCreated() const;      // cross-media: iptc.photo.dateCreated / iptc.video.dateCreated
  std::optional<PropertyValue> copyrightNotice() const;  // cross-media: iptc.photo.copyrightNotice / iptc.video.copyrightNotice
  std::optional<PropertyValue> creditLine() const;       // cross-media: iptc.photo.creditLine / iptc.video.creditLine
  std::optional<PropertyValue> keywords() const;         // cross-media: string list ↔ joined x-default lang-alt
  std::optional<PropertyValue> rating() const;           // cross-media: iptc.photo.imageRating / iptc.video.workflowRating
  std::optional<PropertyValue> title() const;            // cross-media: iptc.photo.title / iptc.video.title
  std::optional<PropertyValue> altTextAccessibility() const;  // cross-media: iptc.photo.altTextAccessibility / iptc.video.altTextAccessibility
  std::optional<PropertyValue> extendedDescriptionAccessibility() const;  // cross-media: iptc.photo.extendedDescriptionAccessibility / iptc.video.extendedDescriptionAccessibility
  std::optional<PropertyValue> rightsUsageTerms() const;  // cross-media: iptc.photo.rightsUsageTerms / iptc.video.rightsUsageTerms
  std::optional<PropertyValue> sourceSupplyChain() const;  // cross-media: iptc.photo.sourceSupplyChain / iptc.video.sourceSupplyChain
  std::optional<PropertyValue> dataMining() const;         // cross-media: iptc.photo.dataMining / iptc.video.dataMining
  std::optional<PropertyValue> contributor() const;        // cross-media: iptc.photo.contributor / iptc.video.contributor
  std::optional<PropertyValue> genre() const;              // cross-media: iptc.photo.genre / iptc.video.genre
  std::optional<PropertyValue> embeddedEncodedRightsExpression() const;  // cross-media: iptc.photo.embeddedEncodedRightsExpression / iptc.video.embeddedEncodedRightsExpression
  std::optional<PropertyValue> linkedEncodedRightsExpression() const;    // cross-media: iptc.photo.linkedEncodedRightsExpression / iptc.video.linkedEncodedRightsExpression
  std::optional<PropertyValue> aiPromptInformation() const;   // cross-media: iptc.photo.aiPromptInformation / iptc.video.aiPromptInformation
  std::optional<PropertyValue> aiPromptWriterName() const;    // cross-media: iptc.photo.aiPromptWriterName / iptc.video.aiPromptWriterName
  std::optional<PropertyValue> aiSystemUsed() const;          // cross-media: iptc.photo.aiSystemUsed / iptc.video.aiSystemUsed
  std::optional<PropertyValue> aiSystemVersionUsed() const;   // cross-media: iptc.photo.aiSystemVersionUsed / iptc.video.aiSystemVersionUsed
  // Location Created/Shown are full IPTC Location structs, including GPS
  // fields on the struct (C4a). photoshop/IIM city/state/country belong to
  // the legacy ids, not Location Created (C4b). Photo EXIF GPS IFD and
  // top-level XMP-exif GPS are representations of locationCreated[0] GPS
  // (C8). Video QuickTime GPS is the capturePosition cast, not a
  // locationShot representation.
  std::optional<PropertyValue> otherConstraints() const;  // cross-media: lang-alt ↔ string
  std::optional<PropertyValue> digitalSourceType() const;  // cross-media: URI ↔ CvTerm.cvId
  std::optional<PropertyValue> modelReleaseStatus() const;  // cross-media: URI ↔ CvTerm.cvId
  std::optional<PropertyValue> propertyReleaseStatus() const;  // cross-media: URI ↔ CvTerm.cvId
  std::optional<PropertyValue> copyrightOwner() const;  // cross-media: name/identifiers subset; role video-only
  std::optional<PropertyValue> licensor() const;  // cross-media: photo list ↔ video single; >1 on video errors
  std::optional<PropertyValue> locationCreated() const;  // full Location struct; camera GPS on [0]; video locationShot drops gpsAltitudeRef
  std::optional<PropertyValue> locationShown() const;    // full Location struct (photo locationShownInTheImage / video locationShown)
  // Photo: detailed people, plus name-only entries supplied by a regionsPeople
  // upcast; video: iptc.video.personShown. Existing detailed entries win.
  // A conflict in either contributing property remains a conflict.
  std::optional<PropertyValue> personShown() const;
  std::optional<PropertyValue> productShown() const;     // cross-media: iptc.photo.productShownInTheImage / iptc.video.productShown
  std::optional<PropertyValue> shownEvent() const;       // cross-media: eventName+eventIdentifier ↔ iptc.video.shownEvent
  std::optional<PropertyValue> registryEntry() const;    // cross-media: iptc.photo.imageRegistryEntry / iptc.video.registryEntry
  std::optional<PropertyValue> assetIdentifier() const;  // cross-media: iptc.photo.digitalImageGuid / iptc.video.videoIdentifier
  std::optional<PropertyValue> aboutCvTerms() const;     // cross-media: iptc.photo.cvTermAboutImage / iptc.video.cvTermAboutTheContent
  std::optional<PropertyValue> featuredOrganisation() const;  // cross-media: names ↔ Entity.name
  std::optional<PropertyValue> supplier() const;         // cross-media: ImageSupplier list ↔ Entity single; >1 on video errors

  Result<void> setCreator(std::vector<std::string> names);
  Result<void> setDescription(LangAlt text);
  Result<void> setHeadline(std::string headline);
  Result<void> setDateCreated(DateTime when);
  Result<void> setCopyrightNotice(LangAlt text);
  Result<void> setCreditLine(std::string credit);
  Result<void> setKeywords(std::vector<std::string> keywords);
  Result<void> setRating(double rating);
  Result<void> setTitle(LangAlt text);
  Result<void> setAltTextAccessibility(LangAlt text);
  Result<void> setExtendedDescriptionAccessibility(LangAlt text);
  Result<void> setRightsUsageTerms(LangAlt text);
  Result<void> setSourceSupplyChain(std::string source);
  Result<void> setDataMining(std::string uri);
  Result<void> setContributor(std::vector<Structure> contributors);
  Result<void> setGenre(std::vector<Structure> terms);
  Result<void> setEmbeddedEncodedRightsExpression(std::vector<Structure> expressions);
  Result<void> setLinkedEncodedRightsExpression(std::vector<Structure> expressions);
  Result<void> setAiPromptInformation(std::string text);
  Result<void> setAiPromptWriterName(std::string name);
  Result<void> setAiSystemUsed(std::string system);
  Result<void> setAiSystemVersionUsed(std::string version);
  Result<void> setOtherConstraints(LangAlt text);
  Result<void> setDigitalSourceType(std::string uri);
  Result<void> setModelReleaseStatus(std::string uri);
  Result<void> setPropertyReleaseStatus(std::string uri);
  Result<void> setCopyrightOwner(std::vector<Structure> owners);
  Result<void> setLicensor(std::vector<Structure> licensors);
  Result<void> setLocationCreated(std::vector<Structure> locations);
  Result<void> setLocationShown(std::vector<Structure> locations);
  Result<void> setPersonShown(std::vector<Structure> people);
  Result<void> setProductShown(std::vector<Structure> products);
  Result<void> setShownEvent(LangAlt name, std::vector<std::string> identifiers);
  Result<void> setRegistryEntry(std::vector<Structure> entries);
  Result<void> setAssetIdentifier(std::string identifier);
  Result<void> setAboutCvTerms(std::vector<Structure> terms);
  Result<void> setFeaturedOrganisation(std::vector<std::string> names);
  Result<void> setSupplier(std::vector<Structure> suppliers);

  // --- Conflicts -------------------------------------------------------------
  // Properties whose resolution == Resolution::conflict (never hidden).
  std::vector<std::string> conflictedPropertyIds() const;

  // --- Base metadata (read-side; writes go through backend options) ----------
  // dumpAll(): every base entry the backends read, in source order.
  // dumpUnmapped(): base entries that no canonical property consumed as a
  // representation (C13). Cast sources remain here with BaseEntry::cast_source.
  const std::vector<BaseEntry>& dumpAll() const;
  const std::vector<BaseEntry>& dumpUnmapped() const;
  std::optional<std::string> dumpValue(const BaseKey& key) const;
  // Filled by umm::read from the backend BaseDocument. Not a write API.
  void assignBase(std::vector<BaseEntry> entries);
  // Read pipeline hook: entries before embedded_count are from the media;
  // subsequent entries are from its sidecar.
  void assignBase(std::vector<BaseEntry> entries, std::size_t embedded_count);
  std::size_t baseEmbeddedCount() const;
  // Recompute dumpUnmapped() from dumpAll() vs property sources. Called by
  // umm::read after reconciliation.
  void recomputeUnmapped();

  // Preview of up/down/side candidates when ReadOptions::report_casts is on.
  const std::vector<CastCandidate>& castCandidates() const;
  void assignCastCandidates(std::vector<CastCandidate> candidates);

  // Read-only. No user setter; umm::write ignores this view (F11).
  const TechnicalInfo& technical() const;
  // Filled by umm::read. Not a write API.
  void assignTechnical(TechnicalInfo info);

 private:
  std::optional<PropertyValue> getConcept(std::string_view concept_name) const;
  Result<void> setConcept(std::string_view concept_name, Value value);

  std::map<std::string, PropertyValue> properties_;
  std::vector<BaseEntry> base_;
  std::size_t base_embedded_count_{0};
  std::vector<BaseEntry> unmapped_;
  std::vector<CastCandidate> cast_candidates_;
  TechnicalInfo technical_{};
  MediaDomain media_domain_{MediaDomain::unknown};
};

}  // namespace umm
