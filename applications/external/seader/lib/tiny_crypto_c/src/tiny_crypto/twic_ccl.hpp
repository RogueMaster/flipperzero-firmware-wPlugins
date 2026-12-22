/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* TWIC canceled card lists. Contracts and operation selectors follow twic_ccl.h.
 * See docs/api.md for storage contracts and docs/twic-ccl.md for provenance,
 * freshness and publication requirements. */
#ifndef TINY_CRYPTO_TWIC_CCL_HPP_
#define TINY_CRYPTO_TWIC_CCL_HPP_

#ifndef __cplusplus
#error Do not include twic_ccl.hpp in a C project, include twic_ccl.h instead
#endif

#include <tiny_crypto/common.hpp>
#include <tiny_crypto/twic_ccl.h>

#if TC_ENABLE_TWIC_CCL
namespace tiny_crypto {
namespace twic_ccl {

typedef ::TC_TWIC_CCL_record record;
typedef ::TC_TWIC_CCL_source source;
typedef ::TC_TWIC_CCL_metadata metadata;
typedef ::TC_TWIC_CCL_freshness_policy freshness_policy;

#if TC_CCL_SELECTED(ROW)
/** Read a single CSV row without its line ending. */
TC_CPP_NODISCARD inline result read(bytes line, record& out) noexcept
{
  return ::TC_TWIC_CCL_read(line, &out);
}
#endif

#if TC_CCL_SELECTED(STREAM)
/** Keep the callback context alive through finish. A failed import requires init
 * before reuse. The application owns staging storage and decides when to publish. */
class Stream {
  ::TC_TWIC_CCL_stream stream_{};

public:
  Stream() noexcept = default;
  Stream(const Stream&) = delete;
  Stream& operator=(const Stream&) = delete;

  /** Initialize stream for an import of at most max_bytes bytes and max_records records.
   * Limits are inclusive, and zero permits none. visit receives each record. */
  TC_CPP_NODISCARD result init(size_t max_bytes, size_t max_records, ::TC_TWIC_CCL_visit visit,
                               void* context) noexcept
  {
    return ::TC_TWIC_CCL_stream_init(&stream_, max_bytes, max_records, visit, context);
  }
  /** Consume one chunk of CRLF or LF terminated records. The chunk is borrowed for this call. */
  TC_CPP_NODISCARD result update(bytes chunk) noexcept
  {
    return ::TC_TWIC_CCL_stream_update(&stream_, chunk);
  }
  /** Require a nonempty list that ends at a record boundary. Publish staged records only
   * after this succeeds and application provenance and freshness checks pass. */
  TC_CPP_NODISCARD result finish() noexcept
  {
    return ::TC_TWIC_CCL_stream_finish(&stream_);
  }
};
#endif

#if TC_CCL_SELECTED(CSV_LOOKUP)
/** Every lookup writes listed only on success, even when an earlier row matched. */
TC_CPP_NODISCARD inline result contains(bytes csv, bytes fascn, size_t max_records,
                                        int& listed) noexcept
{
  return ::TC_TWIC_CCL_contains(csv, fascn, max_records, &listed);
}
#endif

#if TC_CCL_SELECTED(FRESHNESS)
/** Check trusted list metadata against the freshness policy (TWIC Part 3 section 4.4.4). Age
 * is measured from publication and includes max_age. */
TC_CPP_NODISCARD inline result check_freshness(const metadata& times,
                                               const freshness_policy& policy) noexcept
{
  return ::TC_TWIC_CCL_check_freshness(&times, &policy);
}
#endif

#if TC_CCL_NEEDS_INDEX
/** Copying an index shares the borrowed source. Keep its context and keys stable
 * through the last lookup and until every derived slot is FREE. */
class Index {
  ::TC_TWIC_CCL_index index_{};

public:
  Index() noexcept = default;
  explicit Index(const ::TC_TWIC_CCL_index& prepared) noexcept : index_(prepared)
  {}

#if TC_CCL_SELECTED(INDEX_SOURCE)
  /** Validate every key of source and their ascending order with one read per key. Duplicate
   * keys are accepted. */
  TC_CPP_NODISCARD result prepare(const source& keys, size_t max_records) noexcept
  {
    return ::TC_TWIC_CCL_index_prepare(&keys, max_records, &index_);
  }
#endif
#if TC_CCL_SELECTED(INDEX_MEMORY)
  /** The C index borrows both the span descriptor and the packed keys. */
  TC_CPP_NODISCARD result from_memory(const bytes& image, size_t max_records) noexcept
  {
    return ::TC_TWIC_CCL_index_from_memory(&image, max_records, &index_);
  }
  result from_memory(const bytes&&, size_t) = delete;
#endif
#if TC_CCL_HAS_INDEX
  /** Exact binary search of a prepared index for a 25-byte FASC-N. max_reads bounds callback
   * calls, and ceil(log2(count + 1)) reads always suffice. */
  TC_CPP_NODISCARD result contains(bytes fascn, size_t max_reads, int& listed) const noexcept
  {
    return ::TC_TWIC_CCL_index_contains(&index_, fascn, max_reads, &listed);
  }
#endif
  /** Borrow the underlying C state. Keep its owner alive and respect the current operation's
   * lifetime. */
  TC_CPP_NODISCARD const ::TC_TWIC_CCL_index* native() const noexcept
  {
    return &index_;
  }
};
#endif

#if TC_CCL_SELECTED(SNAPSHOT)
/** Serialize all slot, store and reader operations, including reader destruction.
 * Keep published slots at stable addresses while current or held by readers. */
class Slot {
  friend class Store;
  ::TC_TWIC_CCL_snapshot slot_{};

public:
  Slot() noexcept = default;
  Slot(const Slot&) = delete;
  Slot& operator=(const Slot&) = delete;

