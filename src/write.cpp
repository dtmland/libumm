#include "umm/umm.hpp"

#include "core/atomic_write.hpp"
#include "core/call_context.hpp"
#include "core/cast.hpp"
#include "core/media_domain.hpp"
#include "core/sidecar.hpp"
#include "core/write_sync.hpp"

#include <algorithm>
#include <system_error>

namespace umm {
namespace {

Error unavailable(std::string message, std::string backend) {
  return Error{ErrorCode::backend_unavailable, std::move(message),
               std::move(backend), ""};
}

Backend* select_backend(const WriteOptions& options,
                        const StorageDecision& decision) {
  BackendManager& manager = BackendManager::instance();
  if (!options.backend.empty()) {
    return manager.get(options.backend);
  }
  if (!decision.backend.empty()) {
    if (Backend* backend = manager.get(decision.backend)) {
      return backend;
    }
  }
  return manager.firstAvailable();
}

std::string family_format(std::string_view family) {
  if (family == "Exif") {
    return "EXIF";
  }
  if (family == "Iptc") {
    return "IPTC-IIM";
  }
  if (family == "Xmp") {
    return "XMP";
  }
  if (family == "QuickTime") {
    return "QuickTime";
  }
  return std::string(family);
}

WriteReport make_report(const BaseChanges& changes, StorageDecision decision) {
  WriteReport report;
  report.decision = std::move(decision);
  for (const BaseEntry& entry : changes.upserts) {
    report.written.push_back(entry.key);
    const std::string format = family_format(entry.key.family);
    bool seen = false;
    for (const std::string& existing : report.decision.formats) {
      if (existing == format) {
        seen = true;
        break;
      }
    }
    if (!seen && !format.empty()) {
      report.decision.formats.push_back(format);
    }
  }
  return report;
}

bool format_allowed(const std::vector<std::string>& allowed,
                    std::string_view family) {
  if (allowed.empty()) {
    return true;
  }
  const std::string format = family_format(family);
  for (const std::string& name : allowed) {
    if (name == format) {
      return true;
    }
  }
  return false;
}

BaseChanges filter_changes(BaseChanges changes,
                          const std::vector<std::string>& allowed) {
  if (allowed.empty()) {
    return changes;
  }
  BaseChanges filtered;
  for (BaseEntry& entry : changes.upserts) {
    if (format_allowed(allowed, entry.key.family)) {
      filtered.upserts.push_back(std::move(entry));
    }
  }
  for (BaseKey& key : changes.removals) {
    if (format_allowed(allowed, key.family)) {
      filtered.removals.push_back(std::move(key));
    }
  }
  return filtered;
}

Result<void> write_working_copy(Backend& backend,
                                const std::filesystem::path& working,
                                const BaseChanges& changes, bool new_sidecar);

BaseChanges xmp_changes(const BaseChanges& changes) {
  BaseChanges xmp;
  for (const BaseEntry& entry : changes.upserts) {
    if (entry.key.family == "Xmp" || entry.key.key.rfind("Xmp.", 0) == 0) {
      xmp.upserts.push_back(entry);
    }
  }
  for (const BaseKey& key : changes.removals) {
    if (key.family == "Xmp" || key.key.rfind("Xmp.", 0) == 0) {
      xmp.removals.push_back(key);
    }
  }
  return xmp;
}

Result<void> commit_sidecar(Backend& backend, const std::filesystem::path& dest,
                            const BaseChanges& changes, bool durable) {
  std::error_code ec;
  const bool exists = std::filesystem::is_regular_file(dest, ec);
  return internal::mutate_file_atomically(
      dest,
      [&](const std::filesystem::path& working_copy) {
        return write_working_copy(backend, working_copy, changes, !exists);
      },
      true, durable);
}

Result<void> commit_embedded(Backend& backend, const std::filesystem::path& dest,
                             const BaseChanges& changes, bool durable) {
  return internal::mutate_file_atomically(
      dest,
      [&](const std::filesystem::path& working_copy) {
        return backend.writeBase(working_copy, changes);
      },
      false, durable);
}

Result<void> write_working_copy(Backend& backend,
                                const std::filesystem::path& working,
                                const BaseChanges& changes, bool new_sidecar) {
  if (new_sidecar) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(working, ec);
    if (ec || size == 0) {
      Result<void> stub = internal::write_xmp_stub(working);
      if (!stub.ok()) {
        return stub;
      }
    }
  }
  return backend.writeBase(working, changes);
}

}  // namespace

