// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "mpvnode.h"

struct mpv_handle;

// The file properties the Media Info dialog shows, read off an mpv instance
// that has the file loaded. Empty values are left out.
MpvNode::Map mediaInfoProperties(mpv_handle* mpv);
