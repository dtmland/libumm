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

Result<ResolveReport> resolveConflict(const std::filesystem::path& media,
                                      std::string_view property_id, Value value,
                                      ResolveOptions options) {
  internal::CallGuard guard(options.cancel, options.deadline);
  Metadata selected;
  if (auto set = selected.set(property_id, value); !set.ok()) {
    return set.error();
  }
  ReadOptions read_options;
  read_options.backend = options.backend;
  read_options.cancel = options.cancel;
  read_options.deadline = options.deadline;
  auto loaded = read(media, read_options);
  if (!loaded.ok()) {
    return loaded.error();
  }
  const auto current = loaded.value().get(property_id);
  if (!current || current->sources.empty()) {
    return Error{ErrorCode::invalid_value,
                 "property has no contributing representations", options.backend,
                 std::string(property_id)};
  }

  struct Carrier {
    std::string container;
    std::filesystem::path path;
    Backend* backend;
    BaseChanges changes;
  };
  std::vector<Carrier> carriers;
  const BaseChanges mapped = internal::write_sync(selected);
  bool stores_value = false;
  for (const std::string container : {"embedded", "sidecar"}) {
    const bool contributes = std::any_of(
        current->sources.begin(), current->sources.end(),
        [&](const SourceRef& source) { return source.container == container; });
    if (!contributes) {
      continue;
    }
    WriteOptions write_options;
    write_options.backend = options.backend;
    write_options.policy = container == "embedded" ? StoragePolicy::embedded_only
                                                   : StoragePolicy::sidecar_only;
    auto decision = evaluateStorage(media, write_options);
    if (!decision.ok()) {
      return decision.error();
    }
    Backend* backend = select_backend(write_options, decision.value());
    if (!backend || !backend->availability().available) {
      return unavailable("resolution backend is unavailable", options.backend);
    }
    BaseChanges changes = filter_changes(mapped, decision.value().formats);
    for (const SourceRef& source : current->sources) {
      if (source.container != container) {
        continue;
      }
      BaseKey key{source.base_key.substr(0, source.base_key.find('.')),
                  source.base_key};
      if (!format_allowed(decision.value().formats, key.family)) {
        return Error{ErrorCode::unsupported_capability,
                     "contributing representation is not writable",
                     backend->id(), source.base_key};
      }
      const bool updated = std::any_of(
          changes.upserts.begin(), changes.upserts.end(),
          [&](const BaseEntry& entry) { return entry.key == key; });
      if (!updated &&
          std::find(changes.removals.begin(), changes.removals.end(), key) ==
              changes.removals.end()) {
        changes.removals.push_back(std::move(key));
      }
    }
    stores_value = stores_value || !changes.upserts.empty();
    const auto destination =
        container == "embedded" || isXmpSidecarPath(media)
            ? media
            : findSidecar(media).value_or(sidecarPath(media));
    carriers.push_back(
        {container, destination, backend, std::move(changes)});
  }
  if (!stores_value) {
    return Error{ErrorCode::unsupported_capability,
                 "chosen value has no writable representation", options.backend,
                 std::string(property_id)};
  }

  ResolveReport report;
  const auto failure = [&](Error error, std::string_view phase) {
    if (!error.detail.empty()) {
      error.detail += "; ";
    }
    error.detail += "resolution failed during " + std::string(phase) +
                    "; completed carriers:";
    for (const auto& carrier : report.carriers) {
      error.detail += " " + carrier.container;
    }
    if (report.carriers.empty()) {
      error.detail += " none";
    }
    error.detail += "; no rollback; a failed post-rename flush may leave changes";
    return error;
  };
  for (const Carrier& carrier : carriers) {
    if (auto stopped = internal::checkpoint(
            report.carriers.empty() ? "before_backend" : "between_carriers");
        !stopped.ok()) {
      return failure(stopped.error(), carrier.container);
    }
    auto committed =
        carrier.container == "embedded"
            ? commit_embedded(*carrier.backend, carrier.path, carrier.changes,
                              options.durable)
            : commit_sidecar(*carrier.backend, carrier.path, carrier.changes,
                             options.durable);
    if (!committed.ok()) {
      return failure(committed.error(), carrier.container);
    }
    ResolveCarrierReport changed;
    changed.container = carrier.container;
    for (const BaseEntry& entry : carrier.changes.upserts) {
      changed.written.push_back(entry.key);
    }
    changed.removed = carrier.changes.removals;
    report.carriers.push_back(std::move(changed));
  }

  auto verified = detectConflict(media, read_options);
  if (!verified.ok()) {
    return failure(verified.error(), "read-back verification");
  }
  const auto persisted = verified.value().metadata.get(property_id);
  const bool disagrees = std::any_of(
      verified.value().entries.begin(), verified.value().entries.end(),
      [&](const ConflictEntry& entry) { return entry.property_id == property_id; });
  if (!persisted || persisted->value != value || disagrees) {
    return failure(
        Error{ErrorCode::conflict_unresolved,
              "chosen value did not persist without disagreement", options.backend,
              std::string(property_id)},
        "read-back verification");
  }
  report.metadata = std::move(verified).value().metadata;
  return report;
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