Result<WriteReport> write(const std::filesystem::path& media,
                          const Metadata& metadata, StoragePolicy policy) {
  WriteOptions options;
  options.policy = policy;
  return write(media, metadata, options);
}

Result<WriteReport> write(const std::filesystem::path& media,
                          const Metadata& metadata, WriteOptions options) {
  return internal::write_with_downcast_force(media, metadata, std::move(options),
                                             false);
}

Result<WriteReport> internal::write_with_downcast_force(
    const std::filesystem::path& media, const Metadata& metadata,
    WriteOptions options, bool force) {
  internal::CallGuard guard(options.cancel, options.deadline);
  if (Result<void> stopped = internal::checkpoint("before_backend");
      !stopped.ok()) {
    return stopped.error();
  }
  Result<StorageDecision> decision = evaluateStorage(media, options);
  if (!decision.ok()) {
    return decision.error();
  }

  Backend* backend = select_backend(options, decision.value());
  if (!backend) {
    if (!options.backend.empty()) {
      return unavailable("unknown backend: " + options.backend,
                         options.backend);
    }
    return unavailable("no metadata backend is available", "");
  }
  const BackendAvailability status = backend->availability();
  if (!status.available) {
    return unavailable(status.reason.empty() ? "backend is unavailable"
                                             : status.reason,
                       backend->id());
  }
  StorageDecision decided = decision.value();
  decided.backend = backend->id();

  BaseChanges changes = internal::write_sync(metadata);
  std::string file_type;
  std::optional<Capabilities> caps;
  if (const auto discovered = capabilities(media); discovered.ok()) {
    caps = discovered.value();
    file_type = caps->file_type;
  }
  Metadata downcast_metadata = metadata;
  const bool capture_downcast =
      options.downcast
          ? std::find(options.downcast->begin(), options.downcast->end(),
                      "capturePosition") != options.downcast->end()
          : internal::media_domain_from_file_type(file_type) == MediaDomain::video;
  if (capture_downcast && metadata.get("iptc.video.locationShot") &&
      decided.method != StorageDecision::Method::sidecar) {
    // Payloads may be newly constructed or based on an older read. H18 must
    // protect the destination's current Keys role, not the payload's snapshot.
    const auto current = backend->readBase(media);
    if (!current.ok()) {
      return current.error();
    }
    downcast_metadata.assignBase(current.value().entries);
  }
  internal::merge_base_changes(
      changes, internal::downcast_write_changes(
                   downcast_metadata, options, file_type, caps ? &*caps : nullptr,
                   force));
  changes = filter_changes(std::move(changes), decided.formats);
  const bool mixed = decided.method == StorageDecision::Method::mixed;
  const bool sidecar_write =
      decided.method == StorageDecision::Method::sidecar;
  BaseChanges sidecar = mixed ? xmp_changes(changes) : BaseChanges{};
  WriteReport report = make_report(changes, decided);
  if (options.dry_run) {
    return report;
  }
  const auto sidecar_dest = [&] {
    if (internal::is_xmp_sidecar_path(media)) {
      return media;
    }
    return findSidecar(media).value_or(sidecarPath(media));
  };

  if (mixed) {
    Result<void> embedded =
        commit_embedded(*backend, media, changes, options.durable);
    if (!embedded.ok()) {
      return embedded.error();
    }
    if (Result<void> stopped = internal::checkpoint("between_carriers");
        !stopped.ok()) {
      Error error = stopped.error();
      if (error.detail.empty()) {
        error.detail = error.message;
      }
      error.message = "embedded write succeeded; sidecar write failed";
      return error;
    }
    Result<void> side =
        commit_sidecar(*backend, sidecar_dest(), sidecar, options.durable);
    if (!side.ok()) {
      Error error = side.error();
      if (error.detail.empty()) {
        error.detail = error.message;
      }
      error.message = "embedded write succeeded; sidecar write failed";
      return error;
    }
    return report;
  }

  if (sidecar_write) {
    Result<void> written =
        commit_sidecar(*backend, sidecar_dest(), changes, options.durable);
    if (!written.ok()) {
      return written.error();
    }
    return report;
  }

  Result<void> written =
      commit_embedded(*backend, media, changes, options.durable);
  if (!written.ok()) {
    return written.error();
  }
  return report;
}

}  // namespace umm
