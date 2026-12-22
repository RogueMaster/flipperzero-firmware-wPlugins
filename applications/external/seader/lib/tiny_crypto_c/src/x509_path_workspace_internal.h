/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_X509_PATH_WORKSPACE_INTERNAL_H_
#define TC_X509_PATH_WORKSPACE_INTERNAL_H_
#include <tiny_crypto/x509_path.h>

/* offsetof(tc_x509_path_storage_alignment, storage) is
 * TC_X509_path_workspace_alignment as an integer constant expression, for
 * compile-time checks in composite arenas. */
typedef struct {
  char byte;
  TC_X509_path_storage storage;
} tc_x509_path_storage_alignment;

/* A NULL base measures the same layout without forming any pointers.
 * Composite workspaces supply a multiple of the path storage alignment. */
typedef struct {
  uint8_t* base;
  size_t alignment;
  size_t offset;
  int overflow;
} tc_x509_path_arena;

/* Reserve an aligned array of count elements of nonzero width. A zero count
 * still aligns the offset and returns NULL. Overflow stops all reservations
 * and remains visible to the caller until the end of the layout pass. */
void* tc_x509_path_array(tc_x509_path_arena* arena, size_t count, size_t width);

/* Append the path workspace arrays in declaration order. On overflow return
 * zero and discard the partial workspace. The caller checks the counts. */
int tc_x509_path_workspace_layout(const TC_X509_path_capacity* capacity, tc_x509_path_arena* arena,
                                  TC_X509_path_workspace* out);
#endif