  /** Snapshot store. Serialize store and snapshot operations with the application's lock and
   * keep store, slots, inputs and outputs disjoint. */
  TC_CPP_NODISCARD result prepare(const Index& index, const metadata& times) noexcept
  {
    return ::TC_TWIC_CCL_store_prepare(&slot_, index.native(), &times);
  }
  /** Return a PREPARED slot without readers to FREE and clear its payload. Returns OK, or
   * ARGUMENT for any other slot state, with the slot unchanged. */
  TC_CPP_NODISCARD result discard() noexcept
  {
    return ::TC_TWIC_CCL_store_discard(&slot_);
  }
  /** Read the slot's publication state before preparing or retiring its contents. */
  TC_CPP_NODISCARD ::TC_snapshot_state state() const noexcept
  {
    return slot_.state;
  }
};

/** A successful acquire owns one reference until release or scope exit. */
class Reader {
  friend class Store;
  ::TC_TWIC_CCL_snapshot* held_ = nullptr;

public:
  Reader() noexcept = default;
  Reader(const Reader&) = delete;
  Reader& operator=(const Reader&) = delete;
  ~Reader() noexcept
  {
    if (held_)
      ::TC_TWIC_CCL_store_release(held_);
  }

  /** Remove one reader. The last release of a RETIRED slot makes it FREE and clears its
   * payload. */
  TC_CPP_NODISCARD result release() noexcept
  {
    if (!held_)
      return TC_RESULT_ARGUMENT;
    const result rc = ::TC_TWIC_CCL_store_release(held_);
    if (rc == TC_OK)
      held_ = nullptr;
    return rc;
  }
  /** The returned pointer expires on release. Check freshness separately. */
  TC_CPP_NODISCARD const metadata* publication() const noexcept
  {
    return held_ ? &held_->metadata : nullptr;
  }
  /** Query a held snapshot with TC_TWIC_CCL_index_contains. On STALE, acquire the new current
   * list and repeat the check. */
  TC_CPP_NODISCARD result contains(bytes fascn, size_t max_reads, int& listed) const noexcept
  {
    return ::TC_TWIC_CCL_snapshot_contains(held_, fascn, max_reads, &listed);
  }
};

/** Publish prepared snapshots and retain earlier revisions while readers hold them. */
class Store {
  ::TC_TWIC_CCL_store store_{};

public:
  Store() noexcept = default;
  Store(const Store&) = delete;
  Store& operator=(const Store&) = delete;

  /** Return the current publication revision for detecting concurrent updates. */
  TC_CPP_NODISCARD size_t revision() const noexcept
  {
    return store_.revision;
  }
  /** Make slot CURRENT. Persist the image and rollback floor before publication. revision
   * must equal the current store revision, which then increments. */
  TC_CPP_NODISCARD result publish(size_t expected_revision, Slot& slot) noexcept
  {
    return ::TC_TWIC_CCL_store_publish(&store_, expected_revision, &slot.slot_);
  }
  /** Add a reader to the current snapshot and write it to out. Each successful acquire needs
   * one release. */
  TC_CPP_NODISCARD result acquire(Reader& reader) noexcept
  {
    if (reader.held_)
      return TC_RESULT_ARGUMENT;
    return ::TC_TWIC_CCL_store_acquire(&store_, &reader.held_);
  }
};
#endif

} // namespace twic_ccl
} // namespace tiny_crypto
#endif
#endif
