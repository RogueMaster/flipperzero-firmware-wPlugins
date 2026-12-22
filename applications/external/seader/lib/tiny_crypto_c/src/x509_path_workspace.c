/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Arena layout for the path validation workspace. */
#include <tiny_crypto/x509.h>
#if TC_X509_NEEDS_PATH_WORKSPACE || TC_VALIDATION_NEEDS_WORKSPACE
#include "x509_path_workspace_internal.h"
#include "internal.h"
#include <stddef.h>

void* tc_x509_path_array(tc_x509_path_arena* arena, size_t count, size_t width)
{
  if (arena->overflow)
    return NULL;
  const size_t remainder = arena->offset % arena->alignment;
  const size_t padding = remainder ? arena->alignment - remainder : 0;
  const size_t remaining = SIZE_MAX - arena->offset;
  if (padding > remaining || count > (remaining - padding) / width) {
    arena->overflow = 1;
    return NULL;
  }
  const size_t start = arena->offset + padding;
  arena->offset = start + count * width;
  return arena->base && count ? arena->base + start : NULL;
}

int tc_x509_path_workspace_layout(const TC_X509_path_capacity* c, tc_x509_path_arena* arena,
                                  TC_X509_path_workspace* w)
{
  w->frames.data = tc_x509_path_array(arena, c->frames, sizeof *w->frames.data);
  w->oids = tc_x509_path_array(arena, c->oids, sizeof *w->oids);
  w->names.left = tc_x509_path_array(arena, c->name_scalars, sizeof *w->names.left);
  w->names.right = tc_x509_path_array(arena, c->name_scalars, sizeof *w->names.right);
  w->names.matched = tc_x509_path_array(arena, c->name_attributes, sizeof *w->names.matched);
  w->nodes = tc_x509_path_array(arena, c->policy_nodes, sizeof *w->nodes);
  w->edges = tc_x509_path_array(arena, c->policy_edges, sizeof *w->edges);
  w->expected = tc_x509_path_array(arena, c->policy_expected, sizeof *w->expected);
  w->mappings = tc_x509_path_array(arena, c->policy_mappings, sizeof *w->mappings);
  w->policies = tc_x509_path_array(arena, c->policies, sizeof *w->policies);
  w->certificates = tc_x509_path_array(arena, c->path, sizeof *w->certificates);
  w->summaries = tc_x509_path_array(arena, c->path, sizeof *w->summaries);
  if (arena->overflow)
    return 0;
  w->frames.capacity = c->frames;
  w->oid_capacity = c->oids;
  w->names.scalar_capacity = c->name_scalars;
  w->names.attribute_capacity = c->name_attributes;
  w->node_capacity = c->policy_nodes;
  w->edge_capacity = c->policy_edges;
  w->expected_capacity = c->policy_expected;
  w->mapping_capacity = c->policy_mappings;
  w->policy_capacity = c->policies;
  w->certificate_capacity = c->path;
  w->summary_capacity = c->path;
  return 1;
}
#endif

#if TC_X509_NEEDS_PATH_WORKSPACE
size_t TC_X509_path_workspace_alignment(void)
{
  return offsetof(tc_x509_path_storage_alignment, storage);
}

/* Validate the counts and compute the arena size for an aligned base. The
 * sizing pass writes capacities and NULL pointers to scratch. */
static TC_result workspace_size(const TC_X509_path_capacity* c, TC_X509_path_workspace* scratch,
                                size_t* bytes)
{
  tc_x509_path_arena arena = {.alignment = TC_X509_path_workspace_alignment()};
  if (!c->frames || !c->oids || !c->name_scalars || !c->name_attributes ||
      (!c->path && !TC_ENABLE_X509_OCSP_REQUEST_FROM_CERTIFICATE && !TC_ENABLE_X509_OCSP_VERIFY))
    return TC_RESULT_ARGUMENT;
  if (!tc_x509_path_workspace_layout(c, &arena, scratch))
    return TC_RESULT_LIMIT;
  *bytes = arena.offset;
  return TC_RESULT_OK;
}

TC_result TC_X509_path_workspace_size(const TC_X509_path_capacity* capacity, size_t* bytes)
{
  TC_X509_path_workspace scratch = {0};
  size_t size = 0;
  TC_result result;
  if (!capacity || !bytes)
    return TC_RESULT_ARGUMENT;
  result = workspace_size(capacity, &scratch, &size);
  if (result == TC_RESULT_OK)
    *bytes = size;
  return result;
}

TC_result TC_X509_path_workspace_init(const TC_X509_path_capacity* capacity, TC_buffer arena,
                                      TC_X509_path_workspace* out)
{
  TC_X509_path_workspace workspace = {0};
  size_t size = 0;
  TC_result result;
  if (!out || !capacity || !arena.data ||
      (uintptr_t)arena.data % TC_X509_path_workspace_alignment() ||
      !tc_internal_span_valid(arena.data, arena.capacity) ||
      !tc_internal_ranges_disjoint(arena.data, arena.capacity, out, sizeof *out) ||
      !tc_internal_ranges_disjoint(arena.data, arena.capacity, capacity, sizeof *capacity) ||
      !tc_internal_ranges_disjoint(out, sizeof *out, capacity, sizeof *capacity))
    return TC_RESULT_ARGUMENT;
  result = workspace_size(capacity, &workspace, &size);
  if (result != TC_RESULT_OK)
    return result;
  if (arena.capacity < size)
    return TC_RESULT_LIMIT;
  tc_x509_path_arena storage = {.base = arena.data,
                                .alignment = TC_X509_path_workspace_alignment()};
  if (!tc_x509_path_workspace_layout(capacity, &storage, &workspace))
    return TC_RESULT_LIMIT;
  *out = workspace;
  return TC_RESULT_OK;
}
#endif
