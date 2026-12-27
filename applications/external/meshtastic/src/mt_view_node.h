// Node: one node's details. Up and Down go to the neighbours in the list's order;
// OK sends it a direct message, or on our own radio's page shares it as a contact.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include "mt_view_header.h"
#include <gui/view.h>

typedef struct MtViewNode MtViewNode;

MtViewNode* mt_view_node_alloc(MtModel* model);
void mt_view_node_free(MtViewNode* view);
View* mt_view_node_get_view(MtViewNode* view);

// OK: a direct message to this node (not for our own radio).
void mt_view_node_set_compose_callback(
    MtViewNode* view,
    MtViewComposeCallback callback,
    void* context);

// A held OK on another node's page: trace the route to it. Called on the GUI thread.
typedef void (*MtViewNodeTraceCallback)(void* context, uint32_t node_num);
void mt_view_node_set_trace_callback(
    MtViewNode* view,
    MtViewNodeTraceCallback callback,
    void* context);

// OK on our own radio's page: share it as a contact. Called on the GUI thread.
typedef void (*MtViewNodeShareCallback)(void* context);
void mt_view_node_set_share_callback(
    MtViewNode* view,
    MtViewNodeShareCallback callback,
    void* context);

// Up or Down moved to another node: so the list's cursor can follow.
// Called on the GUI thread.
typedef void (*MtViewNodeMovedCallback)(void* context, uint32_t node_num);
void mt_view_node_set_moved_callback(
    MtViewNode* view,
    MtViewNodeMovedCallback callback,
    void* context);

// Which node to show.
void mt_view_node_set_node(MtViewNode* view, uint32_t node_num);

// Redraw with the latest model. Safe to call from any thread.
void mt_view_node_update(MtViewNode* view);
