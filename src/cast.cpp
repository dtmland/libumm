#include "umm/umm.hpp"

#include "core/call_context.hpp"
#include "core/cast.hpp"
#include "core/media_domain.hpp"
#include "core/read_internal.hpp"
#include "core/reconcile.hpp"

namespace umm {
namespace {

CastReport make_report(Metadata metadata, std::vector<CastCandidate> candidates) {
  CastReport report;
  report.candidates = std::move(candidates);
  report.metadata = std::move(metadata);
  return report;
}

}  // namespace

Result<CastReport> cast(const std::filesystem::path& media, CastDirection direction,
                        CastOptions options) {
  internal::CallGuard guard(options.cancel, options.deadline);
  if (Result<void> stopped = internal::checkpoint("before_backend");
      !stopped.ok()) {
    return stopped.error();
  }
  ReadOptions read_options;
  read_options.cancel = options.cancel;
  read_options.deadline = options.deadline;
  Result<internal::LoadedRead> loaded = internal::load_read(media, read_options);
  if (!loaded.ok()) {
    return loaded.error();
  }
  internal::LoadedRead asset = std::move(loaded).value();
  Result<Metadata> metadata = internal::reconcile(
      asset.embedded, asset.backend_id, asset.sidecar(), asset.file_type);
  if (!metadata.ok()) {
    return metadata.error();
  }
  Metadata value = std::move(metadata).value();
  value.setMediaDomain(internal::media_domain_from_file_type(asset.file_type));
  internal::flag_cast_sources(value);

  std::optional<Capabilities> caps;
  if (const auto discovered = capabilities(media); discovered.ok()) {
    caps = discovered.value();
  }
  const Capabilities* caps_ptr = caps ? &*caps : nullptr;
  const internal::CastCarriers carriers{&asset.embedded, asset.sidecar()};
  auto candidates = internal::evaluate_casts(value, direction, options,
                                             asset.file_type, caps_ptr, &carriers);
  if (options.dry_run) {
    value.assignCastCandidates(candidates);
    return make_report(std::move(value), std::move(candidates));
  }

  internal::apply_cast_candidates(value, candidates, options, nullptr, &carriers);
  for (const CastCandidate& candidate : candidates) {
    if (candidate.group == "regionsPeople" && direction == CastDirection::up) {
      internal::record_upcast_provenance(value, candidate, asset.backend_id,
                                        &carriers);
    }
  }
  candidates = internal::evaluate_casts(value, direction, options, asset.file_type,
                                        caps_ptr, &carriers);
  value.assignCastCandidates(candidates);

  WriteOptions write_options;
  write_options.cancel = options.cancel;
  write_options.deadline = options.deadline;
  if (direction == CastDirection::down) {
    write_options.downcast = options.groups.empty()
                                 ? std::vector<std::string>{"capturePosition"}
                                 : options.groups;
  } else {
    write_options.downcast = std::vector<std::string>{};
  }
  Result<WriteReport> written = internal::write_with_downcast_force(
      media, value, write_options, direction == CastDirection::down && options.force);
  if (!written.ok()) {
    return written.error();
  }
  return make_report(std::move(value), std::move(candidates));
}

}  // namespace umm
